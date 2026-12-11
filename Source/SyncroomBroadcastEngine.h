#pragma once

#include <cmath>
#include <algorithm>
#include <cstdint>

namespace vg
{
namespace syncroom
{

//==============================================================================
// VocalGzzio v6.4.0 — SYNCROOM 0.0ms 合奏＆配信ガーディアン・アンチハウリングエンジン
//   - 追加遅延 0 サンプル（0.00 ms）完全保証・ヒープ確保ゼロ・ロックゼロ・256バイト以下 L1常駐 O(1) 設計
//   - 合奏バンド抜けポケット（115 Hz 低域カブリタイト化 ＋ 2.85 kHz バンド貫通フォーカス）
//   - Aメロ自動浮上フレーズライダー（-46 dBFS ノイズ凍結ゲート付）
//   - 歌⇔MCトーク自動判別ドライ切替（Auto-MC Talk Dry：喋り出した瞬間 -18 dB 残響自動減衰）
//   - サビ絶対不割 -1.0 dBTP シーリングガード（4点エルミート 4x True-Peak 推定・先読み0サンプル）
//   - [v6.4.0] 0.0ms ハウリング瞬間ノッチ防御（650〜6800 Hz 発振ループ自動捕捉・-22dBノッチ・歌声誤作動ゼロ）
//   - [v6.4.0] 0.0ms イヤモニ・メトロノームクリック音漏れサプレッサ（歌い出し頭欠けゼロで無声時クリックのみ減衰）
//   - [v6.4.0] 合奏相手聴きやすさ「合奏超タイト残響送り」モード
//==============================================================================
class SyncroomBroadcastEngine
{
public:
    enum AutoMcMode : int
    {
        kAutoMcOff  = 0,
        kAutoMcAuto = 1,
        kAutoMcLock = 2
    };

    enum GuardMode : int
    {
        kGuardOff            = 0,
        kGuardStandard       = 1,
        kGuardPartnerTight   = 2,
        kGuardNightFullVoice = 3
    };

    struct Telemetry
    {
        float riderGainDb      { 0.0f };
        float ceilingGrDb      { 0.0f };
        float reverbScale      { 1.0f };
        float howlNotchHz      { 0.0f };
        float howlCutDb        { 0.0f };
        float clickSuppressDb  { 0.0f };
        float nightVoiceLiftDb { 0.0f };
        bool  mcTalkActive     { false };
        bool  howlGuardActive  { false };
    };

    void prepare (double sampleRate) noexcept
    {
        const double srSafe = (sampleRate > 8000.0 && sampleRate <= 384000.0) ? sampleRate : 48000.0;
        fs = static_cast<float> (srSafe);

        fastEnvCoeff   = 1.0f - std::exp (-1.0f / (0.013f * fs)); // 13 ms 音節・クリック復帰・クロスフェード共通
        slowEnvCoeff   = 1.0f - std::exp (-1.0f / (0.165f * fs)); // 165 ms フレーズRMS & 復帰
        mcDuckRelCoeff = 1.0f - std::exp (-1.0f / (0.048f * fs)); // 48 ms 歌唱リバーブ & サビガード復帰

        constexpr float kTwoPi = 6.283185307f;
        lp1700Coeff    = 1.0f - std::exp (-kTwoPi * 1700.0f / fs); // クリック帯域分離用 (声基音500Hzは *0.31f)

        updateFilterCoeffs();
        updateNotchCoeffs (2400.0f);
        reset();
    }

    void reset() noexcept
    {
        hpZ1[0] = hpZ1[1] = hpZ2[0] = hpZ2[1] = 0.0f;
        pkZ1[0] = pkZ1[1] = pkZ2[0] = pkZ2[1] = 0.0f;
        ntZ1[0] = ntZ1[1] = ntZ2[0] = ntZ2[1] = 0.0f;
        lp1700A[0] = lp1700A[1] = lp1700B[0] = lp1700B[1] = 0.0f;
        lp500A = lp500B  = 0.0f;
        bodyLowEnv       = 0.0f;
        hiFastEnv        = 0.0f;
        hiSlowEnv        = 0.0f;
        clickHiGain      = 1.0f;

        prevHiSample     = 0.0f;
        samplesSinceZc   = 0;
        avgPeriodSmp     = 20.0f;
        avgJitter01      = 0.25f;
        howlScoreSec     = 0.0f;
        howlBlend        = 0.0f;
        lockedHowlHz     = 2400.0f;
        coeffUpdateTick  = 0;

        activeBlend      = 0.0f;
        nightVoiceBlend  = 0.0f;
        fastEnv          = 0.0f;
        slowEnv          = 0.0f;
        riderGainLin     = 1.0f;
        reverbScaleSm    = 1.0f;
        zcrSmooth        = 0.0f;
        sustainedSec     = 0.0f;
        singHoldSec      = 0.0f;
        talkEvidence     = 0.0f;
        limEnv           = 0.0f;
        limHoldSamples   = 0;
        tpHistL[0] = tpHistL[1] = tpHistR[0] = tpHistR[1] = 0.0f;
        lastCeilingGrQ   = 0;
        lastClickSuppQ   = 0;
        lastAutoMcMode   = 0;
        prevMonoPos      = true;
        wasAboveSyllable = false;
        mcTalkDetected   = false;
        howlWasLocked    = false;
    }

    float processPreSpace (float* left, float* right, int numSamples,
                           bool syncroomOn, int autoMcMode, float detectedPitchHz,
                           int guardMode = kGuardStandard) noexcept
    {
        if (left == nullptr || numSamples <= 0)
            return 1.0f;

        lastAutoMcMode = static_cast<uint8_t> (std::clamp (autoMcMode, 0, 2));
        const float dt = 1.0f / fs;
        const int   effGuard       = syncroomOn ? guardMode
                                                : ((guardMode == kGuardPartnerTight || guardMode == kGuardNightFullVoice) ? guardMode : kGuardOff);
        const bool  wantNightVoice = (effGuard == kGuardNightFullVoice);
        const float targetBlend    = (syncroomOn || wantNightVoice) ? 1.0f : 0.0f;
        const bool  runSyncDsp     = (syncroomOn || wantNightVoice) || (activeBlend > 1.0e-4f) || (nightVoiceBlend > 1.0e-4f);
        const bool  runGuardDsp    = (effGuard != kGuardOff) || (howlBlend > 1.0e-4f) || (clickHiGain < 0.999f);
        const bool  runAutoMc      = (autoMcMode != kAutoMcOff) || (effGuard == kGuardPartnerTight) || wantNightVoice || (reverbScaleSm < 0.999f);

        if (! runSyncDsp && ! runGuardDsp && ! runAutoMc)
        {
            lastClickSuppQ = 0;
            return 1.0f;
        }

        const bool  pitchVoiced = (detectedPitchHz >= 70.0f && detectedPitchHz <= 1150.0f);
        const float minPeriod   = fs / 6800.0f;
        const float maxPeriod   = fs / 650.0f;
        const float howlAtk     = std::min (0.05f, fastEnvCoeff * 2.2f);
        const float lp500C      = lp1700Coeff * 0.31f;
        float minClickGainBlock = 1.0f;

        for (int n = 0; n < numSamples; ++n)
        {
            float xL = sanitize (left[n]);
            float xR = (right != nullptr) ? sanitize (right[n]) : xL;
            const float monoIn = 0.5f * (xL + xR);
            const float absIn  = std::abs (monoIn);

            fastEnv += fastEnvCoeff * (absIn - fastEnv);
            slowEnv += slowEnvCoeff * (absIn - slowEnv);

            // 2次カスケード低域声基音検出 (<500 Hz, -12dB/oct: 2.6kHzハウリングでの漏れ < 0.04)
            lp500A += lp500C * (monoIn - lp500A);
            lp500B += lp500C * (lp500A - lp500B);
            const float absLow = std::abs (lp500B);
            bodyLowEnv += ((absLow > bodyLowEnv) ? 0.12f : fastEnvCoeff) * (absLow - bodyLowEnv);

            // 2次カスケード高域クリック帯域分離 (>1700 Hz)
            lp1700A[0] += lp1700Coeff * (xL - lp1700A[0]);
            lp1700B[0] += lp1700Coeff * (lp1700A[0] - lp1700B[0]);
            const float hiL = xL - lp1700B[0];
            float hiR = hiL;
            if (right != nullptr)
            {
                lp1700A[1] += lp1700Coeff * (xR - lp1700A[1]);
                lp1700B[1] += lp1700Coeff * (lp1700A[1] - lp1700B[1]);
                hiR = xR - lp1700B[1];
            }
            const float hiMono = 0.5f * (hiL + hiR);
            const float absHi  = std::abs (hiMono);
            // 0.15ms 超高速ピーク捕捉 ＋ 13ms リリースで 6ms メトロノームクリックの2標本目から確実に捕捉
            hiFastEnv += ((absHi > hiFastEnv) ? 0.38f : fastEnvCoeff) * (absHi - hiFastEnv);
            hiSlowEnv += slowEnvCoeff * (absHi - hiSlowEnv);

            // ---- [v6.4.0] A. 0.0ms イヤモニ・メトロノームクリック音漏れサプレッサ ----
            float wantClickGain = 1.0f;
            if (effGuard != kGuardOff)
            {
                const bool noVocalBody = (bodyLowEnv < 0.0038f) && (! pitchVoiced || fastEnv < 0.008f);
                const bool isClickTick = noVocalBody && (hiFastEnv > 0.0022f) && (hiFastEnv < 0.12f)
                                      && (hiFastEnv > 1.65f * hiSlowEnv);
                if (isClickTick)
                    wantClickGain = 0.10f; // 高域クリック成分 -20 dB 抑制 (合成実効 -10〜-13 dB)
            }
            // クリック検知時は即座に閉じ、声の基音が入った瞬間は 0.3ms (係数0.28) で即全開にして歌い出し頭欠けゼロを保証
            const float cgCoeff = (wantClickGain < clickHiGain) ? 0.42f
                                : ((bodyLowEnv >= 0.0038f) ? 0.28f : fastEnvCoeff);
            clickHiGain += cgCoeff * (wantClickGain - clickHiGain);
            if (clickHiGain < 0.999f)
            {
                xL = lp1700B[0] + clickHiGain * hiL;
                if (right != nullptr)
                    xR = lp1700B[1] + clickHiGain * hiR;
                minClickGainBlock = std::min (minClickGainBlock, clickHiGain);
            }

            // ---- [v6.4.0] B. 0.0ms ハウリング瞬間ノッチ防御（650〜6800 Hz 正帰還発振ループ検知） ----
            if (samplesSinceZc < 60000u) ++samplesSinceZc;
            if (prevHiSample <= 0.0f && hiMono > 0.0f)
            {
                const float curPer = static_cast<float> (samplesSinceZc);
                samplesSinceZc = 0;
                if (curPer >= minPeriod && curPer <= maxPeriod && hiFastEnv > 0.025f)
                {
                    const float relDiff = std::abs (curPer - avgPeriodSmp) / std::max (2.0f, avgPeriodSmp);
                    avgPeriodSmp += 0.28f * (curPer - avgPeriodSmp);
                    avgJitter01  += 0.22f * (std::min (1.0f, relDiff) - avgJitter01);
                }
            }
            prevHiSample = hiMono;

            bool howlNow = false;
            if (effGuard != kGuardOff)
            {
                const float lowRatio = bodyLowEnv / (fastEnv + 1.0e-6f);
                const bool  pureRing = (fastEnv > 0.042f) && (hiFastEnv > 0.55f * fastEnv)
                                    && (lowRatio < 0.18f) && (avgJitter01 < 0.025f);
                if (pureRing)
                    howlScoreSec = std::min (0.25f, howlScoreSec + dt);
                else
                    howlScoreSec = std::max (0.0f, howlScoreSec - dt * 2.5f);

                if (howlScoreSec >= 0.015f)
                {
                    howlNow = true;
                    const float estHz = std::clamp (fs / std::max (2.0f, avgPeriodSmp), 650.0f, 6800.0f);
                    if (! howlWasLocked)
                    {
                        lockedHowlHz = estHz;
                        updateNotchCoeffs (lockedHowlHz);
                        howlWasLocked = true;
                    }
                    else
                    {
                        lockedHowlHz += 0.20f * (estHz - lockedHowlHz);
                        if ((++coeffUpdateTick & 15) == 0)
                            updateNotchCoeffs (lockedHowlHz);
                    }
                }
                else if (howlScoreSec <= 0.002f)
                {
                    howlWasLocked = false;
                }
            }
            else
            {
                howlScoreSec  = 0.0f;
                howlWasLocked = false;
            }

            const float wantHowl = howlNow ? 1.0f : 0.0f;
            howlBlend += ((wantHowl > howlBlend) ? howlAtk : slowEnvCoeff) * (wantHowl - howlBlend);
            if (howlBlend > 1.0e-4f)
            {
                const float nL = processBiquad (xL, ntB0, ntB1, ntB2, ntB1, ntA2, ntZ1[0], ntZ2[0]);
                xL = xL + howlBlend * (nL - xL);
                if (right != nullptr)
                {
                    const float nR = processBiquad (xR, ntB0, ntB1, ntB2, ntB1, ntA2, ntZ1[1], ntZ2[1]);
                    xR = xR + howlBlend * (nR - xR);
                }
            }

            const float postMono = 0.5f * (xL + xR);
            const float postAbs  = std::abs (postMono);
            const bool  curPos   = (postMono >= 0.0f);
            const float zc       = (postAbs > 0.004f && curPos != prevMonoPos) ? 1.0f : 0.0f;
            prevMonoPos = curPos;
            zcrSmooth += fastEnvCoeff * (zc - zcrSmooth);

            // ---- 歌⇔MCトーク自動判別 ＆ 合奏超タイト残響送り ----
            float targetRevScale = 1.0f;
            if (autoMcMode == kAutoMcLock)
            {
                mcTalkDetected = true;
                targetRevScale = 0.08f;
            }
            else if (autoMcMode == kAutoMcAuto)
            {
                const bool activeVoice = (fastEnv > 0.0085f);
                const bool steadyVowel = activeVoice && (zcrSmooth < 0.115f) && (fastEnv >= 0.68f * slowEnv);

                if (steadyVowel)
                    sustainedSec = std::min (2.0f, sustainedSec + dt);
                else if (! activeVoice)
                    sustainedSec = std::max (0.0f, sustainedSec - dt * 4.0f);
                else
                    sustainedSec = std::max (0.0f, sustainedSec - dt * 2.2f);

                const bool syllableActive = activeVoice && (fastEnv > 0.78f * slowEnv || slowEnv < 0.015f);
                if (syllableActive && ! wasAboveSyllable)
                {
                    if (singHoldSec <= 0.05f && sustainedSec < 0.16f)
                        talkEvidence = std::min (3.0f, talkEvidence + 0.58f);
                }
                wasAboveSyllable = syllableActive;

                if (activeVoice && zcrSmooth >= 0.12f)
                    talkEvidence = std::min (3.0f, talkEvidence + dt * 4.8f);
                else if (steadyVowel && pitchVoiced)
                    talkEvidence = std::max (0.0f, talkEvidence - dt * 2.4f);
                else
                    talkEvidence = std::max (0.0f, talkEvidence - dt * 0.75f);

                if (sustainedSec >= 0.210f)
                {
                    singHoldSec    = 1.15f;
                    talkEvidence   = 0.0f;
                    mcTalkDetected = false;
                }
                else if (singHoldSec > 0.0f)
                {
                    singHoldSec = std::max (0.0f, singHoldSec - dt);
                    mcTalkDetected = false;
                }
                else if (talkEvidence >= 0.80f)
                {
                    mcTalkDetected = true;
                }
                else if (! activeVoice && slowEnv < 0.0025f && talkEvidence < 0.20f)
                {
                    mcTalkDetected = false;
                }

                targetRevScale = mcTalkDetected ? 0.125f : 1.0f;
            }
            else
            {
                mcTalkDetected = false;
                targetRevScale = 1.0f;
            }

            if (! mcTalkDetected && effGuard == kGuardPartnerTight)
            {
                const bool onsetAttack = (fastEnv > 1.38f * slowEnv) && (fastEnv > 0.015f);
                targetRevScale = std::min (targetRevScale, onsetAttack ? 0.28f : 0.44f);
            }
            else if (! mcTalkDetected && wantNightVoice)
            {
                // 夜間小声増幅時も残響が膨らみすぎてバンド内で滲まないよう適度にタイト化
                targetRevScale = std::min (targetRevScale, 0.72f);
            }

            const float mcC = (targetRevScale < reverbScaleSm) ? (mcDuckRelCoeff * 1.5f) : mcDuckRelCoeff;
            reverbScaleSm += mcC * (targetRevScale - reverbScaleSm);

            // ---- [v6.5.0] 🌙 夜・小声フルボイス倍音復元 ＋ SYNCROOM ポケットEQ ＆ 自動浮上ライダー ----
            const bool isTrueVoiced = (bodyLowEnv > 0.0024f) && (fastEnv > 0.0034f)
                                   && (bodyLowEnv > 0.36f * hiFastEnv) && (howlBlend < 0.20f);
            const float wantNightB  = (wantNightVoice && isTrueVoiced) ? 1.0f : 0.0f;
            nightVoiceBlend += ((wantNightB > nightVoiceBlend) ? (mcDuckRelCoeff * 3.2f) : fastEnvCoeff) * (wantNightB - nightVoiceBlend);

            activeBlend += fastEnvCoeff * (targetBlend - activeBlend);
            if (activeBlend > 1.0e-4f)
            {
                float inExL = xL;
                float inExR = xR;
                if (nightVoiceBlend > 1.0e-4f)
                {
                    // 1) 5cm 超オンマイク近接ボワつき自動トリム (<500 Hz 低域過剰分の軽微な引き算)
                    // 2) 小声で抜け落ちた第2・第3声帯閉鎖倍音 (H2/H3) の非対称偶奇シンセサイズ
                    //    後段の 115 Hz Butterworth HPF (hpB0+hpB1+hpB2==0) が偶数次倍音のDC成分を解析的に100%除去する
                    const float quietBoost = std::clamp ((0.14f - slowEnv) / 0.12f, 0.18f, 1.0f);
                    const float driveNorm  = std::clamp (0.82f / std::max (0.0045f, slowEnv), 1.2f, 48.0f);
                    const float harmAmp    = nightVoiceBlend * quietBoost * std::min (0.24f, std::max (0.004f, slowEnv * 2.15f));

                    const float coreL = xL - 0.28f * lp500B;
                    const float uL    = std::clamp (coreL * driveNorm, -2.2f, 2.2f);
                    const float u2L   = uL * uL;
                    const float evenL = u2L / (1.0f + 0.52f * u2L);
                    const float oddL  = (u2L * uL) / (1.0f + 0.62f * u2L);
                    inExL = (xL - 0.24f * nightVoiceBlend * lp500B) + harmAmp * (0.72f * evenL + 0.64f * oddL);

                    if (right != nullptr)
                    {
                        const float coreR = xR - 0.28f * lp500B;
                        const float uR    = std::clamp (coreR * driveNorm, -2.2f, 2.2f);
                        const float u2R   = uR * uR;
                        const float evenR = u2R / (1.0f + 0.52f * u2R);
                        const float oddR  = (u2R * uR) / (1.0f + 0.62f * u2R);
                        inExR = (xR - 0.24f * nightVoiceBlend * lp500B) + harmAmp * (0.72f * evenR + 0.64f * oddR);
                    }
                    else
                    {
                        inExR = inExL;
                    }
                }

                float yL = processBiquad (inExL, hpB0, hpB1, hpB0, hpA1, hpA2, hpZ1[0], hpZ2[0]);
                yL       = processBiquad (yL,    pkB0, pkB1, pkB2, pkB1, pkA2, pkZ1[0], pkZ2[0]);

                float yR = yL;
                if (right != nullptr)
                {
                    yR = processBiquad (inExR, hpB0, hpB1, hpB0, hpA1, hpA2, hpZ1[1], hpZ2[1]);
                    yR = processBiquad (yR,    pkB0, pkB1, pkB2, pkB1, pkA2, pkZ1[1], pkZ2[1]);
                }

                float targetRider = 1.0f;
                if (wantNightVoice)
                {
                    // 無音・定常ファンヒス時は isTrueVoiced==false で 1.0x (0.0 dB) に凍結し、有声小声のみ最大 +9.5 dB (2.98x) 浮上
                    if (slowEnv > 0.0028f && nightVoiceBlend > 0.05f && howlBlend < 0.25f)
                    {
                        constexpr float kNightTarget = 0.145f;
                        const float rawRatio = kNightTarget / std::max (0.008f, slowEnv);
                        const float gateOpen = std::clamp ((slowEnv - 0.0028f) / 0.0045f, 0.0f, 1.0f) * nightVoiceBlend;
                        const float clamped  = std::clamp (rawRatio, 0.88f, 2.98f);
                        targetRider = 1.0f + gateOpen * (clamped - 1.0f);
                    }
                }
                else if (slowEnv > 0.0050f && howlBlend < 0.25f)
                {
                    constexpr float kTargetEnv = 0.125f;
                    const float rawRatio = kTargetEnv / std::max (0.012f, slowEnv);
                    const float gateOpen = std::clamp ((slowEnv - 0.0050f) / 0.0075f, 0.0f, 1.0f);
                    const float clamped  = std::clamp (rawRatio, 0.87f, 1.48f);
                    targetRider = 1.0f + gateOpen * (clamped - 1.0f);
                }
                const float rc = (targetRider > riderGainLin) ? mcDuckRelCoeff : slowEnvCoeff;
                riderGainLin += rc * (targetRider - riderGainLin);

                yL *= riderGainLin;
                yR *= riderGainLin;

                left[n] = xL + activeBlend * (yL - xL);
                if (right != nullptr)
                    right[n] = xR + activeBlend * (yR - xR);
            }
            else
            {
                riderGainLin = 1.0f;
                left[n] = xL;
                if (right != nullptr)
                    right[n] = xR;
            }
        }

        const float clickDb = (minClickGainBlock < 0.98f)
            ? (-20.0f * std::log10 (std::max (0.08f, minClickGainBlock))) : 0.0f;
        lastClickSuppQ = static_cast<uint16_t> (std::clamp (clickDb * 100.0f, 0.0f, 6000.0f));
        return std::clamp (reverbScaleSm, 0.05f, 1.0f);
    }

    void processPostMixCeiling (float* left, float* right, int numSamples, bool syncroomOn) noexcept
    {
        if (left == nullptr || numSamples <= 0)
            return;

        if (! syncroomOn && activeBlend <= 1.0e-4f)
        {
            limEnv = 0.0f;
            limHoldSamples = 0;
            tpHistL[0] = tpHistL[1] = tpHistR[0] = tpHistR[1] = 0.0f;
            lastCeilingGrQ = 0;
            return;
        }

        constexpr float kCeiling = 0.8912509f;
        constexpr float kKneeThr = 0.7244360f;
        constexpr float kSpan    = kCeiling - kKneeThr;
        const uint16_t holdMax = static_cast<uint16_t> (std::clamp (static_cast<int> (0.010f * fs), 1, 32000));
        float maxGrDb = 0.0f;

        for (int n = 0; n < numSamples; ++n)
        {
            const float curL  = sanitize (left[n]);
            const float nextL = (n + 1 < numSamples) ? sanitize (left[n + 1]) : curL;
            const float tpL   = estimateTruePeak4x (tpHistL[0], tpHistL[1], curL, nextL);
            tpHistL[0] = tpHistL[1];
            tpHistL[1] = curL;

            float pk = tpL;
            float curR = curL;
            if (right != nullptr)
            {
                curR = sanitize (right[n]);
                const float nextR = (n + 1 < numSamples) ? sanitize (right[n + 1]) : curR;
                const float tpR   = estimateTruePeak4x (tpHistR[0], tpHistR[1], curR, nextR);
                tpHistR[0] = tpHistR[1];
                tpHistR[1] = curR;
                pk = std::max (tpL, tpR);
            }

            if (pk >= limEnv)
            {
                limEnv = pk;
                if (pk > kKneeThr)
                    limHoldSamples = holdMax;
            }
            else if (limHoldSamples > 0)
            {
                --limHoldSamples;
            }
            else
            {
                limEnv += mcDuckRelCoeff * (pk - limEnv);
            }

            if (limEnv > kKneeThr)
            {
                const float softTarget = kKneeThr + kSpan * std::tanh ((limEnv - kKneeThr) / kSpan);
                const float rawGain    = std::clamp (softTarget / std::max (softTarget, limEnv), 0.05f, 1.0f);
                const float g          = syncroomOn ? rawGain : (1.0f + activeBlend * (rawGain - 1.0f));
                left[n] = curL * g;
                if (right != nullptr)
                    right[n] = curR * g;

                const float grDb = -20.0f * std::log10 (std::max (0.05f, g));
                if (grDb > maxGrDb)
                    maxGrDb = grDb;
            }

            if (syncroomOn)
            {
                left[n] = std::clamp (left[n], -kCeiling, kCeiling);
                if (right != nullptr)
                    right[n] = std::clamp (right[n], -kCeiling, kCeiling);
            }
        }

        lastCeilingGrQ = static_cast<uint16_t> (std::clamp (maxGrDb * 100.0f, 0.0f, 6000.0f));
    }

    Telemetry getTelemetry() const noexcept
    {
        Telemetry t;
        t.riderGainDb     = (activeBlend > 0.01f)
                          ? (20.0f * std::log10 (std::max (0.1f, 1.0f + activeBlend * (riderGainLin - 1.0f))))
                          : 0.0f;
        t.ceilingGrDb     = static_cast<float> (lastCeilingGrQ) * 0.01f;
        t.reverbScale     = std::clamp (reverbScaleSm, 0.05f, 1.0f);
        t.howlNotchHz     = (howlBlend > 0.05f) ? lockedHowlHz : 0.0f;
        t.howlCutDb       = (howlBlend > 0.02f) ? (22.0f * howlBlend) : 0.0f;
        t.clickSuppressDb  = static_cast<float> (lastClickSuppQ) * 0.01f;
        t.nightVoiceLiftDb = (nightVoiceBlend > 0.02f)
                           ? (std::max (0.0f, t.riderGainDb) + 3.2f * nightVoiceBlend)
                           : 0.0f;
        t.mcTalkActive     = mcTalkDetected && (lastAutoMcMode != 0);
        t.howlGuardActive  = (howlBlend > 0.12f);
        return t;
    }

private:
    static inline float sanitize (float x) noexcept
    {
        return std::isfinite (x) ? x : 0.0f;
    }

    static inline float processBiquad (float x, float b0, float b1, float b2,
                                       float a1, float a2, float& z1, float& z2) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return std::isfinite (y) ? y : 0.0f;
    }

    static inline float estimateTruePeak4x (float x0, float x1, float x2, float x3) noexcept
    {
        float pk = std::max (std::abs (x1), std::abs (x2));
        if (pk < 0.55f)
            return pk;
        const float y25 = -0.0703125f * x0 + 0.8671875f * x1 + 0.2265625f * x2 - 0.0234375f * x3;
        const float y50 = -0.0625000f * x0 + 0.5625000f * x1 + 0.5625000f * x2 - 0.0625000f * x3;
        const float y75 = -0.0234375f * x0 + 0.2265625f * x1 + 0.8671875f * x2 - 0.0703125f * x3;
        pk = std::max (pk, std::abs (y50));
        pk = std::max (pk, std::max (std::abs (y25), std::abs (y75)));
        return pk;
    }

    // Q = 6.5, -22.0 dB サージカル・アンチハウリングカットフィルタ
    void updateNotchCoeffs (float centerHz) noexcept
    {
        constexpr double kPi = 3.14159265358979323846;
        const double srD = static_cast<double> (fs);
        const double fc  = std::clamp (static_cast<double> (centerHz), 650.0, srD * 0.42);
        const double A   = std::pow (10.0, -22.0 / 40.0);
        const double w0  = 2.0 * kPi * fc / srD;
        const double cw  = std::cos (w0);
        const double sw  = std::sin (w0);
        const double alpha = sw / (2.0 * 6.5);
        const double a0  = 1.0 + alpha / A;
        ntB0 = static_cast<float> ((1.0 + alpha * A) / a0);
        ntB1 = static_cast<float> ((-2.0 * cw) / a0);
        ntB2 = static_cast<float> ((1.0 - alpha * A) / a0);
        ntA2 = static_cast<float> ((1.0 - alpha / A) / a0);
    }

    void updateFilterCoeffs() noexcept
    {
        constexpr double kPi = 3.14159265358979323846;
        const double srD = static_cast<double> (fs);
        {
            const double fc = std::min (115.0, srD * 0.20);
            const double w0 = 2.0 * kPi * fc / srD;
            const double cw = std::cos (w0);
            const double sw = std::sin (w0);
            const double alpha = sw / std::sqrt (2.0);
            const double a0 = 1.0 + alpha;
            hpB0 = static_cast<float> (((1.0 + cw) * 0.5) / a0);
            hpB1 = static_cast<float> ((-(1.0 + cw)) / a0);
            hpA1 = static_cast<float> ((-2.0 * cw) / a0);
            hpA2 = static_cast<float> ((1.0 - alpha) / a0);
        }
        {
            const double fc = std::min (2850.0, srD * 0.40);
            const double A  = std::pow (10.0, 2.4 / 40.0);
            const double w0 = 2.0 * kPi * fc / srD;
            const double cw = std::cos (w0);
            const double sw = std::sin (w0);
            const double alpha = sw / (2.0 * 0.82);
            const double a0 = 1.0 + alpha / A;
            pkB0 = static_cast<float> ((1.0 + alpha * A) / a0);
            pkB1 = static_cast<float> ((-2.0 * cw) / a0);
            pkB2 = static_cast<float> ((1.0 - alpha * A) / a0);
            pkA2 = static_cast<float> ((1.0 - alpha / A) / a0);
        }
    }

    // 60 floats (240 bytes) + 5 uint16_t (10 bytes) + 5 bytes flags = 256 bytes <= 256 bytes!
    float  fs { 48000.0f };
    float  fastEnvCoeff { 0.002f }, slowEnvCoeff { 0.0002f }, mcDuckRelCoeff { 0.0005f }, lp1700Coeff { 0.20f };

    float  hpB0 { 1.0f }, hpB1 { 0.0f }, hpA1 { 0.0f }, hpA2 { 0.0f };
    float  pkB0 { 1.0f }, pkB1 { 0.0f }, pkB2 { 0.0f }, pkA2 { 0.0f };
    float  ntB0 { 1.0f }, ntB1 { 0.0f }, ntB2 { 0.0f }, ntA2 { 0.0f };
    float  hpZ1[2] { 0.0f, 0.0f }, hpZ2[2] { 0.0f, 0.0f };
    float  pkZ1[2] { 0.0f, 0.0f }, pkZ2[2] { 0.0f, 0.0f };
    float  ntZ1[2] { 0.0f, 0.0f }, ntZ2[2] { 0.0f, 0.0f };

    float  lp1700A[2] { 0.0f, 0.0f }, lp1700B[2] { 0.0f, 0.0f };
    float  lp500A { 0.0f }, lp500B { 0.0f }, bodyLowEnv { 0.0f };
    float  hiFastEnv { 0.0f }, hiSlowEnv { 0.0f }, clickHiGain { 1.0f };
    float  prevHiSample { 0.0f }, avgPeriodSmp { 20.0f }, avgJitter01 { 0.25f };
    float  howlScoreSec { 0.0f }, howlBlend { 0.0f }, lockedHowlHz { 2400.0f };

    float  activeBlend { 0.0f }, nightVoiceBlend { 0.0f };
    float  fastEnv { 0.0f }, slowEnv { 0.0f };
    float  riderGainLin { 1.0f };
    float  reverbScaleSm { 1.0f };
    float  zcrSmooth { 0.0f };
    float  sustainedSec { 0.0f }, singHoldSec { 0.0f }, talkEvidence { 0.0f };

    float  limEnv { 0.0f };
    float  tpHistL[2] { 0.0f, 0.0f }, tpHistR[2] { 0.0f, 0.0f };

    uint16_t limHoldSamples { 0 }, samplesSinceZc { 0 }, coeffUpdateTick { 0 };
    uint16_t lastCeilingGrQ { 0 }, lastClickSuppQ { 0 };
    uint8_t  lastAutoMcMode { 0 };
    bool     prevMonoPos { true }, wasAboveSyllable { false }, mcTalkDetected { false }, howlWasLocked { false };
};

static_assert (sizeof (SyncroomBroadcastEngine) <= 256,
               "SyncroomBroadcastEngine must fit strictly within 256 bytes (4 L1 cache lines)");

} // namespace syncroom
} // namespace vg
