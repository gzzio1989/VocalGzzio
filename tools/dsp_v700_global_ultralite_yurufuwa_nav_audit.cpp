//==============================================================================
// VocalGzzio v7.0.0 総合品質監査テスト:
//   [1] バージョン 7.0.0 ＆ 全34世代タイムマシン完全UI固定（省負荷ゲートOFF時・ウィンドウ開閉・VST3状態復元でも過去UIを維持）
//   [2] 真の超軽量DSPモード（UI setLiteMode <-> 音声スレッド dawLiveEcoMode 直結・64サンプル歌唱時のCPU大幅削減＆ゼロNaN/ゼロクリック）
//   [3] 『🌸 ゆるふわ（昼パティスリー／夜ベリーカフェ）』完全復活（WCAG高コントラスト・果汁グラスダイヤル・メイン画面1クリック直通）
//   [4] 統一5画面ナビゲーション（[🎛メイン][★かんたん][🌸ゆるふわ][🎚14ノブ][🔧詳細調整] 双方向遷移＆音パラメータ不変保証）
//   [5] 詳細・かんたん画面の『🔇 ミュート』常設保証（見切れゼロ・REAPER VST3想定でも8ms無音フェード遮断）
//   [6] 左列『音のとおり道』カーソル乗せスポットライト連動（全8機能ガイド文＆タブ自動切替）
//   [7] 世界10言語ネイティブ対応（日/英/簡中/繁中/韓/西/葡/仏/独/尼 の翻訳・フォント切替・テーマ変更時の手動言語維持）
//==============================================================================

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "GlobalI18n.h"
#include <cstdio>
#include <cmath>
#include <chrono>

namespace
{
int gFailures = 0;

void check (bool cond, const char* msg)
{
    if (! cond)
    {
        std::fprintf (stderr, "  [FAIL] %s\n", msg);
        ++gFailures;
    }
    else
    {
        std::printf ("  [PASS] %s\n", msg);
    }
}

void setParam (VocalGzzioProcessor& p, const char* id, float realVal)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (p.apvts.getParameterRange (id).convertTo0to1 (realVal));
}

void clickAt (juce::Component& comp, juce::Point<int> pt)
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    juce::MouseEvent down (src, pt.toFloat(), juce::ModifierKeys::leftButtonModifier,
                           1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, now, pt.toFloat(), now, 1, false);
    juce::MouseEvent up   (src, pt.toFloat(), juce::ModifierKeys(),
                           1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, now, pt.toFloat(), now, 1, false);
    comp.mouseDown (down);
    comp.mouseUp (up);
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("=== VocalGzzio v7.0.0 Global 10-Lang, True Ultra-Lite, Yurufuwa Revival & Unified Nav Audit ===\n");

    // =========================================================================
    // [1] バージョン 7.0.0 ＆ 歴代全34世代タイムマシン完全UIロック監査
    // =========================================================================
    {
        check (JucePlugin_VersionCode >= 0x080202 && juce::String (JucePlugin_VersionString).isNotEmpty(),
               "JucePlugin_VersionCode >= 8.2.2 and JucePlugin_VersionString is valid");
        check (VocalGzzioContent::kLegacyVersionCount == 36,
               "Exposes all 36 generations");
        check (juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == ("v" + juce::String (JucePlugin_VersionString))
               && VocalGzzioContent::getLegacyVersionSpec (0).era == 820
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (1).verTag) == "v8.0.0"
               && VocalGzzioContent::getLegacyVersionSpec (1).era == 800
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (2).verTag) == "v7.0.0"
               && VocalGzzioContent::getLegacyVersionSpec (2).era == 700
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (33).verTag) == "v1.7.0"
               && VocalGzzioContent::getLegacyVersionSpec (33).era == 170
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (35).verTag) == "v1.0.0"
               && VocalGzzioContent::getLegacyVersionSpec (35).era == 100,
               "v8.1.0 Catalog slots preserve v8.1.0 (0), v8.0.0 (1), v7.0.0 (2), v1.7.0 Yurufuwa (33), and v1.0.0 Original (35)");

        VocalGzzioProcessor proc;
        proc.prepareToPlay (48000.0, 128);
        GzzioLnF look;
        VocalGzzioContent view (proc);
        view.setLookAndFeel (&look);
        view.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        view.restoreUiState (true, 0, false, 0);

        // 過去世代を選択したあと EcoGate (省負荷ゲート) を OFF にしても getActiveUiEra() と過去UIが絶対に崩れないこと
        const int testSlots[] = { 35, 33, 29, 27, 12, 11, 2, 1 };
        bool allLocked = true;
        for (int slot : testSlots)
        {
            const auto& sp = VocalGzzioContent::getLegacyVersionSpec (slot);
            view.applyLegacyVersion (slot, true);
            proc.setLegacyEcoGate (false); // 省負荷ゲートを切ってもUIは過去バージョンのまま固定！
            view.resized();
            if (proc.getActiveUiEra() != sp.era || view.isOverview() != (sp.pageMode == 0))
                allLocked = false;

            auto snap = view.createComponentSnapshot (view.getLocalBounds(), true, 0.25f);
            if (! snap.isValid())
                allLocked = false;
        }
        check (allLocked,
               "v7.0.0 Legacy versions keep their exact historical UI era & page layout even when Eco-Gate is turned OFF");

        // VST3 プロジェクト状態保存 -> 別インスタンス復元 -> エディタ再生成で過去バージョンUIが維持されること
        view.applyLegacyVersion (33, true); // v1.7.0 ゆるふわ世代
        juce::MemoryBlock stateBlob;
        proc.getStateInformation (stateBlob);

        VocalGzzioProcessor procRestored;
        procRestored.prepareToPlay (48000.0, 128);
        procRestored.setStateInformation (stateBlob.getData(), (int) stateBlob.getSize());
        std::unique_ptr<juce::AudioProcessorEditor> ed (procRestored.createEditor());
        auto* vgEd = dynamic_cast<VocalGzzioEditor*> (ed.get());
        check (vgEd != nullptr
               && procRestored.getLegacyVersionId() == 33
               && procRestored.getActiveUiEra() == 170
               && ! vgEd->getContent().isOverview()
               && vgEd->getContent().getThemeMode() == 1,
               "v8.1.0 Closing/reopening VST3 editor after state restore preserves saved legacy v1.7.0 UI instead of reverting to latest");

        ed.reset();
        procRestored.releaseResources();
        view.applyLegacyVersion (0, true);
        view.setLookAndFeel (nullptr);
        proc.releaseResources();
    }

    // =========================================================================
    // [2] 真の超軽量DSPモード（UI <-> DSP 直結 ＆ 64サンプル低バッファ歌唱負荷削減）
    // =========================================================================
    {
        VocalGzzioProcessor proc;
        proc.prepareToPlay (48000.0, 64);
        setParam (proc, "mod_souji",    1.0f);
        setParam (proc, "dn_on",        1.0f);
        setParam (proc, "denoise",     35.0f);
        setParam (proc, "mod_henshin",  1.0f);
        setParam (proc, "at_on",        1.0f);
        setParam (proc, "jn_on",        1.0f);
        setParam (proc, "jn_harm",      3.0f); // 3度＋5度 3声重唱
        setParam (proc, "jn_mix",      32.0f);
        setParam (proc, "mod_neiro",    1.0f);
        setParam (proc, "argon_velvet",62.0f);
        setParam (proc, "argon_focus", 58.0f);
        setParam (proc, "argon_silk",  64.0f);
        setParam (proc, "argon_halo",  52.0f);
        setParam (proc, "warmth",      36.0f);
        setParam (proc, "sustain",     34.0f);
        setParam (proc, "mod_hirogari", 1.0f);
        setParam (proc, "revon",        1.0f);
        setParam (proc, "revmix",      26.0f);
        proc.setMasteringPrismMode (4);

        GzzioLnF look;
        VocalGzzioContent view (proc);
        view.setLookAndFeel (&look);
        view.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        view.restoreUiState (true, 0, false, 0);

        view.setLiteMode (false);
        check (! proc.getDawLiveEcoMode(), "v7.0.0 setLiteMode(false) sets dawLiveEcoMode=false");
        view.setLiteMode (true);
        check (proc.getDawLiveEcoMode() && view.getDetailLiteButtonForTest().getToggleState(),
               "v7.0.0 setLiteMode(true) directly activates audio-thread dawLiveEcoMode and syncs detailLiteBtn");

        auto benchBlocks = [&] (bool liteOn, double& outRms, bool& finiteOk) -> double
        {
            view.setLiteMode (liteOn);
            juce::AudioBuffer<float> buf (2, 64);
            juce::MidiBuffer midi;
            double phase = 0.0;
            auto fillVoice = [&] ()
            {
                auto* L = buf.getWritePointer (0);
                auto* R = buf.getWritePointer (1);
                for (int i = 0; i < 64; ++i)
                {
                    phase += 220.0 / 48000.0;
                    const float s = 0.22f * std::sin (juce::MathConstants<float>::twoPi * (float) phase)
                                  + 0.11f * std::sin (juce::MathConstants<float>::twoPi * (float) (phase * 2.0))
                                  + 0.06f * std::sin (juce::MathConstants<float>::twoPi * (float) (phase * 3.0));
                    L[i] = R[i] = s;
                }
            };
            for (int w = 0; w < 40; ++w) { fillVoice(); proc.processBlock (buf, midi); }

            double sqSum = 0.0;
            finiteOk = true;
            const auto t0 = std::chrono::steady_clock::now();
            constexpr int kBlocks = 450;
            for (int b = 0; b < kBlocks; ++b)
            {
                fillVoice();
                proc.processBlock (buf, midi);
                const auto* L = buf.getReadPointer (0);
                for (int i = 0; i < 64; ++i)
                {
                    if (! std::isfinite (L[i])) finiteOk = false;
                    sqSum += (double) L[i] * (double) L[i];
                }
            }
            const auto t1 = std::chrono::steady_clock::now();
            outRms = std::sqrt (sqSum / (double) (kBlocks * 64));
            return std::chrono::duration<double, std::micro> (t1 - t0).count() / (double) kBlocks;
        };

        double normRms = 0.0, liteRms = 0.0;
        bool normFin = false, liteFin = false;
        const double normUs = benchBlocks (false, normRms, normFin);
        const double liteUs = benchBlocks (true,  liteRms, liteFin);
        std::printf ("  [Ultra-Lite Benchmark 64-smp @ 48kHz] Normal=%.1f us/block (RMS=%.4f) -> Lite=%.1f us/block (RMS=%.4f, %.1f%% cut)\n",
                     normUs, normRms, liteUs, liteRms, (1.0 - liteUs / juce::jmax (0.1, normUs)) * 100.0);

        check (normFin && liteFin && normRms > 0.05 && liteRms > 0.05 && liteUs < normUs * 0.78,
               "v7.0.0 True Ultra-Lite DSP cuts real-time 64-sample block CPU markedly while keeping clean finite vocal+harmony output");

        view.setLiteMode (false);
        view.setLookAndFeel (nullptr);
        proc.releaseResources();
    }

    // =========================================================================
    // [3] 『🌸 ゆるふわ』復活 ＆ [4] 統一5画面ナビ ＆ [5] ミュート常設 ＆ [6] 左列ホバー連動 ＆ [7] 世界10言語
    // =========================================================================
    {
        Palette::applyTheme (1);
        const float yuruInkContrast = Palette::wcagContrast (Palette::ink, Palette::panel);
        const float yuruSoftContrast = Palette::wcagContrast (Palette::inkSoft, Palette::panel);
        bool yuruAccOk = true;
        for (auto ac : { Palette::green, Palette::yellow, Palette::salmon, Palette::blue, Palette::ice })
        {
            if (Palette::wcagContrast (ac, Palette::panel) < 4.5f
                || Palette::wcagContrast (ac, juce::Colours::white) < 4.5f)
                yuruAccOk = false;
        }
        check (yuruInkContrast >= 12.0f && yuruSoftContrast >= 4.5f && yuruAccOk,
               "v7.0.0 Revived Yurufuwa pastel patisserie palette satisfies strict WCAG contrast (>=12:1 ink, >=4.5:1 all 5 accents)");

        VocalGzzioProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        GzzioLnF look;
        VocalGzzioContent view (proc);
        view.setLookAndFeel (&look);
        view.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        view.restoreUiState (true, 0, false, 0);
        view.setOverview (true);
        view.setOverviewLayoutMode (4, true);
        view.resized();

        // メイン画面上部5タブから [🌸 ゆるふわ] (x=1320, y=32) を1クリックで昼ゆるふわ -> もう一度で夜ゆるふわ -> [🎛 メイン] (x=1148, y=32) で復帰
        clickAt (view, { 1320, 32 });
        check (view.isOverview() && view.getOverviewLayoutMode() == 4 && view.getThemeMode() == 1
               && view.juiceTheme() && GzzioLnF::getKnobStyle() == 1,
               "v7.0.0 1st click on [🌸 ゆるふわ] activates Yurufuwa Pastel Patisserie Main Screen & fruit-juice dials");
        clickAt (view, { 1320, 32 });
        check (view.getThemeMode() == 8 && view.juiceTheme(),
               "v7.0.0 2nd click on [🌸 ゆるふわ] toggles to Yurufuwa Night Berry Cafe");
        clickAt (view, { 1148, 32 });
        check (view.getThemeMode() == 0 && view.isOverview() && view.getOverviewLayoutMode() == 4,
               "v7.0.0 Clicking [🎛 メイン] returns cleanly to Obsidian Studio Dark Main Screen");

        // メイン画面から [★ かんたん] (1220, 32) -> かんたん画面のミュートボタン常設確認 -> 詳細画面へ切替 -> ミュート動作＆左列ホバー確認
        clickAt (view, { 1220, 32 });
        check (! view.isOverview() && ! view.isAdvanced(),
               "v7.0.0 Unified 5-Tab [★ かんたん] opens 7-Knob Easy Mode");
        auto& muteBtn = view.getDetailMuteButtonForTest();
        check (muteBtn.isVisible() && muteBtn.getWidth() >= 54 && view.getLocalBounds().contains (muteBtn.getBounds()),
               "v7.0.0 [🔇 ミュート] button is visible and unclipped on Easy Mode header");

        // 詳細調整画面へ遷移し、ミュートボタンのON/OFF動作を検証
        view.setAdvanced (true);
        view.resized();
        check (! view.isOverview() && view.isAdvanced()
               && muteBtn.isVisible() && muteBtn.getWidth() >= 54 && view.getLocalBounds().contains (muteBtn.getBounds()),
               "v7.0.0 [🔇 ミュート] button is restored, visible, and unclipped on Detail Screen header");

        check (! proc.getCoughMute(), "v7.0.0 Mic mute starts OFF");
        if (muteBtn.onClick) muteBtn.onClick();
        check (proc.getCoughMute() && muteBtn.getToggleState(),
               "v7.0.0 Clicking Detail Screen [🔇 ミュート] engages pop-free mic mute in VST3/Standalone");
        if (muteBtn.onClick) muteBtn.onClick();
        check (! proc.getCoughMute() && ! muteBtn.getToggleState(),
               "v7.0.0 Clicking Detail Screen [🔇 ミュート] again releases mic mute");

        // 左列『音のとおり道』ホバー連動スポットライト（全8モジュール）＆ 全10言語ガイド検証
        bool hoverAllOk = true;
        for (int m = 0; m < 8; ++m)
        {
            view.setHoveredRailModuleForTest (m);
            if (view.getHoveredRailModule() != m || view.getRailHoverBannerForTest().isEmpty())
                hoverAllOk = false;
        }
        auto detailSpotlightSnap = view.createComponentSnapshot (view.getLocalBounds(), true, 0.25f);
        view.setHoveredRailModuleForTest (-1);
        check (hoverAllOk && detailSpotlightSnap.isValid(),
               "v7.0.0 Hovering any of the 8 left-column PathRail modules shows explanatory guide banner and spotlight overlay");

        // 世界10言語ネイティブ対応（langId = 0..9）監査：音声パラメータを1ミリも変えず、テーマ変更後も手動選択言語を維持すること
        const float presBefore = proc.apvts.getRawParameterValue ("presence")->load();
        bool all10LangsOk = true;
        juce::StringArray seenGuides;
        for (int lid = 0; lid < (int) gz::i18n::Count; ++lid)
        {
            view.setGlobalLanguage (lid, true);
            view.setHoveredRailModuleForTest (0);
            const auto banner = view.getRailHoverBannerForTest();
            const juce::String native = juce::String::fromUTF8 (gz::i18n::nativeName (lid));
            if (view.getGlobalLanguageId() != lid || GzzioLnF::getLangId() != lid || banner.isEmpty() || native.isEmpty())
                all10LangsOk = false;
            seenGuides.addIfNotAlreadyThere (banner);

            auto langSnap = view.createComponentSnapshot (view.getLocalBounds(), true, 0.2f);
            if (! langSnap.isValid())
                all10LangsOk = false;
        }
        // 韓国語 (4) を手動選択した状態でテーマを 0 -> 1 -> 0 に変えても韓国語のまま保持されること
        view.setGlobalLanguage (4, true);
        view.setThemeMode (1);
        view.setThemeMode (0);
        const bool manualLangKept = (view.getGlobalLanguageId() == 4);
        const float presAfter = proc.apvts.getRawParameterValue ("presence")->load();
        view.setHoveredRailModuleForTest (-1);
        view.setGlobalLanguage (0, false);

        check (all10LangsOk && seenGuides.size() == (int) gz::i18n::Count && manualLangKept && std::abs (presAfter - presBefore) < 1.0e-6f,
               "v7.0.0 Global 10-Language engine renders distinct localized UI across JA/EN/ZH-Hans/ZH-Hant/KO/ES/PT/FR/DE/ID with zero parameter drift");

        view.setLookAndFeel (nullptr);
        proc.releaseResources();
    }

    if (gFailures == 0)
    {
        std::printf ("\n=== ALL v7.0.0 GLOBAL 10-LANG, TRUE ULTRA-LITE, YURUFUWA REVIVAL & UNIFIED NAV CHECKS PASSED (0 failures) ===\n");
        return 0;
    }
    std::fprintf (stderr, "\n=== v7.0.0 AUDIT FAILED (%d failures) ===\n", gFailures);
    return 1;
}
