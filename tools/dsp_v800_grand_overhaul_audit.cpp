#include "TestPaths.h"
// VocalGzzio v8.0.0 全画面オーバーホール総合監査テスト:
//   [1] バージョン 8.0.0・歴代全35世代タイムマシン・既定ライブ表現スロット=空間リバーブ(2)（初期ワウ廃止）監査
//   [2] 無音時の偽スペクトラム・偽L/R出力メーター完全撤廃（完全実測計器：無音時 0 点灯 vs 発声時アクティブ点灯）のピクセル実証
//   [3] 『🎚 14ノブ』画面を含む全5画面（🎛メイン / ★かんたん / 🌸ゆるふわ / 🎚14ノブ / 🔧詳細調整）の統一5画面ナビ相互往復監査
//   [4] 『★ かんたん』画面 1クリック6大ボーカルシーン直通デッキ（歌枠・弾き語り・SYNCROOM・歌ってみた・特別BN・雑談）動作監査
//   [5] 『🌸 ゆるふわ』昼画面の黒塗りHUD一掃（100%パステル調和）＆コンボ省略記号「…」撤廃監査
//   [6] 歌唱中の Dirty-Rect 差分再描画 ＋ クリップ領域カリングによる UI 描画 CPU 負荷削減ベンチマーク

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/VividHeroDeck.h"
#include "../Source/GlobalI18n.h"

#include <chrono>
#include <cmath>
#include <cstdio>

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

void clickAt (juce::Component& comp, juce::Point<int> pt)
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    juce::MouseEvent down (src, pt.toFloat(), juce::ModifierKeys::leftButtonModifier,
                           1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &comp, &comp, now, pt.toFloat(), now, 1, false);
    comp.mouseDown (down);
    comp.mouseUp (down);
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInit;
    std::printf ("=== VocalGzzio v8.0.0 Grand Studio Overhaul Comprehensive Audit ===\n");

    // =========================================================================
    // [1] バージョン 8.0.0・全35世代タイムマシン・初期ワウ廃止（既定＝空間リバーブ slot 2）監査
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
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (35).verTag) == "v1.0.0"
               && VocalGzzioContent::getLegacyVersionSpec (35).era == 100,
               "v8.1.0 Catalog slots preserve v8.1.0 (0), v8.0.0 (1), v7.0.0 (2), and v1.0.0 (35)");

        VocalGzzioProcessor proc;
        check (proc.getPadTargetSlot() == 2 && proc.getPadWahAmount() == 0.0f,
               "v8.0.0 Boot default live FX slot is Space Reverb (slot 2) instead of Vocal Wah (slot 1), with 0% wah");
    }

    // =========================================================================
    // [2] 完全実測計器（Honest Real-Time Metering）ピクセル実証監査
    // =========================================================================
    {
        // (A) 右端 L/R 34段マスタリング出力LEDメーター：フェーダー100%(volNorm=0.625)でも無音時(liveLevel=0)は点灯LED 0個！
        juce::Image silentMeter (juce::Image::ARGB, 320, 460, true);
        juce::Image activeMeter (juce::Image::ARGB, 320, 460, true);
        const juce::Rectangle<float> mRect (10.0f, 10.0f, 134.0f, 430.0f);
        const juce::Rectangle<float> fRect (154.0f, 10.0f, 142.0f, 430.0f);
        {
            juce::Graphics gs (silentMeter);
            gs.fillAll (juce::Colour (0xff0a0d14));
            vg_vivid::drawMasteringOutputStrip (gs, mRect, fRect, 0.625f, 0.0f, 0, 0);
        }
        {
            juce::Graphics ga (activeMeter);
            ga.fillAll (juce::Colour (0xff0a0d14));
            vg_vivid::drawMasteringOutputStrip (ga, mRect, fRect, 0.625f, 0.78f, 0, 0);
        }

        int silentBrightLeds = 0, activeBrightLeds = 0;
        for (int y = 40; y < 395; y += 4)
        {
            for (int x : { 64, 108 }) // L & R LED カラム中心
            {
                const auto cs = silentMeter.getPixelAt (x, y);
                const auto ca = activeMeter.getPixelAt (x, y);
                if (cs.getSaturation() > 0.45f && cs.getBrightness() > 0.45f) ++silentBrightLeds;
                if (ca.getSaturation() > 0.45f && ca.getBrightness() > 0.45f) ++activeBrightLeds;
            }
        }
        std::printf ("  [Meter Audit] L/R LED bright samples: silent=%d, active=%d\n", silentBrightLeds, activeBrightLeds);
        check (silentBrightLeds == 0 && activeBrightLeds >= 20,
               "v8.0.0 Mastering L/R 34-LED meter stays 100% unlit in silence even at 100% fader, and lights up under real audio");

        // (B) 歌声ライブ音響ステージ：無音時(liveIn=0, liveOut=0)と発声時(liveIn=0.75, liveOut=0.80)でスペクトラム柱が実測応答すること
        juce::Image silentStage (juce::Image::ARGB, 1200, 230, true);
        juce::Image activeStage (juce::Image::ARGB, 1200, 230, true);
        std::array<juce::Point<float>, 4> nodes {};
        vg_vivid::AcousticStageParams sp;
        sp.liveIn01   = 0.0f;
        sp.liveOut01  = 0.0f;
        sp.lufsShort  = -70.0f;
        sp.truePeakDb = -70.0f;
        sp.spaceNorm  = 0.0f;
        const juce::Font fBold (juce::FontOptions (12.8f, juce::Font::bold));
        const juce::Font fSmall (juce::FontOptions (12.0f, juce::Font::bold));
        {
            juce::Graphics gs (silentStage);
            vg_vivid::drawVocalAcousticStage (gs, { 0.0f, 0.0f, 1196.0f, 224.0f }, sp, nodes, -1, fBold, fSmall);
        }
        sp.liveIn01   = 0.78f;
        sp.liveOut01  = 0.82f;
        sp.detectedHz = 220.0f;
        sp.lufsShort  = -14.2f;
        sp.truePeakDb = -1.4f;
        {
            juce::Graphics ga (activeStage);
            vg_vivid::drawVocalAcousticStage (ga, { 0.0f, 0.0f, 1196.0f, 224.0f }, sp, nodes, -1, fBold, fSmall);
        }

        int diffPixels = 0;
        for (int y = 60; y < 195; y += 3)
        {
            for (int x = 60; x < 1140; x += 8)
            {
                if (silentStage.getPixelAt (x, y) != activeStage.getPixelAt (x, y))
                    ++diffPixels;
            }
        }
        check (diffPixels > 400,
               "v8.0.0 Acoustic Stage 52-band spectrum responds strictly to live audio instead of static fake energy floor");
    }

    // =========================================================================
    // [3] 全5画面（🎚14ノブ含む）統一5画面ナビ相互往復 ＆ コンボ省略「…」ゼロ監査
    // =========================================================================
    {
        VocalGzzioProcessor proc;
        proc.prepareToPlay (48000.0, 128);
        GzzioLnF look;
        VocalGzzioContent view (proc);
        view.setLookAndFeel (&look);
        view.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        view.restoreUiState (true, 0, false, 0);
        view.setOverview (true);
        view.setOverviewLayoutMode (4, true);
        view.resized();

        // コンボプレースホルダに省略「…」が含まれていないこと
        const auto lang = view.getLanguage();
        check (! lang->voice_placeholder().contains ("...") && ! lang->voice_placeholder().contains (juce::String::fromUTF8 ("…"))
               && ! lang->mic_placeholder().contains ("...") && ! lang->mic_placeholder().contains (juce::String::fromUTF8 ("…"))
               && ! lang->eqpreset_placeholder().contains ("...") && ! lang->eqpreset_placeholder().contains (juce::String::fromUTF8 ("…")),
               "v8.0.0 Preset dropdown placeholders are clean and free of hardcoded '...' / '…' truncation");

        // メイン (layout 4) -> 14ノブ (x=1410, y=32) へ遷移
        clickAt (view, { 1410, 32 });
        check (view.isOverview() && view.getOverviewLayoutMode() == 0,
               "v8.0.0 Main Screen [🎚 14ノブ] tab opens 14-Knob Overview cleanly");

        // 14ノブ画面右上に統一5画面ナビが生成されていること
        const auto tabMainFrom14 = view.getOvNavTabRectForTest (0);
        const auto tabEasyFrom14 = view.getOvNavTabRectForTest (1);
        const auto tabYuruFrom14 = view.getOvNavTabRectForTest (2);
        check (! tabMainFrom14.isEmpty() && ! tabEasyFrom14.isEmpty() && ! tabYuruFrom14.isEmpty(),
               "v8.0.0 14-Knob Screen exposes Unified 5-Screen Navigation tabs in top-right header");

        // 14ノブ画面から 1クリックで [★ かんたん] へ直通！
        clickAt (view, tabEasyFrom14.getCentre());
        check (! view.isOverview() && ! view.isAdvanced(),
               "v8.0.0 Clicking [★ かんたん] directly on 14-Knob Screen switches to Easy Mode");

        // =========================================================================
        // [4] 『★ かんたん』画面 1クリック6大ボーカルシーン直通デッキ動作監査
        // =========================================================================
        bool allCardsValid = true;
        for (int si = 0; si < 6; ++si)
        {
            const auto r = view.getEasySceneCardRectForTest (si);
            if (r.getWidth() < 180 || r.getHeight() < 56 || ! view.getLocalBounds().contains (r))
                allCardsValid = false;
            for (int sj = si + 1; sj < 6; ++sj)
                if (r.intersects (view.getEasySceneCardRectForTest (sj)))
                    allCardsValid = false;
        }
        check (allCardsValid,
               "v8.0.0 Easy Mode exposes 6 large, non-overlapping 1-Click Vocal Scene Cards inside voiceStageArea");

        // カード2 (⚡ SYNCROOM合奏) クリック -> SYNCROOM 0.0ms モード即時ON
        clickAt (view, view.getEasySceneCardRectForTest (2).getCentre());
        check (view.getActiveEasySceneForTest() == 2 && proc.getSyncroomLiveMode(),
               "v8.0.0 Easy Mode Scene Card [⚡ SYNCROOM合奏] activates 0.0ms SYNCROOM Live Mode in 1 click");

        // カード4 (❄️ 特別バラードBN) クリック -> 特別版 BNモード即時ON
        clickAt (view, view.getEasySceneCardRectForTest (4).getCentre());
        check (view.getActiveEasySceneForTest() == 4 && proc.getBnSpecialMode(),
               "v8.0.0 Easy Mode Scene Card [❄️ 特別バラードBN] activates Special BN Winter Climax Mode in 1 click");

        // カード0 (🎤 歌枠・カラオケ) クリック -> MIX 04 メロウ歌枠へ切替
        clickAt (view, view.getEasySceneCardRectForTest (0).getCentre());
        check (view.getActiveEasySceneForTest() == 0 && view.getActiveRefMixIndex() == 3,
               "v8.0.0 Easy Mode Scene Card [🎤 歌枠・カラオケ] applies Mellow Stream MIX 04 in 1 click");

        // 再び14ノブへ戻り -> 14ノブから [🌸 ゆるふわ] -> 14ノブから [🎛 メイン] へ復帰確認
        view.setOverview (true);
        view.setOverviewLayoutMode (0, true);
        view.resized();
        clickAt (view, view.getOvNavTabRectForTest (2).getCentre());
        check (view.isOverview() && view.getOverviewLayoutMode() == 4 && (view.getThemeMode() == 1 || view.getThemeMode() == 8),
               "v8.0.0 Clicking [🌸 ゆるふわ] on 14-Knob Screen switches directly to Yurufuwa Pastel Main Screen");

        // =========================================================================
        // [5] 『🌸 ゆるふわ』昼画面の黒塗りHUD一掃（100%パステル調和）ピクセル監査
        // =========================================================================
        view.setThemeMode (1);
        view.setOverviewLayoutMode (4, true);
        view.resized();
        juce::Image yuruImg (juce::Image::ARGB, view.getWidth(), view.getHeight(), true);
        {
            juce::Graphics gy (yuruImg);
            view.paintEntireComponent (gy, true);
        }
        // AcousticStage 上部 HUD バー背景サンプル (x=780, y=138: ピルとチップの間のHUD地色)
        const auto hudBgPx = yuruImg.getPixelAt (780, 138);
        check (hudBgPx.getPerceivedBrightness() > 0.78f,
               "v8.0.0 Yurufuwa Day Acoustic Stage HUD bar uses warm strawberry-milk glass (zero pitch-black boxes)");

        // =========================================================================
        // [6] 歌唱時 Dirty-Rect 差分再描画 ＋ クリップ領域カリング CPU ベンチマーク
        // =========================================================================
        view.setThemeMode (0);
        view.setOverviewLayoutMode (4, true);
        view.resized();
        juce::Image benchCanvas (juce::Image::ARGB, view.getWidth(), view.getHeight(), true);
        {
            juce::Graphics gWarm (benchCanvas);
            view.paintEntireComponent (gWarm, true); // バックドロップキャッシュ生成ウォームアップ
        }

        constexpr int kFrames = 20;
        juce::RectangleList<int> dirtyRegion;
        dirtyRegion.addWithoutMerging ({ 1265, 64,  303, 64  }); // vividWaveCapsuleRect
        dirtyRegion.addWithoutMerging ({ 14,   140, 1196, 248 }); // vividAcousticStageRect
        dirtyRegion.addWithoutMerging ({ 1224, 170, 146, 438 }); // vividWedgeRect (L/R LED section only, fader culled)

        double bestFullMs = 1.0e9, bestScopedMs = 1.0e9;
        for (int trial = 0; trial < 3; ++trial)
        {
            const auto tFull0 = std::chrono::high_resolution_clock::now();
            for (int f = 0; f < kFrames; ++f)
            {
                juce::Graphics gf (benchCanvas);
                view.paintEntireComponent (gf, true);
            }
            const auto tFull1 = std::chrono::high_resolution_clock::now();
            bestFullMs = juce::jmin (bestFullMs, std::chrono::duration<double, std::milli> (tFull1 - tFull0).count() / kFrames);

            // JUCE ComponentPeer (WM_PAINT / NSView) と同じ単一 RectangleList 合体パスで実測
            const auto tScoped0 = std::chrono::high_resolution_clock::now();
            for (int f = 0; f < kFrames; ++f)
            {
                juce::Graphics gs (benchCanvas);
                gs.reduceClipRegion (dirtyRegion);
                view.paintEntireComponent (gs, true);
            }
            const auto tScoped1 = std::chrono::high_resolution_clock::now();
            bestScopedMs = juce::jmin (bestScopedMs, std::chrono::duration<double, std::milli> (tScoped1 - tScoped0).count() / kFrames);
        }

        std::printf ("  [UI Singing Paint Benchmark] Full 1582x892 frame = %.3f ms | Dirty-Rect Scoped 3-meter frame = %.3f ms (%.2fx speedup)\n",
                     bestFullMs, bestScopedMs, bestFullMs / juce::jmax (0.001, bestScopedMs));
        check (bestScopedMs < bestFullMs * 0.88,
               "v8.0.0 Dirty-Rect Scoped Singing Paint + Clip Culling cuts singing UI paint CPU time significantly");

        view.setLookAndFeel (nullptr);
        proc.releaseResources();
    }

    if (gFailures == 0)
    {
        std::printf ("\n=== ALL v8.0.0 GRAND STUDIO OVERHAUL AUDITS PASSED (0 FAILURES) ===\n");
        return 0;
    }
    std::fprintf (stderr, "\n=== v8.0.0 AUDIT FAILED (%d failure(s)) ===\n", gFailures);
    return 1;
}
