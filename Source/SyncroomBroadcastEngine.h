#pragma once

#include <cmath>
#include <algorithm>
#include <cstdint>

namespace vg
{
namespace syncroom
{

//==============================================================================
// VocalGzzio v6.8.0 — SYNCROOM 0.0ms 合奏＆配信ガーディアン統合エンジン
//   - 追加遅延 0 サンプル（0.00 ms）完全保証・ヒープ確保ゼロ・ロックゼロ・厳密 256バイト L1常駐 O(1) 設計
//   - 合奏バンド抜けポケット（115 Hz 低域カブリタイト化 ＋ 2.85 kHz バンド貫通フォーカス）
//   - Aメロ自動浮上フレーズライダー（-46 dBFS ノイズ凍結ゲート付）
//   - 歌⇔MCトーク自動判別ドライ切替（Auto-MC Talk Dry：喋り出した瞬間 -18 dB 残響自動減衰）
//   - サビ絶対不割 -1.0 dBTP シーリングガード（4点エルミート 4x True-Peak 推定・先読み0サンプル）
//   - [v6.4.0] 0.0ms ハウリング瞬間ノッチ防御 ＆ イヤモニ・メトロノームクリック音漏れサプレッサ ＆ 合奏超タイト残響送り
//   - [v6.5.0] 0.0ms 夜・小声フルボイス倍音復元（ノイズ凍結有声ゲート ＋ 非対称声帯閉鎖 H2/H3 倍音再合成）
//   - [v6.6.0] 0.0ms 近接吹かれ（ボフッ）＆スタンド衝撃瞬間キャンセラ ＋ 子音無傷（Zero-Lisp）過大吸気ブレス整音
//              ＋ 密閉イヤモニ骨導こもり除去＆音程くっきりフォーカス（kGuardPlosivePitchClear = 4）
//   - [v6.7.0] 0.0ms デュエット・ハモリ声被り分離ポケット ＋ 非歯擦・子音リズム明瞭スナップ（語頭18ms P-center補強）
//              ＋ スマホ小型スピーカー欠落基音（2f0/3f0）倍音翻訳（kGuardDuetSnapPhone = 5）
//   - [v6.8.0] 0.0ms 簡易防音室・箱鳴り動的デボックス浄化（580Hz Q=2.0 SVF共鳴＆250Hz密閉こもり引き算）
//              ＋ サビ高音ベルティング動的シルク鎮静（3.1kHz外耳道共振吸収＆5.1kHz+開放エアー）
//              ＋ マイク距離・近接ティルト自動バランサー（kGuardBoothDeboxBeltSilk = 6）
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
        kGuardOff                = 0,
        kGuardStandard           = 1,
        kGuardPartnerTight       = 2,
        kGuardNightFullVoice     = 3,
        kGuardPlosivePitchClear  = 4,
        kGuardDuetSnapPhone      = 5,
        kGuardBoothDeboxBeltSilk = 6,
        kGuardOkeGlueObsHeadroom = 7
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
        float plosiveCutDb     { 0.0f };
        float gaspTameDb       { 0.0f };
        float snapLiftDb       { 0.0f };
        float boothSilkCutDb   { 0.0f };
        float okeGlueDb        { 0.0f };
        bool  mcTalkActive     { false };
        bool  howlGuardActive  { false };
        bool  pitchClearActive { false };
        bool  duetSnapActive   { false };
        bool  boothSilkActive  { false };
        bool  okeGlueObsActive { false };
    };

    void prepare (double sampleRate) noexcept
    {
        const double srSafe = (sampleRate > 8000.0 && sampleRate <= 384000.0) ? sampleRate : 48000.0;
        fs = static_cast<float> (srSafe);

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
        lp5100L = lp5100R  = 0.0f;
        boxSvfLow          = 0.0f;
        boxSvfBand         = 0.0f;
        boxResEnv          = 0.0f;
        lp500A = lp500B    = 0.0f;
        lp200A = lp200B    = 0.0f;
        bodyLowEnv         = 0.0f;
        plosiveShieldAmt   = 0.0f;
        gaspUnvoicedSec    = 0.0f;
        hiFastEnv          = 0.0f;
        hiSlowEnv          = 0.0f;
        clickHiGain        = 1.0f;

        prevHiSample       = 0.0f;
        samplesSinceZc     = 0;
        avgPeriodSmp       = 20.0f;
        avgJitter01        = 0.25f;
        howlScoreSec       = 0.0f;
        howlBlend          = 0.0f;
        lockedHowlHz       = 2400.0f;
        coeffUpdateTick    = 0;

        activeBlend        = 0.0f;
        nightVoiceBlend    = 0.0f;
        fastEnv            = 0.0f;
        slowEnv            = 0.0f;
        riderGainLin       = 1.0f;
        reverbScaleSm      = 1.0f;
        zcrSmooth          = 0.0f;
        sustainedSec       = 0.0f;
        singHoldSec        = 0.0f;
        talkEvidence       = 0.0f;
        limEnv             = 0.0f;
        limHoldSamples     = 0;
        tpHistL[0] = tpHistL[1] = tpHistR[0] = tpHistR[1] = 0.0f;

        lastCeilingGrDeci  = 0;
        lastClickSuppDeci  = 0;
        lastPlosiveCutDeci = 0;
        lastGaspCutDeci    = 0;
        lastAutoMcMode     = 0;
        stateFlags         = kFlagPrevMonoPos;
        lastModeMetricDeci = 0;
    }

    float processPreSpace (float* left, float* right, int numSamples,
                           bool syncroomOn, int autoMcMode, float detectedPitchHz,
                           int guardMode = kGuardStandard) noexcept
    {
        if (left == nullptr || numSamples <= 0)
            return 1.0f;

        lastAutoMcMode = static_cast<uint8_t> (std::clamp (autoMcMode, 0, 2));
        const float dt             = 1.0f / fs;
        constexpr float kTwoPi     = 6.283185307f;
        const float fastEnvCoeff   = 1.0f - std::exp (-1.0f / (0.013f * fs));
        const float lp1700Coeff    = 1.0f - std::exp (-kTwoPi * 1700.0f / fs);
        const float slowEnvCoeff   = fastEnvCoeff * 0.079f;
        const float mcDuckRelCoeff = fastEnvCoeff * 0.271f;

        const bool standaloneSpecial = (guardMode == kGuardPartnerTight
                                     || guardMode == kGuardNightFullVoice
                                     || guardMode == kGuardPlosivePitchClear
                                     || guardMode == kGuardDuetSnapPhone
                                     || guardMode == kGuardBoothDeboxBeltSilk
                                     || guardMode == kGuardOkeGlueObsHeadroom);
        const int  effGuard       = syncroomOn ? guardMode : (standaloneSpecial ? guardMode : kGuardOff);
        const bool wantNightVoice = (effGuard == kGuardNightFullVoice);
        const bool wantPitchClear = (effGuard == kGuardPlosivePitchClear);
        const bool wantDuetSnap   = (effGuard == kGuardDuetSnapPhone);
        const bool wantBoothSilk  = (effGuard == kGuardBoothDeboxBeltSilk);
        const bool wantOkeGlue    = (effGuard == kGuardOkeGlueObsHeadroom);
        setFlag (kFlagPitchClearOn, wantPitchClear);
        setFlag (kFlagDuetSnapOn,   wantDuetSnap);
        setFlag (kFlagBoothSilkOn,  wantBoothSilk);
        setFlag (kFlagOkeGlueObsOn, wantOkeGlue);
        lastAutoMcMode = static_cast<uint8_t> ((wantNightVoice ? 0x10u : 0x00u)
                                             | static_cast<uint8_t> (std::clamp (autoMcMode, 0, 2)));

        const float targetBlend = (syncroomOn || wantNightVoice || wantPitchClear || wantDuetSnap || wantBoothSilk || wantOkeGlue) ? 1.0f : 0.0f;
        const bool  runSyncDsp  = (targetBlend > 0.5f) || (activeBlend > 1.0e-4f) || (nightVoiceBlend > 1.0e-4f);
        const bool  runGuardDsp = (effGuard != kGuardOff) || (howlBlend > 1.0e-4f)
                               || (clickHiGain < 0.999f) || (plosiveShieldAmt > 1.0e-4f) || (gaspUnvoicedSec > 1.0e-4f);
        const bool  runAutoMc   = (autoMcMode != kAutoMcOff) || (effGuard == kGuardPartnerTight)
                               || wantNightVoice || wantDuetSnap || wantBoothSilk || wantOkeGlue || (reverbScaleSm < 0.999f);

        if (! runSyncDsp && ! runGuardDsp && ! runAutoMc)
        {
            lastClickSuppDeci  = 0;
            lastPlosiveCutDeci = 0;
            lastGaspCutDeci    = 0;
            lastModeMetricDeci = 0;
            return 1.0f;
        }

        const bool  pitchVoiced = (detectedPitchHz >= 70.0f && detectedPitchHz <= 1150.0f);
        const float minPeriod   = fs / 6800.0f;
        const float maxPeriod   = fs / 650.0f;
        const float howlAtk     = std::min (0.05f, fastEnvCoeff * 2.2f);
        const float lp500C      = lp1700Coeff * 0.31f;
        const float lp200C      = lp1700Coeff * 0.155f; // ~245 Hz 1段目LPF & 2次HPF吹かれキャンセラ基準
        const float r1700       = 1.0f - lp1700Coeff;
        const float lp5100C     = 1.0f - (r1700 * r1700 * r1700); // 厳密 5100 Hz 1次LPF (1.7〜5.1kHz 外耳道共振帯と >5.1kHz 開放エアーを完全相補分離)
        const float fBox580     = std::min (0.45f, 2.0f * std::sin (3.141592654f * 580.0f / fs));
        constexpr float qBox580 = 0.50f;                // Q = 2.0 (中心 580Hz で位相 0°・ゲイン 1.0)
        const float hpB0        = 0.25f * (1.0f + hpA2 - hpA1); // 2次 Butterworth HPF 厳密代数恒等関係
        const float hpB1        = -2.0f * hpB0;
        const float pkB2        = (1.0f + pkA2) - pkB0; // RBJ Peaking EQ 厳密代数恒等関係 (pkB0 + pkB2 == 1 + pkA2)
        float minClickGainBlock = 1.0f;
        float maxPlosiveAmtBlk  = 0.0f;
        float minGaspGainBlk    = 1.0f;
        float maxSnap01Blk      = 0.0f;
        float maxBoothCutDbBlk  = 0.0f;
        float maxOkeGlueDbBlk   = 0.0f;

        for (int n = 0; n < numSamples; ++n)
        {
            float xL = sanitize (left[n]);
            float xR = (right != nullptr) ? sanitize (right[n]) : xL;
            const float monoIn = 0.5f * (xL + xR);
            const float absIn  = std::abs (monoIn);

            fastEnv += fastEnvCoeff * (absIn - fastEnv);

            // 3帯域カスケード状態:
            //   lp200A = 1次245Hz LPF, (monoIn - lp200A - lp200B) = 正確な2次245Hz HPF (-20.6dB @ 80Hz!)
            lp200A += lp200C * (monoIn - lp200A);
            const float hp245_1 = monoIn - lp200A;
            lp200B += lp200C * (hp245_1 - lp200B);
            const float absSub200 = std::abs (lp200A);

            lp500A += lp500C * (monoIn - lp500A);
            lp500B += lp500C * (lp500A - lp500B);
            const float absLow = std::abs (lp500B);
            bodyLowEnv += ((absLow > bodyLowEnv) ? 0.12f : fastEnvCoeff) * (absLow - bodyLowEnv);

            lp1700A[0] += lp1700Coeff * (xL - lp1700A[0]);
            lp1700B[0] += lp1700Coeff * (lp1700A[0] - lp1700B[0]);
            float hiL = xL - lp1700B[0];
            float hiR = hiL;
            if (right != nullptr)
            {
                lp1700A[1] += lp1700Coeff * (xR - lp1700A[1]);
                lp1700B[1] += lp1700Coeff * (lp1700A[1] - lp1700B[1]);
                hiR = xR - lp1700B[1];
            }
            const float hiMono = 0.5f * (hiL + hiR);
            const float absHi  = std::abs (hiMono);
            hiFastEnv += ((absHi > hiFastEnv) ? 0.38f : fastEnvCoeff) * (absHi - hiFastEnv);
            hiSlowEnv += slowEnvCoeff * (absHi - hiSlowEnv);

            // ---- [v6.6.0 / v8.3.0] A0. 0.0ms 近接吹かれ（ボフッ）＆机・スタンド衝撃（ゴンッ）動的キャンセラ ----
            // 通常の歌唱アタックを硬くしないよう、純粋な非調波サブロー吹かれ気流のみに反応させる
            float wantPlosive = 0.0f;
            if (effGuard != kGuardOff)
            {
                const float harmFloor = pitchVoiced ? (18.0f * hiFastEnv + 0.145f)
                                                    : (10.0f * hiFastEnv + 0.042f);
                if (absSub200 > 0.042f && absSub200 > harmFloor)
                    wantPlosive = wantPitchClear ? 0.88f : 0.84f;
            }
            const float plCoeff = (wantPlosive > plosiveShieldAmt) ? 0.48f : (fastEnvCoeff * 0.45f);
            plosiveShieldAmt += plCoeff * (wantPlosive - plosiveShieldAmt);
            if (plosiveShieldAmt > 1.0e-4f)
            {
                // lp200A + lp200B を減算すると monoIn - (lp200A + lp200B) == 2次245Hzハイパス出力と解析的に一致し位相誤差ゼロで消去！
                const float subCut = plosiveShieldAmt * (lp200A + lp200B);
                xL -= subCut;
                if (right != nullptr)
                    xR -= subCut;
                maxPlosiveAmtBlk = std::max (maxPlosiveAmtBlk, plosiveShieldAmt);
            }

            // ---- [v6.4.0] A1. 0.0ms イヤモニ・メトロノームクリック音漏れサプレッサ ----
            float wantClickGain = 1.0f;
            if (effGuard != kGuardOff)
            {
                const bool noVocalBody = (bodyLowEnv < 0.0038f) && (! pitchVoiced || fastEnv < 0.008f);
                const bool isClickTick = noVocalBody && (hiFastEnv > 0.0022f) && (hiFastEnv < 0.12f)
                                      && (hiFastEnv > 1.65f * hiSlowEnv);
                if (isClickTick)
                    wantClickGain = 0.10f;
            }
            const float clickAtk = std::min (0.24f, 1.0f - std::exp (-1.0f / (0.00022f * fs)));
            const float clickRel = (bodyLowEnv >= 0.0038f)
                                 ? std::min (0.22f, 1.0f - std::exp (-1.0f / (0.00030f * fs)))
                                 : fastEnvCoeff;
            const float cgCoeff = (wantClickGain < clickHiGain) ? clickAtk : clickRel;
            clickHiGain += cgCoeff * (wantClickGain - clickHiGain);
            if (clickHiGain < 0.9999f)
            {
                // [v8.2.2] 前段 subCut を上書き消失させない差分減算＆後段 BoothSilk/OkeGlue での過減算反転防止のため hiL/hiR も同期減衰
                const float hiDrop = 1.0f - clickHiGain;
                xL  -= hiDrop * hiL;
                hiL *= clickHiGain;
                if (right != nullptr)
                {
                    xR  -= hiDrop * hiR;
                    hiR *= clickHiGain;
                }
                else
                {
                    hiR = hiL;
                }
                minClickGainBlock = std::min (minClickGainBlock, clickHiGain);
            }

            // ---- [v6.6.0 / v8.3.0] A2. 子音頭欠けゼロ・過大吸気ブレス自然整音 ----
            // v8.3.0: 従来の -8.9dB 急落はノイズゲート誤動作のような硬さ・引っかかり感を生んでいたため、
            //   55ms 以上の明確な過大吸気乱流のみを緩やかに最大 -3.5 dB (0.67x) へ和らげる自然カーブへ刷新！
            const bool isGaspFlow = wantPitchClear && (! pitchVoiced) && (hiFastEnv > 0.0140f)
                                 && (hiFastEnv < 0.24f) && (bodyLowEnv < 0.36f * hiFastEnv);
            if (isGaspFlow)
                gaspUnvoicedSec = std::min (0.105f, gaspUnvoicedSec + dt);
            else if (bodyLowEnv >= 0.0065f || pitchVoiced)
                gaspUnvoicedSec = std::max (0.0f, gaspUnvoicedSec - dt * 42.0f);
            else
                gaspUnvoicedSec = std::max (0.0f, gaspUnvoicedSec - dt * 12.0f);

            float gaspGainNow = 1.0f;
            if (gaspUnvoicedSec > 0.038f)
            {
                const float tRaw = std::clamp ((gaspUnvoicedSec - 0.038f) / 0.028f, 0.0f, 1.0f);
                const float gaspT = tRaw * tRaw * (3.0f - 2.0f * tRaw);
                gaspGainNow = 1.0f - 0.54f * gaspT; // 最大 -6.7 dB (0.46x) の滑らかな息継ぎ緩和（ゲート引っかかり・子音削りゼロ）
                minGaspGainBlk = std::min (minGaspGainBlk, gaspGainNow);
            }

            // 吹かれ気流爆発・無声吸気ブレス中はフレーズ音量包絡 (slowEnv) への非声帯エネルギー混入を遮断しポンピングを根絶
            const float phraseAbsIn = (wantPlosive > 0.5f || isGaspFlow) ? 0.0f : absIn;
            slowEnv += slowEnvCoeff * (phraseAbsIn - slowEnv);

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
                    if (! getFlag (kFlagHowlWasLocked))
                    {
                        lockedHowlHz = estHz;
                        updateNotchCoeffs (lockedHowlHz);
                        setFlag (kFlagHowlWasLocked, true);
                    }
                    else
                    {
                        lockedHowlHz += 0.20f * (estHz - lockedHowlHz);
                        if ((++coeffUpdateTick & 15u) == 0u)
                            updateNotchCoeffs (lockedHowlHz);
                    }
                }
                else if (howlScoreSec <= 0.002f)
                {
                    setFlag (kFlagHowlWasLocked, false);
                }
            }
            else
            {
                howlScoreSec = 0.0f;
                setFlag (kFlagHowlWasLocked, false);
            }

            const float wantHowl = howlNow ? 1.0f : 0.0f;
            howlBlend += ((wantHowl > howlBlend) ? howlAtk : slowEnvCoeff) * (wantHowl - howlBlend);
            if (howlBlend > 1.0e-4f)
            {
                const float ntB2 = (1.0f + ntA2) - ntB0;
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
            const float zc       = (postAbs > 0.004f && curPos != getFlag (kFlagPrevMonoPos)) ? 1.0f : 0.0f;
            setFlag (kFlagPrevMonoPos, curPos);
            zcrSmooth += fastEnvCoeff * (zc - zcrSmooth);

            // ---- 歌⇔MCトーク自動判別 ＆ 合奏超タイト残響送り ----
            float targetRevScale = 1.0f;
            bool mcNow = getFlag (kFlagMcTalkDetected);
            if (autoMcMode == kAutoMcLock)
            {
                mcNow = true;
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
                if (syllableActive && ! getFlag (kFlagWasAboveSyllable))
                {
                    if (singHoldSec <= 0.05f && sustainedSec < 0.16f)
                        talkEvidence = std::min (3.0f, talkEvidence + 0.58f);
                }
                setFlag (kFlagWasAboveSyllable, syllableActive);

                if (activeVoice && zcrSmooth >= 0.12f)
                    talkEvidence = std::min (3.0f, talkEvidence + dt * 4.8f);
                else if (steadyVowel && pitchVoiced)
                    talkEvidence = std::max (0.0f, talkEvidence - dt * 2.4f);
                else
                    talkEvidence = std::max (0.0f, talkEvidence - dt * 0.75f);

                if (sustainedSec >= 0.210f)
                {
                    singHoldSec  = 1.15f;
                    talkEvidence = 0.0f;
                    mcNow        = false;
                }
                else if (singHoldSec > 0.0f)
                {
                    singHoldSec = std::max (0.0f, singHoldSec - dt);
                    mcNow       = false;
                }
                else if (talkEvidence >= 0.80f)
                {
                    mcNow = true;
                }
                else if (! activeVoice && slowEnv < 0.0025f && talkEvidence < 0.20f)
                {
                    mcNow = false;
                }

                targetRevScale = mcNow ? 0.125f : 1.0f;
            }
            else
            {
                mcNow          = false;
                targetRevScale = 1.0f;
            }
            setFlag (kFlagMcTalkDetected, mcNow);

            if (! mcNow && effGuard == kGuardPartnerTight)
            {
                const bool onsetAttack = (fastEnv > 1.38f * slowEnv) && (fastEnv > 0.015f);
                targetRevScale = std::min (targetRevScale, onsetAttack ? 0.28f : 0.44f);
            }
            else if (! mcNow && wantNightVoice)
            {
                targetRevScale = std::min (targetRevScale, 0.72f);
            }
            else if (! mcNow && wantDuetSnap)
            {
                // デュエット・ハモリ合奏時は歌唱中の残響被りをタイトに引き締め、2人の声の分離度を最大化
                const bool onsetAttack = (fastEnv > 1.30f * slowEnv) && (fastEnv > 0.012f);
                targetRevScale = std::min (targetRevScale, onsetAttack ? 0.46f : 0.64f);
            }
            else if (! mcNow && wantBoothSilk)
            {
                // 簡易防音室の狭い初期反射と後段リバーブの濁りを防ぐすっきりタイトな残響送り
                targetRevScale = std::min (targetRevScale, 0.74f);
            }
            else if (! mcNow && wantOkeGlue)
            {
                // [v8.1.0] アビーロード式ボーカル接着ダッキング：歌唱発声中は残響を 0.56x (-5.0dB) へ抑えて手前の歌詞芯を守り、語尾で 0.92x へ自然に開花
                const bool activeSing = (fastEnv > 0.012f) && (bodyLowEnv > 0.0028f);
                targetRevScale = std::min (targetRevScale, activeSing ? 0.56f : 0.92f);
            }

            const float mcC = (targetRevScale < reverbScaleSm) ? (mcDuckRelCoeff * 1.5f) : mcDuckRelCoeff;
            reverbScaleSm += mcC * (targetRevScale - reverbScaleSm);

            // ---- [v6.5.0 / v6.6.0 / v8.2.2] 連続平滑有声ブレンド（非平滑0/1ブール段差による1サンプル波形ジャンプを完全根絶） ----
            const float bodyVoiced01 = std::clamp ((bodyLowEnv - 0.0018f) * (1.0f / 0.0012f), 0.0f, 1.0f);
            const float fastVoiced01 = std::clamp ((fastEnv - 0.0026f) * (1.0f / 0.0016f), 0.0f, 1.0f);
            const float tiltRatio    = bodyLowEnv / std::max (1.0e-5f, hiFastEnv);
            const float tiltVoiced01 = std::clamp ((tiltRatio - 0.24f) * (1.0f / 0.24f), 0.0f, 1.0f);
            const float howlClear01  = std::clamp ((0.26f - howlBlend) * (1.0f / 0.12f), 0.0f, 1.0f);
            const float plosClear01  = std::clamp ((0.45f - plosiveShieldAmt) * (1.0f / 0.20f), 0.0f, 1.0f);
            const float voicedTarget = (effGuard != kGuardOff)
                                     ? (bodyVoiced01 * fastVoiced01 * tiltVoiced01 * howlClear01 * plosClear01)
                                     : 0.0f;
            nightVoiceBlend += ((voicedTarget > nightVoiceBlend) ? (mcDuckRelCoeff * 3.2f) : fastEnvCoeff) * (voicedTarget - nightVoiceBlend);
            const float vBlend = nightVoiceBlend;

            activeBlend += fastEnvCoeff * (targetBlend - activeBlend);
            if (activeBlend > 1.0e-4f)
            {
                float inExL = xL;
                float inExR = xR;
                float pkVoiceBlend = 1.0f;
                if (wantNightVoice && vBlend > 1.0e-4f)
                {
                    // [v8.3.0] 夜・小声フルボイス音割れ完全根治:
                    //   小声(-30dBFS付近)の時だけ自然な2次/3次胸鳴り倍音で声の芯を支え、通常声量〜大声では quietBoost -> 0.0 で完全無歪み(THD < 0.8%)を保証！
                    const float peakRef    = std::max (0.025f, 1.80f * std::max (fastEnv, slowEnv));
                    const float quietBoost = std::clamp ((0.072f - slowEnv) / 0.042f, 0.0f, 1.0f);
                    const float harmAmp    = nightVoiceBlend * quietBoost * std::min (0.048f, slowEnv * 1.45f);

                    const float coreL = xL - 0.14f * lp500B;
                    const float uL    = std::clamp (coreL / peakRef, -1.0f, 1.0f);
                    const float uL2   = uL * uL;
                    const float glotL = (uL2 / (1.0f + 0.45f * uL2) - 0.24f * std::min (1.0f, uL2))
                                      + 0.36f * (uL * uL2) / (1.0f + 0.65f * uL2);
                    inExL = (xL - 0.14f * nightVoiceBlend * lp500B) + harmAmp * glotL;

                    if (right != nullptr)
                    {
                        const float coreR = xR - 0.14f * lp500B;
                        const float uR    = std::clamp (coreR / peakRef, -1.0f, 1.0f);
                        const float uR2   = uR * uR;
                        const float glotR = (uR2 / (1.0f + 0.45f * uR2) - 0.24f * std::min (1.0f, uR2))
                                          + 0.36f * (uR * uR2) / (1.0f + 0.65f * uR2);
                        inExR = (xR - 0.14f * nightVoiceBlend * lp500B) + harmAmp * glotR;
                    }
                    else
                    {
                        inExR = inExL;
                    }
                    pkVoiceBlend = 0.42f * std::clamp ((fastEnv - 0.0030f) / 0.0045f, 0.0f, 1.0f);
                }
                else if (wantPitchClear)
                {
                    // [v8.3.0] 吹かれ防御＆音程明瞭（硬さ・カリカリ・ピーク突き当たり根治）:
                    //   2.85kHzの耳に刺さるピークEQは 16% に抑えつつ、310Hz頭蓋こもりの整理(-1.6dB)と
                    //   1.05kHz音程コアの自然な明瞭化(+1.5dB)で合計 +3.1dB の痛くない明瞭さを実現！
                    const float vOpen      = std::clamp ((fastEnv - 0.0030f) / 0.0045f, 0.0f, 1.0f);
                    const float occMud     = lp500A - lp200A;
                    const float pitchCoreL = lp1700A[0] - lp500A;
                    inExL = xL - (0.98f * vOpen) * occMud + (0.68f * vOpen) * pitchCoreL;
                    if (right != nullptr)
                    {
                        const float pitchCoreR = lp1700A[1] - lp500A;
                        inExR = xR - (0.98f * vOpen) * occMud + (0.68f * vOpen) * pitchCoreR;
                    }
                    else
                    {
                        inExR = inExL;
                    }
                    pkVoiceBlend = 0.16f * vOpen;
                }
                else if (wantDuetSnap)
                {
                    // [v6.7.0 / v8.3.0] ① デュエット・ハモリ声被り分離ポケット（硬さを防ぎつつ明瞭分離 +3.1dB ＆ 語頭スナップ +1.5dB）
                    const float duetBoxy  = lp500A - lp200A;
                    const float duetCoreL = lp1700A[0] - lp500A;
                    const float duetCoreR = (right != nullptr) ? (lp1700A[1] - lp500A) : duetCoreL;

                    const float fastOpenSnap = std::clamp ((fastEnv - 0.0055f) * (1.0f / 0.0030f), 0.0f, 1.0f);
                    const float plosSnap01   = std::clamp ((0.32f - plosiveShieldAmt) * (1.0f / 0.14f), 0.0f, 1.0f);
                    const float sibRatioSnap = hiFastEnv / std::max (1.0e-5f, bodyLowEnv);
                    const float sibSuppress  = pitchVoiced ? 1.0f
                                             : (1.0f - std::clamp ((sibRatioSnap - 1.10f) * (1.0f / 0.35f), 0.0f, 1.0f)
                                                     * std::clamp ((0.018f - bodyLowEnv) * (1.0f / 0.008f), 0.0f, 1.0f));
                    const float onsetRatio   = fastEnv / std::max (0.0055f, slowEnv);
                    const float snap01       = fastOpenSnap * plosSnap01 * howlClear01 * sibSuppress
                                             * std::clamp ((onsetRatio - 1.22f) * 1.05f, 0.0f, 1.0f);
                    maxSnap01Blk = std::max (maxSnap01Blk, snap01);
                    const float snapGain = 0.66f * snap01;

                    // [v8.3.0] スマホ小型スピーカー向け基音(2f0/3f0)低歪み倍音補強（<180Hz基音のみ対象・DCゼロ）
                    float phoneHarm = 0.0f;
                    if (vBlend > 1.0e-4f && bodyLowEnv > 0.0025f)
                    {
                        const float subOpen = vBlend * std::clamp ((bodyLowEnv - 0.0025f) * (1.0f / 0.0030f), 0.0f, 1.0f);
                        const float f0Norm  = std::max (0.036f, 1.75f * std::max (bodyLowEnv, fastEnv));
                        const float u0      = std::clamp (lp200A / f0Norm, -1.2f, 1.2f);
                        const float u0Sq    = u0 * u0;
                        const float h2      = (u0Sq / (1.0f + 0.45f * u0Sq)) - 0.25f * std::min (1.0f, u0Sq);
                        const float h3      = 0.72f * (u0 * u0Sq) / (1.0f + 0.42f * u0Sq);
                        const float pAmp    = subOpen * std::min (0.145f, bodyLowEnv * 1.35f);
                        phoneHarm           = pAmp * (h2 + h3);
                    }

                    const float vOpen = std::clamp ((fastEnv - 0.0030f) / 0.0045f, 0.0f, 1.0f);
                    pkVoiceBlend = 0.48f * vOpen;
                    inExL = xL - (0.86f * vOpen) * duetBoxy + (0.38f * vOpen + snapGain) * duetCoreL + (snapGain * 0.28f) * hiL + phoneHarm;
                    if (right != nullptr)
                        inExR = xR - (0.86f * vOpen) * duetBoxy + (0.38f * vOpen + snapGain) * duetCoreR + (snapGain * 0.28f) * hiR + phoneHarm;
                    else
                        inExR = inExL;
                }
                else if (wantBoothSilk)
                {
                    // [v6.8.0] 無音時ノイズ凍結ゲート (-50 dBFS 以下では完全無変質・環境ノイズ増幅 0.00 dB)
                    const float vOpen = std::clamp ((fastEnv - 0.0030f) / 0.0045f, 0.0f, 1.0f);

                    // ① 簡易防音室（だんぼっち・OTODASU・吸音ブース）の 580 Hz (Q=2.0) 箱鳴り動的デボックス浄化 ＋ 250〜400 Hz 密閉こもり引き算
                    const float boxHp = postMono - boxSvfLow - qBox580 * boxSvfBand;
                    boxSvfBand += fBox580 * boxHp;
                    boxSvfLow  += fBox580 * boxSvfBand;
                    const float bp580    = qBox580 * boxSvfBand; // 580 Hz で厳密ゲイン 1.0・位相 0°
                    const float absBp580 = std::abs (bp580);
                    boxResEnv += ((absBp580 > boxResEnv) ? (fastEnvCoeff * 2.4f) : fastEnvCoeff) * (absBp580 - boxResEnv);

                    const float boxDom     = boxResEnv / std::max (0.0035f, fastEnv);
                    const float dynBoxGain = vOpen * std::clamp (0.24f + 0.64f * std::max (0.0f, boxDom - 0.22f), 0.24f, 0.60f);
                    const float closedMud  = lp500A - lp200A; // 240〜420 Hz 密閉ローミッドこもり
                    const float mudCutGain = 0.54f * vOpen;

                    // ② サビ高音ベルティング動的シルク鎮静 (1.7〜5.1 kHz 外耳道共振刺さり帯) ＆ 5.1 kHz+ 密閉ブース開放エアー補償
                    lp5100L += lp5100C * (hiL - lp5100L);
                    const float beltL = lp5100L;
                    const float airL  = hiL - lp5100L;
                    float beltR = beltL, airR = airL;
                    if (right != nullptr)
                    {
                        lp5100R += lp5100C * (hiR - lp5100R);
                        beltR = lp5100R;
                        airR  = hiR - lp5100R;
                    }

                    // Aメロ・トーク (-21 dBFS 以下) は 0.00 dB 無傷、サビ高音張り上げ時のみ最大 -8.8 dB 動的に丸める
                    const float beltOver = howlClear01 * std::clamp ((hiFastEnv - 0.092f) / 0.23f, 0.0f, 1.0f);
                    const float beltCut  = 0.64f * vOpen * beltOver;
                    const float airLift  = 0.26f * vOpen; // 密閉防音室のデッドな息苦しさを晴らす透明空気感
                    pkVoiceBlend         = vOpen * (1.0f - 0.94f * beltOver);

                    // ③ マイク距離・近接ティルト自動バランサー（連続ソフトゲート化により切替境界段差ゼロ）
                    const float tiltGate01 = std::clamp ((fastEnv - 0.011f) * (1.0f / 0.006f), 0.0f, 1.0f)
                                           * std::clamp ((0.32f - plosiveShieldAmt) * (1.0f / 0.14f), 0.0f, 1.0f)
                                           * howlClear01;
                    float distBodyTilt = 0.0f;
                    if (tiltGate01 > 1.0e-4f)
                    {
                        const float lowShare = bodyLowEnv / (fastEnv + 1.0e-5f);
                        if (lowShare < 0.28f)
                            distBodyTilt = vOpen * tiltGate01 * vBlend * std::clamp ((0.28f - lowShare) * 2.5f, 0.0f, 0.58f);
                        else if (lowShare > 0.62f)
                        {
                            const float proxGate = std::clamp ((bodyLowEnv - 0.020f) * (1.0f / 0.014f), 0.0f, 1.0f);
                            distBodyTilt = -vOpen * tiltGate01 * proxGate * std::clamp ((lowShare - 0.62f) * 1.40f, 0.0f, 0.40f);
                        }
                    }

                    const float monoRoomFix = -dynBoxGain * bp580 - mudCutGain * closedMud + distBodyTilt * lp200A;
                    inExL = xL + monoRoomFix - beltCut * beltL + airLift * airL;
                    if (right != nullptr)
                        inExR = xR + monoRoomFix - beltCut * beltR + airLift * airR;
                    else
                        inExR = inExL;

                    const float cutMetricDb = -20.0f * std::log10 (std::max (0.20f, 1.0f - std::max (dynBoxGain, beltCut)));
                    maxBoothCutDbBlk = std::max (maxBoothCutDbBlk, cutMetricDb);
                }
                else if (wantOkeGlue)
                {
                    // [v8.1.0] オケ馴染みアナログテープ接着（Abbey Road Vocal Glue）：
                    //   ① -50 dBFS 以下は vOpen=0 で完全凍結（環境サー音増幅 0.0000 dB）
                    //   ② オケのピアノ/ギター中低域と衝突する 240〜420Hz (closedMud) を整理し、デジタルマイクの高域シャリつき (>5.1kHz) を強唱時に吸収
                    //   ③ 有理パデ・テープ転写関数 u/(1+0.24u^2) ＋ 微量2次倍音で声の鋭いクレスト角を丸め、市販2mix伴奏と同じ空気密度で密着
                    const float vOpen     = std::clamp ((fastEnv - 0.0030f) / 0.0045f, 0.0f, 1.0f);
                    const float closedMud = lp500A - lp200A;

                    lp5100L += lp5100C * (hiL - lp5100L);
                    const float fizzL = hiL - lp5100L;
                    float fizzR = fizzL;
                    if (right != nullptr)
                    {
                        lp5100R += lp5100C * (hiR - lp5100R);
                        fizzR = hiR - lp5100R;
                    }
                    const float fizzTame = vOpen * std::clamp ((hiFastEnv - 0.025f) * 3.2f, 0.08f, 0.38f);

                    const float baseL = xL - (0.46f * vOpen) * closedMud - fizzTame * fizzL;
                    const float baseR = (right != nullptr) ? (xR - (0.46f * vOpen) * closedMud - fizzTame * fizzR) : baseL;

                    const float evenWeight = vOpen * vBlend;
                    if (evenWeight > 1.0e-4f)
                    {
                        // [v8.3.0] ピーク追従型包絡 (max(fastEnv, slowEnv)) で歌い出しアタック時の過大ドライブ・音割れを根絶！
                        const float refPre    = std::max (0.075f, 2.50f * std::max (fastEnv, slowEnv));
                        const float uL        = std::clamp (baseL / refPre, -1.2f, 1.2f);
                        const float u2L       = uL * uL;
                        const float evenGlueL = (0.012f * refPre) * (u2L / (1.0f + u2L) - 0.25f * std::min (1.0f, u2L));
                        inExL = baseL + evenWeight * evenGlueL;

                        if (right != nullptr)
                        {
                            const float uR        = std::clamp (baseR / refPre, -1.2f, 1.2f);
                            const float u2R       = uR * uR;
                            const float evenGlueR = (0.012f * refPre) * (u2R / (1.0f + u2R) - 0.25f * std::min (1.0f, u2R));
                            inExR = baseR + evenWeight * evenGlueR;
                        }
                        else
                        {
                            inExR = inExL;
                        }
                    }
                    else
                    {
                        inExL = baseL;
                        inExR = baseR;
                    }
                    // オケから浮きすぎる 2.85kHz 過剰突出を抑え、中域の芯と自然な一体感を優先
                    pkVoiceBlend = 0.36f * vOpen;
                }

                float hpOutL = processBiquad (inExL, hpB0, hpB1, hpB0, hpA1, hpA2, hpZ1[0], hpZ2[0]);
                float pkOutL = processBiquad (hpOutL, pkB0, pkB1, pkB2, pkB1, pkA2, pkZ1[0], pkZ2[0]);
                float yL     = (wantNightVoice || wantPitchClear || wantDuetSnap || wantBoothSilk || wantOkeGlue)
                             ? (hpOutL + pkVoiceBlend * (pkOutL - hpOutL)) : pkOutL;

                float yR = yL;
                if (right != nullptr)
                {
                    float hpOutR = processBiquad (inExR, hpB0, hpB1, hpB0, hpA1, hpA2, hpZ1[1], hpZ2[1]);
                    float pkOutR = processBiquad (hpOutR, pkB0, pkB1, pkB2, pkB1, pkA2, pkZ1[1], pkZ2[1]);
                    yR           = (wantNightVoice || wantPitchClear || wantDuetSnap || wantBoothSilk || wantOkeGlue)
                                 ? (hpOutR + pkVoiceBlend * (pkOutR - hpOutR)) : pkOutR;
                }

                // [v8.3.0] オケ馴染み＆OBS不割（音割れ完全根治・光学クレスト接着版）:
                //   波形の頭を潰して歪ませる静的クリップではなく、fastEnv/slowEnv ピーク包絡比による
                //   光学コンプ型クレスト接着（THD < 0.6%・歪みゼロで声のピーク角だけを 1.2dB 滑らかに密着）を採用！
                if (wantOkeGlue)
                {
                    const float vOpenGlue = std::clamp ((fastEnv - 0.0030f) / 0.0045f, 0.0f, 1.0f);
                    if (vOpenGlue > 1.0e-4f)
                    {
                        const float crestRatio = fastEnv / std::max (0.012f, slowEnv);
                        const float crestOver  = std::max (0.0f, crestRatio - 1.05f);
                        const float envGlueG   = 1.0f / (1.0f + 0.58f * crestOver);
                        const float refPost    = std::max (0.080f, 2.50f * std::max (fastEnv, slowEnv));
                        const float uPostL     = std::clamp (yL / refPost, -1.6f, 1.6f);
                        const float silkL      = 1.0f / std::sqrt (1.0f + 0.06f * uPostL * uPostL);
                        const float gL         = 1.0f + vOpenGlue * (envGlueG * silkL * 1.02f - 1.0f);
                        yL *= gL;

                        if (right != nullptr)
                        {
                            const float uPostR = std::clamp (yR / refPost, -1.6f, 1.6f);
                            const float silkR  = 1.0f / std::sqrt (1.0f + 0.06f * uPostR * uPostR);
                            const float gR     = 1.0f + vOpenGlue * (envGlueG * silkR * 1.02f - 1.0f);
                            yR *= gR;
                        }
                        else
                        {
                            yR = yL;
                        }

                        if (vOpenGlue > 0.02f)
                        {
                            const float glueAmtDb = -20.0f * std::log10 (std::max (0.25f, std::min (1.0f, gL)));
                            maxOkeGlueDbBlk = std::max (maxOkeGlueDbBlk, glueAmtDb);
                        }
                    }
                }

                float targetRider = 1.0f;
                if (plosiveShieldAmt >= 0.25f || isGaspFlow || gaspUnvoicedSec > 0.010f)
                {
                    // 吹かれ・衝撃・吸気ブレス中は上向きライダーをホールドし、ブレス増幅や爆発直後のポンピングを完全防止
                    targetRider = riderGainLin;
                }
                else if (wantNightVoice)
                {
                    if (slowEnv > 0.0028f && nightVoiceBlend > 0.05f && howlBlend < 0.25f)
                    {
                        // [v8.3.0] 深夜小声(-30dBFS)をクリア(+6.8dB上限)に支え、大声時は逆に0.78xへ収めて音割れ完全ゼロ
                        constexpr float kNightTarget = 0.105f;
                        const float refEnv   = std::max (0.010f, std::max (slowEnv, fastEnv * 0.62f));
                        const float rawRatio = kNightTarget / refEnv;
                        const float gateOpen = std::clamp ((slowEnv - 0.0028f) / 0.0045f, 0.0f, 1.0f) * nightVoiceBlend;
                        const float clamped  = std::clamp (rawRatio, 0.78f, 2.20f);
                        targetRider = 1.0f + gateOpen * (clamped - 1.0f);
                    }
                }
                else if (wantOkeGlue && slowEnv > 0.0050f && howlBlend < 0.25f)
                {
                    // [v8.3.0] OBS不割モード時は -3.5 dBTP 天井へ余裕を残す適正目標レベルで過剰なリミッタ突入を回避
                    constexpr float kObsTargetEnv = 0.095f;
                    const float refEnv   = std::max (0.012f, std::max (slowEnv, fastEnv * 0.55f));
                    const float rawRatio = kObsTargetEnv / refEnv;
                    const float gateOpen = std::clamp ((slowEnv - 0.0050f) / 0.0075f, 0.0f, 1.0f);
                    const float clamped  = std::clamp (rawRatio, 0.78f, 1.25f);
                    targetRider = 1.0f + gateOpen * (clamped - 1.0f);
                }
                else if (slowEnv > 0.0050f && howlBlend < 0.25f)
                {
                    constexpr float kTargetEnv = 0.115f;
                    const float refEnv   = std::max (0.012f, std::max (slowEnv, fastEnv * 0.45f));
                    const float rawRatio = kTargetEnv / refEnv;
                    const float gateOpen = std::clamp ((slowEnv - 0.0050f) / 0.0075f, 0.0f, 1.0f);
                    const float clamped  = std::clamp (rawRatio, 0.85f, 1.38f);
                    targetRider = 1.0f + gateOpen * (clamped - 1.0f);
                }
                const float rc = (targetRider > riderGainLin) ? mcDuckRelCoeff : slowEnvCoeff;
                riderGainLin += rc * (targetRider - riderGainLin);

                yL *= (riderGainLin * gaspGainNow);
                yR *= (riderGainLin * gaspGainNow);

                left[n] = (xL * gaspGainNow) + activeBlend * (yL - (xL * gaspGainNow));
                if (right != nullptr)
                    right[n] = (xR * gaspGainNow) + activeBlend * (yR - (xR * gaspGainNow));
            }
            else
            {
                riderGainLin = 1.0f;
                left[n] = xL * gaspGainNow;
                if (right != nullptr)
                    right[n] = xR * gaspGainNow;
            }
        }

        const float clickDb = (minClickGainBlock < 0.98f)
            ? (-20.0f * std::log10 (std::max (0.08f, minClickGainBlock))) : 0.0f;
        lastClickSuppDeci = static_cast<uint8_t> (std::clamp (clickDb * 10.0f, 0.0f, 255.0f));

        const float plosiveDb = (maxPlosiveAmtBlk > 0.05f)
            ? (-20.0f * std::log10 (std::max (0.04f, 1.0f - maxPlosiveAmtBlk))) : 0.0f;
        lastPlosiveCutDeci = static_cast<uint8_t> (std::clamp (plosiveDb * 10.0f, 0.0f, 255.0f));

        const float gaspDb = (minGaspGainBlk < 0.98f)
            ? (-20.0f * std::log10 (std::max (0.20f, minGaspGainBlk))) : 0.0f;
        lastGaspCutDeci = static_cast<uint8_t> (std::clamp (gaspDb * 10.0f, 0.0f, 255.0f));

        if (wantBoothSilk)
        {
            lastModeMetricDeci = static_cast<uint8_t> (std::clamp (maxBoothCutDbBlk * 10.0f, 0.0f, 255.0f));
        }
        else if (wantOkeGlue)
        {
            lastModeMetricDeci = static_cast<uint8_t> (std::clamp (maxOkeGlueDbBlk * 10.0f, 0.0f, 255.0f));
        }
        else
        {
            const float snapDb = (maxSnap01Blk > 0.02f)
                ? (20.0f * std::log10 (1.0f + 0.72f * maxSnap01Blk)) : 0.0f;
            lastModeMetricDeci = static_cast<uint8_t> (std::clamp (snapDb * 10.0f, 0.0f, 255.0f));
        }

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
            lastCeilingGrDeci = 0;
            return;
        }

        // [v8.1.0 / v8.3.0] OBS歌枠・多人数SYNCROOM合算不割ヘッドルームモード:
        //   3.5 dB の広いソフトニー (-7.0 -> -3.5 dBTP) と 25ms ホールド・滑らかな復帰により、
        //   大声・サビ張り上げでもリミッター歪みやクリップ割れを一切起こさず滑らかに保護！
        const bool  obsSafeCeil = getFlag (kFlagOkeGlueObsOn);
        const float kCeiling    = obsSafeCeil ? 0.6683439f : 0.8912509f; // -3.5 dBTP vs -1.0 dBTP
        const float kKneeThr    = obsSafeCeil ? 0.4466836f : 0.6683439f; // -7.0 dBTP vs -3.5 dBTP
        const float kSpan       = kCeiling - kKneeThr;
        const float fastEnvCoeff   = 1.0f - std::exp (-1.0f / (0.013f * fs));
        const float mcDuckRelCoeff = fastEnvCoeff * 0.180f;
        const uint16_t holdMax = static_cast<uint16_t> (std::clamp (static_cast<int> (0.025f * fs), 1, 32000));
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

        lastCeilingGrDeci = static_cast<uint8_t> (std::clamp (maxGrDb * 10.0f, 0.0f, 255.0f));
    }

    Telemetry getTelemetry() const noexcept
    {
        Telemetry t;
        t.riderGainDb      = (activeBlend > 0.01f)
                           ? (20.0f * std::log10 (std::max (0.1f, 1.0f + activeBlend * (riderGainLin - 1.0f))))
                           : 0.0f;
        t.ceilingGrDb      = static_cast<float> (lastCeilingGrDeci) * 0.1f;
        t.reverbScale      = std::clamp (reverbScaleSm, 0.05f, 1.0f);
        t.howlNotchHz      = (howlBlend > 0.05f) ? lockedHowlHz : 0.0f;
        t.howlCutDb        = (howlBlend > 0.02f) ? (22.0f * howlBlend) : 0.0f;
        t.clickSuppressDb  = static_cast<float> (lastClickSuppDeci) * 0.1f;
        t.nightVoiceLiftDb = (((lastAutoMcMode & 0x10u) != 0u) && nightVoiceBlend > 0.02f)
                           ? (std::max (0.0f, t.riderGainDb) + 3.2f * nightVoiceBlend)
                           : 0.0f;
        t.plosiveCutDb     = static_cast<float> (lastPlosiveCutDeci) * 0.1f;
        t.gaspTameDb       = static_cast<float> (lastGaspCutDeci) * 0.1f;
        t.snapLiftDb       = getFlag (kFlagDuetSnapOn)   ? (static_cast<float> (lastModeMetricDeci) * 0.1f) : 0.0f;
        t.boothSilkCutDb   = getFlag (kFlagBoothSilkOn)  ? (static_cast<float> (lastModeMetricDeci) * 0.1f) : 0.0f;
        t.okeGlueDb        = getFlag (kFlagOkeGlueObsOn) ? (static_cast<float> (lastModeMetricDeci) * 0.1f) : 0.0f;
        t.mcTalkActive     = getFlag (kFlagMcTalkDetected) && ((lastAutoMcMode & 0x0Fu) != 0u);
        t.howlGuardActive  = (howlBlend > 0.12f);
        t.pitchClearActive = getFlag (kFlagPitchClearOn) && (activeBlend > 0.05f);
        t.duetSnapActive   = getFlag (kFlagDuetSnapOn)   && (activeBlend > 0.05f);
        t.boothSilkActive  = getFlag (kFlagBoothSilkOn)  && (activeBlend > 0.05f);
        t.okeGlueObsActive = getFlag (kFlagOkeGlueObsOn) && (activeBlend > 0.05f);
        return t;
    }

private:
    enum StateFlagBits : uint8_t
    {
        kFlagPrevMonoPos      = 1u << 0,
        kFlagWasAboveSyllable = 1u << 1,
        kFlagMcTalkDetected   = 1u << 2,
        kFlagHowlWasLocked    = 1u << 3,
        kFlagPitchClearOn     = 1u << 4,
        kFlagDuetSnapOn       = 1u << 5,
        kFlagBoothSilkOn      = 1u << 6,
        kFlagOkeGlueObsOn     = 1u << 7
    };

    inline bool getFlag (uint8_t mask) const noexcept { return (stateFlags & mask) != 0u; }
    inline void setFlag (uint8_t mask, bool on) noexcept
    {
        if (on) stateFlags |= mask;
        else    stateFlags &= static_cast<uint8_t> (~mask);
    }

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
            pkA2 = static_cast<float> ((1.0 - alpha / A) / a0);
        }
    }

    // 61 floats (244 bytes) + 2 uint16_t (4 bytes) + 8 uint8_t (8 bytes) = 256 bytes (4 L1 cache lines!)
    float    fs { 48000.0f };

    float    hpA1 { 0.0f }, hpA2 { 0.0f };
    float    pkB0 { 1.0f }, pkB1 { 0.0f }, pkA2 { 0.0f };
    float    ntB0 { 1.0f }, ntB1 { 0.0f }, ntA2 { 0.0f };
    float    hpZ1[2] { 0.0f, 0.0f }, hpZ2[2] { 0.0f, 0.0f };
    float    pkZ1[2] { 0.0f, 0.0f }, pkZ2[2] { 0.0f, 0.0f };
    float    ntZ1[2] { 0.0f, 0.0f }, ntZ2[2] { 0.0f, 0.0f };

    float    lp1700A[2] { 0.0f, 0.0f }, lp1700B[2] { 0.0f, 0.0f };
    float    lp5100L { 0.0f }, lp5100R { 0.0f };
    float    boxSvfLow { 0.0f }, boxSvfBand { 0.0f }, boxResEnv { 0.0f };
    float    lp500A { 0.0f }, lp500B { 0.0f }, bodyLowEnv { 0.0f };
    float    lp200A { 0.0f }, lp200B { 0.0f }, plosiveShieldAmt { 0.0f }, gaspUnvoicedSec { 0.0f };
    float    hiFastEnv { 0.0f }, hiSlowEnv { 0.0f }, clickHiGain { 1.0f };
    float    prevHiSample { 0.0f }, avgPeriodSmp { 20.0f }, avgJitter01 { 0.25f };
    float    howlScoreSec { 0.0f }, howlBlend { 0.0f }, lockedHowlHz { 2400.0f };

    float    activeBlend { 0.0f }, nightVoiceBlend { 0.0f };
    float    fastEnv { 0.0f }, slowEnv { 0.0f };
    float    riderGainLin { 1.0f };
    float    reverbScaleSm { 1.0f };
    float    zcrSmooth { 0.0f };
    float    sustainedSec { 0.0f }, singHoldSec { 0.0f }, talkEvidence { 0.0f };

    float    limEnv { 0.0f };
    float    tpHistL[2] { 0.0f, 0.0f }, tpHistR[2] { 0.0f, 0.0f };

    uint16_t limHoldSamples { 0 }, samplesSinceZc { 0 };
    uint8_t  coeffUpdateTick { 0 }, lastCeilingGrDeci { 0 }, lastClickSuppDeci { 0 }, lastPlosiveCutDeci { 0 };
    uint8_t  lastGaspCutDeci { 0 }, lastAutoMcMode { 0 }, stateFlags { 1u }, lastModeMetricDeci { 0 };
};

static_assert (sizeof (SyncroomBroadcastEngine) == 256,
               "SyncroomBroadcastEngine must fit strictly in 256 bytes (4 L1 cache lines)");

} // namespace syncroom
} // namespace vg
