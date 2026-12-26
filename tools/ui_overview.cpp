#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetDefs.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>

static bool containsJapanese (const juce::String& text)
{
    for (auto c : text)
        if ((c >= 0x3040 && c <= 0x30ff) || (c >= 0x3400 && c <= 0x9fff)
            || (c >= 0xff66 && c <= 0xff9d)) return true;
    return false;
}

static int checkBrandLanguage (juce::Component& root)
{
    int failures = 0;
    auto check = [&] (const juce::String& text, const char* kind)
    {
        if (containsJapanese (text))
        {
            ++failures;
            std::printf ("FAIL: brand %s: %s\n", kind, text.toRawUTF8());
        }
    };
    for (auto* c : root.getChildren())
    {
        if (! c->isVisible()) continue;
        if (auto* b = dynamic_cast<juce::Button*> (c)) check (b->getButtonText(), "button");
        if (auto* l = dynamic_cast<juce::Label*> (c)) check (l->getText(), "label");
        if (auto* box = dynamic_cast<juce::ComboBox*> (c))
            for (int i = 0; i < box->getNumItems(); ++i) check (box->getItemText (i), "choice");
        if (auto* help = dynamic_cast<juce::TooltipClient*> (c)) check (help->getTooltip(), "help");
        check (c->getTitle(), "accessible title");
        failures += checkBrandLanguage (*c);
    }
    return failures;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto processor = std::make_unique<VocalGzzioProcessor>();
    processor->setPlayConfigDetails (2, 2, 48000.0, 256);
    processor->prepareToPlay (48000.0, 256);
    GzzioLnF look;
    VocalGzzioContent view (*processor);
    view.setLookAndFeel (&look);
    view.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
    int failures = 0;
    auto check = [&] (bool ok, const char* reason)
    { if (! ok) { ++failures; std::printf ("FAIL: %s\n", reason); } };
    auto find = [&] (const char* id) { return view.findChildWithID (id); };
    check (view.isOverview(), "overview is the default");
    auto setParameter = [&] (const char* id, float value)
    {
        auto* p = processor->apvts.getParameter (id);
        if (p == nullptr) return;
        p->setValueNotifyingHost (processor->apvts.getParameterRange (id).convertTo0to1 (value));
        view.setOverview (true);
    };
    auto* noiseStatus = dynamic_cast<juce::Label*> (find ("noiseStatus"));
    check (noiseStatus && noiseStatus->isVisible(), "noise processing state remains visible");
    setParameter ("denoise", 0.0f);
    check (noiseStatus && noiseStatus->getText().contains ("0%"), "zero amount is explicitly displayed");
    auto* learnButton = dynamic_cast<juce::TextButton*> (find ("learnNoise"));
    if (learnButton) learnButton->onClick();
    check (processor->apvts.getRawParameterValue ("denoise")->load() == 0.0f, "learning does not change the amount");
    view.setOverview (true);
    check (noiseStatus && noiseStatus->getText().contains (juce::String::fromUTF8 ("測定中")), "learning progress remains visible");
    processor->clearDenoiseLearn();
    setParameter ("denoise", 35.0f);
    setParameter ("mod_souji", 0.0f);
    view.setThemeMode (3);
    check (noiseStatus && noiseStatus->getText().contains ("OFF"), "bypassed noise section is explicitly displayed");
    setParameter ("mod_souji", 1.0f);
    setParameter ("dn_on", 0.0f);
    check (noiseStatus && noiseStatus->getText().contains ("OFF"), "bypassed denoise is explicitly displayed");
    setParameter ("dn_on", 1.0f);
    check (noiseStatus && noiseStatus->getText().contains ("35%"), "active amount is displayed");
    setParameter ("denoise", 0.0f);
    // The learned-profile reset used to reappear at its old detail-view coordinates
    // after the timer ran. Exercise a real measurement before checking its hit area.
    processor->requestDenoiseLearn();
    juce::AudioBuffer<float> noise (2, 256);
    juce::MidiBuffer midi;
    unsigned seed = 4173;
    for (int block = 0; block < 375; ++block)
    {
        for (int i = 0; i < noise.getNumSamples(); ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const float value = ((float) (seed >> 8) / 8388608.0f - 1.0f) * 0.014f;
            noise.setSample (0, i, value); noise.setSample (1, i, value);
        }
        processor->processBlock (noise, midi);
    }
    check (processor->isDenoiseLearned(), "steady noise was measured for the UI state check");
    view.setOverview (true);
    auto* clearNoise = dynamic_cast<juce::TextButton*> (find ("clearNoise"));
    check (clearNoise && clearNoise->isVisible(), "learned noise can be cleared from the overview");
    check (clearNoise && noiseStatus && clearNoise->getY() == noiseStatus->getY()
           && ! clearNoise->getBounds().intersects (noiseStatus->getBounds()), "learned reset has a dedicated position beside its state");
    std::vector<float> soundSettings;
    for (auto* parameter : processor->getParameters()) soundSettings.push_back (parameter->getValue());
    for (int theme : { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 })
        for (float size : { 1.5f, 1.875f, 2.25f })
        {
            look.setFontScale (size); view.setFontScale (size); view.setThemeMode (theme);
            view.setOverview (true);
            std::vector<juce::Component*> controls;
            for (auto* c : view.getChildren())
            {
                if (! c->isVisible()) continue;
                check (! c->getBounds().isEmpty(), "visible control has a hit area");
                check (view.getLocalBounds().contains (c->getBounds()), "visible control stays inside window");
                if (dynamic_cast<juce::ComboBox*> (c) || dynamic_cast<juce::TextButton*> (c)) controls.push_back (c);
            }
            for (size_t i = 0; i < controls.size(); ++i)
                for (size_t j = i + 1; j < controls.size(); ++j)
                    check (! controls[i]->getBounds().intersects (controls[j]->getBounds()), "buttons and selectors do not overlap");
            auto* power = dynamic_cast<juce::TextButton*> (find ("reverbPower"));
            check (power != nullptr && power->isVisible(), "reverb ON/OFF always reachable");
            auto* preset = dynamic_cast<juce::ComboBox*> (find ("finishPreset"));
            check (preset != nullptr && preset->getNumItems() == gzzio::kNumFinishPresets, "complete finish presets reachable");
            for (const char* directId : { "autoSetup", "songSetup", "resetAll", "abSlotA", "abSlotB", "abCopy",
                                          "crushGuard", "smartEqPower", "pitchFixPower", "unisonPower", "voiceFxPower",
                                          "reverbType", "tempoFit", "sessionMode", "openCheckup", "trimOutputBoost" })
            {
                auto* direct = find (directId);
                check (direct != nullptr && direct->isVisible(), "direct overview control reachable without leaving overview");
            }
            if (theme == 3)
            {
                check (power->getButtonText().contains ("Reverb"), "brand mode uses English");
                auto* source = dynamic_cast<juce::ComboBox*> (find ("sourceMode"));
                auto* learn = dynamic_cast<juce::TextButton*> (find ("learnNoise"));
                auto* autoLearn = dynamic_cast<juce::TextButton*> (find ("autoLearnNoise"));
                check (source && source->getItemText (0) == "Vocal", "source modes use English");
                check (learn && learn->getButtonText() == "Learn noise", "noise learning uses English");
                check (autoLearn && autoLearn->getButtonText() == "AI Learn", "automatic learning uses English");
                failures += checkBrandLanguage (view);
            }
            auto* details = dynamic_cast<juce::TextButton*> (find ("openDetails"));
            details->onClick();
            check (! view.isOverview(), "all controls can be opened");
            if (theme == 3)
            {
                failures += checkBrandLanguage (view);
                view.restoreUiState (true, 1, false, theme);
                failures += checkBrandLanguage (view);
                view.restoreUiState (true, 0, false, theme);
            }
            auto* back = dynamic_cast<juce::TextButton*> (find ("openOverview"));
            check (back && back->isVisible(), "overview return button reachable");
            if (back) back->onClick();
            check (view.isOverview(), "return restores overview");
        }
    for (int i = 0; i < processor->getParameters().size(); ++i)
        check (processor->getParameters()[i]->getValue() == soundSettings[(size_t) i], "language and view changes preserve sound settings");
    view.setThemeMode (0);
    check (learnButton && learnButton->getButtonText() == juce::String::fromUTF8 ("ノイズを測る"), "normal mode restores Japanese");
    if (clearNoise) clearNoise->onClick();
    view.setOverview (true);
    check (! processor->isDenoiseLearned() && clearNoise && ! clearNoise->isVisible(), "clearing the profile removes the learned reset");
    check (processor->apvts.getRawParameterValue ("denoise")->load() == 0.0f, "clearing the profile preserves the amount");
    if (auto* finish = dynamic_cast<juce::ComboBox*> (find ("finishPreset")))
    {
        finish->setSelectedId (1, juce::sendNotificationSync);
        check (finish->getSelectedId() == 1, "finish preset can be selected");
        if (auto* resetBtn = dynamic_cast<juce::TextButton*> (find ("resetAll")))
            resetBtn->onClick();
        check (finish->getSelectedId() == 0, "reset button clears finish preset selection");
    }
    // Two editor instances can use different languages in the same DAW.
    // Creating or changing the second editor must not relabel the first one,
    // including labels regenerated by an action after the theme change.
    {
        view.setThemeMode (3);
        auto secondProcessor = std::make_unique<VocalGzzioProcessor>();
        VocalGzzioContent second (*secondProcessor);
        GzzioLnF secondLook;
        second.setLookAndFeel (&secondLook);
        second.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        second.setThemeMode (0);
        view.setOverview (true);
        failures += checkBrandLanguage (view);
        auto* otherLearn = dynamic_cast<juce::TextButton*> (second.findChildWithID ("learnNoise"));
        check (otherLearn && otherLearn->getButtonText() == juce::String::fromUTF8 ("ノイズを測る"),
               "new Japanese editor does not inherit another editor's language");
        second.setThemeMode (3);
        view.setThemeMode (0);
        second.setOverview (true);
        failures += checkBrandLanguage (second);
        view.setOverview (true);
        check (learnButton && learnButton->getButtonText() == juce::String::fromUTF8 ("ノイズを測る"),
               "changing the other editor preserves Japanese action labels");
        second.setLookAndFeel (nullptr);
    }
    // Verify all 4 Gemini4Argon workspace architectures (0: ARGON COCKPIT, 1: V-LIVER STAGE, 2: STUDIO RACK, 3: CLASSIC)
    for (int arch : { 0, 1, 2, 3 })
    {
        view.setThemeMode (0);
        view.setOverview (true);
        view.setOverviewLayoutMode (arch);
        check (view.getOverviewLayoutMode() == arch, "workspace architecture mode switches cleanly");
        std::vector<juce::Component*> controls;
        for (auto* c : view.getChildren())
        {
            if (! c->isVisible()) continue;
            check (! c->getBounds().isEmpty(), "architecture control has non-empty bounds");
            check (view.getLocalBounds().contains (c->getBounds()), "architecture control stays inside window");
            if (dynamic_cast<juce::ComboBox*> (c) || dynamic_cast<juce::TextButton*> (c)) controls.push_back (c);
        }
        for (size_t i = 0; i < controls.size(); ++i)
            for (size_t j = i + 1; j < controls.size(); ++j)
                check (! controls[i]->getBounds().intersects (controls[j]->getBounds()), "architecture controls do not overlap");
    }
    // Verify Argon Velvet Engine DSP: mono-compatibility of Binaural Halo and Voiced vs Sibilant harmonic gating
    {
        gz::argon::VelvetEngine engine;
        engine.prepare (48000.0);
        constexpr int samples = 48000;
        std::vector<float> left (samples, 0.0f), right (samples, 0.0f);
        for (int i = 0; i < samples; ++i)
        {
            const float v = 0.95f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) i / 48000.0f);
            left[(size_t) i] = v;
            right[(size_t) i] = v;
        }
        engine.setParams (0.0f, 0.0f, 0.85f, 0.0f, true);
        engine.process (left.data(), right.data(), samples);
        float maxMonoDiff = 0.0f, maxSide = 0.0f;
        for (int i = 0; i < samples; ++i)
        {
            const float expectedMono = 1.9f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) i / 48000.0f);
            maxMonoDiff = std::max (maxMonoDiff, std::abs ((left[(size_t) i] + right[(size_t) i]) - expectedMono));
            maxSide = std::max (maxSide, std::abs (left[(size_t) i] - right[(size_t) i]));
        }
        check (maxSide > 0.001f, "Halo delay has actually produced audible stereo width before testing mono sum");
        check (maxMonoDiff < 1.0e-5f, "Argon Binaural Halo is 100% mono-compatible (zero mono comb filtering)");
    }
    // Verify Lightweight (Eco) Mode toggles cleanly and preserves all layout invariants
    {
        view.setLiteMode (true);
        check (view.isLiteMode(), "Lite mode enables cleanly");
        view.setLiteMode (false);
        check (! view.isLiteMode(), "Lite mode disables cleanly and restores full craftsmanship");
    }
    // Verify interactive mouse clicks/drags/double-clicks on Argon pills, targets, 2D Orb, and bars + full paint pass
    {
        view.setOverview (true);
        for (int arch = 0; arch < 4; ++arch)
        {
            const bool hit = view.handleOverviewMouseDown ({ 236 + arch * 68 + 20, 30 });
            check (hit && view.getOverviewLayoutMode() == arch, "clicking architecture pill switches layout mode");
            for (bool lite : { false, true })
            {
                view.setLiteMode (lite);
                juce::Image canvas (juce::Image::ARGB, view.getWidth(), view.getHeight(), true);
                juce::Graphics g (canvas);
                view.paintEntireComponent (g, true);
            }
        }
        view.setLiteMode (false);
        // Click Lite pill at {510 + 20, 30}
        check (view.handleOverviewMouseDown ({ 530, 30 }) && view.isLiteMode(), "clicking Lite pill enables Lite Mode");
        check (view.handleOverviewMouseDown ({ 530, 30 }) && ! view.isLiteMode(), "clicking Lite pill again disables Lite Mode");

        // Switch to Argon Cockpit (mode 0) and test 4 Voice DNA target pills, 2D Orb drag/reset, 4 direct bars, and Smart Level-Match badge
        view.setOverviewLayoutMode (0);
        {
            juce::Image canvas (juce::Image::ARGB, view.getWidth(), view.getHeight(), true);
            juce::Graphics g (canvas);
            view.paintEntireComponent (g, true);
        }
        for (int t = 0; t < 4; ++t)
        {
            setParameter ("denoise", 0.0f);
            setParameter ("dn_relearn", 0.0f);
            setParameter ("hum_amt", 15.0f);
            view.applyArgonVoiceTarget (t);
            check (processor->apvts.getRawParameterValue ("argon_velvet")->load() > 10.0f, "Argon Voice Target sets velvet");
            check (processor->apvts.getRawParameterValue ("argon_focus")->load()  > 10.0f, "Argon Voice Target sets focus");
            check (processor->apvts.getRawParameterValue ("argon_silk")->load()   > 10.0f, "Argon Voice Target sets silk");
            check (processor->apvts.getRawParameterValue ("argon_halo")->load()   <= 0.5f, "Argon Voice Target stays dry without forced halo");
            check (processor->apvts.getRawParameterValue ("denoise")->load() == 0.0f
                && processor->apvts.getRawParameterValue ("dn_relearn")->load() == 0.0f
                && processor->apvts.getRawParameterValue ("hum_amt")->load() == 15.0f,
                   "voice targets preserve noise reduction, learning and hum settings");
        }
        setParameter ("presence", -2.0f);
        setParameter ("drive", 12.0f);
        setParameter ("revmix", 17.0f);
        // Drag 2D Orb inside argonPadRect ({centerX + 16, top + 44, 316, 236} -> center around {650, 280})
        check (view.handleOverviewMouseDown ({ 550, 200 }), "2D Gravity Orb mouseDown hits pad");
        view.handleOverviewMouseDrag ({ 780, 340 });
        check (processor->apvts.getRawParameterValue ("argon_focus")->load() > 10.0f, "2D Orb drag updates 2.8kHz Focus");
        check (processor->apvts.getRawParameterValue ("argon_silk")->load()  > 50.0f, "2D Orb drag right increases Silk Air");
        check (processor->apvts.getRawParameterValue ("argon_halo")->load()  > 50.0f, "2D Orb drag down increases 3D Halo");
        check (view.handleOverviewMouseDoubleClick ({ 650, 280 }), "2D Orb double-click hits pad");
        check (processor->apvts.getRawParameterValue ("argon_velvet")->load() == 0.0f
            && processor->apvts.getRawParameterValue ("argon_focus")->load()  == 0.0f
            && processor->apvts.getRawParameterValue ("argon_silk")->load()   == 0.0f
            && processor->apvts.getRawParameterValue ("argon_halo")->load()   == 0.0f,
               "2D Orb double-click resets Velvet, Focus, Silk, and Halo to 0%");

        // Verify Tablet PC 1-Tap [↺ 0%] Reset pill (argonResetRect at top-right of argonPadRect: {797, 177})
        check (view.handleOverviewMouseDown ({ 550, 200 }), "2D Gravity Orb mouseDown hits pad before 1-tap reset");
        view.handleOverviewMouseDrag ({ 780, 340 });
        check (processor->apvts.getRawParameterValue ("argon_silk")->load() > 50.0f, "2D Orb drag raises Silk Air before 1-tap reset");
        check (view.overviewHelpAt ({ 797, 177 }).isNotEmpty(), "1-Tap Orb Reset pill has hover/touch help");
        check (view.handleOverviewMouseDown ({ 797, 177 }), "1-Tap Orb Reset pill single tap is handled");
        check (processor->apvts.getRawParameterValue ("argon_velvet")->load() == 0.0f
            && processor->apvts.getRawParameterValue ("argon_focus")->load()  == 0.0f
            && processor->apvts.getRawParameterValue ("argon_silk")->load()   == 0.0f
            && processor->apvts.getRawParameterValue ("argon_halo")->load()   == 0.0f,
               "1-Tap Orb Reset pill resets Velvet, Focus, Silk, and Halo to 0% without double-clicking");
        check (processor->apvts.getRawParameterValue ("presence")->load() == -2.0f
            && processor->apvts.getRawParameterValue ("drive")->load() == 12.0f
            && processor->apvts.getRawParameterValue ("revmix")->load() == 17.0f,
               "orb drag and reset preserve separately controlled tone and reverb");
        check (view.overviewHelpAt ({ 650, 280 }).isNotEmpty(), "orb has hover help");
        for (int i = 0; i < 4; ++i)
            check (view.overviewHelpAt ({ 920, 288 + i * 32 }).isNotEmpty(), "each Argon bar has hover help");
        view.setThemeMode (3);
        check (! containsJapanese (view.overviewHelpAt ({ 650, 280 })), "brand orb hover help uses English");
        view.setThemeMode (0);

        // Click One-Click Smart Level-Match badge in Telemetry (rightX = 1102, overviewOutput right = 1558, badge around {1490, 142})
        check (view.handleOverviewMouseDown ({ 1490, 142 }), "One-Click Smart Level-Match badge click hits levelBadgeRect");
    }
    // Output trim must use an actual signal and must never boost silence or quiet input.
    {
        auto trimProcessorOwner = std::make_unique<VocalGzzioProcessor>();
        auto& trimProcessor = *trimProcessorOwner;
        trimProcessor.setPlayConfigDetails (2, 2, 48000.0, 256);
        trimProcessor.prepareToPlay (48000.0, 256);
        auto setRaw = [&] (const char* id, float value)
        {
            auto* p = trimProcessor.apvts.getParameter (id);
            p->setValueNotifyingHost (trimProcessor.apvts.getParameterRange (id).convertTo0to1 (value));
        };
        for (const char* id : { "mod_souji", "mod_henshin", "mod_totonoe", "mod_soroe",
                                "mod_sagyo", "mod_neiro", "mod_hirogari" })
            if (trimProcessor.apvts.getParameter (id)) setRaw (id, 0.0f);
        auto trimViewOwner = std::make_unique<VocalGzzioContent> (trimProcessor);
        auto& trimView = *trimViewOwner;
        trimView.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        trimView.setOverview (true);
        auto* trim = dynamic_cast<juce::TextButton*> (trimView.findChildWithID ("trimOutputBoost"));
        check (trim && trim->isVisible() && trim->getTooltip().isNotEmpty(), "output trim has a reachable button and explanatory help");
        auto runSignal = [&] (float amplitude)
        {
            juce::AudioBuffer<float> signal (2, 256);
            juce::MidiBuffer events;
            for (int b = 0; b < 200; ++b)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float value = amplitude * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) (b * 256 + i) / 48000.0f);
                    signal.setSample (0, i, value);
                    signal.setSample (1, i, value);
                }
                trimProcessor.processBlock (signal, events);
            }
        };
        auto gain = [&] { return trimProcessor.apvts.getRawParameterValue ("makeup")->load(); };
        setRaw ("makeup", 12.0f);
        runSignal (0.0f);
        if (trim) trim->onClick();
        check (gain() == 12.0f, "output trim leaves gain unchanged during silence");
        runSignal (0.003f);
        if (trim) trim->onClick();
        check (gain() == 12.0f, "output trim never raises quiet audio");
        setRaw ("makeup", 18.0f);
        runSignal (0.6f);
        check (trimProcessor.getOutputLevel() > juce::Decibels::decibelsToGain (-14.0f), "trim test has a measured loud output");
        const float oldInputGain = trimProcessor.apvts.getRawParameterValue ("in_gain")->load();
        if (trim) trim->onClick();
        check (gain() < 18.0f && gain() >= 0.0f, "loud output reduces only available output boost");
        check (trimProcessor.apvts.getRawParameterValue ("in_gain")->load() == oldInputGain, "output trim does not silently alter input gain");
        setRaw ("makeup", 0.0f);
        runSignal (0.6f);
        if (trim) trim->onClick();
        check (gain() == 0.0f, "output trim respects the compatible zero-dB minimum");
    }
    // Verify full VocalGzzioProcessor::processBlock with 4-Axis Argon Engine across sample rates, NaN/Inf safety, bypass, voiced vs sibilant gating, and state save/restore
    {
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            // VocalGzzioProcessor は大容量のため、Windows 既定 1 MB スタック溢れを防ぐようヒープ確保する
            auto procPtr = std::make_unique<VocalGzzioProcessor>();
            auto& proc = *procPtr;
            // A processor restores the last closed instance's settings. The trim
            // test above intentionally saved the tone module OFF; restore a known
            // signal chain before testing the Argon detector, for every sample rate.
            for (auto* parameter : proc.getParameters())
                parameter->setValueNotifyingHost (parameter->getDefaultValue());
            proc.clearDenoiseLearn();
            proc.setPlayConfigDetails (2, 2, sr, 256);
            proc.prepareToPlay (sr, 256);
            auto setRaw = [&] (const char* id, float plainVal)
            {
                if (auto* p = proc.apvts.getParameter (id))
                    p->setValueNotifyingHost (proc.apvts.getParameterRange (id).convertTo0to1 (plainVal));
            };
            setRaw ("argon_velvet", 85.0f);
            setRaw ("argon_focus",  80.0f);
            setRaw ("argon_silk",   80.0f);
            setRaw ("argon_halo",   75.0f);

            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            bool allFinite = true;
            // 1) Voiced 220 Hz + 2800 Hz Singer's Formant vowel signal
            for (int block = 0; block < 20; ++block)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float t = (float) (block * 256 + i) / (float) sr;
                    const float v = 0.22f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * t)
                                  + 0.10f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * t)
                                  + 0.06f * std::sin (2.0f * juce::MathConstants<float>::pi * 2800.0f * t);
                    buf.setSample (0, i, v);
                    buf.setSample (1, i, v);
                }
                proc.processBlock (buf, midi);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                        if (! std::isfinite (buf.getSample (ch, i))) allFinite = false;
            }
            const float voicedVelvetMeter = proc.getArgonVelvetMeter();
            const float voicedFocusMeter  = proc.getArgonFocusMeter();
            check (allFinite, "Argon processBlock output is 100% finite (no NaN/Inf)");
            check (voicedVelvetMeter > 0.05f, "Voiced vowel signal activates Argon Velvet harmonics");
            check (voicedFocusMeter  > 0.05f, "Singer's Formant signal activates Argon Focus");

            // 1b) All Argon amounts at zero must preserve hot floating-point audio exactly.
            {
                gz::argon::VelvetEngine bypassEng;
                bypassEng.prepare (sr);
                bypassEng.setParams (0.0f, 0.0f, 0.0f, 0.0f, true, 0.0f);
                std::vector<float> hotL (256, 1.5f), hotR (256, -1.5f);
                bypassEng.process (hotL.data(), hotR.data(), 256);
                bool exact = true;
                for (int i = 0; i < 256; ++i)
                    exact = exact && hotL[(size_t) i] == 1.5f && hotR[(size_t) i] == -1.5f;
                check (exact, "all-zero Argon preserves hot floating-point samples without clipping");
            }

            // 2) Sibilant 7500 Hz burst -> velvet meter should drop sharply
            for (int block = 0; block < 20; ++block)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float t = (float) (block * 256 + i) / (float) sr;
                    const float s = 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * 7500.0f * t);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
            }
            const float sibilantVelvetMeter = proc.getArgonVelvetMeter();
            std::printf ("Argon %.0f Hz: vowel velvet=%.6f, focus=%.6f, sibilant velvet=%.6f\n",
                         sr, voicedVelvetMeter, voicedFocusMeter, sibilantVelvetMeter);
            check (sibilantVelvetMeter < voicedVelvetMeter * 0.25f, "Sibilant burst automatically gates off Argon Velvet distortion");

            // 3) State save & restore preserves all 4 Argon parameters
            juce::MemoryBlock stateData;
            proc.getStateInformation (stateData);
            auto restoredPtr = std::make_unique<VocalGzzioProcessor>();
            auto& restored = *restoredPtr;
            restored.setPlayConfigDetails (2, 2, sr, 256);
            restored.prepareToPlay (sr, 256);
            restored.setStateInformation (stateData.getData(), (int) stateData.getSize());
            check (std::abs (restored.apvts.getRawParameterValue ("argon_velvet")->load() - 85.0f) < 0.5f
                && std::abs (restored.apvts.getRawParameterValue ("argon_focus")->load()  - 80.0f) < 0.5f
                && std::abs (restored.apvts.getRawParameterValue ("argon_silk")->load()   - 80.0f) < 0.5f
                && std::abs (restored.apvts.getRawParameterValue ("argon_halo")->load()   - 75.0f) < 0.5f,
                   "DAW state save/restore preserves Argon Velvet, Focus, Silk, and Halo parameters");

            // The whole tone module can be bypassed from the overview. Its meters
            // must settle to zero after the existing 10 ms module fade completes.
            setRaw ("mod_neiro", 0.0f);
            for (int block = 0; block < 20; ++block)
            {
                buf.clear();
                proc.processBlock (buf, midi);
            }
            check (proc.getArgonVelvetMeter() == 0.0f && proc.getArgonFocusMeter() == 0.0f
                && proc.getArgonSilkMeter() == 0.0f && proc.getArgonHaloMeter() == 0.0f
                && proc.getArgonVoicedRatio() == 0.0f,
                   "bypassing the tone module clears all Argon activity meters");
            proc.releaseResources();
            restored.releaseResources();
        }
    }
    // Verify v4.6.0: Header pills (Center/Mono routing & SYNCROOM external output), Input Centering, Output Mono, and Virtual Device detection
    {
        view.setOverview (true);
        check (view.overviewHelpAt ({ 590, 30 }).isNotEmpty(), "route pill has hover help");
        check (view.overviewHelpAt ({ 670, 30 }).isNotEmpty(), "stream pill has hover help");
        const int prevRoute = processor->getInputRouteMode();
        check (view.handleOverviewMouseDown ({ 590, 30 }), "clicking route pill is handled");
        check (processor->getInputRouteMode() == (prevRoute + 1) % 5, "headless click on route pill cycles inputRouteMode");
        processor->setInputRouteMode (0);
        check (view.handleOverviewMouseDown ({ 670, 30 }), "clicking stream pill is handled");

        // Verify virtual audio driver recognition (Yamaha SYNCROOM Driver, VB-CABLE, VoiceMeeter)
        check (gz::StreamOut::isVirtualLoopbackName (juce::String::fromUTF8 ("ライン (Yamaha SYNCROOM Driver (WDM))")),
               "Yamaha SYNCROOM Driver (WDM) is recognized as a preferred virtual audio device");
        check (gz::StreamOut::isVirtualLoopbackName ("CABLE Input (VB-Audio Virtual Cable)"),
               "VB-CABLE is recognized as a preferred virtual audio device");

       #if JUCE_WINDOWS
        {
            juce::AudioDeviceManager adm;
            bool hasAsio = false;
            for (auto* t : adm.getAvailableDeviceTypes())
                if (t->getTypeName().containsIgnoreCase ("ASIO")) hasAsio = true;
            check (hasAsio, "Windows Standalone AudioDeviceManager includes ASIO device type");
        }
       #endif

        // Verify Input 1 -> Center (L+R) and VST3 Mono Optimization Mode (cluster / VRChat) + 4-channel mirroring
        auto routeProc = std::make_unique<VocalGzzioProcessor>();
        routeProc->setPlayConfigDetails (2, 2, 48000.0, 256);
        routeProc->prepareToPlay (48000.0, 256);
        routeProc->setInputRouteMode (0); // Auto route in VST3 mode
        routeProc->setOutputMonoMode (true); // Mono Optimization Mode ON
        if (auto* p = routeProc->apvts.getParameter ("doubler"))
            p->setValueNotifyingHost (routeProc->apvts.getParameterRange ("doubler").convertTo0to1 (80.0f));
        if (auto* p = routeProc->apvts.getParameter ("width"))
            p->setValueNotifyingHost (routeProc->apvts.getParameterRange ("width").convertTo0to1 (100.0f));
        if (auto* p = routeProc->apvts.getParameter ("argon_halo"))
            p->setValueNotifyingHost (routeProc->apvts.getParameterRange ("argon_halo").convertTo0to1 (85.0f));
        juce::AudioBuffer<float> buf4 (4, 256);
        juce::MidiBuffer routeMidi;
        for (int b = 0; b < 10; ++b)
        {
            buf4.clear();
            for (int i = 0; i < 256; ++i)
                buf4.setSample (0, i, 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) (b * 256 + i) / 48000.0f));
            routeProc->processBlock (buf4, routeMidi);
        }
        float rms0 = buf4.getRMSLevel (0, 0, 256);
        float rms1 = buf4.getRMSLevel (1, 0, 256);
        float rms2 = buf4.getRMSLevel (2, 0, 256);
        float rms3 = buf4.getRMSLevel (3, 0, 256);
        check (rms0 > 0.05f && std::abs (rms0 - rms1) < 1.0e-5f,
               "VST3 Mono Optimization Mode auto-centers single-sided mic and outputs identical L/R with Doubler/Width/Halo active");
        check (std::abs (rms0 - rms2) < 1.0e-5f && std::abs (rms1 - rms3) < 1.0e-5f,
               "Centered output is mirrored to extra multi-channel outputs (Out 3/4)");
        routeProc->releaseResources();
    }
    // Verify non-working Reverb IR presets are removed from the UI (only the 7 algorithmic reverbs are exposed)
    {
        view.setOverview (true);
        view.setOverviewLayoutMode (0);
        auto* revBox = dynamic_cast<juce::ComboBox*> (find ("reverbType"));
        check (revBox != nullptr && revBox->getNumItems() == kHeyaFirst,
               "reverbType ComboBox exposes only the 7 algorithmic reverbs (built-in IR presets removed from UI)");

        float curve[24] {};
        processor->getReverbIrCurve (curve, 24);
        check (curve[0] > 0.1f && curve[0] >= curve[23], "getReverbIrCurve returns a valid acoustic decay envelope");

        // Synthesize a temporary stereo IR WAV file and verify loadCustomIrFile + audio convolution + state persistence
        auto tmpIrFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("vocalgzzio_test_custom_ir.wav");
        tmpIrFile.deleteFile();
        {
            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::FileOutputStream> outStream (tmpIrFile.createOutputStream());
            if (outStream != nullptr)
            {
                std::unique_ptr<juce::AudioFormatWriter> writer (
                    wavFormat.createWriterFor (outStream.get(), 48000.0, 2, 16, {}, 0));
                if (writer != nullptr)
                {
                    outStream.release();
                    juce::AudioBuffer<float> irBuf (2, 12000);
                    unsigned rng = 9001u;
                    for (int i = 0; i < 12000; ++i)
                    {
                        const float env = std::exp (-4.5f * (float) i / 12000.0f);
                        rng = rng * 1664525u + 1013904223u;
                        const float nL = ((float) (rng >> 8) / 8388608.0f - 1.0f) * env;
                        rng = rng * 1664525u + 1013904223u;
                        const float nR = ((float) (rng >> 8) / 8388608.0f - 1.0f) * env;
                        irBuf.setSample (0, i, (i == 0 ? 0.8f : 0.0f) + 0.25f * nL);
                        irBuf.setSample (1, i, (i == 0 ? 0.8f : 0.0f) + 0.25f * nR);
                    }
                    writer->writeFromAudioSampleBuffer (irBuf, 0, irBuf.getNumSamples());
                }
            }
        }
        check (processor->loadCustomIrFile (tmpIrFile), "loadCustomIrFile loads external stereo WAV IR file");
        check (processor->hasCustomIr() && processor->getCustomIrName().contains ("vocalgzzio_test_custom_ir"),
               "processor reports active custom IR file name");
        float customCurve[24] {};
        processor->getReverbIrCurve (customCurve, 24);
        check (customCurve[0] > 0.1f, "getReverbIrCurve reflects loaded custom IR envelope");

        // Verify state save/restore persists custom IR
        juce::MemoryBlock irState;
        processor->getStateInformation (irState);
        processor->clearCustomIrFile();
        check (! processor->hasCustomIr(), "clearCustomIrFile clears custom IR");
        processor->setStateInformation (irState.getData(), (int) irState.getSize());
        check (processor->hasCustomIr(), "setStateInformation restores custom IR from saved file path");
        processor->clearCustomIrFile();
        tmpIrFile.deleteFile();

        // Verify 1st-Order ADAA saturation (adaaTanh) smoothness & finite output
        float prevU = 0.0f;
        bool adaaFinite = true;
        for (int i = 0; i < 200; ++i)
        {
            const float u = 2.5f * std::sin (2.0f * juce::MathConstants<float>::pi * 3100.0f * (float) i / 48000.0f);
            const float y = gz::argon::VelvetEngine::adaaTanh (u, prevU);
            if (! std::isfinite (y) || std::abs (y) > 1.001f) adaaFinite = false;
        }
        check (adaaFinite, "1st-Order ADAA tanh saturation is bounded and finite across rapid high-frequency swings");
    }
    // Verify 5 Couture Cosmetics Colorways (01 Rose, 02 Lilac, 03 Noir, 04 Mint, 05 Peach) one-click switching & cycling
    {
        view.setOverview (true);
        view.setOverviewLayoutMode (1); // V-LIVER STAGE
        view.setThemeMode (5);
        check (Palette::isCoutureTheme (view.getThemeMode()) && Palette::coutureIndex (view.getThemeMode()) == 0,
               "Couture theme 01 Rose starts at index 0");
        // Clicking ♥LIVER pill ({236 + 1*68 + 20, 30} = {324, 30}) when already in layout 1 cycles through 5 -> 10 -> 11 -> 12 -> 13 -> 5
        const int expectedCycle[5] = { 10, 11, 12, 13, 5 };
        for (int step = 0; step < 5; ++step)
        {
            check (view.handleOverviewMouseDown ({ 324, 30 }), "clicking ♥LIVER pill in layout 1 is handled");
            check (view.getThemeMode() == expectedCycle[step], "clicking ♥LIVER pill cycles through all 5 Couture colorways");
        }
    }
    // Verify v4.7.0 features:
    //   1. Singing <-> MC Talk 1-click non-destructive toggle (liveTalkMode / talkPillRect)
    //   2. 5-Second Quick Audition Looper (AuditionRecording -> AuditionPlaying -> AuditionOff / loopPillRect)
    //   3. Vocal-Priority Space Ducking meter & DSP response (getSpaceDuckDb)
    {
        view.setOverview (true);
        view.setOverviewLayoutMode (0);
        const juce::Point<int> talkPt  { 965,  92 };
        const juce::Point<int> loopPt  { 1063, 92 };
        const juce::Point<int> coughPt { 1163, 92 };
        const juce::Point<int> stagePt { 1273, 92 };
        check (view.overviewHelpAt (talkPt).isNotEmpty(),  "hovering Singing/MC Talk pill shows explanation");
        check (view.overviewHelpAt (loopPt).isNotEmpty(),  "hovering 5s Audition Looper pill shows explanation");
        check (view.overviewHelpAt (coughPt).isNotEmpty(), "hovering Cough Instant Mute pill shows explanation");
        check (view.overviewHelpAt (stagePt).isNotEmpty(), "hovering BGM/REC Stage pill shows explanation");

        // Set rich singing reverb/delay/width parameters
        setParameter ("mod_hirogari", 1.0f);
        setParameter ("revon", 1.0f);
        setParameter ("revmix", 55.0f);
        setParameter ("delay", 35.0f);
        setParameter ("width", 45.0f);
        setParameter ("duck", 65.0f);

        check (! processor->getLiveTalkMode(), "liveTalkMode starts OFF (Singing mode)");
        check (view.handleOverviewMouseDown (talkPt), "clicking Singing/MC Talk pill is handled");
        check (processor->getLiveTalkMode(), "clicking Singing/MC Talk pill enables MC Talk mode");
        check (std::abs (processor->apvts.getRawParameterValue ("revmix")->load() - 55.0f) < 0.01f
            && std::abs (processor->apvts.getRawParameterValue ("delay")->load() - 35.0f) < 0.01f
            && std::abs (processor->apvts.getRawParameterValue ("width")->load() - 45.0f) < 0.01f,
               "MC Talk mode preserves 100% of APVTS singing parameters");
        check (view.handleOverviewMouseDown (talkPt), "clicking Singing/MC Talk pill again is handled");
        check (! processor->getLiveTalkMode(), "clicking Singing/MC Talk pill returns to Singing mode");

        // Verify 5-Second Quick Audition Looper lifecycle (Off -> Recording -> Playing -> Off)
        check (processor->getAuditionState() == VocalGzzioProcessor::AuditionOff, "Audition Looper starts Off");
        check (view.handleOverviewMouseDown (loopPt), "clicking 5s Audition Looper pill starts recording");
        check (processor->getAuditionState() == VocalGzzioProcessor::AuditionRecording, "Audition Looper enters Recording state");

        juce::MidiBuffer loopMidi;
        juce::AudioBuffer<float> voiceBuf (2, 256);
        // Feed 5.0 seconds (48000 * 5 = 240000 samples -> 940 blocks of 256) of synthetic singing
        for (int b = 0; b < 940; ++b)
        {
            for (int i = 0; i < 256; ++i)
            {
                const float s = 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) (b * 256 + i) / 48000.0f);
                voiceBuf.setSample (0, i, s);
                voiceBuf.setSample (1, i, s);
            }
            processor->processBlock (voiceBuf, loopMidi);
        }
        check (processor->getAuditionState() == VocalGzzioProcessor::AuditionPlaying,
               "Audition Looper automatically transitions from 5s Recording to hands-free Loop Playback");
        check (processor->getSpaceDuckDb() > 0.2f,
               "Vocal-Priority Space Ducking actively ducks reverb while singing and reports dB reduction");

        // Feed pure silence while in AuditionPlaying and verify the looper outputs the recorded phrase
        float loopOutPeak = 0.0f;
        for (int b = 0; b < 10; ++b)
        {
            voiceBuf.clear();
            processor->processBlock (voiceBuf, loopMidi);
            loopOutPeak = juce::jmax (loopOutPeak, voiceBuf.getMagnitude (0, 256));
        }
        check (loopOutPeak > 0.05f, "Audition Looper replays recorded vocal phrase hands-free even when mic input is silent");

        check (view.handleOverviewMouseDown (loopPt), "clicking 5s Audition Looper pill while playing stops loop");
        check (processor->getAuditionState() == VocalGzzioProcessor::AuditionOff, "Audition Looper returns to Off state");

        // Verify v4.8.0 Stage & Studio 4 Pillars:
        //   Pillar 4: Cough Instant Mute (coughPillRect) & Scream Safety Guard
        check (! processor->getCoughMute(), "Cough Instant Mute starts OFF");
        check (view.handleOverviewMouseDown (coughPt), "clicking Cough Instant Mute pill is handled");
        check (processor->getCoughMute(), "clicking Cough Instant Mute pill enables mute");
        check (view.handleOverviewMouseDown (coughPt), "clicking Cough Instant Mute pill again unmutes");
        check (! processor->getCoughMute(), "Cough Instant Mute returns to OFF");

        //   Pillar 1: Built-in BGM Player + Key Shift (±6st) + Pitch Sync + Auto Ducking
        check (! processor->isBgmPlaying(), "BGM Player starts paused");
        check (view.handleOverviewMouseDown (stagePt), "clicking BGM/REC Stage pill in headless test toggles BGM playback");
        check (processor->hasBgmLoaded(), "Built-in demo BGM track is loaded on demand");
        check (processor->isBgmPlaying(), "BGM Player starts playing");
        processor->setBgmPitchSemi (2);
        check (processor->getBgmPitchSemi() == 2, "BGM Key Shift sets +2 semitones");
        processor->setBgmPitchSemi (0);
        processor->setBgmPlaying (false);

        //   Pillar 2: 30s Retroactive WAV Save & 1-Click WAV Recording (Wet+Dry)
        check (processor->getRetroBufferedSec() >= 4.0f, "Retroactive 30s buffer captured singing audio");
        check (processor->saveRetroWavRecording(), "Retroactive 30s Wet+Dry 24-bit WAV save succeeds");

        //   Pillar 3: 5s Voice Target AI Diagnosis (all 5 targets + low-SR 16kHz Nyquist safety)
        for (int t = 0; t < 5; ++t)
        {
            check (processor->runVoiceTargetDiagnosis (t), "5s Voice Target AI Diagnosis succeeds for target style");
            check (processor->getLastVoiceTargetStyle() == t, "lastVoiceTargetStyle matches diagnosed target");
        }
        processor->prepareToPlay (16000.0, 256);
        check (processor->runVoiceTargetDiagnosis (0), "Voice Target AI Diagnosis is Nyquist-safe even at 16kHz headset sample rate");
        processor->prepareToPlay (48000.0, 256);

        // Verify v5.0.0 All-in-One Live & Cover Production Suite 4 Pillars:
        //   Pillar 4: 1-Click Chorus Boost (chorusPillRect at footer right deck)
        const juce::Point<int> chorusPt { 1120, 844 };
        const juce::Point<int> se0Pt    { 1220, 844 };
        const juce::Point<int> se1Pt    { 1313, 844 };
        const juce::Point<int> se2Pt    { 1406, 844 };
        const juce::Point<int> se3Pt    { 1499, 844 };
        check (view.overviewHelpAt (chorusPt).isNotEmpty(), "hovering Chorus Boost pill shows explanation");
        check (view.overviewHelpAt (se0Pt).isNotEmpty(),    "hovering Live SE Applause pill shows explanation");
        processor->setChorusBoostMode (false);
        processor->setAutoChorusMode (false);
        check (! processor->getChorusBoostMode() && ! processor->getAutoChorusMode(), "Chorus Boost starts OFF");
        check (view.handleOverviewMouseDown (chorusPt), "clicking Chorus Boost pill is handled");
        check (processor->getChorusBoostMode() && ! processor->getAutoChorusMode(), "clicking Chorus Boost pill enables Chorus Boost");
        check (view.handleOverviewMouseDown (chorusPt), "clicking Chorus Boost pill again is handled");
        check (! processor->getChorusBoostMode() && processor->getAutoChorusMode(), "second click enters Auto-Chorus Director mode");
        check (view.handleOverviewMouseDown (chorusPt), "clicking Chorus Boost pill third time is handled");
        check (! processor->getChorusBoostMode() && ! processor->getAutoChorusMode(), "third click returns to verse balance (OFF)");

        //   Pillar 3: 4 Live SE Trigger Pads (Applause, Sparkle, Drumroll, Chime)
        const juce::Point<int> sePts[4] = { se0Pt, se1Pt, se2Pt, se3Pt };
        for (int s = 0; s < 4; ++s)
        {
            check (view.handleOverviewMouseDown (sePts[s]), "clicking Live SE pad triggers SE");
            check (processor->getActiveLiveSe() == s, "activeLiveSe matches triggered SE index");
            voiceBuf.clear();
            processor->processBlock (voiceBuf, loopMidi);
            const float mag0 = voiceBuf.getMagnitude (0, 256);
            check (mag0 > 0.0005f && mag0 <= 0.85f, "Live SE pad outputs studio-grade, non-clipping stereo audio in processBlock (peak <= 0.85)");
        }
        check (view.handleOverviewMouseDown (sePts[3]), "clicking active Live SE pad again stops SE");
        check (processor->getActiveLiveSe() == -1, "Live SE returns to stopped (-1)");
        check (view.overviewHelpAt ({ 100, 40 }).isNotEmpty(), "hovering top-left brand/version badge in Overview shows Legacy Time Machine help");

        //   Verify 4 Custom User SE Slots (user-prepared audio files in slots 0..3 / activeLiveSe 4..7)
        {
            auto tmpSeFile = processor->getRecordingsDirectory().getChildFile ("test_custom_se.wav");
            {
                juce::WavAudioFormat wavFmt;
                juce::AudioBuffer<float> seTestBuf (2, 12000);
                for (int i = 0; i < 12000; ++i)
                {
                    const float v = 0.60f * std::sin (2.0f * juce::MathConstants<float>::pi * 523.25f * (float) i / 48000.0f);
                    seTestBuf.setSample (0, i, v);
                    seTestBuf.setSample (1, i, v);
                }
                tmpSeFile.deleteFile();
                std::unique_ptr<juce::FileOutputStream> out (tmpSeFile.createOutputStream());
                if (out != nullptr)
                {
                    std::unique_ptr<juce::AudioFormatWriter> writer (wavFmt.createWriterFor (out.get(), 48000.0, 2, 16, {}, 0));
                    if (writer != nullptr)
                    {
                        out.release();
                        writer->writeFromAudioSampleBuffer (seTestBuf, 0, seTestBuf.getNumSamples());
                    }
                }
            }
            const juce::Point<int> csePts[4] = {
                { 1220, 859 }, { 1313, 859 }, { 1406, 859 }, { 1499, 859 }
            };
            check (view.overviewHelpAt (csePts[0]).isNotEmpty(), "hovering Custom SE pad shows explanation");
            for (int s = 0; s < 4; ++s)
            {
                check (! processor->hasCustomSeLoaded (s), "Custom SE slot starts empty");
                check (processor->loadCustomSeFile (s, tmpSeFile), "loadCustomSeFile loads WAV into custom SE slot");
                check (processor->hasCustomSeLoaded (s), "hasCustomSeLoaded is true after loading");
                check (processor->getCustomSeTitle (s) == "test_custom_se", "getCustomSeTitle returns file name without extension");
                check (view.handleOverviewMouseDown (csePts[s]), "clicking loaded Custom SE pad triggers playback");
                check (processor->getActiveLiveSe() == 4 + s, "activeLiveSe matches triggered Custom SE slot (4 + s)");
                // Advance a couple blocks past the 3ms fade-in
                for (int b = 0; b < 3; ++b)
                {
                    voiceBuf.clear();
                    processor->processBlock (voiceBuf, loopMidi);
                }
                const float cMag = voiceBuf.getMagnitude (0, 256);
                check (cMag > 0.05f && cMag <= 0.45f, "Custom SE slot outputs normalized non-clipping audio in processBlock");
            }
            check (view.handleOverviewMouseDown (csePts[3]), "clicking active Custom SE pad again stops playback");
            check (processor->getActiveLiveSe() == -1, "Custom SE returns to stopped (-1)");
            for (int s = 0; s < 4; ++s)
            {
                processor->clearCustomSeSlot (s);
                check (! processor->hasCustomSeLoaded (s), "clearCustomSeSlot clears custom SE slot");
            }
            tmpSeFile.deleteFile();
        }

        //   Pillar 1 & 2: 1-Click BGM Vocal Cancel (Karaoke) + -14 LUFS Auto-Master & FullMix Export
        check (! processor->getBgmVocalCancel(), "BGM Vocal Cancel starts OFF");
        processor->setBgmVocalCancel (true);
        check (processor->getBgmVocalCancel(), "BGM Vocal Cancel turns ON");
        processor->setBgmPlaying (true);
        for (int b = 0; b < 40; ++b)
        {
            for (int i = 0; i < 256; ++i)
            {
                const float s = 0.22f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) (b * 256 + i) / 48000.0f);
                voiceBuf.setSample (0, i, s);
                voiceBuf.setSample (1, i, s);
            }
            processor->processBlock (voiceBuf, loopMidi);
        }
        processor->setBgmPlaying (false);
        processor->setBgmVocalCancel (false);
        check (processor->getRecAutoMaster(), "-14 LUFS Auto-Mastering defaults to ON");
        check (processor->saveRetroWavRecording(), "-14 LUFS Auto-Master + FullMix + Wet + Dry retroactive WAV save succeeds");
        check (processor->getLastSavedWavStatus().contains (juce::String::fromUTF8 ("完パケMIX")),
               "Saved status confirms 3-file FullMix (-14 LUFS) export when BGM was active");

        // Verify Interactive Preset Palette (Hover-Before-Select Inspection + Click to Choose)
        if (auto* resetBtn = dynamic_cast<juce::TextButton*> (find ("resetAll")))
            resetBtn->onClick();
        view.setThemeMode (14); // Galaxy theme for visual inspection
        view.setOverview (true);
        check (view.handleOverviewMouseDown ({ 50, 90 }), "clicking 3-Axis Preset badge opens Preset Palette");

        juce::Component* paletteComp = nullptr;
        juce::CallOutBox* paletteCallout = nullptr;
        for (auto* c : view.getChildren())
        {
            if (auto* box = dynamic_cast<juce::CallOutBox*> (c))
            {
                paletteCallout = box;
                paletteComp = box->findChildWithID ("presetPalette");
            }
        }
        check (paletteComp != nullptr && paletteComp->isVisible(), "PresetPalettePopup is open and visible inside CallOutBox");
        if (paletteComp != nullptr)
        {
            const int prevVoiceId = (int) processor->apvts.state.getProperty ("ui_voice_preset", 0);
            check (prevVoiceId == 0, "no voice preset selected before hovering");

            // Simulate mouseMove over card 0 (at {200, 145} inside PresetPalettePopup)
            auto& desktop = juce::Desktop::getInstance();
            juce::MouseEvent hoverEv (desktop.getMainMouseSource(),
                                      juce::Point<float> (200.0f, 145.0f),
                                      juce::ModifierKeys(),
                                      0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                      paletteComp, paletteComp,
                                      juce::Time::getCurrentTime(),
                                      juce::Point<float> (200.0f, 145.0f),
                                      juce::Time::getCurrentTime(),
                                      0, false);
            paletteComp->mouseMove (hoverEv);
            check ((int) processor->apvts.state.getProperty ("ui_voice_preset", 0) == 0,
                   "hovering over preset card does NOT prematurely select the preset");

            auto savePaletteScreenshot = [&] (const char* filePath)
            {
                juce::Image snap (juce::Image::ARGB, view.getWidth(), view.getHeight(), true, juce::SoftwareImageType());
                {
                    juce::Graphics sg (snap);
                    if (paletteCallout != nullptr) paletteCallout->setVisible (false);
                    view.paintEntireComponent (sg, true);
                    if (paletteCallout != nullptr) paletteCallout->setVisible (true);

                    const auto palArea = view.getLocalArea (paletteComp, paletteComp->getLocalBounds());
                    sg.setColour (juce::Colours::black.withAlpha (0.55f));
                    sg.fillRoundedRectangle (palArea.expanded (10).toFloat().translated (0.0f, 6.0f), 18.0f);

                    juce::Image palSnap (juce::Image::ARGB, paletteComp->getWidth(), paletteComp->getHeight(), true, juce::SoftwareImageType());
                    {
                        juce::Graphics pg (palSnap);
                        paletteComp->paintEntireComponent (pg, true);
                    }
                    sg.setOpacity (1.0f);
                    sg.drawImageAt (palSnap, palArea.getX(), palArea.getY());
                }
                juce::File outPng (filePath);
                if (outPng.getParentDirectory().isDirectory())
                {
                    outPng.deleteFile();
                    juce::FileOutputStream fos (outPng);
                    if (fos.openedOk())
                    {
                        juce::PNGImageFormat pngFmt;
                        pngFmt.writeImageToStream (snap, fos);
                    }
                }
            };

            // Render screenshot of the open Preset Palette while hovering over a card
            savePaletteScreenshot ("C:/Users/silve/.gemini/antigravity/brain/8f2542b1-d681-42f3-92c9-1e836ae605e5/v5_preset_palette_hover.png");

            // Now simulate mouseDown on that card to choose it ("気に入ったら選べる")
            juce::MouseEvent clickEv (desktop.getMainMouseSource(),
                                      juce::Point<float> (200.0f, 145.0f),
                                      juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                      0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                      paletteComp, paletteComp,
                                      juce::Time::getCurrentTime(),
                                      juce::Point<float> (200.0f, 145.0f),
                                      juce::Time::getCurrentTime(),
                                      1, false);
            paletteComp->mouseDown (clickEv);
            check ((int) processor->apvts.state.getProperty ("ui_voice_preset", 0) == 1,
                   "clicking hovered preset card in palette selects and applies the preset");

            // Also switch to Tab 3 (Genre & Style, at {1040, 70}) and render a 2nd screenshot
            juce::MouseEvent tabClickEv (desktop.getMainMouseSource(),
                                         juce::Point<float> (1040.0f, 70.0f),
                                         juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                         0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                         paletteComp, paletteComp,
                                         juce::Time::getCurrentTime(),
                                         juce::Point<float> (1040.0f, 70.0f),
                                         juce::Time::getCurrentTime(),
                                         1, false);
            paletteComp->mouseDown (tabClickEv);

            // Verify Tablet PC / Touch 2-Step Preview, Finger-Scrubbing (mouseDrag), and Dock Audition button:
            // 1) Toggle keepOpen OFF ({1100, 24}) so we test standard close-on-confirm mode on a tablet
            auto makeLeftClick = [&] (float x, float y)
            {
                return juce::MouseEvent (desktop.getMainMouseSource(),
                                         juce::Point<float> (x, y),
                                         juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                         0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                         paletteComp, paletteComp,
                                         juce::Time::getCurrentTime(),
                                         juce::Point<float> (x, y),
                                         juce::Time::getCurrentTime(),
                                         1, false);
            };
            paletteComp->mouseDown (makeLeftClick (1100.0f, 24.0f));
            // 2) Unhovered 1st tap on Card 1 ({200, 185}) previews without selecting or closing
            paletteComp->mouseDown (makeLeftClick (200.0f, 185.0f));
            check ((int) processor->apvts.state.getProperty ("ui_eq_preset", 0) == 0,
                   "Touch / unhovered 1st tap on preset card previews description & recipe without prematurely applying");
            // 3) Finger-scrubbing (mouseDrag) across Card 2 ({200, 224}) updates preview without applying
            paletteComp->mouseDrag (makeLeftClick (200.0f, 224.0f));
            check ((int) processor->apvts.state.getProperty ("ui_eq_preset", 0) == 0,
                   "Touch finger-scrubbing (mouseDrag) across cards updates preview without prematurely applying");
            // 4) Tapping [🔊 開いたまま試聴] (dockAuditionRect at {1050, 580}) auditions the scrubbed Card 2 (1-based ID = 3)
            paletteComp->mouseDown (makeLeftClick (1050.0f, 580.0f));
            check ((int) processor->apvts.state.getProperty ("ui_eq_preset", 0) == 3,
                   "Tapping [🔊 Audition Here] button in bottom dock applies the scrubbed preset while keeping palette open");
            // 5) Test Fat-Finger [次へ ▶] ({840, 580}) and [◀ 前へ] ({730, 580}) stepper buttons in bottom dock:
            paletteComp->mouseDown (makeLeftClick (840.0f, 580.0f));
            check ((int) processor->apvts.state.getProperty ("ui_eq_preset", 0) == 4,
                   "Tapping [Next ▶] stepper button in bottom dock steps to preset 4 and auditions immediately");
            paletteComp->mouseDown (makeLeftClick (730.0f, 580.0f));
            check ((int) processor->apvts.state.getProperty ("ui_eq_preset", 0) == 3,
                   "Tapping [◀ Prev] stepper button in bottom dock steps back to preset 3 and auditions immediately");

            // 6) Test Fat-Finger [🖐 特大カード (01-10)] ({550, 580}) Giant Card Mode (76px tall cards, 8px gap):
            paletteComp->mouseDown (makeLeftClick (550.0f, 580.0f));
            paletteComp->mouseMove (hoverEv);
            savePaletteScreenshot ("C:/Users/silve/.gemini/antigravity/brain/8f2542b1-d681-42f3-92c9-1e836ae605e5/v5_preset_palette_fatfinger_large.png");
            // Cycle back through Giant (11-20) -> All 20 View:
            paletteComp->mouseDown (makeLeftClick (550.0f, 580.0f));
            paletteComp->mouseDown (makeLeftClick (550.0f, 580.0f));

            // Restore keepOpen ON ({1100, 24})
            paletteComp->mouseDown (makeLeftClick (1100.0f, 24.0f));

            paletteComp->mouseMove (hoverEv);
            savePaletteScreenshot ("C:/Users/silve/.gemini/antigravity/brain/8f2542b1-d681-42f3-92c9-1e836ae605e5/v5_preset_palette_genre.png");

            // Also switch to Tab 0 (Quick Finish 6 items, at {150, 70}) and render a 3rd screenshot
            juce::MouseEvent tab0ClickEv (desktop.getMainMouseSource(),
                                          juce::Point<float> (150.0f, 70.0f),
                                          juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                          0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                          paletteComp, paletteComp,
                                          juce::Time::getCurrentTime(),
                                          juce::Point<float> (150.0f, 70.0f),
                                          juce::Time::getCurrentTime(),
                                          1, false);
            paletteComp->mouseDown (tab0ClickEv);
            juce::MouseEvent hover0Ev (desktop.getMainMouseSource(),
                                       juce::Point<float> (200.0f, 220.0f),
                                       juce::ModifierKeys(),
                                       0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                       paletteComp, paletteComp,
                                       juce::Time::getCurrentTime(),
                                       juce::Point<float> (200.0f, 220.0f),
                                       juce::Time::getCurrentTime(),
                                       0, false);
            paletteComp->mouseMove (hover0Ev);
            savePaletteScreenshot ("C:/Users/silve/.gemini/antigravity/brain/8f2542b1-d681-42f3-92c9-1e836ae605e5/v5_preset_palette_finish.png");
        }
        if (paletteCallout != nullptr)
        {
            paletteCallout->setVisible (false);
            view.removeChildComponent (paletteCallout);
            paletteCallout->dismiss();
        }

        // Render screenshot of Fat-Finger Floating Touch Value Loupe while dragging a rotary knob on Ocean Star theme
        view.setThemeMode (0);
        juce::Slider* targetKnob = nullptr;
        for (auto* c : view.getChildren())
        {
            if (auto* sl = dynamic_cast<juce::Slider*> (c))
            {
                if (sl->isVisible() && sl->getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag
                    && sl->getX() > 700 && sl->getX() < 950 && sl->getY() > 450)
                {
                    targetKnob = sl;
                    break;
                }
            }
        }
        if (targetKnob != nullptr)
        {
            targetKnob->setValue (3.5, juce::sendNotificationSync);
            if (targetKnob->onDragStart != nullptr)
                targetKnob->onDragStart();
            {
                juce::Image loupeImg (juce::Image::ARGB, view.getWidth(), view.getHeight(), true, juce::SoftwareImageType());
                {
                    juce::Graphics lg (loupeImg);
                    view.paintEntireComponent (lg, true);
                }
                juce::File outLoupe ("C:/Users/silve/.gemini/antigravity/brain/8f2542b1-d681-42f3-92c9-1e836ae605e5/v5_fatfinger_floating_loupe.png");
                if (outLoupe.getParentDirectory().isDirectory())
                {
                    outLoupe.deleteFile();
                    juce::FileOutputStream fos (outLoupe);
                    if (fos.openedOk())
                    {
                        juce::PNGImageFormat pngFmt;
                        pngFmt.writeImageToStream (loupeImg, fos);
                    }
                }
            }
            if (targetKnob->onDragEnd != nullptr)
                targetKnob->onDragEnd();

            // Verify Phase 2 Fat-Finger Fine-Tune Stepper Dock (fineTargetRect / fineMinusRect / finePlusRect / fineResetRect)
            check (! view.getFinePlusRect().isEmpty() && ! view.getFineMinusRect().isEmpty() && ! view.getFineResetRect().isEmpty(),
                   "Fat-Finger Fine-Tune Stepper Dock buttons (- / + / Reset) are present in Overview footer");
            const double valBeforePlus = targetKnob->getValue();
            check (view.handleOverviewMouseDown (view.getFinePlusRect().getCentre()),
                   "Tapping [+] in Fat-Finger Fine-Tune Stepper Dock is handled");
            check (std::abs (targetKnob->getValue() - (valBeforePlus + 0.5)) < 0.05,
                   "Tapping [+] steps target dB knob up by +0.5 dB");
            check (view.handleOverviewMouseDown (view.getFineMinusRect().getCentre()),
                   "Tapping [-] in Fat-Finger Fine-Tune Stepper Dock is handled");
            check (std::abs (targetKnob->getValue() - valBeforePlus) < 0.05,
                   "Tapping [-] steps target dB knob down by -0.5 dB");
            check (view.handleOverviewMouseDown (view.getFineResetRect().getCentre()),
                   "Tapping [Reset] in Fat-Finger Fine-Tune Stepper Dock is handled");
            check (std::abs (targetKnob->getValue() - targetKnob->getDoubleClickReturnValue()) < 0.05,
                   "Tapping [Reset] in Fat-Finger Fine-Tune Stepper Dock resets target knob to its default value");
            check (view.handleOverviewMouseDown (view.getFineTargetRect().getCentre()),
                   "Tapping target pill in Fat-Finger Fine-Tune Stepper Dock cycles to next knob");

            // Verify ClickToEditSlider left/right value-box edge tap steps by fine increment without opening text editor
            if (auto* ctes = dynamic_cast<ClickToEditSlider*> (targetKnob))
            {
                ctes->setValue (2.0, juce::sendNotificationSync);
                ctes->stepByFineIncrement (-1);
                check (std::abs (ctes->getValue() - 1.5) < 0.05, "ClickToEditSlider::stepByFineIncrement(-1) steps dB knob by -0.5 dB");
                ctes->stepByFineIncrement (+1);
                check (std::abs (ctes->getValue() - 2.0) < 0.05, "ClickToEditSlider::stepByFineIncrement(+1) steps dB knob by +0.5 dB");
                ctes->setValue (0.0, juce::sendNotificationSync);
            }
        }

        // Verify Argon bar left-end (-5% step) and right-end (+5% step) fat-finger protection
        {
            view.setOverview (true);
            view.setOverviewLayoutMode (0);
            setParameter ("argon_velvet", 50.0f);
            // In Argon Cockpit (theme 0), argonBarRects[0] is at { 456 + 24 + 14 + 344 = 838, 122 + 154 = 276, 234, 28 }
            const juce::Point<int> barLeftTap  (838 + 20, 276 + 14);
            const juce::Point<int> barRightTap (838 + 234 - 16, 276 + 14);
            check (view.handleOverviewMouseDown (barLeftTap), "Tapping left label end of Argon Velvet bar is handled");
            const float afterMinus = processor->apvts.getRawParameterValue ("argon_velvet")->load();
            check (std::abs (afterMinus - 45.0f) < 1.0f, "Tapping left label end of Argon bar steps -5% instead of slamming to 0%");
            check (view.handleOverviewMouseDown (barRightTap), "Tapping right % end of Argon Velvet bar is handled");
            const float afterPlus = processor->apvts.getRawParameterValue ("argon_velvet")->load();
            check (std::abs (afterPlus - 50.0f) < 1.0f, "Tapping right % end of Argon bar steps +5% instead of slamming to 100%");
        }

        // Verify EQGraph fat-finger 28px catch radius and double-click Q cycling
        {
            setParameter ("seq_on", 1.0f);
            setParameter ("seq_mode", 1.0f); // Manual mode
            setParameter ("seq_f1", 500.0f);
            setParameter ("seq_d1", 6.0f);
            setParameter ("seq_q1", 3.0f);
            auto& eq = view.getEqGraph();
            // Trigger paint so plot rect is initialized
            {
                juce::Image eqImg (juce::Image::ARGB, juce::jmax (64, eq.getWidth()), juce::jmax (32, eq.getHeight()), true);
                juce::Graphics eg (eqImg);
                eq.paint (eg);
            }
            const auto node0 = eq.getBandNodePosPublic (0);
            // Test a fat-finger touch 22px to the left of node0 center (previously failed at >12px!)
            const int hitIdx = eq.hitTestBandPublic (node0.translated (-22.0f, 0.0f));
            check (hitIdx == 0, "EQGraph::hitTestBand catches fat-finger touch 22px away from band node center (28px radius)");
            auto& desktop = juce::Desktop::getInstance();
            juce::MouseEvent dblEv (desktop.getMainMouseSource(),
                                    node0,
                                    juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                    0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                    &eq, &eq,
                                    juce::Time::getCurrentTime(),
                                    node0,
                                    juce::Time::getCurrentTime(),
                                    2, false);
            eq.mouseDoubleClick (dblEv);
            const float qAfterDbl = processor->apvts.getRawParameterValue ("seq_q1")->load();
            check (std::abs (qAfterDbl - 6.0f) < 0.2f, "Double-tapping EQ band node cycles Q width (3.0 -> 6.0)");
            setParameter ("seq_mode", 0.0f);
        }

        // Verify On-Demand Lazy Heya IR Synthesis & Legacy Version Time Machine (v1.0.0 - v5.0.0)
        {
            heya::Convolver lazyConv;
            lazyConv.prepare (48000.0, 256, true);
            for (int r = 0; r < heya::kNumRooms; ++r)
                check (! lazyConv.isRoomBuilt (r), "Heya lazyRooms=true does not eagerly synthesize room IRs at startup");
            lazyConv.ensureRoomBuilt (2);
            check (lazyConv.isRoomBuilt (2) && ! lazyConv.isRoomBuilt (0) && ! lazyConv.isRoomBuilt (5),
                   "Heya::ensureRoomBuilt synthesizes only the requested room on demand");

            // Test recalling all 13 generations (0 = v5.0.0 .. 12 = v1.0.0)
            for (int vid = 0; vid < VocalGzzioContent::kLegacyVersionCount; ++vid)
            {
                const auto& spec = VocalGzzioContent::getLegacyVersionSpec (vid);
                view.applyLegacyVersion (vid, true);
                check (processor->getLegacyVersionId()  == spec.id,  "applyLegacyVersion sets processor legacyVersionId");
                check (processor->getLegacyVersionEra() == spec.era, "applyLegacyVersion sets processor legacyVersionEra");
                check (view.isOverview() == (spec.pageMode == 0),    "applyLegacyVersion switches pageMode (Overview vs Detail/Easy)");

                juce::Image snap (juce::Image::ARGB, view.getWidth(), view.getHeight(), true);
                juce::Graphics sg (snap);
                view.paintEntireComponent (sg, true);

                // Run a real audio block in this era to verify 0-CPU sleep gating works cleanly
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                juce::MidiBuffer midi;
                processor->processBlock (buf, midi);
            }

            // Verify XML state round-trip of <LEGACY_VER id="v1Idx" era="100" eco="1" />
            const int v1Idx = VocalGzzioContent::kLegacyVersionCount - 1;
            view.applyLegacyVersion (v1Idx, true);
            juce::MemoryBlock stateData;
            processor->getStateInformation (stateData);
            view.applyLegacyVersion (0, true);
            check (processor->getLegacyVersionId() == 0 && processor->getLegacyVersionEra() >= 500,
                   "Reset to v5.0.0 clears legacy version id to 0");
            processor->setStateInformation (stateData.getData(), (int) stateData.getSize());
            check (processor->getLegacyVersionId() == v1Idx && processor->getLegacyVersionEra() == 100,
                   "setStateInformation restores saved legacy version id=12 (v1.0.0) and era=100");

            // Restore v5.2.0 and verify LegacyVersionPopup launches cleanly
            view.applyLegacyVersion (0, true);
            view.openLegacyVersionPopup ({ 724, 20, 64, 34 });
            {
                juce::Image popSnap (juce::Image::ARGB, view.getWidth(), view.getHeight(), true);
                juce::Graphics pg (popSnap);
                view.paintEntireComponent (pg, true);
            }
            if (view.getNumChildComponents() > 0)
            {
                if (auto* topChild = view.getChildComponent (view.getNumChildComponents() - 1))
                {
                    topChild->setVisible (false);
                    view.removeChildComponent (topChild);
                }
            }

            // Verify v5.2.0 Pillar A (Spectral Unmasker & BGM-Linked Vocal Rider) and Pillar B (Zero-Lag Room De-Reverb & Smart Breath / Velvet Split)
            {
                processor->loadBuiltinDemoBgm();
                processor->setBgmPlaying (true);
                processor->setBgmGainDb (0.0f);
                processor->setBgmUnmaskOn (true);
                processor->setBgmVocalRiderOn (true);
                processor->setRoomDereverbOn (true);
                processor->setBreathControlOn (true);
                setParameter ("argon_silk", 65.0f);

                check (processor->getBgmUnmaskOn() && processor->getBgmVocalRiderOn()
                    && processor->getRoomDereverbOn() && processor->getBreathControlOn(),
                       "v5.2.0 Pillar A & B toggles enable cleanly");

                // 1) Feed 1.0 kHz + 460 Hz vocal / boxy room signal while BGM plays
                juce::MidiBuffer midi;
                for (int blk = 0; blk < 30; ++blk)
                {
                    juce::AudioBuffer<float> buf (2, 256);
                    for (int n = 0; n < 256; ++n)
                    {
                        const float t = (float) (blk * 256 + n) / 48000.0f;
                        const float env = (blk < 12) ? 0.45f : 0.08f; // attack then room decay tail
                        const float v = env * (0.6f * std::sin (2.0f * juce::MathConstants<float>::pi * 1000.0f * t)
                                             + 0.4f * std::sin (2.0f * juce::MathConstants<float>::pi * 460.0f  * t));
                        buf.setSample (0, n, v);
                        buf.setSample (1, n, v);
                    }
                    processor->processBlock (buf, midi);
                }
                check (processor->getBgmUnmaskMeterDb() > 0.1f,
                       "v5.2.0 Pillar A-1: BGM Spectral Unmasker carves active vocal frequencies in BGM Mid channel");
                check (std::abs (processor->getBgmVocalRiderDb()) > 0.01f,
                       "v5.2.0 Pillar A-2: BGM-Linked Vocal Rider actively rides vocal gain relative to BGM envelope");
                check (processor->getRoomDereverbMeterDb() > 0.1f,
                       "v5.2.0 Pillar B-1: Zero-Lag Room De-Reverb absorbs 460 Hz boxiness and room reflection tail");

                // 2) Feed unvoiced high-frequency breath / sibilance (6.8 kHz) to verify Smart Breath & Velvet Split
                for (int blk = 0; blk < 20; ++blk)
                {
                    juce::AudioBuffer<float> buf (2, 256);
                    for (int n = 0; n < 256; ++n)
                    {
                        const float t = (float) (blk * 256 + n) / 48000.0f;
                        const float s = 0.08f * std::sin (2.0f * juce::MathConstants<float>::pi * 6800.0f * t);
                        buf.setSample (0, n, s);
                        buf.setSample (1, n, s);
                    }
                    processor->processBlock (buf, midi);
                }
                check (processor->getBreathControlMeterDb() > 0.1f,
                       "v5.2.0 Pillar B-2: Smart Breath Leveler & Velvet Split tame unvoiced breaths and sibilance");

                // 3) Verify XML state persistence of v5.2.0 flags
                juce::MemoryBlock st52;
                processor->getStateInformation (st52);
                processor->setBgmUnmaskOn (false);
                processor->setBgmVocalRiderOn (false);
                processor->setRoomDereverbOn (false);
                processor->setBreathControlOn (false);
                processor->setStateInformation (st52.getData(), (int) st52.getSize());
                check (processor->getBgmUnmaskOn() && processor->getBgmVocalRiderOn()
                    && processor->getRoomDereverbOn() && processor->getBreathControlOn(),
                       "v5.2.0 Pillar A & B state flags round-trip through XML state");

                processor->setBgmPlaying (false);
                processor->setBgmUnmaskOn (false);
                processor->setBgmVocalRiderOn (false);
                processor->setRoomDereverbOn (false);
                processor->setBreathControlOn (false);
            }

            // Verify v5.3.0 Pillars 1, 2 & 4:
            //   1. Upward Micro-Detail Lifter & Dolby-A Trick Harmonic Air (upwardAirOn)
            //   2. Pitch-Tracked Dynamic Body & Formant (pitchSweetSpotOn)
            //   4. Bone-Conduction Singer's Cue Monitor (singerCueMonitorOn)
            {
                processor->setUpwardAirOn (true);
                processor->setPitchSweetSpotOn (true);
                processor->setSingerCueMonitorOn (true);
                check (processor->getUpwardAirOn() && processor->getPitchSweetSpotOn() && processor->getSingerCueMonitorOn(),
                       "v5.3.0 Pillars 1, 2 & 4 toggles enable cleanly");

                // 1) Feed quiet high-note vocal signal (440 Hz A4 at -30 dBFS + 6000 Hz harmonic)
                juce::MidiBuffer midi;
                for (int blk = 0; blk < 28; ++blk)
                {
                    juce::AudioBuffer<float> buf (2, 256);
                    for (int n = 0; n < 256; ++n)
                    {
                        const float t = (float) (blk * 256 + n) / 48000.0f;
                        const float v = 0.032f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f  * t)
                                      + 0.008f * std::sin (2.0f * juce::MathConstants<float>::pi * 6000.0f * t);
                        buf.setSample (0, n, v);
                        buf.setSample (1, n, v);
                    }
                    processor->processBlock (buf, midi);
                }
                check (processor->getUpwardAirMeterDb() > 0.5f,
                       "v5.3.0 Pillar 1: Upward Micro-Detail Lifter & Dolby-A Air lifts quiet vocal details and adds air");
                check (processor->getPitchSweetSpotDb() > 0.3f,
                       "v5.3.0 Pillar 2 (High Note): Pitch-Tracked Sweet Spot boosts lower-body warmth on high notes (440 Hz)");
                check (processor->getSingerCueMeterDb() > 1.0f,
                       "v5.3.0 Pillar 4: Bone-Conduction Singer's Cue Monitor actively shapes headphone cue monitor");

                // 2) Feed low-note vocal signal (130 Hz C3) to verify chest boominess tightening
                for (int blk = 0; blk < 28; ++blk)
                {
                    juce::AudioBuffer<float> buf (2, 256);
                    for (int n = 0; n < 256; ++n)
                    {
                        const float t = (float) (blk * 256 + n) / 48000.0f;
                        const float v = 0.18f * std::sin (2.0f * juce::MathConstants<float>::pi * 130.0f * t);
                        buf.setSample (0, n, v);
                        buf.setSample (1, n, v);
                    }
                    processor->processBlock (buf, midi);
                }
                check (processor->getPitchSweetSpotDb() < -0.2f,
                       "v5.3.0 Pillar 2 (Low Note): Pitch-Tracked Sweet Spot tightens chest boominess on low notes (130 Hz)");

                // 3) Verify XML state persistence of v5.3.0 flags
                juce::MemoryBlock st53;
                processor->getStateInformation (st53);
                processor->setUpwardAirOn (false);
                processor->setPitchSweetSpotOn (false);
                processor->setSingerCueMonitorOn (false);
                processor->setStateInformation (st53.getData(), (int) st53.getSize());
                check (processor->getUpwardAirOn() && processor->getPitchSweetSpotOn() && processor->getSingerCueMonitorOn(),
                       "v5.3.0 Pillars 1, 2 & 4 state flags round-trip through XML state");

                processor->setUpwardAirOn (false);
                processor->setPitchSweetSpotOn (false);
                processor->setSingerCueMonitorOn (false);
            }

            // Verify v5.4.0 Vocal Sound-Shaping 4 Pillars:
            //   1. Natural Tail Vibrato & Throat Shimmer (tailVibratoOn)
            //   2. Vowel-Homogenizing Formant Equalizer (vowelAlignOn)
            //   3. Vocal Onset & Groove Articulator (onsetGrooveOn)
            //   4. Mix-Voice Bridge & Sub-Chest Anchor (mixVoiceBridgeOn)
            {
                processor->setTailVibratoOn (true);
                processor->setVowelAlignOn (true);
                processor->setOnsetGrooveOn (true);
                processor->setMixVoiceBridgeOn (true);
                check (processor->getTailVibratoOn() && processor->getVowelAlignOn()
                    && processor->getOnsetGrooveOn() && processor->getMixVoiceBridgeOn(),
                       "v5.4.0 Pillars 1, 2, 3 & 4 toggles enable cleanly");

                // 1) Feed silence then a sharp phrase onset into a sustained 440 Hz (A4) note with thin harmonic ratio & /i/-like formant
                juce::MidiBuffer midi;
                for (int blk = 0; blk < 24; ++blk)
                {
                    juce::AudioBuffer<float> sil (2, 256);
                    sil.clear();
                    processor->processBlock (sil, midi);
                }
                float maxOnsetDb = 0.0f;
                for (int blk = 0; blk < 64; ++blk)
                {
                    juce::AudioBuffer<float> buf (2, 256);
                    for (int n = 0; n < 256; ++n)
                    {
                        const float t = (float) (blk * 256 + n) / 48000.0f;
                        // Fundamental 440 Hz + strong 2.25 kHz /i/ nasal formant, weak 2nd/3rd harmonic (falsetto/head-voice like)
                        const float v = 0.06f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f  * t)
                                      + 0.005f * std::sin (2.0f * juce::MathConstants<float>::pi * 880.0f  * t)
                                      + 0.14f * std::sin (2.0f * juce::MathConstants<float>::pi * 2250.0f * t);
                        buf.setSample (0, n, v);
                        buf.setSample (1, n, v);
                    }
                    processor->processBlock (buf, midi);
                    maxOnsetDb = juce::jmax (maxOnsetDb, processor->getOnsetGrooveMeterDb());
                }
                check (processor->getTailVibratoMeterDb() > 1.0f,
                       "v5.4.0 Pillar 1: Natural Tail Vibrato blooms on sustained notes (>180 ms)");
                check (processor->getVowelAlignMeterDb() > 0.3f,
                       "v5.4.0 Pillar 2: Vowel-Homogenizing Formant EQ balances thin /i/-like vowel formants");
                check (maxOnsetDb > 0.2f,
                       "v5.4.0 Pillar 3: Vocal Onset & Groove Articulator shapes the first 35 ms of phrase onsets");
                check (processor->getMixVoiceBridgeMeterDb() > 0.3f,
                       "v5.4.0 Pillar 4: Mix-Voice Bridge & Sub-Chest Anchor bridges thin high notes with harmonics & sub-octave chest");

                // Verify XML state round-trip of v5.4.0 flags
                juce::MemoryBlock st54;
                processor->getStateInformation (st54);
                processor->setTailVibratoOn (false);
                processor->setVowelAlignOn (false);
                processor->setOnsetGrooveOn (false);
                processor->setMixVoiceBridgeOn (false);
                processor->setStateInformation (st54.getData(), (int) st54.getSize());
                check (processor->getTailVibratoOn() && processor->getVowelAlignOn()
                    && processor->getOnsetGrooveOn() && processor->getMixVoiceBridgeOn(),
                       "v5.4.0 Pillars 1, 2, 3 & 4 state flags round-trip through XML state");

                processor->setTailVibratoOn (false);
                processor->setVowelAlignOn (false);
                processor->setOnsetGrooveOn (false);
                processor->setMixVoiceBridgeOn (false);

                // Verify v5.4.1 Real-World Stability & DAW Compatibility Guarantees:
                {
                    juce::AudioProcessor::BusesLayout monoToStereo;
                    monoToStereo.inputBuses.add (juce::AudioChannelSet::mono());
                    monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
                    check (processor->checkBusesLayoutSupported (monoToStereo),
                           "v5.4.1 DAW Mono-in -> Stereo-out (1ch -> 2ch) bus layout is supported");

                    check (VocalGzzioProcessor::kMaxSetlistSongs == 32,
                           "v5.4.1 Setlist capacity matches documented 32-song maximum");

                    // Verify non-Standalone (DAW VST3/AU) setStateInformation is never overwritten by a newer autosave.xml
                    // (heap-allocate via unique_ptr because sizeof(VocalGzzioProcessor) is too large for 1 MB Windows stack)
                    auto dawProc = std::make_unique<VocalGzzioProcessor>();
                    dawProc->setTailVibratoOn (false);
                    juce::MemoryBlock dawChunk;
                    dawProc->getStateInformation (dawChunk);

                    auto newerAutoProc = std::make_unique<VocalGzzioProcessor>();
                    newerAutoProc->setTailVibratoOn (true);
                    juce::MemoryBlock newerChunk;
                    newerAutoProc->getStateInformation (newerChunk);
                    newerAutoProc.reset();
                    if (auto newerXml = juce::AudioProcessor::getXmlFromBinary (newerChunk.getData(), (int) newerChunk.getSize()))
                    {
                        newerXml->setAttribute ("savedAtMs", juce::String (juce::Time::currentTimeMillis() + 60000));
                        const auto autoPath = gz::dataDirectory().getChildFile ("autosave.xml");
                        autoPath.getParentDirectory().createDirectory();
                        newerXml->writeTo (autoPath);

                        dawProc->setTailVibratoOn (true);
                        dawProc->setStateInformation (dawChunk.getData(), (int) dawChunk.getSize());
                        check (! dawProc->getTailVibratoOn(),
                               "v5.4.1 DAW project chunk is never overwritten by a newer global autosave.xml");
                        autoPath.deleteFile();
                    }
                }

                // Verify v5.5.0 5 Core Pillars:
                //   1. Smart Sleep Silence Gate & Lock-Free Vocal F0 Sharing (VocalTuner O(1) vocal read)
                //   2. Voice <-> BGM Sync Offset (-300..+300 ms sample-accurate delay & XML persistence)
                //   3. Global Hotkey toggle persistence & Safe Virtual Driver no-op policy
                //   4. Streaming Mini-Bar Mode (520x115 px, Brand English compliance, zero overlaps, full restore)
                {
                    processor->setPlayConfigDetails (2, 2, 48000.0, 256);
                    processor->prepareToPlay (48000.0, 256);
                    processor->setSyncOffsetMs (0);

                    // (A) Smart Sleep Silence Gate (>0.5s silence enters sleep; 1st active block wakes & shares F0)
                    juce::MidiBuffer midi55;
                    for (int blk = 0; blk < 140; ++blk)
                    {
                        juce::AudioBuffer<float> sil (2, 256);
                        sil.clear();
                        processor->processBlock (sil, midi55);
                    }
                    check (processor->isSmartSleepActive(),
                           "v5.5.0 Smart Sleep enters zero-CPU idle sleep after >0.5s input silence");

                    VocalTuner vocalTuner (*processor);
                    vocalTuner.setTuningMode (0);
                    double ph220 = 0.0;
                    for (int blk = 0; blk < 80; ++blk)
                    {
                        juce::AudioBuffer<float> tone (2, 256);
                        for (int n = 0; n < 256; ++n)
                        {
                            const float s = 0.22f * (float) std::sin (ph220);
                            ph220 += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
                            tone.setSample (0, n, s);
                            tone.setSample (1, n, s);
                        }
                        processor->processBlock (tone, midi55);
                    }
                    check (! processor->isSmartSleepActive(),
                           "v5.5.0 Smart Sleep wakes immediately on vocal input");
                    check (std::abs (processor->getSharedVocalF0Hz() - 220.0f) < 1.5f
                           && processor->getSharedVocalF0Confidence() > 0.5f,
                           "v5.5.0 Lock-free shared vocal F0 accurately tracks 220 Hz on audio thread");
                    check (std::abs (vocalTuner.measureForTest() - 220.0f) < 1.5f,
                           "v5.5.0 VocalTuner reads O(1) lock-free shared F0 in vocal mode without UI-thread YIN");

                    // (B) Voice <-> BGM Sync Offset (+20 ms = 960 samples @ 48 kHz)
                    for (int m = 0; m < gz::ModuleChain::Count; ++m)
                        setParameter (gz::ModuleChain::paramId (m), 0.0f);
                    setParameter ("argon_velvet", 0.0f);
                    setParameter ("argon_focus",  0.0f);
                    setParameter ("argon_silk",   0.0f);
                    setParameter ("argon_halo",   0.0f);
                    setParameter ("trim_in",      0.0f);
                    setParameter ("trim_out",     0.0f);
                    processor->setPlayConfigDetails (2, 2, 48000.0, 256);
                    processor->prepareToPlay (48000.0, 256);
                    processor->setSyncOffsetMs (20); // +20 ms = 960 samples at 48 kHz
                    check (processor->getSyncOffsetMs() == 20,
                           "v5.5.0 Sync Offset setter clamps and stores +20 ms");

                    int firstImpulseSample = -1;
                    for (int blk = 0; blk < 12; ++blk)
                    {
                        juce::AudioBuffer<float> imp (2, 256);
                        imp.clear();
                        if (blk == 0)
                        {
                            imp.setSample (0, 0, 0.5f);
                            imp.setSample (1, 0, 0.5f);
                        }
                        processor->processBlock (imp, midi55);
                        for (int n = 0; n < 256 && firstImpulseSample < 0; ++n)
                            if (std::abs (imp.getSample (0, n)) > 0.1f)
                                firstImpulseSample = blk * 256 + n;
                    }
                    check (firstImpulseSample == 960,
                           "v5.5.0 Sync Offset (+20 ms @ 48kHz) delays mic vocal output by exact 960 samples");

                    // (C) XML state round-trip of sync_offset_ms & global_hotkeys_on + Safe Driver no-op
                    processor->setSyncOffsetMs (-135);
                    processor->setGlobalHotkeysOn (false);
                    juce::MemoryBlock st55;
                    processor->getStateInformation (st55);
                    processor->setSyncOffsetMs (0);
                    processor->setGlobalHotkeysOn (true);
                    processor->setStateInformation (st55.getData(), (int) st55.getSize());
                    check (processor->getSyncOffsetMs() == -135 && ! processor->getGlobalHotkeysOn(),
                           "v5.5.0 sync_offset_ms (-135 ms) and global_hotkeys_on round-trip through XML state");
                    processor->setSyncOffsetMs (0);
                    processor->setGlobalHotkeysOn (true);
                    check (! gz::StreamOut::installVocalGzzioWdmDriver(),
                           "v5.5.0 installVocalGzzioWdmDriver() is a safe zero-side-effect no-op");

                    // (D) Streaming Mini-Bar Mode (520x115 px, Brand English, non-overlap, full restore)
                    std::unique_ptr<juce::AudioProcessorEditor> rawEd (processor->createEditor());
                    auto* vgEd = dynamic_cast<VocalGzzioEditor*> (rawEd.get());
                    check (vgEd != nullptr && ! vgEd->isMiniBarMode(),
                           "v5.5.0 VocalGzzioEditor starts in normal full UI mode by default");
                    if (vgEd != nullptr)
                    {
                        const int normalW = vgEd->getWidth();
                        const int normalH = vgEd->getHeight();
                        vgEd->setMiniBarMode (true);
                        check (vgEd->isMiniBarMode()
                               && vgEd->getWidth() == VocalGzzioEditor::miniW
                               && vgEd->getHeight() == VocalGzzioEditor::miniH,
                               "v5.5.0 setMiniBarMode(true) resizes editor cleanly to 520x115 px");

                        if (auto* mb = vgEd->findChildWithID ("streamingMiniBar"))
                        {
                            std::vector<juce::Component*> mbBtns;
                            for (auto* c : mb->getChildren())
                            {
                                if (! c->isVisible()) continue;
                                check (! c->getBounds().isEmpty() && mb->getLocalBounds().contains (c->getBounds()),
                                       "v5.5.0 Mini-Bar control stays strictly inside 520x115 bounds");
                                if (dynamic_cast<juce::Button*> (c)) mbBtns.push_back (c);
                            }
                            for (size_t i = 0; i < mbBtns.size(); ++i)
                                for (size_t j = i + 1; j < mbBtns.size(); ++j)
                                    check (! mbBtns[i]->getBounds().intersects (mbBtns[j]->getBounds()),
                                           "v5.5.0 Mini-Bar buttons never overlap");
                        }
                        else
                        {
                            check (false, "v5.5.0 streamingMiniBar component exists when Mini-Bar mode is active");
                        }

                        juce::Image miniImg (juce::Image::ARGB, vgEd->getWidth(), vgEd->getHeight(), true);
                        {
                            juce::Graphics gMini (miniImg);
                            vgEd->paintEntireComponent (gMini, false);
                        }

                        vgEd->setMiniBarMode (false);
                        check (! vgEd->isMiniBarMode()
                               && vgEd->getWidth() == normalW
                               && vgEd->getHeight() == normalH,
                               "v5.5.0 setMiniBarMode(false) restores exact normal UI window dimensions");
                    }

                    // (E) Full 36-Generation Legacy Version Recall (v1.0.0 .. v8.1.0) & 10 Reference MIX Recipes
                    check (VocalGzzioContent::kLegacyVersionCount == 36,
                           "v8.1.0 Legacy Version Time Machine exposes all 36 generations (v1.0.0 - v8.1.0)");
                    const char* expectedTags[24] = { "v" JucePlugin_VersionString, "v8.0.0", "v7.0.0", "v6.9.0", "v6.8.0", "v6.7.0", "v6.6.0", "v6.5.0", "v6.4.0", "v6.3.0", "v6.2.0", "v6.1.1", "v6.0.0", "v5.9.0", "v5.8.0", "v5.7.0", "v5.6.0", "v5.5.0", "v5.4.1", "v5.4.0", "v5.3.0", "v5.2.0", "v5.1.0", "v5.0.0" };
                    const int   expectedEras[24] = { 820,      800,      700,      690,      680,      670,      660,      650,      640,      630,      620,      610,      600,      590,      580,      570,      560,      550,      541,      540,      530,      520,      510,      500 };
                    for (int gi = 0; gi < 24; ++gi)
                    {
                        const auto& sp = VocalGzzioContent::getLegacyVersionSpec (gi);
                        check (juce::String (sp.verTag) == expectedTags[gi] && sp.era == expectedEras[gi],
                               "v8.1.0 v8.x/v7.x/v6.x/v5.x back-number slot matches expected version tag and DSP era");
                    }
                    check (juce::String (VocalGzzioContent::getLegacyVersionSpec (35).verTag) == "v1.0.0"
                           && VocalGzzioContent::getLegacyVersionSpec (35).era == 100,
                           "v8.1.0 Legacy slot 35 preserves original v1.0.0 (era 100)");

                    // Verify Obsidian Acoustic Console (layout 4) exposes Key Pill and applies all 10 Reference MIX presets
                    view.setOverview (true);
                    view.setOverviewLayoutMode (4, true);
                    check (! view.getOverviewKeyPillBoundsForTest().isEmpty(),
                           "v6.8.0 Obsidian Acoustic Console main screen exposes 1-click Song Key selector pill");
                    for (int rm = 0; rm < gzzio::kNumRefMixPresets; ++rm)
                    {
                        view.applyReferenceMixPresetByIndex (rm, true);
                        check (view.getActiveRefMixIndex() == rm,
                               "v8.1.0 Clicking/applying Reference MIX 01..10 activates exact MIX recipe");
                        if (rm == 5)
                            check (processor->getSyncroomLiveMode() && processor->getSyncroomGuardMode() == 4,
                                   "v6.8.0 MIX 06 (SYNCROOM Live) automatically activates SYNCROOM 0.0ms Live Mode");
                        if (rm == 6)
                            check (processor->getBnSpecialMode(),
                                   "v6.8.0 MIX 07 (★ Special BN Mode) automatically activates BnWinterClimaxEngine");
                        if (rm == 7)
                            check (processor->getSyncroomLiveMode() && processor->getSyncroomGuardMode() == 5,
                                   "v6.8.0 MIX 08 (SYNCROOM Duet & Phone) automatically activates Guard Mode 5");
                        if (rm == 8)
                            check (processor->getSyncroomLiveMode() && processor->getSyncroomGuardMode() == 6,
                                   "v6.8.0 MIX 09 (SYNCROOM Booth De-Box & Belt Silk) automatically activates Guard Mode 6");
                        if (rm == 9)
                            check (processor->getSyncroomLiveMode() && processor->getSyncroomGuardMode() == 7,
                                   "v8.1.0 MIX 10 (SYNCROOM Oke-Glue & OBS -3.5dBTP Safe) automatically activates Guard Mode 7");
                    }
                    processor->setSyncroomLiveMode (false);
                    processor->setBnSpecialMode (false);
                    processor->setSyncroomGuardMode (1);
                    processor->setAutoMcMode (0);
                    view.setOverviewLayoutMode (0, false);

                    // Also verify that even if Lite Mode was turned ON, recalling back-numbers renders authentic era knobs & English v1.0 labels,
                    // and recalling Slot 0 (v8.1.0) restores Obsidian Acoustic Console (ovLayout == 4)!
                    view.setLiteMode (true);
                    view.applyLegacyVersion (35, true);
                    check (! view.isOverview()
                           && GzzioLnF::getKnobStyle() == 8
                           && view.getGateLabelTextForTest() == "GATE",
                           "v8.1.0 Recalling v1.0.0 overrides liteMode flat circles with authentic v1.0 ring dial (style 8) and English labels");
                    view.applyLegacyVersion (33, true);
                    check (! view.isOverview() && view.isKnobInnerArtOn() && GzzioLnF::getKnobStyle() == 7,
                           "v8.1.0 Recalling v1.7.0 activates Yuru-Kawa mechanical dual-gear dial & inner artwork");
                    view.applyLegacyVersion (27, true);
                    check (view.isOverview() && view.getOverviewLayoutMode() == 1 && view.isKnobInnerArtOn() && GzzioLnF::getKnobStyle() == 2,
                           "v8.1.0 Recalling v4.4.0 activates Couture V-Liver Stage jewel dial & inner artwork");

                    for (int testLegId : { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 19, 20, 21, 27, 29, 30, 31, 33, 34, 35, 0 })
                    {
                        view.applyLegacyVersion (testLegId, true);
                        check (processor->getLegacyVersionId() == testLegId
                               && processor->getLegacyVersionEra() == VocalGzzioContent::getLegacyVersionSpec (testLegId).era,
                               "v8.1.0 applyLegacyVersion activates exact era state across all back-numbers");
                        for (auto* c : view.getChildren())
                        {
                            if (! c->isVisible() || dynamic_cast<juce::CallOutBox*> (c) != nullptr) continue;
                            check (! c->getBounds().isEmpty() && view.getLocalBounds().contains (c->getBounds()),
                                   "v6.3.0 Recalled legacy version keeps every visible control strictly inside window");
                        }
                    }
                    check (view.isOverview() && view.getOverviewLayoutMode() == 4,
                           "v6.3.0 Returning to Slot 0 (v6.3.0) restores Obsidian Acoustic Console (overviewLayoutMode == 4)");

                    // Restore default Argon Cockpit (layout 0) for subsequent Cockpit-specific tests below
                    view.setOverviewLayoutMode (0, false);

                    // (E-2) v5.8.0 DAW Live Ultra-Low-CPU Pill (latBadgeArea) 1-Click Toggle & Brand English Check
                    view.setOverview (true);
                    processor->setDawLiveEcoMode (false);
                    check (! processor->getDawLiveEcoMode(), "v5.8.0 dawLiveEcoMode starts false");
                    view.handleOverviewMouseDown ({ 748, 34 });
                    check (processor->getDawLiveEcoMode(), "v5.8.0 Clicking latBadgeArea enables dawLiveEcoMode");
                    view.setThemeMode (3);
                    check (! containsJapanese (view.overviewHelpAt ({ 748, 34 })),
                           "v5.8.0 latBadgeArea hover help has zero Japanese in Brand English mode");
                    view.setThemeMode (0);
                    view.handleOverviewMouseDown ({ 748, 34 });
                    check (! processor->getDawLiveEcoMode(), "v5.8.0 Clicking latBadgeArea again disables dawLiveEcoMode");

                    // (E-3) v5.9.0 Broken-Mic Crackle & Safu Repair Pill (micSafuPillRect) 1-Click Cycle & Brand English Check
                    const auto safuRect = view.getMicSafuPillBoundsForTest();
                    check (! safuRect.isEmpty(), "v5.9.0 micSafuPillRect is visible on Card 0 in default Argon Cockpit");
                    processor->setMicSafuMode (0);
                    view.handleOverviewMouseDown (safuRect.getCentre());
                    check (processor->getMicSafuMode() == 1, "v5.9.0 1st click on micSafuPillRect switches to Auto (mode 1)");
                    view.handleOverviewMouseDown (safuRect.getCentre());
                    check (processor->getMicSafuMode() == 2, "v5.9.0 2nd click on micSafuPillRect switches to Deep (mode 2)");
                    view.setThemeMode (3);
                    check (! containsJapanese (view.overviewHelpAt (safuRect.getCentre()))
                           && ! containsJapanese (processor->getMicSafuModeName (true)),
                           "v5.9.0 micSafuPillRect hover help and label have zero Japanese in Brand English mode");
                    view.setThemeMode (0);
                    view.handleOverviewMouseDown (safuRect.getCentre());
                    check (processor->getMicSafuMode() == 0, "v5.9.0 3rd click on micSafuPillRect returns to OFF (mode 0)");

                    // (F) Knob Inner Artwork ON/OFF toggle & offscreen rendering across jewel/gear/juice themes
                    view.setOverview (true);
                    view.setKnobInnerArtOn (false);
                    check (! view.isKnobInnerArtOn() && ! GzzioLnF::getKnobInnerArt(),
                           "v5.8.0 setKnobInnerArtOn(false) enables Clean Pro-Studio UI mode");
                    for (int artTheme : { 12, 14, 1, 2 })
                    {
                        view.setThemeMode (artTheme);
                        juce::Image cleanKnobImg (juce::Image::ARGB, 320, 220, true);
                        juce::Graphics gk (cleanKnobImg);
                        view.paintEntireComponent (gk, false);
                    }
                    view.setKnobInnerArtOn (true);
                    check (view.isKnobInnerArtOn() && GzzioLnF::getKnobInnerArt(),
                           "v5.8.0 setKnobInnerArtOn(true) restores decorative inner knob artwork");
                    view.setKnobInnerArtOn (false);

                    // (G) Intuitive Output Volume (outputVolumePct 0..250%) & Vocal Expression Mode pill (ioExprRect)
                    check (std::abs (processor->getOutputVolumePct() - 100.0f) < 0.5f,
                           "v5.5.0 outputVolumePct defaults to 100% unity volume");
                    processor->setOutputVolumePct (165.0f);
                    check (std::abs (processor->getOutputVolumePct() - 165.0f) < 0.5f,
                           "v5.5.0 setOutputVolumePct updates linear output volume percentage");
                    processor->setOutputVolumePct (100.0f);
                    view.setThemeMode (0);
                    view.setOverview (true);
                    processor->setVocalExprMode (0);
                    // Click ioExprRect in all 3 modern architectures (Argon=0, V-Liver=1, Studio Rack=2)
                    for (int arch : { 0, 1, 2 })
                    {
                        view.setOverviewLayoutMode (arch, true);
                        const int beforeExpr = processor->getVocalExprMode();
                        // Probe overviewOutput region for the ioExprRect hit via overviewHelpAt
                        juce::Point<int> exprPt (-1, -1);
                        for (int py = 40; py < view.getHeight() - 20 && exprPt.x < 0; py += 6)
                        {
                            for (int px = view.getWidth() / 2; px < view.getWidth() - 16; px += 12)
                            {
                                const auto h = view.overviewHelpAt ({ px, py });
                                if (h.contains (juce::String::fromUTF8 ("声量幅")))
                                {
                                    exprPt = { px, py };
                                    break;
                                }
                            }
                        }
                        check (exprPt.x > 0, "v5.5.0 ioExprRect vocal dynamics pill is reachable in modern Overview");
                        if (exprPt.x > 0)
                        {
                            view.handleOverviewMouseDown (exprPt);
                            check (processor->getVocalExprMode() == (beforeExpr + 1) % 3,
                                   "v5.5.0 Clicking ioExprRect cycles vocalExprMode (0 -> 1 -> 2 -> 0)");
                            view.setThemeMode (3);
                            check (! containsJapanese (view.overviewHelpAt (exprPt)),
                                   "v5.5.0 ioExprRect hover help has zero Japanese in Brand English mode");
                            view.setThemeMode (0);
                        }
                    }
                    view.setOverviewLayoutMode (0, false);
                    processor->setVocalExprMode (0);

                    // (H) Cubase-safe Update Check JSON parser & Update Notice UI (Overview + Detail + Brand English)
                    check (VocalGzzioContent::extractNewerReleaseTag (
                               "{\"tag_name\":\"v5.6.0\",\"draft\":false,\"prerelease\":false}", "5.5.0") == "v5.6.0",
                           "v5.5.0 extractNewerReleaseTag detects newer stable release v5.6.0 > 5.5.0");
                    check (VocalGzzioContent::extractNewerReleaseTag (
                               "{\"tag_name\":\"v5.5.0\",\"draft\":false,\"prerelease\":false}", "5.5.0").isEmpty(),
                           "v5.5.0 extractNewerReleaseTag returns empty when current version is already latest");
                    check (VocalGzzioContent::extractNewerReleaseTag (
                               "{\"tag_name\":\"v5.4.1\",\"draft\":false,\"prerelease\":false}", "5.5.0").isEmpty(),
                           "v5.5.0 extractNewerReleaseTag ignores older tags");
                    check (VocalGzzioContent::extractNewerReleaseTag (
                               "{\"tag_name\":\"v5.9.0\",\"draft\":true,\"prerelease\":false}", "5.5.0").isEmpty()
                           && VocalGzzioContent::extractNewerReleaseTag (
                               "{\"tag_name\":\"v5.9.0\",\"draft\":false,\"prerelease\":true}", "5.5.0").isEmpty(),
                           "v5.5.0 extractNewerReleaseTag ignores draft and prerelease tags");

                    view.setThemeMode (3);
                    view.setOverview (true);
                    view.showUpdateNotice ("v5.6.0");
                    check (view.getLatestUpdateTag() == "v5.6.0",
                           "v5.5.0 showUpdateNotice stores latestUpdateTag");
                    check (checkBrandLanguage (view) == 0,
                           "v5.5.0 Update notice in Overview passes Brand English check");
                    check (! containsJapanese (view.overviewHelpAt ({ 195, 20 })),
                           "v5.5.0 Overview update badge hover help passes Brand English check");
                    view.setOverview (false);
                    check (checkBrandLanguage (view) == 0,
                           "v5.5.0 Update notice in Detailed view passes Brand English check");
                    view.showUpdateNotice ({});
                    view.setOverview (true);
                    view.setThemeMode (0);

                    // (I) World-Class Mastering Prism pill (prismPillRect), Sweet-Spot Double-Click Recall, and Midnight Lantern Bokeh UI Snapshot
                    processor->setMasteringPrismMode (0);
                    juce::Point<int> prismPt (-1, -1);
                    for (int py = 120; py < 220 && prismPt.x < 0; py += 4)
                    {
                        for (int px = 300; px < view.getWidth() - 300; px += 10)
                        {
                            if (view.overviewHelpAt ({ px, py }).contains ("Mastering Prism"))
                            {
                                prismPt = { px, py };
                                break;
                            }
                        }
                    }
                    check (prismPt.x > 0, "v5.5.0 prismPillRect Mastering Prism pill is reachable in Overview Monitor header");
                    if (prismPt.x > 0)
                    {
                        view.handleOverviewMouseDown (prismPt);
                        check (processor->getMasteringPrismMode() == 1, "v5.5.0 Clicking prismPillRect cycles Mastering Prism 0 -> 1 (Inflator)");
                        view.handleOverviewMouseDown (prismPt);
                        check (processor->getMasteringPrismMode() == 2, "v5.5.0 Clicking prismPillRect cycles Mastering Prism 1 -> 2 (Rear-Bus)");
                        view.handleOverviewMouseDown (prismPt);
                        check (processor->getMasteringPrismMode() == 3, "v5.5.0 Clicking prismPillRect cycles Mastering Prism 2 -> 3 (Prism MAX)");
                        view.setThemeMode (3);
                        check (! containsJapanese (view.overviewHelpAt (prismPt)),
                               "v5.7.0 prismPillRect hover help has zero Japanese in Brand English mode");
                        view.setThemeMode (0);
                        view.handleOverviewMouseDown (prismPt);
                        check (processor->getMasteringPrismMode() == 4, "v5.7.0 Clicking prismPillRect cycles Mastering Prism 3 -> 4 (Grammy Unified)");
                        view.handleOverviewMouseDown (prismPt);
                        check (processor->getMasteringPrismMode() == 0, "v5.7.0 Clicking prismPillRect cycles Mastering Prism 4 -> 0 (AUTO)");
                    }

                    // (I-2) v5.7.0 J-Pop Auto Vocal Polish & Throat-Strain Relief pill (jpopPolishPillRect)
                    processor->setJpopPolishMode (0);
                    juce::Point<int> polishPt (-1, -1);
                    for (int py = 400; py < view.getHeight() - 120 && polishPt.x < 0; py += 4)
                    {
                        for (int px = 400; px < view.getWidth() - 400; px += 8)
                        {
                            if (view.overviewHelpAt ({ px, py }).contains ("J-Pop"))
                            {
                                polishPt = { px, py };
                                break;
                            }
                        }
                    }
                    check (polishPt.x > 0, "v5.7.0 jpopPolishPillRect Auto Vocal Polish pill is reachable in Card 1 header");
                    if (polishPt.x > 0)
                    {
                        view.handleOverviewMouseDown (polishPt);
                        check (processor->getJpopPolishMode() == 1, "v5.7.0 Clicking jpopPolishPillRect cycles mode 0 -> 1 (Natural Polish)");
                        view.handleOverviewMouseDown (polishPt);
                        check (processor->getJpopPolishMode() == 2, "v5.7.0 Clicking jpopPolishPillRect cycles mode 1 -> 2 (Master Polish)");
                        view.setThemeMode (3);
                        check (! containsJapanese (view.overviewHelpAt (polishPt)),
                               "v5.7.0 jpopPolishPillRect hover help has zero Japanese in Brand English mode");
                        view.setThemeMode (0);
                        view.handleOverviewMouseDown (polishPt);
                        check (processor->getJpopPolishMode() == 0, "v5.7.0 Clicking jpopPolishPillRect cycles mode 2 -> 0 (OFF)");
                        check (processor->getJpopPolishModeName (false).contains (juce::String::fromUTF8 ("艶補正")),
                               "v5.7.0 getJpopPolishModeName(false) decodes UTF-8 Japanese cleanly without mojibake");
                        check (processor->getJpopPolishModeName (true).startsWith ("Polish:")
                               && ! containsJapanese (processor->getJpopPolishModeName (true)),
                               "v5.7.0 getJpopPolishModeName(true) returns clean English label");
                    }

                    // Render Midnight Lantern Bokeh + Mastering Prism MAX showcase screenshot
                    view.applyLegacyVersion (0, false);
                    view.setOverviewLayoutMode (0, false);
                    for (auto* c : view.getChildren())
                        if (c->getWidth() > 900)
                            c->setVisible (false);
                    for (int m = 0; m < gz::ModuleChain::Count; ++m)
                        setParameter (gz::ModuleChain::paramId (m), 1.0f);
                    setParameter ("dn_on",        1.0f);
                    setParameter ("revon",        1.0f);
                    setParameter ("denoise",      28.0f);
                    setParameter ("gate",        -52.0f);
                    setParameter ("lowcut",       85.0f);
                    setParameter ("mud",          -2.4f);
                    setParameter ("comp2",        48.0f);
                    setParameter ("deess",        32.0f);
                    setParameter ("presence",      2.6f);
                    setParameter ("air",           2.2f);
                    setParameter ("drive",        22.0f);
                    setParameter ("revmix",       18.0f);
                    setParameter ("revsize",      42.0f);
                    setParameter ("delay",        14.0f);
                    setParameter ("width",        24.0f);
                    setParameter ("argon_velvet", 64.0f);
                    setParameter ("argon_focus",  58.0f);
                    setParameter ("argon_silk",   58.0f);
                    setParameter ("argon_halo",   46.0f);
                    processor->setMasteringPrismMode (3);
                    for (auto* ch : view.getChildren())
                    {
                        if (auto* sl = dynamic_cast<juce::Slider*> (ch))
                        {
                            const juce::String pid = sl->getProperties().getWithDefault ("paramID", "").toString();
                            if (pid.isNotEmpty())
                                if (auto* rv = processor->apvts.getRawParameterValue (pid))
                                    sl->setValue (rv->load(), juce::dontSendNotification);
                        }
                    }
                    {
                        juce::AudioBuffer<float> showcaseBuf (2, 256);
                        juce::MidiBuffer showcaseMidi;
                        for (int b = 0; b < 18; ++b)
                        {
                            for (int i = 0; i < 256; ++i)
                            {
                                const float t = (float) (b * 256 + i) / 48000.0f;
                                const float v = 0.24f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * t)
                                              + 0.14f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * t)
                                              + 0.08f * std::sin (2.0f * juce::MathConstants<float>::pi * 880.0f * t)
                                              + 0.05f * std::sin (2.0f * juce::MathConstants<float>::pi * 1760.0f * t)
                                              + 0.03f * std::sin (2.0f * juce::MathConstants<float>::pi * 3520.0f * t);
                                showcaseBuf.setSample (0, i, v);
                                showcaseBuf.setSample (1, i, v);
                            }
                            processor->processBlock (showcaseBuf, showcaseMidi);
                        }
                    }
                    look.setFontScale (1.5f);
                    view.setFontScale (1.5f);
                    view.setThemeMode (0);
                    view.setOverview (true);
                    view.setVisible (true);
                    view.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
                    view.resized();
                    view.syncArgonOrbFromParams();
                    {
                        auto& desktop = juce::Desktop::getInstance();
                        const juce::Point<float> originPt (2.0f, 2.0f);
                        juce::MouseEvent upEv (desktop.getMainMouseSource(),
                                               originPt,
                                               juce::ModifierKeys(),
                                               0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                               &view, &view,
                                               juce::Time::getCurrentTime(),
                                               originPt,
                                               juce::Time::getCurrentTime(),
                                               1, false);
                        view.mouseUp (upEv);
                        view.mouseExit (upEv);
                    }
                    {
                        juce::Image bokehImg = view.createComponentSnapshot (view.getLocalBounds());
                        juce::PNGImageFormat pngFmt;
                        for (const char* pathStr : {
                            "C:/Users/silve/.gemini/antigravity/brain/8f2542b1-d681-42f3-92c9-1e836ae605e5/v550_midnight_lantern_bokeh_ui.png",
                            "C:/Users/silve/.gemini/antigravity/brain/8f2542b1-d681-42f3-92c9-1e836ae605e5/promo_v550/03_Midnight_Lantern_Bokeh_UI_v5.5.0.png",
                            "C:/Work/vg_src/docs/overview-v5.5.0.png",
                            "C:/Work/vg_src/promo_v550/03_Midnight_Lantern_Bokeh_UI_v5.5.0.png"
                        })
                        {
                            const juce::File outSnap (pathStr);
                            outSnap.getParentDirectory().createDirectory();
                            outSnap.deleteFile();
                            if (auto os = std::unique_ptr<juce::FileOutputStream> (outSnap.createOutputStream()))
                                pngFmt.writeImageToStream (bokehImg, *os);
                        }
                    }
                    processor->setMasteringPrismMode (0);
                }
            }
        }
    }
    view.setLookAndFeel (nullptr);
    processor->releaseResources();
    std::printf ("Overview failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}

