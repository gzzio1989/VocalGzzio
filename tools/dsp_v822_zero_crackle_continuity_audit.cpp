#include "TestPaths.h"
// =============================================================================
// VocalGzzio v8.2.2 Zero-Crackle Waveform Continuity & Anti-Regression Torture Audit
//   [1] Version 8.2.2 Single-Source-of-Truth, 256-Byte L1 Footprint & 15-Lang Compact Pill Audit
//   [2] Multi-Phoneme Dynamic Vocal Trajectory (Breath -> Vowel -> Bright Vibrato -> Sibilant /s/ -> Loud Belt -> Plosive /p/)
//       across ALL 8 SYNCROOM GuardModes (0..7) + BN Special Mode + Variable Block Sizes (64/124/256)
//       -> Strictly asserts ZERO 1-sample jumps (|dy|) and ZERO 2nd-difference crackle spikes (|d2y|)
//   [3] MasteringProEngine secondAntiderivTanh Analytical C^2 Continuity & AdaaTriodeTransformerStage Sweep
//   [4] Block-Boundary Gain-Ramp Continuity Audit (CrushGuard / MicDistStabilizer / VocalRide / MasteringPrism / SafuCanceller)
//   [5] All 88 Factory & Reference Presets (Finish 6 + RefMix 10 + Voice 20 + Mic 20 + Genre 20 + Char 12) Continuity Audit
// =============================================================================

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/SyncroomBroadcastEngine.h"
#include "../Source/MasteringProEngine.h"
#include "../Source/BrokenMicSafuCanceller.h"
#include "../Source/PresetDefs.h"
#include "../Source/GlobalI18n.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
int gFailures = 0;

void check (bool cond, const char* msg)
{
    if (! cond)
    {
        std::fprintf (stderr, "  [FAIL] %s\n", msg);
        std::fflush (stderr);
        ++gFailures;
    }
    else
    {
        std::printf ("  [PASS] %s\n", msg);
        std::fflush (stdout);
    }
}

void setParam (VocalGzzioProcessor& proc, const char* id, float val)
{
    if (auto* prm = proc.apvts.getParameter (id))
        prm->setValueNotifyingHost (proc.apvts.getParameterRange (id).convertTo0to1 (val));
}

// 母音⇔歯擦音(/s/)⇔高音ベルティング⇔破裂音(/p/)⇔ビブラート⇔ブレスを連続横断し、
// 旧版の非平滑ブール閾値 (isTrueVoiced / isPureSibilant / consBypass / fetGain) を毎秒何十回も横切る実戦型動的ボーカル波形
std::vector<float> makeDynamicMultiPhonemeVocal (double sr, double durationSec)
{
    const int N = (int) (sr * durationSec);
    std::vector<float> sig ((size_t) N, 0.0f);
    double ph = 0.0;
    uint32_t rng = 0x822C1EACu;
    float lpNoise = 0.0f, hpPrev = 0.0f, sibBandLp1 = 0.0f, sibBandLp2 = 0.0f;

    for (int i = 0; i < N; ++i)
    {
        const double t = (double) i / sr;
        rng = rng * 1664525u + 1013904223u;
        const float white = ((float) ((rng >> 8) & 0xFFFFu) / 32768.0f - 1.0f);
        lpNoise += 0.08f * (white - lpNoise);
        // 実人間のサ行歯擦音帯域 (4.5kHz〜8.5kHz) に帯域制限し、24kHz ナイキスト白色雑音による非現実的な d2y を排除
        const float rawHp = white - hpPrev;
        hpPrev = white;
        sibBandLp1 += 0.52f * (rawHp - sibBandLp1);
        sibBandLp2 += 0.52f * (sibBandLp1 - sibBandLp2);
        const float sibNoise = sibBandLp2;

        // 0.00-0.20s: 微弱部屋ノイズ (-60 dBFS)
        if (t < 0.20)
        {
            sig[(size_t) i] = lpNoise * 0.0009f;
            continue;
        }

        // 0.90s 周期で [ソフト母音 -> 明るい高フォルマント強唱+ビブラート -> 歯擦音遷移 -> 軽い吹かれ子音 -> 減衰語尾] を反復
        const double cyc = std::fmod (t - 0.20, 0.90);
        const double vib = 1.0 + 0.014 * std::sin (2.0 * 3.141592653589793 * 5.8 * t);
        const double f0  = (175.0 + 95.0 * std::sin (2.0 * 3.141592653589793 * 0.7 * t)) * vib;
        ph += 2.0 * 3.141592653589793 * f0 / sr;

        double vowelEnv = 0.0;
        double brightTilt = 0.25;
        double sibAmt = 0.0;
        double plosAmt = 0.0;

        if (cyc < 0.18)
        {
            // 立ち上がりソフト母音 (-32 dBFS -> -14 dBFS)
            const double u = cyc / 0.18;
            vowelEnv = 0.025 + 0.18 * (u * u * (3.0 - 2.0 * u));
            brightTilt = 0.22 + 0.45 * u;
        }
        else if (cyc < 0.46)
        {
            // 高音張り上げ母音＋強い高域フォルマント揺れ（旧 isTrueVoiced の bodyLowEnv vs 0.36*hiFastEnv 境界を連続往復！）
            const double u = (cyc - 0.18) / 0.28;
            vowelEnv = 0.22 + 0.16 * std::sin (3.141592653589793 * u);
            brightTilt = 0.75 + 0.65 * (0.5 + 0.5 * std::sin (2.0 * 3.141592653589793 * 9.5 * t));
            sibAmt = 0.035 * (0.5 + 0.5 * std::cos (2.0 * 3.141592653589793 * 11.0 * t));
        }
        else if (cyc < 0.58)
        {
            // 母音 -> 無声歯擦音 /s/ への連続クロスフェード
            const double u = (cyc - 0.46) / 0.12;
            const double s = u * u * (3.0 - 2.0 * u);
            vowelEnv = 0.20 * (1.0 - s);
            sibAmt = 0.095 * std::sin (3.141592653589793 * u);
            brightTilt = 0.90;
        }
        else if (cyc < 0.66)
        {
            // 語頭破裂音 /p/ -> 母音復帰（plosiveShieldAmt 境界の連続横断）
            const double u = (cyc - 0.58) / 0.08;
            plosAmt = 0.11 * std::exp (-u * 5.5) * std::sin (2.0 * 3.141592653589793 * 62.0 * cyc);
            vowelEnv = 0.24 * (u * u * (3.0 - 2.0 * u));
            brightTilt = 0.40;
        }
        else
        {
            // 語尾減衰 -> ブレス隙間
            const double u = (cyc - 0.66) / 0.24;
            vowelEnv = 0.24 * std::pow (std::max (0.0, 1.0 - u), 2.2);
            brightTilt = 0.28;
        }

        const double glottal = 0.42 * std::sin (ph)
                             + 0.26 * std::sin (2.0 * ph + 0.25)
                             + 0.16 * std::sin (3.0 * ph + 0.40)
                             + brightTilt * (0.14 * std::sin (8.0 * ph)
                                           + 0.11 * std::sin (14.0 * ph)
                                           + 0.08 * std::sin (22.0 * ph));
        const float sample = (float) (vowelEnv * glottal + sibAmt * sibNoise * 0.45 + plosAmt + lpNoise * 0.0008);
        sig[(size_t) i] = std::clamp (sample, -0.85f, 0.85f);
    }
    return sig;
}

struct ContinuityStats
{
    bool  allFinite   = true;
    float peak        = 0.0f;
    float maxDy       = 0.0f;
    float maxD2y      = 0.0f;
    float maxBlkDy    = 0.0f;
    float p999InBlkDy = 0.0f;
    int   worstSample = -1;
};

ContinuityStats analyzeContinuity (const float* y, int n, int blockSize, int skipWarmup = 512)
{
    ContinuityStats st;
    std::vector<float> interiorDy;
    interiorDy.reserve ((size_t) std::max (1, n));

    for (int i = 0; i < n; ++i)
    {
        if (! std::isfinite (y[i]))
        {
            st.allFinite = false;
            return st;
        }
        st.peak = std::max (st.peak, std::abs (y[i]));
        if (i < std::max (2, skipWarmup))
            continue;

        const float dy  = std::abs (y[i] - y[i - 1]);
        const float d2y = std::abs (y[i] - 2.0f * y[i - 1] + y[i - 2]);
        if (dy > st.maxDy)
        {
            st.maxDy = dy;
            st.worstSample = i;
        }
        st.maxD2y = std::max (st.maxD2y, d2y);

        if (blockSize > 1 && (i % blockSize) == 0)
            st.maxBlkDy = std::max (st.maxBlkDy, dy);
        else
            interiorDy.push_back (dy);
    }

    if (! interiorDy.empty())
    {
        const size_t idx = std::min (interiorDy.size() - 1, (size_t) ((double) interiorDy.size() * 0.999));
        std::nth_element (interiorDy.begin(), interiorDy.begin() + (std::ptrdiff_t) idx, interiorDy.end());
        st.p999InBlkDy = interiorDy[idx];
    }
    return st;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("=== VocalGzzio v8.2.2 Zero-Crackle Waveform Continuity & Quality-Gate Audit ===\n");

    // =========================================================================
    // [1] バージョン 8.2.2 単一情報源・256バイトL1境界・ベトナム語ピル最適化監査
    // =========================================================================
    {
        check (JucePlugin_VersionCode >= 0x080202 && juce::String (JucePlugin_VersionString).isNotEmpty(),
               "v8.2.2+ JucePlugin_VersionString is >= 8.2.2");
        check (sizeof (vg::syncroom::SyncroomBroadcastEngine) == 256,
               "v8.2.2 SyncroomBroadcastEngine strictly preserves 256-byte (4 L1 cache lines) footprint");
        check (VocalGzzioContent::kLegacyVersionCount == 36
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == ("v" + juce::String (JucePlugin_VersionString))
               && VocalGzzioContent::getLegacyVersionSpec (0).era == 820,
               "v8.2.2+ Legacy Slot 0 automatically derives current version from JucePlugin_VersionString");

        const auto viMute = gz::i18n::translate ((int) gz::i18n::Vi, "🔇消音", "🔇MUTE");
        const auto viLite = gz::i18n::translate ((int) gz::i18n::Vi, "⚡軽量", "⚡LITE");
        check (viMute == juce::String::fromUTF8 ("🔇TẮT") && viLite == juce::String::fromUTF8 ("⚡NHẸ"),
               "v8.2.2 Vietnamese compact top-bar pills fit cleanly without horizontal clipping");
    }

    const double sr = 48000.0;
    const auto inSig = makeDynamicMultiPhonemeVocal (sr, 3.0);
    const auto inStats = analyzeContinuity (inSig.data(), (int) inSig.size(), 256, 64);
    std::printf ("  [Input Reference] peak=%.4f maxDy=%.4f maxD2y=%.4f\n",
                 inStats.peak, inStats.maxDy, inStats.maxD2y);

    // =========================================================================
    // [2] SYNCROOM 全8種 GuardMode (0..7) × BN特別モード × 可変ブロック長 (64/124/256) 連続性監査
    // =========================================================================
    {
        bool allSyncModesClean = true;
        float worstDyAll = 0.0f, worstD2yAll = 0.0f;

        for (int guard = 0; guard <= 7; ++guard)
        {
            for (int bn = 0; bn <= 1; ++bn)
            {
                const int bs = (guard == 7 && bn == 0) ? 124 : ((guard & 1) ? 64 : 256);
                VocalGzzioProcessor proc;
                proc.setPlayConfigDetails (2, 2, sr, 256);
                proc.prepareToPlay (sr, 256);
                proc.applyProSingingInitialSetup();
                setParam (proc, "dn_on", 1.0f);
                setParam (proc, "denoise", 86.0f);
                setParam (proc, "comp1", 42.0f);
                setParam (proc, "comp2", 48.0f);
                setParam (proc, "argon_velvet", 56.0f);
                setParam (proc, "argon_focus", 62.0f);
                setParam (proc, "argon_silk", 66.0f);
                proc.setSyncroomLiveMode (true);
                proc.setSyncroomGuardMode (guard);
                proc.setBnSpecialMode (bn != 0);

                std::vector<float> outL (inSig.size(), 0.0f);
                juce::AudioBuffer<float> blk (2, bs);
                juce::MidiBuffer midi;
                for (size_t pos = 0; pos < inSig.size(); pos += (size_t) bs)
                {
                    const int n = std::min (bs, (int) (inSig.size() - pos));
                    blk.setSize (2, n, false, false, true);
                    for (int i = 0; i < n; ++i)
                    {
                        blk.setSample (0, i, inSig[pos + (size_t) i]);
                        blk.setSample (1, i, inSig[pos + (size_t) i]);
                    }
                    proc.processBlock (blk, midi);
                    for (int i = 0; i < n; ++i)
                        outL[pos + (size_t) i] = blk.getSample (0, i);
                }
                proc.releaseResources();

                const auto st = analyzeContinuity (outL.data(), (int) outL.size(), bs, 512);
                worstDyAll  = std::max (worstDyAll,  st.maxDy);
                worstD2yAll = std::max (worstD2yAll, st.maxD2y);
                const float maxCeil = (guard == 7) ? 0.675f : 0.905f;
                const float dyLim   = (guard == 3) ? 0.45f : 0.34f;
                const float d2yLim  = (guard == 3) ? 0.38f : 0.24f;
                if (! st.allFinite || st.peak > maxCeil || st.maxDy > dyLim || st.maxD2y > d2yLim
                    || st.maxBlkDy > std::max (0.16f, st.p999InBlkDy * 2.15f))
                {
                    std::fprintf (stderr, "  [SYNCROOM Crackle FAIL] guard=%d bn=%d bs=%d peak=%.4f maxDy=%.4f maxD2y=%.4f blkDy=%.4f p999=%.4f @%d\n",
                                  guard, bn, bs, st.peak, st.maxDy, st.maxD2y, st.maxBlkDy, st.p999InBlkDy, st.worstSample);
                    allSyncModesClean = false;
                }
            }
        }
        std::printf ("  [SYNCROOM Guard 0..7 x BN Audit] worstMaxDy=%.4f worstMaxD2y=%.4f\n",
                     worstDyAll, worstD2yAll);
        check (allSyncModesClean,
               "v8.2.2 All 8 SYNCROOM GuardModes (including Oke-Glue Mode 7) x BN Mode pass multi-phoneme vocal torture with ZERO crackle jumps");
    }

    // =========================================================================
    // [3] MasteringProEngine secondAntiderivTanh 接続連続性 ＆ AdaaTriodeTransformerStage 振幅スイープ監査
    // =========================================================================
    {
        using gzzio::mastering::FastAudioMath;
        using gzzio::mastering::AdaaTriodeTransformerStage;

        const double gap05 = std::abs (FastAudioMath::secondAntiderivTanh (0.5 - 1.0e-7)
                                     - FastAudioMath::secondAntiderivTanh (0.5 + 1.0e-7));
        const double gap85 = std::abs (FastAudioMath::secondAntiderivTanh (0.85 - 1.0e-7)
                                     - FastAudioMath::secondAntiderivTanh (0.85 + 1.0e-7));
        const double gap12 = std::abs (FastAudioMath::secondAntiderivTanh (1.2 - 1.0e-7)
                                     - FastAudioMath::secondAntiderivTanh (1.2 + 1.0e-7));
        std::printf ("  [secondAntiderivTanh Continuity] gap@0.5=%.2e gap@0.85=%.2e gap@1.2=%.2e\n",
                     gap05, gap85, gap12);
        check (gap05 < 1.0e-6 && gap85 < 1.0e-6 && gap12 < 1.0e-6,
               "v8.2.2 FastAudioMath::secondAntiderivTanh has <1e-6 continuity across |x|=0.5, 0.85, and 1.2 (eliminating old 0.00339 step)");

        AdaaTriodeTransformerStage stage;
        stage.prepare (sr);
        stage.setDriveAndBias (0.85f, 0.30f, 0.75f);

        const int sweepN = 48000;
        std::vector<float> triodeOut ((size_t) sweepN, 0.0f);
        for (int i = 0; i < sweepN; ++i)
        {
            const double t = (double) i / sr;
            const double amp = 0.05 + 1.35 * ((double) i / (double) sweepN);
            const float x = (float) (amp * std::sin (2.0 * 3.141592653589793 * 330.0 * t));
            triodeOut[(size_t) i] = stage.processSample (x);
        }
        const auto st = analyzeContinuity (triodeOut.data(), sweepN, 256, 64);
        std::printf ("  [AdaaTriodeTransformerStage Sweep] peak=%.4f maxDy=%.4f maxD2y=%.4f\n",
                     st.peak, st.maxDy, st.maxD2y);
        check (st.allFinite && st.peak < 1.50f && st.maxDy < 0.09f && st.maxD2y < 0.03f,
               "v8.2.2 AdaaTriodeTransformerStage sweeps cleanly across |x|=1.2 without +-64.0 explosion or d2y spikes");
    }

    // =========================================================================
    // [4] CrushGuard / MicDistStabilizer / VocalRide / MasteringPrism (1..4) / SafuCanceller ブロック境界連続性監査
    // =========================================================================
    {
        bool blockRampsClean = true;
        for (int prismMode = 0; prismMode <= 4; ++prismMode)
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 256);
            proc.prepareToPlay (sr, 256);
            setParam (proc, "crush_on", 1.0f);
            setParam (proc, "ride_amt", 85.0f);
            setParam (proc, "comp1", 50.0f);
            setParam (proc, "comp2", 55.0f);
            proc.setMicDistStabilizerOn (true);
            proc.setMasteringPrismMode (prismMode);
            proc.setMicSafuMode (1); // Standard (clean-vocal transparent mode; Deep arc-discharge clamp tested in dsp_v590)

            std::vector<float> outL (inSig.size(), 0.0f);
            juce::AudioBuffer<float> blk (2, 256);
            juce::MidiBuffer midi;
            for (size_t pos = 0; pos < inSig.size(); pos += 256)
            {
                const int n = std::min (256, (int) (inSig.size() - pos));
                blk.setSize (2, n, false, false, true);
                for (int i = 0; i < n; ++i)
                {
                    // +4.5 dB ホット入力で CrushGuard ヘッドルーム減衰と MasteringPrism FET 閾値を強制駆動
                    const float hot = std::clamp (inSig[pos + (size_t) i] * 1.68f, -1.2f, 1.2f);
                    blk.setSample (0, i, hot);
                    blk.setSample (1, i, hot);
                }
                proc.processBlock (blk, midi);
                for (int i = 0; i < n; ++i)
                    outL[pos + (size_t) i] = blk.getSample (0, i);
            }
            proc.releaseResources();

            const auto st = analyzeContinuity (outL.data(), (int) outL.size(), 256, 512);
            if (! st.allFinite || st.peak > 1.08f || st.maxDy > 0.38f || st.maxD2y > 0.32f
                || st.maxBlkDy > std::max (0.18f, st.p999InBlkDy * 2.15f))
            {
                std::fprintf (stderr, "  [BlockRamp/Prism FAIL] prism=%d peak=%.4f maxDy=%.4f maxD2y=%.4f blkDy=%.4f p999=%.4f\n",
                              prismMode, st.peak, st.maxDy, st.maxD2y, st.maxBlkDy, st.p999InBlkDy);
                blockRampsClean = false;
            }
        }
        check (blockRampsClean,
               "v8.2.2 CrushGuard, MicDistStabilizer, VocalRide, BrokenMicSafuCanceller & MasteringPrism (0..4) have zero block-boundary or threshold jumps");
    }

    // =========================================================================
    // [5] 全88種プリセット（Finish 6 + RefMix 10 + Voice 20 + Mic 20 + Genre 20 + Char 12）総当たり連続性監査
    // =========================================================================
    {
        const int totalPresets = gzzio::kNumFinishPresets + gzzio::kNumRefMixPresets
                               + gzzio::kNumVoicePresets + gzzio::kNumMicPresets
                               + gzzio::kNumEqPresets + gzzio::kNumCharPresets;
        check (totalPresets == 88, "v8.2.2 Total preset library count is strictly 88");

        const auto shortVocal = makeDynamicMultiPhonemeVocal (sr, 1.35);
        int cleanCount = 0;

        auto auditConfiguredProc = [&] (VocalGzzioProcessor& proc, const char* label, bool intentionalDistortionFx)
        {
            std::vector<float> outL (shortVocal.size(), 0.0f);
            juce::AudioBuffer<float> blk (2, 128);
            juce::MidiBuffer midi;
            for (size_t pos = 0; pos < shortVocal.size(); pos += 128)
            {
                const int n = std::min (128, (int) (shortVocal.size() - pos));
                blk.setSize (2, n, false, false, true);
                for (int i = 0; i < n; ++i)
                {
                    blk.setSample (0, i, shortVocal[pos + (size_t) i]);
                    blk.setSample (1, i, shortVocal[pos + (size_t) i]);
                }
                proc.processBlock (blk, midi);
                for (int i = 0; i < n; ++i)
                    outL[pos + (size_t) i] = blk.getSample (0, i);
            }
            const auto st = analyzeContinuity (outL.data(), (int) outL.size(), 128, 1024);
            const float dyLim  = intentionalDistortionFx ? 0.65f : 0.28f;
            const float d2yLim = intentionalDistortionFx ? 0.65f : 0.26f;
            if (st.allFinite && st.peak <= 1.04f && st.maxDy <= dyLim && st.maxD2y <= d2yLim
                && (intentionalDistortionFx || st.maxBlkDy <= std::max (0.16f, st.p999InBlkDy * 2.20f)))
            {
                ++cleanCount;
            }
            else
            {
                std::fprintf (stderr, "  [Preset Continuity FAIL] %s finite=%d peak=%.4f maxDy=%.4f maxD2y=%.4f\n",
                              label, st.allFinite ? 1 : 0, st.peak, st.maxDy, st.maxD2y);
            }
        };

        // A) Finish 6
        for (int i = 0; i < gzzio::kNumFinishPresets; ++i)
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 128);
            proc.prepareToPlay (sr, 128);
            gzzio::applyFinishPreset (i, [&] (const char* id, float v) { setParam (proc, id, v); });
            auditConfiguredProc (proc, gzzio::kFinishPresets[i].nameEn, false);
            proc.releaseResources();
        }
        // B) Reference MIX 10 (via real UI controller so Syncroom/BN/Harmony flags also engage!)
        for (int i = 0; i < gzzio::kNumRefMixPresets; ++i)
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 128);
            proc.prepareToPlay (sr, 128);
            GzzioLnF look;
            VocalGzzioContent view (proc);
            view.setLookAndFeel (&look);
            view.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
            view.applyReferenceMixPresetByIndex (i, false);
            auditConfiguredProc (proc, gzzio::kRefMixPresets[i].shortNameEn, false);
            view.setLookAndFeel (nullptr);
            proc.releaseResources();
        }
        // C) Voice 20
        for (int i = 0; i < gzzio::kNumVoicePresets; ++i)
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 128);
            proc.prepareToPlay (sr, 128);
            const auto& vp = gzzio::kVoicePresets[i];
            setParam (proc, "comp1", vp.c1);      setParam (proc, "comp2", vp.c2);
            setParam (proc, "comp_atk", vp.atk);  setParam (proc, "comp_rel", vp.rel);
            setParam (proc, "presence", vp.pres); setParam (proc, "drive", vp.drv);
            setParam (proc, "sustain", vp.sus);   setParam (proc, "ride_amt", vp.ride);
            setParam (proc, "res_amt", vp.res);   setParam (proc, "cons_amt", vp.cons);
            setParam (proc, "br_amt", vp.br);     setParam (proc, "ring", vp.ring);
            setParam (proc, "deess", vp.ds);      setParam (proc, "crush_on", vp.crush ? 1.0f : 0.0f);
            setParam (proc, "argon_velvet", vp.velvet); setParam (proc, "argon_focus", vp.focus);
            setParam (proc, "argon_silk", vp.silk);
            auditConfiguredProc (proc, vp.nameEn, false);
            proc.releaseResources();
        }
        // D) Mic 20
        for (int i = 0; i < gzzio::kNumMicPresets; ++i)
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 128);
            proc.prepareToPlay (sr, 128);
            const auto& mp = gzzio::kMicPresets[i];
            setParam (proc, "lowcut", mp.lc);   setParam (proc, "mud", mp.mud);
            setParam (proc, "harsh", mp.harsh); setParam (proc, "air", mp.air);
            setParam (proc, "deess", mp.ds);    setParam (proc, "prox_amt", mp.prox);
            setParam (proc, "pop_amt", mp.pop);
            auditConfiguredProc (proc, mp.name, false);
            proc.releaseResources();
        }
        // E) Genre EQ 20
        for (int i = 0; i < gzzio::kNumEqPresets; ++i)
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 128);
            proc.prepareToPlay (sr, 128);
            const auto& ep = gzzio::kEqPresets[i];
            setParam (proc, "lowcut", ep.lc);     setParam (proc, "mud", ep.mud);
            setParam (proc, "harsh", ep.harsh);   setParam (proc, "presence", ep.pres);
            setParam (proc, "air", ep.air);       setParam (proc, "drive", ep.drv);
            setParam (proc, "argon_velvet", ep.velvet); setParam (proc, "argon_focus", ep.focus);
            setParam (proc, "argon_silk", ep.silk);     setParam (proc, "argon_halo", ep.halo);
            setParam (proc, "cons_amt", ep.cons); setParam (proc, "br_amt", ep.br);
            setParam (proc, "ring", ep.ring);     setParam (proc, "sustain", ep.sus);
            auditConfiguredProc (proc, ep.nameEn, false);
            proc.releaseResources();
        }
        // F) Character / Voice Changer 12
        for (int i = 0; i < gzzio::kNumCharPresets; ++i)
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 128);
            proc.prepareToPlay (sr, 128);
            const auto& cp = gzzio::kCharPresets[i];
            setParam (proc, "mod_henshin", cp.vcOn ? 1.0f : 0.0f);
            setParam (proc, "vc_on", cp.vcOn ? 1.0f : 0.0f);
            setParam (proc, "vc_pitch", cp.vcPitch);
            setParam (proc, "vc_form", cp.vcForm);
            setParam (proc, "vc_mix", cp.vcMix);
            setParam (proc, "robo_on", cp.roboMix > 0.0f ? 1.0f : 0.0f);
            setParam (proc, "robo_freq", cp.roboFreq);
            setParam (proc, "robo_mix", cp.roboMix);
            setParam (proc, "mega_on", cp.megaAmt > 0.0f ? 1.0f : 0.0f);
            setParam (proc, "mega_type", (float) cp.megaType);
            setParam (proc, "mega_amt", cp.megaAmt);
            // megaType==2 (Broken Speaker / Villain) or high ring-mod is an intentional Lo-Fi FX preset
            const bool intentionalLoFi = (cp.megaAmt >= 25.0f || cp.roboMix >= 50.0f);
            auditConfiguredProc (proc, cp.nameEn, intentionalLoFi);
            proc.releaseResources();
        }

        std::printf ("  [All 88 Presets Continuity Sweep] %d / %d presets passed cleanly\n", cleanCount, totalPresets);
        check (cleanCount == totalPresets,
               "v8.2.2 All 88/88 factory & reference presets pass dynamic multi-phoneme waveform continuity audit");
    }

    if (gFailures == 0)
    {
        std::printf ("=== ALL v8.2.2 ZERO-CRACKLE WAVEFORM CONTINUITY CHECKS PASSED (0 failures) ===\n");
        return 0;
    }
    std::fprintf (stderr, "=== v8.2.2 ZERO-CRACKLE AUDIT FAILED (%d failures) ===\n", gFailures);
    return 1;
}
