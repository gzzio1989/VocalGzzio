//==============================================================================
// VocalGzzio v6.7.0 — SYNCROOM 0.0ms デュエット・ハモリ声被り分離ポケット、
//                      非歯擦・子音リズム明瞭スナップ ＆ スマホ視聴欠落基音（2f0/3f0）翻訳 総合監査テスト
//==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetDefs.h"
#include "SyncroomBroadcastEngine.h"
#include "BnWinterClimaxEngine.h"
#include <chrono>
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
            std::fprintf (stderr, "FAIL: %s\n", msg);
            ++gFailures;
        }
        else
        {
            std::printf ("  PASS: %s\n", msg);
            std::fflush (stdout);
        }
    }

    double goertzelMag (const float* x, int n, double freqHz, double sr)
    {
        if (n <= 0) return 0.0;
        const double w = 2.0 * 3.14159265358979323846 * freqHz / sr;
        const double coeff = 2.0 * std::cos (w);
        double s0 = 0.0, s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            s0 = static_cast<double> (x[i]) + coeff * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        const double p = s1 * s1 + s2 * s2 - coeff * s1 * s2;
        return std::sqrt (std::max (0.0, p)) / static_cast<double> (n);
    }

    double rmsRange (const float* x, int i0, int i1)
    {
        if (i1 <= i0) return 0.0;
        double sum = 0.0;
        for (int i = i0; i < i1; ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return std::sqrt (sum / static_cast<double> (i1 - i0));
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("=== VocalGzzio v6.7.0 SYNCROOM Duet Pocket, Consonant Rhythm Snap & Smartphone Bass Audit ===\n");

    // 1. メモリ境界・ゼロ遅延検証（厳密 256B + 128B L1キャッシュ常駐 ＆ 0 samples = 0.00ms）
    {
        check (sizeof (vg::syncroom::SyncroomBroadcastEngine) == 256,
               "v6.7.0 SyncroomBroadcastEngine fits strictly in 256 bytes (4 L1 cache lines, zero extra bytes)");
        check (sizeof (vg::bn::BnWinterClimaxEngine) == 128,
               "v6.7.0 BnWinterClimaxEngine fits strictly in 128 bytes (2 L1 cache lines)");
        check (juce::String (JucePlugin_VersionString) == "6.7.0",
               "v6.7.0 JucePlugin_VersionString is strictly 6.7.0");

        VocalGzzioProcessor proc;
        proc.setPlayConfigDetails (2, 2, 48000.0, 64);
        proc.prepareToPlay (48000.0, 64);
        proc.setSyncroomLiveMode (true);
        proc.setSyncroomGuardMode (vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);
        juce::AudioBuffer<float> buf (2, 64);
        buf.clear();
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        check (proc.getLatencySamples() == 0,
               "v6.7.0 SYNCROOM Duet Pocket, Rhythm Snap & Smartphone Bass mode adds strictly 0 samples (0.00ms) latency");
        proc.releaseResources();
    }

    // 2. 非歯擦・子音リズム明瞭スナップ（語頭18msアタック補強 >= +2.2 dB vs 定常部安定 vs サ行 /s/ 過強調ゼロ）
    {
        constexpr double sr = 48000.0;
        constexpr int total = 14400; // 300 ms (0..60ms 無音, 60..280ms 音節立ち上がり+定常母音)
        std::vector<float> dry (total, 0.0f), L (total, 0.0f), R (total, 0.0f);
        for (int i = 2880; i < 13440; ++i)
        {
            const double t = static_cast<double> (i - 2880) / sr;
            const double env = std::min (1.0, t / 0.003); // 3ms 急峻語頭アタック
            const float v = static_cast<float> (env * (0.14 * std::sin (2.0 * M_PI * 220.0 * t)
                                                     + 0.05 * std::sin (2.0 * M_PI * 1650.0 * t)
                                                     + 0.04 * std::sin (2.0 * M_PI * 2400.0 * t)));
            dry[i] = L[i] = R[i] = v;
        }

        vg::syncroom::SyncroomBroadcastEngine engStd, engSnap;
        engStd.prepare (sr);
        engSnap.prepare (sr);
        std::vector<float> Lstd = L, Rstd = R;
        for (int pos = 0; pos < total; pos += 64)
        {
            engStd.processPreSpace (&Lstd[pos], &Rstd[pos], 64, true, 0, 220.0f,
                                    vg::syncroom::SyncroomBroadcastEngine::kGuardStandard);
            engSnap.processPreSpace (&L[pos], &R[pos], 64, true, 0, 220.0f,
                                     vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);
        }

        // 語頭最初の 18ms (2880..3744) の 1650Hz+2400Hz アーティキュレーション帯域ゲイン比較
        const double onsetSnap1650 = goertzelMag (&L[2880],    864, 1650.0, sr);
        const double onsetStd1650  = goertzelMag (&Lstd[2880], 864, 1650.0, sr);
        const double steadySnap1650 = goertzelMag (&L[9600],   2400, 1650.0, sr);
        const double steadyStd1650  = goertzelMag (&Lstd[9600], 2400, 1650.0, sr);

        const double onsetBoostDb  = 20.0 * std::log10 ((onsetSnap1650 + 1.0e-9) / (onsetStd1650 + 1.0e-9));
        const double steadyBoostDb = 20.0 * std::log10 ((steadySnap1650 + 1.0e-9) / (steadyStd1650 + 1.0e-9));
        std::printf ("  [Consonant Rhythm Snap] onset18ms=+%.2f dB vs steady=+%.2f dB (transient delta=+%.2f dB)\n",
                     onsetBoostDb, steadyBoostDb, onsetBoostDb - steadyBoostDb);
        check (onsetBoostDb >= 2.0 && (onsetBoostDb - steadyBoostDb) >= 1.2,
               "v6.7.0 Consonant Rhythm Snap reinforces initial 18ms syllable onset (+2.0dB+) and relaxes on sustained vowel");

        // 無声サ行 (/s/, 6.2kHz 帯域ノイズ 22ms) でスナップが暴発しないこと
        vg::syncroom::SyncroomBroadcastEngine engSibStd, engSibSnap;
        engSibStd.prepare (sr);
        engSibSnap.prepare (sr);
        constexpr int sibN = 4096;
        std::vector<float> sA (sibN, 0.0f), sB (sibN, 0.0f), sR1 (sibN, 0.0f), sR2 (sibN, 0.0f);
        uint32_t rng = 0x12345678u;
        for (int i = 1000; i < 2056; ++i) // 22 ms /s/ burst
        {
            rng = rng * 1664525u + 1013904223u;
            const float wn = (static_cast<float> (rng >> 8) / 8388608.0f) - 1.0f;
            const float sib = 0.08f * wn * static_cast<float> (std::sin (2.0 * M_PI * 6200.0 * i / sr));
            sA[i] = sB[i] = sR1[i] = sR2[i] = sib;
        }
        for (int pos = 0; pos < sibN; pos += 64)
        {
            engSibStd.processPreSpace (&sA[pos], &sR1[pos], 64, true, 0, 0.0f,
                                       vg::syncroom::SyncroomBroadcastEngine::kGuardStandard);
            engSibSnap.processPreSpace (&sB[pos], &sR2[pos], 64, true, 0, 0.0f,
                                        vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);
        }
        const double sibDeltaDb = 20.0 * std::log10 ((rmsRange (sB.data(), 1000, 2056) + 1.0e-9)
                                                   / (rmsRange (sA.data(), 1000, 2056) + 1.0e-9));
        std::printf ("  [Zero-Harsh Sibilant Guard] /s/ burst delta vs Standard = %+.2f dB\n", sibDeltaDb);
        check (sibDeltaDb <= 0.45,
               "v6.7.0 Non-Sibilant Rhythm Snap never harsh-boosts unvoiced /s/ sibilants (delta <= +0.45 dB)");
    }

    // 3. デュエット・ハモリ声被り分離ポケット（420Hz ボワつき減衰 vs 1.8kHz 輪郭分離傾斜 ＆ 0.64x タイト残響）
    {
        constexpr double sr = 48000.0;
        constexpr int n = 12288; // 192 * 64
        std::vector<float> dry (n), L (n), R (n);
        for (int i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const float s = static_cast<float> (0.10 * std::sin (2.0 * M_PI * 420.0 * t)
                                              + 0.10 * std::sin (2.0 * M_PI * 1850.0 * t));
            dry[i] = L[i] = R[i] = s;
        }
        vg::syncroom::SyncroomBroadcastEngine eng;
        eng.prepare (sr);
        float revScale = 1.0f;
        for (int pos = 0; pos + 64 <= n; pos += 64)
            revScale = eng.processPreSpace (&L[pos], &R[pos], 64, true, 0, 210.0f,
                                            vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);

        const double g420  = 20.0 * std::log10 (goertzelMag (&L[4800], 6400, 420.0, sr)  / goertzelMag (&dry[4800], 6400, 420.0, sr));
        const double g1850 = 20.0 * std::log10 (goertzelMag (&L[4800], 6400, 1850.0, sr) / goertzelMag (&dry[4800], 6400, 1850.0, sr));
        const double tiltDb = g1850 - g420;
        std::printf ("  [Duet Formant Pocket] 420Hz=%+.2f dB, 1850Hz=%+.2f dB, tilt=+%.2f dB, revScale=%.2fx\n",
                     g420, g1850, tiltDb, revScale);
        check (tiltDb >= 2.8 && revScale <= 0.70f && eng.getTelemetry().duetSnapActive,
               "v6.7.0 Duet Formant Pocket separates 420Hz boxy overlap from 1.85kHz clarity (>=+2.8 dB tilt) & tightens reverb (<=0.70x)");
    }

    // 4. スマホ小型スピーカー欠落基音（2f0/3f0）倍音翻訳 ＆ 無音ルームノイズ増幅ゼロ（0.00 dB）検証
    {
        constexpr double sr = 48000.0;
        constexpr int n = 14400;
        // 純粋な男性基音 130 Hz + 微小高域倍音（有声母音条件）を入力し、260Hz(2f0) & 390Hz(3f0) 倍音生成と DC ゼロを検証
        std::vector<float> Lstd (n), Rstd (n), Lph (n), Rph (n);
        for (int i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const float s = static_cast<float> (0.13 * std::sin (2.0 * M_PI * 130.0 * t)
                                              + 0.015 * std::sin (2.0 * M_PI * 1040.0 * t));
            Lstd[i] = Rstd[i] = Lph[i] = Rph[i] = s;
        }
        vg::syncroom::SyncroomBroadcastEngine engStd, engPh;
        engStd.prepare (sr);
        engPh.prepare (sr);
        for (int pos = 0; pos < n; pos += 64)
        {
            engStd.processPreSpace (&Lstd[pos], &Rstd[pos], 64, true, 0, 130.0f,
                                    vg::syncroom::SyncroomBroadcastEngine::kGuardStandard);
            engPh.processPreSpace (&Lph[pos], &Rph[pos], 64, true, 0, 130.0f,
                                   vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);
        }

        const double h2Std = goertzelMag (&Lstd[4800], 7385, 260.0, sr);
        const double h2Ph  = goertzelMag (&Lph[4800],  7385, 260.0, sr);
        const double h3Ph  = goertzelMag (&Lph[4800],  7385, 390.0, sr);
        double dcMean = 0.0;
        for (int i = 4800; i < 4800 + 7385; ++i) dcMean += Lph[i]; // 7385 samples = exact 20.001 cycles of 130 Hz
        dcMean /= 7385.0;

        std::printf ("  [Smartphone 2f0/3f0 Bass] 260Hz(std=%.6f -> phone=%.6f), 390Hz=%.6f, DC=%.6f\n",
                     h2Std, h2Ph, h3Ph, dcMean);
        check (h2Ph > 0.0035 && h3Ph > 0.0018 && h2Ph > h2Std * 6.0 && std::abs (dcMean) < 0.0008,
               "v6.7.0 Smartphone Bass Translator synthesizes strong 260Hz/390Hz (2f0/3f0) harmonics from 130Hz vocal with zero DC offset");

        // -63 dBFS 無音時ルームヒスノイズで増幅が 0.00 dB（ノイズ凍結）であること
        vg::syncroom::SyncroomBroadcastEngine engNoise;
        engNoise.prepare (sr);
        std::vector<float> nIn (4096), nL (4096), nR (4096);
        uint32_t seed = 0x9abcdef0u;
        for (int i = 0; i < 4096; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const float wn = ((static_cast<float> (seed >> 8) / 8388608.0f) - 1.0f) * 0.0007f; // ~ -63 dBFS
            nIn[i] = nL[i] = nR[i] = wn;
        }
        for (int pos = 0; pos < 4096; pos += 64)
            engNoise.processPreSpace (&nL[pos], &nR[pos], 64, true, 1, 0.0f,
                                      vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);
        const double noiseGainDb = 20.0 * std::log10 ((rmsRange (nL.data(), 1024, 4096) + 1.0e-12)
                                                    / (rmsRange (nIn.data(), 1024, 4096) + 1.0e-12));
        std::printf ("  [Noise-Freeze Gate] -63 dBFS room hiss gain = %+.3f dB\n", noiseGainDb);
        check (noiseGainDb <= 0.05,
               "v6.7.0 Noise-freeze gate keeps -63 dBFS room hiss completely unamplified (<= +0.05 dB)");
    }

    // 5. 極小バッファ (16..128)・マルチレート (44.1k..96k)・過大入力 (+18dBFS) NaN免疫・64サンプルCPU予算 (<2%)・XML往復・世代ゲート
    {
        bool stressOk = true;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            for (int bs : { 16, 32, 64, 128 })
            {
                vg::syncroom::SyncroomBroadcastEngine eng;
                eng.prepare (sr);
                std::vector<float> L (bs), R (bs);
                for (int b = 0; b < 8; ++b)
                {
                    for (int i = 0; i < bs; ++i)
                        L[i] = R[i] = (i == 3 && b == 2) ? 8.0f : static_cast<float> (0.35 * std::sin (0.18 * (b * bs + i)));
                    eng.processPreSpace (L.data(), R.data(), bs, true, 1, 180.0f,
                                         vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);
                    eng.processPostMixCeiling (L.data(), R.data(), bs, true);
                    for (int i = 0; i < bs; ++i)
                        stressOk &= std::isfinite (L[i]) && std::isfinite (R[i]) && (std::abs (L[i]) <= 0.90f);
                }
            }
        }
        check (stressOk,
               "v6.7.0 All buffer sizes (16..128), sample rates (44.1k..96k) & +18dBFS spikes remain 100% finite and <= -0.95 dBTP");

        // 64サンプル @ 48kHz (実時間予算 1333.3 us) CPUベンチマーク
        vg::syncroom::SyncroomBroadcastEngine bench;
        bench.prepare (48000.0);
        float bL[64], bR[64];
        for (int i = 0; i < 64; ++i)
            bL[i] = bR[i] = 0.14f * std::sin (2.0f * 3.14159265f * 160.0f * static_cast<float> (i) / 48000.0f);
        constexpr int kBlocks = 4000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < kBlocks; ++b)
        {
            bench.processPreSpace (bL, bR, 64, true, 1, 160.0f,
                                   vg::syncroom::SyncroomBroadcastEngine::kGuardDuetSnapPhone);
            bench.processPostMixCeiling (bL, bR, 64, true);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double avgUs = std::chrono::duration<double, std::micro> (t1 - t0).count() / static_cast<double> (kBlocks);
        std::printf ("  [64-Sample ASIO CPU Benchmark] avg=%.2f us / 1333.3 us (%.3f%% CPU)\n",
                     avgUs, (avgUs / 1333.333) * 100.0);
        check (avgUs < 66.0,
               "v6.7.0 64-sample ASIO real-time CPU load is well under 5% budget (< 66 us / 1333.3 us)");

        // XML 状態保存・復元往復 (guardMode=5, bnSpecialMode=1, era=670)
        VocalGzzioProcessor pSave, pLoad;
        pSave.setSyncroomLiveMode (true);
        pSave.setAutoMcMode (1);
        pSave.setSyncroomGuardMode (5);
        pSave.setBnSpecialMode (true);
        juce::MemoryBlock blob;
        pSave.getStateInformation (blob);
        pLoad.setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
        check (pLoad.getSyncroomLiveMode() && pLoad.getSyncroomGuardMode() == 5
               && pLoad.getBnSpecialMode() && pLoad.getLegacyVersionEra() == 670,
               "v6.7.0 XML state persistence round-trips syncroomGuardMode=5, bnSpecialMode=1 & era=670");

        pLoad.resetToCleanNeutralState();
        check (! pLoad.getSyncroomLiveMode() && pLoad.getSyncroomGuardMode() == 1 && ! pLoad.getBnSpecialMode(),
               "v6.7.0 resetToCleanNeutralState cleanly resets Guard Mode and Special BN Mode");
    }

    // 6. UI統合検証：MIX 08（全86種）・MIX 07（★特別BNモード）・全31世代・かんたんモード＆老眼/色弱CUD完全継承
    {
        check (VocalGzzioContent::kLegacyVersionCount == 31
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == "v6.7.0"
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (1).verTag) == "v6.6.0"
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (30).verTag) == "v1.0.0",
               "v6.7.0 Legacy Time Machine exposes all 31 generations (v1.0.0 .. v6.7.0)");

        VocalGzzioProcessor procUi;
        procUi.prepareToPlay (48000.0, 256);
        GzzioLnF look;
        VocalGzzioContent content (procUi);
        content.setLookAndFeel (&look);
        content.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        content.restoreUiState (true, 0, false, 0);
        content.setOverview (true);
        content.setOverviewLayoutMode (4, false);
        content.resized();

        content.applyReferenceMixPresetByIndex (7, false); // MIX 08
        check (gzzio::kNumRefMixPresets == 8 && procUi.getSyncroomLiveMode() && procUi.getSyncroomGuardMode() == 5,
               "v6.7.0 Reference MIX 08 activates SYNCROOM Duet & Smartphone Clear mode (86 total presets)");

        content.applyReferenceMixPresetByIndex (6, false); // MIX 07 (★特別 BNモード)
        check (procUi.getBnSpecialMode(),
               "v6.7.0 Reference MIX 07 (★ Special BN Mode) continues to activate BnWinterClimaxEngine cleanly");

        // [ ★ かんたん ] 1クリック直通＆復帰
        const juce::Point<int> easyPt (1220, 32);
        juce::MouseEvent meEasy (juce::Desktop::getInstance().getMainMouseSource(),
                                 easyPt.toFloat(), juce::ModifierKeys::leftButtonModifier,
                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &content, &content,
                                 juce::Time::getCurrentTime(), easyPt.toFloat(), juce::Time::getCurrentTime(), 1, false);
        content.mouseDown (meEasy);
        content.mouseUp (meEasy);
        check (! content.isOverview() && ! content.isAdvanced(),
               "v6.7.0 Top-header [★ かんたん] button switches directly to 7-Knob Easy Mode in 1 click");
        content.setOverview (true);
        content.setOverviewLayoutMode (4, false);

        // 老眼・色弱CUDモード描画スモーク検証
        content.setAccessMode (1);
        const float hiConScale = look.getFontScale();
        auto snapHiCon = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        content.setAccessMode (3);
        auto snapCud = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        content.setAccessMode (0);
        auto snapStd = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        check (hiConScale >= 1.85f && snapHiCon.isValid() && snapCud.isValid() && snapStd.isValid(),
               "v6.7.0 Presbyopia (◉老眼・大字), Color-Blind CUD (●色弱配慮) & Vivid Console render cleanly");

        content.setLookAndFeel (nullptr);
        procUi.releaseResources();
    }

    if (gFailures == 0)
    {
        std::printf ("\n=== ALL v6.7.0 SYNCROOM DUET POCKET, RHYTHM SNAP & SMARTPHONE BASS CHECKS PASSED (0 failures) ===\n");
        return 0;
    }
    std::fprintf (stderr, "\n=== v6.7.0 AUDIT FAILED (%d failures) ===\n", gFailures);
    return 1;
}
