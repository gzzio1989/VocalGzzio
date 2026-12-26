#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

// 実際の画面部品を描画する。--process-wav 指定時は実機 VocalGzzioProcessor DSP に WAV を通して書き出す。
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 2;

    if (std::strcmp (argv[1], "--version") == 0)
    {
        std::printf ("%s\n", JucePlugin_VersionString);
        return 0;
    }

    if (argc >= 4 && std::strcmp (argv[1], "--process-wav") == 0)
    {
        const juce::File inFile (juce::String::fromUTF8 (argv[2]));
        const juce::File outFile (juce::String::fromUTF8 (argv[3]));
        const int mode = (argc > 4) ? std::atoi (argv[4]) : 0;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (inFile));
        if (reader == nullptr) return 10;

        const double sr = reader->sampleRate;
        const int totalSamples = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> audio (2, totalSamples);
        audio.clear();
        reader->read (&audio, 0, totalSamples, 0, true, true);
        if (reader->numChannels == 1)
            audio.copyFrom (1, 0, audio, 0, 0, totalSamples);

        VocalGzzioProcessor proc;
        proc.setPlayConfigDetails (2, 2, sr, 256);
        proc.prepareToPlay (sr, 256);
        auto setP = [&] (const char* id, float val)
        {
            if (auto* prm = proc.apvts.getParameter (id))
                prm->setValueNotifyingHost (proc.apvts.getParameterRange (id).convertTo0to1 (val));
        };

        // v8.3.0 実機スタジオ仕様（足し算方式・完全ドライ基準・偽ビブラート/立体ハロー/強制ハモリ一切ゼロ）
        proc.resetToCleanNeutralState (false);
        setP ("mod_souji",    1.0f);
        setP ("mod_seiton",   1.0f);
        setP ("mod_sagyo",    1.0f);
        setP ("mod_tsuya",    1.0f);
        setP ("gate_on",      1.0f);
        setP ("gate",       -42.0f);
        setP ("dn_on",        1.0f);
        setP ("denoise",     86.0f);
        setP ("lowcut",      92.0f);
        setP ("mud",         -3.8f);
        setP ("harsh",       -1.6f);
        setP ("comp1",       26.0f);
        setP ("comp2",       30.0f);
        setP ("deess",       26.0f);
        setP ("presence",     2.4f);
        setP ("air",          1.8f);
        setP ("argon_velvet",24.0f);
        setP ("argon_focus", 28.0f);
        setP ("argon_silk",  26.0f);
        setP ("argon_halo",   0.0f);
        setP ("revon",        0.0f);
        setP ("revmix",       0.0f);
        proc.setSyncroomLiveMode (true);
        proc.setSyncroomGuardMode (7); // MIX 10 光学クレスト接着＆OBS -3.5 dBTP ゼロ音割れ天井

        if (mode == 1)
        {
            // 伴奏MIXモード：自然なボーカル馴染み＋極薄スタジオプレート(12%)のみ（不自然な人工ハモリ・ビブラート・立体ハローは一切不使用）
            setP ("mod_kukan", 1.0f);
            setP ("rev_type",  2.0f);
            setP ("revon",     1.0f);
            setP ("revmix",   12.0f);
            setP ("revsize",  42.0f);
            setP ("duck",     55.0f);
        }

        // 先頭 0.45 秒の純粋な部屋ノイズ区間で requestDenoiseLearn() を完走させてノイズ指紋を完全ロック
        {
            const int noiseSpan = juce::jmin (totalSamples, juce::jmax (256, (int) (sr * 0.42)));
            proc.requestDenoiseLearn();
            juce::AudioBuffer<float> warm (2, 256);
            juce::MidiBuffer midi;
            for (int blk = 0; blk < 520; ++blk)
            {
                const int off = (blk * 256) % juce::jmax (1, noiseSpan - 256);
                warm.copyFrom (0, 0, audio, 0, off, 256);
                warm.copyFrom (1, 0, audio, 1, off, 256);
                proc.processBlock (warm, midi);
                if (blk > 40 && ! proc.isDenoiseLearning() && proc.isDenoiseLearned())
                    break;
            }
            std::printf ("  [process-wav] dnLearned=%d result=%d levelDb=%.1f\n",
                         proc.isDenoiseLearned() ? 1 : 0, proc.getDenoiseLearnResult(), proc.getDenoiseLearnLevelDb());
        }

        juce::MidiBuffer midi;
        juce::AudioBuffer<float> block (2, 256);
        for (int pos = 0; pos < totalSamples; pos += 256)
        {
            const int n = juce::jmin (256, totalSamples - pos);
            block.setSize (2, n, false, false, true);
            block.copyFrom (0, 0, audio, 0, pos, n);
            block.copyFrom (1, 0, audio, 1, pos, n);
            proc.processBlock (block, midi);
            audio.copyFrom (0, pos, block, 0, 0, n);
            audio.copyFrom (1, pos, block, 1, 0, n);
        }

        // [v8.2.2] 恒久波形品質ゲート：NaN/Inf・デジタルクリップ・物理スロープ上限・中心64サンプル局所インパルス段差クレスト比・ブロック境界ジャンプを厳密検査し、異常波形は絶対に書き出さない
        {
            float outPeak = 0.0f, outMaxDy = 0.0f, outMaxD2y = 0.0f, outBlkMaxDy = 0.0f, maxD2Crest = 0.0f;
            int   worstCrestIdx = 0;
            bool  allFinite = true;
            std::vector<float> d2Buf ((size_t) juce::jmax (1, totalSamples), 0.0f);

            for (int ch = 0; ch < 2; ++ch)
            {
                const float* rOut = audio.getReadPointer (ch);
                std::fill (d2Buf.begin(), d2Buf.end(), 0.0f);
                for (int i = 0; i < totalSamples; ++i)
                {
                    const float y = rOut[i];
                    if (! std::isfinite (y)) { allFinite = false; break; }
                    outPeak = juce::jmax (outPeak, std::abs (y));
                    if (i >= 1)
                    {
                        const float dyOut = std::abs (rOut[i] - rOut[i - 1]);
                        outMaxDy = juce::jmax (outMaxDy, dyOut);
                        if ((i % 256) == 0)
                            outBlkMaxDy = juce::jmax (outBlkMaxDy, dyOut);
                    }
                    if (i >= 2)
                    {
                        const float d2Out = std::abs (rOut[i] - 2.0f * rOut[i - 1] + rOut[i - 2]);
                        d2Buf[(size_t) i] = d2Out;
                        outMaxD2y = juce::jmax (outMaxD2y, d2Out);
                    }
                }
                for (int idx = 34; idx + 33 < totalSamples; ++idx)
                {
                    const float pk2 = d2Buf[(size_t) idx];
                    if (pk2 > 0.085f)
                    {
                        double sq = 0.0;
                        for (int m = idx - 32; m < idx - 2; ++m)
                            sq += (double) d2Buf[(size_t) m] * (double) d2Buf[(size_t) m];
                        for (int m = idx + 3; m < idx + 33; ++m)
                            sq += (double) d2Buf[(size_t) m] * (double) d2Buf[(size_t) m];
                        const float bgRms = (float) std::sqrt (sq / 60.0);
                        const float crest = pk2 / juce::jmax (0.008f, bgRms);
                        if (crest > maxD2Crest)
                        {
                            maxD2Crest = crest;
                            worstCrestIdx = idx;
                        }
                    }
                }
            }
            std::printf ("  [process-wav-gate] ver=%s finite=%d peak=%.4f maxDy=%.4f maxD2y=%.4f maxCrest=%.2f@%.2fs blkMaxDy=%.4f\n",
                         JucePlugin_VersionString, allFinite ? 1 : 0, outPeak, outMaxDy, outMaxD2y,
                         maxD2Crest, (double) worstCrestIdx / sr, outBlkMaxDy);
            if (! allFinite || outPeak > 0.96f || outMaxDy > 0.44f || outMaxD2y > 0.45f || maxD2Crest > 8.5f || outBlkMaxDy > 0.36f)
            {
                std::fprintf (stderr, "  [process-wav-gate] REJECTED: Crackle / discontinuity / clipping detected! Refusing to write defective WAV.\n");
                proc.releaseResources();
                return 22;
            }
        }

        outFile.getParentDirectory().createDirectory();
        if (outFile.existsAsFile()) outFile.deleteFile();
        juce::WavAudioFormat wavFmt;
        std::unique_ptr<juce::FileOutputStream> outStream (outFile.createOutputStream());
        if (outStream == nullptr) return 11;
        std::unique_ptr<juce::AudioFormatWriter> writer (
            wavFmt.createWriterFor (outStream.get(), sr, 2, 24, {}, 0));
        if (writer == nullptr) return 12;
        outStream.release();
        writer->writeFromAudioSampleBuffer (audio, 0, totalSamples);
        proc.releaseResources();
        return 0;
    }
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
            setParam ("presence",     2.8f);
            setParam ("air",          2.8f);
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
            content.clearVividToastForTest();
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
            else if (srFlag == 10)
            {
                processor.setSyncroomLiveMode (true);
                processor.setAutoMcMode (1);
                processor.setSyncroomGuardMode (7);
                processor.setBnSpecialMode (false);
            }
            else
            {
                processor.setSyncroomLiveMode (true);
                processor.setAutoMcMode (srFlag == 2 ? 2 : 1);
                processor.setSyncroomGuardMode (srFlag == 5 ? 4 : (srFlag == 4 ? 3 : (srFlag == 3 ? 2 : 1)));
            }
        }
        if (const auto tb = juce::SystemStats::getEnvironmentVariable ("GZ_TAB", ""); tb.isNotEmpty())
            content.restoreUiState (detailed, tb.getIntValue(), false, theme);
        if (const auto lg = juce::SystemStats::getEnvironmentVariable ("GZ_LANG", ""); lg.isNotEmpty())
            content.setGlobalLanguage (lg.getIntValue(), true);
        if (const auto meq = juce::SystemStats::getEnvironmentVariable ("GZ_MANUAL_EQ", ""); meq.isNotEmpty() && meq.getIntValue() != 0)
        {
            auto setEqP = [&] (const char* id, float val)
            {
                if (auto* p = processor.apvts.getParameter (id))
                    p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (val));
            };
            setEqP ("lowcut",   20.0f);
            setEqP ("seq_on",    1.0f);
            setEqP ("seq_mode",  1.0f);
            setEqP ("seq_f1",   52.0f);
            setEqP ("seq_q1",    1.2f);
            setEqP ("seq_d1",   -6.5f); // +6.5 dB sub-bass boost at 52 Hz (<80 Hz!)
            setEqP ("seq_f2",  340.0f);
            setEqP ("seq_q2",    1.8f);
            setEqP ("seq_d2",   +4.2f); // -4.2 dB mud cut
            setEqP ("seq_f3",12500.0f);
            setEqP ("seq_q3",    1.1f);
            setEqP ("seq_d3",   -4.8f); // +4.8 dB silky air boost
        }
        if (const auto ug = juce::SystemStats::getEnvironmentVariable ("GZ_UPSTREAM_GLITCH", ""); ug.isNotEmpty() && ug.getIntValue() != 0)
        {
            const int gMode = ug.getIntValue();
            juce::AudioBuffer<float> gBuf (2, 256);
            juce::MidiBuffer gMidi;
            double phG = 0.0;
            for (int blk = 0; blk < 32; ++blk)
            {
                for (int n = 0; n < 256; ++n)
                {
                    float s = 0.0f;
                    if (gMode == 2)
                    {
                        const bool burst = (blk >= 2 && blk <= 12) || (blk >= 18 && blk <= 28);
                        s = burst ? (float) (0.16 * std::sin (phG)) : 0.0f;
                        phG += juce::MathConstants<double>::twoPi * 2000.0 / 48000.0;
                    }
                    else
                    {
                        s = (float) (0.24 * std::sin (phG));
                        phG += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
                        if ((blk == 8 || blk == 16 || blk == 24) && n >= 40 && n < 96)
                            s = 0.0f;
                    }
                    gBuf.setSample (0, n, s);
                    gBuf.setSample (1, n, s);
                }
                processor.processBlock (gBuf, gMidi);
            }
            content.debugPumpTimerTick();
        }
        content.resized();
        if (const auto hm = juce::SystemStats::getEnvironmentVariable ("GZ_HOVER_MOD", ""); hm.isNotEmpty())
            content.setHoveredRailModuleForTest (hm.getIntValue());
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
            else if (popMode == 6)
            {
                content.openGamepadMapPopupForTest();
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
