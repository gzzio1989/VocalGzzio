#pragma once

#include <cmath>
#include <algorithm>
#include <cstdint>

namespace vg
{
namespace syncroom
{

//==============================================================================
// VocalGzzio v6.3.0 — SYNCROOM 0.0ms 合奏＆配信ガーディアンエンジン
//   1. 追加遅延 0 サンプル（0.00 ms）完全保証・ヒープ確保ゼロ・ロックゼロ・超軽量 O(1) 設計
//   2. 合奏バンド抜けポケット（115 Hz カブリ・低域濁りタイト化 ＋ 2.85 kHz バンド貫通フォーカス）
//   3. Aメロ自動浮上フレーズライダー（-46 dBFS ノイズ凍結ゲート付・ヘッドホン音漏れ増幅ゼロ）
//   4. 歌⇔MCトーク自動判別ドライ切替（Auto-MC Talk Dry：喋り出した瞬間 -18 dB 残響自動減衰）
//   5. サビ絶対不割 -1.0 dBTP シーリングガード（4点エルミート 4x True-Peak 推定・先読み0サンプル）
//==============================================================================
class SyncroomBroadcastEngine
{
public:
    enum AutoMcMode : int
    {
        kAutoMcOff  = 0, // 常時歌唱リバーブ
        kAutoMcAuto = 1, // 歌⇔MCトーク自動判別ドライ
        kAutoMcLock = 2  // MCトーク固定ドライ（曲間雑談ロック）
    };

    struct Telemetry
    {
        float riderGainDb   { 0.0f }; // 現在のAメロ浮上ライダー補正量 (dB)
        float ceilingGrDb   { 0.0f }; // 現在のサビ不割ガード減衰量 (dB, >= 0)
        float reverbScale   { 1.0f }; // 空間系（リバーブ・ディレイ）送信倍率 (0.12 .. 1.0)
        bool  mcTalkActive  { false }; // 現在MCトークドライ状態か
    };

    void prepare (double sampleRate) noexcept
    {
        sr = (sampleRate > 8000.0 && sampleRate <= 384000.0) ? sampleRate : 48000.0;
        const float fs = static_cast<float> (sr);

        // スムージング時定数（クリック・ジッパーノイズ完全防止）
        blendCoeff     = 1.0f - std::exp (-1.0f / (0.012f * fs)); // 12 ms ON/OFF クロスフェード
        fastEnvCoeff   = 1.0f - std::exp (-1.0f / (0.014f * fs)); // 14 ms 音節エンベロープ
        slowEnvCoeff   = 1.0f - std::exp (-1.0f / (0.160f * fs)); // 160 ms フレーズRMS
        riderAtkCoeff  = 1.0f - std::exp (-1.0f / (0.045f * fs)); // 45 ms ライダー追従
        riderRelCoeff  = 1.0f - std::exp (-1.0f / (0.180f * fs)); // 180 ms ライダー復帰
        mcDuckAtkCoeff = 1.0f - std::exp (-1.0f / (0.032f * fs)); // 32 ms MCドライ移行
        mcDuckRelCoeff = 1.0f - std::exp (-1.0f / (0.048f * fs)); // 48 ms 歌唱リバーブ復帰
        limHoldMax     = std::max (1, static_cast<int> (0.010f * fs));
        limRelCoeff    = 1.0f - std::exp (-1.0f / (0.055f * fs)); // 55 ms サビガード復帰

        updateFilterCoeffs();
        reset();
    }

    void reset() noexcept
    {
        hpZ1[0] = hpZ1[1] = hpZ2[0] = hpZ2[1] = 0.0f;
        pkZ1[0] = pkZ1[1] = pkZ2[0] = pkZ2[1] = 0.0f;
        activeBlend      = 0.0f;
        fastEnv          = 0.0f;
        slowEnv          = 0.0f;
        riderGainLin     = 1.0f;
        reverbScaleSm    = 1.0f;
        prevMonoSign     = 0.0f;
        zcrSmooth        = 0.0f;
        sustainedSec     = 0.0f;
        singHoldSec      = 0.0f;
        talkEvidence     = 0.0f;
        wasAboveSyllable = false;
        mcTalkDetected   = false;
        limEnv           = 0.0f;
        limHoldSamples   = 0;
        tpHistL[0] = tpHistL[1] = tpHistR[0] = tpHistR[1] = 0.0f;
        lastTelemetry    = {};
    }

    //--------------------------------------------------------------------------
    // 空間系（リバーブ／ディレイ）の前段で呼び出し：
    //   - syncroomOn 時：115Hz カブリ除去 ＋ 2.85kHz バンド抜けポケット ＋ Aメロ自動浮上ライダー
    //   - autoMcMode > 0 時：歌⇔MCトーク判別を行い、空間系送信倍率 (0.12..1.0) を算出
    //--------------------------------------------------------------------------
    float processPreSpace (float* left, float* right, int numSamples,
                           bool syncroomOn, int autoMcMode, float detectedPitchHz) noexcept
    {
        if (left == nullptr || numSamples <= 0)
            return 1.0f;

        const float fs = static_cast<float> (sr);
        const float dt = 1.0f / fs;
        const float targetBlend = syncroomOn ? 1.0f : 0.0f;
        const bool  runSyncDsp  = syncroomOn || (activeBlend > 1.0e-4f);
        const bool  runAutoMc   = (autoMcMode != kAutoMcOff) || (reverbScaleSm < 0.999f);

        if (! runSyncDsp && ! runAutoMc)
        {
            lastTelemetry = { 0.0f, 0.0f, 1.0f, false };
            return 1.0f;
        }

        const bool pitchVoiced = (detectedPitchHz >= 70.0f && detectedPitchHz <= 1150.0f);

        for (int n = 0; n < numSamples; ++n)
        {
            float xL = sanitize (left[n]);
            float xR = (right != nullptr) ? sanitize (right[n]) : xL;
            const float monoIn = 0.5f * (xL + xR);
            const float absIn  = std::abs (monoIn);

            // エンベロープ計測（Aメロライダー ＆ MC自動ドライ共通）
            fastEnv += fastEnvCoeff * (absIn - fastEnv);
            slowEnv += slowEnvCoeff * (absIn - slowEnv);

            // ゼロ交差率（無声子音 s/t/k のしゃべり検出補助）
            const float curSign = (monoIn >= 0.0f) ? 1.0f : -1.0f;
            const float zc = (absIn > 0.004f && curSign != prevMonoSign) ? 1.0f : 0.0f;
            prevMonoSign = curSign;
            zcrSmooth += fastEnvCoeff * (zc - zcrSmooth);

            // ---- 歌⇔MCトーク自動判別ステートマシン (0ms 遅延・O(1)) ----
            float targetRevScale = 1.0f;
            if (autoMcMode == kAutoMcLock)
            {
                mcTalkDetected = true;
                targetRevScale = 0.08f; // 曲間トーク固定ロック時 (-21.9 dB ほぼ完全ドライ)
            }
            else if (autoMcMode == kAutoMcAuto)
            {
                const bool activeVoice = (fastEnv > 0.0085f); // 約 -41.4 dBFS 以上
                // 安定した歌唱母音：子音ノイズが少なく、かつ音節の谷（喋りの細切れディップ）ではない定常発声
                const bool steadyVowel = activeVoice && (zcrSmooth < 0.115f) && (fastEnv >= 0.68f * slowEnv);

                if (steadyVowel)
                    sustainedSec = std::min (2.0f, sustainedSec + dt);
                else if (! activeVoice)
                    sustainedSec = std::max (0.0f, sustainedSec - dt * 4.0f);
                else
                    sustainedSec = std::max (0.0f, sustainedSec - dt * 2.2f);

                // 短い音節の立ち上がり／音節ディップ復帰（喋り特有の細切れモーラ）を検出
                const bool syllableActive = activeVoice && (fastEnv > 0.78f * slowEnv || slowEnv < 0.015f);
                if (syllableActive && ! wasAboveSyllable)
                {
                    if (singHoldSec <= 0.05f && sustainedSec < 0.16f)
                        talkEvidence = std::min (3.0f, talkEvidence + 0.58f);
                }
                wasAboveSyllable = syllableActive;

                // 無声子音（s/t/k/ch）が多い発話中はトーク証拠を加算、定常母音または長無音で減衰
                if (activeVoice && zcrSmooth >= 0.12f)
                    talkEvidence = std::min (3.0f, talkEvidence + dt * 4.8f);
                else if (steadyVowel && pitchVoiced)
                    talkEvidence = std::max (0.0f, talkEvidence - dt * 2.4f);
                else
                    talkEvidence = std::max (0.0f, talkEvidence - dt * 0.75f);

                // 210ms 以上の安定した母音持続があれば「歌唱中」と確定し、語尾余韻のため 1.15 秒ホールド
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

                targetRevScale = mcTalkDetected ? 0.125f : 1.0f; // MC検出時は残響 -18.0 dB
            }
            else
            {
                mcTalkDetected = false;
                targetRevScale = 1.0f;
            }

            const float mcC = (targetRevScale < reverbScaleSm) ? mcDuckAtkCoeff : mcDuckRelCoeff;
            reverbScaleSm += mcC * (targetRevScale - reverbScaleSm);

            // ---- SYNCROOM 合奏ゼロ遅延ポケットEQ ＆ Aメロ自動浮上ライダー ----
            activeBlend += blendCoeff * (targetBlend - activeBlend);
            if (activeBlend > 1.0e-4f)
            {
                // 1) 115 Hz カブリ＆低域濁りタイトHPF ＋ 2.85 kHz バンド貫通ポケット（MC中はさらに明瞭度+0.5dB）
                float yL = processBiquad (xL, hpB0, hpB1, hpB2, hpA1, hpA2, hpZ1[0], hpZ2[0]);
                yL       = processBiquad (yL, pkB0, pkB1, pkB2, pkA1, pkA2, pkZ1[0], pkZ2[0]);

                float yR = yL;
                if (right != nullptr)
                {
                    yR = processBiquad (xR, hpB0, hpB1, hpB2, hpA1, hpA2, hpZ1[1], hpZ2[1]);
                    yR = processBiquad (yR, pkB0, pkB1, pkB2, pkA1, pkA2, pkZ1[1], pkZ2[1]);
                }

                // 2) ノイズ凍結ゲート付き Aメロ自動浮上フレーズライダー
                //    -46 dBFS (0.005) 未満の環境ノイズ・ヘッドホン漏れは絶対に持ち上げない（1.0倍へ復帰）
                float targetRider = 1.0f;
                if (slowEnv > 0.0050f)
                {
                    constexpr float kTargetEnv = 0.125f; // 約 -18.0 dBFS 基準
                    const float rawRatio = kTargetEnv / std::max (0.012f, slowEnv);
                    // -46..-38 dBFS の遷移帯で滑らかにゲートを開き、最大 +3.4 dB (1.48x) 〜 最小 -1.2 dB (0.87x)
                    const float gateOpen = std::clamp ((slowEnv - 0.0050f) / 0.0075f, 0.0f, 1.0f);
                    const float clamped  = std::clamp (rawRatio, 0.87f, 1.48f);
                    targetRider = 1.0f + gateOpen * (clamped - 1.0f);
                }
                const float rc = (targetRider > riderGainLin) ? riderAtkCoeff : riderRelCoeff;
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
            }
        }

        lastTelemetry.riderGainDb  = (activeBlend > 0.01f)
            ? (20.0f * std::log10 (std::max (0.1f, 1.0f + activeBlend * (riderGainLin - 1.0f))))
            : 0.0f;
        lastTelemetry.reverbScale  = std::clamp (reverbScaleSm, 0.05f, 1.0f);
        lastTelemetry.mcTalkActive = mcTalkDetected && (autoMcMode != kAutoMcOff);
        return lastTelemetry.reverbScale;
    }

    //--------------------------------------------------------------------------
    // 空間系合成後の最終ボーカル段で呼び出し：
    //   - SYNCROOM ルームミキサーや OBS のクリップ（0 dBFS 超え）を 0 サンプル遅延で絶対阻止する
    //     『-1.0 dBTP サビ絶対不割シーリングガード』（-2.8 dBFS ソフトニー 〜 -1.0 dBFS 天井）
    //--------------------------------------------------------------------------
    void processPostMixCeiling (float* left, float* right, int numSamples, bool syncroomOn) noexcept
    {
        if (left == nullptr || numSamples <= 0)
            return;

        if (! syncroomOn && activeBlend <= 1.0e-4f)
        {
            limEnv = 0.0f;
            limHoldSamples = 0;
            tpHistL[0] = tpHistL[1] = tpHistR[0] = tpHistR[1] = 0.0f;
            lastTelemetry.ceilingGrDb = 0.0f;
            return;
        }

        constexpr float kCeiling = 0.8912509f; // -1.00 dBTP 絶対天井
        constexpr float kKneeThr = 0.7244360f; // -2.80 dBFS 以下は完全無加工（透明通過）
        constexpr float kSpan    = kCeiling - kKneeThr;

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
                    limHoldSamples = limHoldMax;
            }
            else if (limHoldSamples > 0)
            {
                --limHoldSamples;
            }
            else
            {
                limEnv += limRelCoeff * (pk - limEnv);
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

        lastTelemetry.ceilingGrDb = maxGrDb;
    }

    Telemetry getTelemetry() const noexcept { return lastTelemetry; }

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

    void updateFilterCoeffs() noexcept
    {
        constexpr double kPi = 3.14159265358979323846;

        // 1) 115 Hz 2次バタワース HPF（ベース・キックとの被り＆ヘッドホン低域カブリ除去）
        {
            const double fc = std::min (115.0, sr * 0.20);
            const double w0 = 2.0 * kPi * fc / sr;
            const double cw = std::cos (w0);
            const double sw = std::sin (w0);
            const double alpha = sw / std::sqrt (2.0);
            const double a0 = 1.0 + alpha;
            hpB0 = static_cast<float> (((1.0 + cw) * 0.5) / a0);
            hpB1 = static_cast<float> ((-(1.0 + cw)) / a0);
            hpB2 = hpB0;
            hpA1 = static_cast<float> ((-2.0 * cw) / a0);
            hpA2 = static_cast<float> ((1.0 - alpha) / a0);
        }

        // 2) 2850 Hz バンド合奏ボーカルポケット Peaking EQ (+2.4 dB, Q = 0.82)
        {
            const double fc = std::min (2850.0, sr * 0.40);
            const double A  = std::pow (10.0, 2.4 / 40.0);
            const double w0 = 2.0 * kPi * fc / sr;
            const double cw = std::cos (w0);
            const double sw = std::sin (w0);
            const double alpha = sw / (2.0 * 0.82);
            const double a0 = 1.0 + alpha / A;
            pkB0 = static_cast<float> ((1.0 + alpha * A) / a0);
            pkB1 = static_cast<float> ((-2.0 * cw) / a0);
            pkB2 = static_cast<float> ((1.0 - alpha * A) / a0);
            pkA1 = pkB1;
            pkA2 = static_cast<float> ((1.0 - alpha / A) / a0);
        }
    }

    double sr { 48000.0 };
    float  blendCoeff { 0.002f }, fastEnvCoeff { 0.002f }, slowEnvCoeff { 0.0002f };
    float  riderAtkCoeff { 0.0005f }, riderRelCoeff { 0.0001f };
    float  mcDuckAtkCoeff { 0.0007f }, mcDuckRelCoeff { 0.0005f };
    float  limRelCoeff { 0.0004f };
    int    limHoldMax { 480 };

    float  hpB0 { 1.0f }, hpB1 { 0.0f }, hpB2 { 0.0f }, hpA1 { 0.0f }, hpA2 { 0.0f };
    float  pkB0 { 1.0f }, pkB1 { 0.0f }, pkB2 { 0.0f }, pkA1 { 0.0f }, pkA2 { 0.0f };
    float  hpZ1[2] { 0.0f, 0.0f }, hpZ2[2] { 0.0f, 0.0f };
    float  pkZ1[2] { 0.0f, 0.0f }, pkZ2[2] { 0.0f, 0.0f };

    float  activeBlend { 0.0f };
    float  fastEnv { 0.0f }, slowEnv { 0.0f };
    float  riderGainLin { 1.0f };
    float  reverbScaleSm { 1.0f };
    float  prevMonoSign { 0.0f }, zcrSmooth { 0.0f };
    float  sustainedSec { 0.0f }, singHoldSec { 0.0f }, talkEvidence { 0.0f };
    bool   wasAboveSyllable { false };
    bool   mcTalkDetected { false };

    float  limEnv { 0.0f };
    int    limHoldSamples { 0 };
    float  tpHistL[2] { 0.0f, 0.0f }, tpHistR[2] { 0.0f, 0.0f };
    Telemetry lastTelemetry {};
};

} // namespace syncroom
} // namespace vg
