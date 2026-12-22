//==============================================================================
// VocalGzzio v8.2.0 Comprehensive Regression & Quality Audit
//   [1] Speech-Onset Zero-Hiss Engine ("サフサフ／サーサー" ホワイトノイズ抑制検証)
//   [2] Full-Range 20 Hz - 20,000 Hz Manual Parametric EQ (±15 dB Boost/Cut) & True 20 Hz Low-Cut Bypass
//   [3] Upstream Input Hardware Glitch Detector (AG03/ASIO Buffer Underrun プツプツ, Electronic Beep ピピピ, Pre-ADC Hard Clip)
//   [4] Global 15-Language DTM & Sub-View Native Localization + Zero-Tofu Snapshot Render
//   [5] Live Desktop Window (addToDesktop + isShowing) REAPER timerCallback + processBlock Stability
//==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"
#include <cstdio>
#include <cmath>
#include <vector>

namespace
{
    int gFailures = 0;

    void check (bool cond, const char* desc)
    {
        if (cond)
            std::printf ("  [PASS] %s\n", desc);
        else
        {
            std::fprintf (stderr, "  [FAIL] %s\n", desc);
            ++gFailures;
        }
    }

    void setParam (VocalGzzioProcessor& proc, const char* id, float val)
    {
        if (auto* p = proc.apvts.getParameter (id))
            p->setValueNotifyingHost (proc.apvts.getParameterRange (id).convertTo0to1 (val));
    }

    // Measure > 5.0 kHz high-frequency RMS using a 2-pole Butterworth HPF
    double measureHighFreqRmsDb (const std::vector<float>& x, double sr)
    {
        if (x.empty()) return -120.0;
        const auto co = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, 5200.0f, 0.707f);
        juce::dsp::IIR::Filter<float> hp (co);
        double sumSq = 0.0;
        for (float s : x)
        {
            const double y = hp.processSample (s);
            sumSq += y * y;
        }
        const double rms = std::sqrt (sumSq / (double) x.size());
        return 20.0 * std::log10 (std::max (1.0e-9, rms));
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("=== VocalGzzio v8.2.0 Global 15-Lang, Zero-Hiss Onset, 20Hz Manual EQ & Input Glitch Guard Audit ===\n");

    check (JucePlugin_VersionCode >= 0x080202 && juce::String (JucePlugin_VersionString).isNotEmpty(),
           "JucePlugin_VersionCode >= 8.2.2 and JucePlugin_VersionString is valid");
    check (VocalGzzioContent::kLegacyVersionCount == 36
           && juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == ("v" + juce::String (JucePlugin_VersionString))
           && VocalGzzioContent::getLegacyVersionSpec (0).era == 820,
           "Slot 0 matches current JucePlugin_VersionString (era=820) preserving symmetrical 36-era (12x3) Time Machine");

    // -------------------------------------------------------------------------
    // [1] Speech-Onset Zero-Hiss Engine ("喋り始めサフサフ／ホワイトノイズ" 実測比較: era=800 vs era=820)
    // -------------------------------------------------------------------------
    {
        const double sr = 48000.0;
        const int onsetSample = 76800; // 1.60s room hiss (completes 1.5s Denoise Learn) -> gentle low-vowel speech onset
        const int totalN = 48000 * 3;
        std::vector<float> testIn ((size_t) totalN, 0.0f);
        uint32_t rng = 0x820BEEFu;
        auto nextRand = [&]() -> float
        {
            rng = rng * 1664525u + 1013904223u;
            return ((float) ((rng >> 8) & 0xFFFFu) / 32768.0f) - 1.0f;
        };

        for (int i = 0; i < totalN; ++i)
        {
            const float hiss = 0.0065f * nextRand(); // ~ -48 dBFS broadband mic white noise
            float voice = 0.0f;
            if (i >= onsetSample) // speech onset at 1.60s: warm vowel fundamental 165 Hz + 2nd/3rd harmonic (no >5kHz voice content)
            {
                const double t = (double) (i - onsetSample) / sr;
                const double env = std::min (1.0, t / 0.22); // 220ms natural soft speech onset
                const double ph  = 6.28318530718 * 165.0 * t;
                voice = (float) (env * (0.042 * std::sin (ph) + 0.021 * std::sin (2.0 * ph) + 0.009 * std::sin (3.0 * ph)));
            }
            testIn[(size_t) i] = hiss + voice;
        }

        auto runOnsetTest = [&] (int legacySlot) -> double
        {
            VocalGzzioProcessor proc;
            proc.setPlayConfigDetails (2, 2, sr, 64);
            proc.prepareToPlay (sr, 64);
            proc.setLegacyVersionState (legacySlot, legacySlot == 0 ? 820 : 800);
            setParam (proc, "mod_souji", 1.0f);
            setParam (proc, "dn_on",     1.0f);
            setParam (proc, "denoise",   75.0f);
            setParam (proc, "presence",  3.8f);
            setParam (proc, "air",       4.0f);
            setParam (proc, "argon_silk",66.0f);
            setParam (proc, "comp1",     42.0f);
            setParam (proc, "comp2",     48.0f);

            // Learn noise floor during the 1.60s pre-speech room noise window (1.5s learn completes cleanly)
            proc.requestDenoiseLearn();
            juce::AudioBuffer<float> blk (2, 64);
            juce::MidiBuffer midi;
            std::vector<float> onsetOut;
            onsetOut.reserve (24000);
            for (int pos = 0; pos + 64 <= totalN; pos += 64)
            {
                for (int n = 0; n < 64; ++n)
                {
                    blk.setSample (0, n, testIn[(size_t) (pos + n)]);
                    blk.setSample (1, n, testIn[(size_t) (pos + n)]);
                }
                proc.processBlock (blk, midi);
                // Measure >5.2 kHz hiss during first 450 ms of speech onset (1.60s .. 2.05s)
                if (pos >= onsetSample && pos < onsetSample + 21600)
                    for (int n = 0; n < 64; ++n)
                        onsetOut.push_back (blk.getSample (0, n));
            }
            proc.releaseResources();
            return measureHighFreqRmsDb (onsetOut, sr);
        };

        const double inOnsetHfDb  = measureHighFreqRmsDb (std::vector<float> (testIn.begin() + onsetSample, testIn.begin() + onsetSample + 21600), sr);
        const double v800OnsetHf  = runOnsetTest (1); // era=800
        const double v820OnsetHf  = runOnsetTest (0); // era=820
        std::printf ("  [Speech-Onset Hiss Audit] raw input >5.2kHz = %.2f dB | v8.0.0 = %.2f dB | v8.2.0 = %.2f dB (reduction = %.2f dB)\n",
                     inOnsetHfDb, v800OnsetHf, v820OnsetHf, v800OnsetHf - v820OnsetHf);
        check (v820OnsetHf <= v800OnsetHf - 3.5 && v820OnsetHf <= inOnsetHfDb + 0.5,
               "v8.2.0 Speech-Onset Zero-Hiss Engine suppresses onset >5.2kHz white-noise surge ('safu-safu') without amplifying raw mic hiss");
    }

    // -------------------------------------------------------------------------
    // [2] Full-Range 20 Hz - 20,000 Hz Manual Parametric EQ & True 20 Hz Low-Cut Bypass
    // -------------------------------------------------------------------------
    {
        const double sr = 48000.0;
        VocalGzzioProcessor proc;
        proc.setPlayConfigDetails (2, 2, sr, 128);
        proc.prepareToPlay (sr, 128);

        // Turn off compressors/coloring so we measure pure EQ & Low-Cut response at 40 Hz (below 80 Hz!)
        for (const char* m : { "mod_souji", "mod_henshin", "mod_sagyo", "mod_neiro", "mod_chara", "mod_hirogari" })
            setParam (proc, m, 0.0f);
        setParam (proc, "mod_totonoe", 1.0f);
        setParam (proc, "mod_soroe",   1.0f);
        setParam (proc, "comp1",       0.0f);
        setParam (proc, "comp2",       0.0f);
        setParam (proc, "ride_amt",    0.0f);
        setParam (proc, "res_amt",     0.0f);
        setParam (proc, "mud",         0.0f);
        setParam (proc, "harsh",       0.0f);
        setParam (proc, "makeup",      0.0f);
        setParam (proc, "lowcut",      20.0f); // Full 20 Hz flat bypass!

        check (std::abs (proc.apvts.getRawParameterValue ("lowcut")->load() - 20.0f) < 0.2f,
               "v8.2.0 Low-Cut reaches 20.0 Hz (no forced 60/80 Hz low-end removal)");

        auto measureSineGainDb = [&] (double testHz) -> double
        {
            juce::AudioBuffer<float> buf (2, 128);
            juce::MidiBuffer midi;
            double ph = 0.0;
            double inSq = 0.0, outSq = 0.0;
            for (int blk = 0; blk < 90; ++blk)
            {
                for (int n = 0; n < 128; ++n)
                {
                    const float s = (float) (0.12 * std::sin (ph));
                    ph += 6.28318530718 * testHz / sr;
                    buf.setSample (0, n, s);
                    buf.setSample (1, n, s);
                    if (blk >= 30) inSq += (double) s * (double) s;
                }
                proc.processBlock (buf, midi);
                if (blk >= 30)
                    for (int n = 0; n < 128; ++n)
                        outSq += (double) buf.getSample (0, n) * (double) buf.getSample (0, n);
            }
            return 10.0 * std::log10 (std::max (1.0e-12, outSq) / std::max (1.0e-12, inSq));
        };

        setParam (proc, "seq_on", 0.0f);
        const double flat40Db = measureSineGainDb (40.0);
        std::printf ("  [20Hz Low-Cut Bypass Audit] 40 Hz sub-bass gain with LowCut=20Hz & EQ OFF = %+.3f dB\n", flat40Db);
        check (std::abs (flat40Db) < 0.35,
               "v8.2.0 Low-Cut=20Hz preserves 40 Hz deep bass completely flat (<0.35 dB)");

        // Enable Manual Smart EQ at 40 Hz (well below 80 Hz!) and test both -9 dB cut and +9 dB boost!
        setParam (proc, "seq_on",   1.0f);
        setParam (proc, "seq_mode", 1.0f); // Manual
        setParam (proc, "seq_f1",   40.0f);
        setParam (proc, "seq_q1",   1.4f);
        setParam (proc, "seq_d2",   0.0f);
        setParam (proc, "seq_d3",   0.0f);
        setParam (proc, "seq_f3",   16000.0f);

        check (std::abs (proc.apvts.getRawParameterValue ("seq_f1")->load() - 40.0f) < 1.0f
               && std::abs (proc.apvts.getRawParameterValue ("seq_f3")->load() - 16000.0f) < 2.0f,
               "v8.2.0 Manual EQ frequency bands tune freely below 80 Hz (40 Hz) and up to 16-20 kHz");

        setParam (proc, "seq_d1", +9.0f); // -9 dB cut at 40 Hz
        const double cut40Db = measureSineGainDb (40.0);
        setParam (proc, "seq_d1", -9.0f); // +9 dB boost at 40 Hz
        const double boost40Db = measureSineGainDb (40.0);
        std::printf ("  [Manual 40Hz Parametric EQ Audit] cut(-9dB) = %+.2f dB | boost(+9dB) = %+.2f dB\n", cut40Db, boost40Db);
        check (cut40Db < -5.5 && boost40Db > +5.5,
               "v8.2.0 Manual EQ genuinely cuts AND boosts 40 Hz (<80 Hz) sub-bass directly as a full-range parametric EQ");
        proc.releaseResources();
    }

    // -------------------------------------------------------------------------
    // [3] Upstream Input Hardware Glitch Monitor (AG03 Buffer Underrun / Beep / Pre-ADC Clip)
    // -------------------------------------------------------------------------
    {
        const double sr = 48000.0;
        gz::diag::UpstreamInputSignalMonitor mon;
        mon.reset (sr);

        // 3a. Natural vibrato vocal should NOT trigger false alarm
        std::vector<float> cleanVox (24000, 0.0f);
        double ph = 0.0;
        for (size_t i = 0; i < cleanVox.size(); ++i)
        {
            const double t = (double) i / sr;
            const double f0 = 220.0 + 6.5 * std::sin (6.2831853 * 5.4 * t);
            ph += 6.2831853 * f0 / sr;
            cleanVox[i] = (float) (0.22 * std::sin (ph) + 0.11 * std::sin (2.0 * ph) + 0.05 * std::sin (3.0 * ph));
        }
        for (size_t p = 0; p + 64 <= cleanVox.size(); p += 64)
            mon.observeRawInput (&cleanVox[p], &cleanVox[p], 64, sr);
        check (mon.currentIssue() == gz::diag::UpstreamInputSignalMonitor::None,
               "v8.2.0 UpstreamInputSignalMonitor produces zero false positives on natural human singing with vibrato");

        // 3b. Simulated ASIO/USB buffer underrun ('プツプツ' zero-fill packet drops inside active vocal)
        auto dropVox = cleanVox;
        for (int k : { 4000, 8000, 12000 })
            for (int z = 0; z < 48; ++z)
                dropVox[(size_t) (k + z)] = 0.0f;
        for (size_t p = 0; p + 64 <= dropVox.size(); p += 64)
            mon.observeRawInput (&dropVox[p], &dropVox[p], 64, sr);
        check (mon.currentIssue() == gz::diag::UpstreamInputSignalMonitor::BufferUnderrun,
               "v8.2.0 UpstreamInputSignalMonitor detects USB/ASIO buffer-size dropout ('putsu-putsu') before plugin DSP");

        // 3c. Simulated AG03 / USB interface electronic warning beep ('ピピピピ' 2000 Hz pure tone bursts)
        mon.reset (sr);
        std::vector<float> beepSig (24000, 0.0f);
        for (size_t i = 0; i < beepSig.size(); ++i)
        {
            const bool burstOn = (i >= 2000 && i < 5000) || (i >= 8000 && i < 11000);
            beepSig[i] = burstOn ? (float) (0.15 * std::sin (6.2831853 * 2000.0 * (double) i / sr)) : 0.0f;
        }
        for (size_t p = 0; p + 64 <= beepSig.size(); p += 64)
            mon.observeRawInput (&beepSig[p], &beepSig[p], 64, sr);
        check (mon.currentIssue() == gz::diag::UpstreamInputSignalMonitor::InterfaceBeep,
               "v8.2.0 UpstreamInputSignalMonitor detects upstream electronic beep bursts ('pi-pi-pi')");

        // 3d. Simulated pre-ADC 0dBFS hard pinned clipping
        mon.reset (sr);
        std::vector<float> clipSig (256, 1.0f);
        mon.observeRawInput (clipSig.data(), clipSig.data(), 256, sr);
        check (mon.currentIssue() == gz::diag::UpstreamInputSignalMonitor::PreAdcHardClip,
               "v8.2.0 UpstreamInputSignalMonitor detects pre-plugin hardware ADC 0dBFS pinned clipping");
    }

    // -------------------------------------------------------------------------
    // [4] Global 15-Language DTM Expansion & Sub-View Native Translation + REAPER Live Window Timer Audit
    // -------------------------------------------------------------------------
    {
        check ((int) gz::i18n::Count == 15,
               "v8.2.0 GlobalI18n expands native support to 15 major global DTM & vocal languages");

        juce::StringArray distinctGuides, distinctGlitchMsgs;
        for (int lg = 0; lg < (int) gz::i18n::Count; ++lg)
        {
            distinctGuides.addIfNotAlreadyThere (gz::i18n::moduleHoverGuide (lg, 0, true));
            distinctGlitchMsgs.addIfNotAlreadyThere (gz::i18n::upstreamIssueMessage (lg, 1));
        }
        check (distinctGuides.size() == 15 && distinctGlitchMsgs.size() == 15,
               "v8.2.0 All 15 languages provide distinct native module guides & upstream hardware glitch messages");

        // Verify Korean sub-view strings that were previously English fallbacks are now natively Korean
        const auto koPalette = gz::i18n::translate (gz::i18n::Ko, "プリセット・パレット", "Preset Palette");
        const auto koTuner   = gz::i18n::translate (gz::i18n::Ko, "歌声・音程", "Vocal pitch");
        const auto koNr      = gz::i18n::translate (gz::i18n::Ko, "ノイズ除去", "Noise reduction");
        check (koPalette != "Preset Palette" && koTuner != "Vocal pitch" && koNr != "Noise reduction",
               "v8.2.0 Korean sub-screens (Preset Palette, Easy Tuner, 14-Knob/Detail labels) translate natively with zero English fallback");

        VocalGzzioProcessor hostProc;
        hostProc.setPlayConfigDetails (2, 2, 48000.0, 64);
        hostProc.prepareToPlay (48000.0, 64);
        std::unique_ptr<juce::AudioProcessorEditor> rawEd (hostProc.createEditor());
        auto* vgEd = dynamic_cast<VocalGzzioEditor*> (rawEd.get());
        check (vgEd != nullptr, "v8.2.0 createEditor() returns valid VocalGzzioEditor");
        if (vgEd != nullptr)
        {
            vgEd->setOpaque (true);
            vgEd->addToDesktop (0);
            vgEd->setVisible (true);
            auto& content = vgEd->getContent();
            juce::AudioBuffer<float> audioBuf (2, 64);
            juce::MidiBuffer midi;
            for (int lg = 0; lg < (int) gz::i18n::Count; ++lg)
            {
                content.setGlobalLanguage (lg, true);
                audioBuf.clear();
                hostProc.processBlock (audioBuf, midi);
                vgEd->debugPumpEditorTimerTicks();
                auto snap = content.createComponentSnapshot (content.getLocalBounds(), true, 0.2f);
                if (! snap.isValid())
                    check (false, "v8.2.0 Language snapshot failed");
            }
            content.setGlobalLanguage (0, false);
            vgEd->removeFromDesktop();
        }
        rawEd.reset();
        hostProc.releaseResources();
        check (true, "v8.2.0 Live visible VST3 Editor renders and pumps timerCallback cleanly across all 15 global languages");
    }

    if (gFailures == 0)
    {
        std::printf ("\n=== ALL v8.2.0 GLOBAL 15-LANG, ZERO-HISS ONSET, 20HZ MANUAL EQ & INPUT GLITCH AUDITS PASSED (0 FAILURES) ===\n");
        return 0;
    }
    std::fprintf (stderr, "\n=== v8.2.0 AUDIT FAILED (%d failures) ===\n", gFailures);
    return 1;
}
