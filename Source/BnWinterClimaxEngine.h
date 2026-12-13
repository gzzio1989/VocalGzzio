#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vg
{
namespace bn
{

//==============================================================================
// VocalGzzio v6.6.0 — 特別版『BNモード』(Winter Ballad Climax 4:15-4:45 Vocal Engine)
//   - 追加遅延 0 サンプル (0.00 ms) 完全保証・ヒープ確保ゼロ・ロックゼロ・厳密 128 bytes (2 L1 cache lines)
//   - ① 落ちサビ 30cm 微熱インティマシー浮上 (-49 dBFS ノイズ凍結ゲート付) ＆ 180Hz 三極管 H2 温感チェスト ＆ 368Hz 濁り整理
//   - ② 高音クライマックス『切ない泣きミックス倍音ブリッジ (1.3kHz)』＆『3.56kHz 喉締めグレア動的ベルベット吸収』
//   - ③ 歌唱中センター直結ドライ (0.62x) ➔ ロングトーン＆語尾で冬の街灯のように咲く空間ブルーム (1.38x)
//==============================================================================
class BnWinterClimaxEngine
{
public:
    struct Telemetry
    {
        float intimacyLiftDb { 0.0f };
        float tearBridgeDb   { 0.0f };
        float glareCushionDb { 0.0f };
        float spatialBloom   { 1.0f };
        bool  active         { false };
    };

    void prepare (double sampleRate) noexcept
    {
        const double srSafe = (sampleRate > 8000.0 && sampleRate <= 384000.0) ? sampleRate : 48000.0;
        fs = static_cast<float> (srSafe);

        // 11 ms 高速包絡（slow = 145 ms = *0.076f を解析導出）
        fastC = 1.0f - std::exp (-1.0f / (0.011f * fs));

        constexpr float kTwoPi = 6.283185307f;
        c125  = 1.0f - std::exp (-kTwoPi * std::min (125.0f,  0.20f * fs) / fs);
        c260  = 1.0f - std::exp (-kTwoPi * std::min (260.0f,  0.25f * fs) / fs);
        c520  = 1.0f - std::exp (-kTwoPi * std::min (520.0f,  0.30f * fs) / fs);
        c2350 = 1.0f - std::exp (-kTwoPi * std::min (2350.0f, 0.38f * fs) / fs);
        c5400 = 1.0f - std::exp (-kTwoPi * std::min (5400.0f, 0.43f * fs) / fs);
        c7800 = 1.0f - std::exp (-kTwoPi * std::min (7800.0f, 0.45f * fs) / fs);

        reset();
    }

    void reset() noexcept
    {
        lp125[0]  = lp125[1]  = 0.0f;
        lp260[0]  = lp260[1]  = 0.0f;
        lp520[0]  = lp520[1]  = 0.0f;
        lp2350[0] = lp2350[1] = 0.0f;
        lp5400[0] = lp5400[1] = 0.0f;
        lp7800[0] = lp7800[1] = 0.0f;
        h2Dc[0]   = h2Dc[1]   = 0.0f;

        activeBlend  = 0.0f;
        fastEnv      = 0.0f;
        slowEnv      = 0.0f;
        tearEnv      = 0.0f;
        glareEnv     = 0.0f;
        intimacyGain = 1.0f;
        glareCutSm   = 0.0f;
        sustainSec   = 0.0f;
        tailBloomSec = 0.0f;
        revScaleSm   = 1.0f;
    }

    // 戻り値: リバーブ空間送りへの乗算ブルーム係数 (子音歌唱中 ~0.62x ➔ ロングトーン＆語尾余韻 ~1.38x)
    float processPreSpace (float* left, float* right, int numSamples, bool bnOn) noexcept
    {
        if (left == nullptr || numSamples <= 0)
            return 1.0f;

        const float targetBlend = bnOn ? 1.0f : 0.0f;
        if (! bnOn && activeBlend <= 1.0e-4f)
        {
            intimacyGain = 1.0f;
            glareCutSm   = 0.0f;
            revScaleSm   = 1.0f;
            return 1.0f;
        }

        const float dt        = 1.0f / fs;
        const float slowC     = fastC * 0.076f; // ~145 ms フレーズ包絡
        const float duckC     = fastC * 0.32f;  // ~34 ms 子音ドライ収束
        const float bloomRelC = fastC * 0.22f;  // ~50 ms ロングトーン＆語尾ホール開花

        for (int n = 0; n < numSamples; ++n)
        {
            const float xL = sanitize (left[n]);
            const float xR = (right != nullptr) ? sanitize (right[n]) : xL;
            const float mono = 0.5f * (xL + xR);
            const float absM = std::abs (mono);

            fastEnv += fastC * (absM - fastEnv);
            slowEnv += slowC * (absM - slowEnv);

            // 1次LPF相補カスケード（中心位相シフト 0.0° で位相濁りゼロの5帯域分解）
            lp125[0]  += c125  * (xL - lp125[0]);
            lp260[0]  += c260  * (xL - lp260[0]);
            lp520[0]  += c520  * (xL - lp520[0]);
            lp2350[0] += c2350 * (xL - lp2350[0]);
            lp5400[0] += c5400 * (xL - lp5400[0]);
            lp7800[0] += c7800 * (xL - lp7800[0]);

            const float chestL = lp260[0]  - lp125[0];  // 180 Hz 微熱チェストボディ
            const float mudL   = lp520[0]  - lp260[0];  // 368 Hz ピアノ・箱鳴りこもり帯域
            const float tearL  = lp2350[0] - lp520[0];  // 1.1〜1.6 kHz 切ない泣きミックス倍音芯
            const float glareL = lp5400[0] - lp2350[0]; // 3.56 kHz 喉締め・耳刺さりグレア帯域
            const float airL   = xL        - lp7800[0]; // 7.8 kHz+ 冬の吐息シルクエアー

            float chestR = chestL, mudR = mudL, tearR = tearL, glareR = glareL, airR = airL;
            if (right != nullptr)
            {
                lp125[1]  += c125  * (xR - lp125[1]);
                lp260[1]  += c260  * (xR - lp260[1]);
                lp520[1]  += c520  * (xR - lp520[1]);
                lp2350[1] += c2350 * (xR - lp2350[1]);
                lp5400[1] += c5400 * (xR - lp5400[1]);
                lp7800[1] += c7800 * (xR - lp7800[1]);

                chestR = lp260[1]  - lp125[1];
                mudR   = lp520[1]  - lp260[1];
                tearR  = lp2350[1] - lp520[1];
                glareR = lp5400[1] - lp2350[1];
                airR   = xR        - lp7800[1];
            }

            const float absTear  = 0.5f * (std::abs (tearL)  + std::abs (tearR));
            const float absGlare = 0.5f * (std::abs (glareL) + std::abs (glareR));
            tearEnv  += fastC * (absTear - tearEnv);
            glareEnv += ((absGlare > glareEnv) ? (fastC * 3.2f) : fastC) * (absGlare - glareEnv);

            // ① 落ちサビ 30cm 微熱インティマシー浮上（-49 dBFS ノイズ凍結ゲートにより無音時のサー音増幅ゼロ！）
            const float gate01  = std::clamp ((slowEnv - 0.0035f) / 0.0045f, 0.0f, 1.0f);
            const float quiet01 = std::clamp ((0.105f - slowEnv) / 0.090f, 0.0f, 1.0f);
            const float wantIntimacy = 1.0f + gate01 * quiet01 * 0.38f; // 最大 +2.80 dB の繊細な落ちサビ手前浮上
            intimacyGain += (fastC * 0.24f) * (wantIntimacy - intimacyGain);

            // ② 高音クライマックス『切ない泣きミックス倍音ブリッジ』＆『3.56kHz 喉締めグレア動的ベルベット吸収』
            const float belt01   = std::clamp ((slowEnv - 0.022f) / 0.120f, 0.0f, 1.0f);
            const float tearLift = (0.34f + 0.56f * belt01) * gate01;

            const float glareExcess  = std::max (0.0f, glareEnv - 0.32f * tearEnv - 0.0020f);
            const float wantGlareCut = std::clamp ((glareExcess / (glareEnv + 0.0045f)) * 1.45f, 0.0f, 1.28f);
            glareCutSm += ((wantGlareCut > glareCutSm) ? (fastC * 3.2f) : (fastC * 0.45f)) * (wantGlareCut - glareCutSm);

            // 非対称三極管 H2 偶数次チェスト温感倍音（DC成分を slowC で除去しヘッドルームと透明感を100%維持）
            const float drv   = std::clamp (0.65f / std::max (0.012f, slowEnv), 1.5f, 24.0f);
            const float h2Amp = std::min (0.16f, slowEnv * 1.35f) * gate01;

            const float uL    = std::clamp (chestL * drv, -1.8f, 1.8f);
            const float raw2L = (uL * uL) / (1.0f + 0.55f * uL * uL);
            h2Dc[0] += slowC * (raw2L - h2Dc[0]);
            const float tubeL = (raw2L - h2Dc[0]) * h2Amp;

            const float airGain = 0.22f + 0.14f * quiet01 * gate01;
            const float yL = xL * intimacyGain
                           + 0.32f * chestL + tubeL
                           - 0.30f * mudL
                           + tearLift * tearL
                           - glareCutSm * glareL
                           + airGain * airL;

            float yR = yL;
            if (right != nullptr)
            {
                const float uR    = std::clamp (chestR * drv, -1.8f, 1.8f);
                const float raw2R = (uR * uR) / (1.0f + 0.55f * uR * uR);
                h2Dc[1] += slowC * (raw2R - h2Dc[1]);
                const float tubeR = (raw2R - h2Dc[1]) * h2Amp;

                yR = xR * intimacyGain
                   + 0.32f * chestR + tubeR
                   - 0.30f * mudR
                   + tearLift * tearR
                   - glareCutSm * glareR
                   + airGain * airR;
            }

            // ③ 歌唱中センター直結ドライ (0.62x) ➔ ロングトーン＆語尾で咲く冬の街灯空間ブルーム (1.38x)
            const bool activeVoice    = (fastEnv > 0.0075f);
            const bool sustainedVowel = activeVoice && (fastEnv >= 0.68f * slowEnv);
            if (sustainedVowel)
            {
                sustainSec = std::min (1.6f, sustainSec + dt);
                if (sustainSec >= 0.15f)
                    tailBloomSec = 0.52f;
            }
            else if (! activeVoice)
            {
                sustainSec   = std::max (0.0f, sustainSec - dt * 5.0f);
                tailBloomSec = std::max (0.0f, tailBloomSec - dt);
            }
            else
            {
                sustainSec = std::max (0.0f, sustainSec - dt * 3.0f);
            }

            float wantRev = 1.0f;
            if (sustainSec >= 0.16f)
            {
                const float clT = std::clamp ((sustainSec - 0.16f) / 0.26f, 0.0f, 1.0f);
                wantRev = 0.90f + 0.48f * clT; // ロングトーン高揚で最大 1.38x 開花
            }
            else if (! activeVoice && tailBloomSec > 0.0f)
            {
                wantRev = 1.00f + 0.38f * (tailBloomSec / 0.52f); // 歌い終わり語尾余韻で 1.38x 開花
            }
            else if (activeVoice)
            {
                wantRev = 0.62f; // 言葉を刻む落ちサビ歌唱中はドライに目の前30cmへ定位
            }

            const float rc = (wantRev < revScaleSm) ? duckC : bloomRelC;
            revScaleSm += rc * (wantRev - revScaleSm);

            activeBlend += fastC * (targetBlend - activeBlend);
            left[n] = xL + activeBlend * (yL - xL);
            if (right != nullptr)
                right[n] = xR + activeBlend * (yR - xR);
        }

        const float effRevScale = 1.0f + activeBlend * (revScaleSm - 1.0f);
        return std::clamp (effRevScale, 0.35f, 1.45f);
    }

    Telemetry getTelemetry() const noexcept
    {
        Telemetry t;
        t.active         = (activeBlend > 0.05f);
        t.intimacyLiftDb = t.active ? (20.0f * std::log10 (std::max (1.0f, 1.0f + activeBlend * (intimacyGain - 1.0f)))) : 0.0f;
        const float belt01 = std::clamp ((slowEnv - 0.024f) / 0.130f, 0.0f, 1.0f);
        const float gate01 = std::clamp ((slowEnv - 0.0035f) / 0.0045f, 0.0f, 1.0f);
        const float tearG  = 1.0f + activeBlend * (0.20f + 0.36f * belt01) * gate01;
        t.tearBridgeDb   = t.active ? (20.0f * std::log10 (std::max (1.0f, tearG))) : 0.0f;
        t.glareCushionDb = (t.active && glareCutSm > 0.01f)
                         ? (-20.0f * std::log10 (std::max (0.35f, 1.0f - activeBlend * glareCutSm))) : 0.0f;
        t.spatialBloom   = 1.0f + activeBlend * (revScaleSm - 1.0f);
        return t;
    }

private:
    static inline float sanitize (float x) noexcept
    {
        return std::isfinite (x) ? x : 0.0f;
    }

    // 32 floats * 4 bytes = 厳密 128 bytes (2 L1 キャッシュライン!)
    float fs { 48000.0f }, fastC { 0.002f };
    float c125 { 0.016f }, c260 { 0.033f }, c520 { 0.066f }, c2350 { 0.265f }, c5400 { 0.506f }, c7800 { 0.640f };

    float lp125[2]  { 0.0f, 0.0f }, lp260[2]  { 0.0f, 0.0f }, lp520[2]  { 0.0f, 0.0f };
    float lp2350[2] { 0.0f, 0.0f }, lp5400[2] { 0.0f, 0.0f }, lp7800[2] { 0.0f, 0.0f };
    float h2Dc[2]   { 0.0f, 0.0f };

    float activeBlend  { 0.0f }, fastEnv { 0.0f }, slowEnv { 0.0f }, tearEnv { 0.0f }, glareEnv { 0.0f };
    float intimacyGain { 1.0f }, glareCutSm { 0.0f }, sustainSec { 0.0f }, tailBloomSec { 0.0f }, revScaleSm { 1.0f };
};

static_assert (sizeof (BnWinterClimaxEngine) <= 128,
               "BnWinterClimaxEngine must fit strictly within 128 bytes (2 L1 cache lines)");

} // namespace bn
} // namespace vg
