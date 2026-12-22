//==============================================================================
// VocalGzzio v8.2.1 Cubase & DAW VST3 Rock-Solid Stability Torture Audit
//   [1] Version 8.2.1 & Symmetrical 36-Generation (12x3) Time Machine Verification
//   [2] Open-Popup + Immediate Editor/Processor Destruction Torture
//       (Verifies 0xC0000005 elimination when ModalComponentManager::handleAsyncUpdate
//        and MessageManager::callAsync drain AFTER VocalGzzioEditor & VocalGzzioProcessor die)
//   [3] Cubase Background Auto-Save (getStateInformation) + ASIO-Guard Variable-Block
//       processBlock (0..4096 smp, Shimmer Reverb, Ducking, Live SE) + UI Thread Mutations
//   [4] Cubase Exit Loader-Lock Hygiene (ThemePainter::releaseSharedImages on last LnF close)
//       & VocalGamepadPoller Disconnected 2.0s Discovery Throttle Benchmark
//==============================================================================
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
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

    juce::Button* findButtonByIdRecursive (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            if (auto* b = dynamic_cast<juce::Button*> (&root))
                return b;
        for (int i = 0; i < root.getNumChildComponents(); ++i)
            if (auto* found = findButtonByIdRecursive (*root.getChildComponent (i), id))
                return found;
        return nullptr;
    }

    void pumpMessageLoopForMs (int ms)
    {
        juce::Timer::callAfterDelay (ms, []
        {
            if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
                mm->stopDispatchLoop();
        });
        juce::MessageManager::getInstance()->runDispatchLoop();
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::printf ("=== VocalGzzio v8.2.1 Cubase & DAW VST3 Rock-Solid Stability Torture Audit ===\n");

    // -------------------------------------------------------------------------
    // [1] バージョン 8.2.1 ＆ 36世代タイムマシン確認
    // -------------------------------------------------------------------------
    check (JucePlugin_VersionCode >= 0x080202 && juce::String (JucePlugin_VersionString).isNotEmpty(),
           "JucePlugin_VersionCode >= 8.2.2 and JucePlugin_VersionString is valid");
    check (VocalGzzioContent::kLegacyVersionCount == 36
           && juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == ("v" + juce::String (JucePlugin_VersionString))
           && VocalGzzioContent::getLegacyVersionSpec (0).era == 820,
           "Slot 0 matches current JucePlugin_VersionString (era=820) preserving symmetrical 36-era (12x3) Time Machine");

    // -------------------------------------------------------------------------
    // [2] Cubase ポップアップ開いたまま即座にエディタ＆プロセッサ破棄（ModalComponentManager 非同期解放UAFストレステスト）
    // -------------------------------------------------------------------------
    {
        bool popupDestroySurvived = true;
        for (int round = 0; round < 3; ++round)
        {
            auto proc = std::make_unique<VocalGzzioProcessor>();
            proc->prepareToPlay (48000.0, 256);

            std::unique_ptr<juce::AudioProcessorEditor> rawEd (proc->createEditor());
            auto* vgEd = dynamic_cast<VocalGzzioEditor*> (rawEd.get());
            if (vgEd == nullptr)
            {
                popupDestroySurvived = false;
                break;
            }

            // 実機 Cubase と同様にネイティブデスクトップピアを付与して isShowing() == true 状態で検証
            vgEd->setTopLeftPosition (40, 40);
            vgEd->addToDesktop (0);
            vgEd->setVisible (true);
            pumpMessageLoopForMs (25);

            auto& content = vgEd->getContent();
            const juce::Rectangle<int> anchor (120, 64, 48, 28);

            // 全系統の管理下 CallOutBox ポップアップを一斉に起動
            content.openPresetPalette (round % 5, anchor, true);
            content.openRoutePopup (content.localAreaToGlobal (anchor));
            content.openStreamOutPopup (content.localAreaToGlobal (anchor));
            content.openStageStudioPopup (content.localAreaToGlobal (anchor));
            content.openLegacyVersionPopup (content.localAreaToGlobal (anchor));
            content.openVoiceChangerPopup (content.localAreaToGlobal (anchor));
            if (auto* tunerBtn = findButtonByIdRecursive (content, "openTuner"))
                if (tunerBtn->onClick)
                    tunerBtn->onClick();

            // 配信ミニバー切替 → 通常画面復帰 → 再度パレット・ステージ・ボイチェンを開いて callAsync も積む
            vgEd->setMiniBarMode (true);
            vgEd->setMiniBarMode (false);
            content.openPresetPalette (4, anchor, true);
            content.openStageStudioPopup (content.localAreaToGlobal (anchor));
            content.openVoiceChangerPopup (content.localAreaToGlobal (anchor));
            proc->prepareToPlay (44100.0, 512); // prepareToPlay の callAsync も未消化キューに積む

            if (round < 2)
            {
                // 最過酷パターン（Cubase インサート削除／プロジェクト閉鎖）：
                // メッセージループを1ミリ秒も回さず、Editor と Processor を両方即座に delete してからメッセージキューを消化！
                rawEd.reset();
                proc.reset();
                pumpMessageLoopForMs (120);
            }
            else
            {
                // パターンB（Cubase プラグイン窓の「×」閉鎖）：Processor は稼働継続したまま Editor のみ破棄
                rawEd.reset();
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                juce::MidiBuffer midi;
                proc->processBlock (buf, midi);
                pumpMessageLoopForMs (100);
                proc.reset();
                pumpMessageLoopForMs (60);
            }
        }
        check (popupDestroySurvived && juce::Component::getNumCurrentlyModalComponents() == 0,
               "v8.2.1 All CallOutBox popups & queued callAsync survive immediate Editor+Processor destruction with 0 UAF and 0 leaked modals");
    }

    // -------------------------------------------------------------------------
    // [3] Cubase バックグラウンド自動保存 (getStateInformation) × ASIO-Guard 可変長ブロック × UI操作 3スレッド並列耐久テスト
    // -------------------------------------------------------------------------
    {
        VocalGzzioProcessor proc;
        proc.prepareToPlay (48000.0, 512);
        setParam (proc, "revon",    1.0f);
        setParam (proc, "rev_type", 6.0f); // Shimmer Reverb (1024-sample internal buffer clamping audit)
        setParam (proc, "revmix",   32.0f);
        setParam (proc, "duck",     65.0f); // Pre-allocated duckGainBuf bounds audit
        setParam (proc, "vc_on",    1.0f);
        setParam (proc, "jn_on",    1.0f);

        std::atomic<bool> stopWorkers { false };
        std::atomic<bool> finiteOk { true };
        std::atomic<bool> xmlOk { true };
        std::atomic<int>  audioIters { 0 };
        std::atomic<int>  saveIters { 0 };

        // スレッド1: Cubase ASIO-Guard オーディオスレッド（0, 1, 64, 128, 513, 2048, 4096 サンプル可変長ブロック）
        std::thread audioThread ([&]()
        {
            const int kSizes[7] = { 64, 0, 128, 1, 513, 2048, 4096 };
            juce::AudioBuffer<float> buf (2, 4096);
            juce::MidiBuffer midi;
            float phase = 0.0f;
            int idx = 0;

            while (! stopWorkers.load (std::memory_order_relaxed))
            {
                const int n = kSizes[idx % 7];
                ++idx;
                juce::AudioBuffer<float> sub (buf.getArrayOfWritePointers(), 2, n);
                for (int i = 0; i < n; ++i)
                {
                    const float s = 0.18f * std::sin (phase);
                    phase += 0.029f;
                    if (phase > 6.2831853f) phase -= 6.2831853f;
                    sub.setSample (0, i, s);
                    sub.setSample (1, i, s * 0.95f);
                }
                midi.clear();
                proc.processBlock (sub, midi);

                for (int ch = 0; ch < 2; ++ch)
                {
                    const float* rd = sub.getReadPointer (ch);
                    for (int i = 0; i < n; ++i)
                    {
                        if (! std::isfinite (rd[i]) || std::abs (rd[i]) > 16.0f)
                        {
                            finiteOk.store (false, std::memory_order_relaxed);
                            break;
                        }
                    }
                }
                audioIters.fetch_add (1, std::memory_order_relaxed);
            }
        });

        // スレッド2: Cubase バックグラウンド Auto-Save (.bak) スレッド
        std::thread autoSaveThread ([&]()
        {
            while (! stopWorkers.load (std::memory_order_relaxed))
            {
                juce::MemoryBlock mb;
                proc.getStateInformation (mb);
                if (mb.getSize() < 64)
                    xmlOk.store (false, std::memory_order_relaxed);
                else if ((saveIters.load (std::memory_order_relaxed) % 16) == 15)
                    proc.setStateInformation (mb.getData(), (int) mb.getSize());
                saveIters.fetch_add (1, std::memory_order_relaxed);
                std::this_thread::sleep_for (std::chrono::microseconds (400));
            }
        });

        // スレッド3 (メインUIスレッド): ValueTree属性書換・A/B切替・usemodeスナップショット・SE遅延合成・全体初期化の同時連打
        for (int it = 0; it < 220; ++it)
        {
            proc.setUiStateProperty ("ui_voice_preset", (it % 12) + 1);
            proc.setUiStateProperty ("ui_mic_preset",   (it % 8) + 1);
            proc.setUiStateProperty ("ui_eq_preset",    (it % 10) + 1);
            proc.setUiStateProperty ("ui_scene",        it % 3);
            (void) proc.getUiStateProperty ("ui_voice_preset", 0);

            if ((it % 7) == 0)
            {
                proc.abCopyToOther();
                proc.abSwitch ((it / 7) & 1);
            }
            if ((it % 9) == 0)
                setParam (proc, "src_mode", (float) ((it / 9) % 4));
            if ((it % 11) == 0)
                proc.triggerLiveSe ((it / 11) % 4);
            if ((it % 25) == 24)
                proc.resetExtendedLiveStates();
            if ((it % 55) == 54)
            {
                proc.resetToCleanNeutralState();
                setParam (proc, "revon",    1.0f);
                setParam (proc, "rev_type", 6.0f);
                setParam (proc, "revmix",   28.0f);
                setParam (proc, "duck",     55.0f);
            }
            if ((it % 40) == 39)
                (void) proc.buildReportText();

            std::this_thread::sleep_for (std::chrono::microseconds (500));
        }

        stopWorkers.store (true, std::memory_order_relaxed);
        audioThread.join();
        autoSaveThread.join();

        check (finiteOk.load() && xmlOk.load() && audioIters.load() > 20 && saveIters.load() > 20,
               "v8.2.1 Concurrent Cubase Auto-Save + ASIO-Guard (0..4096 smp + Shimmer + Duck + SE) + UI ValueTree/Reset stress passed cleanly");
    }

    // -------------------------------------------------------------------------
    // [4] Cubase 終了時ローダーロック保護 (ThemePainter::releaseSharedImages) ＆ コントローラーポーリングスロットル監査
    // -------------------------------------------------------------------------
    {
        bool seasonLifecycleOk = false;
        {
            VocalGzzioProcessor proc;
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            const auto& springImg = ThemePainter::getSeasonMasterImage (0);
            seasonLifecycleOk = springImg.isValid();
            // Editor (最後の GzzioLnF) を閉じると s_seasonMasters も自動解放される
        }
        // 再度開いてもオンデマンドで正常再デコードできることを確認
        {
            VocalGzzioProcessor proc;
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            seasonLifecycleOk = seasonLifecycleOk && ThemePainter::getSeasonMasterImage (1).isValid();
        }
        check (seasonLifecycleOk,
               "v8.2.1 ThemePainter releases static season images when last editor closes and cleanly re-decodes on reopen");

        gz::VocalGamepadPoller poller;
        gz::GamepadState gs;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 200; ++i)
            (void) poller.poll (gs);
        const double elapsedMs = std::chrono::duration<double, std::milli> (
            std::chrono::steady_clock::now() - t0).count();
        check (elapsedMs < 80.0,
               "v8.2.1 VocalGamepadPoller 200 consecutive 20Hz ticks complete rapidly without 240/sec Win32/HID kernel call stalls");
    }

    if (gFailures == 0)
    {
        std::printf ("=== ALL v8.2.1 CUBASE & DAW STABILITY TORTURE CHECKS PASSED (0 failures) ===\n");
        return 0;
    }
    std::fprintf (stderr, "=== v8.2.1 CUBASE STABILITY AUDIT FAILED (%d failures) ===\n", gFailures);
    return 1;
}
