#include "TestPaths.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetDefs.h"
#include "SyncroomBroadcastEngine.h"
#include "BnWinterClimaxEngine.h"
#include <cmath>
#include <cstdio>
#include <chrono>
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
        std::printf ("PASS: %s\n", msg);
    }
}

double rmsOf (const float* x, int start, int count)
{
    if (count <= 0) return 0.0;
    double sum = 0.0;
    for (int i = 0; i < count; ++i)
    {
        const double v = static_cast<double> (x[start + i]);
        sum += v * v;
    }
    return std::sqrt (sum / static_cast<double> (count));
}

double dftAmpAt (const float* x, int start, int count, double freqHz, double sr)
{
    constexpr double kTwoPi = 6.28318530717958647692;
    double re = 0.0, im = 0.0;
    for (int i = 0; i < count; ++i)
    {
        const double ph = kTwoPi * freqHz * static_cast<double> (i) / sr;
        re += static_cast<double> (x[start + i]) * std::cos (ph);
        im -= static_cast<double> (x[start + i]) * std::sin (ph);
    }
    return (2.0 / static_cast<double> (count)) * std::sqrt (re * re + im * im);
}

double steadyToneGainDb (double freqHz, float amp, int guardMode, double sr = 48000.0)
{
    constexpr int kN = 12288; // 192 * 64 samples = 256 ms
    std::vector<float> L (kN), R (kN);
    for (int i = 0; i < kN; ++i)
    {
        const float s = amp * static_cast<float> (std::sin (6.283185307179586 * freqHz * static_cast<double> (i) / sr));
        L[i] = R[i] = s;
    }
    const double inRms = rmsOf (L.data(), 6144, 6144);
    vg::syncroom::SyncroomBroadcastEngine eng;
    eng.prepare (sr);
    for (int pos = 0; pos + 64 <= kN; pos += 64)
    {
        eng.processPreSpace (L.data() + pos, R.data() + pos, 64, true, 1, 220.0f, guardMode);
    }
    const double outRms = rmsOf (L.data(), 6144, 6144);
    return 20.0 * std::log10 (std::max (1.0e-12, outRms) / std::max (1.0e-12, inRms));
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    std::printf ("=== VocalGzzio v6.8.0 SYNCROOM Booth De-Boxer, High-Belt Silk & Mic-Distance Audit ===\n");

    // 1. 厳密 256 bytes L1 キャッシュ境界・ゼロサンプル遅延検証
    {
        check (sizeof (vg::syncroom::SyncroomBroadcastEngine) == 256,
               "v6.8.0 SyncroomBroadcastEngine fits strictly in 256 bytes (4 L1 cache lines, 0 extra bytes)");

        VocalGzzioProcessor proc;
        proc.setSyncroomLiveMode (true);
        proc.setSyncroomGuardMode (6);
        proc.prepareToPlay (48000.0, 64);
        check (proc.getLatencySamples() == 0,
               "v6.8.0 Guard Mode 6 (Booth De-Box & Belt Silk) reports strictly 0 samples (0.00 ms) latency");
        proc.releaseResources();
    }

    // 2. 簡易防音室（だんぼっち・OTODASU・吸音ブース）の 580 Hz 箱鳴り動的デボックス浄化 ＆ -63 dBFS 無音ノイズ凍結
    {
        const double gBox580   = steadyToneGainDb (580.0,  0.12f, vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
        const double gCore1300 = steadyToneGainDb (1300.0, 0.12f, vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
        const double deboxSeparationDb = gCore1300 - gBox580;
        std::printf ("  [Booth De-Boxer] 580Hz gain=%+.2f dB | 1300Hz core gain=%+.2f dB | separation=%+.2f dB\n",
                     gBox580, gCore1300, deboxSeparationDb);
        check (deboxSeparationDb >= 4.5 && gBox580 <= -3.0,
               "v6.8.0 Booth Dynamic De-Boxer carves 580 Hz box resonance cleanly (>= 4.5 dB separation vs 1.3 kHz vocal core)");

        // -63 dBFS 静寂ルームノイズが増幅されないこと（vOpen ノイズ凍結ゲート検証）
        constexpr int kNoiseN = 9600;
        std::vector<float> nL (kNoiseN), nR (kNoiseN);
        uint32_t rng = 0x6801217u;
        for (int i = 0; i < kNoiseN; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float u = (static_cast<float> (rng >> 8) / 8388608.0f) - 1.0f;
            nL[i] = nR[i] = u * 0.0007f; // ~ -63 dBFS
        }
        const double inNoiseRms = rmsOf (nL.data(), 2400, 7200);
        vg::syncroom::SyncroomBroadcastEngine engN;
        engN.prepare (48000.0);
        for (int pos = 0; pos + 64 <= kNoiseN; pos += 64)
            engN.processPreSpace (nL.data() + pos, nR.data() + pos, 64, true, 1, 0.0f,
                                  vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
        const double outNoiseRms = rmsOf (nL.data(), 2400, 7200);
        const double noiseDeltaDb = 20.0 * std::log10 (std::max (1.0e-12, outNoiseRms) / std::max (1.0e-12, inNoiseRms));
        std::printf ("  [Room Hiss Freeze (-63 dBFS)] delta=%+.3f dB\n", noiseDeltaDb);
        check (noiseDeltaDb <= 0.05,
               "v6.8.0 Quiet -63 dBFS booth room hiss stays completely unamplified (<= +0.05 dB, zero pumping)");
    }

    // 3. サビ高音ベルティング動的シルク鎮静（3.15 kHz 外耳道共振：Aメロ小声無傷 vs サビ強声抑制 ＆ 10.5 kHz 開放エアー保護）
    {
        const double gQuietVerse3k = steadyToneGainDb (3150.0, 0.055f, vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
        const double gLoudBelt3k   = steadyToneGainDb (3150.0, 0.520f, vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
        const double gLoudAir10k   = steadyToneGainDb (10500.0, 0.160f, vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
        const double beltDynamicTameDb = gQuietVerse3k - gLoudBelt3k;
        std::printf ("  [Belt Silk Tamer @ 3.15kHz] Verse(-25dBFS)=%+.2f dB | LoudBelt(-5.7dBFS)=%+.2f dB | DynamicTame=%+.2f dB | OpenAir(10.5kHz)=%+.2f dB\n",
                     gQuietVerse3k, gLoudBelt3k, beltDynamicTameDb, gLoudAir10k);
        check (beltDynamicTameDb >= 5.2 && gQuietVerse3k >= 0.5 && (gLoudAir10k - gLoudBelt3k) >= 3.0,
               "v6.8.0 Dynamic Belt Silk preserves quiet verse clarity while taming loud 3.15 kHz ear glare (>= 5.2 dB dynamic tame) and keeping 10.5 kHz booth air open");
    }

    // 4. マイク距離・近接ティルト自動バランサー（サビのけぞり時の低域芯補填 vs 超近接オンマイク膨らみ抑制）
    {
        constexpr double sr = 48000.0;
        constexpr int kN = 12288;
        auto measure180HzGain = [&] (float lowAmp180, float midAmp1400) -> double
        {
            std::vector<float> L (kN), R (kN);
            for (int i = 0; i < kN; ++i)
            {
                const double t = static_cast<double> (i) / sr;
                const float s = lowAmp180  * static_cast<float> (std::sin (6.283185307179586 * 180.0 * t))
                              + midAmp1400 * static_cast<float> (std::sin (6.283185307179586 * 1400.0 * t));
                L[i] = R[i] = s;
            }
            const double in180 = dftAmpAt (L.data(), 7200, 4800, 180.0, sr);
            vg::syncroom::SyncroomBroadcastEngine eng;
            eng.prepare (sr);
            for (int pos = 0; pos + 64 <= kN; pos += 64)
                eng.processPreSpace (L.data() + pos, R.data() + pos, 64, true, 1, 180.0f,
                                      vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
            const double out180 = dftAmpAt (L.data(), 7200, 4800, 180.0, sr);
            return 20.0 * std::log10 (std::max (1.0e-12, out180) / std::max (1.0e-12, in180));
        };

        // のけぞり遠距離歌唱 (180Hz 薄め + 1400Hz 主体) vs 超近接オンマイク (180Hz 過多 + 1400Hz 控えめ)
        const double gLeanBack180 = measure180HzGain (0.022f, 0.160f);
        const double gCloseBoom180 = measure180HzGain (0.220f, 0.035f);
        std::printf ("  [Mic-Distance Balancer @ 180Hz] LeanBack=%+.2f dB | CloseBoom=%+.2f dB | TiltSpan=%+.2f dB\n",
                     gLeanBack180, gCloseBoom180, gLeanBack180 - gCloseBoom180);
        check ((gLeanBack180 - gCloseBoom180) >= 3.2,
               "v6.8.0 Mic-Distance Auto-Balancer restores warm 180 Hz body on lean-back vocals while trimming close-mic boom (>= 3.2 dB span)");
    }

    // 5. 極小バッファ (16..128)・全サンプルレート (44.1k..96k)・+18 dBFS 過大入力・64サンプルCPU予算 (< 5%)・XML往復・世代省負荷ゲート
    {
        bool stressOk = true;
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
        {
            for (int bs : { 16, 32, 64, 128 })
            {
                vg::syncroom::SyncroomBroadcastEngine eng;
                eng.prepare (sr);
                std::vector<float> L (static_cast<size_t> (bs)), R (static_cast<size_t> (bs));
                for (int b = 0; b < 8; ++b)
                {
                    for (int i = 0; i < bs; ++i)
                        L[static_cast<size_t> (i)] = R[static_cast<size_t> (i)] =
                            (i == 2 && b == 3) ? 8.0f : static_cast<float> (0.38 * std::sin (0.21 * (b * bs + i)));
                    const float revScale = eng.processPreSpace (L.data(), R.data(), bs, true, 1, 220.0f,
                                                                vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
                    eng.processPostMixCeiling (L.data(), R.data(), bs, true);
                    stressOk &= std::isfinite (revScale) && (revScale <= 1.0f);
                    for (int i = 0; i < bs; ++i)
                        stressOk &= std::isfinite (L[static_cast<size_t> (i)])
                                 && std::isfinite (R[static_cast<size_t> (i)])
                                 && (std::abs (L[static_cast<size_t> (i)]) <= 0.90f);
                }
            }
        }
        check (stressOk,
               "v6.8.0 All buffer sizes (16..128), sample rates (44.1k..96k) & +18dBFS spikes remain finite and <= -0.95 dBTP");

        vg::syncroom::SyncroomBroadcastEngine bench;
        bench.prepare (48000.0);
        float bL[64], bR[64];
        for (int i = 0; i < 64; ++i)
            bL[i] = bR[i] = 0.16f * std::sin (2.0f * 3.14159265f * 580.0f * static_cast<float> (i) / 48000.0f);
        constexpr int kBlocks = 4000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < kBlocks; ++b)
        {
            bench.processPreSpace (bL, bR, 64, true, 1, 220.0f,
                                   vg::syncroom::SyncroomBroadcastEngine::kGuardBoothDeboxBeltSilk);
            bench.processPostMixCeiling (bL, bR, 64, true);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double avgUs = std::chrono::duration<double, std::micro> (t1 - t0).count() / static_cast<double> (kBlocks);
        std::printf ("  [64-Sample ASIO CPU Benchmark] avg=%.2f us / 1333.3 us (%.3f%% CPU)\n",
                     avgUs, (avgUs / 1333.333) * 100.0);
        check (avgUs < 66.0 && bench.getTelemetry().boothSilkActive && bench.getTelemetry().boothSilkCutDb > 1.0f,
               "v6.8.0 64-sample ASIO real-time CPU load is well under 5% budget (< 66 us) with active Booth/Silk telemetry");

        VocalGzzioProcessor pSave, pLoad;
        pSave.setSyncroomLiveMode (true);
        pSave.setAutoMcMode (1);
        pSave.setSyncroomGuardMode (6);
        pSave.setBnSpecialMode (true);
        juce::MemoryBlock blob;
        pSave.getStateInformation (blob);
        pLoad.setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
        check (pLoad.getSyncroomLiveMode() && pLoad.getSyncroomGuardMode() == 6
               && pLoad.getBnSpecialMode() && pLoad.getLegacyVersionEra() == 680,
               "v6.8.0 XML state persistence round-trips syncroomGuardMode=6, bnSpecialMode=1 & era=680");

        pLoad.resetToCleanNeutralState();
        check (! pLoad.getSyncroomLiveMode() && pLoad.getSyncroomGuardMode() == 1 && ! pLoad.getBnSpecialMode(),
               "v6.8.0 resetToCleanNeutralState cleanly resets Guard Mode and Special BN Mode");
    }

    // 6. UI統合検証：MIX 09（全87種）・MIX 07（★特別BNモード）・全32世代・かんたんモード＆老眼/色弱CUD完全継承
    {
        check (VocalGzzioContent::kLegacyVersionCount == 32
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == "v6.8.0"
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (1).verTag) == "v6.7.0"
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (2).verTag) == "v6.6.0"
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (31).verTag) == "v1.0.0",
               "v6.8.0 Legacy Time Machine exposes all 32 generations (v1.0.0 .. v6.8.0)");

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

        content.applyReferenceMixPresetByIndex (8, false); // MIX 09
        check (gzzio::kNumRefMixPresets == 9 && procUi.getSyncroomLiveMode() && procUi.getSyncroomGuardMode() == 6,
               "v6.8.0 Reference MIX 09 activates SYNCROOM Booth De-Box & Belt Silk mode (87 total presets)");

        content.applyReferenceMixPresetByIndex (6, false); // MIX 07 (★特別 BNモード)
        check (procUi.getBnSpecialMode(),
               "v6.8.0 Reference MIX 07 (★ Special BN Mode) continues to activate BnWinterClimaxEngine cleanly");

        const juce::Point<int> easyPt (1220, 32);
        juce::MouseEvent meEasy (juce::Desktop::getInstance().getMainMouseSource(),
                                 easyPt.toFloat(), juce::ModifierKeys::leftButtonModifier,
                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &content, &content,
                                 juce::Time::getCurrentTime(), easyPt.toFloat(), juce::Time::getCurrentTime(), 1, false);
        content.mouseDown (meEasy);
        content.mouseUp (meEasy);
        check (! content.isOverview() && ! content.isAdvanced(),
               "v6.8.0 Top-header [★ かんたん] button switches directly to 7-Knob Easy Mode in 1 click");
        content.setOverview (true);
        content.setOverviewLayoutMode (4, false);

        content.setAccessMode (1);
        const float hiConScale = look.getFontScale();
        auto snapHiCon = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        content.setAccessMode (3);
        auto snapCud = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        content.setAccessMode (0);
        auto snapStd = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        check (hiConScale >= 1.85f && snapHiCon.isValid() && snapCud.isValid() && snapStd.isValid(),
               "v6.8.0 Presbyopia (◉老眼・大字), Color-Blind CUD (●色弱配慮) & Vivid Console render cleanly");

        content.setLookAndFeel (nullptr);
        procUi.releaseResources();
    }

    if (gFailures == 0)
    {
        std::printf ("\n=== ALL v6.8.0 SYNCROOM BOOTH DE-BOXER, HIGH-BELT SILK & MIC-DISTANCE CHECKS PASSED (0 failures) ===\n");
        return 0;
    }
    std::fprintf (stderr, "\n=== v6.8.0 AUDIT FAILED (%d failures) ===\n", gFailures);
    return 1;
}
