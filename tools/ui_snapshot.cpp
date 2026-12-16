#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"
#include <cstdio>

// 実際の画面部品を描画する。端末の音声機器や利用者の設定には触れない。
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 2;
    VocalGzzioProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    GzzioLnF look;
    look.setKawaiiTypeface (juce::Typeface::createSystemTypefaceFor (
        BinaryData::kawaii_font_ttf, BinaryData::kawaii_font_ttfSize));
    const float fontScale = argc > 4 ? (float) std::atof (argv[4]) : 1.5f;
    look.setFontScale (fontScale);
    {
        VocalGzzioContent content (processor);
        content.setLookAndFeel (&look);
        content.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        content.setFontScale (fontScale);
        const int theme = argc > 2 ? std::atoi (argv[2]) : 0;
        const bool detailed = argc > 3 && std::atoi (argv[3]) != 0;
        content.restoreUiState (detailed, 0, false, theme);
        if (argc > 5) content.setFocusedEditing (std::atoi (argv[5]) != 0);
        if (argc > 6) content.setOverview (std::atoi (argv[6]) != 0);
        if (argc > 7 && std::atoi (argv[7]) >= 0) content.setOverviewLayoutMode (std::atoi (argv[7]));
        if (const auto ss = juce::SystemStats::getEnvironmentVariable ("GZ_SEASON", ""); ss.isNotEmpty())
            content.forceSeason (ss.getIntValue());
        if (argc > 8 && std::atoi (argv[8]) != 0)
        {
            auto setParam = [&] (const char* id, float val)
            {
                if (auto* p = processor.apvts.getParameter (id))
                    p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (val));
            };
            setParam ("argon_velvet", 62.0f);
            setParam ("argon_focus",  58.0f);
            setParam ("argon_silk",   54.0f);
            setParam ("argon_halo",   42.0f);
            setParam ("denoise",      28.0f);
            setParam ("comp2",        48.0f);
            setParam ("presence",     3.6f);
            setParam ("air",          36.0f);
            setParam ("revmix",       26.0f);
            content.syncArgonOrbFromParams();
            juce::AudioBuffer<float> demoBuf (2, 256);
            juce::MidiBuffer midi;
            double phase = 0.0;
            const double f0 = 220.0; // A3 vocal note
            for (int b = 0; b < 24; ++b)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float s = (float) (0.32 * std::sin (phase)
                                           + 0.16 * std::sin (phase * 2.0)
                                           + 0.09 * std::sin (phase * 3.0)
                                           + 0.05 * std::sin (phase * 5.0)
                                           + 0.02 * std::sin (phase * 14.0));
                    demoBuf.setSample (0, i, s);
                    demoBuf.setSample (1, i, s);
                    phase += 2.0 * juce::MathConstants<double>::pi * f0 / 48000.0;
                }
                processor.processBlock (demoBuf, midi);
            }
            content.setOverview (content.isOverview());
        }
        if (argc > 9)
        {
            const int m9 = std::atoi (argv[9]);
            if (m9 >= 1 && m9 <= 3) { content.setAccessMode (m9); content.clearVividToastForTest(); }
            else if (m9 != 0)       content.setLiteMode (true);
        }
        if (argc > 11 && std::atoi (argv[11]) != 0)
        {
            processor.setChorusBoostMode (true);
            processor.triggerLiveSe (1);
        }
        if (argc > 12 && std::atoi (argv[12]) > 0)
        {
            content.applyLegacyVersion (std::atoi (argv[12]), true);
        }
        if (argc > 14 && std::atoi (argv[14]) != 0)
        {
            processor.applyProSingingInitialSetup();
            juce::AudioBuffer<float> voiceBuf (2, 512);
            juce::MidiBuffer midi;
            double ph = 0.0;
            for (int blk = 0; blk < 28; ++blk)
            {
                auto* L = voiceBuf.getWritePointer (0);
                auto* R = voiceBuf.getWritePointer (1);
                for (int n = 0; n < 512; ++n)
                {
                    const double f0 = 220.0;
                    ph += juce::MathConstants<double>::twoPi * f0 / 48000.0;
                    const float s = (float) (0.20 * std::sin (ph)
                                           + 0.11 * std::sin (2.0 * ph)
                                           + 0.06 * std::sin (3.0 * ph)
                                           + 0.03 * std::sin (5.0 * ph)
                                           + 0.02 * std::sin (12.0 * ph));
                    L[n] = R[n] = s;
                }
                processor.processBlock (voiceBuf, midi);
            }
            content.syncArgonOrbFromParams();
            content.syncQuickAssistButtons();
        }
        if (argc > 15 && std::atoi (argv[15]) > 0)
        {
            content.applyReferenceMixPresetByIndex (std::atoi (argv[15]) - 1, argc > 16 && std::atoi (argv[16]) != 0);
            if (argc > 14 && std::atoi (argv[14]) != 0)
            {
                juce::AudioBuffer<float> mixBuf (2, 512);
                juce::MidiBuffer midiMix;
                double ph = 0.0;
                for (int blk = 0; blk < 20; ++blk)
                {
                    auto* L = mixBuf.getWritePointer (0);
                    auto* R = mixBuf.getWritePointer (1);
                    for (int n = 0; n < 512; ++n)
                    {
                        ph += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
                        const float s = (float) (0.22 * std::sin (ph) + 0.12 * std::sin (2.0 * ph) + 0.06 * std::sin (3.0 * ph) + 0.03 * std::sin (13.0 * ph));
                        L[n] = R[n] = s;
                    }
                    processor.processBlock (mixBuf, midiMix);
                }
            }
        }
        if (argc > 17 && std::atoi (argv[17]) != 0)
        {
            const int srFlag = std::atoi (argv[17]);
            if (srFlag == 6)
            {
                processor.setBnSpecialMode (true);
            }
            else if (srFlag == 7)
            {
                processor.setSyncroomLiveMode (true);
                processor.setAutoMcMode (1);
                processor.setSyncroomGuardMode (4);
                processor.setBnSpecialMode (true);
            }
            else if (srFlag == 8)
            {
                processor.setSyncroomLiveMode (true);
                processor.setAutoMcMode (1);
                processor.setSyncroomGuardMode (5);
                processor.setBnSpecialMode (true);
            }
            else if (srFlag == 9)
            {
                processor.setSyncroomLiveMode (true);
                processor.setAutoMcMode (1);
                processor.setSyncroomGuardMode (6);
                processor.setBnSpecialMode (true);
            }
            else
            {
                processor.setSyncroomLiveMode (true);
                processor.setAutoMcMode (srFlag == 2 ? 2 : 1);
                processor.setSyncroomGuardMode (srFlag == 5 ? 4 : (srFlag == 4 ? 3 : (srFlag == 3 ? 2 : 1)));
            }
        }
        content.resized();
        if (argc > 13 && std::atoi (argv[13]) != 0)
        {
            const int popMode = std::atoi (argv[13]);
            if (popMode == 2 || popMode == 3)
            {
                content.setDenoiseClearVisibleForTest (true);
                content.openSizePopupForTest();
                if (popMode == 3)
                    content.setKnobInnerArtOn (false);
                content.setThemeMode (theme);
                content.resized();
            }
            else if (popMode == 4)
            {
                content.openCheckupPopupForTest();
                content.resized();
            }
            else if (popMode == 5)
            {
                content.openPresetPalette (0, { 28, 66, 158, 38 }, true);
                content.resized();
            }
            else
            {
                content.openLegacyVersionPopup ({ 724, 20, 64, 34 });
            }
        }
        const float uiScale = (argc > 10 && std::atof (argv[10]) > 0.1) ? (float) std::atof (argv[10]) : 1.0f;
        auto picture = content.createComponentSnapshot (content.getLocalBounds(), true, uiScale);
        const auto target = juce::File::getCurrentWorkingDirectory().getChildFile (
            juce::String::fromUTF8 (argv[1]));
        target.getParentDirectory().createDirectory();
        juce::FileOutputStream output (target);
        if (! output.openedOk()) return 3;
        output.setPosition (0);
        output.truncate();
        juce::PNGImageFormat format;
        if (! format.writeImageToStream (picture, output)) return 4;
        if (argc > 12 && std::atoi (argv[12]) > 0)
            content.applyLegacyVersion (0, true);
        content.setLookAndFeel (nullptr);
    }
    processor.releaseResources();
    return 0;
}
