#include "PluginEditor.h"
#include "VividHeroDeck.h"
#include "PresetDefs.h"
#include "Tooltips.h"
#include "HorologyTactileUi.h"
#include "HorologyInteractiveDeck.h"
#include "HorologyCelestialVisualizerSuite.h"
#include "HorologyGrandComplicationHud.h"
#include "HorologyBiophilicAndHeartCoherenceUi.h"
#include "HorologyKintsugiAndWabiSabiArtisanRenderer.h"
#include "HorologyChronometerEscapementAndAcousticPendulumUi.h"

namespace
{
std::vector<const char*> overviewModules (int section)
{
    if (section == 0) return { "mod_souji", "mod_totonoe" };
    if (section == 1) return { "mod_soroe", "mod_sagyo", "mod_neiro" };
    return { "mod_hirogari" };
}

// ★ Red Dot & Interactive Soundscape 仕様: クリック・ドラッグ・歌声に呼応して広がる「水紋・流星・蛍火・紅葉＆初雪」波紋エンジン
struct InteractiveRipple
{
    float x { 0.0f }, y { 0.0f };
    juce::uint32 birthMs { 0 };
    int seed { 0 };
    bool active { false };
};
InteractiveRipple g_ripples[16];
int g_rippleWriteIdx = 0;
int g_vistaMood      = 0; // 0=Harmony, 1=Prism, 2=Deep Resonance

void spawnInteractiveRipple (float x, float y, int seedOffset = 0) noexcept
{
    const juce::uint32 now = juce::Time::getMillisecondCounter();
    // ドラッグ中の連続発火を適度な間隔(45ms)に間引いて美しい多重波紋を作る
    const int prevIdx = (g_rippleWriteIdx + 15) % 16;
    if (g_ripples[prevIdx].active && (now - g_ripples[prevIdx].birthMs) < 45
        && std::hypot (x - g_ripples[prevIdx].x, y - g_ripples[prevIdx].y) < 18.0f)
        return;

    auto& rp = g_ripples[g_rippleWriteIdx];
    rp.x       = x;
    rp.y       = y;
    rp.birthMs = now;
    rp.seed    = g_rippleWriteIdx * 37 + seedOffset + (int) (now & 0xff);
    rp.active  = true;
    g_rippleWriteIdx = (g_rippleWriteIdx + 1) % 16;
}
}

void VocalGzzioContent::setOverviewLayoutMode (int mode, bool manual)
{
    overviewLayoutMode   = juce::jlimit (0, 4, mode);
    overviewLayoutManual = manual;
    if (manual && onUiStateChange)
        onUiStateChange ("ui_arch", overviewLayoutMode);
    if (isOverview())
    {
        updateOverviewVisibility();
        resizedOverview();
        repaint();
    }
}

void VocalGzzioContent::setLiteMode (bool on)
{
    liteMode = on;
    processor.setDawLiveEcoMode (on);
    lastObservedEco = on;
    eqGraph.setLiteMode (liteMode);
    tuner.setLiteMode (liteMode);
    // v8.3.0: 軽量化モードでも入出力バー・チューナーを滑らかに描画するため 30Hz (通常45Hz) を維持（重FFTや全画面演出のみ省負荷化）
    startTimerHz (liteMode ? 30 : 45);
    applyThemeToKnobs();
    detailLiteBtn.setToggleState (liteMode, juce::dontSendNotification);
    detailLiteBtn.setButtonText (liteMode ? language->T ("⚡軽量:ON", "⚡LITE:ON") : language->T ("⚡軽量", "⚡LITE"));
    overviewBackdropKey.w = 0;
    if (onUiStateChange) onUiStateChange ("ui_lite", liteMode ? 1 : 0);
    overviewHint = liteMode
        ? language->T ("【⚡ 超軽量モード 入】画面アニメーション・FFT表示と高負荷な補助DSP（2048点ハモリFFT・多重倍音マスタリング等）を最軽量化し、REAPER等の録音・配信時の音途切れを防ぎます。",
                       "[ULTRA-LITE MODE ON] Minimizes both UI animations/FFT and heavy secondary DSP stages to eliminate crackles during low-buffer DAW monitoring and streaming.")
        : language->T ("【⚡ 超軽量モード 切】通常のフルスタジオ品質DSPとリアルタイムスペクトラム描画を再開しました。",
                       "[ULTRA-LITE MODE OFF] Restored full studio DSP stages and real-time spectrum rendering.");
    repaint();
}

void VocalGzzioContent::setAccessMode (int m)
{
    accessMode = juce::jlimit (0, 3, m);
    GzzioLnF::setAccessMode (accessMode);
    Palette::applyTheme (themeMode);
    if (accessMode > 0)
        Palette::applyAccessOverride (accessMode);

    if (auto* g = dynamic_cast<GzzioLnF*> (&getLookAndFeel()))
        g->refreshPaletteColours();
    sendLookAndFeelChange();

    // ◉ くっきり大文字スタイル(1)ではフォント倍率を自動で大きく見やすく引き上げる
    if (accessMode == 1)
    {
        fontScale = 1.92f;
        if (auto* g = dynamic_cast<GzzioLnF*> (&getLookAndFeel()))
            g->setFontScale (fontScale);
    }
    else if (accessMode == 2 || accessMode == 3)
    {
        fontScale = 1.65f;
        if (auto* g = dynamic_cast<GzzioLnF*> (&getLookAndFeel()))
            g->setFontScale (fontScale);
    }

    applyThemeToKnobs();
    eqGraph.resized();
    pathRail.refreshColours();
    refreshOverviewText();
    if (isOverview())
    {
        updateOverviewVisibility();
        resizedOverview();
    }
    else
    {
        resized();
    }

    const char* hintsJa[4] = {
        "【標準デザイン】通常のテーマ配色・アニメーション・全コントロールを表示します。",
        "【◉ 老眼配慮・くっきり特大文字モード】背景透けゼロの超高コントラスト(WCAG AAA 12:1以上)・極太ポインター・特大文字で、小さな文字や目盛りをくっきり読みやすくします。",
        "【★ かんたん3ステップ・ガイドモード】「STEP 1 浄化 ➔ STEP 2 声の抜け・声色 ➔ STEP 3 響き・音量」の順路バッジを表示し、初めてでも迷わず操作できます。",
        "【● 色弱配慮・CUDユニバーサル配色＆形状記号モード】赤緑色覚特性でも絶対に見分けやすい Okabe-Ito CUD配色（空色・高輝度イエロー・アンバー）と形状・文字二重表示（●ON / ○OFF）に切り替えます。"
    };
    const char* hintsEn[4] = {
        "[STANDARD] Full theme visuals and controls.",
        "[PRESBYOPIA HIGH-CONTRAST & EXTRA-LARGE TEXT] WCAG AAA 12:1 contrast, bold pointers, enlarged typography, and crisp borders.",
        "[EASY 3-STEP QUICK GUIDE] Clear STEP 1 -> STEP 2 -> STEP 3 badges for effortless setup.",
        "[COLOR-BLIND CUD & SHAPE DUAL-CODING] Scientifically distinguishable Okabe-Ito CUD palette plus explicit ●ON / ○OFF shape indicators."
    };
    overviewBackdropKey.w = 0;
    overviewHint = language->T (hintsJa[accessMode], hintsEn[accessMode]);
    if (isOverview() && overviewLayoutMode == 4)
        showVividToast (overviewHint, accessMode == 3 ? juce::Colour (0xff56b4e9) : juce::Colour (0xfffbbf24));
    repaint();
}

void VocalGzzioContent::syncArgonOrbFromParams() noexcept
{
    const float v = processor.apvts.getRawParameterValue ("argon_velvet")->load();
    const float s = processor.apvts.getRawParameterValue ("argon_silk")->load();
    const float h = processor.apvts.getRawParameterValue ("argon_halo")->load();
    if (v > 0.5f || s > 0.5f || h > 0.5f)
    {
        argonOrbX = juce::jlimit (0.08f, 0.92f, 0.50f + (s - v) * 0.0055f);
        argonOrbY = juce::jlimit (0.08f, 0.92f, h / 92.0f);
    }
    else
    {
        const float pres = processor.apvts.getRawParameterValue ("presence")->load();
        const float drv  = processor.apvts.getRawParameterValue ("drive")->load();
        const float rev  = processor.apvts.getRawParameterValue ("revmix")->load();
        argonOrbX = juce::jlimit (0.12f, 0.88f, 0.50f + pres * 0.06f - drv * 0.005f);
        argonOrbY = juce::jlimit (0.12f, 0.88f, 0.16f + rev * 0.022f);
    }
}

void VocalGzzioContent::beginArgonGestures (int dragTarget)
{
    if (argonGestureActive)
        endArgonGestures();

    static const char* const kIds[4] = { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" };
    if (dragTarget == 0)
    {
        for (const char* id : kIds)
            if (auto* p = processor.apvts.getParameter (id))
                p->beginChangeGesture();
        argonGestureActive = true;
    }
    else if (dragTarget >= 1 && dragTarget <= 4)
    {
        if (auto* p = processor.apvts.getParameter (kIds[dragTarget - 1]))
            p->beginChangeGesture();
        argonGestureActive = true;
    }
}

void VocalGzzioContent::endArgonGestures()
{
    if (! argonGestureActive)
        return;

    static const char* const kIds[4] = { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" };
    if (argonDragging == 0)
    {
        for (const char* id : kIds)
            if (auto* p = processor.apvts.getParameter (id))
                p->endChangeGesture();
    }
    else if (argonDragging >= 1 && argonDragging <= 4)
    {
        if (auto* p = processor.apvts.getParameter (kIds[argonDragging - 1]))
            p->endChangeGesture();
    }
    argonGestureActive = false;
}

void VocalGzzioContent::repaintArgonControls (bool includeHelp, bool includeVistas)
{
    if (! lastLoupeRect.isEmpty())
        repaint (lastLoupeRect);

    if (! argonPadRect.isEmpty())
    {
        repaint (argonPadRect.expanded (14, 14));
        repaint (juce::Rectangle<int> (overviewMonitor.getX(),
                                       juce::jmax (0, argonPadRect.getY() - 76),
                                       overviewMonitor.getWidth(), 80));
    }
    if (! argonBarRects[0].isEmpty())
    {
        const auto barsUnion = argonBarRects[0].getUnion (argonBarRects[3]).expanded (10, 8);
        repaint (barsUnion);
        repaint (juce::Rectangle<int> (overviewMonitor.getX(),
                                       juce::jmax (0, barsUnion.getY() - 76),
                                       overviewMonitor.getWidth(), 80));
    }
    if (! argonTargetRects[0].isEmpty())
        repaint (argonTargetRects[0].getUnion (argonTargetRects[3]).expanded (8, 8));
    if (! argonResetRect.isEmpty())
        repaint (argonResetRect.expanded (6, 6));
    if (! overviewOutput.isEmpty())
        repaint (overviewOutput);
    if (includeHelp && ! overviewHelp.isEmpty())
        repaint (overviewHelp);
    if (includeVistas && oceanStarTheme() && overviewLayoutMode == 0 && ! liteMode)
    {
        const juce::Rectangle<int> leftVista  (tuner.getX(),          tuner.getBottom() + 5,
                                               tuner.getWidth(),      overviewCards[0].getY() - tuner.getBottom() - 10);
        const juce::Rectangle<int> rightVista (overviewOutput.getX(), overviewOutput.getBottom() + 5,
                                               overviewOutput.getWidth(), overviewCards[2].getY() - overviewOutput.getBottom() - 10);
        repaint (leftVista.expanded (4, 4));
        repaint (rightVista.expanded (4, 4));
    }
}

void VocalGzzioContent::repaintKnobInteraction (Knob* k, bool tipChanged)
{
    if (! lastLoupeRect.isEmpty())
        repaint (lastLoupeRect);
    if (k == nullptr)
        return;

    const auto sb = k->slider.getBounds();
    const auto lb = k->label.getBounds();
    if (! sb.isEmpty())
    {
        repaint (sb.expanded (36, 28));
        const int loupeW = juce::jmin (getWidth(), 520);
        const int loupeX = juce::jlimit (0, juce::jmax (0, getWidth() - loupeW), sb.getCentreX() - loupeW / 2);
        const int loupeY = (sb.getY() >= 76) ? (sb.getY() - 76) : sb.getBottom();
        repaint (juce::Rectangle<int> (loupeX, loupeY, loupeW, 76));
    }
    if (! lb.isEmpty())
        repaint (lb.expanded (12, 8));

    if (isOverview())
    {
        for (int i = 0; i < 3; ++i)
        {
            if (overviewCards[(size_t) i].intersects (sb))
            {
                repaint (overviewCards[(size_t) i].withHeight (48));
                break;
            }
        }
        if (! fineTargetRect.isEmpty())
            repaint (fineTargetRect.expanded (4, 4));
        if (tipChanged && ! overviewHelp.isEmpty())
            repaint (overviewHelp);
        if (tipChanged && ! irOverviewRect.isEmpty())
            repaint (irOverviewRect.expanded (4, 4));
    }
    else
    {
        if (tipChanged)
        {
            repaint (0, getHeight() - 64, getWidth(), 64);
            if (! focusTipArea.isEmpty())
                repaint (focusTipArea);
        }
    }
}

void VocalGzzioContent::applyArgonOrbFromXY (float nx, float ny)
{
    argonOrbX = juce::jlimit (0.0f, 1.0f, nx);
    argonOrbY = juce::jlimit (0.0f, 1.0f, ny);
    argonActiveTarget = -1;

    // X軸: 左(0.0)=Warm Velvet(母音2次倍音・胸声アンカー) ⇄ 中央=Focus(2.8kHz声芯) ⇄ 右(1.0)=Silk Air(14kHz透明感・子音保護)
    // Y軸: 上(0.0)=Up-Front ASMR(超近接・耳元密度)        ⇄ 下(1.0)=3D Stage Halo(バイノーラル立体空間)
    const float velvet = juce::jlimit (0.0f, 100.0f, (1.0f - argonOrbX * 0.52f) * 78.0f + (1.0f - argonOrbY) * 22.0f);
    const float focus  = juce::jlimit (0.0f, 100.0f, (1.0f - std::abs (argonOrbX - 0.54f) * 1.10f) * 66.0f + (1.0f - argonOrbY * 0.58f) * 32.0f);
    const float silk   = juce::jlimit (0.0f, 100.0f, (0.22f + argonOrbX * 0.78f) * 88.0f);
    const float halo   = juce::jlimit (0.0f, 100.0f, argonOrbY * 92.0f);

    auto setParam = [this] (const char* id, float val)
    {
        if (auto* p = processor.apvts.getParameter (id))
        {
            if (! argonGestureActive) p->beginChangeGesture();
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (val));
            if (! argonGestureActive) p->endChangeGesture();
        }
    };
    setParam ("argon_velvet", velvet);
    setParam ("argon_focus",  focus);
    setParam ("argon_silk",   silk);
    setParam ("argon_halo",   halo);

    const auto wantHint = language->T (
        "左で温かく、右で明るく、下で広がる声へ。中央の4つの効果をまとめて調整します。ダブルクリックで4つとも0%に戻します。リバーブや既存の音色つまみは変えません。",
        "Drag left for warmth, right for air, and down for stereo space. Adjusts the four Argon effects only; double-click resets all four to 0%. Reverb and other tone controls stay unchanged.");
    const bool hintChanged = (overviewHint != wantHint);
    overviewHint = wantHint;
    repaintArgonControls (hintChanged, false);
}

void VocalGzzioContent::applyArgonVoiceTarget (int idx)
{
    idx = juce::jlimit (0, 3, idx);
    struct Target
    {
        float ox, oy;
        float velvet, focus, silk, halo;
        float comp2, pres, drive, revmix, revsize;
        const char* hintJa;
        const char* hintEn;
    };
    // v8.3.0: 全声質ターゲットでリバーブ(0%)・立体ハロー(0%)の勝手な強制適用を廃止（足し算方式・声の質感のみを自然に調整）
    static const Target kTargets[4] = {
        // 0: ★ VELVET 歌枠 (王道ベルベットボーカル)
        { 0.44f, 0.42f, 36.0f, 34.0f, 32.0f, 0.0f, 28.0f, 1.4f, 12.0f, 0.0f, 34.0f,
          "【歌枠】声の厚みと芯を自然に整える設定です（リバーブOFF・お好みで空間を足せます）。",
          "[VELVET VOCAL] Adds natural vocal warmth and focus (reverb OFF — add space cleanly to taste)." },
        // 1: ♥ ASMR ささやき (超近接・耳元ブレス)
        { 0.28f, 0.14f, 44.0f, 26.0f, 40.0f, 0.0f, 34.0f, 0.8f, 14.0f, 0.0f, 20.0f,
          "【ささやき】リバーブOFFで声の温かみと息の明瞭さを自然に引き出します。",
          "[WHISPER ASMR] Dry, close-up warmth and clean breath detail with zero forced reverb." },
        // 2: ✦ CRYSTAL ポップス (高抜け・ボカロ/POPS)
        { 0.80f, 0.34f, 22.0f, 46.0f, 48.0f, 0.0f, 32.0f, 2.2f, 8.0f, 0.0f, 32.0f,
          "【ポップス】声の芯と抜けをクリアに引き出し、伴奏から聞き取りやすくします（リバーブOFF）。",
          "[CRYSTAL POP] Clean vocal focus and presence to stand out clearly in the mix (reverb OFF)." },
        // 3: ◆ HALO バラード (透明クリア・バラード)
        { 0.54f, 0.84f, 34.0f, 30.0f, 38.0f, 0.0f, 26.0f, 1.2f, 10.0f, 0.0f, 48.0f,
          "【バラード】耳あたりの硬さを抑えて伸びやかに整えます。リバーブはお好みで足してください。",
          "[CLEAR BALLAD] Smooth, expressive vocal tone for ballads. Add reverb cleanly to taste." }
    };

    const auto& t = kTargets[idx];
    argonOrbX = t.ox;
    argonOrbY = t.oy;
    argonActiveTarget = idx;

    auto setParam = [this] (const char* id, float val)
    {
        if (auto* p = processor.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (val));
            p->endChangeGesture();
        }
    };
    setParam ("argon_velvet", t.velvet);
    setParam ("argon_focus",  t.focus);
    setParam ("argon_silk",   t.silk);
    setParam ("argon_halo",   0.0f);
    setParam ("comp2",        t.comp2);
    setParam ("presence",     t.pres);
    setParam ("drive",        t.drive);
    setParam ("revon",        0.0f);
    setParam ("revmix",       0.0f);
    setParam ("revsize",      t.revsize);
    overviewHint = language->T (t.hintJa, t.hintEn);
    repaint();
}

bool VocalGzzioContent::handleOverviewMouseDoubleClick (juce::Point<int> pt)
{
    if (overviewLayoutMode == 4)
        return handleVividHeroDoubleClick (pt);

    if (! argonPadRect.isEmpty() && argonPadRect.contains (pt))
    {
        argonOrbX = 0.50f;
        argonOrbY = 0.50f;
        argonActiveTarget = -1;
        argonDragging = -1;
        for (const char* id : { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" })
        {
            if (auto* p = processor.apvts.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (0.0f);
                p->endChangeGesture();
            }
        }
        overviewHint = language->T (
            "【Argon 2D 重力場オーブ リセット】倍音(VELVET)・声芯(FOCUS)・空気感(SILK)・立体ハロー(HALO)をニュートラル(0%)へリセットしました。",
            "[Argon 2D Orb Reset] Velvet, Focus, Silk Air, and 3D Halo reset to neutral (0%).");
        endArgonGestures();
        repaintArgonControls (true, true);
        return true;
    }
    for (int i = 0; i < 4; ++i)
    {
        if (! argonBarRects[(size_t) i].isEmpty() && argonBarRects[(size_t) i].expanded (0, 2).contains (pt))
        {
            const char* ids[4] = { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" };
            const float sweetSpots[4] = { 0.58f, 0.62f, 0.56f, 0.45f };
            if (auto* p = processor.apvts.getParameter (ids[i]))
            {
                const float cur = processor.apvts.getRawParameterValue (ids[i])->load();
                const float nextNorm = (cur > 0.5f) ? 0.0f : sweetSpots[i];
                p->beginChangeGesture();
                p->setValueNotifyingHost (nextNorm);
                p->endChangeGesture();
                overviewHint = (nextNorm <= 0.0f)
                    ? language->T ("【Argon バー 0% リセット】ダブルクリックでバーを 0% にリセットしました（もう一度ダブルクリックでスタジオ最適スイートスポットへ即復帰します）。",
                                   "[Argon Bar Reset] Reset bar to 0% (double-click again to recall the studio sweet-spot).")
                    : language->T ("【★ スタジオ・スイートスポット呼び出し】0%のバーをダブルクリックし、プロ推奨のスイートスポット値へ一発セットしました。",
                                   "[Studio Sweet-Spot Recall] Double-clicked at 0% to recall the recommended studio sweet-spot.");
            }
            argonActiveTarget = -1;
            endArgonGestures();
            argonDragging = -1;
            repaintArgonControls (true, true);
            return true;
        }
    }
    return false;
}

void VocalGzzioContent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! isOverview())
    {
        juce::Component::mouseWheelMove (e, wheel);
        return;
    }
    const auto pt = e.getPosition();
    const float dy = (std::abs (wheel.deltaY) >= std::abs (wheel.deltaX)) ? wheel.deltaY : wheel.deltaX;
    if (std::abs (dy) < 1.0e-4f)
        return;

    const float stepScale = e.mods.isShiftDown() ? 0.01f : 0.035f;
    const float deltaNorm = (dy > 0.0f ? 1.0f : -1.0f) * stepScale;

    if (overviewLayoutMode == 4)
    {
        if (handleVividHeroWheel (pt, deltaNorm))
            return;
        juce::Component::mouseWheelMove (e, wheel);
        return;
    }

    if (! prismPillRect.isEmpty() && prismPillRect.expanded (2, 4).contains (pt))
    {
        const int cur = processor.getMasteringPrismMode();
        const int next = (cur + (dy > 0.0f ? 1 : VocalGzzioProcessor::kNumMasteringPrismModes - 1))
                       % VocalGzzioProcessor::kNumMasteringPrismModes;
        processor.setMasteringPrismMode (next);
        overviewHint = language->T ("【◆ Mastering Prism モード切替】マウスホイールで「", "[Mastering Prism Mode] Cycled to '")
                     + juce::String::fromUTF8 (VocalGzzioProcessor::getMasteringPrismModeName (next, language->english))
                     + language->T ("」へ切り替えました。", "' via mouse wheel.");
        repaint();
        return;
    }

    if (! jpopPolishPillRect.isEmpty() && jpopPolishPillRect.expanded (2, 4).contains (pt))
    {
        const int cur = processor.getJpopPolishMode();
        const int next = (cur + (dy > 0.0f ? 1 : 2)) % 3;
        processor.setJpopPolishMode (next);
        overviewHint = language->T ("【✨ J-Pop 完パケ艶＆喉締めリリーフ】マウスホイールで「", "[J-Pop Vocal Polish & Strain Relief] Cycled to '")
                     + processor.getJpopPolishModeName (language->english)
                     + language->T ("」へ切り替えました。", "' via mouse wheel.");
        repaint();
        return;
    }

    if (! micSafuPillRect.isEmpty() && micSafuPillRect.expanded (2, 4).contains (pt))
    {
        const int cur = processor.getMicSafuMode();
        const int next = (cur + (dy > 0.0f ? 1 : 2)) % 3;
        processor.setMicSafuMode (next);
        overviewHint = language->T ("【🎙️ マイク劣化・パリパリ／サフー修復】マウスホイールで「", "[Broken-Mic Crackle & Safu Repair] Cycled to '")
                     + processor.getMicSafuModeName (language->english)
                     + language->T ("」へ切り替えました。", "' via mouse wheel.");
        repaint();
        return;
    }

    if (! argonBarRects[0].isEmpty())
    {
        const auto allBars = argonBarRects[0].getUnion (argonBarRects[3]).expanded (6, 4);
        if (allBars.contains (pt))
        {
            int bestBar = 0;
            int bestDist = std::abs (pt.y - argonBarRects[0].getCentreY());
            for (int i = 1; i < 4; ++i)
            {
                const int d = std::abs (pt.y - argonBarRects[(size_t) i].getCentreY());
                if (d < bestDist) { bestDist = d; bestBar = i; }
            }
            const char* ids[4] = { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" };
            if (auto* p = processor.apvts.getParameter (ids[bestBar]))
            {
                const float curNorm = processor.apvts.getRawParameterValue (ids[bestBar])->load() * 0.01f;
                p->beginChangeGesture();
                p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, curNorm + deltaNorm));
                p->endChangeGesture();
            }
            argonActiveTarget = -1;
            syncArgonOrbFromParams();
            repaintArgonControls (false, false);
            return;
        }
    }

    if (! argonPadRect.isEmpty() && argonPadRect.contains (pt))
    {
        const float nx = juce::jlimit (0.0f, 1.0f, argonOrbX + wheel.deltaX * (e.mods.isShiftDown() ? 0.04f : 0.12f));
        const float ny = juce::jlimit (0.0f, 1.0f, argonOrbY - wheel.deltaY * (e.mods.isShiftDown() ? 0.04f : 0.12f));
        applyArgonOrbFromXY (nx, ny);
        return;
    }

    juce::Component::mouseWheelMove (e, wheel);
}

bool VocalGzzioContent::handleOverviewMouseDown (juce::Point<int> pt)
{
    if (overviewLayoutMode == 4)
        return handleVividHeroMouseDown (pt);

    // v8.0.0: 14ノブ画面（overviewLayoutMode == 0..3）右上の統一5画面ナビゲーションバー直通クリック
    if (processor.getLegacyVersionId() == 0)
    {
        for (int ti = 0; ti < 4; ++ti)
        {
            if (! ovNavTabRects[(size_t) ti].isEmpty() && ovNavTabRects[(size_t) ti].expanded (1, 3).contains (pt))
            {
                if (ti == 0)
                {
                    if (themeMode == 1 || themeMode == 8) setThemeMode (0);
                    setOverviewLayoutMode (4, true);
                    setOverview (true);
                }
                else if (ti == 1)
                {
                    setOverview (false);
                    setAdvanced (false);
                }
                else if (ti == 2)
                {
                    yuruNight = (themeMode == 1) ? true : ((themeMode == 8) ? false : yuruNight);
                    setThemeMode (yuruNight ? 8 : 1);
                    setOverviewLayoutMode (4, true);
                    setOverview (true);
                }
                else if (ti == 3)
                {
                    setOverviewLayoutMode (0, true);
                    setOverview (true);
                }
                resized();
                repaint();
                return true;
            }
        }
    }

    if (! vividReturnPillRect.isEmpty() && vividReturnPillRect.expanded (2, 3).contains (pt))
    {
        if (processor.getLegacyVersionId() > 0)
            applyLegacyVersion (0, true);
        else
        {
            if (themeMode != 0 && themeMode != 2)
                setThemeMode (0);
            setOverviewLayoutMode (4, true);
        }
        return true;
    }

    // 0. 表示スタイル切替ピル (標準デザイン / ◉くっきり大文字 / ★かんたん3ステップ / ●マット・具体表記)
    for (int a = 0; a < 4; ++a)
    {
        if (! accessPillRects[(size_t) a].isEmpty() && accessPillRects[(size_t) a].expanded (2, 5).contains (pt))
        {
            setAccessMode (a);
            return true;
        }
    }

    // 0b. 「仕上がり / 3軸▼」バッジ ({ 24, 72, 86, 40 }) クリックで 3軸直交プリセット・パレット（①声質・発声 20種 × ②マイク・環境 20種 × ③曲調・ジャンル 20種）を開く
    const juce::Rectangle<int> presetBadgeRect (24, 72, 86, 40);
    if (presetBadgeRect.expanded (2, 4).contains (pt))
    {
        openPresetPalette (1, presetBadgeRect, true);
        return true;
    }

    // 0b-2. 新バージョン通知バッジ（起動時アップデート確認で新リリースが見つかった時のみ表示）
    if (! overviewUpdateRect.isEmpty() && overviewUpdateRect.expanded (2, 3).contains (pt))
    {
        juce::URL ("https://github.com/gzzio1989/VocalGzzio/releases/latest").launchInDefaultBrowser();
        overviewHint = language->T ("【🆙 新しいアップデートを公開中！】ブラウザで公式リリースページを開きました。",
                                    "[UPDATE AVAILABLE] Opened the official release page in your browser.");
        return true;
    }

    // 0b-3. 追加遅延＆DAWリアルタイム負荷・音途切れ切り分けピル クリックで「⚡ DAWライブ超低負荷モード」をワンタッチ切替
    if (! latBadgeArea.isEmpty() && latBadgeArea.expanded (2, 3).contains (pt))
    {
        if (processor.getLegacyVersionId() > 0)
        {
            openLegacyVersionPopup (localAreaToGlobal (latBadgeArea));
            overviewHint = language->T ("【歴代バージョン呼び出し（バックナンバー全34世代）】初代v1.0.0〜最新v7.0.0までの全34世代を選択して当時の画面配置・配色・DSP構成をそのまま再現・保持します。",
                                        "[LEGACY VERSION TIME MACHINE] Select and recall any of the 34 generations from v1.0.0 to v7.0.0 with authentic historical UI lock.");
            return true;
        }
        processor.toggleDawLiveEcoMode();
        const bool ecoNow = processor.getDawLiveEcoMode();
        const float dspPeak = processor.getDawPeakCpuPct();
        const uint32_t hostDrops = processor.getDawHostDropouts();
        const uint32_t plugOvers = processor.getDawPluginOverruns();
        if (ecoNow)
        {
            overviewHint = language->T ("【⚡ DAWライブ超低負荷モード: ON】ピッチ解析ホップ・倍音抽出・ダイナミック装飾をライブ録音向けに最軽量化しました（ピーク負荷 ",
                                        "[DAW LIVE ULTRA-LOW-CPU MODE: ON] Minimized live singing CPU load for zero-crackle DAW monitoring (Peak DSP ")
                         + juce::String (dspPeak, 0) + "% / DAW途切れ " + juce::String ((int) hostDrops) + "回 / プラグイン超過 " + juce::String ((int) plugOvers) + "回)。";
            if (language->english)
                overviewHint = "[DAW LIVE ULTRA-LOW-CPU MODE: ON] Minimized live singing CPU load for zero-crackle DAW monitoring (Peak DSP "
                             + juce::String (dspPeak, 0) + "% / Host Dropouts " + juce::String ((int) hostDrops) + " / Plugin Overruns " + juce::String ((int) plugOvers) + ").";
        }
        else
        {
            overviewHint = language->T ("【⚡ DAWライブ超低負荷モード: OFF】通常のフルスタジオ品質に戻しました（詳細画面「状態確認」でREAPER等の音途切れ原因を切り分け診断できます）。",
                                        "[DAW LIVE ULTRA-LOW-CPU MODE: OFF] Restored full studio quality (open Checkup in All Controls for detailed DAW vs Plugin dropout diagnosis).");
        }
        repaint();
        return true;
    }


    // 0c. 左上ブランド＆バージョン表示欄 ({ 20, 10, 212, 50 }) クリックで「🕰 歴代バージョン呼び出し（世代タイムマシン）」を開く
    const juce::Rectangle<int> topBrandVerRect (20, 10, 212, 50);
    if (topBrandVerRect.contains (pt))
    {
        openLegacyVersionPopup (localAreaToGlobal (juce::Rectangle<int> (68, 32, 160, 24)));
        overviewHint = language->T ("【歴代バージョン呼び出し（バックナンバー全34世代）】初代v1.0.0〜最新v7.0.0までの全34世代を選択して当時の画面配置・配色・DSP構成を忠実に再現します。",
                                    "[LEGACY VERSION TIME MACHINE] Select and recall any of the 34 generations from v1.0.0 to v7.0.0 with authentic historical UI lock.");
        return true;
    }

    // 1. ヘッダの4種ワークスペース配置切替ピル (★ARGON / ♥LIVER / 🎛STUDIO / ◎CLASSIC)
    for (int i = 0; i < 4; ++i)
    {
        if (archPillRects[(size_t) i].expanded (2, 4).contains (pt))
        {
            const bool wasLiverArch = (overviewLayoutMode == 1);
            setOverviewLayoutMode (i, true);
            if (i == 1 && wasLiverArch && liverTheme())
            {
                setThemeMode (Palette::themeOfCouture ((Palette::coutureIndex (themeMode) + 1) % 5));
            }
            else if (i == 0 && ! wasLiverArch && overviewLayoutMode == 0 && oceanStarTheme())
            {
                setThemeMode (Palette::themeOfOceanStar ((Palette::oceanStarIndex (themeMode) + 1) % 5));
            }
            else if (isShowing())
            {
                if (i == 1 && ! (liverTheme() || themeMode == 1 || themeMode == 8))
                    setThemeMode (lastCoutureTheme);
                else if (i == 2 && themeMode != 9)
                    setThemeMode (9);
                else if (i == 0 && (liverTheme() || themeMode == 9))
                    setThemeMode (lastOceanStarTheme);
            }
            const char* archHintsJa[4] = {
                "【★ ARGON DECK】中央に3D回転トラッカーボールと4軸トリガーを据えたコックピット配置です（中央右上の5色ピルで星空・海・黄昏テーマをワンタッチ切替できます）。",
                "【♥ LIVER STAGE】クチュール・クッションパクト球体＆12連コスメパレットを並べた、Vライバー・歌枠ステージ配置です（もう一度押すか中央右上の5色ピルでコスメ配色をワンタッチ切替できます）。",
                "【🎛 STUDIO RACK】左から右へ信号経路が並ぶ、プロ音楽家向け5列ヴィンテージ・アナログコンソール配置です。",
                "【◎ CLASSIC】上部に大型チューナー、下部に3枚のセクションカードを並べた従来の3カード配置です。"
            };
            const char* archHintsEn[4] = {
                "[ARGON DECK] Next-gen 3-wing cockpit centered around the 3D Orb and 4-axis trigger engine (switch Starry Sky & Sea themes with the 5 pills).",
                "[LIVER STAGE] Couture Cosmetics stage panorama with Cushion Compact sphere, 12-dial ribbon, and 5 one-click colorways.",
                "[STUDIO RACK] 5-column vertical hardware channel strip following strict left-to-right console signal flow.",
                "[CLASSIC] Traditional 3-card overview layout."
            };
            overviewHint = language->T (archHintsJa[i], archHintsEn[i]);
            return true;
        }
    }

    // 1a. 💄 クチュール・コスメ 5色 ／ 🌌 星空・海・黄昏コレクション 5色 ワンタッチ切替ピル
    for (int c = 0; c < 5; ++c)
    {
        if (! coutureSwatchRects[(size_t) c].isEmpty() && coutureSwatchRects[(size_t) c].expanded (2, 5).contains (pt))
        {
            const bool isCoutureSw = liverTheme() || (overviewLayoutMode == 1 && ! oceanStarTheme() && themeMode != 2 && themeMode != 4);
            if (isCoutureSw)
            {
                setThemeMode (Palette::themeOfCouture (c));
                static const char* const kSwatchHintJa[5] = {
                    "【01 ロゼ・クチュール (Rose Gold & Ruby)】ポーセリンファンデーション下地にローズゴールド金具と深紅ルビー鏡面をあしらった王道デパコス配色です。",
                    "【02 アイシーラベンダー＆プラチナシルバー (Glacier Lilac)】透明感ラベンダー下地にプラチナシルバー金具とサファイア鏡面をあしらったブルベ透明感配色です。",
                    "【03 ノワール・ロリータ＆ベルベットゴシック (Noir Ruban)】漆黒ベルベット＆ダークプラム下地にアンティーク銀金具とガーネット鏡面が映える小悪魔ゴシック配色です。",
                    "【04 ティファニーミント＆パールホワイト (Celadon Bijou)】セラドンミント＆パール下地にシャンパンゴールド金具とエメラルド鏡面をあしらったジュエリー配色です。",
                    "【05 多幸感ハニーピーチ＆アプリコット・グロウ (Apricot Miel)】ウォームバニラ＆白桃コーラル下地に24Kハニーゴールド金具をあしらった多幸感イエベ春コスメ配色です。"
                };
                static const char* const kSwatchHintEn[5] = {
                    "[01 ROSE COUTURE] Porcelain cushion foundation with Champagne Rose-Gold hardware and Ruby Rose-Quartz mirror.",
                    "[02 GLACIER LILAC] Tone-up lavender foundation with Platinum Sterling Silver hardware and Starlight Sapphire mirror.",
                    "[03 NOIR RUBAN] Dark velvet lace and plum case with Antique Silver hardware and Obsidian Garnet mirror.",
                    "[04 CELADON BIJOU] Pearl-ivory and celadon mint powder with Warm Champagne-Gold hardware and Emerald mirror.",
                    "[05 APRICOT MIEL] Warm vanilla and honey-peach blush with 24K Honey-Gold hardware and Amber-Peach mirror."
                };
                overviewHint = language->T (kSwatchHintJa[c], kSwatchHintEn[c]);
            }
            else
            {
                setThemeMode (Palette::themeOfOceanStar (c));
                static const char* const kOceanHintJa[5] = {
                    "【🌌 01 星降る蛍火の夜 (Starlit Firefly Nocturne)】深いミッドナイト・サファイア夜空に、黄金アンバーの蛍火ボケとバイオルミネセンス水色＆ローズ星屑が浮かぶ幻想夜景テーマです。",
                    "【🌊 02 蒼海オペラ座・深海ベルベット (Grand Opera Sapphire)】ロイヤルコバルトのベルベット幕と深海サファイア照明に、アンティーク真鍮シャンデリアの黄金が輝く重厚ステージテーマです。",
                    "【🌅 03 夕凪の海と黄昏の水鏡 (Twilight Sea & Sunset Mirror)】黄昏のティール・インディゴ空から茜色アプリコットの水平線、さざ波が揺れる水鏡リフレクションを描いたマジックアワーテーマです。",
                    "【🐬 04 珊瑚礁の碧海・ルミナスラグーン (Luminous Coral Lagoon)】陽光の差し込む透明なアクアマリン＆ターコイズの海に、珊瑚ピンクと真珠ゴールドがきらめく海中ラグーンテーマです。",
                    "【🌠 05 天の川と極光プラネタリウム (Celestial Milky Way & Aurora)】深宇宙バイオレットの夜空を横切る天の川星雲と、黄金のアストロラーベ星座線・極光エメラルドが輝く天文台テーマです。"
                };
                static const char* const kOceanHintEn[5] = {
                    "[01 STARLIT FIREFLY NOCTURNE] Deep midnight sapphire night sky with glowing golden-amber firefly bokeh and bioluminescent cyan stardust.",
                    "[02 GRAND OPERA SAPPHIRE] Royal cobalt velvet stage drapery, electric abyssal blue spotlights, and antique chandelier gold hardware.",
                    "[03 TWILIGHT SEA & SUNSET MIRROR] Twilight teal-indigo sky melting into a golden apricot sunset horizon and shimmering water mirror ripples.",
                    "[04 LUMINOUS CORAL LAGOON] Sunlit aquamarine and turquoise reef caustics with coral-pink and pearl-shell gold highlights.",
                    "[05 CELESTIAL MILKY WAY] Cosmic violet-navy sky with Milky Way nebula clouds, golden astrolabe constellations, and emerald aurora."
                };
                overviewHint = language->T (kOceanHintJa[c], kOceanHintEn[c]);
            }
            return true;
        }
    }

    // 1b. ヘッダの「⚡軽量」ワンクリック省負荷ピル
    if (! litePillRect.isEmpty() && litePillRect.expanded (2, 4).contains (pt))
    {
        setLiteMode (! liteMode);
        return true;
    }

    // 1c. ヘッダの「🎯入出力・モノラル」ルーティング設定ピル ＆ 計器カード内の「🎤入力:モノ/ステレオ」直結ピル
    if ((! routePillRect.isEmpty() && routePillRect.expanded (2, 4).contains (pt))
        || (! ioInMonoRect.isEmpty() && ioInMonoRect.expanded (2, 4).contains (pt)))
    {
        const auto anchor = (! ioInMonoRect.isEmpty() && ioInMonoRect.expanded (2, 4).contains (pt)) ? ioInMonoRect : routePillRect;
        openRoutePopup (localAreaToGlobal (anchor));
        overviewHint = language->T ("【🎯 入力・出力 モノラル／ステレオ設定】マイク入力（自動モノラル中央／入力1モノラル／入力2モノラル／ステレオ）と、出力（モノラル／ステレオ）を切り替えます。",
                                    "[INPUT / OUTPUT MONO & STEREO] Switch mic input (Auto Mono, Input 1 Mono, Input 2 Mono, Stereo) and output (Mono / Stereo).");
        return true;
    }

    // 1c-2. 計器＆入出力カード内の「🔊出力: モノラル / ステレオ」ワンクリック切替ピル
    if (! ioOutMonoRect.isEmpty() && ioOutMonoRect.expanded (2, 4).contains (pt))
    {
        const bool nextMono = ! processor.getOutputMonoMode();
        processor.setOutputMonoMode (nextMono);
        overviewHint = nextMono
            ? language->T ("【🔊 出力: モノラル ON】左右のスピーカー／ヘッドホンおよび配信出力へ完全同一のモノラル音声（L=R）を出力します。もう一度押すとステレオ出力に戻ります。",
                           "[OUTPUT: MONO ON] Outputs identical dual-mono audio (L=R) to speakers/headphones and stream output. Click again for Stereo.")
            : language->T ("【🔊 出力: ステレオ ON】通常の立体ステレオ出力に戻しました。もう一度押すとモノラル出力に切り替わります。",
                           "[OUTPUT: STEREO ON] Restored normal stereo output. Click again to switch to Mono output.");
        repaint();
        return true;
    }


    // 1c-3. 計器＆入出力カード内の「🎵声量幅: 標準 / 🎤10割ダイレクト / 📻一定キープ」ワンクリック切替ピル
    if (! ioExprRect.isEmpty() && ioExprRect.expanded (2, 4).contains (pt))
    {
        processor.cycleVocalExprMode();
        const int mode = processor.getVocalExprMode();
        overviewHint = (mode == 1)
            ? language->T ("【🎤 声量幅: 10割ダイレクト ON！】10割の全力で歌った声量・サビの盛り上がりが頭打ちせず、そのまま10割の迫力とダイナミクスで伸びやかに出力されます（音割れ防止ガード付き）。もう一度押すと「📻一定音量キープ」へ切り替わります。",
                           "[DYNAMICS: FULL 100% EXPRESSION!] Full-power 100% singing and chorus swells come through with natural 100% dynamic punch without ceiling squash (clipping guard active). Click again for Steady Broadcast Level.")
            : (mode == 2)
                ? language->T ("【📻 声量幅: 一定音量キープ ON】ささやき声から大きい声まで聴きやすい一定の音量幅に揃えます（雑談配信・BGM併用向け）。もう一度押すと「🎵標準バランス」へ戻ります。",
                               "[DYNAMICS: STEADY BROADCAST LEVEL] Keeps quiet whispers and loud phrases at a steady, easy-to-hear volume (ideal for talk streams). Click again for Balanced mode.")
                : language->T ("【🎵 声量幅: 標準バランス】歌の自然な抑揚と聴きやすさを両立する標準ダイナミクスに戻しました。クリックで「🎤声量幅:10割ダイレクト！」へ切り替えられます。",
                               "[DYNAMICS: BALANCED] Restored natural balance between vocal expression and steady loudness. Click to switch to Full 100% Expression.");
        repaint();
        return true;
    }

    // 1c-3b. スタンドアロン時の「🎧 返し音: ON ⇄ 返しミュート」ワンクリック切替ピル（自分の生声・IFダイレクトモニターとの二重聴こえ防止）
    if (! ioMonMuteRect.isEmpty() && ioMonMuteRect.expanded (2, 4).contains (pt))
    {
        const bool nextMute = ! processor.getMonitorMute();
        processor.setMonitorMute (nextMute);
        overviewHint = nextMute
            ? language->T ("【🔇 返しミュート ON】自分のヘッドホン／スピーカーへの返し音だけを消しました（配信出力・録音には加工後の声がそのまま送られます）。自分の生声やオーディオIFのダイレクトモニターと混ざって違和感がある時に最適です。",
                           "[SELF-MONITOR MUTE ON] Muted local headphone/speaker return while keeping Stream Out and recording active. Ideal when your raw voice or audio-interface Direct Monitor mixes with pitched audio.")
            : language->T ("【🎧 返し音: ON】自分のヘッドホン／スピーカーへのモニタリング返し音を再開しました。二重に聴こえる場合はオーディオIF側のダイレクトモニターをOFFにするか、ここを押して返しミュートにしてください。",
                           "[SELF-MONITOR ON] Restored local headphone monitoring. If you hear a doubled raw voice, mute Direct Monitor on your audio interface or click here to mute self-return.");
        repaint();
        return true;
    }


    // 1c-4. 中央モニターヘッダの「◆ Mastering Prism (Auto / Inflator倍音 / Rear-Bus芯圧 / Prism極致 / Grammy統合)」ワンクリック切替ピル
    if (! prismPillRect.isEmpty() && prismPillRect.expanded (2, 4).contains (pt))
    {
        processor.cycleMasteringPrismMode();
        const int pm = juce::jlimit (0, 4, processor.getMasteringPrismMode());
        spawnInteractiveRipple ((float) pt.x, (float) pt.y, 77 + pm * 19);
        static const char* const kPrismJa[5] = {
            "【◆ Mastering Prism: Auto 連動】3Dオーブの位置と声量幅に合わせて、Oxford Inflator 4次多項式倍音・Rear-Bus 並列芯圧・動的耳痛ピーク抑制を自動最適化します。",
            "【◆ Mastering Prism: Inflator 濃密倍音 ON！】Paul Frindle 流 4次多項式トランスファ関数（P(1)=1）により、ピーク0dBFSを一切上げずにボーカルの中密感・倍音ラウドネスを濃密に引き上げます。",
            "【◆ Mastering Prism: Rear-Bus 芯圧 ON！】Andrew Scheps 流 All-Buttons-In 並列FETコンプ＆トランス倍音で、原音の自然なアタックを保ったまま伴奏に絶対埋もれない声の土台を支えます。",
            "【◆ Mastering Prism: Prism 極致マスタリング ON！】動的レゾナンスSoothe（2.6〜5.4kHz耳痛除去）＋Rear-Bus並列芯圧＋Inflator 4次倍音密度＋4倍Hermite True-Peak保護をフル稼働します。",
            "【◆ Mastering Prism: Grammy 統合コンソール ON！】Zavalishin TPT/ADAA マスタリングバスと3Dスペーシャル・コンソールを単一パスに統合し、歪み重複ゼロで商業メジャー級の音圧と空気感を実現します。"
        };
        static const char* const kPrismEn[5] = {
            "[MASTERING PRISM: AUTO] Automatically balances 4th-order Inflator harmonic density, Parallel Rear-Bus authority, and dynamic harshness soothing with the 3D Orb.",
            "[MASTERING PRISM: INFLATOR DENSITY ON!] Uses a 4th-order polynomial transfer curve (P(1)=1) to boost perceived vocal loudness and harmonic richness without raising peak ceiling.",
            "[MASTERING PRISM: REAR-BUS AUTHORITY ON!] Blends an Andrew Scheps-style fast FET parallel vocal rear-bus (165Hz-4.6kHz) underneath your dry transients for unshakeable mix weight.",
            "[MASTERING PRISM: PRISM MAX ON!] Full 3-stage world-class vocal mastering chain: Dynamic Spectral Soothe + Parallel Rear-Bus Authority + 4th-Order Inflator Density + 4x True-Peak Guard.",
            "[MASTERING PRISM: GRAMMY UNIFIED CONSOLE ON!] Single-pass Zavalishin TPT/ADAA mastering bus & spatial console with zero redundant saturation stages."
        };
        overviewHint = language->T (kPrismJa[pm], kPrismEn[pm]);
        repaint();
        return true;
    }


    // 1c-5. カード1ヘッダの「✨ J-Pop 完パケ艶＆喉締めオートリリーフ」ワンクリック切替ピル
    if (! jpopPolishPillRect.isEmpty() && jpopPolishPillRect.expanded (2, 4).contains (pt))
    {
        processor.cycleJpopPolishMode();
        const int jm = juce::jlimit (0, 2, processor.getJpopPolishMode());
        spawnInteractiveRipple ((float) pt.x, (float) pt.y, 131 + jm * 23);
        static const char* const kJpopJa[3] = {
            "【✨ 艶補正: OFF】J-Pop完パケ艶＆喉締めオートリリーフをオフにしました。クリックすると「✨艶: 歌枠自然」→「✨艶: 完パケ極」へ切り替えられます。",
            "【✨ 艶: 歌枠自然 ON！】日本語ボーカル特有の1.08kHz鼻声イキミと3.88kHz高音喉締め痛覚が出た瞬間だけ優しく引き算し、母音発声中のみ2.95kHz抜け＆11.5kHzシルク艶を自然に添えます。",
            "【✨ 艶: 完パケ極 ON！】J-Pop歌ってみた商業完パケ仕様！ハイトーン張り上げ時の3.88kHz耳痛共鳴と1.08kHz力みを強力に動的緩和しつつ、歯擦音を増やさず2.95kHzシンガーズ・フォルマント＆極上エアーを付与します。"
        };
        static const char* const kJpopEn[3] = {
            "[VOCAL POLISH: OFF] Disabled J-Pop Auto Polish & Throat-Strain Relief. Click to switch to 'Natural Polish' or 'Master Polish'.",
            "[VOCAL POLISH: NATURAL ON!] Dynamically relieves 1.08kHz nasal strain and 3.88kHz high-note harshness while lifting 2.95kHz focus & 11.5kHz silk air strictly on voiced vowels.",
            "[VOCAL POLISH: MASTER ON!] Full J-Pop commercial vocal finish: deep dynamic relief at 1.08kHz/3.88kHz on belted high notes + zero-sibilance 2.95kHz Singer's Formant & 11.5kHz sheen."
        };
        overviewHint = language->T (kJpopJa[jm], kJpopEn[jm]);
        repaint();
        return true;
    }


    // 1c-5b. v6.0.0: カード1ヘッダの「曲キー・スケール 1クリック選択＆自動検出」ピル
    if (! overviewKeyPillRect.isEmpty() && overviewKeyPillRect.expanded (2, 4).contains (pt))
    {
        openOverviewKeyPopup (localAreaToGlobal (overviewKeyPillRect));
        overviewHint = language->T ("【曲キー・スケール即選択】総合画面のまま1クリックで「半音階（全曲自動）」「メジャー／マイナー全24キー」「8秒歌ってキー自動検出」を切り替えられます。ピッチ補正とハモリ生成の両方に連動します。",
                                    "[SONG KEY & SCALE] Instantly select Chromatic (any song), all 24 Major/Minor keys, or 8s Auto-Key Detection directly from Overview (linked to both Pitch Correction & Harmony).");
        return true;
    }

    // 1c-2. カード0ヘッダの「🎙️ マイク劣化・パリパリ／サフー修復 (OFF / 標準 / 強力)」ピル
    if (! micSafuPillRect.isEmpty() && micSafuPillRect.expanded (2, 4).contains (pt))
    {
        processor.cycleMicSafuMode();
        const int sm = juce::jlimit (0, 2, processor.getMicSafuMode());
        spawnInteractiveRipple ((float) pt.x, (float) pt.y, 179 + sm * 19);
        static const char* const kSafuJa[3] = {
            "【劣化修復: OFF】マイク劣化・パリパリ／サフー修復をオフにしました。クリックすると「劣化修復: 標準」→「劣化修復: 強力」へ切り替えられます。",
            "【劣化修復: 標準 ON！】追加遅延0.0msで「あー」発声中のパリパリ・チリチリ放電音、劣化した風防スポンジのサフー共鳴、壊れたスピーカーのような擦れ歪みを除去しつつ、日本語の「さ・ふ・息継ぎ」は100%保護します。",
            "【劣化修復: 強力 ON！】重度のカプセル湿気パリパリ音・スポンジ崩壊共鳴尾(48ms)・擦れ歪みを強力に修復します（追加遅延0.0ms・子音保護付き）。"
        };
        static const char* const kSafuEn[3] = {
            "[MIC FIX: OFF] Disabled Broken-Mic Crackle & Safu Repair. Click to switch to 'Mic Fix: Auto' or 'Mic Fix: Deep'.",
            "[MIC FIX: AUTO ON!] Zero-latency (0.0ms) suppression of mid-vowel capsule crackle, degraded foam chuffing, and rub-and-buzz while preserving 100% of sibilants and breaths.",
            "[MIC FIX: DEEP ON!] Deep zero-latency repair for severe capsule moisture crackle bursts, 48ms degraded sponge cavity tails, and transducer rub-and-buzz."
        };
        overviewHint = language->T (kSafuJa[sm], kSafuEn[sm]);
        repaint();
        return true;
    }


    // 1d. ヘッダの「📡外部出力 (VB-CABLE / Yamaha SYNCROOM Driver / OBS連携ガイド)」ブリッジ設定ピル
    if (! streamPillRect.isEmpty() && streamPillRect.expanded (2, 4).contains (pt))
    {
        openStreamOutPopup (localAreaToGlobal (streamPillRect));
        overviewHint = language->T ("【📡 外部出力・OBS連携】ASIOで自分の声を聴きながら外部仮想ケーブル（VB-CABLE / Yamaha SYNCROOM Driver 等）へ同時出力するほか、OBS標準VST3直接読込・オーディオIF内蔵ループバックの連携ガイドを開きます。",
                                    "[STREAM OUT & OBS GUIDE] Bridges processed audio to external virtual cables (VB-CABLE / Yamaha SYNCROOM Driver) while on ASIO, and opens the OBS VST3 / Loopback connection guide.");
        return true;
    }

    // 1d-2. 2段目の「🎤歌枠 ⇄ 💬雑談MC」ワンクリック瞬間ライブ切替ピル
    if (! talkPillRect.isEmpty() && talkPillRect.expanded (2, 4).contains (pt))
    {
        processor.toggleLiveTalkMode();
        const bool isMc = processor.getLiveTalkMode();
        overviewHint = isMc
            ? language->T ("【💬 雑談MCモード 入】歌枠の設定を1ミリも変えずに、残響・やまびこ・ピッチ補正・ハモリをスッと消して聞き取りやすいMCトーク声へ切り替えました。もう一度押すと一瞬で歌枠へ戻ります。",
                           "[MC TALK MODE ON] Smoothly mutes reverb, echo, pitch correction, and harmony for clear speech without altering your singing settings. Click again to return to singing.")
            : language->T ("【🎤 歌枠モード 復帰】雑談MCを解除し、設定してあった残響・やまびこ・ピッチ補正・ハモリをそのまま復元しました。",
                           "[SING MODE RESTORED] Exited MC Talk mode and restored your reverb, echo, pitch correction, and harmony settings.");
        repaint();
        return true;
    }


    // 1d-3. 2段目の「🔄5秒試聴ルーパー」録音・手放しループ再生ピル
    if (! loopPillRect.isEmpty() && loopPillRect.expanded (2, 4).contains (pt))
    {
        processor.toggleAudition();
        const int st = processor.getAuditionState();
        overviewHint = (st == VocalGzzioProcessor::AuditionRecording)
            ? language->T ("【● 5秒試聴録音中】マイクに向かって5秒ほど歌うか話してください。5秒経つと自動でループ再生に切り替わり、手放しで音作りや原音比較ができます（途中で押すとそこまでを即ループ再生します）。",
                           "[RECORDING 5s PHRASE] Sing or speak for up to 5 seconds. Loops automatically so you can tweak the orb or compare hands-free (click again to loop early).")
            : (st == VocalGzzioProcessor::AuditionPlaying)
                ? language->T ("【▶ 手放し試聴ループ再生中】録音したあなたの声を繰り返し流しています。声を出さずに2Dオーブや仕上がり・配色を切り替えたり、「押して原音と比較」で聴き比べられます（もう一度押すと停止）。",
                               "[LOOP AUDITION PLAYING] Looping your recorded voice through the live DSP chain. Adjust the 2D orb, finishes, or hold Compare hands-free (click again to stop).")
                : language->T ("【🔄 5秒試聴ルーパー 停止】試聴ループ再生を停止し、通常の生マイク入力へ戻しました。",
                               "[AUDITION LOOPER STOPPED] Stopped loop playback and returned to live microphone input.");
        repaint();
        return true;
    }


    // 1d-4. 2段目の「😷咳ミュート」ワンクリック瞬間無音ミュートピル（8ms滑らか遮断・残響鳴り残り防止）
    if (! coughPillRect.isEmpty() && coughPillRect.expanded (2, 4).contains (pt))
    {
        processor.toggleCoughMute();
        const bool muted = processor.getCoughMute();
        overviewHint = muted
            ? language->T ("【🔇 咳払い瞬間ミュート中】マイク入力をリバーブ・ディレイの手前で8ms無音遮断しました（ポップノイズも残響の鳴り残りもゼロ）。もう一度押すと即座に復帰します。",
                           "[COUGH MUTE ON] Smoothly muted mic input in 8ms before reverb/delay (zero pop noise or reverb tail). Click again to unmute.")
            : language->T ("【😷 咳払いミュート解除】マイク音声を滑らかに復帰しました。",
                           "[COUGH MUTE OFF] Restored microphone audio.");
        repaint();
        return true;
    }


    // 1d-5. 2段目の「🎵BGM・録音・診断」ステージ＆スタジオ統合パネルピル
    if (! stagePillRect.isEmpty() && stagePillRect.expanded (2, 4).contains (pt))
    {
        openStageStudioPopup (localAreaToGlobal (stagePillRect));
        overviewHint = language->T ("【🎵 BGM・カラオケ化・完パケ録音・声質診断】1クリック伴奏ボーカル除去（原曲カラオケ化）、-14LUFS自動音圧＆完パケMIX保存（Wet+Dry+FullMix同時）、直前30秒さかのぼり保存、5秒声質ターゲット診断を開きます。",
                                    "[STAGE & STUDIO HUB] Opens 1-click BGM Vocal Remover (Karaoke), -14 LUFS Auto-Master & FullMix WAV Recorder, 30s Retro Save, and 5s Voice Target AI.");
        return true;
    }

    // 1d-5b. ★ 指が太い人・タッチ操作対応：フッターの「🎯 ワンタップ微調整ドック (ターゲット切替 / ➖ / ➕ / ↺初期)」
    {
        Knob* const kList[15] = {
            &denoiseK, &gate, &lowCut, &mudK,
            &comp2K, &deessK, &presenceK, &warmthK,
            &revMixK, &revSizeK, &delayK, &widthK,
            &inGainK, &outVolK, &makeupK
        };
        Knob* targetK = (lastTouchedKnob != nullptr && lastTouchedKnob->slider.isVisible()) ? lastTouchedKnob : &presenceK;

        if (! padSlotPrevRect.isEmpty() && padSlotPrevRect.expanded (2, 4).contains (pt))
        {
            processor.setPadTargetSlot ((processor.getPadTargetSlot() + 3) % 4);
            overviewHint.clear();
            repaint (overviewHelp);
            return true;
        }
        if (! padSlotNextRect.isEmpty() && padSlotNextRect.expanded (2, 4).contains (pt))
        {
            processor.setPadTargetSlot ((processor.getPadTargetSlot() + 1) % 4);
            overviewHint.clear();
            repaint (overviewHelp);
            return true;
        }
        if (! padSlotCurrRect.isEmpty() && padSlotCurrRect.expanded (2, 4).contains (pt))
        {
            if (processor.getPadTargetSlot() == 1)
                processor.setPadWahAmount (processor.getPadWahAmount() > 0.35f ? 0.0f : 0.72f);
            else
                processor.setPadTargetSlot ((processor.getPadTargetSlot() + 1) % 4);
            overviewHint.clear();
            repaint (overviewHelp);
            return true;
        }
        if (! padAmbRect.isEmpty() && padAmbRect.expanded (2, 4).contains (pt))
        {
            const auto mods = juce::ModifierKeys::getCurrentModifiers();
            if (mods.isPopupMenu() || mods.isShiftDown())
                processor.setPadAmbientMomentary (! processor.getPadAmbientMomentary());
            else
                processor.setPadAmbientActive (! processor.getPadAmbientActive());
            overviewHint.clear();
            repaint (overviewHelp);
            return true;
        }
        if (! padRewriteRect.isEmpty() && padRewriteRect.expanded (2, 4).contains (pt))
        {
            processor.setPadRewriteDelayActive (! processor.getPadRewriteDelayActive());
            overviewHint.clear();
            repaint (overviewHelp);
            return true;
        }
        if (! padPingPongRect.isEmpty() && padPingPongRect.expanded (2, 4).contains (pt))
        {
            processor.setPadPingPongActive (! processor.getPadPingPongActive());
            overviewHint.clear();
            repaint (overviewHelp);
            return true;
        }
        if (! padL3LockRect.isEmpty() && padL3LockRect.expanded (2, 4).contains (pt))
        {
            processor.setPadL3Locked (! processor.getPadL3Locked());
            overviewHint.clear();
            repaint (overviewHelp);
            if (! argonPadRect.isEmpty()) repaint (argonPadRect);
            return true;
        }

        if (! fineMinusRect.isEmpty() && fineMinusRect.expanded (2, 4).contains (pt))
        {
            lastTouchedKnob = targetK;
            targetK->slider.stepByFineIncrement (-1);
            const juce::String nm  = targetK->label.getText().trim();
            const juce::String val = targetK->slider.getTextFromValue (targetK->slider.getValue()).trim();
            overviewHint = language->T ("【🎯 ワンタップ微調整：−1ステップ】「", "[FINE STEP -1] Stepped '")
                         + nm + language->T ("」を ", "' down to ") + val
                         + language->T (" へ少し下げました（太い指でも小さなツマミをドラッグせずに1タップずつ正確に微調整できます）。",
                                        " (fine-tune any knob with 1 tap without delicate dragging).");
            repaint();
            return true;
        }
        if (! finePlusRect.isEmpty() && finePlusRect.expanded (2, 4).contains (pt))
        {
            lastTouchedKnob = targetK;
            targetK->slider.stepByFineIncrement (+1);
            const juce::String nm  = targetK->label.getText().trim();
            const juce::String val = targetK->slider.getTextFromValue (targetK->slider.getValue()).trim();
            overviewHint = language->T ("【🎯 ワンタップ微調整：＋1ステップ】「", "[FINE STEP +1] Stepped '")
                         + nm + language->T ("」を ", "' up to ") + val
                         + language->T (" へ少し上げました（太い指でも小さなツマミをドラッグせずに1タップずつ正確に微調整できます）。",
                                        " (fine-tune any knob with 1 tap without delicate dragging).");
            repaint();
            return true;
        }
        if (! fineResetRect.isEmpty() && fineResetRect.expanded (2, 4).contains (pt))
        {
            lastTouchedKnob = targetK;
            if (targetK->slider.isDoubleClickReturnEnabled())
                targetK->slider.setValue (targetK->slider.getDoubleClickReturnValue(), juce::sendNotificationSync);
            const juce::String nm  = targetK->label.getText().trim();
            const juce::String val = targetK->slider.getTextFromValue (targetK->slider.getValue()).trim();
            overviewHint = language->T ("【↺ 1タップ初期値リセット】「", "[1-TAP DEFAULT RESET] Reset '")
                         + nm + language->T ("」を初期値（", "' to default (") + val
                         + language->T ("）へ戻しました（ダブルタップが苦手な方でも1タップで確実にリセットできます）。",
                                        ") with a single tap.");
            repaint();
            return true;
        }
        if (! fineTargetRect.isEmpty() && fineTargetRect.expanded (2, 4).contains (pt))
        {
            int curIdx = 6; // default presenceK
            for (int i = 0; i < 15; ++i)
                if (kList[i] == targetK) { curIdx = i; break; }
            for (int step = 1; step <= 15; ++step)
            {
                Knob* cand = kList[(curIdx + step) % 15];
                if (cand->slider.isVisible() && cand->slider.isEnabled())
                {
                    lastTouchedKnob = cand;
                    targetK = cand;
                    break;
                }
            }
            const juce::String nm  = targetK->label.getText().trim();
            const juce::String val = targetK->slider.getTextFromValue (targetK->slider.getValue()).trim();
            overviewHint = language->T ("【🎯 微調整ターゲット切替】操作対象を「", "[FINE-TUNE TARGET] Selected '")
                         + nm + " (" + val + ")"
                         + language->T ("」に切り替えました。右隣の [ ➖ ] [ ➕ ] [ ↺初期 ] で1ステップずつ微調整できます（画面上の好きなツマミや名前を直接タップしても選べます）。",
                                        "'. Use [-], [+], and [Reset] next to it, or tap any knob on screen to select it.");
            repaint();
            return true;
        }
    }

    // 1d-6. v5.0/v5.1: フッター右デッキの「🔥サビ盛 ➔ 🤖サビ自動 ➔ OFF」3段階サイクル演出ピル
    if (! chorusPillRect.isEmpty() && chorusPillRect.expanded (2, 4).contains (pt))
    {
        const bool curManual = processor.getChorusBoostMode();
        const bool curAuto   = processor.getAutoChorusMode();
        if (! curManual && ! curAuto)
        {
            processor.setChorusBoostMode (true);
            processor.setAutoChorusMode (false);
            overviewHint = language->T ("【🔥 サビ盛り演出 ON！（常時）】既存のツマミ位置を壊さずに、声の芯(+12%)・高域シルク艶(+18%)・立体ハロー(+22%)・ダブラー厚み・左右ステレオ幅を自動ブーストしました。もう一度押すと「🤖サビ自動検知モード」へ切り替わります。",
                                        "[CHORUS BOOST ON!] Non-destructively boosts Focus (+12%), Silk Air (+18%), 3D Halo (+22%), Doubler, and Stereo Width. Click again for Auto-Chorus Director.");
        }
        else if (curManual)
        {
            processor.setChorusBoostMode (false);
            processor.setAutoChorusMode (true);
            overviewHint = language->T ("【🤖 サビ自動検知（Auto-Chorus Director）ON！】伴奏と歌声の盛り上がりをリアルタイム解析し、サビ突入で自動的にサビ盛りブーストを発動、Aメロに戻ると滑らかに解除します（息継ぎ2.4秒ホールド付き）。再クリックでOFFに戻ります。",
                                        "[AUTO-CHORUS DIRECTOR ON!] Automatically triggers Chorus Boost when BGM & vocal energy reach the chorus, and smoothly returns to verse (2.4s breath hold). Click again to turn OFF.");
        }
        else
        {
            processor.setChorusBoostMode (false);
            processor.setAutoChorusMode (false);
            overviewHint = language->T ("【🔥 サビ盛り / 🤖 サビ自動検知 OFF】通常のAメロ・平歌バランスへ滑らかに戻しました。",
                                        "[CHORUS BOOST / AUTO-CHORUS OFF] Smoothly returned to normal verse vocal balance.");
        }
        repaint();
        return true;
    }


    // 1d-7. v5.0: フッター右デッキの「👏 歌枠・VC盛り上げ 4種ライブSEポン出しパッド」＋「🎵 自作音源カスタムSE 4枠」
    for (int s = 0; s < 4; ++s)
    {
        if (! liveSeRects[(size_t) s].isEmpty() && liveSeRects[(size_t) s].expanded (2, 1).contains (pt))
        {
            static const char* const kSeHintJa[4] = {
                "【👏 ライブSE：拍手歓声】温かみのあるステレオ拍手＆ステージ歓声SEを再生しました（ヘッドホンと配信出力の両方へ流れます。再生中に再クリックで停止）。",
                "【✨ ライブSE：キラキラ登場】華やかなクリスタル・ペンタトニックのキラキラSEを再生しました（歌い出しやMCの場面転換に最適です）。",
                "【🥁 ライブSE：ドラムロール→ジャン！】1.5秒のドラムロールからシンバル＆ブラスコード「ジャン！」が鳴る結果発表SEを再生しました。",
                "【🔔 ライブSE：ステージチャイム】澄んだベル倍音のステージチャイムSEを再生しました。"
            };
            static const char* const kSeHintEn[4] = {
                "[LIVE SE: APPLAUSE] Triggered warm stereo applause & cheering (routed to both headphones and stream output).",
                "[LIVE SE: SPARKLE] Triggered crystal pentatonic chime glissando for magical entrances and transitions.",
                "[LIVE SE: DRUMROLL -> TA-DA!] Triggered 1.5s snare drumroll into a triumphant brass & cymbal hit.",
                "[LIVE SE: STAGE CHIME] Triggered clear harmonic stage bell chime."
            };
            if (processor.getActiveLiveSe() == s)
            {
                processor.stopLiveSe();
                overviewHint = language->T ("【ライブSE 停止】再生中の効果音を停止しました。", "[LIVE SE STOPPED] Stopped sound effect playback.");
            }
            else
            {
                processor.triggerLiveSe (s);
                overviewHint = language->T (kSeHintJa[s], kSeHintEn[s]);
            }
            repaint();
            return true;
        }
        if (! customSeRects[(size_t) s].isEmpty() && customSeRects[(size_t) s].expanded (2, 1).contains (pt))
        {
            const bool rightOrMod = juce::ModifierKeys::currentModifiers.isPopupMenu()
                                 || juce::ModifierKeys::currentModifiers.isShiftDown()
                                 || juce::ModifierKeys::currentModifiers.isCommandDown();
            if (! processor.hasCustomSeLoaded (s))
            {
                overviewHint = language->T ("【🎵 自作SE枠 ", "[CUSTOM SE SLOT ")
                             + juce::String (s + 1)
                             + language->T ("】自分で用意した音源ファイル（.wav / .mp3 / .flac / .ogg / .aiff）を選択してセットします。",
                                            "] Select your own audio file (.wav / .mp3 / .flac / .ogg / .aiff) to assign to this pad.");
                browseCustomSeSlot (s);
            }
            else if (rightOrMod)
            {
                openCustomSeSlotMenu (s, localAreaToGlobal (customSeRects[(size_t) s]));
            }
            else
            {
                if (processor.getActiveLiveSe() == 4 + s)
                {
                    processor.stopLiveSe();
                    overviewHint = language->T ("【自作SE 停止】再生中の自作効果音を停止しました（Shift＋クリックまたは右クリックで別の音源へ入れ替え・消去できます）。",
                                                "[CUSTOM SE STOPPED] Stopped custom sound effect playback (Shift+Click or Right-Click to replace or clear).");
                }
                else
                {
                    processor.triggerLiveSe (4 + s);
                    overviewHint = language->T ("【🎵 自作SE枠 ", "[CUSTOM SE SLOT ")
                                 + juce::String (s + 1) + ": " + processor.getCustomSeTitle (s)
                                 + language->T ("】セットした自作効果音を再生しました（Shift＋クリックまたは右クリックで音源の入れ替え・消去）。",
                                                "] Triggered custom user audio effect (Shift+Click or Right-Click to replace or clear).");
                }
            }
            repaint();
            return true;
        }
    }

    // 1e. Output boost trim. The visible button and this hit-test use the same action.
    if (! levelBadgeRect.isEmpty() && levelBadgeRect.expanded (3, 5).contains (pt))
    {
        trimOverviewOutputLevel();
        return true;
    }

    // 2. Argon Voice DNA ワンタッチターゲット (4種)
    for (int i = 0; i < 4; ++i)
    {
        if (! argonTargetRects[(size_t) i].isEmpty() && argonTargetRects[(size_t) i].expanded (2, 4).contains (pt))
        {
            applyArgonVoiceTarget (i);
            return true;
        }
    }

    // 3. 2D Voice Gravity Orb 1タップリセットピル（★ 太い指でも外してオーブを100%へ暴発させないよう周囲8pxの保護ヒットゾーンを優先判定）
    if (! argonResetRect.isEmpty() && argonResetRect.expanded (8, 8).contains (pt))
    {
        return handleOverviewMouseDoubleClick (argonPadRect.getCentre());
    }

    // 3b. 2D Voice Gravity Orb フィールドのドラッグ開始
    if (! argonPadRect.isEmpty() && argonPadRect.contains (pt))
    {
        argonDragging = 0;
        beginArgonGestures (0);
        handleOverviewMouseDrag (pt);
        return true;
    }

    // 4. Argon Velvet Engine 4本のダイレクトバー (VELVET / FOCUS / SILK / HALO)
    //    ★ 太い指でのタッチ操作でもバー間の隙間（デッドゾーン）で空振りしないよう、
    //       4本全体の領域内で最も中心Y座標が近いバーへ自動スナップする
    if (! argonBarRects[0].isEmpty())
    {
        const auto allBarsArea = argonBarRects[0].getUnion (argonBarRects[3]).expanded (6, 6);
        if (allBarsArea.contains (pt))
        {
            int bestBar = 0;
            int bestDist = std::abs (pt.y - argonBarRects[0].getCentreY());
            for (int i = 1; i < 4; ++i)
            {
                const int d = std::abs (pt.y - argonBarRects[(size_t) i].getCentreY());
                if (d < bestDist)
                {
                    bestDist = d;
                    bestBar  = i;
                }
            }
            argonDragging = bestBar + 1;
            argonDragStartPt = pt;
            beginArgonGestures (argonDragging);

            // ★ 指が太い人・タッチ操作対応：
            //   バー左端のラベル部分（左52px）をタップした時は0%へ暴発させず「-5%微調整ステップ」、
            //   バー右端の％数値部分（右42px）をタップした時は100%へ暴発させず「+5%微調整ステップ」として動作！
            //   そのまま横へ7px以上ドラッグした場合のみ連続スライダー操作へシームレスに移行する。
            const auto& r = argonBarRects[(size_t) bestBar];
            const char* ids[4] = { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" };
            if (pt.x < r.getX() + 52)
            {
                argonBarStepZone = -1;
                if (auto* p = processor.apvts.getParameter (ids[bestBar]))
                {
                    const float curNorm = processor.apvts.getRawParameterValue (ids[bestBar])->load() * 0.01f;
                    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, curNorm - 0.05f));
                }
                argonActiveTarget = -1;
                repaintArgonControls (false, false);
            }
            else if (pt.x > r.getRight() - 42)
            {
                argonBarStepZone = +1;
                if (auto* p = processor.apvts.getParameter (ids[bestBar]))
                {
                    const float curNorm = processor.apvts.getRawParameterValue (ids[bestBar])->load() * 0.01f;
                    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, curNorm + 0.05f));
                }
                argonActiveTarget = -1;
                repaintArgonControls (false, false);
            }
            else
            {
                argonBarStepZone = 0;
                handleOverviewMouseDrag (pt);
            }
            return true;
        }
    }

    // 5. ★ 風景・季節パノラマウィンドウ（左右の中段ビスタ窓）クリックでインタラクティブ水紋・流星・紅葉＆初雪バーストを発火！
    if (oceanStarTheme() && overviewLayoutMode == 0 && ! liteMode)
    {
        const juce::Rectangle<int> leftVista  (tuner.getX(),          tuner.getBottom() + 5,
                                               tuner.getWidth(),      overviewCards[0].getY() - tuner.getBottom() - 10);
        const juce::Rectangle<int> rightVista (overviewOutput.getX(), overviewOutput.getBottom() + 5,
                                               overviewOutput.getWidth(), overviewCards[2].getY() - overviewOutput.getBottom() - 10);
        if (leftVista.contains (pt) || rightVista.contains (pt))
        {
            spawnInteractiveRipple ((float) pt.x, (float) pt.y, 53);
            g_vistaMood = (g_vistaMood + 1) % 3;
            static const char* const kMoodJa[3] = {
                "【✦ インタラクティブ風景窓：HARMONY AURA】クリックした位置から水紋・流星・蛍火・紅葉と初雪が広がり、あなたの声の倍音と共鳴します。",
                "【✦ インタラクティブ風景窓：PRISM CAUSTICS】水面コースティクスと天球のプリズム反射を強調しました。もう一度クリックで表現モードを切り替えられます。",
                "【✦ インタラクティブ風景窓：DEEP RESONANCE】水鏡の32バンド・シンメトリック倍音ファウンテンと残響波紋をフル展開しました。"
            };
            static const char* const kMoodEn[3] = {
                "[INTERACTIVE SOUNDSCAPE: HARMONY AURA] Ripples, shooting stars, fireflies, or autumn leaves & snow bloom from your touch and resonate with your voice.",
                "[INTERACTIVE SOUNDSCAPE: PRISM CAUSTICS] Enhanced water caustics and celestial prism reflections. Click again to cycle visual resonance modes.",
                "[INTERACTIVE SOUNDSCAPE: DEEP RESONANCE] Full 32-band symmetrical water-mirror harmonic fountain and deep spatial ripples."
            };
            overviewHint = language->T (kMoodJa[g_vistaMood], kMoodEn[g_vistaMood]);
            repaint();
            return true;
        }
    }

    return false;
}

void VocalGzzioContent::handleOverviewMouseDrag (juce::Point<int> pt)
{
    if (argonDragging == 0 && ! argonPadRect.isEmpty())
    {
        const float nx = (float) (pt.x - argonPadRect.getX()) / (float) juce::jmax (1, argonPadRect.getWidth());
        const float ny = (float) (pt.y - argonPadRect.getY()) / (float) juce::jmax (1, argonPadRect.getHeight());
        applyArgonOrbFromXY (nx, ny);
    }
    else if (argonDragging >= 1 && argonDragging <= 4)
    {
        const int idx = argonDragging - 1;
        const auto& r = argonBarRects[(size_t) idx];
        if (! r.isEmpty())
        {
            if (argonBarStepZone != 0)
            {
                if (std::abs (pt.x - argonDragStartPt.x) < 7)
                    return; // タップ時の微かな指揺れでは ±5% ステップ結果を維持する
                argonBarStepZone = 0;
            }
            const float norm = juce::jlimit (0.0f, 1.0f, (float) (pt.x - r.getX()) / (float) juce::jmax (1, r.getWidth()));
            const char* ids[4] = { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" };
            if (auto* p = processor.apvts.getParameter (ids[idx]))
            {
                if (! argonGestureActive) p->beginChangeGesture();
                p->setValueNotifyingHost (norm);
                if (! argonGestureActive) p->endChangeGesture();
            }
            argonActiveTarget = -1;
            repaintArgonControls (false, false);
        }
    }
}

// 総合画面は同じパラメータ部品を使う。表示の切り替えで音を変えない。
void VocalGzzioContent::initialiseOverview()
{
    lastTouchedKnob = &presenceK;
    srcModeBox.setComponentID ("sourceMode");
    learnButton.setComponentID ("learnNoise");
    relearnBtn.setComponentID ("autoLearnNoise");
    autoSetupButton.setComponentID ("autoSetup");
    songSetupButton.setComponentID ("songSetup");
    resetButton.setComponentID ("resetAll");
    abA.setComponentID ("abSlotA");
    abB.setComponentID ("abSlotB");
    abCopy.setComponentID ("abCopy");
    crushBtn.setComponentID ("crushGuard");
    seqOnButton.setComponentID ("smartEqPower");
    atOnButton.setComponentID ("pitchFixPower");
    jnOnButton.setComponentID ("unisonPower");
    vcOnButton.setComponentID ("voiceFxPower");
    revTypeBox.setComponentID ("reverbType");
    tempoFitButton.setComponentID ("tempoFit");
    sessionButton.setComponentID ("sessionMode");
    checkupButton.setComponentID ("openCheckup");
    miniBarButton.setComponentID ("openMiniBar");
    overviewNoiseStatus.setComponentID ("noiseStatus");
    overviewNoiseStatus.getProperties().set ("fontH", 13.0);
    overviewNoiseStatus.setJustificationType (juce::Justification::centredLeft);
    addChildComponent (overviewNoiseStatus);
    dnClearButton.setComponentID ("clearNoise");
    finishPresetBox.setComponentID ("finishPreset");
    finishPresetBox.setTooltip (language->T ("目的から仕上がりを選びます。クリックするとプリセット・パレットが開き、カーソルを合わせるだけで選ぶ前に説明と音作りレシピを確認できます。", "Choose a complete tone, dynamics and ambience recipe. Click to open the Preset Palette and hover over any card to inspect its description and recipe before selecting."));
    addChildComponent (finishPresetBox);
    finishPresetBox.onShowPalette = [this] { openPresetPalette (0, finishPresetBox.getBounds(), false); };
    finishPresetBox.onChange = [this]
    {
        const int index = finishPresetBox.getSelectedId() - 1;
        if (index < 0 || index >= gzzio::kNumFinishPresets) return;
        gzzio::applyFinishPreset (index, [this] (const char* id, float value)
        {
            if (auto* p = processor.apvts.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (value));
                p->endChangeGesture();
            }
        });
        finishPresetIndex = index;
        processor.setUiStateProperty ("finish_preset", index);
        // v8.3.0: プリセット切替で勝手に「歌うま補正」や「語尾ビブラート」をONにしない（足し算方式）
        syncArgonOrbFromParams();
        syncQuickAssistButtons();
        overviewHint = juce::String::fromUTF8 (language->english ? gzzio::kFinishPresets[index].descEn : gzzio::kFinishPresets[index].desc);
        repaint();
    };
    finishPresetIndex = (int) processor.getUiStateProperty ("finish_preset", -1);
    for (auto* button : { &overviewDetails, &overviewReturn, &overviewPitch, &reverbPower, &overviewOutputTrim })
        styleButton (*button);
    overviewDetails.setComponentID ("openDetails");
    overviewReturn.setComponentID ("openOverview");
    overviewPitch.setComponentID ("openPitch");
    reverbPower.setComponentID ("reverbPower");
    overviewOutputTrim.setComponentID ("trimOutputBoost");
    overviewOutputTrim.getProperties().set ("fontH", 14.0);
    overviewOutputTrim.onClick = [this] { trimOverviewOutputLevel(); };
    reverbPower.setClickingTogglesState (true);
    reverbPowerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
        (processor.apvts, "revon", reverbPower);
    overviewDetails.onClick = [this] { setOverview (false); };
    overviewReturn.onClick = [this]
    {
        const int legId = processor.getLegacyVersionId();
        if (legId > 0)
        {
            const auto& sp = getLegacyVersionSpec (legId);
            if (sp.pageMode == 0)
            {
                setOverview (true);
                setOverviewLayoutMode (sp.ovLayout, false);
            }
            else
            {
                applyLegacyVersion (legId, processor.getLegacyEcoGate());
            }
            return;
        }
        setOverview (true);
    };
    overviewPitch.onClick = [this]
    {
        focusMode = true;
        pathRail.focusBtn.setToggleState (true, juce::dontSendNotification);
        focusModule = gz::ModuleChain::Henshin;
        pathRail.setSelected (focusModule);
        processor.setUiStateProperty ("ui_focus_mod", focusModule);
        focusTipText = {};
        setOverview (false);
    };
    for (int i = 0; i < 3; ++i)
    {
        auto& power = overviewSectionPower[(size_t) i];
        styleButton (power);
        power.setClickingTogglesState (true);
        power.setComponentID ("overviewPower" + juce::String (i));
        power.onClick = [this, i]
        {
            const bool enabled = overviewSectionPower[(size_t) i].getToggleState();
            for (const char* id : overviewModules (i))
                if (auto* p = processor.apvts.getParameter (id))
                { p->beginChangeGesture(); p->setValueNotifyingHost (enabled ? 1.0f : 0.0f); p->endChangeGesture(); }
            updateOverviewState();
        };
        styleButton (overviewMore[(size_t) i]);
        overviewMore[(size_t) i].setComponentID ("overviewMore" + juce::String (i));
        overviewMore[(size_t) i].onClick = [this, i]
        {
            focusMode = true;
            pathRail.focusBtn.setToggleState (true, juce::dontSendNotification);
            focusModule = (i == 0 ? gz::ModuleChain::Souji : i == 1 ? gz::ModuleChain::Neiro : gz::ModuleChain::Hirogari);
            pathRail.setSelected (focusModule);
            processor.setUiStateProperty ("ui_focus_mod", focusModule);
            focusTipText = {};
            setOverview (false);
        };
    }
    for (auto* hk : { &denoiseK, &comp2K, &presenceK, &revMixK, &makeupK, &outVolK })
        hk->slider.getProperties().set ("heroKnob", true);
    addChildComponent (overviewCompare);
    overviewCompare.setComponentID ("compareOriginal");
    overviewCompare.onDown = [this] { processor.compareBypass.store (true); repaint(); };
    overviewCompare.onUp = [this] { processor.compareBypass.store (false); repaint(); };
    syncArgonOrbFromParams();
    refreshOverviewText();
}

void VocalGzzioContent::setOverview (bool on)
{
    if (! on)
        restoreOverviewVisibility();
    overviewEnabled = on;
    if (on) { advancedMode = true; focusMode = false; }
    if (onUiStateChange) onUiStateChange ("ui_overview", on ? 1 : 0);
    refreshOverviewText();
    applyModeVisibility();
    if (isOverview())
    {
        updateOverviewVisibility();
        resizedOverview();
    }
    else
    {
        resized();
    }
    repaint();
}

void VocalGzzioContent::restoreOverviewVisibility()
{
    for (const auto& item : overviewOldVisibility)
        if (auto* component = item.first.getComponent()) component->setVisible (item.second);
    overviewOldVisibility.clear();
    for (auto* k : { &inGainK, &outVolK, &makeupK, &denoiseK, &gate, &lowCut, &mudK,
                     &comp2K, &deessK, &presenceK, &airK, &warmthK, &resK,
                     &revMixK, &revSizeK, &delayK, &widthK })
    {
        k->slider.setEnabled (true);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 20);
        k->label.setAlpha (1.0f);
    }
    outVolK.slider.setVisible (false);
    outVolK.label.setVisible (false);
    for (auto* c : std::initializer_list<juce::Component*> { &finishPresetBox, &overviewDetails, &overviewCompare,
                     &overviewNoiseStatus, &miniBarButton,
                     &overviewPitch, &overviewOutputTrim, &overviewMore[0], &overviewMore[1], &overviewMore[2],
                     &overviewSectionPower[0], &overviewSectionPower[1], &overviewSectionPower[2] })
        c->setVisible (false);
}

void VocalGzzioContent::updateOverviewVisibility()
{
    if (! isOverview()) return;
    if (overviewOldVisibility.empty())
        for (auto* c : getChildren())
            if (dynamic_cast<juce::CallOutBox*> (c) == nullptr)
                overviewOldVisibility.emplace_back (c, c->isVisible());
    for (auto* c : getChildren())
        if (dynamic_cast<juce::CallOutBox*> (c) == nullptr) c->setVisible (false);
    if (overviewLayoutMode == 4)
    {
        overviewReturn.setVisible (false);
        return;
    }
    for (auto* c : { (juce::Component*) &finishPresetBox, (juce::Component*) &srcModeBox,
         (juce::Component*) &overviewDetails, (juce::Component*) &overviewCompare,
         (juce::Component*) &overviewPitch, (juce::Component*) &overviewOutputTrim, (juce::Component*) &sizePopBtn,
         (juce::Component*) &checkupButton, (juce::Component*) &miniBarButton,
         (juce::Component*) &autoSetupButton, (juce::Component*) &songSetupButton,
         (juce::Component*) &resetButton,
         (juce::Component*) &crushBtn, (juce::Component*) &seqOnButton,
         (juce::Component*) &atOnButton, (juce::Component*) &jnOnButton, (juce::Component*) &vcOnButton,
         (juce::Component*) &tempoFitButton, (juce::Component*) &sessionButton,
         (juce::Component*) &tuningPopBtn, (juce::Component*) &saveButton,
         (juce::Component*) &loadButton, (juce::Component*) &abA, (juce::Component*) &abB,
         (juce::Component*) &abCopy, (juce::Component*) &tuner, (juce::Component*) &eqGraph,
         (juce::Component*) &learnButton, (juce::Component*) &relearnBtn,
         (juce::Component*) &overviewNoiseStatus,
         (juce::Component*) &reverbPower, (juce::Component*) &revTypeBox,
         (juce::Component*) &overviewMore[0], (juce::Component*) &overviewMore[1],
         (juce::Component*) &overviewMore[2] }) c->setVisible (true);
    for (auto* k : { &inGainK, &denoiseK, &gate, &lowCut, &mudK,
                     &comp2K, &deessK, &presenceK, &warmthK,
                     &revMixK, &revSizeK, &delayK, &widthK })
    {
        k->slider.setVisible (true);
        k->label.setVisible (true);
    }
    for (auto* lamp : { &lampDn, &lampGate, &lampDs, &lampDly }) lamp->btn.setVisible (true);
    for (auto& power : overviewSectionPower) power.setVisible (true);
    applyUseModeMask();
    // ★ かんたん3ステップスタイル(accessMode == 2)では、使用頻度の低い2段目サブスイッチを隠して迷わず操作できるようにする
    if (accessMode == 2)
    {
        for (auto* sub : { (juce::Component*) &jnOnButton, (juce::Component*) &vcOnButton,
                           (juce::Component*) &tempoFitButton })
            sub->setVisible (false);
    }

    // 🕰️ v4.0.0 / v4.3.3 初代・3ステップ総合画面再現 (v4.2.0_overview.png / v4.3.3_overview.png 完全一致)
    const int eraNow = processor.getActiveUiEra();
    const bool isClassicV4 = (eraNow <= 433 && ! showAllKnobs);
    outVolK.slider.setVisible (! isClassicV4);
    outVolK.label .setVisible (! isClassicV4);
    makeupK.slider.setVisible (isClassicV4);
    makeupK.label .setVisible (isClassicV4);
    if (isClassicV4)
    {
        for (auto* c : { (juce::Component*) &autoSetupButton, (juce::Component*) &songSetupButton,
                         (juce::Component*) &resetButton, (juce::Component*) &checkupButton,
                         (juce::Component*) &miniBarButton,
                         (juce::Component*) &overviewOutputTrim,
                         (juce::Component*) &crushBtn, (juce::Component*) &seqOnButton,
                         (juce::Component*) &atOnButton, (juce::Component*) &jnOnButton, (juce::Component*) &vcOnButton,
                         (juce::Component*) &tempoFitButton })
            c->setVisible (false);
        sessionButton.setVisible (true);
        if (eraNow <= 400)
        {
            overviewNoiseStatus.setVisible (false);
            dnClearButton.setVisible (false);
        }
    }

    overviewReturn.setVisible (false);
    updateOverviewState();
}

void VocalGzzioContent::trimOverviewOutputLevel()
{
    const float inLevel = processor.getInputLevel();
    const float outLevel = processor.getOutputLevel();
    const float curMakeup = processor.apvts.getRawParameterValue ("makeup")->load();
    const float curOutVol = processor.getOutputVolumePct();
    const float inDb = juce::Decibels::gainToDecibels (inLevel, -60.0f);
    const float outDb = juce::Decibels::gainToDecibels (outLevel, -60.0f);
    // This is a conservative trim of the existing boost, not a loudness meter or limiter.
    if (! std::isfinite (inLevel) || ! std::isfinite (outLevel) || inDb <= -52.0f || outDb <= -52.0f)
        overviewHint = language->T ("音を確認できないため、出力音量は変えていません。普段の大きさで声を出してから押してください。",
                                    "No usable input was detected; output gain is unchanged. Sing or speak at your normal level, then press again.");
    else if (outDb <= -14.0f)
        overviewHint = language->T ("現在の出力ピークでは増幅を下げる必要がないため、音量は変えていません。小さな音を自動で持ち上げる機能ではありません。",
                                    "The current output peak does not need less boost, so gain is unchanged. This control never raises quiet signals.");
    else if (curMakeup <= 0.05f && curOutVol > 100.5f)
    {
        const float factor = juce::Decibels::decibelsToGain (- (outDb + 14.0f));
        const float nextVol = std::round (juce::jlimit (100.0f, curOutVol, curOutVol * factor));
        processor.setOutputVolumePct (nextVol);
        outVolK.slider.setValue ((double) nextVol, juce::dontSendNotification);
        if (nextVol <= 100.5f)
            overviewHint = language->T ("最終音量の追加ブーストを標準の100%まで下げました。それでも大きいときは入力音量を下げてください。",
                                        "Final volume boost is back at 100%. If the signal is still too loud, lower the input gain.");
        else
            overviewHint = language->T ("現在のピークを目安に、最終音量の追加ブーストだけを下げました。歌や会話を続けてメーターを確認してください。",
                                        "Reduced final volume boost using the current peak as a guide. Keep singing or speaking and check the meter.");
    }
    else
    {
        const auto range = processor.apvts.getParameterRange ("makeup");
        const float nextMakeup = range.snapToLegalValue (juce::jlimit (range.start, curMakeup, curMakeup - (outDb + 14.0f)));
        if (auto* p = processor.apvts.getParameter ("makeup"))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (range.convertTo0to1 (nextMakeup));
            p->endChangeGesture();
        }
        if (nextMakeup <= range.start + 0.05f)
            overviewHint = language->T ("出力の追加増幅を0 dBまで下げました。それでも大きいときは入力音量を下げてください。音割れを防ぐリミッターではありません。",
                                        "Output boost is at 0 dB. If the signal is still too loud, lower the input gain. This is not a clipping limiter.");
        else
            overviewHint = language->T ("現在のピークを目安に、出力の追加増幅だけを下げました。歌や会話を続けてメーターを確認してください。平均音量を測る機能ではありません。",
                                        "Reduced output boost using the current peak as a guide. Keep singing or speaking and check the meter. This is not a loudness measurement.");
    }
    repaint();
}

juce::String VocalGzzioContent::overviewHelpAt (juce::Point<int> pt) const
{
    if (! argonResetRect.isEmpty() && argonResetRect.contains (pt))
        return language->T ("【↺ 2Dオーブ 1タップリセット】クリック／タップすると、2Dオーブと4つの効果（倍音・声芯・空気感・立体）を1タップで0%にリセットします（タブレット・タッチ操作対応）。",
                            "[1-Tap Orb Reset] Resets the 2D Orb and all four Argon effects (Velvet, Focus, Silk, Halo) to 0% with a single tap.");
    if (argonPadRect.contains (pt))
        return language->T ("丸を左へ動かすと温かく、右で明るく、下で広がる声になります。4本のバーも連動します。右上の[↺ 0%]またはダブルクリックで4つの効果を0%に戻します。",
                            "Drag the orb left for warmth, right for air, and down for stereo space. The four bars follow it. Tap [↺ 0%] or double-click to reset the four effects to 0%.");
    const char* ja[] = {
        "声の温かさと厚みを足します。上げすぎて濁ったら下げます。左右にドラッグで量を調整し、ダブルクリックで0%に戻します。",
        "言葉の芯を前に出します。伴奏に埋もれる声は少し上げ、硬く感じたら下げます。左右にドラッグで調整、ダブルクリックで0%に戻します。",
        "声の高音に明るさを足します。サー音やサ行が目立つ場合は下げます。左右にドラッグで調整、ダブルクリックで0%に戻します。",
        "声の左右への広がりを足します。ステレオで聴き比べてください。左右にドラッグで調整、ダブルクリックで0%に戻します。リバーブとは別の効果です。"
    };
    const char* en[] = {
        "Adds vocal warmth and body. Reduce it if the voice gets muddy. Drag horizontally to adjust; double-click resets to 0%.",
        "Brings vocal articulation forward. Raise gently to cut through accompaniment; reduce if it sounds hard. Drag to adjust; double-click resets to 0%.",
        "Adds high-frequency air. Reduce it if hiss or sibilance becomes prominent. Drag to adjust; double-click resets to 0%.",
        "Adds stereo width around the voice. Compare using stereo playback. Drag to adjust; double-click resets to 0%. This is separate from reverb."
    };
    for (size_t i = 0; i < argonBarRects.size(); ++i)
        if (argonBarRects[i].contains (pt)) return language->T (ja[i], en[i]);
    for (const auto& rect : argonTargetRects)
        if (rect.contains (pt))
            return language->T ("声の仕上がりをまとめて切り替えます。4つの効果と音色・圧縮・残響が変わります。入力音量とノイズ除去の設定は保ちます。",
                                "Chooses a vocal character, changing the four effects, tone, compression and reverb. Input gain and noise reduction settings are preserved.");
    if (! overviewUpdateRect.isEmpty() && overviewUpdateRect.contains (pt))
        return language->T ("【🆙 新しいアップデートあり】クリックするとブラウザで VocalGzzio 公式リリースページを開きます（「文字・見た目」から起動時チェックのON/OFFも切り替えられます）。",
                            "[UPDATE AVAILABLE] Click to open the official VocalGzzio release page in your browser (startup check can be toggled in Text & Theme).");
    if (! ioExprRect.isEmpty() && ioExprRect.contains (pt))
        return language->T ("【🎵 声量幅（ダイナミクス）切替】クリックするたびに「🎵標準バランス ➔ 🎤声量幅:10割!（全力で歌った10割の声量が頭打ちせず伸びやかに出る歌枠・レコーディング向け） ➔ 📻一定キープ（小声も大きい声も聴きやすい音量に揃える雑談向け）」を切り替えます。",
                            "[VOCAL DYNAMICS RANGE] Click to cycle: Balanced -> Full 100% Expression! (full-power 100% singing comes through naturally without ceiling squash) -> Steady Level (even broadcast volume).");
    if (! ioMonMuteRect.isEmpty() && ioMonMuteRect.contains (pt))
        return language->T ("【🎧 返し音: ON ⇄ 返しミュート】スタンドアロン起動時に、自分のヘッドホンへの返し音だけを1クリックでON/OFFします（配信出力・録音はそのまま継続）。ピッチ補正時に自分の生声やオーディオIFのダイレクトモニターと混ざって聴こえる時は「返しミュート」にしてください。",
                            "[SELF-MONITOR ON / MUTE] One-click mute for local headphone monitoring in Standalone while keeping Stream Out and recording active. Mute if your raw voice or Direct Monitor mixes with pitch correction.");
    if (routePillRect.contains (pt) || ioInMonoRect.contains (pt))
        return language->T ("【🎤 入力・出力 モノラル／ステレオ設定】マイク入力をモノラル（自動中央寄せ／入力1モノラル／入力2モノラル／1+2合成モノラル）またはステレオに切り替え、出力のモノラル／ステレオも設定します。",
                            "[INPUT / OUTPUT MONO & STEREO] Switch mic input between Mono (Auto, Input 1, Input 2, Sum 1+2) and Stereo, and toggle Mono/Stereo output.");
    if (ioOutMonoRect.contains (pt))
        return language->T ("【🔊 出力: モノラル ⇄ ステレオ切替】クリックすると、出力音声を「モノラル（左右同一 L=R）」と「ステレオ（立体）」の間で1クリックで切り替えます。",
                            "[OUTPUT: MONO / STEREO] Click to toggle output audio between Mono (identical L=R) and Stereo.");
    if (streamPillRect.contains (pt))
        return language->T ("ASIOで自分の声を聴きながら外部仮想ケーブル（VB-CABLE / Yamaha SYNCROOM Driver 等）へ処理後の声を同時に流すほか、OBS標準VST3直接読込・オーディオIF内蔵ループバックの連携ガイドを開きます。",
                            "Simultaneously streams processed audio to external virtual cables (VB-CABLE / Yamaha SYNCROOM Driver) while on ASIO, and opens the OBS VST3 / Loopback connection guide.");
    if (! latBadgeArea.isEmpty() && latBadgeArea.contains (pt))
        return language->T ("【⚡ DAWリアルタイム負荷＆音途切れ診断・超低負荷モード】VocalGzzio単体のDSP負荷（%）とDAW/ASIO側のバッファ途切れをリアルタイム監視します。クリックするとREAPER等での録音・複数トラック同時アーム時に最適な「⚡DAWライブ超低負荷モード」をワンタッチ切替します。",
                            "[DAW REAL-TIME CPU & DROPOUT MONITOR / LIVE ECO] Monitors VocalGzzio DSP peak load (%) vs DAW/ASIO host buffer dropouts. Click to toggle DAW Live Ultra-Low-CPU Mode for multi-track low-buffer recording.");
    if (juce::Rectangle<int> (20, 10, 212, 50).contains (pt))
        return language->T ("【歴代バージョン呼び出し（バックナンバー全34世代）＆追加遅延表示】クリックすると初代v1.0.0〜最新v7.0.0までの全34世代をいつでも呼び出せ、当時のUIのまま動作します。",
                            "[LEGACY VERSION TIME MACHINE & LATENCY] Click to recall any of the 34 generations from v1.0.0 to v7.0.0 in its authentic historical UI.");
    if (talkPillRect.contains (pt))
        return language->T ("【歌枠⇄雑談MC 瞬間切替】クリックすると歌設定（残響・エコー・ハモリ・広がり）を一切壊さず一時ミュートし、曲間のトークでもお風呂場にならないクリアなMC声へワンタッチで切り替えます。",
                            "[Singing / MC Talk Toggle] Non-destructively mutes reverb, echo, harmony, and stereo width for clean between-song MC talk while preserving 100% of your singing settings for instant return.");
    if (loopPillRect.contains (pt))
        return language->T ("【5秒録音・手放し試聴ルーパー】1回押すとマイクの素の声を5秒間録音し、直後から自動ループ再生します。骨伝導のない客観的な自分の声を聴きながら、両手で仕上がりや2Dオーブ・原音比較を追い込めます。",
                            "[5s Quick Audition Looper] Click once to record 5 seconds of your dry voice, then automatically loop it through the DSP chain so you can tweak settings and compare raw vs. processed hands-free.");
    if (coughPillRect.contains (pt))
        return language->T ("【😷 咳払い・くしゃみ瞬間ミュート】リバーブやディレイへ入る手前でマイクを8ms滑らかに無音遮断します。ポップノイズも残響の鳴り残りもゼロで、BGM再生は止めずに咳払いだけを隠せます。",
                            "[Cough Instant Mute] Smoothly mutes microphone input in 8ms before reverb/delay with zero pop noise or reverb tail while keeping BGM playing.");
    if (stagePillRect.contains (pt))
        return language->T ("【🎵 BGM・カラオケ化・完パケ録音・声質ターゲット診断】1クリック伴奏ボーカル除去（原曲カラオケ化）、-14LUFS自動音圧マスタリング＆完パケMIX同時保存（Wet+Dry+FullMix）、直前30秒さかのぼり保存、5秒声質ターゲット診断を開きます。",
                            "[BGM / Vocal Remover / -14 LUFS FullMix Recorder / Voice AI] Opens 1-click BGM Vocal Remover, -14 LUFS Auto-Master & FullMix WAV Recorder, 30s Retro Save, and 5s Voice Target AI.");
    if (! fineTargetRect.isEmpty() && fineTargetRect.contains (pt))
        return language->T ("【🎯 微調整ターゲット切替】現在選択中のツマミ名と数値です。ここをタップすると次のツマミへ順送りでき、画面上の好きなツマミや名前を直接タップしても選択できます。",
                            "[Fine-Tune Target] Shows the currently selected knob and value. Tap here to cycle to the next knob, or tap any knob on screen to select it.");
    if (! fineMinusRect.isEmpty() && fineMinusRect.contains (pt))
        return language->T ("【➖ 1ステップ下げる】選択中のツマミを1ステップ（0.5dB / 2% / 5Hz）だけ下げます。太い指で小さなツマミを繊細にドラッグしなくても、1タップずつ正確に微調整できます。",
                            "[Step Down (-)] Decreases the selected knob by 1 fine step (0.5 dB / 2% / 5 Hz) with a single tap.");
    if (! finePlusRect.isEmpty() && finePlusRect.contains (pt))
        return language->T ("【➕ 1ステップ上げる】選択中のツマミを1ステップ（0.5dB / 2% / 5Hz）だけ上げます。太い指で小さなツマミを繊細にドラッグしなくても、1タップずつ正確に微調整できます。",
                            "[Step Up (+)] Increases the selected knob by 1 fine step (0.5 dB / 2% / 5 Hz) with a single tap.");
    if (! fineResetRect.isEmpty() && fineResetRect.contains (pt))
        return language->T ("【↺ 1タップ初期値リセット】選択中のツマミを1タップで初期値へ戻します。太い指でダブルタップが効きにくい場合でも確実にリセットできます。",
                            "[1-Tap Reset] Resets the selected knob to its default value with a single tap.");
    if (chorusPillRect.contains (pt))
        return language->T ("【🔥 サビ1クリック演出 ⇄ 🤖 サビ自動検知 (Chorus Boost / Auto-Chorus Director)】クリックするたびに「🔥サビ盛ON（常時） ➔ 🤖サビ自動検知（伴奏と声の盛り上がりで自動発動） ➔ OFF」を切り替えます。",
                            "[1-Click Chorus Boost / Auto-Chorus Director] Click to cycle: Manual Chorus Boost ON -> Auto-Chorus Director (auto-triggers on chorus energy) -> OFF.");
    for (size_t s = 0; s < liveSeRects.size(); ++s)
        if (! liveSeRects[s].isEmpty() && liveSeRects[s].contains (pt))
            return language->T ("【👏 歌枠・VC盛り上げ ライブSEポン出しパッド】クリックすると拍手歓声・キラキラ・ドラムロール・チャイムの効果音を即座に再生し、自分の耳と配信出力の両方へ届けます。",
                                "[Live SE Trigger Pads] Instantly plays Applause, Sparkle, Drumroll, or Chime sound effects to both your headphones and the stream output.");
    for (size_t s = 0; s < customSeRects.size(); ++s)
        if (! customSeRects[s].isEmpty() && customSeRects[s].contains (pt))
            return language->T ("【🎵 自作音源カスタムSE 4枠ポン出しパッド】自分で用意した音声ファイル（.wav / .mp3 / .flac / .ogg / .aiff）を4枠までセットしてポン出しできます。未設定時はクリックでファイル選択、設定後はクリックで再生（Shift＋クリックまたは右クリックで入れ替え・消去）します。",
                                "[Custom User SE 4 Trigger Pads] Load up to 4 of your own audio files (.wav / .mp3 / .flac / .ogg / .aiff). Click when empty to load a file; click when loaded to trigger/stop playback (Shift+Click or Right-Click to replace/clear).");
    if (juce::Rectangle<int> (24, 72, 86, 40).contains (pt))
        return language->T ("【🎛 3軸直交プリセット・マトリクス（全60種）】クリックすると「①声質・発声・悩み補正（男女共通20種）× ②マイク・収録環境補正（20種）× ③音楽ジャンル・サブジャンル（アニソン4系統・ボカロ2系統・ロック3系統・バラード・R&B・ラップ・演歌・ASMR等20種）」を自由に組み合わせて呼び出せます。",
                            "[3-Axis Orthogonal Preset Matrix (60 Presets)] Click to combine Axis 1: Voice & Phonation (20) x Axis 2: Mic & Room (20) x Axis 3: Musical Genre & Sub-Genre (20).");
    if (! prismPillRect.isEmpty() && prismPillRect.contains (pt))
        return language->T ("【◆ Mastering Prism（最先端マスタリング密度＆統合コンソール）】クリックまたはホイール回転で「Auto連動 ➔ Inflator濃密倍音 ➔ Rear-Bus芯圧 ➔ Prism極致 ➔ Grammy統合コンソール」を切り替えます。",
                            "[Mastering Prism Engine] Click or scroll wheel to cycle: Auto Prism -> Inflator Density -> Rear-Bus Authority -> Prism MAX -> Grammy Unified Console.");
    if (! jpopPolishPillRect.isEmpty() && jpopPolishPillRect.contains (pt))
        return language->T ("【✨ J-Pop 完パケ艶＆喉締めオートリリーフ】クリックまたはホイール回転で「艶補正: OFF ➔ ✨艶: 歌枠自然 ➔ ✨艶: 完パケ極」を切り替えます。1.08kHz鼻声イキミ＆3.88kHz高音耳痛を動的に引き算し、母音発声中のみ2.95kHz抜け＆11.5kHzシルク艶を添えます。",
                            "[J-Pop Auto Polish & Throat-Strain Relief] Click or scroll wheel to cycle: OFF -> Natural Polish -> Master Polish. Dynamically relieves 1.08kHz/3.88kHz strain while boosting 2.95kHz focus & 11.5kHz silk air on voiced vowels.");
    if (! micSafuPillRect.isEmpty() && micSafuPillRect.contains (pt))
        return language->T ("【マイク劣化・パリパリ／サフー修復（追加遅延0.0ms）】クリックまたはホイール回転で「劣化修復: OFF ➔ 劣化修復: 標準 ➔ 劣化修復: 強力」を切り替えます。発声中のカプセル湿気パリパリ・チリチリ放電音、劣化した風防スポンジのサフー共鳴尾、スピーカー擦れ歪みを除去し、日本語の「さ・ふ・息継ぎ」は100%保護します。",
                            "[Broken-Mic Crackle & Safu Repair (0.0ms Latency)] Click or scroll wheel to cycle: OFF -> Mic Fix: Auto -> Mic Fix: Deep. Suppresses mid-vowel capsule crackle bursts, degraded sponge chuffing tails, and rub-and-buzz while keeping sibilants and breaths intact.");
    if (! overviewKeyPillRect.isEmpty() && overviewKeyPillRect.contains (pt))
        return language->T ("【曲キー・スケール直結セレクター】クリックすると「半音階（全曲自動）」「メジャー／マイナー全24キー」「8秒キー自動検出」をその場で選べます。ピッチ補正とハモリのスケールが同時連動します。",
                            "[Song Key & Scale Selector] Click to choose Chromatic (auto-fit), any of the 24 Major/Minor keys, or 8s Auto-Key Scan for Pitch Correction and Harmony.");
    for (size_t c = 0; c < coutureSwatchRects.size(); ++c)
        if (! coutureSwatchRects[c].isEmpty() && coutureSwatchRects[c].contains (pt))
            return language->T ("クチュール・コスメ5色のカラーバリエーション（01ロゼ／02アイシーラベンダー／03ノワールロリータ／04ティファニーミント／05ハニーピーチ）をワンタッチで切り替えます。",
                                "Switches between the 5 Couture Cosmetics colorways (01 Rose, 02 Lilac, 03 Noir, 04 Mint, 05 Peach) with a single click.");
    return {};
}

void VocalGzzioContent::updateOverviewState()
{
    auto active = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load() > 0.5f; };
    const bool learned = processor.isDenoiseLearned();
    const bool learning = processor.isDenoiseLearning();
    const bool enabled = active ("mod_souji") && active ("dn_on");
    const int amount = juce::roundToInt (processor.apvts.getRawParameterValue ("denoise")->load());
    const auto measured = learned ? language->T ("学習済", "Learned") : language->T ("自動", "Auto");
    juce::String aiPat  = processor.getDenoisePatternBadge (language->english);
    if (! knobInnerArtOn && aiPat.isNotEmpty() && aiPat[0] > 0x2600 && aiPat[0] < 0x3000)
        aiPat = aiPat.substring (1).trimStart();
    else if (! knobInnerArtOn && aiPat.length() >= 2 && (juce::uint32) aiPat[0] >= 0x1F000)
        aiPat = aiPat.substring (1).trimStart();
    const float hClean  = processor.getDenoiseHarmonicCleanDb();
    const auto status = learning ? language->T ("測定中：声を出さないで", "Learning: stay quiet")
                      : ! enabled ? measured + language->T (" ／ ノイズ除去は切", " / Reduction OFF")
                      : measured + " " + aiPat + " " + juce::String (amount) + "%"
                        + (hClean >= 0.6f ? (" (-" + juce::String (hClean, 1) + "dB)") : juce::String());
    overviewNoiseStatus.setMinimumHorizontalScale (0.72f);
    if (overviewNoiseStatus.getText() != status)
        overviewNoiseStatus.setText (status, juce::dontSendNotification);
    if (dnClearButton.isVisible() != learned)
        dnClearButton.setVisible (learned);
    const auto nsColWant = ! enabled || amount == 0 ? Palette::yellow : Palette::inkSoft;
    if (overviewNoiseStatus.findColour (juce::Label::textColourId) != nsColWant)
        overviewNoiseStatus.setColour (juce::Label::textColourId, nsColWant);
    const auto help = language->learn_tip() + "\n" + language->T ("測定だけでは除去量は変わりません。処理を入れ、ノイズ除去を20〜40%から上げて聴き比べてください。", "Learning does not change the amount. Enable processing, then start noise reduction at 20-40% and compare.");
    if (overviewNoiseStatus.getTooltip() != help)
        overviewNoiseStatus.setTooltip (help);
    const float curOutVolPct = processor.getOutputVolumePct();
    if (! outVolK.slider.isMouseButtonDown()
        && std::abs ((float) outVolK.slider.getValue() - curOutVolPct) > 0.25f)
    {
        outVolK.slider.setValue ((double) curOutVolPct, juce::dontSendNotification);
    }
    const bool canTrim = processor.getInputLevel() > juce::Decibels::decibelsToGain (-52.0f)
                     && processor.getOutputLevel() > juce::Decibels::decibelsToGain (-14.0f)
                     && (processor.apvts.getRawParameterValue ("makeup")->load() > 0.05f
                         || curOutVolPct > 100.5f);
    const auto trimTxtWant = canTrim ? language->T ("増幅を下げる", "Trim boost") : language->T ("音量確認", "Check level");
    if (overviewOutputTrim.getButtonText() != trimTxtWant)
        overviewOutputTrim.setButtonText (trimTxtWant);
    const auto pwrTipWant = language->T ("この区画の処理をまとめて入／切します。詳細画面で一部だけ切っている場合は「一部」と表示します。", "Enable or bypass this section. PART means some processors were bypassed in the detailed view.");
    for (int i = 0; i < 3; ++i)
    {
        const auto modules = overviewModules (i);
        int count = 0;
        for (auto* id : modules) if (active (id)) ++count;
        auto& button = overviewSectionPower[(size_t) i];
        if (button.getToggleState() != (count > 0))
            button.setToggleState (count > 0, juce::dontSendNotification);
        const auto btnTxtWant = count == (int) modules.size() ? language->T ("入", "ON") : count == 0 ? language->T ("切", "OFF") : language->T ("一部", "PART");
        if (button.getButtonText() != btnTxtWant)
            button.setButtonText (btnTxtWant);
        if (button.getTooltip() != pwrTipWant)
            button.setTooltip (pwrTipWant);
    }
    auto enable = [] (Knob& k, bool state)
    {
        if (k.slider.isEnabled() != state)
        {
            k.slider.setEnabled (state);
            k.label.setAlpha (state ? 1.0f : 0.5f);
        }
    };
    for (auto* k : { &denoiseK, &gate }) enable (*k, active ("mod_souji"));
    for (auto* k : { &lowCut, &mudK, &resK }) enable (*k, active ("mod_totonoe"));
    enable (comp2K, active ("mod_soroe"));
    enable (deessK, active ("mod_sagyo"));
    for (auto* k : { &presenceK, &airK, &warmthK }) enable (*k, active ("mod_neiro"));
    for (auto* k : { &revMixK, &revSizeK, &delayK, &widthK }) enable (*k, active ("mod_hirogari"));

    // ボイス変換がONのときはボタン上に現在のピッチ／フォルマント変化量（例: ボイチェン +4.0/+2.8）を明示表示
    const bool vcActive = active ("vc_on") && active ("mod_henshin");
    juce::String vcTxtWant;
    if (vcActive && isOverview())
    {
        const float vp = processor.apvts.getRawParameterValue ("vc_pitch")->load();
        const float vf = processor.apvts.getRawParameterValue ("vc_form")->load();
        const auto fmtS = [] (float v) { return (v >= 0.0f ? "+" : "") + juce::String (v, 1); };
        vcTxtWant = language->T ("ボイチェン ", "VC ") + fmtS (vp) + "/" + fmtS (vf);
    }
    else
    {
        vcTxtWant = language->vc_on_label();
    }
    if (vcOnButton.getButtonText() != vcTxtWant)
        vcOnButton.setButtonText (vcTxtWant);
}

void VocalGzzioContent::refreshOverviewText()
{
    overviewHint.clear();
    finishPresetBox.setTooltip (language->T ("目的から仕上がりを選びます。音色・音量の整え方・残響が一緒に変わります。入力音量と出力音量、ノイズ学習、音程の設定は保持します。", "Choose a complete tone, dynamics and ambience recipe. Input/output gain, noise learning and pitch settings are preserved."));
    const int eraTxt = processor.getActiveUiEra();
    learnButton.setButtonText ((! isOverview() && eraTxt <= 240 && ! showAllKnobs)
                                   ? juce::String ("LEARN")
                                   : language->T ("ノイズを測る", "Learn noise"));
    relearnBtn.setButtonText (language->dn_relearn_label());
    dnClearButton.setButtonText (isOverview() ? language->T ("学習を消す", "Clear noise") : language->dnlearn_done());
    const int selected = finishPresetBox.getSelectedId();
    finishPresetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < gzzio::kNumFinishPresets; ++i)
        finishPresetBox.addItem (juce::String::fromUTF8 (language->english ? gzzio::kFinishPresets[i].nameEn : gzzio::kFinishPresets[i].name), i + 1);
    finishPresetBox.setTextWhenNothingSelected (language->T ("仕上がりを選ぶ", "Choose a finish"));
    finishPresetBox.setSelectedId (selected > 0 ? selected : (finishPresetIndex >= 0 ? finishPresetIndex + 1 : 0), juce::dontSendNotification);
    const bool isModernLatest = (processor.getLegacyVersionId() == 0);
    overviewDetails.setButtonText (isModernLatest ? language->T ("🔧 詳細", "Detail")
                                                  : language->T ("詳細調整", "All controls"));
    overviewDetails.setTooltip (language->T ("すべてのモジュールと細かいパラメータを一覧できる詳細画面を開きます。", "Open the detailed view with all modules and fine controls."));
    overviewReturn.setButtonText (isModernLatest ? language->T ("◀ メイン", "◀ Main")
                                                 : language->T ("総合画面", "Overview"));
    overviewReturn.setTooltip (language->T ("主要な操作を1画面にまとめた総合画面へ戻ります。", "Return to the main overview screen."));
    overviewPitch.setButtonText (language->T ("音程・ハモリ", "Pitch & harmony"));
    overviewPitch.setTooltip (language->T ("ピッチ補正のキー設定、ハモリの種類、ボイス変換の詳細設定を開きます。", "Open detailed key/scale settings for pitch correction, harmony and voice changer."));
    overviewCompare.setButtonText (language->T ("押して原音と比較", "Hold to compare"));
    overviewCompare.setTooltip (language->T ("押している間は処理前の音を聴けます。離すと元の設定に戻ります。音量の差だけで判断せず、声の輪郭や余韻を比べてください。", "Hold to hear the unprocessed input. Release to return. Compare the tone and tail as well as loudness."));
    reverbPower.setButtonText (language->T ("リバーブ 入／切", "Reverb ON / OFF"));
    reverbPower.setTooltip (language->rev_tip());
    overviewOutputTrim.setButtonText (language->T ("音量確認", "Check level"));
    overviewOutputTrim.setTooltip (language->T ("声を出しながら押すと、現在の出力ピークを目安に追加増幅だけを下げます。0 dBより下げることや、小さな音の自動増幅はできません。音割れが残るときは入力音量を下げてください。",
                                               "While singing or speaking, press to reduce output boost using the current peak. It cannot go below 0 dB and never boosts quiet audio. Lower input gain if clipping remains."));
    reverbPower.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    atOnButton.setColour (juce::TextButton::buttonOnColourId, Palette::blue);
    jnOnButton.setColour (juce::TextButton::buttonOnColourId, knobInnerArtOn ? Palette::yellow : Palette::blue);
    vcOnButton.setColour (juce::TextButton::buttonOnColourId, knobInnerArtOn ? Palette::salmon : Palette::ice);
    for (auto& power : overviewSectionPower) power.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    tuningPopBtn.setButtonText (language->T ("チューナー", "Tuner"));
    sessionButton.setButtonText (language->T ("低遅延モード", "Low latency"));
    miniBarButton.setButtonText (language->T ("ミニバー", "Mini-Bar"));
    miniBarButton.setTooltip (language->T ("OBSや歌詞・コメント欄の隅に置けるコンパクトな配信ミニバー画面（520×115px・最前面ピン留め可）に切り替えます。",
                                           "Switch to the compact Streaming Mini-Bar (520x115 px, optional Always-on-Top pin) for OBS, lyrics, and chat."));
    for (auto& b : overviewMore)
    {
        b.setButtonText (language->T ("詳しく調整", "More"));
        b.setTooltip (language->T ("このセクションの詳細パラメータを開いて細かく追い込みます。", "Open the detailed controls for this section."));
    }
    auto label = [this] (Knob& k, const char* jp, const char* en)
    { k.label.setText (language->T (jp, en), juce::dontSendNotification); };
    if (isOverview())
    {
        if (accessMode == 3)
        {
            // ● マット・具体表記スタイル: 比喩表現を控え、具体的な音響機能名を表示
            label (inGainK, "入力ゲイン", "Input gain");     label (makeupK, "出力ゲイン", "Output gain"); label (outVolK, "出力音量%", "Output %");
            label (denoiseK, "背景ノイズ除去", "Denoise");    label (gate, "無音時ミュート", "Noise gate");
            label (lowCut, "低域カット(Hz)", "Low-cut Hz");  label (mudK, "中低域(250Hz)", "250Hz EQ");
            label (comp2K, "音量の均一化", "Compressor");    label (deessK, "歯擦音(サ行)抑制", "De-esser");
            label (presenceK, "中高域(明瞭度)", "Presence"); label (airK, "高域ブースト", "High air");
            label (warmthK, "倍音付加(温かみ)", "Harmonics"); label (resK, "共振ピーク抑制", "Resonance");
            label (revMixK, "残響ブレンド量", "Reverb mix"); label (revSizeK, "残響空間サイズ", "Room size");
            label (delayK, "反響ディレイ量", "Delay mix");   label (widthK, "ステレオ左右幅", "Stereo width");
        }
        else
        {
            label (inGainK, "入力音量", "Input"); label (makeupK, "出力音量", "Output"); label (outVolK, "最終音量", "Volume");
            label (denoiseK, "ノイズ除去", "Noise reduction"); label (gate, "無音時のカット", "Noise gate");
            label (lowCut, "低音カット", "Low cut"); label (mudK, "こもり", "Low mids");
            label (comp2K, "音量そろえ", "Leveling"); label (deessK, "サ行おさえ", "De-essing");
            label (presenceK, "声の明るさ", "Presence"); label (airK, "きらめき", "Air");
            label (warmthK, "厚み・歪み", "Warmth"); label (resK, "耳ざわり", "Resonance");
            label (revMixK, "残響の量", "Reverb mix"); label (revSizeK, "残響の長さ", "Reverb size");
            label (delayK, "やまびこの量", "Delay mix"); label (widthK, "左右の広がり", "Stereo width");
        }
    }
    else if (eraTxt > 130 || showAllKnobs)
    {
        label (inGainK, "入力音量", "Input"); label (makeupK, "出力音量", "Output"); label (outVolK, "最終音量", "OUT VOL");
        label (denoiseK, "ノイズ除去", "DENOISE"); label (gate, "ゲート", "GATE");
        label (lowCut, "ローカット", "LOW CUT"); label (mudK, "こもり", "MUD");
        label (comp2K, advancedMode ? "ならし圧縮" : "音量をそろえる", "LEVELER");
        label (deessK, "サ行おさえ", "DE-ESS");
        label (presenceK, advancedMode ? "ヌケ感" : "声の明るさ", "PRESENCE");
        label (airK, "キラキラ", "AIR"); label (warmthK, "あたたかみ", "WARMTH");
        resK.label.setText (language->res_label(), juce::dontSendNotification);
        label (revMixK, "ひびき", "REVERB"); label (revSizeK, "部屋の広さ", "ROOM SIZE");
        label (delayK, "やまびこ", "ECHO"); label (widthK, "ひろがり", "WIDTH");
    }
    auto explain = [this] (Knob& k, const char* jp, const char* en)
    { k.slider.setTooltip (language->T (jp, en)); k.label.setTooltip (language->T (jp, en)); };
    explain (outVolK, "全体の最終音量を0%〜250%で直感的に調整します。100%＝標準（等倍）、0〜99%＝音量を下げる、101〜250%＝歪みなくクリアに音量を上げます（音割れ防止ガード付き）。ダブルクリックで100%に戻ります。",
                      "Adjusts final output volume cleanly from 0% to 250%. 100% = unity, 0-99% = quieter, 101-250% = distortion-free louder boost with peak protection. Double-click resets to 100%.");
    explain (denoiseK, "一定のサー音を小さくします。まず黙った状態で「ノイズを測る」を押し、量を少しずつ上げます。声が薄くなったら下げてください。", "Reduces steady hiss. Measure the noise while silent, then raise the amount gradually. Back off if the voice becomes thin.");
    explain (comp2K, "強い声と弱い声の差を小さくします。上げるほど声量がそろいます。抑揚が平らになったら下げます。出力音量とは別の調整です。", "Reduces the difference between loud and quiet phrases. Increase for steadier level; reduce to preserve expression. This is not output gain.");
    explain (presenceK, "言葉の輪郭が聞こえる中高音を調整します。伴奏に埋もれるときは上げ、硬く耳に当たるときは下げます。", "Adjusts the upper mids that carry vocal clarity. Raise it to cut through a mix, lower it if the voice sounds hard.");
    explain (revMixK, "原音に足す残響の大きさです。上げるほど遠く、包まれる印象になります。言葉がぼやけたら下げます。入／切で残響だけ比較できます。", "Controls how much reverberation is added. Raise for distance and ambience, lower if words blur. Use the reverb switch to compare.");
    explain (revSizeK, "残響の余韻を調整します。上げるほど広い空間や長い余韻になります。速い曲では短くすると次の言葉を邪魔しにくくなります。", "Controls the size and decay of the selected space. Shorter settings leave more room for fast phrases.");
}

void VocalGzzioContent::resizedOverview()
{
    if (getWidth() < 100 || getHeight() < 100) return;
    const int w = getWidth(), h = getHeight(), edge = 24, gap = 14;
    themePainter.setBounds (getLocalBounds());
    crossArea = heroArea = cleanArea = dynArea = toneArea = spaceArea = seqArea = {};
    focusHeadArea = focusTipArea = focusFinishArea = focusSideArea = focusMeterArea = {};
    revTypeLabArea = crushReadArea = fxWarnArea = voiceStageArea = {};
    argonPadRect = {};
    argonResetRect = {};
    levelBadgeRect = {};
    irOverviewRect = {};
    overviewBackdropKey.w = 0;
    ioInMonoRect = {};
    ioOutMonoRect = {};
    ioExprRect = {};
    ioMonMuteRect = {};
    prismPillRect = {};
    jpopPolishPillRect = {};
    micSafuPillRect = {};
    overviewKeyPillRect = {};
    overviewUpdateRect = {};
    routePillRect = {};
    streamPillRect = {};
    talkPillRect = {};
    loopPillRect = {};
    coughPillRect = {};
    stagePillRect = {};
    chorusPillRect = {};
    fineTargetRect = {};
    fineMinusRect  = {};
    finePlusRect   = {};
    fineResetRect  = {};
    for (auto& r : liveSeRects) r = {};
    for (auto& r : customSeRects) r = {};
    for (auto& r : argonBarRects) r = {};
    for (auto& r : argonTargetRects) r = {};
    for (auto& r : coutureSwatchRects) r = {};
    for (auto& r : accessPillRects) r = {};
    for (auto& r : archPillRects) r = {};
    for (auto& r : ovNavTabRects) r = {};
    litePillRect = {};
    vividReturnPillRect = {};

    if (overviewLayoutMode == 4)
    {
        resizedVividHeroOverview();
        return;
    }

    const int eraNow = processor.getActiveUiEra();
    const bool isClassicV4 = (eraNow <= 433 && ! showAllKnobs);
    Knob* const outKnob = isClassicV4 ? &makeupK : &outVolK;
    if (latestUpdateTag.isNotEmpty())
        overviewUpdateRect = { 176, 10, 56, 21 };
    else if (! isClassicV4 && processor.getLegacyVersionId() > 0 && ! gz::isTestDataIsolated())
        vividReturnPillRect = { 174, 10, 56, 21 };

    // ---- 1段目: ロゴ・4種ワークスペース配置ピル・軽量ピル・中央寄せ/MONOピル・外部出力(SYNCROOM)ピル・遅延バッジ・ナビツールバー ----
    const int buttonH = 38;
    if (isClassicV4)
    {
        // 🕰️ v4.0.0 / v4.3.3 クラシック総合画面ヘッダ (v4.2.0_overview.png / v4.3.3_overview.png 完全一致)
        latBadgeArea = { 244, 18, 172, buttonH };
        sessionButton.setBounds (426, 18, 140, buttonH);
        sizePopBtn     .setBounds (w - edge - 140, 18, 140, buttonH);
        overviewDetails.setBounds (sizePopBtn.getX() - 8 - 116, 18, 116, buttonH);
        tuningPopBtn   .setBounds (overviewDetails.getX() - 8 - 116, 18, 116, buttonH);
        overviewPitch  .setBounds (tuningPopBtn.getX() - 8 - 136, 18, 136, buttonH);

        const int barY = 72, barH = 40;
        finishPresetBox.setBounds (108, barY, 244, barH);
        srcModeLabelArea = {};
        srcModeBox     .setBounds (362, barY, 152, barH);
        overviewCompare.setBounds (524, barY, 168, barH);
        abA            .setBounds (704, barY, 38,  barH);
        abB            .setBounds (746, barY, 38,  barH);
        abCopy         .setBounds (788, barY, 54,  barH);
        saveButton     .setBounds (w - edge - 166, barY, 78, barH);
        loadButton     .setBounds (w - edge - 80,  barY, 80, barH);
    }
    else
    {
        for (int i = 0; i < 4; ++i)
            archPillRects[(size_t) i] = { 236 + i * 68, 20, 64, 34 };
        litePillRect   = { 508, 20, 56, 34 };
        if (eraNow >= 460 || showAllKnobs)
        {
            routePillRect  = { 568, 20, 74, 34 };
            streamPillRect = { 646, 20, 74, 34 };
            latBadgeArea   = { 724, 20, 64, 34 };
        }
        else
        {
            latBadgeArea   = { 572, 20, 88, 34 };
        }

        if (processor.getLegacyVersionId() == 0)
        {
            // v8.0.0: 14ノブ画面にも全画面共通の『統一5画面ナビゲーションバー（🎛メイン / ★かんたん / 🌸ゆるふわ / 🎚14ノブ / 🔧詳細）』を右上に常設！
            int ux = 790;
            const int uy = 20, uh = 34;
            miniBarButton .setBounds (ux, uy, 54, uh); ux += 54 + 3;
            checkupButton .setBounds (ux, uy, 60, uh); ux += 60 + 3;
            overviewPitch .setBounds (ux, uy, 68, uh); ux += 68 + 3;
            tuningPopBtn  .setBounds (ux, uy, 58, uh); ux += 58 + 3;
            sizePopBtn    .setBounds (ux, uy, 72, uh); ux += 72 + 3;
            saveButton    .setBounds (ux, uy, 42, uh); ux += 42 + 3;
            loadButton    .setBounds (ux, uy, 42, uh);

            ovNavTabRects[0] = { 1210, uy, 66, uh }; // 🎛 メイン
            ovNavTabRects[1] = { 1278, uy, 70, uh }; // ★ かんたん
            ovNavTabRects[2] = { 1350, uy, 72, uh }; // 🌸 ゆるふわ
            ovNavTabRects[3] = { 1424, uy, 66, uh }; // 🎚 14ノブ (現在地)
            overviewDetails  .setBounds (1492, uy, 64, uh); // 🔧 詳細
        }
        else
        {
            auto toolbar = juce::Rectangle<int> (790, 18, w - edge - 790, buttonH);
            loadButton     .setBounds (toolbar.removeFromRight (68));  toolbar.removeFromRight (4);
            saveButton     .setBounds (toolbar.removeFromRight (68));  toolbar.removeFromRight (4);
            sizePopBtn     .setBounds (toolbar.removeFromRight (128)); toolbar.removeFromRight (4);
            overviewDetails.setBounds (toolbar.removeFromRight (102)); toolbar.removeFromRight (4);
            tuningPopBtn   .setBounds (toolbar.removeFromRight (96));  toolbar.removeFromRight (4);
            overviewPitch  .setBounds (toolbar.removeFromRight (116)); toolbar.removeFromRight (4);
            checkupButton  .setBounds (toolbar.removeFromRight (78));  toolbar.removeFromRight (4);
            miniBarButton  .setBounds (toolbar.removeFromRight (82));
        }

        // ---- 2段目: 仕上がり・音の種類・ワンクリック自動設定・A/B比較・歌枠⇄雑談MC・5秒試聴・咳ミュート・BGM録音診断・原音比較・初期化 ----
        const int barY = 72, barH = 40;
        finishPresetBox.setBounds (110, barY, 212, barH);
        srcModeLabelArea = { 324, barY, 74, barH };
        srcModeBox     .setBounds (400, barY, 136, barH);
        autoSetupButton.setBounds (542, barY, 114, barH);
        songSetupButton.setBounds (660, barY, 114, barH);
        abA            .setBounds (780, barY, 36,  barH);
        abB            .setBounds (820, barY, 36,  barH);
        abCopy         .setBounds (860, barY, 52,  barH);
        if (eraNow >= 480 || showAllKnobs)
        {
            talkPillRect   = { 918,  barY + 3, 94,  barH - 6 };
            loopPillRect   = { 1016, barY + 3, 94,  barH - 6 };
            coughPillRect  = { 1114, barY + 3, 98,  barH - 6 };
            stagePillRect  = { 1216, barY + 3, 114, barH - 6 };
        }
        overviewCompare.setBounds (1336, barY, 144, barH);
        resetButton    .setBounds (1484, barY, w - edge - 1484, barH);
    }

    auto grid = [this] (juce::Rectangle<int> r, std::initializer_list<Knob*> knobs, int columns)
    {
        const int count = (int) knobs.size(), rows = (count + columns - 1) / columns;
        const int cw = r.getWidth() / columns, ch = r.getHeight() / rows;
        int i = 0;
        for (auto* k : knobs)
        {
            auto cell = juce::Rectangle<int> (r.getX() + i % columns * cw, r.getY() + i / columns * ch, cw, ch).reduced (4, 2);
            k->label.getProperties().set ("fontH", (accessMode == 1) ? 16.0 : 13.5);
            k->label.setBounds (cell.removeFromTop (30));
            k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmin (104, cell.getWidth()), (accessMode == 1) ? 26 : 24);
            k->slider.setBounds (cell.reduced (3, 0));
            ++i;
        }
    };

    // ★ 主役ノブ大型化＋3連サテライトベイ配置 (大きさ・形・配置のメリハリを劇的に強化)
    auto heroBay = [] (juce::Rectangle<int> r, Knob* hero, Knob* sat0, Knob* sat1, Knob* sat2)
    {
        const int heroW = r.getWidth() * 51 / 100;
        auto leftHero = r.removeFromLeft (heroW).reduced (4, 2);
        r.removeFromLeft (6);
        hero->label.getProperties().set ("fontH", 14.5);
        hero->label.setBounds (leftHero.removeFromTop (30));
        hero->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmin (112, leftHero.getWidth()), 26);
        hero->slider.setBounds (leftHero.reduced (2, 0));

        Knob* sats[3] = { sat0, sat1, sat2 };
        const int satH = r.getHeight() / 3;
        for (int s = 0; s < 3; ++s)
        {
            auto cell = juce::Rectangle<int> (r.getX(), r.getY() + s * satH, r.getWidth(), satH).reduced (4, 2);
            sats[s]->label.getProperties().set ("fontH", 13.5);
            sats[s]->label.setBounds (cell.removeFromTop (24));
            sats[s]->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 68, 22);
            sats[s]->slider.setBounds (cell.reduced (2, 0));
        }
    };

    // ★ 中央コア4連コンソールの大・小リズム配置 (主役2基を大型化し、副ノブ2基を段違い配置)
    auto staggeredConsole = [] (juce::Rectangle<int> r, Knob* heroA, Knob* subA, Knob* heroB, Knob* subB)
    {
        const int wHero = r.getWidth() * 27 / 100; // ~154px
        const int wSub  = (r.getWidth() - wHero * 2) / 2; // ~131px
        Knob* ks[4]     = { heroA, subA, heroB, subB };
        const int ws[4] = { wHero, wSub, wHero, wSub };
        const bool isH[4] = { true, false, true, false };
        int cx = r.getX();
        for (int i = 0; i < 4; ++i)
        {
            auto cell = juce::Rectangle<int> (cx, r.getY() + (isH[i] ? 0 : 18), ws[i], r.getHeight() - (isH[i] ? 0 : 18)).reduced (3, 2);
            ks[i]->label.getProperties().set ("fontH", isH[i] ? 14.0 : 13.5);
            ks[i]->label.setBounds (cell.removeFromTop (28));
            ks[i]->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmin (98, cell.getWidth()), 24);
            ks[i]->slider.setBounds (cell.reduced (2, 0));
            cx += ws[i];
        }
    };

    // ✦ 星空・海・黄昏コレクション / 見やすさ・操作スタイルモード専用：4連ダイヤル配置
    //   （スタイルモード時は視線移動が一切ブレない完全水平グリッド dy=0 に整列！）
    auto celestialArc = [this] (juce::Rectangle<int> r, Knob* k0, Knob* k1, Knob* k2, Knob* k3)
    {
        Knob* ks[4] = { k0, k1, k2, k3 };
        const int cw = r.getWidth() / 4;
        const bool flatGrid = (accessMode > 0);
        const int dy[4] = { flatGrid ? 0 : 10, flatGrid ? 0 : -4, flatGrid ? 0 : -4, flatGrid ? 0 : 10 };
        const int lblH = (accessMode == 1) ? 24 : 22;
        const int boxH = (accessMode == 1) ? 24 : 22;
        for (int i = 0; i < 4; ++i)
        {
            const int x = r.getX() + i * cw;
            const int wCell = (i == 3) ? (r.getRight() - x) : cw;
            const int yOff = juce::jmax (0, dy[i]);
            const int hSub = (dy[i] < 0) ? -dy[i] : 0;
            auto cell = juce::Rectangle<int> (x, r.getY() + yOff, wCell, r.getHeight() - yOff - hSub).reduced (3, 3);
            if (accessMode == 2 && i == 0)
                cell.removeFromTop (14); // 「★まずここ」ピル分の余白を確保してラベルとの重なりを完全防止
            ks[i]->label.getProperties().set ("fontH", (accessMode == 1) ? 15.5 : ((accessMode > 0) ? 14.2 : 13.5));
            ks[i]->label.setBounds (cell.removeFromTop (lblH));
            ks[i]->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmin (104, cell.getWidth() - 2), boxH);
            ks[i]->slider.setBounds (cell.reduced (1, 0));
        }
    };

    const int top = 122, bottom = h - 92;

    if (overviewLayoutMode == 0)
    {
        // =========================================================================
        // ★ Architecture 0:
        //   - 通常時: ARGON COCKPIT (次世代3ウイング・コックピット配置)
        //   - 星空・海・黄昏テーマ時 (oceanStarTheme) または 見やすさスタイル時 (accessMode > 0):
        //     上段はドーム＆左右計器、中段左右に84pxの「パノラマ窓／スタイル案内＆切替デッキ」を開放し、
        //     下段は y=418 で水平一列に揃う3連デッキを展開！
        // =========================================================================
        const int wingW = 456;
        const int centerW = w - edge * 2 - wingW * 2 - gap * 2; // 1582 - 48 - 912 - 28 = 594
        const int leftX = edge;
        const int centerX = leftX + wingW + gap;
        const int rightX = centerX + centerW + gap;

        if ((oceanStarTheme() && (eraNow >= 490 || showAllKnobs)) || accessMode > 0)
        {
            const int upperWingH = 208; // y = 122..330 (中段 y=335..413 に水平線パノラマ窓／スタイル案内デッキを開放)
            const int domeH      = 286; // y = 122..408 (中央プラネタリウム・オペラドーム)
            const int mirrorTop  = 418; // 下段3枚が水平線で一直線に揃うデッキ (y = 418..698, 高さ280px)

            tuner.setBounds (leftX, top, wingW, upperWingH);
            overviewOutput = { rightX, top, wingW, upperWingH };

            overviewMonitor = { centerX, top, centerW, domeH };
            argonPadRect    = { centerX + 16, top + 40, 304, 192 };
            eqGraph.setBounds (centerX + 332, top + 40, centerW - 348, 76);
            for (int b = 0; b < 4; ++b)
                argonBarRects[(size_t) b] = { centerX + 332, top + 124 + b * 28, centerW - 348, 25 };
            const int targetW = (centerW - 32 - 18) / 4;
            for (int t = 0; t < 4; ++t)
                argonTargetRects[(size_t) t] = { centerX + 16 + t * (targetW + 6), top + 240, targetW, 36 };

            // 中段右デッキ下部に画面の見やすさ・操作スタイル4モード切替ピルを配置
            const int accY = top + upperWingH + 5 + 48;
            const int accGap = 5;
            const int accW = (wingW - 16 - accGap * 3) / 4;
            for (int a = 0; a < 4; ++a)
                accessPillRects[(size_t) a] = { rightX + 8 + a * (accW + accGap), accY, accW, 24 };

            overviewCards[0] = { leftX,   mirrorTop, wingW,   bottom - mirrorTop };
            overviewCards[1] = { centerX, mirrorTop, centerW, bottom - mirrorTop };
            overviewCards[2] = { rightX,  mirrorTop, wingW,   bottom - mirrorTop };

            for (int i = 0; i < 3; ++i)
            {
                const auto& c = overviewCards[(size_t) i];
                overviewMore[(size_t) i].setBounds (c.getRight() - 130, c.getY() + 10, 116, 34);
                overviewSectionPower[(size_t) i].setBounds (c.getRight() - 210, c.getY() + 10, 72, 34);
            }

            grid (juce::Rectangle<int> (overviewOutput.getRight() - 224, overviewOutput.getY() + 44, 214, overviewOutput.getHeight() - 48),
                  { &inGainK, outKnob }, 2);
            celestialArc (overviewCards[0].reduced (10).withTrimmedTop (120), &denoiseK, &gate, &lowCut, &mudK);
            celestialArc (overviewCards[1].reduced (12).withTrimmedTop (120), &comp2K, &deessK, &presenceK, &warmthK);
            celestialArc (overviewCards[2].reduced (10).withTrimmedTop (120), &revMixK, &revSizeK, &delayK, &widthK);
        }
        else
        {
            // 左ウイング: 上=Tuner(224px), 下=Card 0(Clean)
            tuner.setBounds (leftX, top, wingW, 224);
            overviewCards[0] = { leftX, top + 224 + gap, wingW, bottom - (top + 224 + gap) };

            // 中央コア: 上=Argon 3D Trackball Core(344px), 下=Card 1(Character 段違い4連ストリップ)
            overviewMonitor = { centerX, top, centerW, 344 };
            argonPadRect    = { centerX + 16, top + 44, 316, 236 };
            eqGraph.setBounds (centerX + 344, top + 44, centerW - 360, 100);
            for (int b = 0; b < 4; ++b)
                argonBarRects[(size_t) b] = { centerX + 344, top + 154 + b * 32, centerW - 360, 28 };
            const int targetW = (centerW - 32 - 18) / 4;
            for (int t = 0; t < 4; ++t)
                argonTargetRects[(size_t) t] = { centerX + 16 + t * (targetW + 6), top + 290, targetW, 40 };

            overviewCards[1] = { centerX, top + 344 + gap, centerW, bottom - (top + 344 + gap) };

            // 右ウイング: 上=5ch Telemetry & Master I/O(224px), 下=Card 2(Space)
            overviewOutput   = { rightX, top, wingW, 224 };
            overviewCards[2] = { rightX, top + 224 + gap, wingW, bottom - (top + 224 + gap) };

            for (int i = 0; i < 3; ++i)
            {
                const auto& c = overviewCards[(size_t) i];
                overviewMore[(size_t) i].setBounds (c.getRight() - 130, c.getY() + 10, 116, 34);
                overviewSectionPower[(size_t) i].setBounds (c.getRight() - 210, c.getY() + 10, 72, 34);
            }

            // 右上 Telemetry の右半分に入出力ノブ2基、左半分に5chメーター（ヘッダー線との余白を確保）
            grid (juce::Rectangle<int> (overviewOutput.getRight() - 224, overviewOutput.getY() + 48, 214, overviewOutput.getHeight() - 52),
                  { &inGainK, outKnob }, 2);
            heroBay (overviewCards[0].reduced (14).withTrimmedTop (122), &denoiseK, &gate, &lowCut, &mudK);
            staggeredConsole (overviewCards[1].reduced (12).withTrimmedTop (122), &comp2K, &deessK, &presenceK, &warmthK);
            heroBay (overviewCards[2].reduced (14).withTrimmedTop (122), &revMixK, &revSizeK, &delayK, &widthK);
        }
    }
    else if (overviewLayoutMode == 1)
    {
        // =========================================================================
        // ♥ Architecture 1: V-LIVER STAGE (女性Vライバー・歌枠ステージパノラマ配置)
        //   上段パノラマ(306px): 左=2D声キャラメイクパッド / 中央=ステージ音程モニター / 右=配信あんしん音量
        //   下段リボン  (358px): 3枚のステージデッキに 4ノブ×3 = 12連マカロン横一列リボン！
        // =========================================================================
        const int stageTopH = 306;
        const int monW = 556, tunW = 508;
        const int outW = w - edge * 2 - monW - tunW - gap * 2; // 442

        overviewMonitor = { edge, top, monW, stageTopH };
        argonPadRect    = { overviewMonitor.getX() + 16, top + 42, 296, 204 };
        eqGraph.setBounds (overviewMonitor.getX() + 324, top + 42, monW - 340, 84);
        if (eraNow <= 440 && ! showAllKnobs)
        {
            // 🕰️ v4.4.0 V-Liver Stage は 3本のフェーダー (VELVET / SILK / HALO) 構成 (v4.4.0_liver_stage.png 完全一致)
            argonBarRects[0] = { overviewMonitor.getX() + 324, top + 136, monW - 340, 30 };
            argonBarRects[1] = {};
            argonBarRects[2] = { overviewMonitor.getX() + 324, top + 173, monW - 340, 30 };
            argonBarRects[3] = { overviewMonitor.getX() + 324, top + 210, monW - 340, 30 };
        }
        else
        {
            for (int b = 0; b < 4; ++b)
                argonBarRects[(size_t) b] = { overviewMonitor.getX() + 324, top + 134 + b * 29, monW - 340, 26 };
        }
        const int targetW = (monW - 32 - 18) / 4;
        for (int t = 0; t < 4; ++t)
            argonTargetRects[(size_t) t] = { overviewMonitor.getX() + 16 + t * (targetW + 6), top + 254, targetW, 40 };

        tuner.setBounds (overviewMonitor.getRight() + gap, top, tunW, stageTopH);
        overviewOutput = { tuner.getRight() + gap, top, outW, stageTopH };

        // 下段: 3枚のパステル・ステージデッキ（各カードとも 4ノブ横一列＝合計12連マカロンリボン！）
        const int cardsTop = top + stageTopH + gap;
        const int usable = w - edge * 2 - gap * 2;
        const int cw = usable / 3;
        int x = edge;
        for (int i = 0; i < 3; ++i)
        {
            const int wi = (i == 2) ? (w - edge - x) : cw;
            overviewCards[(size_t) i] = { x, cardsTop, wi, bottom - cardsTop };
            overviewMore[(size_t) i].setBounds (x + wi - 130, cardsTop + 10, 116, 34);
            overviewSectionPower[(size_t) i].setBounds (x + wi - 210, cardsTop + 10, 72, 34);
            x += wi + gap;
        }

        grid (juce::Rectangle<int> (overviewOutput.getRight() - 220, overviewOutput.getY() + 50, 210, overviewOutput.getHeight() - 56),
              { &inGainK, outKnob }, 2);
        grid (overviewCards[0].reduced (10).withTrimmedTop (122), { &denoiseK, &gate, &lowCut, &mudK }, 4);
        grid (overviewCards[1].reduced (10).withTrimmedTop (122), { &comp2K, &deessK, &presenceK, &warmthK }, 4);
        grid (overviewCards[2].reduced (10).withTrimmedTop (122), { &revMixK, &revSizeK, &delayK, &widthK }, 4);
    }
    else if (overviewLayoutMode == 2)
    {
        // =========================================================================
        // 🎛 Architecture 2: STUDIO RACK (プロ音楽家・エンジニア向け 縦5列チャンネルストリップ配置)
        //   左→右の厳格なアナログコンソール信号経路（全高 678px の縦型5ベイ・ラック）：
        //   BAY 1(312px): 01 PRE & CLEAN
        //   BAY 2(312px): 02 DYNAMICS & TONE
        //   BAY 3(380px): CENTER ARGON VECTOR MATRIX + RTA SPECTRUM + STROBE TUNER
        //   BAY 4(312px): 03 SPATIAL & AMBIENCE
        //   BAY 5(170px): MASTER BUS & VERTICAL I/O FADERS
        // =========================================================================
        const int bayGap = 12;
        const int b1W = 312, b2W = 312, b3W = 380, b4W = 312;
        const int fullH = bottom - top;
        int x = edge;

        overviewCards[0] = { x, top, b1W, fullH }; x += b1W + bayGap;
        overviewCards[1] = { x, top, b2W, fullH }; x += b2W + bayGap;
        const int centerX = x;                     x += b3W + bayGap;
        overviewCards[2] = { x, top, b4W, fullH }; x += b4W + bayGap;
        overviewOutput   = { x, top, w - edge - x, fullH };

        // BAY 3 (中央縦ラック): 上=Argon Matrix & RTA(420px), 下=Rack Strobe Tuner(246px)
        overviewMonitor = { centerX, top, b3W, 420 };
        argonPadRect    = { centerX + 14, top + 42, 206, 198 };
        for (int b = 0; b < 4; ++b)
            argonBarRects[(size_t) b] = { centerX + 228, top + 44 + b * 48, b3W - 242, 34 };
        const int targetW = (b3W - 28 - 18) / 4;
        for (int t = 0; t < 4; ++t)
            argonTargetRects[(size_t) t] = { centerX + 14 + t * (targetW + 6), top + 248, targetW, 36 };
        eqGraph.setBounds (centerX + 14, top + 294, b3W - 28, 114);

        tuner.setBounds (centerX, top + 432, b3W, fullH - 432);

        for (int i = 0; i < 3; ++i)
        {
            const auto& c = overviewCards[(size_t) i];
            overviewMore[(size_t) i].setBounds (c.getRight() - 118, c.getY() + 10, 106, 34);
            overviewSectionPower[(size_t) i].setBounds (c.getRight() - 190, c.getY() + 10, 66, 34);
        }

        // BAY 5 (Master Bus): 上半分=5連メーター、下半分=縦2段の大型入出力ノブ (columns = 1)
        grid (overviewOutput.reduced (10).withTrimmedTop (264), { &inGainK, outKnob }, 1);
        grid (overviewCards[0].reduced (12).withTrimmedTop (126), { &denoiseK, &gate, &lowCut, &mudK }, 2);
        grid (overviewCards[1].reduced (12).withTrimmedTop (126), { &comp2K, &deessK, &presenceK, &warmthK }, 2);
        grid (overviewCards[2].reduced (12).withTrimmedTop (126), { &revMixK, &revSizeK, &delayK, &widthK }, 2);
    }
    else
    {
        // =========================================================================
        // ◎ Architecture 3: CLASSIC (従来の上部チューナー＋下部3カード配置)
        // =========================================================================
        const int monitorH = 230;
        const int tunerW = w * 48 / 100, outputW = 304;
        tuner.setBounds (edge, top, tunerW, monitorH);
        overviewOutput  = { w - edge - outputW, top, outputW, monitorH };
        overviewMonitor = { tuner.getRight() + gap, top, overviewOutput.getX() - gap * 2 - tuner.getRight(), monitorH };
        eqGraph.setBounds (overviewMonitor.reduced (14).withTrimmedTop (34).withTrimmedBottom (8));

        const int cardsTop = top + monitorH + gap;
        const int usable = w - edge * 2 - gap * 2;
        const int widths[] = { usable / 3, usable / 3, usable - 2 * (usable / 3) };
        int x = edge;
        for (int i = 0; i < 3; ++i)
        {
            overviewCards[(size_t) i] = { x, cardsTop, widths[i], bottom - cardsTop };
            overviewMore[(size_t) i].setBounds (x + widths[i] - 134, cardsTop + 12, 118, 34);
            overviewSectionPower[(size_t) i].setBounds (x + widths[i] - 216, cardsTop + 12, 74, 34);
            x += widths[i] + gap;
        }
        grid (overviewOutput.reduced (10).withTrimmedTop (isClassicV4 ? 94 : 112), { &inGainK, outKnob }, 2);
        if (isClassicV4)
        {
            grid (overviewCards[0].reduced (16).withTrimmedTop (eraNow <= 400 ? 94 : 124), { &denoiseK, &gate, &lowCut, &mudK }, 2);
            grid (overviewCards[1].reduced (16).withTrimmedTop (86), { &comp2K, &deessK, &presenceK, &warmthK }, 2);
            grid (overviewCards[2].reduced (16).withTrimmedTop (94), { &revMixK, &revSizeK, &delayK, &widthK }, 2);
        }
        else
        {
            grid (overviewCards[0].reduced (16).withTrimmedTop (126), { &denoiseK, &gate, &lowCut, &mudK }, 2);
            grid (overviewCards[1].reduced (16).withTrimmedTop (126), { &comp2K, &deessK, &presenceK, &warmthK }, 2);
            grid (overviewCards[2].reduced (16).withTrimmedTop (126), { &revMixK, &revSizeK, &delayK, &widthK }, 2);
        }
    }

    if ((accessMode == 0 || accessMode == 2)
        && (liverTheme() || oceanStarTheme()
            || (knobInnerArtOn && (themeMode == 2 || themeMode == 4
                                   || (overviewLayoutMode == 1 && themeMode != 1 && themeMode != 8 && themeMode != 9)))))
    {
        const int swW = (overviewMonitor.getWidth() < 460) ? 44 : (overviewMonitor.getWidth() < 640 ? 52 : 58);
        const int swGap = 4;
        const int swTotal = swW * 5 + swGap * 4;
        const int swX0 = overviewMonitor.getRight() - 12 - swTotal;
        const int swY = overviewMonitor.getY() + 9;
        for (int c = 0; c < 5; ++c)
            coutureSwatchRects[(size_t) c] = { swX0 + c * (swW + swGap), swY, swW, 26 };
    }

    if (! isClassicV4 && overviewLayoutMode != 3 && (eraNow >= 550 || showAllKnobs))
    {
        if (coutureSwatchRects[0].isEmpty())
        {
            const int prW = (overviewMonitor.getWidth() < 420) ? 118 : 158;
            prismPillRect = { overviewMonitor.getRight() - prW - 12, overviewMonitor.getY() + 9, prW, 26 };
        }
        else if (overviewMonitor.getWidth() >= 520)
        {
            prismPillRect = { coutureSwatchRects[0].getX() - 106, overviewMonitor.getY() + 9, 102, 26 };
        }
    }

    if (! isClassicV4 && (eraNow >= 570 || showAllKnobs)
        && overviewCards[1].getWidth() >= (accessMode == 0 ? 480 : 560))
    {
        const auto& pwr1 = overviewSectionPower[1].getBounds();
        const int jpW = (overviewCards[1].getWidth() >= 550) ? 114 : 106;
        jpopPolishPillRect = { pwr1.getX() - jpW - 6, pwr1.getY() + 3, jpW, 28 };
        if ((eraNow >= 600 || showAllKnobs) && overviewCards[1].getWidth() >= 550)
        {
            const int keyW = 104;
            overviewKeyPillRect = { jpopPolishPillRect.getX() - keyW - 6, pwr1.getY() + 3, keyW, 28 };
        }
    }

    if (! isClassicV4 && (eraNow >= 590 || showAllKnobs)
        && overviewCards[0].getWidth() >= (accessMode == 0 ? 440 : 560))
    {
        const auto& pwr0 = overviewSectionPower[0].getBounds();
        const int sfW = (overviewCards[0].getWidth() >= 490) ? 116 : 104;
        micSafuPillRect = { pwr0.getX() - sfW - 6, pwr0.getY() + 3, sfW, 28 };
    }

    if (! argonPadRect.isEmpty())
        argonResetRect = { argonPadRect.getRight() - 68, argonPadRect.getY() + 2, 66, 24 };

    const int levelButtonWidth = overviewOutput.getWidth() < 240 ? 74 : (overviewOutput.getWidth() < 340 ? 76 : 94);
    levelBadgeRect = isClassicV4 ? juce::Rectangle<int>()
                                 : juce::Rectangle<int> (overviewOutput.getRight() - levelButtonWidth - 10, overviewOutput.getY() + 10, levelButtonWidth, 24);
    overviewOutputTrim.setBounds (levelBadgeRect);

    // 計器＆入出力カード内の「🎤入力: モノラル/ステレオ」「🔊出力: モノラル/ステレオ」「🎵声量幅（標準 / 🎤10割! / 📻一定）」直結ピル配置
    if (eraNow < 460 && ! showAllKnobs)
    {
        ioInMonoRect = {};
        ioOutMonoRect = {};
    }
    else if (overviewLayoutMode == 2)
    {
        // STUDIO RACK (幅170px・縦長): 5連メーターと入出力ノブの間に横並びで配置
        const int pillW = (overviewOutput.getWidth() - 20) / 2;
        ioInMonoRect  = { overviewOutput.getX() + 8,              overviewOutput.getY() + 204, pillW, 25 };
        ioOutMonoRect = { overviewOutput.getX() + 12 + pillW,     overviewOutput.getY() + 204, pillW, 25 };
    }
    else if (overviewOutput.getWidth() >= 400)
    {
        // ARGON (456px) / V-LIVER (442px): カードヘッダ行に見出しと音量確認ボタンの間へ配置
        const int rightLimit = levelBadgeRect.getX() - 6;
        const int outW = 108;
        const int inW  = 114;
        ioOutMonoRect = { rightLimit - outW,               overviewOutput.getY() + 9, outW, 26 };
        ioInMonoRect  = { ioOutMonoRect.getX() - 5 - inW,  overviewOutput.getY() + 9, inW,  26 };
    }
    else
    {
        // CLASSIC (304px): カードヘッダ行にコンパクト配置
        const int rightLimit = levelBadgeRect.getX() - 4;
        const int outW = 76;
        const int inW  = 80;
        ioOutMonoRect = { rightLimit - outW,               overviewOutput.getY() + 9, outW, 26 };
        ioInMonoRect  = { ioOutMonoRect.getX() - 4 - inW,  overviewOutput.getY() + 9, inW,  26 };
    }

    if (isClassicV4)
    {
        ioExprRect = {};
    }
    else if (overviewLayoutMode == 0)
    {
        const bool compactH = (overviewOutput.getHeight() <= 212);
        ioExprRect = { overviewOutput.getX() + 12,
                       overviewOutput.getBottom() - (compactH ? 30 : 32),
                       overviewOutput.getWidth() - 244,
                       compactH ? 24 : 25 };
    }
    else if (overviewLayoutMode == 1)
    {
        ioExprRect = { overviewOutput.getX() + 12,
                       overviewOutput.getBottom() - 42,
                       overviewOutput.getWidth() - 240,
                       30 };
    }
    else if (overviewLayoutMode == 2)
    {
        ioExprRect = { overviewOutput.getX() + 8,
                       overviewOutput.getY() + 233,
                       overviewOutput.getWidth() - 16,
                       25 };
    }
    else
    {
        ioExprRect = { overviewOutput.getX() + 12,
                       overviewOutput.getY() + 88,
                       overviewOutput.getWidth() - 24,
                       22 };
    }
    if (processor.isStandalone() && ! ioExprRect.isEmpty() && ioExprRect.getWidth() >= 148)
    {
        const int fullW = ioExprRect.getWidth();
        const int exprW = (fullW - 4) * 56 / 100;
        const int monW  = fullW - 4 - exprW;
        ioMonMuteRect = { ioExprRect.getX() + exprW + 4, ioExprRect.getY(), monW, ioExprRect.getHeight() };
        ioExprRect.setWidth (exprW);
    }

    // ---- 各セクションカード上段のダイレクトスイッチ群（全配置共通でカード上部に整列） ----
    // カード0（整える）上段2行: ノイズ測定・自動追従・状態表示
    auto learning = overviewCards[0].reduced (12).withTrimmedTop (50).withHeight (34);
    learnButton.setBounds (learning.removeFromLeft ((learning.getWidth() - 6) / 2));
    learning.removeFromLeft (6);
    relearnBtn.setBounds (learning);
    auto noiseState = overviewCards[0].reduced (12).withTrimmedTop (88).withHeight (30);
    dnClearButton.setBounds (noiseState.removeFromRight (108));
    noiseState.removeFromRight (6);
    overviewNoiseStatus.setBounds (noiseState);

    // カード1（声をつくる）上段2行: つぶさない＆スマートEQ、ピッチ補正・5人ユニゾン・ボイス変換
    auto charRow1 = overviewCards[1].reduced (12).withTrimmedTop (50).withHeight (34);
    crushBtn   .setBounds (charRow1.removeFromLeft ((charRow1.getWidth() - 6) / 2));
    charRow1.removeFromLeft (6);
    seqOnButton.setBounds (charRow1);

    auto charRow2 = overviewCards[1].reduced (12).withTrimmedTop (88).withHeight (30);
    if (accessMode == 2)
    {
        atOnButton.setBounds (charRow2);
    }
    else
    {
        const int swW = (charRow2.getWidth() - 12) / 3;
        atOnButton.setBounds (charRow2.removeFromLeft (swW)); charRow2.removeFromLeft (6);
        jnOnButton.setBounds (charRow2.removeFromLeft (swW)); charRow2.removeFromLeft (6);
        vcOnButton.setBounds (charRow2);
    }

    // カード2（空間をつくる）上段2行: リバーブ電源・種類選択、テンポ合わせ・低遅延モード
    auto spaceRow1 = overviewCards[2].reduced (12).withTrimmedTop (50).withHeight (34);
    reverbPower.setBounds (spaceRow1.removeFromLeft (juce::jmin (180, (spaceRow1.getWidth() - 6) / 2)));
    spaceRow1.removeFromLeft (6);
    revTypeBox.setBounds (spaceRow1);

    auto spaceRow2 = overviewCards[2].reduced (12).withTrimmedTop (88).withHeight (30);
    irOverviewRect = {};
    if (isClassicV4)
    {
        overviewBackdropKey.w = 0;
    }
    else if (accessMode == 2)
    {
        sessionButton.setBounds (spaceRow2);
    }
    else
    {
        const int spBtnW = (spaceRow2.getWidth() - 6) / 2;
        tempoFitButton.setBounds (spaceRow2.removeFromLeft (spBtnW));
        spaceRow2.removeFromLeft (6);
        sessionButton .setBounds (spaceRow2);
    }

    for (auto* lamp : { &lampDn, &lampGate, &lampDs, &lampDly }) lamp->btn.setSize (28, 28);
    auto placePower = [] (Lamp& lamp, Knob& k)
    {
        const auto b = k.slider.getBounds();
        if (k.slider.getTextBoxPosition() == juce::Slider::TextBoxRight)
            lamp.btn.setBounds (b.getRight() - 30, k.label.getY() - 1, 28, 26);
        else
            lamp.btn.setBounds (b.getRight() - 30, b.getY() + 2, 28, 28);
        lamp.btn.toFront (false);
    };
    placePower (lampDn, denoiseK); placePower (lampGate, gate);
    placePower (lampDs, deessK); placePower (lampDly, delayK);
    overviewHelp = { edge, h - 78, w - edge * 2, 60 };

    // v5.0: フッター右側に「🎯 太指ワンタップ微調整ドック (ターゲット / ➖ / ➕ / ↺初期)」＋「🔥サビ盛」＋「👏4種ライブSEポン出しパッド」を常設
    // ※ 歴代バージョン再現時（era < 500 かつ省負荷ゲートON）は v5.0 専用ドックを非表示にして当時のスッキリしたフッターを再現
    if (eraNow >= 500)
    {
        const int deckY = overviewHelp.getY() + 12;
        const int deckH = 36;
        int fx = overviewHelp.getRight() - 792;
        fineTargetRect = { fx, deckY, 136, deckH }; fx += 136 + 4;
        fineMinusRect  = { fx, deckY, 48,  deckH }; fx += 48  + 4;
        finePlusRect   = { fx, deckY, 48,  deckH }; fx += 48  + 4;
        fineResetRect  = { fx, deckY, 56,  deckH };

        // フッター左側 (x = overviewHelp.x+10 .. fineTargetRect.x-10) にワイヤレスコントローラー歌唱ライブドックを配置
        const int padLeftX = overviewHelp.getX() + 10;
        const int padAvailW = fineTargetRect.getX() - 10 - padLeftX;
        if (padAvailW >= 460)
        {
            int px = padLeftX;
            padSlotPrevRect = { px, deckY, 46, deckH };  px += 46 + 3;
            padSlotCurrRect = { px, deckY, 128, deckH }; px += 128 + 3;
            padSlotNextRect = { px, deckY, 46, deckH };  px += 46 + 8;
            const int fxW   = juce::jmin (116, (padLeftX + padAvailW - px - 72 - 12) / 3);
            padAmbRect      = { px, deckY, fxW, deckH }; px += fxW + 4;
            padRewriteRect  = { px, deckY, fxW, deckH }; px += fxW + 4;
            padPingPongRect = { px, deckY, fxW, deckH }; px += fxW + 4;
            padL3LockRect   = { px, deckY, juce::jmax (64, padLeftX + padAvailW - px), deckH };
        }
        else
        {
            padSlotPrevRect = padSlotCurrRect = padSlotNextRect = {};
            padAmbRect = padRewriteRect = padPingPongRect = padL3LockRect = {};
        }

        int dx = overviewHelp.getRight() - 488;
        chorusPillRect = { dx, deckY, 102, deckH };
        dx += 102 + 6;
        const int seTopY = overviewHelp.getY() + 10; // y=824..846 (contains y=844)
        const int seBotY = overviewHelp.getY() + 34; // y=848..870 (custom user SE 4 slots: v5.4.0+)
        const bool showCustomSe = (eraNow >= 540 || showAllKnobs);
        for (int s = 0; s < 4; ++s)
        {
            liveSeRects[(size_t) s] = showCustomSe ? juce::Rectangle<int> (dx, seTopY, 88, 22)
                                                   : juce::Rectangle<int> (dx, deckY,  88, deckH);
            customSeRects[(size_t) s] = showCustomSe ? juce::Rectangle<int> (dx, seBotY, 88, 22)
                                                     : juce::Rectangle<int>();
            dx += 88 + 5;
        }
    }
}

void VocalGzzioContent::browseCustomSeSlot (int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= 4) return;
    chooser = std::make_unique<juce::FileChooser> (
        language->T ("自作SE枠 [", "Select Audio File for Custom SE Slot [")
            + juce::String (slotIndex + 1)
            + language->T ("] にセットする音源ファイルを選択 (.wav / .mp3 / .flac / .ogg / .aiff)",
                           "] (.wav / .mp3 / .flac / .ogg / .aiff)"),
        juce::File(), "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff");
    const int chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    juce::Component::SafePointer<VocalGzzioContent> safe (this);
    chooser->launchAsync (chooserFlags, [safe, slotIndex] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (f.existsAsFile())
        {
            if (safe->processor.loadCustomSeFile (slotIndex, f))
            {
                safe->overviewHint = safe->language->T ("【✅ 自作SE枠 ", "[CUSTOM SE SLOT ")
                                   + juce::String (slotIndex + 1) + ": " + safe->processor.getCustomSeTitle (slotIndex)
                                   + safe->language->T ("】音源をセットしました！クリックですぐにポン出し再生できます。",
                                                        "] Loaded custom audio! Click the pad anytime to trigger playback.");
            }
            safe->repaint();
        }
    });
}

void VocalGzzioContent::openCustomSeSlotMenu (int slotIndex, juce::Rectangle<int> anchorScreenBounds)
{
    if (slotIndex < 0 || slotIndex >= 4) return;
    juce::PopupMenu m;
    const bool loaded = processor.hasCustomSeLoaded (slotIndex);
    const juce::String title = loaded ? processor.getCustomSeTitle (slotIndex) : language->T ("未設定", "Empty");
    m.addSectionHeader (language->T ("🎵 自作SE枠 ", "🎵 Custom SE Slot ")
                        + juce::String (slotIndex + 1) + " (" + title + ")");
    if (loaded)
    {
        m.addItem (1, language->T ("▶ この自作SEを再生 / 停止", "▶ Play / Stop Custom SE"));
        m.addSeparator();
    }
    m.addItem (2, language->T ("📂 別の音源ファイル（.wav / .mp3 / .flac / .ogg / .aiff）を選択...",
                               "📂 Choose Audio File (.wav / .mp3 / .flac / .ogg / .aiff)..."));
    if (loaded)
        m.addItem (3, language->T ("🗑 この枠の音源をクリア", "🗑 Clear This Slot"));

    juce::Component::SafePointer<VocalGzzioContent> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (anchorScreenBounds),
                     [safe, slotIndex] (int res)
                     {
                         if (safe == nullptr || res <= 0) return;
                         if (res == 1)
                         {
                             if (safe->processor.getActiveLiveSe() == 4 + slotIndex)
                                 safe->processor.stopLiveSe();
                             else
                                 safe->processor.triggerLiveSe (4 + slotIndex);
                             safe->repaint();
                         }
                         else if (res == 2)
                         {
                             safe->browseCustomSeSlot (slotIndex);
                         }
                         else if (res == 3)
                         {
                             safe->processor.clearCustomSeSlot (slotIndex);
                             safe->repaint();
                         }
                     });
}

void VocalGzzioContent::openOverviewKeyPopup (juce::Rectangle<int> anchorScreenBounds)
{
    juce::PopupMenu m;
    const int curKey   = juce::jlimit (0, 11, (int) std::lround (processor.apvts.getRawParameterValue ("at_key")->load()));
    const int curScale = juce::jlimit (0, 8,  (int) std::lround (processor.apvts.getRawParameterValue ("at_scale")->load()));
    static const char* const kKeyNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

    m.addSectionHeader (language->T ("曲キー・スケール直結設定（ピッチ補正＆ハモリ連動）", "Song Key & Scale (Pitch & Harmony)"));
    m.addItem (1, language->T ("半音階 — 全曲自動（キー指定なし）", "Chromatic — Auto-fit Any Song"), true, curScale == 0);
    m.addItem (2, language->T ("8秒 歌ってキー自動検出を開始...", "Start 8s Singing Auto-Key Scan..."), true, false);
    m.addSeparator();

    juce::PopupMenu majSub, minSub;
    for (int k = 0; k < 12; ++k)
    {
        majSub.addItem (10 + k, juce::String (kKeyNames[k]) + language->T (" メジャー（明るい曲）", " Major"),
                        true, curScale == 1 && curKey == k);
        minSub.addItem (30 + k, juce::String (kKeyNames[k]) + language->T (" マイナー（切ない曲）", " Minor"),
                        true, curScale == 2 && curKey == k);
    }
    m.addSubMenu (language->T ("メジャーキー（長調 12キー）", "Major Keys (12 Keys)"), majSub, true, nullptr, curScale == 1);
    m.addSubMenu (language->T ("マイナーキー（短調 12キー）", "Minor Keys (12 Keys)"), minSub, true, nullptr, curScale == 2);

    // よく使う定番キーは1階層目からも即1クリック選択可能にする
    m.addSeparator();
    static constexpr int kQuickMaj[6] = { 0, 7, 2, 5, 10, 3 }; // C, G, D, F, Bb, Eb
    static constexpr int kQuickMin[4] = { 9, 4, 2, 7 };        // Am, Em, Dm, Gm
    for (int qi = 0; qi < 6; ++qi)
    {
        const int k = kQuickMaj[qi];
        m.addItem (10 + k, juce::String (kKeyNames[k]) + " Major", true, curScale == 1 && curKey == k);
    }
    for (int qi = 0; qi < 4; ++qi)
    {
        const int k = kQuickMin[qi];
        m.addItem (30 + k, juce::String (kKeyNames[k]) + " Minor", true, curScale == 2 && curKey == k);
    }
    m.addSeparator();
    m.addItem (50, language->T ("音程・ハモリ詳細画面を開く...", "Open Pitch & Harmony Details..."), true, false);

    juce::Component::SafePointer<VocalGzzioContent> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (anchorScreenBounds),
                     [safe] (int res)
                     {
                         if (safe == nullptr || res <= 0) return;
                         auto setChoice = [&] (const char* pid, int idx)
                         {
                             if (auto* p = safe->processor.apvts.getParameter (pid))
                             {
                                 p->beginChangeGesture();
                                 p->setValueNotifyingHost (safe->processor.apvts.getParameterRange (pid).convertTo0to1 ((float) idx));
                                 p->endChangeGesture();
                             }
                         };
                         if (res == 1)
                         {
                             setChoice ("at_scale", 0);
                         }
                         else if (res == 2)
                         {
                             safe->processor.requestKeyScan (8.0);
                             safe->overviewHint = safe->language->T ("【8秒キー自動検出 開始】8秒ほど普段通りに歌ってください。歌声から曲のキーとメジャー／マイナーを自動判定して設定します。",
                                                                      "[8s AUTO-KEY SCAN] Sing normally for ~8 seconds to automatically detect and lock your song's key and scale.");
                         }
                         else if (res >= 10 && res < 22)
                         {
                             setChoice ("at_key",   res - 10);
                             setChoice ("at_scale", 1);
                         }
                         else if (res >= 30 && res < 42)
                         {
                             setChoice ("at_key",   res - 30);
                             setChoice ("at_scale", 2);
                         }
                         else if (res == 50)
                         {
                             if (safe->overviewPitch.onClick)
                                 safe->overviewPitch.onClick();
                         }
                         safe->repaint();
                     });
}

void VocalGzzioContent::paintOverviewStaticBackdrop (juce::Graphics& g)
{
    GzzioLnF::setUseKawaiiFont (knobInnerArtOn && pastelTheme() && (accessMode == 0 || accessMode == 2));

    // 軽量モード(effectiveLiteMode: 最新世代のみ適用・歴代バージョン再現中は当時の背景美術を忠実再現)または◉くっきり大文字(1)・●マット具体表記(3)時は背景の細かい模様を止める
    if (effectiveLiteMode() || accessMode == 3)
    {
        g.fillAll (Palette::bgTop);
    }
    else if (accessMode == 1)
    {
        g.setGradientFill (juce::ColourGradient (Palette::bgTop, 0.0f, 0.0f,
                                                 Palette::bgBot, 0.0f, (float) getHeight(), false));
        g.fillRect (getLocalBounds());
    }
    else
    {
        // テーマ背景を総合画面にも全面適用（四季・オーロラ・Vライバー・ネオン・スタジオ等が映える）
        themePainter.setBounds (getLocalBounds());
        if (! themePainter.paint (g))
        {
            const float fw = (float) getWidth(), fh = (float) getHeight();
            const auto topCol = (themeMode == 0) ? Palette::bgTop.interpolatedWith (Palette::blue, 0.08f) : Palette::bgTop;
            g.setGradientFill (juce::ColourGradient (topCol, 0.0f, 0.0f,
                                                     Palette::bgBot, 0.0f, fh, false));
            g.fillRect (getLocalBounds());

            if (themeMode == 0 && knobInnerArtOn)
            {
                // ★ Midnight Forest Canopy & Warm Lantern Firework Bokeh Atmosphere (装飾アートON時のみ表示)
                // 1. 中央上部〜中景に広がる深いミッドナイト・セルリアン夜空の天窓（.withAlpha(0.0f) で黒濁りゼロ）
                const juce::Colour skyBlue (0xff1c4ea8);
                g.setGradientFill (juce::ColourGradient (skyBlue.withAlpha (0.42f), fw * 0.48f, fh * 0.14f,
                                                         skyBlue.withAlpha (0.0f),  fw * 0.48f, fh * 0.78f, true));
                g.fillRect (getLocalBounds());

                // 2. 下部中央から立ち昇る鮮烈な黄金ホワイト・ランタン＆花火コアの逆光ハロー (Reference Image Center-Bottom Core)
                const juce::Colour coreGold (0xffffaa2b), coreWarm (0xfffff4c2), coreWhite (0xffffffff);
                g.setGradientFill (juce::ColourGradient (coreGold.withAlpha (0.56f), fw * 0.51f, fh * 0.72f,
                                                         coreGold.withAlpha (0.0f),  fw * 0.51f, fh * 0.08f, true));
                g.fillRect (getLocalBounds());
                g.setGradientFill (juce::ColourGradient (coreWarm.withAlpha (0.64f), fw * 0.52f, fh * 0.70f,
                                                         coreWarm.withAlpha (0.0f),  fw * 0.52f, fh * 0.30f, true));
                g.fillRect (getLocalBounds());
                g.setGradientFill (juce::ColourGradient (coreWhite.withAlpha (0.72f), fw * 0.53f, fh * 0.71f,
                                                         coreWhite.withAlpha (0.0f),  fw * 0.53f, fh * 0.50f, true));
                g.fillRect (getLocalBounds());

                // 3. 左右・中景のバイオルミネセンス・セルリアンシアン＆トワイライト・ローズコーラルの彩雲ボケ
                const juce::Colour nebCyan (0xff38c8f2), nebRose (0xfff4688c);
                g.setGradientFill (juce::ColourGradient (nebCyan.withAlpha (0.36f), fw * 0.22f, fh * 0.46f,
                                                         nebCyan.withAlpha (0.0f),  fw * 0.50f, fh * 0.46f, true));
                g.fillRect (getLocalBounds());
                g.setGradientFill (juce::ColourGradient (nebCyan.withAlpha (0.38f), fw * 0.76f, fh * 0.40f,
                                                         nebCyan.withAlpha (0.0f),  fw * 0.48f, fh * 0.40f, true));
                g.fillRect (getLocalBounds());
                g.setGradientFill (juce::ColourGradient (nebRose.withAlpha (0.35f), fw * 0.58f, fh * 0.50f,
                                                         nebRose.withAlpha (0.0f),  fw * 0.30f, fh * 0.26f, true));
                g.fillRect (getLocalBounds());
                g.setGradientFill (juce::ColourGradient (nebRose.withAlpha (0.32f), fw * 0.34f, fh * 0.62f,
                                                         nebRose.withAlpha (0.0f),  fw * 0.12f, fh * 0.40f, true));
                g.fillRect (getLocalBounds());

                // 4. リファレンス画像の象徴的な『綿毛状の花火・光のフィラメントバースト (Dandelion Firework Clusters)』
                struct FireworkCluster { float nx, ny, rad; juce::uint32 col; int rays; };
                static const FireworkCluster kClusters[] = {
                    { 0.24f, 0.46f, 68.0f, 0xff44d2f6, 26 },
                    { 0.36f, 0.34f, 62.0f, 0xffffb84d, 24 },
                    { 0.48f, 0.28f, 58.0f, 0xff48dec0, 22 },
                    { 0.61f, 0.48f, 76.0f, 0xfff87898, 28 },
                    { 0.74f, 0.38f, 66.0f, 0xff44d2f6, 26 },
                    { 0.33f, 0.68f, 72.0f, 0xffffc458, 28 },
                    { 0.53f, 0.64f, 88.0f, 0xffffe89e, 32 },
                    { 0.68f, 0.68f, 64.0f, 0xfff87898, 24 }
                };
                for (int ci = 0; ci < 8; ++ci)
                {
                    const auto& cl = kClusters[ci];
                    const float cx = fw * cl.nx, cy = fh * cl.ny;
                    const juce::Colour cc (cl.col);
                    g.setGradientFill (juce::ColourGradient (cc.withAlpha (0.28f), cx, cy,
                                                             cc.withAlpha (0.0f),  cx + cl.rad, cy, true));
                    g.fillEllipse (cx - cl.rad, cy - cl.rad, cl.rad * 2.0f, cl.rad * 2.0f);
                    for (int rIdx = 0; rIdx < cl.rays; ++rIdx)
                    {
                        const float ang = (float) rIdx * juce::MathConstants<float>::twoPi / (float) cl.rays
                                        + ThemePainter::hash01 (ci * 41 + rIdx * 7) * 0.22f;
                        const float rLen = cl.rad * (0.48f + 0.52f * ThemePainter::hash01 (ci * 41 + rIdx * 13));
                        const float rIn  = cl.rad * 0.08f;
                        const float x0 = cx + std::cos (ang) * rIn,  y0 = cy + std::sin (ang) * rIn;
                        const float x1 = cx + std::cos (ang) * rLen, y1 = cy + std::sin (ang) * rLen;
                        g.setGradientFill (juce::ColourGradient (cc.brighter (0.35f).withAlpha (0.42f), x0, y0,
                                                                 cc.withAlpha (0.0f), x1, y1, false));
                        g.drawLine (x0, y0, x1, y1, 1.35f);
                        g.setColour (cc.brighter (0.45f).withAlpha (0.52f));
                        g.fillEllipse (x1 - 1.5f, y1 - 1.5f, 3.0f, 3.0f);
                    }
                }

                // 5. 花火・ランタンの微細スパーク粒子クラスター（全画面に舞う光の粒）
                for (int sp = 0; sp < 110; ++sp)
                {
                    const float h1 = ThemePainter::hash01 (sp * 31 + 7);
                    const float h2 = ThemePainter::hash01 (sp * 31 + 19);
                    const float h3 = ThemePainter::hash01 (sp * 31 + 29);
                    const float sx = fw * (0.06f + 0.88f * h1);
                    const float sy = fh * (0.16f + 0.80f * h2);
                    const float sr = 1.6f + 4.2f * h3;
                    const juce::Colour sc = (sp % 4 == 0) ? juce::Colour (0xfffff6d6)
                                          : (sp % 4 == 1) ? juce::Colour (0xffffb444)
                                          : (sp % 4 == 2) ? juce::Colour (0xff5ce1f8)
                                                          : juce::Colour (0xfff47c98);
                    g.setColour (sc.withAlpha (0.26f + 0.40f * h3));
                    g.fillEllipse (sx - sr, sy - sr, sr * 2.0f, sr * 2.0f);
                }

                // 6. 下辺の黄金に輝く草原・光の穂ストリーク (Golden Meadow Light Streaks)
                for (int gr = 0; gr < 54; ++gr)
                {
                    const float gx = fw * (0.03f + 0.94f * ((float) gr / 53.0f));
                    const float gh = 32.0f + 58.0f * ThemePainter::hash01 (gr * 17 + 5);
                    const float tilt = (ThemePainter::hash01 (gr * 17 + 11) - 0.5f) * 14.0f;
                    const float distCenter = std::abs (gx - fw * 0.52f) / (fw * 0.5f);
                    const float ga = juce::jlimit (0.14f, 0.55f, (1.0f - distCenter * 0.62f) * 0.48f);
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffdf88).withAlpha (ga), gx, fh,
                                                             juce::Colour (0xffff9828).withAlpha (0.0f), gx + tilt, fh - gh, false));
                    g.drawLine (gx, fh, gx + tilt, fh - gh, 2.3f);
                }

                // 7. 多層アウトフォーカス玉ボケ（Warm Amber-Gold / Twilight Rose-Coral / Cerulean-Cyan / Firefly Teal）
                struct BokehOrb { float nx, ny, r, alpha; juce::uint32 col; };
                static const BokehOrb kBokeh[] = {
                    // 大口径の柔らかい後景ボケ
                    { 0.16f, 0.58f, 82.0f, 0.24f, 0xff4aaee0 },
                    { 0.30f, 0.44f, 70.0f, 0.28f, 0xfff6b856 },
                    { 0.48f, 0.32f, 74.0f, 0.22f, 0xff48c4aa },
                    { 0.61f, 0.48f, 88.0f, 0.28f, 0xffe67890 },
                    { 0.76f, 0.38f, 78.0f, 0.25f, 0xff38c8f2 },
                    { 0.53f, 0.70f, 108.0f, 0.34f, 0xffffdf88 },
                    { 0.37f, 0.74f, 80.0f, 0.28f, 0xfff6b856 },
                    { 0.67f, 0.72f, 74.0f, 0.26f, 0xffe67890 },
                    // 中口径の幻想的な光粒ボケ（ソフトエッジ玉ボケ）
                    { 0.13f, 0.72f, 34.0f, 0.38f, 0xfff6b856 },
                    { 0.22f, 0.48f, 38.0f, 0.32f, 0xff7ad4f4 },
                    { 0.29f, 0.64f, 36.0f, 0.42f, 0xffffebb8 },
                    { 0.39f, 0.38f, 40.0f, 0.38f, 0xfff2889c },
                    { 0.45f, 0.56f, 32.0f, 0.44f, 0xffffebb8 },
                    { 0.56f, 0.62f, 46.0f, 0.46f, 0xfffff2c6 },
                    { 0.64f, 0.40f, 36.0f, 0.36f, 0xff7ad4f4 },
                    { 0.72f, 0.58f, 38.0f, 0.38f, 0xfff6b856 },
                    { 0.82f, 0.50f, 34.0f, 0.34f, 0xff48c4aa },
                    // 小口径の煌めくランタン・ホタル光球
                    { 0.25f, 0.78f, 18.0f, 0.54f, 0xffffebb8 },
                    { 0.35f, 0.60f, 16.0f, 0.52f, 0xfffff6d6 },
                    { 0.43f, 0.70f, 20.0f, 0.60f, 0xfffff8e2 },
                    { 0.52f, 0.46f, 17.0f, 0.48f, 0xff7ad4f4 },
                    { 0.59f, 0.68f, 19.0f, 0.58f, 0xfffff6d6 },
                    { 0.67f, 0.50f, 16.0f, 0.50f, 0xffe67890 },
                    { 0.75f, 0.72f, 18.0f, 0.52f, 0xfff6b856 },
                    { 0.82f, 0.66f, 15.0f, 0.48f, 0xff7ad4f4 }
                };
                for (const auto& b : kBokeh)
                {
                    const float bx = fw * b.nx, by = fh * b.ny, br = b.r;
                    const juce::Colour c (b.col);
                    g.setGradientFill (juce::ColourGradient (c.withAlpha (b.alpha), bx, by,
                                                             c.withAlpha (0.0f), bx + br, by, true));
                    g.fillEllipse (bx - br, by - br, br * 2.0f, br * 2.0f);
                    g.setColour (c.brighter (0.30f).withAlpha (b.alpha * 0.62f));
                    g.fillEllipse (bx - br * 0.52f, by - br * 0.52f, br * 1.04f, br * 1.04f);
                    g.setColour (juce::Colours::white.withAlpha (b.alpha * 0.32f));
                    g.drawEllipse (bx - br * 0.52f, by - br * 0.52f, br * 1.04f, br * 1.04f, 1.2f);
                }

                // 8. 上部左右の深い森の樹冠シルエット＆右側の小枝と大口径前景ピーチ玉ボケ (Reference Image Canopy & Branch Bokeh)
                const juce::Colour canopyDark (0xff02040a);
                g.setGradientFill (juce::ColourGradient (canopyDark.withAlpha (0.82f), 0.0f, 0.0f,
                                                         canopyDark.withAlpha (0.0f),  fw * 0.36f, fh * 0.44f, true));
                g.fillRect (getLocalBounds());
                g.setGradientFill (juce::ColourGradient (canopyDark.withAlpha (0.82f), fw, 0.0f,
                                                         canopyDark.withAlpha (0.0f),  fw * 0.64f, fh * 0.44f, true));
                g.fillRect (getLocalBounds());

                // 右上から右下へ斜めに横切る小枝のアウトフォーカスシルエットと、枝に重なる大きな桃色シャンパン玉ボケ
                {
                    juce::Path branch;
                    branch.startNewSubPath (fw * 0.96f, fh * 0.14f);
                    branch.quadraticTo (fw * 0.87f, fh * 0.52f, fw * 0.78f, fh * 0.96f);
                    g.setColour (juce::Colour (0x88030610));
                    g.strokePath (branch, juce::PathStrokeType (12.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

                    const float fgX = fw * 0.885f, fgY = fh * 0.30f, fgR = 35.0f;
                    const juce::Colour fgCol (0xffffd6c2);
                    g.setGradientFill (juce::ColourGradient (fgCol.withAlpha (0.62f), fgX, fgY,
                                                             fgCol.withAlpha (0.0f), fgX + fgR * 1.35f, fgY, true));
                    g.fillEllipse (fgX - fgR * 1.35f, fgY - fgR * 1.35f, fgR * 2.7f, fgR * 2.7f);
                    g.setColour (fgCol.withAlpha (0.74f));
                    g.fillEllipse (fgX - fgR * 0.75f, fgY - fgR * 0.75f, fgR * 1.5f, fgR * 1.5f);
                    g.setColour (juce::Colours::white.withAlpha (0.50f));
                    g.drawEllipse (fgX - fgR * 0.75f, fgY - fgR * 0.75f, fgR * 1.5f, fgR * 1.5f, 1.5f);
                }
            }
            else if (themeMode == 0)
            {
                // Clean Pro-Studio Dark Slate: ノイズや玉ボケを一切排した上品なスタジオ・アンビエント微光
                g.setGradientFill (juce::ColourGradient (Palette::blue.withAlpha (0.055f), fw * 0.50f, fh * 0.08f,
                                                         Palette::blue.withAlpha (0.0f),   fw * 0.50f, fh * 0.72f, true));
                g.fillRect (getLocalBounds());
            }
        }
    }

    auto text = [&] (const juce::String& value, juce::Rectangle<int> r, float height, juce::Colour colour, bool bold = false,
                     juce::Justification just = juce::Justification::centredLeft)
    {
        g.setColour (colour);
        fitText (g, value, r, just, juce::jmax (14.0f, height), bold);
    };

    // ---- 2段コマンドデッキ・コンソールバー（標準モード時はフラット＆モダンなスタジオバー、装飾ON時は立体ガラスデッキ） ----
    if (! liteMode)
    {
        const bool lightDeck = Palette::panel.getPerceivedBrightness() > 0.55f;
        const float deckAlpha = (! knobInnerArtOn || accessMode == 1 || accessMode == 3) ? 0.98f
                              : (themeMode == 0) ? 0.58f
                              : (nightTheme() ? 0.78f : (lightDeck ? 0.94f : 0.66f));
        const float deckRad = knobInnerArtOn ? 14.0f : 10.0f;
        const juce::Rectangle<float> topDeck (16.0f, 9.0f, (float) getWidth() - 32.0f, 52.0f);
        const juce::Rectangle<float> botDeck (16.0f, 65.0f, (float) getWidth() - 32.0f, 52.0f);
        for (const auto& d : { topDeck, botDeck })
        {
            if (! knobInnerArtOn)
            {
                g.setColour (lightDeck ? Palette::panelLn.withAlpha (0.18f) : juce::Colours::black.withAlpha (0.20f));
                g.fillRoundedRectangle (d.translated (0.0f, 1.5f), deckRad);
                g.setColour (Palette::panel.withMultipliedAlpha (deckAlpha));
                g.fillRoundedRectangle (d, deckRad);
                g.setColour (Palette::panelLn);
                g.drawRoundedRectangle (d.reduced (0.5f), deckRad, 1.0f);
                continue;
            }
            g.setColour (lightDeck ? Palette::metalDark.withAlpha (0.16f) : juce::Colours::black.withAlpha (nightTheme() ? 0.34f : 0.08f));
            g.fillRoundedRectangle (d.translated (0.0f, 2.5f), deckRad);
            const auto dTop = lightDeck ? Palette::panel.brighter (0.03f) : Palette::panel2.brighter (0.08f).withMultipliedAlpha (deckAlpha);
            const auto dBot = lightDeck ? Palette::panel2.interpolatedWith (Palette::panel, 0.42f) : Palette::bgTop.darker (0.12f).withMultipliedAlpha (deckAlpha + 0.08f);
            g.setGradientFill (juce::ColourGradient (dTop, d.getX(), d.getY(), dBot, d.getX(), d.getBottom(), false));
            g.fillRoundedRectangle (d, deckRad);
            g.setColour (juce::Colours::white.withAlpha (nightTheme() ? 0.22f : 0.82f));
            g.drawHorizontalLine (juce::roundToInt (d.getY() + 1.2f), d.getX() + 14.0f, d.getRight() - 14.0f);
            g.setColour (liverTheme()      ? Palette::metalMid
                       : (themeMode == 0)  ? Palette::metalMid.interpolatedWith (Palette::panelLn, 0.35f).withAlpha (0.78f)
                       : lightDeck         ? Palette::panelLn.darker (0.08f)
                                           : Palette::panelLn.withAlpha (0.90f));
            g.drawRoundedRectangle (d.reduced (0.6f), deckRad, (lightDeck || liverTheme() || themeMode == 0) ? 1.35f : 1.1f);
            if (themeMode == 0)
            {
                g.setColour (Palette::metalHi.withAlpha (0.20f));
                g.drawRoundedRectangle (d.reduced (2.2f), 12.5f, 0.8f);
            }
        }

        // ブランド・エンブレムバッジ（標準スタジオUIでは端正なスペクトラム紋章、装飾ON時のみハート・ケーキ意匠）
        const juce::Rectangle<float> badge (24.0f, 16.0f, 38.0f, 38.0f);
        const bool badgeLiver = knobInnerArtOn && (liverTheme() || (overviewLayoutMode == 1 && pastelTheme()));
        const bool badgeYuru  = knobInnerArtOn && (themeMode == 1 || themeMode == 8);
        const auto badgeCol   = badgeLiver ? Palette::salmon
                              : (! knobInnerArtOn && themeMode != 3) ? Palette::blue
                                                                     : Palette::yellow;
        if (! knobInnerArtOn)
        {
            g.setColour (badgeCol.withAlpha (0.16f));
            g.fillRoundedRectangle (badge, 9.0f);
            g.setColour (badgeCol.withAlpha (0.78f));
            g.drawRoundedRectangle (badge.reduced (0.6f), 9.0f, 1.2f);
            const float bars[] = { 9.0f, 18.0f, 25.0f, 15.0f, 20.0f };
            g.setColour (badgeCol);
            for (int i = 0; i < 5; ++i)
            {
                const float bx = 29.8f + (float) i * 5.6f;
                g.fillRoundedRectangle (bx, 35.0f - bars[i] * 0.5f, 2.8f, bars[i], 1.4f);
            }
        }
        else
        {
            g.setColour (badgeLiver ? Palette::metalMid.withAlpha (0.65f) : badgeCol.withAlpha (0.32f));
            g.fillRoundedRectangle (badge.expanded (2.5f), badgeLiver || badgeYuru ? 16.0f : 12.5f);
            g.setGradientFill (juce::ColourGradient (badgeCol.brighter (0.22f), badge.getX(), badge.getY(),
                                                     badgeLiver ? Palette::salmon.darker (0.32f) : Palette::yellowDk,
                                                     badge.getRight(), badge.getBottom(), false));
            g.fillRoundedRectangle (badge, badgeLiver || badgeYuru ? 14.0f : 11.0f);
            g.setColour (badgeLiver ? Palette::metalHi : juce::Colours::white.withAlpha (0.78f));
            g.drawRoundedRectangle (badge.reduced (1.0f), badgeLiver || badgeYuru ? 13.0f : 10.0f, 1.5f);
            if (badgeLiver)
            {
                const float hx = badge.getCentreX(), hy = badge.getCentreY() + 1.5f, hs = 11.2f;
                juce::Path hp;
                hp.startNewSubPath (hx, hy + hs * 0.58f);
                hp.cubicTo (hx - hs * 1.10f, hy - hs * 0.10f, hx - hs * 0.58f, hy - hs * 0.92f, hx, hy - hs * 0.28f);
                hp.cubicTo (hx + hs * 1.10f, hy - hs * 0.10f, hx + hs * 0.58f, hy - hs * 0.92f, hx, hy - hs * 0.28f);
                hp.closeSubPath();
                g.setColour (juce::Colours::white.withAlpha (0.96f));
                g.fillPath (hp);
                g.setColour (Palette::metalHi);
                g.strokePath (hp, juce::PathStrokeType (1.2f));
                g.fillEllipse (hx - 2.3f, hy - hs * 0.88f, 4.6f, 4.6f);
            }
            else if (badgeYuru)
            {
                const float mx = badge.getCentreX(), my = badge.getCentreY() + 2.0f;
                g.setColour (juce::Colour (0xfffffdf8));
                g.fillRoundedRectangle (mx - 11.0f, my - 6.5f, 22.0f, 6.0f, 3.0f);
                g.fillRoundedRectangle (mx - 11.0f, my + 1.5f, 22.0f, 5.5f, 2.8f);
                g.setColour (Palette::salmon);
                g.fillRoundedRectangle (mx - 12.0f, my - 1.5f, 24.0f, 3.5f, 1.7f);
                g.fillEllipse (mx - 3.5f, my - 11.5f, 7.0f, 7.0f);
            }
            else
            {
                const float bars[] = { 10.0f, 20.0f, 28.0f, 16.0f, 22.0f };
                g.setColour (Palette::readableOn (Palette::yellow));
                for (int i = 0; i < 5; ++i)
                {
                    const float bx = 29.5f + (float) i * 5.8f;
                    g.fillRoundedRectangle (bx, 35.0f - bars[i] * 0.5f, 3.0f, bars[i], 1.5f);
                }
            }
        }
    }
    else
    {
        g.setColour (Palette::yellow);
        g.fillRoundedRectangle (24.0f, 18.0f, 38.0f, 38.0f, 11.0f);
        g.setColour (Palette::readableOn (Palette::yellow));
        const float bars[] = { 9, 19, 27, 14 };
        for (int i = 0; i < 4; ++i) g.fillRoundedRectangle (33.0f + i * 6.0f, 37.0f - bars[i] * 0.5f, 3.0f, bars[i], 1.5f);
    }
    const bool narrowTitle = (! overviewUpdateRect.isEmpty() || ! vividReturnPillRect.isEmpty());
    text ("VocalGzzio",
          { 70, 9, narrowTitle ? 102 : 162, 23 },
          narrowTitle ? 19.0f : 22.0f, Palette::ink, true);

    if (liteMode)
    {
        g.setColour (Palette::panelLn);
        g.drawHorizontalLine (64, 24.0f, (float) getWidth() - 24.0f);
    }
    else
    {
        const juce::Colour divCol = (overviewLayoutMode == 1 || liverTheme())   ? Palette::salmon
                                  : (overviewLayoutMode == 2 || themeMode == 9) ? Palette::yellow : Palette::ice;
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, 24.0f, 63.0f,
                                                 divCol.withAlpha (0.55f), (float) getWidth() * 0.5f, 63.0f, false));
        g.fillRect (24.0f, 62.5f, (float) getWidth() * 0.5f - 24.0f, 1.5f);
        g.setGradientFill (juce::ColourGradient (divCol.withAlpha (0.55f), (float) getWidth() * 0.5f, 63.0f,
                                                 juce::Colours::transparentBlack, (float) getWidth() - 24.0f, 63.0f, false));
        g.fillRect ((float) getWidth() * 0.5f, 62.5f, (float) getWidth() * 0.5f - 24.0f, 1.5f);
    }
    if (! srcModeLabelArea.isEmpty())
        text (language->src_label(), srcModeLabelArea.withTrimmedRight (6), 15, Palette::inkSoft, true, juce::Justification::centredRight);
}

void VocalGzzioContent::paintOverview (juce::Graphics& dstG)
{
    if (overviewLayoutMode == 4)
    {
        paintVividHeroOverview (dstG);
        return;
    }

    GzzioLnF::setUseKawaiiFont (knobInnerArtOn && pastelTheme() && (accessMode == 0 || accessMode == 2));

    auto runPass = [&] (juce::Graphics& g, bool staticPass)
    {
    auto text = [&] (const juce::String& value, juce::Rectangle<int> r, float height, juce::Colour colour, bool bold = false,
                     juce::Justification just = juce::Justification::centredLeft)
    {
        g.setColour (colour);
        fitText (g, value, r, just, juce::jmax (14.0f, height), bold);
    };

    if (staticPass)
        paintOverviewStaticBackdrop (g);

    if (! staticPass && g.clipRegionIntersects ({ 0, 0, getWidth(), 124 }))
    {
        const int legId = processor.getLegacyVersionId();
        const bool isLeg = (legId > 0);
        const auto& vSpec = getLegacyVersionSpec (legId);
        const juce::Rectangle<int> verR (70, 33, 160, 23);
        const auto vf = verR.toFloat();
        const auto vCol = isLeg ? Palette::yellow : Palette::ice;
        g.setColour (isLeg ? vCol.withAlpha (0.28f) : vCol.withAlpha (0.16f));
        g.fillRoundedRectangle (vf, 6.5f);
        g.setColour (isLeg ? vCol.withAlpha (0.90f) : vCol.withAlpha (0.75f));
        g.drawRoundedRectangle (vf.reduced (0.5f), 6.5f, 1.2f);
        g.setColour (Palette::accentOn (isLeg ? vCol : Palette::ink, Palette::panel));
        const juce::String vLabel = isLeg
            ? (juce::String (vSpec.verTag) + juce::String::fromUTF8 (" ▼ ") + language->T ("世代再現", "Legacy"))
            : (juce::String ("v") + JucePlugin_VersionString + juce::String::fromUTF8 (" ▼ ") + language->T ("歴代切替", "Versions"));
        fitText (g, vLabel, verR.reduced (5, 1), juce::Justification::centred, 15.5f, true);

        if (! vividReturnPillRect.isEmpty())
        {
            const auto vpf = vividReturnPillRect.toFloat();
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff00d4ff).withAlpha (0.30f), vpf.getX(), vpf.getY(),
                                                     juce::Colour (0xffd946ef).withAlpha (0.30f), vpf.getRight(), vpf.getBottom(), false));
            g.fillRoundedRectangle (vpf, 6.0f);
            g.setColour (juce::Colour (0xff22d3ee));
            g.drawRoundedRectangle (vpf.reduced (0.5f), 6.0f, 1.2f);
            g.setColour (Palette::ink);
            fitText (g, "VIVID", vividReturnPillRect.reduced (3, 1), juce::Justification::centred, 12.0f, true);
        }

        if (! overviewUpdateRect.isEmpty())
        {
            const auto uf = overviewUpdateRect.toFloat();
            g.setColour (Palette::yellow.withAlpha (0.28f));
            g.fillRoundedRectangle (uf, 6.0f);
            g.setColour (Palette::yellow);
            g.drawRoundedRectangle (uf.reduced (0.5f), 6.0f, 1.3f);
            g.setColour (Palette::accentOn (Palette::yellow, Palette::panel));
            fitText (g, "NEW " + latestUpdateTag,
                     overviewUpdateRect.reduced (3, 1), juce::Justification::centred, 12.0f, true);
        }
    }

    // ---- 1段目中央: 4種ワークスペース配置アーキテクチャ切替ピル ＋ [軽量] ＋ [入出力モノ] ＋ [外部出力] ----
    if (! staticPass && g.clipRegionIntersects ({ 0, 0, getWidth(), 124 }))
    {
        auto drawHeaderPill = [&] (juce::Rectangle<int> ri, bool active, juce::Colour col, const juce::String& label)
        {
            if (ri.isEmpty() || ! g.clipRegionIntersects (ri.expanded (3))) return;
            const auto r = ri.toFloat();
            const bool lightHdr = (! nightTheme()) && (pastelTheme() || Palette::panel.getPerceivedBrightness() > 0.55f);
            const float pillRad = (knobInnerArtOn && pastelTheme()) ? r.getHeight() * 0.5f : 6.0f;
            if (liteMode)
            {
                g.setColour (active ? col.withAlpha (0.35f) : Palette::panel2);
                g.fillRoundedRectangle (r, pillRad);
            }
            else if (lightHdr)
            {
                if (! knobInnerArtOn)
                {
                    // モダン・ライトスタジオ・フラットマットヘッダピル（白グロス反射なし・高視認純白/濃紺文字）
                    const auto topC = active ? col.brighter (0.04f) : Palette::panel2.brighter (0.02f);
                    const auto botC = active ? col.darker   (0.06f) : Palette::panel2.darker   (0.03f);
                    g.setGradientFill (juce::ColourGradient (topC, r.getX(), r.getY(), botC, r.getX(), r.getBottom(), false));
                    g.fillRoundedRectangle (r, pillRad);
                    g.setColour (active ? col.darker (0.24f) : Palette::panelLn.darker (0.12f));
                    g.drawRoundedRectangle (r.reduced (0.5f), pillRad, active ? 1.4f : 1.0f);
                    g.setColour (active ? Palette::readableOn (col) : Palette::ink);
                    fitText (g, label, ri.reduced (2, 0), juce::Justification::centred, 13.5f, active);
                    return;
                }
                // クチュール・エナメル＆ボタニカル明色・ヘッダーピル
                g.setColour (Palette::panelLn.withAlpha (active ? 0.38f : 0.24f));
                g.fillRoundedRectangle (r.translated (0.0f, 1.8f), pillRad);
                const auto topC = active ? col.brighter (0.06f) : Palette::panel.brighter (0.04f);
                const auto botC = active ? col.darker (0.08f)   : Palette::panel2;
                g.setGradientFill (juce::ColourGradient (topC, r.getX(), r.getY(), botC, r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, pillRad);
                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (active ? 0.18f : 0.65f), r.getX(), r.getY() + 1.0f,
                                                         juce::Colours::transparentWhite, r.getX(), r.getY() + r.getHeight() * 0.45f, false));
                g.fillRoundedRectangle (r.reduced (2.0f, 1.0f).withHeight (r.getHeight() * 0.44f), pillRad * 0.85f);
                const juce::Colour goldBorder = liverTheme() ? Palette::metalMid : Palette::panelLn.darker (0.18f);
                g.setColour (active ? col.darker (0.28f) : goldBorder);
                g.drawRoundedRectangle (r.reduced (0.5f), pillRad, active ? 1.8f : 1.3f);
                g.setColour (active ? Palette::readableOn (col) : Palette::ink);
                fitText (g, label, ri.reduced (2, 0), juce::Justification::centred, 14.0f, true);
                return;
            }
            else
            {
                g.setColour (pastelTheme() ? col.withAlpha (active ? 0.24f : 0.10f)
                                           : juce::Colours::black.withAlpha (active ? 0.22f : 0.10f));
                g.fillRoundedRectangle (r.translated (0.0f, 1.2f), pillRad);
                const auto topC = active ? col.withAlpha (pastelTheme() ? 0.30f : 0.28f) : Palette::panel2.brighter (0.04f).withAlpha (0.94f);
                const auto botC = active ? col.darker (0.14f).withAlpha (0.20f)          : Palette::panel2.darker (0.04f).withAlpha (0.94f);
                g.setGradientFill (juce::ColourGradient (topC, r.getX(), r.getY(), botC, r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, pillRad);
                g.setColour (juce::Colours::white.withAlpha (pastelTheme() ? 0.65f : (active ? 0.20f : 0.08f)));
                g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f), r.getX() + 6.0f, r.getRight() - 6.0f);
                if (active)
                {
                    g.setColour (col.withAlpha (0.90f));
                    g.fillRoundedRectangle (r.getX() + 8.0f, r.getBottom() - 3.0f, r.getWidth() - 16.0f, 2.0f, 1.0f);
                }
            }
            g.setColour (active ? col : (liverTheme() ? Palette::metalMid : Palette::panelLn.withAlpha (0.65f)));
            g.drawRoundedRectangle (r.reduced (0.5f), pillRad, active ? 1.5f : 1.0f);
            g.setColour (active ? Palette::ink : Palette::inkSoft);
            fitText (g, label, ri.reduced (2, 0), juce::Justification::centred, 13.5f, active);
        };

        const int pillEraNow = processor.getActiveUiEra();
        if (! knobInnerArtOn && ! archPillRects[0].isEmpty() && ! archPillRects[3].isEmpty() && Palette::panel.getPerceivedBrightness() <= 0.55f)
        {
            const auto tray1 = archPillRects[0].getUnion (archPillRects[3]).expanded (3, 3).toFloat();
            g.setColour (Palette::bgBot.withAlpha (0.88f));
            g.fillRoundedRectangle (tray1, 8.0f);
            g.setColour (Palette::panelLn.withAlpha (0.55f));
            g.drawRoundedRectangle (tray1.reduced (0.5f), 8.0f, 1.0f);
            if (! litePillRect.isEmpty() && ! latBadgeArea.isEmpty())
            {
                const auto tray2 = litePillRect.getUnion (latBadgeArea).expanded (3, 3).toFloat();
                g.setColour (Palette::bgBot.withAlpha (0.88f));
                g.fillRoundedRectangle (tray2, 8.0f);
                g.setColour (Palette::panelLn.withAlpha (0.55f));
                g.drawRoundedRectangle (tray2.reduced (0.5f), 8.0f, 1.0f);
            }
        }
        const char* pillJa[4] = { oceanStarTheme() ? "天球水鏡" : (pillEraNow >= 600 ? "CARBON" : "ARGON"), "LIVER", "STUDIO", "従来" };
        const char* pillEn[4] = { oceanStarTheme() ? "HORIZON"  : (pillEraNow >= 600 ? "CARBON" : "ARGON"), "LIVER", "STUDIO", "CLASSIC" };
        const juce::Colour pillCols[4] = { Palette::ice, Palette::salmon, Palette::yellow, Palette::blue };
        for (int i = 0; i < 4; ++i)
        {
            drawHeaderPill (archPillRects[(size_t) i], overviewLayoutMode == i, pillCols[i],
                            juce::String::fromUTF8 (language->english ? pillEn[i] : pillJa[i]));
        }

        // [軽量 / LITE] ワンタッチ省負荷モードピル
        drawHeaderPill (litePillRect, liteMode, Palette::green, language->T ("軽量", "LITE"));

        // [入出力モノラル / MONO] 入力・出力モノラル／ステレオ切替ピル
        if (! routePillRect.isEmpty())
        {
            const int rMode = processor.getInputRouteMode();
            const bool outMono = processor.getOutputMonoMode();
            const bool rActive = outMono || (rMode != 4);
            const auto rCol = outMono ? Palette::blue : Palette::ice;
            const char* rJa[5] = { "入:自動モノ", "入:IN1モノ", "入:IN2モノ", "入:1+2モノ", "ステレオ" };
            const char* rEn[5] = { "IN:AUTO-M",  "IN:1-MONO",  "IN:2-MONO",  "IN:1+2-M",   "STEREO"   };
            const int idx = juce::jlimit (0, 4, rMode);
            const juce::String rLabel = outMono
                ? language->T ("入出力:モノ", "I/O:MONO")
                : juce::String::fromUTF8 (language->english ? rEn[idx] : rJa[idx]);
            drawHeaderPill (routePillRect, rActive, rCol, rLabel);
        }

        // [外部出力] VocalGzzio Driver (WDM) / SYNCROOM / VB-CABLE 同時出力ブリッジピル
        if (! streamPillRect.isEmpty())
        {
            const bool sOn = processor.getStreamOut().isRunning();
            const bool isVgWdm = sOn && processor.getStreamOut().getDeviceName().containsIgnoreCase ("VocalGzzio");
            drawHeaderPill (streamPillRect, sOn, sOn ? Palette::green : Palette::salmon,
                            sOn ? (isVgWdm ? language->T ("●WDM出力中", "WDM ON")
                                           : language->T ("●SYNC中", "SYNC ON"))
                                : language->T ("外部出力", "SYNC OUT"));
        }

        // [歌枠 / 雑談MC] 歌設定を保ったまま残響・エコー・ハモリを一時オフにするライブ切替ピル
        if (! talkPillRect.isEmpty())
        {
            const bool isTalk = processor.getLiveTalkMode();
            drawHeaderPill (talkPillRect, isTalk, isTalk ? Palette::yellow : Palette::ice,
                            isTalk ? language->T ("雑談MC中", "MC TALK") : language->T ("歌枠/MC", "SING/MC"));
        }

        // [5秒試聴] 5秒録って手放し聴き比べできる試聴ルーパーピル（録音中・再生中はプログレスバーも表示）
        if (! loopPillRect.isEmpty())
        {
            const int aState = processor.getAuditionState();
            const bool aActive = (aState != VocalGzzioProcessor::AuditionOff);
            const auto aCol = (aState == VocalGzzioProcessor::AuditionRecording) ? Palette::salmon
                            : (aState == VocalGzzioProcessor::AuditionPlaying)   ? Palette::green : Palette::blue;
            const juce::String aLabel = (aState == VocalGzzioProcessor::AuditionRecording)
                ? language->T ("●録音中...", "●REC 5s")
                : (aState == VocalGzzioProcessor::AuditionPlaying)
                    ? language->T ("▶試聴再生", "LOOP ON")
                    : language->T ("5秒試聴", "5s LOOP");
            drawHeaderPill (loopPillRect, aActive, aCol, aLabel);
            if (aActive)
            {
                const float prog = juce::jlimit (0.0f, 1.0f, processor.getAuditionProgress());
                auto bar = loopPillRect.toFloat().reduced (8.0f, 0.0f);
                bar = bar.withTop (bar.getBottom() - 3.5f).withHeight (2.2f);
                g.setColour (Palette::panel.withAlpha (0.65f));
                g.fillRoundedRectangle (bar, 1.1f);
                g.setColour (aCol);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * prog), 1.1f);
            }
        }

        // [咳ミュート] 咳払い・くしゃみ瞬間無音遮断ピル（8ms滑らかフェード・残響鳴り残り防止）
        if (! coughPillRect.isEmpty())
        {
            const bool cMute = processor.getCoughMute();
            drawHeaderPill (coughPillRect, cMute, cMute ? Palette::salmon : Palette::inkSoft,
                            cMute ? language->T ("🔇消音中", "MUTED") : language->T ("🔇ミュート", "MUTE"));
        }

        // v8.0.0: 14ノブ画面・右上『統一5画面ナビゲーションドック』描画
        if (processor.getLegacyVersionId() == 0 && ! ovNavTabRects[0].isEmpty())
        {
            const bool lightNav = (! nightTheme()) && Palette::panel.getPerceivedBrightness() > 0.55f;
            const juce::Rectangle<float> navTray (1207.0f, 18.0f, 351.0f, 38.0f);
            g.setColour (lightNav ? Palette::panel2.darker (0.04f) : juce::Colour (0xff0c111b));
            g.fillRoundedRectangle (navTray, 8.0f);
            g.setColour (lightNav ? Palette::panelLn : juce::Colour (0xff273449));
            g.drawRoundedRectangle (navTray.reduced (0.5f), 8.0f, 1.0f);

            const juce::String navLbls[4] = {
                language->T ("🎛 メイン",   "🎛 Main"),
                language->T ("★ かんたん", "★ Easy"),
                language->T ("🌸 ゆるふわ", "🌸 Pastel"),
                language->T ("🎚 14ノブ",   "🎚 14-Knob")
            };
            const juce::Colour navCols[4] = {
                juce::Colour (0xffff8a2a),
                Palette::green,
                juce::Colour (0xfff47296),
                juce::Colour (0xff38bdf8)
            };
            for (int ti = 0; ti < 4; ++ti)
            {
                const auto& tr = ovNavTabRects[(size_t) ti];
                const auto tf = tr.toFloat();
                const bool act = (ti == 3);
                if (act)
                {
                    g.setColour (navCols[ti].withAlpha (lightNav ? 0.22f : 0.30f));
                    g.fillRoundedRectangle (tf, 6.0f);
                    g.setColour (navCols[ti]);
                    g.drawRoundedRectangle (tf.reduced (0.5f), 6.0f, 1.5f);
                    g.fillRoundedRectangle (tf.getX() + 10.0f, tf.getBottom() - 2.6f, tf.getWidth() - 20.0f, 2.0f, 1.0f);
                }
                g.setColour (act ? (lightNav ? Palette::ink : juce::Colours::white)
                                 : (lightNav ? Palette::inkSoft : juce::Colour (0xffcbd5e1)));
                fitText (g, navLbls[ti], tr.reduced (2, 0), juce::Justification::centred, 12.6f, true);
            }
        }

        // [BGM・録音・診断] カラオケ伴奏・1クリックWAV録音・30秒さかのぼり・声質ターゲット診断ピル
        if (! stagePillRect.isEmpty())
        {
            const bool recOn = processor.isWavRecording();
            const bool bgmOn = processor.isBgmPlaying();
            const bool stAct = recOn || bgmOn;
            const auto stCol = recOn ? Palette::salmon : (bgmOn ? Palette::green : Palette::yellow);
            const juce::String stLab = recOn
                ? language->T ("●WAV録音中", "●WAV REC")
                : bgmOn
                    ? language->T ("▶BGM再生中", "▶BGM ON")
                    : language->T ("BGM・録音", "BGM/REC");
            drawHeaderPill (stagePillRect, stAct, stCol, stLab);
            if (bgmOn)
            {
                const float prog = juce::jlimit (0.0f, 1.0f, processor.getBgmProgress());
                auto bar = stagePillRect.toFloat().reduced (8.0f, 0.0f);
                bar = bar.withTop (bar.getBottom() - 3.5f).withHeight (2.2f);
                g.setColour (Palette::panel.withAlpha (0.65f));
                g.fillRoundedRectangle (bar, 1.1f);
                g.setColour (stCol);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * prog), 1.1f);
            }
        }
    }

    const int eraNow = processor.getActiveUiEra();
    const bool isClassicV4 = (eraNow <= 433 && ! showAllKnobs);
    if (! staticPass && g.clipRegionIntersects ({ 0, 0, getWidth(), 124 }))
    {
        const auto latencyMs = 1000.0 * processor.addedLatencySamples() / juce::jmax (1.0, processor.getTunerSampleRate());
        if (isClassicV4)
        {
            const auto lb = latBadgeArea.toFloat();
            g.setColour (Palette::panel2);
            g.fillRoundedRectangle (lb, 7.0f);
            g.setColour (Palette::panelLn);
            g.drawRoundedRectangle (lb.reduced (0.5f), 7.0f, 1.0f);
            g.setColour (Palette::inkSoft);
            fitText (g, language->T ("追加遅延", "Latency"),
                     { latBadgeArea.getX() + 12, latBadgeArea.getY(), 72, latBadgeArea.getHeight() },
                     juce::Justification::centredLeft, 13.0f, false);
            g.setColour (Palette::green);
            fitText (g, "+" + juce::String (latencyMs, 1) + " ms",
                     { latBadgeArea.getX() + 84, latBadgeArea.getY(), latBadgeArea.getWidth() - 96, latBadgeArea.getHeight() },
                     juce::Justification::centredRight, 14.0f, true);
        }
        else
        {
            const int legId = processor.getLegacyVersionId();
            const bool isLeg = (legId > 0);
            const auto lb = latBadgeArea.toFloat();
            if (isLeg)
            {
                const auto& vSpec = getLegacyVersionSpec (legId);
                const auto bCol = Palette::yellow;
                g.setColour (bCol.withAlpha (0.20f));
                g.fillRoundedRectangle (lb, 6.0f);
                g.setColour (bCol.withAlpha (0.85f));
                g.drawRoundedRectangle (lb.reduced (0.5f), 6.0f, 1.3f);
                g.setColour (Palette::ink);
                fitText (g, juce::String (vSpec.verTag) + juce::String::fromUTF8 (" ▼"),
                         { latBadgeArea.getX() + 2, latBadgeArea.getY() + 2, latBadgeArea.getWidth() - 4, 16 },
                         juce::Justification::centred, 11.5f, true);
                g.setColour (Palette::inkSoft);
                fitText (g, juce::String (processor.getLegacyEcoGate() ? "ECO " : "") + juce::String (latencyMs, 1) + "ms",
                         { latBadgeArea.getX() + 2, latBadgeArea.getY() + 17, latBadgeArea.getWidth() - 4, 15 },
                         juce::Justification::centred, 10.5f, true);
            }
            else
            {
                const bool ecoNow = processor.getDawLiveEcoMode();
                const float dspPct = processor.getDawPeakCpuPct();
                const uint32_t drops = processor.getDawHostDropouts() + processor.getDawPluginOverruns();
                const auto bCol = (drops > 0 || dspPct >= 65.0f) ? Palette::salmon
                                : ecoNow                         ? Palette::green
                                : (dspPct >= 35.0f)              ? Palette::yellow
                                                                 : Palette::blue;
                g.setColour ((ecoNow || drops > 0) ? bCol.withAlpha (0.16f) : Palette::panel2);
                g.fillRoundedRectangle (lb, 6.0f);
                g.setColour ((ecoNow || drops > 0) ? bCol.withAlpha (0.82f) : Palette::panelLn);
                g.drawRoundedRectangle (lb.reduced (0.5f), 6.0f, (ecoNow || drops > 0) ? 1.3f : 1.0f);

                g.setColour ((ecoNow || drops > 0) ? Palette::ink : Palette::ink);
                const juce::String topTxt = ecoNow
                    ? (knobInnerArtOn ? language->T ("⚡超低負荷", "⚡LIVE ECO") : language->T ("超低負荷ON", "LIVE ECO"))
                    : ("DSP " + juce::String (juce::jlimit (0, 99, juce::roundToInt (dspPct))) + "%");
                fitText (g, topTxt,
                         { latBadgeArea.getX() + 2, latBadgeArea.getY() + 2, latBadgeArea.getWidth() - 4, 16 },
                         juce::Justification::centred, 11.0f, true);

                g.setColour (drops > 0 ? Palette::salmon : (ecoNow ? Palette::green : Palette::inkSoft));
               #if VOCALGZZIO_TRIAL
                const juce::String botTxt = (drops > 0)
                    ? (knobInnerArtOn ? language->T ("⚠途切検知", "⚠DROPOUT") : language->T ("途切検知", "DROPOUT"))
                    : (language->T ("体験 ", "TR ") + juce::String (latencyMs, 1) + "ms");
               #else
                const juce::String botTxt = (drops > 0)
                    ? (knobInnerArtOn ? language->T ("⚠途切検知", "⚠DROPOUT") : language->T ("途切検知", "DROPOUT"))
                    : ((liteMode ? "ECO " : "+") + juce::String (latencyMs, 1) + "ms");
               #endif
                fitText (g, botTxt,
                         { latBadgeArea.getX() + 2, latBadgeArea.getY() + 17, latBadgeArea.getWidth() - 4, 15 },
                         juce::Justification::centred, 10.2f, drops > 0 || ecoNow || liteMode);
            }
        }

        if (isClassicV4)
        {
            text (language->T ("仕上がり", "FINISH"), { 24, 72, 82, 40 }, 16.5f, Palette::inkSoft, true, juce::Justification::centredLeft);
        }
        else
        {
            const juce::Rectangle<int> pb (24, 72, 86, 40);
            const bool has3Axis = (voiceBox.getSelectedId() > 0 || micBox.getSelectedId() > 0 || eqPresetBox.getSelectedId() > 0);
            g.setColour (has3Axis ? Palette::blue.withAlpha (0.16f) : Palette::panel2);
            g.fillRoundedRectangle (pb.toFloat(), 6.0f);
            g.setColour (has3Axis ? Palette::blue.withAlpha (0.78f) : Palette::panelLn);
            g.drawRoundedRectangle (pb.toFloat().reduced (0.5f), 6.0f, 1.0f);
            text (language->T ("仕上がり", "FINISH"), { 26, 73, 82, 20 }, 14.5f, Palette::ink, true, juce::Justification::centred);
            text (language->T ("3軸 ▼", "3D ▼"),      { 26, 91, 82, 18 }, 11.5f, has3Axis ? Palette::blue : Palette::inkSoft, true, juce::Justification::centred);
        }
    }

    const bool effLite = effectiveLiteMode();
    // 標準スタジオモード(!knobInnerArtOn)では濁りのないソリッド・マットカード(0.98f)、装飾アートON時のみ風景半透明ガラス調
    const float cardAlpha = (! knobInnerArtOn || effLite || accessMode == 1 || accessMode == 3) ? 0.98f
                          : (themeMode == 0) ? 0.88f
                          : oceanStarTheme() ? 0.38f
                          : liverTheme() ? 0.96f
                          : (themeMode == 2 || themeMode == 4 || themeMode == 6) ? 0.86f
                          : (themeMode == 1 || themeMode == 8 || themeMode == 9) ? 0.94f : 1.0f;

    // ★ マルチペルソナ・デザイン造形判定（標準時は端正なプロスタジオ造形、装飾ON時のみキラキラ・ゆるふわ造形）
    const bool isYuruStyle   = knobInnerArtOn && (themeMode == 1 || themeMode == 8);
    const bool isLiverStyle  = knobInnerArtOn && (liverTheme() || (overviewLayoutMode == 1 && ! isYuruStyle && themeMode != 9 && ! oceanStarTheme()));
    const bool isNatureAura  = knobInnerArtOn && (themeMode == 2 || themeMode == 3 || themeMode == 4 || oceanStarTheme());
    const bool isStudioStyle = (themeMode == 9) || (overviewLayoutMode == 2 && ! isLiverStyle && ! isYuruStyle && ! oceanStarTheme());
    const bool isSciFiStyle  = ! (isLiverStyle || isYuruStyle || isNatureAura || isStudioStyle) && (overviewLayoutMode == 0);

    // 8角形チャンファー（斜めカット装甲プレート）パス生成ヘルパー
    auto makeChamferPath = [] (juce::Rectangle<float> b, float ch)
    {
        juce::Path p;
        p.startNewSubPath (b.getX() + ch, b.getY());
        p.lineTo (b.getRight() - ch, b.getY());
        p.lineTo (b.getRight(), b.getY() + ch);
        p.lineTo (b.getRight(), b.getBottom() - ch);
        p.lineTo (b.getRight() - ch, b.getBottom());
        p.lineTo (b.getX() + ch, b.getBottom());
        p.lineTo (b.getX(), b.getBottom() - ch);
        p.lineTo (b.getX(), b.getY() + ch);
        p.closeSubPath();
        return p;
    };

    // ハート＆4芒星＆リボン描画ヘルパー（Vライバー・女子向けデザイン用）
    auto drawHeartShape = [&] (float hx, float hy, float hs, juce::Colour col)
    {
        juce::Path hp;
        hp.startNewSubPath (hx, hy + hs * 0.58f);
        hp.cubicTo (hx - hs * 1.08f, hy - hs * 0.10f, hx - hs * 0.56f, hy - hs * 0.92f, hx, hy - hs * 0.28f);
        hp.cubicTo (hx + hs * 0.56f, hy - hs * 0.92f, hx + hs * 1.08f, hy - hs * 0.10f, hx, hy + hs * 0.58f);
        hp.closeSubPath();
        g.setColour (col);
        g.fillPath (hp);
    };
    auto drawSparkle4 = [&] (float sx, float sy, float sr, juce::Colour col)
    {
        juce::Path sp;
        for (int p = 0; p < 8; ++p)
        {
            const float a = (float) p * juce::MathConstants<float>::pi * 0.25f;
            const float rad = (p % 2 == 0) ? sr : sr * 0.34f;
            const float px = sx + std::cos (a) * rad, py = sy + std::sin (a) * rad;
            if (p == 0) sp.startNewSubPath (px, py); else sp.lineTo (px, py);
        }
        sp.closeSubPath();
        g.setColour (col);
        g.fillPath (sp);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillEllipse (sx - sr * 0.22f, sy - sr * 0.22f, sr * 0.44f, sr * 0.44f);
    };
    auto drawRibbonBow = [&] (float rx, float ry, float rw, juce::Colour col)
    {
        juce::Path bow;
        bow.startNewSubPath (rx, ry);
        bow.cubicTo (rx - rw, ry - rw * 0.72f, rx - rw, ry + rw * 0.72f, rx, ry);
        bow.cubicTo (rx + rw, ry - rw * 0.72f, rx + rw, ry + rw * 0.72f, rx, ry);
        bow.closeSubPath();
        g.setColour (col);
        g.fillPath (bow);
        g.setColour (juce::Colours::white.withAlpha (0.80f));
        g.fillEllipse (rx - rw * 0.22f, ry - rw * 0.22f, rw * 0.44f, rw * 0.44f);
    };

    auto card = [&] (juce::Rectangle<int> r, juce::Colour accent)
    {
        if (! g.clipRegionIntersects (r.expanded (8))) return;
        const auto rf = r.toFloat();
        if (effLite || accessMode == 1 || accessMode == 3)
        {
            g.setColour (Palette::panel);
            g.fillRoundedRectangle (rf, 14.0f);
            // セクション見出し行の視認性を高めるマット帯
            if (accessMode == 1)
            {
                g.setColour (Palette::panel2);
                g.fillRoundedRectangle (rf.withHeight (46.0f), 14.0f);
                g.setColour (accent);
                g.drawLine (rf.getX() + 12.0f, rf.getY() + 46.0f, rf.getRight() - 12.0f, rf.getY() + 46.0f, 2.2f);
                g.setColour (Palette::panelLn);
                g.drawRoundedRectangle (rf.reduced (0.8f), 14.0f, 2.2f);
                g.setColour (accent);
                g.fillRoundedRectangle (rf.getX() + 12.0f, rf.getY() + 10.0f, 6.0f, 26.0f, 3.0f);
            }
            else
            {
                g.setColour (Palette::panel2.withAlpha (0.65f));
                g.fillRoundedRectangle (rf.withHeight (45.0f), 14.0f);
                g.setColour (Palette::panelLn);
                g.drawLine (rf.getX() + 14.0f, rf.getY() + 45.0f, rf.getRight() - 14.0f, rf.getY() + 45.0f, 1.0f);
                g.drawRoundedRectangle (rf.reduced (0.5f), 14.0f, 1.2f);
                g.setColour (accent);
                g.fillRoundedRectangle (rf.getX() + 14.0f, rf.getY() + 13.0f, 4.0f, 20.0f, 2.0f);
            }
            return;
        }

        if (! knobInnerArtOn)
        {
            // ★ Vivid Good-Design Island Card & Frosted Four-Seasons Glass:
            //    簡素な1px線ボックスから脱却し、立体アノダイズド階層・鮮烈な機能色ヘッダー光帯・日本の四季絵画を美しく透かすすりガラス質感を両立
            const bool lightCard   = Palette::panel.getPerceivedBrightness() > 0.55f;
            const bool scenicGlass = (themeMode == 2 || oceanStarTheme());
            const float effAlpha   = scenicGlass ? 0.80f : cardAlpha;
            const float rad        = 13.0f;
            g.setColour (lightCard ? juce::Colours::black.withAlpha (0.12f) : juce::Colours::black.withAlpha (0.48f));
            g.fillRoundedRectangle (rf.translated (0.0f, 3.5f), rad);
            g.setGradientFill (juce::ColourGradient (
                Palette::panel.brighter (lightCard ? 0.02f : 0.06f).withMultipliedAlpha (effAlpha), rf.getX(), rf.getY(),
                Palette::panel.darker   (lightCard ? 0.03f : 0.14f).withMultipliedAlpha (effAlpha), rf.getX(), rf.getBottom(), false));
            g.fillRoundedRectangle (rf, rad);

            {
                juce::Path hdrClip;
                hdrClip.addRoundedRectangle (rf.getX(), rf.getY(), rf.getWidth(), 45.0f, rad, rad, true, true, false, false);
                g.setGradientFill (juce::ColourGradient (
                    accent.withAlpha (lightCard ? 0.18f : 0.24f), rf.getX(), rf.getY(),
                    Palette::panel2.withAlpha (scenicGlass ? 0.58f : 0.82f), rf.getX() + rf.getWidth() * 0.72f, rf.getY(), false));
                g.fillPath (hdrClip);
            }

            // 上端エッジのシャープなハイライト＆ヘッダー下の鮮彩レーザーライン
            g.setColour (juce::Colours::white.withAlpha (lightCard ? 0.65f : 0.09f));
            g.fillRect (rf.reduced (14.0f, 0.0f).withHeight (1.0f).translated (0.0f, 1.0f));
            g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.92f), rf.getX() + 12.0f, rf.getY() + 45.0f,
                                                     accent.withAlpha (0.12f), rf.getRight() - 12.0f, rf.getY() + 45.0f, false));
            g.fillRect (rf.getX() + 12.0f, rf.getY() + 44.5f, rf.getWidth() - 24.0f, 1.6f);

            g.setColour (accent.interpolatedWith (Palette::panelLn, 0.62f).withAlpha (scenicGlass ? 0.85f : 0.92f));
            g.drawRoundedRectangle (rf.reduced (0.5f), rad, 1.25f);

            // 左上見出しのビビッド発光ピルマーカー
            g.setColour (accent.withAlpha (0.28f));
            g.fillRoundedRectangle (rf.getX() + 10.5f, rf.getY() + 11.5f, 8.0f, 22.0f, 4.0f);
            g.setColour (accent);
            g.fillRoundedRectangle (rf.getX() + 12.5f, rf.getY() + 13.5f, 4.0f, 18.0f, 2.0f);
            return;
        }

        // 1. MIDNIGHT LANTERN BOKEH & STUDIO: 宵闇サファイア・クリスタル＆花火綿毛ボケ＆シャンパンゴールド宝飾リムカード
        if (isSciFiStyle)
        {
            const float rad = 14.0f;
            if (themeMode == 0)
            {
                g.setColour (juce::Colours::black.withAlpha (0.52f));
                g.fillRoundedRectangle (rf.translated (0.0f, 4.2f), rad);
                const auto topBg = juce::Colour (0xff071028).withMultipliedAlpha (cardAlpha);
                const auto botBg = juce::Colour (0xff030714).withMultipliedAlpha (juce::jmin (0.95f, cardAlpha + 0.05f));
                g.setGradientFill (juce::ColourGradient (topBg, rf.getX(), rf.getY(), botBg, rf.getX(), rf.getBottom(), false));
                g.fillRoundedRectangle (rf, rad);

                // カード内部の純粋な深紺キャンバス上に「光の綿毛（タンポポ状の花火フィラメント）」とシネマ玉ボケを直接描画（茶濁りゼロ！）
                {
                    juce::Path cClip;
                    cClip.addRoundedRectangle (rf.reduced (1.2f), rad - 1.0f);
                    juce::Graphics::ScopedSaveState cs (g);
                    g.reduceClipRegion (cClip);

                    // 下辺エッジのみをほんのり照らす暖色ランタン・リムグロー（カード中央の深紺は一切濁らせない）
                    const juce::Colour cardGlow = Palette::yellow.interpolatedWith (accent, 0.48f);
                    g.setGradientFill (juce::ColourGradient (cardGlow.withAlpha (0.20f), rf.getCentreX(), rf.getBottom(),
                                                             cardGlow.withAlpha (0.0f),  rf.getCentreX(), rf.getBottom() - juce::jmin (54.0f, rf.getHeight() * 0.26f), false));
                    g.fillRect (rf.withTop (rf.getBottom() - 56.0f));

                    // カード内の2箇所に浮かぶ繊細な「花火の光の綿毛クラスタ」＆玉ボケ
                    auto drawCardDandelion = [&] (float fx, float fy, float fRad, juce::Colour fCol, float fAlpha)
                    {
                        g.setGradientFill (juce::ColourGradient (fCol.withAlpha (fAlpha * 0.42f), fx, fy,
                                                                 fCol.withAlpha (0.0f), fx + fRad, fy, true));
                        g.fillEllipse (fx - fRad, fy - fRad, fRad * 2.0f, fRad * 2.0f);
                        const int rays = 18;
                        for (int ri = 0; ri < rays; ++ri)
                        {
                            const float ang = (float) ri * juce::MathConstants<float>::twoPi / (float) rays + (fx * 0.013f);
                            const float rLen = fRad * ((ri % 3 == 0) ? 0.92f : ((ri % 2 == 0) ? 0.68f : 0.46f));
                            const float r0 = fRad * 0.10f;
                            const float x0 = fx + std::cos (ang) * r0, y0 = fy + std::sin (ang) * r0;
                            const float x1 = fx + std::cos (ang) * rLen, y1 = fy + std::sin (ang) * rLen;
                            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (fAlpha * 0.55f), x0, y0,
                                                                     fCol.withAlpha (0.0f), x1, y1, false));
                            g.drawLine (x0, y0, x1, y1, (ri % 3 == 0) ? 1.0f : 0.65f);
                            if (ri % 2 == 0)
                            {
                                g.setColour (fCol.brighter (0.35f).withAlpha (fAlpha * 0.65f));
                                g.fillEllipse (x1 - 1.3f, y1 - 1.3f, 2.6f, 2.6f);
                            }
                        }
                    };
                    drawCardDandelion (rf.getX() + rf.getWidth() * 0.18f, rf.getBottom() - rf.getHeight() * 0.24f,
                                       juce::jmin (48.0f, rf.getWidth() * 0.14f), accent, 0.34f);
                    drawCardDandelion (rf.getRight() - rf.getWidth() * 0.16f, rf.getY() + rf.getHeight() * 0.34f,
                                       juce::jmin (42.0f, rf.getWidth() * 0.12f), Palette::yellow.interpolatedWith (Palette::salmon, 0.35f), 0.28f);

                    // ソフトな大口径レンズ玉ボケ（純色 .withAlpha(0.0f) フェード）
                    const float b1x = rf.getRight() - rf.getWidth() * 0.26f, b1y = rf.getBottom() - 24.0f;
                    g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.16f), b1x, b1y,
                                                             Palette::yellow.withAlpha (0.0f),  b1x + 28.0f, b1y, true));
                    g.fillEllipse (b1x - 28.0f, b1y - 28.0f, 56.0f, 56.0f);
                    const float b2x = rf.getX() + rf.getWidth() * 0.38f, b2y = rf.getY() + 62.0f;
                    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.14f), b2x, b2y,
                                                             accent.withAlpha (0.0f),  b2x + 22.0f, b2y, true));
                    g.fillEllipse (b2x - 22.0f, b2y - 22.0f, 44.0f, 44.0f);
                }

                // 見出し帯の深紺サファイア・クリスタルシェルフ
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff102048).withAlpha (0.68f), rf.getX(), rf.getY(),
                                                         juce::Colour (0xff060d22).withAlpha (0.36f), rf.getX(), rf.getY() + 45.0f, false));
                g.fillRoundedRectangle (rf.withHeight (45.0f), rad);
            }
            else
            {
                g.setColour (juce::Colours::black.withAlpha (nightTheme() ? 0.34f : 0.12f));
                g.fillRoundedRectangle (rf.translated (0.0f, 3.0f), rad);
                const auto topBg = nightTheme() ? Palette::panel.brighter (0.04f).withMultipliedAlpha (cardAlpha)
                                                : Palette::panel.brighter (0.03f).withMultipliedAlpha (cardAlpha);
                const auto botBg = nightTheme() ? Palette::bgBot.darker   (0.14f).withMultipliedAlpha (cardAlpha)
                                                : Palette::panel.darker   (0.04f).withMultipliedAlpha (cardAlpha);
                g.setGradientFill (juce::ColourGradient (topBg, rf.getX(), rf.getY(), botBg, rf.getX(), rf.getBottom(), false));
                g.fillRoundedRectangle (rf, rad);
            }

            // ヘッダー背景のセクションカラー＆アンバー光彩グラデーション
            {
                juce::Path hdrClip;
                hdrClip.addRoundedRectangle (rf.getX() + 1.0f, rf.getY() + 1.0f, rf.getWidth() - 2.0f, 44.0f,
                                             rad - 1.0f, rad - 1.0f, true, true, false, false);
                g.setGradientFill (juce::ColourGradient (accent.withAlpha (nightTheme() ? 0.22f : 0.10f), rf.getX(), rf.getY(),
                                                         Palette::yellow.withAlpha (themeMode == 0 ? 0.08f : 0.0f), rf.getX() + rf.getWidth() * 0.80f, rf.getY(), false));
                g.fillPath (hdrClip);
            }

            // ヘッダー下部のシャンパン＆セクション色グラデーション・ライトパイプライン
            g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.82f), rf.getX() + 14.0f, (float) (r.getY() + 45),
                                                     Palette::metalMid.withAlpha (0.28f), rf.getRight() - 14.0f, (float) (r.getY() + 45), false));
            g.fillRect (rf.getX() + 14.0f, (float) (r.getY() + 45), rf.getWidth() - 28.0f, 1.4f);

            // VisionOS / Leica 風の二重スペキュラ・シャンパンゴールド＆スターライトベゼル
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (themeMode == 0 ? 0.30f : 0.14f), rf.getX(), rf.getY(),
                                                     Palette::metalMid.withAlpha (0.10f), rf.getRight(), rf.getBottom(), false));
            g.drawRoundedRectangle (rf.reduced (1.6f), rad - 1.2f, 1.0f);
            g.setColour (themeMode == 0 ? Palette::metalMid.interpolatedWith (accent, 0.38f).withAlpha (0.78f) : Palette::panelLn.withAlpha (0.72f));
            g.drawRoundedRectangle (rf.reduced (0.5f), rad, 1.35f);

            // 四隅のクロノグラフ・コーナーラグ金具＆下辺センターのオプティカル・ライトパイプバー
            if (themeMode == 0)
            {
                const float lugLen = 12.0f, inset = 3.4f;
                g.setColour (Palette::metalHi.interpolatedWith (accent, 0.45f).withAlpha (0.72f));
                g.drawLine (rf.getX() + inset, rf.getY() + rad, rf.getX() + inset, rf.getY() + rad + lugLen, 1.8f);
                g.drawLine (rf.getRight() - inset, rf.getY() + rad, rf.getRight() - inset, rf.getY() + rad + lugLen, 1.8f);
                g.drawLine (rf.getX() + inset, rf.getBottom() - rad - lugLen, rf.getX() + inset, rf.getBottom() - rad, 1.8f);
                g.drawLine (rf.getRight() - inset, rf.getBottom() - rad - lugLen, rf.getRight() - inset, rf.getBottom() - rad, 1.8f);

                const float botBarW = juce::jmin (92.0f, rf.getWidth() * 0.28f);
                g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, rf.getCentreX() - botBarW * 0.5f, rf.getBottom() - 2.4f,
                                                         accent.interpolatedWith (Palette::yellow, 0.40f).withAlpha (0.82f), rf.getCentreX(), rf.getBottom() - 2.4f, false));
                g.fillRoundedRectangle (rf.getCentreX() - botBarW * 0.5f, rf.getBottom() - 2.8f, botBarW * 0.5f, 2.0f, 1.0f);
                g.setGradientFill (juce::ColourGradient (accent.interpolatedWith (Palette::yellow, 0.40f).withAlpha (0.82f), rf.getCentreX(), rf.getBottom() - 2.4f,
                                                         juce::Colours::transparentWhite, rf.getCentreX() + botBarW * 0.5f, rf.getBottom() - 2.4f, false));
                g.fillRoundedRectangle (rf.getCentreX(), rf.getBottom() - 2.8f, botBarW * 0.5f, 2.0f, 1.0f);

                // スイス高級時計トゥールビヨン脱進機・マイクロケージ紋章（ヘッダー右奥の控えめな工芸アクセント）
                const float tourbPhase = (float) (juce::Time::getMillisecondCounter() % 12000) * 0.000523598f + rf.getX() * 0.01f;
                vg::horology_deck::TourbillonBalanceWheelVisualizer::drawTourbillonCage (
                    g,
                    { rf.getRight() - 24.0f, rf.getY() + 22.5f },
                    10.5f,
                    tourbPhase,
                    0.88f,
                    0.75f);
            }

            // 見出し左端の3Dランタン・ジュエルエンブレム
            const float gx = rf.getX() + 16.0f, gy = rf.getY() + 23.0f;
            g.setColour (accent.withAlpha (0.36f));
            g.fillEllipse (gx - 6.5f, gy - 6.5f, 13.0f, 13.0f);
            g.setGradientFill (juce::ColourGradient (Palette::metalHi, gx - 4.0f, gy - 4.0f, accent, gx + 4.0f, gy + 4.0f, false));
            g.fillEllipse (gx - 4.2f, gy - 4.2f, 8.4f, 8.4f);
            g.setColour (juce::Colours::white.withAlpha (0.92f));
            g.fillEllipse (gx - 1.8f, gy - 2.0f, 2.4f, 2.0f);
            g.setColour (Palette::ink);
            return;
        }

        // 共通ベース: ドロップシャドウ＋ソフトオーラ＋クチュール・ファンデーション下地塗り
        const float cardRad = (isLiverStyle || isYuruStyle) ? 18.0f : 16.0f;
        g.setColour (isLiverStyle ? Palette::metalDark.darker (0.35f).withAlpha (nightTheme() ? 0.38f : 0.22f)
                   : isYuruStyle  ? juce::Colour (0x266b4228)
                                  : juce::Colours::black.withAlpha (nightTheme() ? 0.32f : 0.10f));
        g.fillRoundedRectangle (rf.translated (0.0f, 3.8f), cardRad);
        g.setColour (accent.withAlpha (nightTheme() ? 0.10f : 0.08f));
        g.fillRoundedRectangle (rf.expanded (1.5f), cardRad + 1.0f);

        if (isLiverStyle && ! nightTheme())
        {
            // ♥ クチュール・クッションファンデーション下地（ロゼ／アイシーラベンダー／ミント／ハニーピーチ完全連動）
            const juce::Colour fndTop = Palette::panel;
            const juce::Colour fndMid = Palette::panel.interpolatedWith (Palette::panel2, 0.55f).interpolatedWith (accent, 0.06f);
            const juce::Colour fndBot = Palette::panel2.interpolatedWith (accent, 0.10f);
            juce::ColourGradient fndGrad (fndTop, rf.getX(), rf.getY(), fndBot, rf.getX(), rf.getBottom(), false);
            fndGrad.addColour (0.55, fndMid);
            g.setGradientFill (fndGrad);
            g.fillRoundedRectangle (rf, cardRad);
        }
        else if (isYuruStyle && ! nightTheme())
        {
            // 🍰 パティスリー・バニラカスタード〜ベイクドサブレ下地
            g.setGradientFill (juce::ColourGradient (Palette::panel, rf.getX(), rf.getY(),
                                                     Palette::panel2.interpolatedWith (Palette::panel, 0.42f), rf.getX(), rf.getBottom(), false));
            g.fillRoundedRectangle (rf, cardRad);
        }
        else if (oceanStarTheme())
        {
            // 🌌🌊🌅🍁👑 風景・季節コレクション: 背景の銀河・水紋・朝焼け・紅葉と雪が透ける高透過クリスタルガラス＋世界観別カード内質感
            g.setGradientFill (juce::ColourGradient (Palette::panel.brighter (0.08f).withMultipliedAlpha (cardAlpha), rf.getX(), rf.getY(),
                                                     Palette::mirrorBot.withMultipliedAlpha (cardAlpha * 0.85f),      rf.getX(), rf.getBottom(), false));
            g.fillRoundedRectangle (rf, cardRad);

            juce::Path cardClip;
            cardClip.addRoundedRectangle (rf.reduced (1.5f), cardRad - 1.0f);
            juce::Graphics::ScopedSaveState cs (g);
            g.reduceClipRegion (cardClip);

            if (themeMode == 15)
            {
                // 🌊 02 碧海: カード内部に揺らめく水紋コースティクス＆上縁のぷるんとした水面メニスカス反射
                ThemePainter::drawCausticWaveMesh (g, rf, Palette::ice, 0.22f, r.getX() / 40);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0x55caf0f8), rf.getCentreX(), rf.getY(),
                                                         juce::Colours::transparentWhite, rf.getCentreX(), rf.getY() + 28.0f, false));
                g.fillRect (rf.withHeight (28.0f));
            }
            else if (themeMode == 14)
            {
                // 🌌 01 銀河: カードを斜めに横切る星雲グロー＆微細な星屑
                g.setGradientFill (juce::ColourGradient (Palette::blue.withAlpha (0.20f), rf.getX() + rf.getWidth() * 0.25f, rf.getBottom() - 20.0f,
                                                         juce::Colours::transparentBlack, rf.getRight(), rf.getY(), true));
                g.fillRect (rf);
                g.setGradientFill (juce::ColourGradient (Palette::salmon.withAlpha (0.16f), rf.getRight() - rf.getWidth() * 0.25f, rf.getY() + 20.0f,
                                                         juce::Colours::transparentBlack, rf.getX(), rf.getBottom(), true));
                g.fillRect (rf);
            }
            else if (themeMode == 16)
            {
                // 🌅 03 朝焼け: カード下辺から立ち昇るゴールデン・サンライズグロー
                g.setGradientFill (juce::ColourGradient (juce::Colour (0x32ffbe0b), rf.getCentreX(), rf.getBottom(),
                                                         juce::Colours::transparentBlack, rf.getCentreX(), rf.getY() + rf.getHeight() * 0.35f, false));
                g.fillRect (rf);
            }
            else if (themeMode == 17)
            {
                // 🍁 04 晩秋〜初冬: 上辺の白い冬霞ミストと下辺の夕茜リフレクション
                g.setGradientFill (juce::ColourGradient (juce::Colour (0x24e0f2fe), rf.getCentreX(), rf.getY(),
                                                         juce::Colours::transparentBlack, rf.getCentreX(), rf.getY() + 42.0f, false));
                g.fillRect (rf.withHeight (42.0f));
                g.setGradientFill (juce::ColourGradient (juce::Colour (0x28e04f44), rf.getCentreX(), rf.getBottom(),
                                                         juce::Colours::transparentBlack, rf.getCentreX(), rf.getBottom() - 64.0f, false));
                g.fillRect (rf.withTop (rf.getBottom() - 64.0f));
            }
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (Palette::panel.brighter (0.05f).withMultipliedAlpha (cardAlpha), rf.getX(), rf.getY(),
                                                     Palette::panel.darker   (0.04f).withMultipliedAlpha (cardAlpha), rf.getX(), rf.getBottom(), false));
            g.fillRoundedRectangle (rf, cardRad);
        }

        // カード上部のヘッダーリボン帯 (y .. y+45)
        {
            juce::Path hdrClip;
            hdrClip.addRoundedRectangle (rf.getX() + 1.0f, rf.getY() + 1.0f, rf.getWidth() - 2.0f, 44.0f,
                                         cardRad - 1.0f, cardRad - 1.0f, true, true, false, false);
            const float hdrA = nightTheme() ? 0.24f : (isLiverStyle ? 0.28f : (isYuruStyle ? 0.22f : 0.16f));
            g.setGradientFill (juce::ColourGradient (accent.withAlpha (hdrA), rf.getX(), rf.getY(),
                                                     accent.withAlpha (isLiverStyle ? 0.08f : 0.02f), rf.getX() + rf.getWidth() * 0.92f, rf.getY(), false));
            g.fillPath (hdrClip);
        }

        g.setColour (juce::Colours::white.withAlpha (nightTheme() ? 0.18f : 0.80f));
        g.drawHorizontalLine (r.getY() + 1, rf.getX() + 16.0f, rf.getRight() - 16.0f);

        // ♥ 2. V-LIVER MAISON DE BEAUTÉ: マトラッセ・キルティング下地＋クチュール宝飾枠＋ハートカメオ装飾
        if (isLiverStyle)
        {
            const juce::Colour goldRim  = Palette::metalMid;
            const juce::Colour goldDark = Palette::metalDark;
            const float laceY = (float) (r.getY() + 45);

            // カード内部の繊細なマトラッセ（ダイヤ・キルティング）シームライン
            {
                juce::Path bodyClip;
                bodyClip.addRoundedRectangle (rf.reduced (4.0f).withTrimmedTop (45.0f), cardRad - 3.0f);
                juce::Graphics::ScopedSaveState qs (g);
                g.reduceClipRegion (bodyClip);
                g.setColour (Palette::panelLn.withAlpha (nightTheme() ? 0.22f : 0.16f));
                const float step = 38.0f;
                for (float qx = rf.getX() - rf.getHeight(); qx < rf.getRight() + rf.getHeight(); qx += step)
                {
                    g.drawLine (qx, rf.getY() + 45.0f, qx + rf.getHeight(), rf.getBottom(), 0.9f);
                    g.drawLine (qx, rf.getBottom(), qx + rf.getHeight(), rf.getY() + 45.0f, 0.9f);
                }
            }

            // ヘッダー境界のスカラップ・レース＆クチュール宝飾バー
            g.setColour (accent.withAlpha (0.28f));
            for (float lx = rf.getX() + 14.0f; lx < rf.getRight() - 22.0f; lx += 14.0f)
                g.fillEllipse (lx, laceY - 3.5f, 14.0f, 7.0f);
            g.setGradientFill (juce::ColourGradient (goldDark, rf.getX() + 10.0f, laceY,
                                                     goldRim.brighter (0.25f), rf.getCentreX(), laceY, false));
            g.fillRect (rf.getX() + 10.0f, laceY - 1.0f, rf.getWidth() - 20.0f, 2.0f);
            // パールカボション粒ドット
            for (float px = rf.getX() + 21.0f; px < rf.getRight() - 20.0f; px += 14.0f)
            {
                g.setColour (goldDark.withAlpha (0.75f));
                g.fillEllipse (px - 2.1f, laceY - 2.1f, 4.2f, 4.2f);
                g.setColour (juce::Colour (0xfffffdf9));
                g.fillEllipse (px - 1.4f, laceY - 1.4f, 2.8f, 2.8f);
            }

            // 二重宝飾メタル＆クチュールフレーム
            g.setColour (goldRim.withAlpha (0.65f));
            g.drawRoundedRectangle (rf.reduced (3.8f), cardRad - 3.0f, 1.2f);
            g.setColour (goldDark.withAlpha (0.88f));
            g.drawRoundedRectangle (rf.reduced (0.7f), cardRad, 1.8f);

            // 四隅のコーナー宝飾クラスプ（コンパクトケースの隅金具）
            for (float cxCorner : { rf.getX() + 10.5f, rf.getRight() - 10.5f })
            {
                for (float cyCorner : { rf.getY() + 10.5f, rf.getBottom() - 10.5f })
                {
                    g.setColour (goldDark);
                    g.fillEllipse (cxCorner - 4.2f, cyCorner - 4.2f, 8.4f, 8.4f);
                    g.setColour (accent);
                    g.fillEllipse (cxCorner - 2.6f, cyCorner - 2.6f, 5.2f, 5.2f);
                    g.setColour (juce::Colours::white.withAlpha (0.90f));
                    g.fillEllipse (cxCorner - 1.1f, cyCorner - 1.1f, 2.2f, 2.2f);
                }
            }

            // 左上見出しの3D宝飾台座＆ハート・カメオエンブレム
            g.setGradientFill (juce::ColourGradient (Palette::metalHi, rf.getX() + 9.0f, rf.getY() + 14.0f,
                                                     goldDark, rf.getX() + 25.0f, rf.getY() + 32.0f, false));
            g.fillEllipse (rf.getX() + 9.0f, rf.getY() + 14.5f, 17.0f, 17.0f);
            drawHeartShape (rf.getX() + 17.5f, rf.getY() + 23.5f, 6.4f, accent);
            g.setColour (juce::Colours::white.withAlpha (0.92f));
            g.fillEllipse (rf.getX() + 14.8f, rf.getY() + 19.8f, 2.2f, 1.8f);

            // 下辺センターの宝飾メタル＆サテンリボンチャーム
            drawRibbonBow (rf.getCentreX(), rf.getBottom() - 4.2f, 8.0f, goldDark.withAlpha (0.85f));
            drawRibbonBow (rf.getCentreX(), rf.getBottom() - 4.2f, 6.5f, accent.withAlpha (0.85f));
            g.setColour (Palette::ink);
            return;
        }

        // 🍰 3. YURU-FUWA SALON DE THÉ: 焦がしキャラメル金枠＋手縫いステッチ＋フランボワーズ・マカロン装飾
        if (isYuruStyle)
        {
            const float divY = (float) (r.getY() + 45);
            // ヘッダー仕切りの手縫いステッチ破線
            g.setColour (accent.withAlpha (0.68f));
            for (float sx = rf.getX() + 16.0f; sx < rf.getRight() - 20.0f; sx += 9.0f)
                g.fillRoundedRectangle (sx, divY - 1.0f, 5.2f, 2.2f, 1.0f);

            // カード内周のミシン目ステッチ枠 (4辺の優しい破線ステッチ)
            const auto stR = rf.reduced (4.5f);
            g.setColour (accent.withAlpha (nightTheme() ? 0.42f : 0.52f));
            for (float sx = stR.getX() + 14.0f; sx < stR.getRight() - 14.0f; sx += 10.0f)
            {
                g.fillRoundedRectangle (sx, stR.getY(), 5.2f, 1.6f, 0.8f);
                g.fillRoundedRectangle (sx, stR.getBottom() - 1.6f, 5.2f, 1.6f, 0.8f);
            }
            for (float sy = stR.getY() + 14.0f; sy < stR.getBottom() - 14.0f; sy += 10.0f)
            {
                g.fillRoundedRectangle (stR.getX(), sy, 1.6f, 5.2f, 0.8f);
                g.fillRoundedRectangle (stR.getRight() - 1.6f, sy, 1.6f, 5.2f, 0.8f);
            }
            g.setColour (Palette::panelLn.darker (0.10f));
            g.drawRoundedRectangle (rf.reduced (0.7f), cardRad, 1.6f);

            // 左上見出しのベリー＆マカロン・ゴールドバッジ
            g.setColour (juce::Colour (0xffb8865c));
            g.fillEllipse (rf.getX() + 10.0f, rf.getY() + 16.0f, 15.0f, 15.0f);
            g.setColour (accent);
            g.fillEllipse (rf.getX() + 12.0f, rf.getY() + 18.0f, 11.0f, 11.0f);
            g.setColour (juce::Colours::white.withAlpha (0.88f));
            g.fillEllipse (rf.getX() + 14.2f, rf.getY() + 19.8f, 3.2f, 3.2f);
            g.setColour (Palette::ink);
            return;
        }

        // 🌿✦🌌🌊🌅🍁👑 4. BOTANICAL NATURE / AURORA / OCEAN-STAR / BRAND: エッジライト屈折クリスタルガラス＋クロノグラフ隅金具＋世界観別オーナメント
        if (isNatureAura)
        {
            const auto filCol = oceanStarTheme() ? Palette::metalHi : accent;
            // ヘッダー下部のデュアルトーン・レーザー光導波路ライン
            g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.88f), rf.getX() + 14.0f, (float) (r.getY() + 45),
                                                     filCol.withAlpha (0.22f), rf.getRight() - 14.0f, (float) (r.getY() + 45), false));
            g.fillRect (rf.getX() + 14.0f, (float) (r.getY() + 45), rf.getWidth() - 28.0f, 1.6f);

            // VisionOS / Leica 風の左上ディレクショナル・スペキュラエッジリム光沢
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (oceanStarTheme() ? 0.38f : 0.24f), rf.getX(), rf.getY(),
                                                      filCol.withAlpha (0.08f), rf.getRight(), rf.getBottom(), false));
            g.drawRoundedRectangle (rf.reduced (1.6f), cardRad - 1.0f, 1.1f);

            g.setColour (filCol.withAlpha (oceanStarTheme() ? 0.50f : 0.34f));
            g.drawRoundedRectangle (rf.reduced (3.8f), cardRad - 2.5f, 1.0f);
            g.setColour (oceanStarTheme() ? Palette::metalMid.withAlpha (0.85f) : Palette::panelLn.brighter (0.14f));
            g.drawRoundedRectangle (rf.reduced (0.5f), cardRad, 1.5f);

            // ★ Red Dot クロノグラフ・コーナーラグ金具（四隅のL字精密ベゼルアクセント）
            if (oceanStarTheme())
            {
                const float lugLen = 14.0f;
                const float inset  = 3.8f;
                g.setColour (accent.withAlpha (0.78f));
                // Top-Left & Top-Right
                g.drawLine (rf.getX() + inset, rf.getY() + cardRad, rf.getX() + inset, rf.getY() + cardRad + lugLen, 2.0f);
                g.drawLine (rf.getRight() - inset, rf.getY() + cardRad, rf.getRight() - inset, rf.getY() + cardRad + lugLen, 2.0f);
                // Bottom-Left & Bottom-Right
                g.drawLine (rf.getX() + inset, rf.getBottom() - cardRad - lugLen, rf.getX() + inset, rf.getBottom() - cardRad, 2.0f);
                g.drawLine (rf.getRight() - inset, rf.getBottom() - cardRad - lugLen, rf.getRight() - inset, rf.getBottom() - cardRad, 2.0f);

                // 下辺センターのオプティカル・ライトパイプバー
                const float botBarW = juce::jmin (96.0f, rf.getWidth() * 0.28f);
                g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, rf.getCentreX() - botBarW * 0.5f, rf.getBottom() - 2.5f,
                                                         accent.withAlpha (0.82f), rf.getCentreX(), rf.getBottom() - 2.5f, false));
                g.fillRoundedRectangle (rf.getCentreX() - botBarW * 0.5f, rf.getBottom() - 3.0f, botBarW * 0.5f, 2.0f, 1.0f);
                g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.82f), rf.getCentreX(), rf.getBottom() - 2.5f,
                                                         juce::Colours::transparentWhite, rf.getCentreX() + botBarW * 0.5f, rf.getBottom() - 2.5f, false));
                g.fillRoundedRectangle (rf.getCentreX(), rf.getBottom() - 3.0f, botBarW * 0.5f, 2.0f, 1.0f);
            }

            if (themeMode == 15)
            {
                // 🌊 02 碧海: 見出しとカード四隅にぷるんとした立体3D水滴・気泡を配置
                ThemePainter::drawWaterDroplet (g, rf.getX() + 17.0f, rf.getY() + 24.0f, 6.8f, accent, 0.92f);
                ThemePainter::drawWaterDroplet (g, rf.getRight() - 18.0f, rf.getY() + 16.0f, 5.5f, Palette::ice, 0.82f);
                ThemePainter::drawWaterDroplet (g, rf.getRight() - 30.0f, rf.getY() + 26.0f, 3.4f, Palette::green, 0.78f);
                ThemePainter::drawWaterDroplet (g, rf.getX() + 14.0f, rf.getBottom() - 14.0f, 4.8f, Palette::ice, 0.76f);
                ThemePainter::drawWaterDroplet (g, rf.getRight() - 14.0f, rf.getBottom() - 14.0f, 5.2f, accent, 0.78f);
            }
            else if (themeMode == 17)
            {
                // 🍁 04 晩秋〜初冬: 見出しと四隅に舞い散る紅葉（🍁）と初雪の結晶（❄）
                ThemePainter::drawMapleLeaf   (g, rf.getX() + 17.0f, rf.getY() + 24.0f, 8.2f, -0.35f, juce::Colour (0xffe11d48), 0.92f);
                ThemePainter::drawSnowCrystal (g, rf.getRight() - 16.0f, rf.getY() + 16.0f, 6.2f, 0.25f, juce::Colour (0xffe0f2fe), 0.85f);
                ThemePainter::drawMapleLeaf   (g, rf.getRight() - 34.0f, rf.getY() + 26.0f, 6.8f, 0.65f, juce::Colour (0xfff59e0b), 0.82f);
                ThemePainter::drawSnowCrystal (g, rf.getX() + 12.0f, rf.getBottom() - 12.0f, 5.2f, 0.0f, juce::Colour (0xffbae6fd), 0.75f);
                ThemePainter::drawMapleLeaf   (g, rf.getRight() - 14.0f, rf.getBottom() - 14.0f, 6.5f, -0.8f, juce::Colour (0xffea580c), 0.78f);
            }
            else
            {
                drawSparkle4 (rf.getX() + 17.0f, rf.getY() + 24.0f, 6.8f, accent);
                drawSparkle4 (rf.getX() + 10.0f, rf.getY() + 10.0f, 4.2f, filCol.withAlpha (0.78f));
                drawSparkle4 (rf.getRight() - 10.0f, rf.getY() + 10.0f, 4.2f, filCol.withAlpha (0.78f));
                drawSparkle4 (rf.getX() + 10.0f, rf.getBottom() - 10.0f, 4.2f, filCol.withAlpha (0.78f));
                drawSparkle4 (rf.getRight() - 10.0f, rf.getBottom() - 10.0f, 4.2f, filCol.withAlpha (0.78f));
            }
            g.setColour (Palette::ink);
            return;
        }

        // 🎛 5. STUDIO RACK / CLASSIC: ヘアライン金属＆真鍮ラックマウント・コンソールカード
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.55f), rf.getX() + 14.0f, (float) (r.getY() + 45),
                                                 accent.withAlpha (0.08f), rf.getRight() - 14.0f, (float) (r.getY() + 45), false));
        g.fillRect (rf.getX() + 14.0f, (float) (r.getY() + 45), rf.getWidth() - 28.0f, 1.5f);

        g.setColour (juce::Colours::white.withAlpha (nightTheme() ? 0.05f : 0.22f));
        g.drawRoundedRectangle (rf.reduced (1.5f), 15.0f, 1.0f);
        g.setColour (Palette::panelLn.brighter (0.08f));
        g.drawRoundedRectangle (rf.reduced (0.5f), 16.0f, 1.2f);

        g.setColour (accent.withAlpha (0.32f));
        g.fillRoundedRectangle (rf.getX() + 13.5f, rf.getY() + 11.5f, 7.0f, 25.0f, 3.5f);
        g.setGradientFill (juce::ColourGradient (accent.brighter (0.30f), rf.getX() + 15.0f, rf.getY() + 13.0f,
                                                 accent.darker   (0.15f), rf.getX() + 15.0f, rf.getY() + 35.0f, false));
        g.fillRoundedRectangle (rf.getX() + 15.0f, rf.getY() + 13.0f, 4.5f, 22.0f, 2.2f);

        if (isStudioStyle)
        {
            // 🎛 STUDIO RACK: アノダイズド・ヘアライン溝＋3D真鍮/クローム・ラックボルト
            g.setColour (Palette::inkSoft.withAlpha (0.06f));
            for (int hy = r.getY() + 8; hy < r.getY() + 42; hy += 4)
                g.drawHorizontalLine (hy, rf.getX() + 26.0f, rf.getRight() - 26.0f);

            auto drawRackBolt = [&] (float bx, float by)
            {
                g.setColour (juce::Colours::black.withAlpha (0.42f));
                g.fillEllipse (bx - 5.2f, by - 4.2f, 10.4f, 10.4f);
                g.setGradientFill (juce::ColourGradient (Palette::panel2.brighter (0.30f), bx - 4.0f, by - 4.0f,
                                                         Palette::panelLn.darker (0.45f),  bx + 4.0f, by + 4.0f, false));
                g.fillEllipse (bx - 5.0f, by - 5.0f, 10.0f, 10.0f);
                g.setColour (accent.withAlpha (0.55f));
                g.drawEllipse (bx - 5.0f, by - 5.0f, 10.0f, 10.0f, 1.1f);
                g.setColour (Palette::inkSoft.withAlpha (0.75f));
                g.drawLine (bx - 2.5f, by, bx + 2.5f, by, 1.2f);
                g.drawLine (bx, by - 2.5f, bx, by + 2.5f, 1.2f);
            };
            drawRackBolt (rf.getX() + 9.5f, rf.getY() + 9.5f);
            drawRackBolt (rf.getRight() - 9.5f, rf.getY() + 9.5f);
            drawRackBolt (rf.getX() + 9.5f, rf.getBottom() - 9.5f);
            drawRackBolt (rf.getRight() - 9.5f, rf.getBottom() - 9.5f);
        }
        g.setColour (Palette::ink);
    };

    if (staticPass)
    {
        card (overviewMonitor, isLiverStyle ? Palette::salmon
                             : isYuruStyle  ? Palette::yellow
                             : (knobInnerArtOn && themeMode == 0) ? Palette::yellow.interpolatedWith (Palette::salmon, 0.35f)
                             : ! knobInnerArtOn ? Palette::blue
                             : Palette::ice);
        g.setColour (Palette::ink);
        const bool hasSwatches = ! coutureSwatchRects[0].isEmpty();
        const juce::String monTitle = (accessMode == 1)
            ? language->T ("◉ 声の4方向バランス調整 ＆ 周波数グラフ（くっきり・大文字）", "◉ 4-WAY VOICE BALANCE & EQ SPECTRUM (HIGH CONTRAST)")
            : (accessMode == 3)
            ? language->T ("● 2軸パラメータ座標パッド (X:倍音/高域 ・ Y:近接/空間幅) ＆ 周波数特性", "● 2D PARAMETER MATRIX & FREQUENCY RESPONSE")
            : (overviewLayoutMode == 3)
            ? language->T ("音の輪郭", "SPECTRUM")
            : (isLiverStyle && knobInnerArtOn)
            ? (hasSwatches ? language->T ("♥ クチュール・パクト", "COUTURE COMPACT")
                           : language->T ("♥ クチュール・クッションパクト ＆ 歌声ステージRTA", "COUTURE CUSHION COMPACT & STAGE RTA"))
            : (isYuruStyle && knobInnerArtOn)
            ? language->T ("★ パティスリー・ガラスドーム ＆ 歌声カフェRTA", "PATISSERIE GLASS DOME & SPECTRUM")
            : (oceanStarTheme() && knobInnerArtOn)
            ? (overviewLayoutMode == 2
                ? (themeMode == 14 ? language->T ("🌌 銀河天球", "GALAXY ORB")
                 : themeMode == 15 ? language->T ("🌊 碧海水球", "AQUA ORB")
                 : themeMode == 16 ? language->T ("🌅 朝焼天球", "DAWN ORB")
                 : themeMode == 17 ? language->T ("🍁 晩秋水鏡", "AUTUMN ORB")
                                   : language->T ("👑 蒼劇天球", "OPERA ORB"))
                : (themeMode == 14 ? language->T ("🌌 天の川銀河天球", "GALACTIC MILKY WAY ORB")
                 : themeMode == 15 ? language->T ("🌊 瑞々しい碧海水球", "LUSH AQUA WATER ORB")
                 : themeMode == 16 ? language->T ("🌅 朝焼けの暁天球", "RADIANT DAWN SUNRISE ORB")
                 : themeMode == 17 ? language->T ("🍁 晩秋と初雪の水鏡", "AUTUMN & FIRST SNOW MIRROR")
                                   : language->T ("👑 蒼海オペラ天球", "GRAND OPERA SAPPHIRE ORB")))
            : (themeMode == 2 && knobInnerArtOn)
            ? (hasSwatches ? language->T ("✦ 四季の水紋オーブ", "WATER ORB")
                           : language->T ("✦ 四季の水紋オーブ ＆ 音の輪郭モニター", "BOTANICAL WATER ORB & SPECTRUM"))
            : (themeMode == 4 && knobInnerArtOn)
            ? (hasSwatches ? language->T ("✦ 星屑天球儀", "ASTROLABE")
                           : language->T ("✦ 星屑プラネタリウム天球儀 ＆ 輪郭モニター", "CELESTIAL ASTROLABE & SPECTRUM"))
            : isStudioStyle
            ? language->T ("◆ アナログ位相ゴニオメーター ＆ スペクトラム RTA", "ANALOG GONIOMETER & RTA")
            : (hasSwatches ? language->T ("声の質感パッド", "VOICE ORB")
                           : language->T ("声の質感パッド ＆ 4軸バランス調整", "VOICE TEXTURE PAD & 4-AXIS BALANCE"));
        auto monTitleRect = overviewMonitor.reduced (28, 8).withHeight (28);
        int rightLim = monTitleRect.getRight();
        if (hasSwatches)
            rightLim = juce::jmin (rightLim, coutureSwatchRects[0].getX() - 6);
        if (! prismPillRect.isEmpty())
            rightLim = juce::jmin (rightLim, prismPillRect.getX() - 6);
        monTitleRect.setRight (juce::jmax (monTitleRect.getX() + 60, rightLim));
        fitText (g, monTitle, monTitleRect, juce::Justification::centredLeft, (accessMode == 1) ? 17.5f : 16.0f, true);

        // ---- 💄 クチュール・コスメ / 🌌 風景・季節コレクション 5色ワンタッチ・ジュエルスウォッチピル描画 ----
        if (hasSwatches)
        {
            struct SwatchDef { juce::uint32 bgTop, bgBot, gem, rim, ink; const char* ja; const char* jaShort; const char* en; const char* enShort; };
            static const SwatchDef kSw[5] = {
                { 0xfffff4f7, 0xfff8dce8, 0xffd63264, 0xffd4967a, 0xff44182b, "01ロゼ", "ロゼ", "01RS", "RS" },
                { 0xfff6f5ff, 0xffe2dff8, 0xff6b52dc, 0xff9aa6c6, 0xff262042, "02氷紫", "氷紫", "02LI", "LI" },
                { 0xff2f1f34, 0xff1c131e, 0xfff43868, 0xffc88ca8, 0xfffcecf4, "03黒姫", "黒姫", "03NR", "NR" },
                { 0xfff2fcf9, 0xffd4efe6, 0xff229a82, 0xffcfa262, 0xff163830, "04翡翠", "翡翠", "04MT", "MT" },
                { 0xfffff8f1, 0xfffce0c8, 0xffe66b30, 0xffda9c48, 0xff462416, "05白桃", "白桃", "05PC", "PC" }
            };
            static const SwatchDef kOceanSw[5] = {
                { 0xff181648, 0xff070a24, 0xfffde047, 0xffa855f7, 0xfffffaed, "01銀河", "銀河", "01MW", "MW" },
                { 0xff0077b6, 0xff032b44, 0xff00f5d4, 0xff72efdd, 0xfff2feff, "02碧海", "碧海", "02AQ", "AQ" },
                { 0xff5a1e48, 0xff2b1432, 0xffffbe0b, 0xffff6b8b, 0xfffff8f2, "03朝焼", "朝焼", "03DW", "DW" },
                { 0xff2b2236, 0xff161828, 0xffe11d48, 0xffbae6fd, 0xfff9f3ec, "04晩秋", "晩秋", "04AU", "AU" },
                { 0xff0d2864, 0xff05102e, 0xfff2c94c, 0xff3b82f6, 0xfffff8eb, "05蒼劇", "蒼劇", "05OP", "OP" }
            };
            const bool isCoutureSw = liverTheme() || (overviewLayoutMode == 1 && ! oceanStarTheme() && themeMode != 2 && themeMode != 4);
            for (int c = 0; c < 5; ++c)
            {
                const auto sr = coutureSwatchRects[(size_t) c];
                const auto srf = sr.toFloat();
                const float sRad = srf.getHeight() * 0.5f;
                const bool active = isCoutureSw ? (themeMode == Palette::themeOfCouture (c))
                                                : (themeMode == Palette::themeOfOceanStar (c));
                const auto& d = isCoutureSw ? kSw[c] : kOceanSw[c];

                if (! liteMode)
                {
                    g.setColour (juce::Colour (d.gem).withAlpha (active ? 0.35f : 0.14f));
                    g.fillRoundedRectangle (srf.translated (0.0f, 1.5f), sRad);
                }
                g.setGradientFill (juce::ColourGradient (juce::Colour (d.bgTop), srf.getX(), srf.getY(),
                                                         juce::Colour (d.bgBot), srf.getX(), srf.getBottom(), false));
                g.fillRoundedRectangle (srf, sRad);

                const float gx = srf.getX() + 7.5f, gy = srf.getCentreY();
                g.setColour (juce::Colour (d.rim));
                g.fillEllipse (gx - 4.0f, gy - 4.0f, 8.0f, 8.0f);
                g.setColour (juce::Colour (d.gem));
                g.fillEllipse (gx - 2.9f, gy - 2.9f, 5.8f, 5.8f);
                g.setColour (juce::Colours::white.withAlpha (0.90f));
                g.fillEllipse (gx - 1.3f, gy - 1.5f, 1.9f, 1.5f);

                g.setColour (active ? juce::Colour (d.gem) : juce::Colour (d.rim));
                g.drawRoundedRectangle (srf.reduced (0.6f), sRad, active ? 2.0f : 1.2f);

                g.setColour (juce::Colour (d.ink));
                const bool compactSw = (sr.getWidth() < 52);
                const char* swTxt = language->english ? (compactSw ? d.enShort : d.en)
                                                      : (compactSw ? d.jaShort : d.ja);
                fitText (g, juce::String::fromUTF8 (swTxt),
                         sr.withTrimmedLeft (11).reduced (1, 0), juce::Justification::centred, 14.0f, true);
            }
        }
    }

    // ---- ◆ ワールドクラス・マスタリングプリズム (Mastering Prism) 5モード切替ピル描画（動的パス） ----
    if (! staticPass && ! prismPillRect.isEmpty() && g.clipRegionIntersects (prismPillRect.expanded (4)))
    {
        const auto prf = prismPillRect.toFloat();
        const float pRad = prf.getHeight() * 0.5f;
        const int pm = juce::jlimit (0, 4, processor.getMasteringPrismMode());
        const juce::Colour pCol = (pm == 4) ? Palette::blue
                                : (pm == 3) ? Palette::salmon
                                : (pm == 2) ? Palette::yellow
                                : (pm == 1) ? Palette::ice
                                            : Palette::green;
        if (! liteMode)
        {
            g.setColour (pCol.withAlpha (pm > 0 ? 0.30f : 0.16f));
            g.fillRoundedRectangle (prf.translated (0.0f, 1.5f), pRad);
        }
        g.setGradientFill (juce::ColourGradient (Palette::panel2.brighter (0.10f), prf.getX(), prf.getY(),
                                                 Palette::panel.darker (0.14f),   prf.getX(), prf.getBottom(), false));
        g.fillRoundedRectangle (prf, pRad);
        g.setColour (pCol.withAlpha (pm > 0 ? 0.92f : 0.68f));
        g.drawRoundedRectangle (prf.reduced (0.6f), pRad, pm > 0 ? 1.7f : 1.2f);

        const float gx = prf.getX() + 9.5f, gy = prf.getCentreY();
        g.setColour (pCol);
        g.fillEllipse (gx - 3.6f, gy - 3.6f, 7.2f, 7.2f);
        g.setColour (juce::Colours::white.withAlpha (0.90f));
        g.fillEllipse (gx - 1.5f, gy - 1.6f, 2.0f, 1.6f);

        const char* pLabelJa[5] = { "Prism: 自動", "Inflator 倍音", "Rear-Bus 芯圧", "Prism 極致", "Grammy 統合" };
        const char* pLabelEn[5] = { "Prism: AUTO", "Inflator", "Rear-Bus", "Prism MAX", "Grammy Con" };
        g.setColour (Palette::ink);
        fitText (g, language->T (pLabelJa[pm], pLabelEn[pm]),
                 prismPillRect.withTrimmedLeft (16).reduced (3, 0),
                 juce::Justification::centred, 13.0f, true);
    }

    // ---- ★ 中央3D球体コントローラー（ペルソナ別に魔法コンパクト／スノードーム／天球儀／位相スコープ／SFトラックボールを描き分け） ----
    const float vVal = processor.apvts.getRawParameterValue ("argon_velvet")->load();
    const float fVal = processor.apvts.getRawParameterValue ("argon_focus")->load();
    const float sVal = processor.apvts.getRawParameterValue ("argon_silk")->load();
    const float hVal = processor.apvts.getRawParameterValue ("argon_halo")->load();
    const float vAct = processor.getArgonVelvetMeter();
    const float fAct = processor.getArgonFocusMeter();
    const float sAct = processor.getArgonSilkMeter();
    const float hAct = processor.getArgonHaloMeter();

    if (! argonPadRect.isEmpty() && g.clipRegionIntersects (argonPadRect.expanded (16)))
    {
        const auto padF = argonPadRect.toFloat();
        const auto sphereZone = padF.reduced (8.0f, 22.0f);
        const float cx = sphereZone.getCentreX(), cy = sphereZone.getCentreY();
        const float ballR   = juce::jmin (sphereZone.getWidth(), sphereZone.getHeight()) * 0.44f;
        const float socketR = ballR + 5.5f;

        const float normDx = (argonOrbX - 0.5f) * 2.0f; // -1 .. +1
        const float normDy = (argonOrbY - 0.5f) * 2.0f; // -1 .. +1
        const float dist2D = std::sqrt (normDx * normDx + normDy * normDy);
        const float clampScale = (dist2D > 0.82f) ? (0.82f / dist2D) : 1.0f;
        const float ox = cx + normDx * clampScale * ballR;
        const float oy = cy + normDy * clampScale * ballR;

        if (liteMode)
        {
            if (staticPass)
            {
                g.setColour (pastelTheme() ? Palette::panel2 : Palette::bgTop.darker (0.15f));
                g.fillRoundedRectangle (padF, 12.0f);
                g.setColour (Palette::panelLn);
                g.drawEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f, 1.5f);
            }
            else
            {
                g.setColour (Palette::ice);
                g.drawLine (cx, cy, ox, oy, 2.0f);
                g.setColour (isLiverStyle ? Palette::salmon : Palette::yellow);
                g.fillEllipse (ox - 9.0f, oy - 9.0f, 18.0f, 18.0f);
            }
        }
        else if (! knobInnerArtOn)
        {
            // =========================================================================
            // ★ v6.0.0 Carbon 2D Acoustic Vector Crosshair & Live Telemetry Matrix
            //   3Dワイヤーフレーム球体を廃し、精密極座標レティクル＋4象限ベクトル指標＋
            //   リアルタイムBS.1770 LUFS / dBTP / De-Ess / Pocket テレメトリストリップへ進化
            // =========================================================================
            const bool lightPad = Palette::panel.getPerceivedBrightness() > 0.55f;
            if (staticPass)
            {
                const auto bg0 = lightPad ? Palette::panel2 : Palette::bgBot.darker (0.10f);
                const auto bg1 = lightPad ? Palette::panel2.darker (0.04f) : Palette::panel.darker (0.28f);
                g.setGradientFill (juce::ColourGradient (bg0, padF.getX(), padF.getY(), bg1, padF.getX(), padF.getBottom(), false));
                g.fillRoundedRectangle (padF, 9.0f);
                g.setColour (lightPad ? Palette::panelLn.darker (0.08f) : Palette::panelLn);
                g.drawRoundedRectangle (padF.reduced (0.5f), 9.0f, 1.0f);

                // 同心円レンジリング (33%, 66%, 100%) ＆ 直交クロスヘア
                for (int rStep = 1; rStep <= 3; ++rStep)
                {
                    const float rr = ballR * ((float) rStep / 3.0f);
                    g.setColour (Palette::panelLn.withAlpha (rStep == 3 ? 0.78f : 0.36f));
                    g.drawEllipse (cx - rr, cy - rr, rr * 2.0f, rr * 2.0f, rStep == 3 ? 1.25f : 0.85f);
                }
                g.setColour (Palette::panelLn.withAlpha (0.48f));
                g.drawLine (cx - ballR - 4.0f, cy, cx + ballR + 4.0f, cy, 0.9f);
                g.drawLine (cx, cy - ballR - 4.0f, cx, cy + ballR + 4.0f, 0.9f);
                g.setColour (Palette::panelLn.withAlpha (0.22f));
                const float diagR = ballR * 0.7071f;
                g.drawLine (cx - diagR, cy - diagR, cx + diagR, cy + diagR, 0.8f);
                g.drawLine (cx - diagR, cy + diagR, cx + diagR, cy - diagR, 0.8f);

                // 外周24分割のCNCマイクロ角度目盛り
                for (int deg = 0; deg < 24; ++deg)
                {
                    const float da = (float) deg * juce::MathConstants<float>::twoPi / 24.0f;
                    const bool cardinal = (deg % 6 == 0);
                    const float r0 = ballR + 1.5f;
                    const float r1 = ballR + (cardinal ? 6.0f : 3.6f);
                    g.setColour (Palette::panelLn.brighter (cardinal ? 0.25f : 0.0f).withAlpha (cardinal ? 0.85f : 0.42f));
                    g.drawLine (cx + r0 * std::cos (da), cy + r0 * std::sin (da),
                                cx + r1 * std::cos (da), cy + r1 * std::sin (da), cardinal ? 1.4f : 0.9f);
                }
            }
            else
            {
                // 4方向のリアルタイム活性アーク (Left:Velvet=Emerald, Top:Focus=Amber, Right:Silk=Ice, Bottom:Halo=Azure)
                const float brAngles[4] = { -juce::MathConstants<float>::halfPi, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi };
                const juce::Colour brCols[4] = { Palette::green, Palette::yellow, Palette::ice, Palette::blue };
                const float brVals[4] = { vVal, fVal, sVal, hVal };
                for (int b = 0; b < 4; ++b)
                {
                    const float normV = juce::jlimit (0.0f, 1.0f, brVals[b] * 0.01f);
                    if (normV > 0.01f)
                    {
                        const float span = 0.12f + 0.30f * normV;
                        juce::Path arcP;
                        arcP.addCentredArc (cx, cy, ballR + 0.5f, ballR + 0.5f, 0.0f,
                                            brAngles[b] - span, brAngles[b] + span, true);
                        g.setColour (brCols[b].withAlpha (0.35f + 0.55f * normV));
                        g.strokePath (arcP, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    }
                }

                // 原点 (cx, cy) からターゲット座標 (ox, oy) への精密ベクトル線＆クロスガイド
                g.setColour (Palette::yellow.withAlpha (0.20f));
                g.drawLine (cx - ballR, oy, cx + ballR, oy, 0.8f);
                g.drawLine (ox, cy - ballR, ox, cy + ballR, 0.8f);
                if (std::hypot (ox - cx, oy - cy) > 2.5f)
                {
                    g.setColour (Palette::yellow.withAlpha (0.78f));
                    g.drawLine (cx, cy, ox, oy, 1.8f);
                }
                g.setColour (Palette::panelLn.brighter (0.25f));
                g.fillEllipse (cx - 2.4f, cy - 2.4f, 4.8f, 4.8f);

                // 音響活性パルスリング＆CNC精密ターゲットレティクル
                const float inLv = juce::jlimit (0.0f, 1.0f, processor.getInputLevel() * 3.2f);
                const float pulseR = 11.5f + (vAct + fAct + sAct + hAct + inLv) * 7.5f;
                g.setColour (Palette::yellow.withAlpha (0.16f));
                g.fillEllipse (ox - pulseR, oy - pulseR, pulseR * 2.0f, pulseR * 2.0f);
                g.setColour (Palette::yellow.withAlpha (0.72f));
                g.drawEllipse (ox - pulseR, oy - pulseR, pulseR * 2.0f, pulseR * 2.0f, 1.2f);

                g.setColour (lightPad ? Palette::yellowDk : Palette::yellow);
                g.fillEllipse (ox - 6.5f, oy - 6.5f, 13.0f, 13.0f);
                g.setColour (lightPad ? juce::Colours::white : Palette::bgBot);
                g.fillEllipse (ox - 2.6f, oy - 2.6f, 5.2f, 5.2f);
                g.setColour (Palette::ink);
                g.drawEllipse (ox - 6.8f, oy - 6.8f, 13.6f, 13.6f, 1.35f);

                // 下部 直感ガイドバー（v8.0.0: 左右軸ラベルとの二重被りを解消し、コントローラー未接続時はL3表記を出さない）
                if (argonPadRect.getHeight() >= 196)
                {
                    const bool l3Lk = processor.getPadL3Locked();
                    const bool hasPadNow = curGamepadState.connected;
                    const juce::String hudTxt = l3Lk
                        ? language->T ("★ 質感ロック中（クリックで解除）",
                                       "★ TEXTURE LOCKED (Click to unlock)")
                        : (hasPadNow
                            ? language->T ("ドラッグ / Lスティック (L3確定) で4軸調整",
                                           "Drag or L-Stick (L3 Lock) for 4-Axis Tone")
                            : language->T ("中央ターゲットをドラッグして4方向バランス調整",
                                           "Drag target to balance 4-axis vocal texture"));
                    const juce::Rectangle<int> hudRect (argonPadRect.getX() + 16,
                                                        argonPadRect.getBottom() - 42,
                                                        argonPadRect.getWidth() - 32, 18);
                    g.setColour ((lightPad ? Palette::panel : Palette::bgBot).withAlpha (0.92f));
                    g.fillRoundedRectangle (hudRect.toFloat(), 5.5f);
                    g.setColour (l3Lk ? Palette::yellow : Palette::blue.withAlpha (0.72f));
                    g.drawRoundedRectangle (hudRect.toFloat().reduced (0.5f), 5.5f, l3Lk ? 1.5f : 1.0f);
                    g.setColour (l3Lk ? (lightPad ? Palette::yellowDk : Palette::yellow) : Palette::ink);
                    fitText (g, hudTxt, hudRect.reduced (6, 0), juce::Justification::centred, 11.2f, true);
                }
            }
        }
        else if (accessMode == 1 || accessMode == 3)
        {
            if (staticPass)
            {
                // ★ ユニバーサル・アクセシビリティ 2Dパッド描画（反射・眩しさゼロ、明快な4方向ガイド＆大型ターゲット）
                g.setColour (Palette::bgTop);
                g.fillRoundedRectangle (padF, 12.0f);
                g.setColour (Palette::panelLn);
                g.drawRoundedRectangle (padF.reduced (0.8f), 12.0f, (accessMode == 1) ? 2.2f : 1.4f);

                // 同心円リファレンスリングと十字軸
                g.setColour (Palette::panel2);
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                g.setColour (Palette::panelLn.withAlpha ((accessMode == 1) ? 0.85f : 0.55f));
                g.drawEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f, (accessMode == 1) ? 2.2f : 1.4f);
                g.drawEllipse (cx - ballR * 0.55f, cy - ballR * 0.55f, ballR * 1.1f, ballR * 1.1f, 1.1f);
                g.drawLine (cx - ballR, cy, cx + ballR, cy, (accessMode == 1) ? 1.6f : 1.1f);
                g.drawLine (cx, cy - ballR, cx, cy + ballR, (accessMode == 1) ? 1.6f : 1.1f);

                // 上下左右の4方向ラベル（大文字スタイルは特大・高コントラスト、具体表記スタイルは物理機能名）
                g.setColour (Palette::ink);
                const float dirFont = (accessMode == 1) ? 15.0f : 13.5f;
                fitText (g, (accessMode == 3) ? language->T ("▲ Y+: 近接・高密度", "▲ UP: NEAR")
                                              : language->T ("▲ 上: 近い声・耳元", "▲ UP: CLOSE"),
                         juce::Rectangle<int> ((int) padF.getX() + 8, (int) padF.getY() + 2, (int) padF.getWidth() - 16, 20),
                         juce::Justification::centred, dirFont, true);
                fitText (g, (accessMode == 3) ? language->T ("▼ Y-: 左右空間拡大", "▼ DOWN: WIDTH")
                                              : language->T ("▼ 下: 立体的に広がる", "▼ DOWN: WIDE"),
                         juce::Rectangle<int> ((int) padF.getX() + 8, (int) padF.getBottom() - 22, (int) padF.getWidth() - 16, 20),
                         juce::Justification::centred, dirFont, true);
                g.setColour (Palette::salmon);
                fitText (g, (accessMode == 3) ? language->T ("◀倍音", "◀WARM") : language->T ("◀温かさ", "◀WARM"),
                         juce::Rectangle<int> ((int) padF.getX() + 4, (int) cy - 11, 68, 22),
                         juce::Justification::centredLeft, dirFont, true);
                g.setColour (Palette::ice);
                fitText (g, (accessMode == 3) ? language->T ("高域▶", "AIR▶") : language->T ("明るさ▶", "AIR▶"),
                         juce::Rectangle<int> ((int) padF.getRight() - 72, (int) cy - 11, 68, 22),
                         juce::Justification::centredRight, dirFont, true);
            }
            else
            {
                // 中心から現在位置への太いベクトルラインと大型ターゲットマーカー
                g.setColour (Palette::ice);
                g.drawLine (cx, cy, ox, oy, (accessMode == 1) ? 3.6f : 2.2f);
                const float puckR = (accessMode == 1) ? 13.0f : 10.5f;
                g.setColour ((accessMode == 3) ? Palette::green : Palette::yellow);
                g.fillEllipse (ox - puckR, oy - puckR, puckR * 2.0f, puckR * 2.0f);
                g.setColour ((accessMode == 1) ? juce::Colours::white : Palette::bgTop);
                g.drawEllipse (ox - puckR, oy - puckR, puckR * 2.0f, puckR * 2.0f, (accessMode == 1) ? 2.6f : 1.8f);
                g.setColour (Palette::bgTop);
                g.fillEllipse (ox - 3.5f, oy - 3.5f, 7.0f, 7.0f);
            }
        }
        else if (isLiverStyle)
        {
            if (staticPass)
            {
                // =========================================================================
                // ♥ PERSONA A (V-LIVER): クチュール・クッションパクト（静的台座＆ヒンジ＆ベゼル＆鏡面ベース）
                // =========================================================================
                g.setGradientFill (juce::ColourGradient (
                    (themeMode == 11) ? Palette::panel2.brighter (0.06f) : Palette::panel.brighter (0.05f), padF.getX(), padF.getY(),
                    (themeMode == 11) ? Palette::panel.darker (0.08f)    : Palette::panel2,                 padF.getRight(), padF.getBottom(), false));
                g.fillRoundedRectangle (padF, 18.0f);
                g.setGradientFill (juce::ColourGradient (Palette::salmon.withAlpha (0.24f), cx, cy,
                                                         juce::Colours::transparentWhite, padF.getX(), padF.getY(), true));
                g.fillRoundedRectangle (padF.reduced (2.0f), 16.5f);
                g.setColour (Palette::metalMid);
                g.drawRoundedRectangle (padF.reduced (0.7f), 18.0f, 1.6f);
                g.setColour ((themeMode == 11) ? Palette::metalHi.withAlpha (0.42f) : juce::Colours::white.withAlpha (0.90f));
                g.drawRoundedRectangle (padF.reduced (2.8f), 16.0f, 1.1f);

                g.setColour (Palette::mirrorBot.darker (0.35f).withAlpha (0.26f));
                g.fillEllipse (cx - socketR - 2.5f, cy - socketR + 3.0f, (socketR + 2.5f) * 2.0f, (socketR + 2.5f) * 2.0f);

                const juce::Rectangle<float> hingeR (cx - 22.0f, cy - socketR - 5.5f, 44.0f, 9.0f);
                g.setGradientFill (juce::ColourGradient (Palette::metalHi,  hingeR.getX(), hingeR.getY(),
                                                         Palette::metalMid, hingeR.getRight(), hingeR.getBottom(), false));
                g.fillRoundedRectangle (hingeR, 4.5f);
                g.setColour (Palette::metalDark);
                g.drawRoundedRectangle (hingeR, 4.5f, 1.1f);
                g.drawLine (cx - 10.0f, hingeR.getY() + 1.0f, cx - 10.0f, hingeR.getBottom() - 1.0f, 1.0f);
                g.drawLine (cx + 10.0f, hingeR.getY() + 1.0f, cx + 10.0f, hingeR.getBottom() - 1.0f, 1.0f);

                const juce::Rectangle<float> claspR (cx - 16.0f, cy + socketR - 3.5f, 32.0f, 8.5f);
                g.setGradientFill (juce::ColourGradient (Palette::metalHi,  claspR.getX(), claspR.getY(),
                                                         Palette::metalMid, claspR.getRight(), claspR.getBottom(), false));
                g.fillRoundedRectangle (claspR, 4.2f);
                g.setColour (Palette::metalDark);
                g.drawRoundedRectangle (claspR, 4.2f, 1.1f);
                drawHeartShape (cx, claspR.getCentreY(), 5.2f, Palette::blue);

                g.setGradientFill (juce::ColourGradient (Palette::metalHi,  cx - socketR, cy - socketR,
                                                         Palette::metalMid, cx + socketR, cy + socketR, false));
                g.fillEllipse (cx - socketR, cy - socketR, socketR * 2.0f, socketR * 2.0f);
                for (int p = 0; p < 36; ++p)
                {
                    const float pa = (float) p * juce::MathConstants<float>::twoPi / 36.0f;
                    const float r0 = ballR + 0.8f;
                    const float r1 = socketR - 0.8f;
                    g.setColour ((p % 2 == 0) ? Palette::metalHi.withAlpha (0.58f) : Palette::metalDark.withAlpha (0.45f));
                    g.drawLine (cx + r0 * std::sin (pa), cy - r0 * std::cos (pa),
                                cx + r1 * std::sin (pa), cy - r1 * std::cos (pa), 1.3f);
                }
                g.setColour (Palette::metalDark);
                g.drawEllipse (cx - socketR, cy - socketR, socketR * 2.0f, socketR * 2.0f, 1.4f);

                for (int j = 0; j < 12; ++j)
                {
                    const float ja = (float) j * juce::MathConstants<float>::twoPi / 12.0f;
                    const float jx = cx + (socketR - 2.8f) * std::sin (ja);
                    const float jy = cy - (socketR - 2.8f) * std::cos (ja);
                    const bool isGem = (j % 3 == 0);
                    g.setColour (isGem ? Palette::blue : juce::Colour (0xfffff9fb));
                    g.fillEllipse (jx - 2.4f, jy - 2.4f, 4.8f, 4.8f);
                    g.setColour (Palette::metalDark.withAlpha (0.65f));
                    g.drawEllipse (jx - 2.4f, jy - 2.4f, 4.8f, 4.8f, 0.8f);
                    g.setColour (juce::Colours::white.withAlpha (0.92f));
                    g.fillEllipse (jx - 1.1f, jy - 1.2f, 1.8f, 1.5f);
                }

                juce::Path sphereClip;
                sphereClip.addEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                juce::Graphics::ScopedSaveState clipState (g);
                g.reduceClipRegion (sphereClip);

                g.setGradientFill (juce::ColourGradient (
                    Palette::mirrorTop, cx - ballR * 0.2f, cy - ballR * 0.2f,
                    Palette::mirrorBot, cx + ballR * 0.85f, cy + ballR * 0.85f, true));
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);

                for (int f = 0; f < 16; ++f)
                {
                    const float a0 = (float) f * juce::MathConstants<float>::twoPi / 16.0f;
                    const float a1 = a0 + juce::MathConstants<float>::twoPi / 32.0f;
                    juce::Path facet;
                    facet.startNewSubPath (cx, cy);
                    facet.lineTo (cx + std::cos (a0) * ballR * 1.15f, cy + std::sin (a0) * ballR * 1.15f);
                    facet.lineTo (cx + std::cos (a1) * ballR * 1.15f, cy + std::sin (a1) * ballR * 1.15f);
                    facet.closeSubPath();
                    g.setColour ((f % 2 == 0) ? juce::Colours::white.withAlpha (0.09f)
                                              : Palette::mirrorBot.darker (0.45f).withAlpha (0.14f));
                    g.fillPath (facet);
                }

                g.setGradientFill (juce::ColourGradient (Palette::salmon.withAlpha (0.42f), cx - ballR * 0.65f, cy,
                                                         juce::Colours::transparentBlack, cx + ballR * 0.2f, cy, true));
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                g.setGradientFill (juce::ColourGradient (Palette::ice.withAlpha (0.42f), cx + ballR * 0.65f, cy,
                                                         juce::Colours::transparentBlack, cx - ballR * 0.2f, cy, true));
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                g.setGradientFill (juce::ColourGradient (Palette::metalHi.withAlpha (0.38f), cx, cy - ballR * 0.65f,
                                                         juce::Colours::transparentBlack, cx, cy + ballR * 0.2f, true));
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                g.setGradientFill (juce::ColourGradient (Palette::blue.withAlpha (0.42f), cx, cy + ballR * 0.65f,
                                                         juce::Colours::transparentBlack, cx, cy - ballR * 0.2f, true));
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
            }
            else
            {
                juce::Path sphereClip;
                sphereClip.addEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                juce::Graphics::ScopedSaveState clipState (g);
                g.reduceClipRegion (sphereClip);

                // 3D回転する貴金属フィリグリー天球メッシュ
                const float rotY = (argonOrbX - 0.5f) * 2.35f - 0.30f;
                const float rotX = -(argonOrbY - 0.5f) * 2.35f + 0.34f;
                const float cosY = std::cos (rotY), sinY = std::sin (rotY);
                const float cosX = std::cos (rotX), sinX = std::sin (rotX);
                auto project3D = [&] (float x0, float y0, float z0, float& sx, float& sy, float& sz)
                {
                    const float x1 =  x0 * cosY + z0 * sinY;
                    const float z1 = -x0 * sinY + z0 * cosY;
                    const float y2 =  y0 * cosX - z1 * sinX;
                    const float z2 =  y0 * sinX + z1 * cosX;
                    sx = cx + x1 * ballR;
                    sy = cy + y2 * ballR;
                    sz = z2;
                };

                for (int latIdx = -2; latIdx <= 2; ++latIdx)
                {
                    const float lat = (float) latIdx * 0.48f;
                    const float rLat = std::cos (lat), y0 = std::sin (lat);
                    const bool isEq = (latIdx == 0);
                    juce::Path latPath;
                    bool penDown = false;
                    for (int step = 0; step <= 24; ++step)
                    {
                        const float lon = -juce::MathConstants<float>::pi + (float) step * juce::MathConstants<float>::twoPi / 24.0f;
                        float sx, sy, sz;
                        project3D (rLat * std::sin (lon), y0, rLat * std::cos (lon), sx, sy, sz);
                        if (sz > -0.05f)
                        {
                            if (! penDown) { latPath.startNewSubPath (sx, sy); penDown = true; }
                            else           { latPath.lineTo (sx, sy); }
                        }
                        else penDown = false;
                    }
                    g.setColour (isEq ? Palette::metalHi.withAlpha (0.76f) : Palette::mirrorTop.brighter (0.45f).withAlpha (0.36f));
                    g.strokePath (latPath, juce::PathStrokeType (isEq ? 1.7f : 1.0f));
                }
                for (int lonIdx = -2; lonIdx <= 2; ++lonIdx)
                {
                    const float lon = (float) lonIdx * 0.52f;
                    const float sinLon = std::sin (lon), cosLon = std::cos (lon);
                    const bool isPrime = (lonIdx == 0);
                    juce::Path lonPath;
                    bool penDown = false;
                    for (int step = 0; step <= 24; ++step)
                    {
                        const float lat = -juce::MathConstants<float>::halfPi + (float) step * juce::MathConstants<float>::pi / 24.0f;
                        const float rLat = std::cos (lat);
                        float sx, sy, sz;
                        project3D (rLat * sinLon, std::sin (lat), rLat * cosLon, sx, sy, sz);
                        if (sz > -0.05f)
                        {
                            if (! penDown) { lonPath.startNewSubPath (sx, sy); penDown = true; }
                            else           { lonPath.lineTo (sx, sy); }
                        }
                        else penDown = false;
                    }
                    g.setColour (isPrime ? Palette::metalHi.withAlpha (0.76f) : Palette::mirrorTop.brighter (0.45f).withAlpha (0.34f));
                    g.strokePath (lonPath, juce::PathStrokeType (isPrime ? 1.7f : 1.0f));
                }

                // 操作極 (ox, oy) の貴金属カメオ光輪＋4つのジュエル・スターサテライト
                const float inLv = juce::jlimit (0.0f, 1.0f, processor.getInputLevel() * 3.5f);
                const float pulseR = 15.0f + (vAct + fAct + sAct + hAct + inLv) * 10.0f;
                g.setGradientFill (juce::ColourGradient (Palette::metalHi.withAlpha (0.55f), ox, oy,
                                                         juce::Colours::transparentWhite, ox + pulseR * 1.7f, oy, true));
                g.fillEllipse (ox - pulseR * 1.7f, oy - pulseR * 1.7f, pulseR * 3.4f, pulseR * 3.4f);
                g.setColour (Palette::metalHi.withAlpha (0.85f));
                g.drawEllipse (ox - pulseR, oy - pulseR, pulseR * 2.0f, pulseR * 2.0f, 1.5f);

                const float satVals[4] = { vVal, fVal, sVal, hVal };
                const float satActs[4] = { vAct, fAct, sAct, hAct };
                const juce::Colour satCols[4] = {
                    Palette::salmon.brighter (0.42f), Palette::metalHi,
                    Palette::ice.brighter (0.42f),    Palette::blue.brighter (0.42f)
                };
                const float baseAngles[4] = { -2.45f, -1.57f, -0.55f, 1.57f };
                for (int s = 0; s < 4; ++s)
                {
                    const float satDist = 14.0f + satVals[s] * 0.13f + satActs[s] * 7.5f;
                    const float satAng  = baseAngles[s] + satActs[s] * 1.2f;
                    const float sx = ox + std::cos (satAng) * satDist;
                    const float sy = oy + std::sin (satAng) * satDist;
                    g.setColour (Palette::metalHi.withAlpha (0.82f));
                    g.drawLine (ox, oy, sx, sy, 1.4f);
                    drawSparkle4 (sx, sy, 6.2f, satCols[s]);
                }

                // ★ ポインター本体: 純白エンジェルウィング（貴金属縁）付き 3D ハートジュエル (`♥`)
                g.setColour (Palette::mirrorBot.darker (0.55f).withAlpha (0.42f));
                g.fillEllipse (ox - 19.5f, oy - 4.0f, 12.0f, 7.0f);
                g.fillEllipse (ox + 7.5f,  oy - 4.0f, 12.0f, 7.0f);
                g.setColour (juce::Colours::white.withAlpha (0.98f));
                g.fillEllipse (ox - 19.0f, oy - 5.8f, 11.5f, 6.4f);
                g.fillEllipse (ox + 7.5f,  oy - 5.8f, 11.5f, 6.4f);
                g.setColour (Palette::metalMid);
                g.drawEllipse (ox - 19.0f, oy - 5.8f, 11.5f, 6.4f, 1.2f);
                g.drawEllipse (ox + 7.5f,  oy - 5.8f, 11.5f, 6.4f, 1.2f);

                drawHeartShape (ox, oy + 1.4f, 13.0f, Palette::metalHi);
                drawHeartShape (ox, oy,        11.0f, Palette::blue);
                drawHeartShape (ox, oy - 0.6f, 7.2f,  Palette::salmon.brighter (0.28f));
                g.setColour (juce::Colours::white.withAlpha (0.95f));
                g.fillEllipse (ox - 4.6f, oy - 4.8f, 3.8f, 2.8f);

                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.52f), cx - ballR * 0.25f, cy - ballR * 0.92f,
                                                         juce::Colours::transparentWhite,        cx - ballR * 0.10f, cy - ballR * 0.12f, false));
                g.fillEllipse (cx - ballR * 0.76f, cy - ballR * 0.90f, ballR * 1.52f, ballR * 0.80f);
                g.setColour (Palette::mirrorBot.darker (0.55f).withAlpha (0.42f));
                g.drawEllipse (cx - ballR + 1.0f, cy - ballR + 1.0f, (ballR - 1.0f) * 2.0f, (ballR - 1.0f) * 2.0f, 2.8f);
                g.setColour (Palette::metalMid);
                g.drawEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f, 1.8f);
            }
        }
        else if (isYuruStyle)
        {
            const juce::Colour bloomCols[4] = { Palette::salmon, Palette::yellow, Palette::green, Palette::blue };
            if (staticPass)
            {
                // =========================================================================
                // 🍰 PERSONA B (YURU-FUWA PATISSERIE): 焦がしキャラメル＆ベリー・パティスリーガラスドーム（静的台座＆ドームベース）
                // =========================================================================
                g.setGradientFill (juce::ColourGradient (Palette::panel.brighter (0.04f), padF.getX(), padF.getY(),
                                                         Palette::panel2.darker (0.06f), padF.getRight(), padF.getBottom(), false));
                g.fillRoundedRectangle (padF, 18.0f);
                g.setColour (Palette::panelLn);
                g.drawRoundedRectangle (padF.reduced (0.6f), 18.0f, 1.5f);
                g.setColour (Palette::yellow.withAlpha (0.65f));
                for (float sx = padF.getX() + 14.0f; sx < padF.getRight() - 14.0f; sx += 10.0f)
                {
                    g.fillRoundedRectangle (sx, padF.getY() + 3.5f, 5.0f, 1.6f, 0.8f);
                    g.fillRoundedRectangle (sx, padF.getBottom() - 5.0f, 5.0f, 1.6f, 0.8f);
                }

                for (int p = 0; p < 20; ++p)
                {
                    const float pa = (float) p * juce::MathConstants<float>::twoPi / 20.0f;
                    const float wx = cx + (socketR + 2.0f) * std::sin (pa);
                    const float wy = cy - (socketR + 2.0f) * std::cos (pa);
                    g.setColour (nightTheme() ? Palette::panel.brighter (0.22f) : juce::Colour (0xfffff7ee));
                    g.fillEllipse (wx - 6.5f, wy - 6.5f, 13.0f, 13.0f);
                    g.setColour (Palette::panelLn.withAlpha (0.65f));
                    g.drawEllipse (wx - 6.5f, wy - 6.5f, 13.0f, 13.0f, 1.0f);
                }
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2c288), cx - socketR, cy - socketR,
                                                         juce::Colour (0xffb86f42), cx + socketR, cy + socketR, false));
                g.fillEllipse (cx - socketR, cy - socketR, socketR * 2.0f, socketR * 2.0f);
                g.setColour (juce::Colour (0xff8c4f2b));
                g.drawEllipse (cx - socketR, cy - socketR, socketR * 2.0f, socketR * 2.0f, 1.4f);

                for (int sp = 0; sp < 12; ++sp)
                {
                    const float sa = (float) sp * juce::MathConstants<float>::twoPi / 12.0f;
                    const float sx = cx + (socketR - 2.6f) * std::sin (sa);
                    const float sy = cy - (socketR - 2.6f) * std::cos (sa);
                    const juce::Colour sc = (sp % 3 == 0) ? Palette::salmon : (sp % 3 == 1) ? Palette::green : Palette::blue;
                    g.setColour (sc);
                    g.fillEllipse (sx - 2.5f, sy - 2.5f, 5.0f, 5.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.88f));
                    g.fillEllipse (sx - 1.1f, sy - 1.2f, 1.8f, 1.5f);
                }

                juce::Path sphereClip;
                sphereClip.addEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                juce::Graphics::ScopedSaveState clipState (g);
                g.reduceClipRegion (sphereClip);

                const auto domeTop = nightTheme() ? juce::Colour (0xff3d2638) : juce::Colour (0xfffbe4d8);
                const auto domeBot = nightTheme() ? juce::Colour (0xff1e131d) : juce::Colour (0xffc97a88);
                g.setGradientFill (juce::ColourGradient (domeTop, cx - ballR * 0.2f, cy - ballR * 0.2f,
                                                         domeBot, cx + ballR * 0.85f, cy + ballR * 0.85f, true));
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);

                const float bxOff[4] = { -0.55f, 0.0f, 0.55f, 0.0f };
                const float byOff[4] = { 0.0f, -0.55f, 0.0f, 0.55f };
                for (int b = 0; b < 4; ++b)
                {
                    g.setGradientFill (juce::ColourGradient (bloomCols[b].withAlpha (0.38f),
                                                             cx + ballR * bxOff[b], cy + ballR * byOff[b],
                                                             bloomCols[b].withAlpha (0.0f), cx, cy, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                }
            }
            else
            {
                juce::Path sphereClip;
                sphereClip.addEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                juce::Graphics::ScopedSaveState clipState (g);
                g.reduceClipRegion (sphereClip);

                // 3D回転するキャラメル＆ベリー・リボンメッシュ
                const float rotY = (argonOrbX - 0.5f) * 2.2f - 0.25f;
                const float rotX = -(argonOrbY - 0.5f) * 2.2f + 0.30f;
                const float cosY = std::cos (rotY), sinY = std::sin (rotY);
                const float cosX = std::cos (rotX), sinX = std::sin (rotX);
                auto project3D = [&] (float x0, float y0, float z0, float& sx, float& sy, float& sz)
                {
                    const float x1 =  x0 * cosY + z0 * sinY;
                    const float z1 = -x0 * sinY + z0 * cosY;
                    const float y2 =  y0 * cosX - z1 * sinX;
                    const float z2 =  y0 * sinX + z1 * cosX;
                    sx = cx + x1 * ballR; sy = cy + y2 * ballR; sz = z2;
                };
                for (int latIdx = -2; latIdx <= 2; ++latIdx)
                {
                    const float lat = (float) latIdx * 0.48f, rLat = std::cos (lat), y0 = std::sin (lat);
                    juce::Path p; bool down = false;
                    for (int step = 0; step <= 24; ++step)
                    {
                        const float lon = -juce::MathConstants<float>::pi + (float) step * juce::MathConstants<float>::twoPi / 24.0f;
                        float sx, sy, sz; project3D (rLat * std::sin (lon), y0, rLat * std::cos (lon), sx, sy, sz);
                        if (sz > -0.05f) { if (! down) { p.startNewSubPath (sx, sy); down = true; } else p.lineTo (sx, sy); }
                        else down = false;
                    }
                    g.setColour (Palette::ink.withAlpha (latIdx == 0 ? 0.42f : 0.20f));
                    g.strokePath (p, juce::PathStrokeType (latIdx == 0 ? 1.6f : 1.0f));
                }
                for (int lonIdx = -2; lonIdx <= 2; ++lonIdx)
                {
                    const float lon = (float) lonIdx * 0.55f, sinLon = std::sin (lon), cosLon = std::cos (lon);
                    juce::Path p; bool down = false;
                    for (int step = 0; step <= 24; ++step)
                    {
                        const float lat = -juce::MathConstants<float>::halfPi + (float) step * juce::MathConstants<float>::pi / 24.0f;
                        float sx, sy, sz; project3D (std::cos (lat) * sinLon, std::sin (lat), std::cos (lat) * cosLon, sx, sy, sz);
                        if (sz > -0.05f) { if (! down) { p.startNewSubPath (sx, sy); down = true; } else p.lineTo (sx, sy); }
                        else down = false;
                    }
                    g.setColour (Palette::salmon.withAlpha (lonIdx == 0 ? 0.52f : 0.24f));
                    g.strokePath (p, juce::PathStrokeType (lonIdx == 0 ? 1.6f : 1.0f));
                }

                // 4つのミニマカロン・サテライト
                const float satVals[4] = { vVal, fVal, sVal, hVal };
                const float satActs[4] = { vAct, fAct, sAct, hAct };
                const float baseAngles[4] = { -2.45f, -1.57f, -0.55f, 1.57f };
                for (int s = 0; s < 4; ++s)
                {
                    const float satDist = 14.0f + satVals[s] * 0.13f + satActs[s] * 7.5f;
                    const float satAng  = baseAngles[s] + satActs[s] * 1.2f;
                    const float sx = ox + std::cos (satAng) * satDist;
                    const float sy = oy + std::sin (satAng) * satDist;
                    g.setColour (Palette::ink.withAlpha (0.55f));
                    g.drawLine (ox, oy, sx, sy, 1.4f);
                    g.setColour (bloomCols[s]);
                    g.fillEllipse (sx - 4.8f, sy - 4.8f, 9.6f, 9.6f);
                    g.setColour (juce::Colours::white.withAlpha (0.95f));
                    g.fillRoundedRectangle (sx - 5.0f, sy - 1.1f, 10.0f, 2.2f, 1.0f);
                    g.setColour (Palette::ink.withAlpha (0.65f));
                    g.drawEllipse (sx - 4.8f, sy - 4.8f, 9.6f, 9.6f, 0.9f);
                }

                // ★ ポインター本体: 渦巻きフランボワーズ・ロリポップ (Swirl Lollipop)
                g.setColour (Palette::ink.withAlpha (0.75f));
                g.drawLine (ox + 1.0f, oy + 8.5f, ox + 8.0f, oy + 19.5f, 4.2f);
                g.setColour (juce::Colour (0xfffff8f0));
                g.drawLine (ox, oy + 8.0f, ox + 7.0f, oy + 19.0f, 2.6f);
                g.setGradientFill (juce::ColourGradient (Palette::salmon.brighter (0.22f), ox - 5.0f, oy - 5.0f,
                                                         Palette::salmon.darker (0.18f), ox + 6.0f, oy + 6.0f, true));
                g.fillEllipse (ox - 10.8f, oy - 10.8f, 21.6f, 21.6f);
                juce::Path swirl;
                for (int sw = 0; sw <= 20; ++sw)
                {
                    const float t = (float) sw / 20.0f;
                    const float a = t * juce::MathConstants<float>::twoPi * 1.6f;
                    const float rSw = t * 8.6f;
                    const float sx = ox + std::cos (a) * rSw, sy = oy + std::sin (a) * rSw;
                    if (sw == 0) swirl.startNewSubPath (sx, sy); else swirl.lineTo (sx, sy);
                }
                g.setColour (juce::Colour (0xfffff8f2).withAlpha (0.95f));
                g.strokePath (swirl, juce::PathStrokeType (2.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (Palette::ink.withAlpha (0.82f));
                g.drawEllipse (ox - 10.8f, oy - 10.8f, 21.6f, 21.6f, 1.5f);

                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.52f), cx - ballR * 0.25f, cy - ballR * 0.90f,
                                                         juce::Colours::transparentWhite,        cx - ballR * 0.10f, cy - ballR * 0.10f, false));
                g.fillEllipse (cx - ballR * 0.76f, cy - ballR * 0.90f, ballR * 1.52f, ballR * 0.82f);
                g.setColour (juce::Colour (0xff8c4f2b));
                g.drawEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f, 1.7f);
            }
        }
        else
        {
            const auto rimAccent = ! knobInnerArtOn ? Palette::blue
                                 : (oceanStarTheme() || themeMode == 0) ? Palette::metalHi
                                 : (isStudioStyle || themeMode == 3) ? Palette::yellow : Palette::ice;
            if (staticPass)
            {
                // =========================================================================
                // 🌿✦🎛★ PERSONA C / D / E: 静的ソケット・ベゼル・36目盛り・球面ジオラマ下地
                // =========================================================================
                if (themeMode == 0 && knobInnerArtOn)
                {
                    // ★ 3D天球の四角い囲い枠を撤廃し、背後のボケ光彩の上に直接アストロラーベ天球リングを浮遊させる
                    const juce::Colour orbAura = Palette::yellow.interpolatedWith (Palette::salmon, 0.35f);
                    g.setGradientFill (juce::ColourGradient (orbAura.withAlpha (0.20f), cx, cy,
                                                             orbAura.withAlpha (0.0f),  cx + socketR * 1.38f, cy, true));
                    g.fillEllipse (cx - socketR * 1.38f, cy - socketR * 1.38f, socketR * 2.76f, socketR * 2.76f);
                    g.setColour (Palette::metalHi.withAlpha (0.24f));
                    g.drawEllipse (cx - socketR - 11.0f, cy - socketR - 11.0f, (socketR + 11.0f) * 2.0f, (socketR + 11.0f) * 2.0f, 0.85f);
                    for (int deg = 0; deg < 36; ++deg)
                    {
                        const float da = (float) deg * juce::MathConstants<float>::twoPi / 36.0f;
                        const float r0 = socketR + 8.5f, r1 = socketR + ((deg % 3 == 0) ? 12.0f : 10.2f);
                        g.setColour (Palette::metalHi.withAlpha ((deg % 3 == 0) ? 0.45f : 0.20f));
                        g.drawLine (cx + r0 * std::cos (da), cy + r0 * std::sin (da),
                                    cx + r1 * std::cos (da), cy + r1 * std::sin (da), (deg % 3 == 0) ? 1.2f : 0.8f);
                    }
                }
                else
                {
                    const bool lightPad = Palette::panel.getPerceivedBrightness() > 0.55f;
                    const auto deckBgTop = ! knobInnerArtOn ? (lightPad ? Palette::panel2 : Palette::bgBot)
                                         : oceanStarTheme() ? Palette::mirrorTop.withAlpha (0.34f)
                                         : pastelTheme()    ? Palette::panel2.darker (0.04f) : Palette::bgTop.darker (0.48f);
                    const auto deckBgBot = ! knobInnerArtOn ? (lightPad ? Palette::panel2.darker (0.04f) : Palette::bgBot.darker (0.15f))
                                         : oceanStarTheme() ? Palette::mirrorBot.withAlpha (0.44f)
                                         : pastelTheme()    ? Palette::panel.darker  (0.08f) : Palette::panel.darker (0.30f);
                    g.setGradientFill (juce::ColourGradient (deckBgTop, padF.getX(), padF.getY(),
                                                             deckBgBot, padF.getRight(), padF.getBottom(), false));
                    g.fillRoundedRectangle (padF, knobInnerArtOn ? 14.0f : 9.0f);
                    g.setColour (! knobInnerArtOn ? Palette::panelLn
                               : oceanStarTheme() ? Palette::metalMid.withAlpha (0.72f)
                               : isStudioStyle    ? Palette::yellow.withAlpha (0.55f) : Palette::panelLn.withAlpha (0.65f));
                    g.drawRoundedRectangle (padF.reduced (0.5f), knobInnerArtOn ? 14.0f : 9.0f, 1.0f);
                }

                for (int q = 0; q < 4; ++q)
                {
                    const float qa = (float) q * juce::MathConstants<float>::halfPi + 0.785f;
                    juce::Path orbitArc;
                    orbitArc.addCentredArc (cx, cy, socketR + 6.5f, socketR + 6.5f, 0.0f,
                                            qa - 0.34f, qa + 0.34f, true);
                    g.setColour (rimAccent.withAlpha (knobInnerArtOn ? 0.55f : 0.28f));
                    g.strokePath (orbitArc, juce::PathStrokeType (knobInnerArtOn ? 1.5f : 1.1f));
                }

                g.setColour (juce::Colours::black.withAlpha (Palette::panel.getPerceivedBrightness() > 0.55f ? 0.10f : 0.36f));
                g.fillEllipse (cx - socketR - 2.0f, cy - socketR + 2.0f, (socketR + 2.0f) * 2.0f, (socketR + 2.0f) * 2.0f);
                if (! knobInnerArtOn)
                {
                    g.setGradientFill (juce::ColourGradient (Palette::panel2.brighter (0.06f), cx - socketR, cy - socketR,
                                                             Palette::track,                   cx + socketR, cy + socketR, false));
                }
                else if (oceanStarTheme() || themeMode == 0)
                {
                    g.setGradientFill (juce::ColourGradient (Palette::metalHi,   cx - socketR, cy - socketR,
                                                             Palette::metalDark, cx + socketR, cy + socketR, false));
                }
                else if (isStudioStyle || themeMode == 3)
                {
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8b268), cx - socketR, cy - socketR,
                                                             juce::Colour (0xff59421c), cx + socketR, cy + socketR, false));
                }
                else
                {
                    g.setGradientFill (juce::ColourGradient (Palette::panel2.brighter (0.28f), cx - socketR, cy - socketR,
                                                             Palette::bgTop.darker (pastelTheme() ? 0.15f : 0.50f), cx + socketR, cy + socketR, false));
                }
                g.fillEllipse (cx - socketR, cy - socketR, socketR * 2.0f, socketR * 2.0f);
                g.setColour (knobInnerArtOn ? rimAccent.withAlpha (0.68f) : Palette::panelLn);
                g.drawEllipse (cx - socketR, cy - socketR, socketR * 2.0f, socketR * 2.0f, 1.2f);

                if (knobInnerArtOn && (isNatureAura || themeMode == 0))
                {
                    drawSparkle4 (cx, cy - socketR - 1.0f, 5.5f, Palette::yellow);
                    drawSparkle4 (cx, cy + socketR + 1.0f, 5.5f, Palette::blue);
                    drawSparkle4 (cx - socketR - 1.0f, cy, 5.5f, Palette::salmon);
                    drawSparkle4 (cx + socketR + 1.0f, cy, 5.5f, Palette::ice);
                }

                juce::Path sphereClip;
                sphereClip.addEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                juce::Graphics::ScopedSaveState clipState (g);
                g.reduceClipRegion (sphereClip);

                const bool lightSphere = (! knobInnerArtOn) && Palette::panel.getPerceivedBrightness() > 0.55f;
                const auto spTop = ! knobInnerArtOn ? (lightSphere ? Palette::panel : Palette::panel2.brighter (0.08f))
                                 : (themeMode == 15) ? juce::Colour (0xff00f5d4)
                                 : (themeMode == 0 || themeMode == 14) ? juce::Colour (0xff12285c)
                                 : oceanStarTheme()  ? Palette::mirrorTop.brighter (0.18f)
                                 : (themeMode == 2)  ? juce::Colour (0xffe8f6ee)
                                 : isStudioStyle     ? juce::Colour (0xff2c2419)
                                                     : Palette::panel2.brighter (0.20f);
                const auto spBot = ! knobInnerArtOn ? (lightSphere ? Palette::panel2.darker (0.06f) : Palette::bgBot.darker (0.22f))
                                 : (themeMode == 15) ? juce::Colour (0xff023e8a)
                                 : (themeMode == 0 || themeMode == 14) ? juce::Colour (0xff040714)
                                 : oceanStarTheme()  ? Palette::mirrorBot.darker (0.25f)
                                 : (themeMode == 2)  ? juce::Colour (0xffb8dec8)
                                 : isStudioStyle     ? juce::Colour (0xff120e0a)
                                                     : Palette::bgBot.darker (0.68f);
                g.setGradientFill (juce::ColourGradient (
                    spTop, cx - ballR * 0.25f, cy - ballR * 0.25f,
                    spBot, cx + ballR * 0.85f, cy + ballR * 0.85f, true));
                g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);

                if (! knobInnerArtOn)
                {
                    g.setGradientFill (juce::ColourGradient (Palette::blue.withAlpha (lightSphere ? 0.14f : 0.18f), cx, cy,
                                                             Palette::blue.withAlpha (0.0f), cx + ballR * 0.85f, cy, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                }
                else if (themeMode == 0 || themeMode == 14)
                {
                    // ★ 球体内部の宵闇ランタン花火コア＆タンポポ状「花火の光の綿毛」＆マルチカラー玉ボケ（純粋深紺コントラスト）
                    const juce::Colour orbAmber (0xffffaa2b), orbCream (0xfffff8d8);
                    g.setGradientFill (juce::ColourGradient (orbAmber.withAlpha (0.58f), cx + ballR * 0.06f, cy + ballR * 0.56f,
                                                             orbAmber.withAlpha (0.0f),  cx + ballR * 0.06f, cy - ballR * 0.08f, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                    g.setGradientFill (juce::ColourGradient (orbCream.withAlpha (0.76f), cx + ballR * 0.08f, cy + ballR * 0.52f,
                                                             orbCream.withAlpha (0.0f),  cx + ballR * 0.08f, cy + ballR * 0.14f, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);

                    // 球体内部に咲く3つの「花火の光の綿毛クラスタ」
                    struct OrbFirework { float dx, dy, r; juce::uint32 col; float a; };
                    static const OrbFirework kOrbFw[3] = {
                        { -0.34f, -0.18f, 0.38f, 0xff38d9bf, 0.72f },
                        {  0.28f, -0.22f, 0.42f, 0xffff708e, 0.75f },
                        {  0.04f,  0.22f, 0.46f, 0xffffb838, 0.82f }
                    };
                    for (const auto& fw : kOrbFw)
                    {
                        const float fx = cx + fw.dx * ballR, fy = cy + fw.dy * ballR, fr = fw.r * ballR;
                        const juce::Colour fc (fw.col);
                        g.setGradientFill (juce::ColourGradient (fc.withAlpha (fw.a * 0.40f), fx, fy,
                                                                 fc.withAlpha (0.0f), fx + fr, fy, true));
                        g.fillEllipse (fx - fr, fy - fr, fr * 2.0f, fr * 2.0f);
                        const int rays = 20;
                        for (int ri = 0; ri < rays; ++ri)
                        {
                            const float ang = (float) ri * juce::MathConstants<float>::twoPi / (float) rays + fw.dx;
                            const float rLen = fr * ((ri % 3 == 0) ? 0.94f : ((ri % 2 == 0) ? 0.68f : 0.46f));
                            const float x0 = fx + std::cos (ang) * (fr * 0.08f), y0 = fy + std::sin (ang) * (fr * 0.08f);
                            const float x1 = fx + std::cos (ang) * rLen,         y1 = fy + std::sin (ang) * rLen;
                            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (fw.a * 0.62f), x0, y0,
                                                                     fc.withAlpha (0.0f), x1, y1, false));
                            g.drawLine (x0, y0, x1, y1, (ri % 3 == 0) ? 1.1f : 0.7f);
                            if (ri % 2 == 0)
                            {
                                g.setColour (fc.brighter (0.40f).withAlpha (fw.a * 0.75f));
                                g.fillEllipse (x1 - 1.3f, y1 - 1.3f, 2.6f, 2.6f);
                            }
                        }
                    }

                    struct OrbBokeh { float dx, dy, r; juce::uint32 col; float a; };
                    static const OrbBokeh kOrbBokeh[] = {
                        { -0.46f,  0.16f, 0.26f, 0xff38c8f2, 0.46f },
                        { -0.22f, -0.32f, 0.22f, 0xfff6b856, 0.48f },
                        {  0.30f, -0.26f, 0.24f, 0xffff708e, 0.46f },
                        {  0.48f,  0.14f, 0.22f, 0xff38d9bf, 0.44f },
                        {  0.06f,  0.42f, 0.30f, 0xfffff2b8, 0.56f },
                        { -0.30f,  0.44f, 0.20f, 0xffffaa2b, 0.48f },
                        {  0.28f,  0.40f, 0.20f, 0xffff708e, 0.46f },
                        {  0.52f, -0.34f, 0.16f, 0xffffe6c8, 0.58f }
                    };
                    for (const auto& ob : kOrbBokeh)
                    {
                        const float bx = cx + ob.dx * ballR, by = cy + ob.dy * ballR, br = ob.r * ballR;
                        const juce::Colour c (ob.col);
                        g.setGradientFill (juce::ColourGradient (c.withAlpha (ob.a), bx, by,
                                                                 c.withAlpha (0.0f), bx + br, by, true));
                        g.fillEllipse (bx - br, by - br, br * 2.0f, br * 2.0f);
                        g.setColour (c.brighter (0.35f).withAlpha (ob.a * 0.60f));
                        g.fillEllipse (bx - br * 0.44f, by - br * 0.44f, br * 0.88f, br * 0.88f);
                    }
                }
                else if (themeMode == 15)
                {
                    ThemePainter::drawCausticWaveMesh (g, { cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f },
                                                       juce::Colour (0xffcaf0f8), 0.46f, 2);
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xaa90f1ef), cx, cy + ballR * 0.92f,
                                                             juce::Colours::transparentBlack, cx, cy + ballR * 0.15f, false));
                    g.fillEllipse (cx - ballR * 0.88f, cy - ballR * 0.50f, ballR * 1.76f, ballR * 1.40f);
                    for (int b = 0; b < 6; ++b)
                    {
                        const float bx = cx + (ThemePainter::hash01 (b * 19 + 3) - 0.5f) * ballR * 1.35f;
                        const float by = cy + (ThemePainter::hash01 (b * 19 + 11) - 0.5f) * ballR * 1.35f;
                        ThemePainter::drawWaterDroplet (g, bx, by, 3.2f + 4.5f * ThemePainter::hash01 (b * 19 + 23),
                                                        juce::Colour (0xff48cae4), 0.85f);
                    }
                }
                else if (themeMode == 14)
                {
                    juce::Path galBand;
                    galBand.startNewSubPath (cx - ballR * 0.9f, cy + ballR * 0.65f);
                    galBand.quadraticTo (cx, cy - ballR * 0.10f, cx + ballR * 0.9f, cy - ballR * 0.65f);
                    g.setColour (juce::Colour (0x55ec4899));
                    g.strokePath (galBand, juce::PathStrokeType (ballR * 0.42f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    g.setColour (juce::Colour (0x6638bdf8));
                    g.strokePath (galBand, juce::PathStrokeType (ballR * 0.22f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    for (int s = 0; s < 24; ++s)
                    {
                        const float sx = cx + (ThemePainter::hash01 (s * 17 + 5) - 0.5f) * ballR * 1.6f;
                        const float sy = cy + (ThemePainter::hash01 (s * 17 + 13) - 0.5f) * ballR * 1.6f;
                        g.setColour ((s % 3 == 0) ? juce::Colour (0xfffef08a) : juce::Colours::white);
                        g.fillEllipse (sx - 1.2f, sy - 1.2f, 2.4f, 2.4f);
                    }
                }
                else if (themeMode == 16)
                {
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0x99ffbe0b), cx, cy + ballR * 0.12f,
                                                             juce::Colours::transparentBlack, cx + ballR * 0.78f, cy + ballR * 0.12f, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                    for (int rp = 0; rp < 7; ++rp)
                    {
                        const float ry = cy + ballR * (0.16f + 0.10f * (float) rp);
                        const float rw = ballR * (0.68f - 0.06f * (float) rp);
                        g.setColour (juce::Colour (0xfffff3b0).withAlpha (0.58f - (float) rp * 0.06f));
                        g.drawLine (cx - rw, ry, cx + rw, ry, 1.6f);
                    }
                }
                else if (themeMode == 17)
                {
                    g.setColour (juce::Colour (0x55bae6fd));
                    g.drawEllipse (cx - ballR * 0.65f, cy + ballR * 0.18f, ballR * 1.30f, ballR * 0.34f, 1.2f);
                    ThemePainter::drawMapleLeaf   (g, cx - ballR * 0.35f, cy - ballR * 0.18f, 7.5f, -0.4f, juce::Colour (0xffe11d48), 0.88f);
                    ThemePainter::drawMapleLeaf   (g, cx + ballR * 0.32f, cy + ballR * 0.25f, 6.8f,  0.6f, juce::Colour (0xfff59e0b), 0.85f);
                    ThemePainter::drawSnowCrystal (g, cx + ballR * 0.28f, cy - ballR * 0.34f, 6.2f,  0.2f, juce::Colour (0xffe0f2fe), 0.88f);
                    ThemePainter::drawSnowCrystal (g, cx - ballR * 0.24f, cy + ballR * 0.32f, 5.4f,  0.7f, juce::Colour (0xffbae6fd), 0.82f);
                }

                if (isStudioStyle)
                {
                    g.setColour (Palette::yellow.withAlpha (0.22f));
                    g.drawHorizontalLine (juce::roundToInt (cy), cx - ballR, cx + ballR);
                    g.drawVerticalLine   (juce::roundToInt (cx), cy - ballR, cy + ballR);
                    g.drawLine (cx - ballR * 0.7f, cy - ballR * 0.7f, cx + ballR * 0.7f, cy + ballR * 0.7f, 0.9f);
                    g.drawLine (cx - ballR * 0.7f, cy + ballR * 0.7f, cx + ballR * 0.7f, cy - ballR * 0.7f, 0.9f);
                }

                if (knobInnerArtOn && themeMode != 0 && themeMode != 14)
                {
                    g.setGradientFill (juce::ColourGradient (Palette::salmon.withAlpha (0.28f), cx - ballR * 0.7f, cy,
                                                             Palette::salmon.withAlpha (0.0f),  cx + ballR * 0.2f, cy, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                    g.setGradientFill (juce::ColourGradient (Palette::ice.withAlpha (0.28f), cx + ballR * 0.7f, cy,
                                                             Palette::ice.withAlpha (0.0f),  cx - ballR * 0.2f, cy, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                    g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.24f), cx, cy - ballR * 0.7f,
                                                             Palette::yellow.withAlpha (0.0f),  cx, cy + ballR * 0.2f, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                    g.setGradientFill (juce::ColourGradient (Palette::blue.withAlpha (0.28f), cx, cy + ballR * 0.7f,
                                                             Palette::blue.withAlpha (0.0f),  cx, cy - ballR * 0.2f, true));
                    g.fillEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                }
            }
            else
            {
                if (! isNatureAura)
                {
                    const float brAngles[4] = { juce::MathConstants<float>::pi, -juce::MathConstants<float>::halfPi, 0.0f, juce::MathConstants<float>::halfPi };
                    const juce::Colour brCols[4] = {
                        knobInnerArtOn ? Palette::salmon : Palette::green,
                        knobInnerArtOn ? Palette::yellow : Palette::blue,
                        Palette::ice,
                        Palette::blue
                    };
                    const float brVals[4] = { vVal, fVal, sVal, hVal };
                    for (int b = 0; b < 4; ++b)
                    {
                        const float ba = brAngles[b];
                        juce::Path bearing;
                        bearing.addCentredArc (cx, cy, socketR + 1.5f, socketR + 1.5f, 0.0f,
                                               ba - 0.24f + juce::MathConstants<float>::halfPi,
                                               ba + 0.24f + juce::MathConstants<float>::halfPi, true);
                        g.setColour (brCols[b].withAlpha ((knobInnerArtOn ? 0.38f : 0.24f) + 0.50f * (brVals[b] * 0.01f)));
                        g.strokePath (bearing, juce::PathStrokeType (knobInnerArtOn ? 3.6f : 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    }
                }

                // 3. 球体内部の3D回転メッシュ＆ポインター描画（下地ジオラマはoverviewBackdropCacheから高速転送済み）
                {
                    juce::Path sphereClip;
                    sphereClip.addEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f);
                    juce::Graphics::ScopedSaveState clipState (g);
                    g.reduceClipRegion (sphereClip);

                    const float rotY = (argonOrbX - 0.5f) * 2.35f - 0.30f;
                    const float rotX = -(argonOrbY - 0.5f) * 2.35f + 0.34f;
                    const float cosY = std::cos (rotY), sinY = std::sin (rotY);
                    const float cosX = std::cos (rotX), sinX = std::sin (rotX);

                    auto project3D = [&] (float x0, float y0, float z0, float& sx, float& sy, float& sz)
                    {
                        const float x1 =  x0 * cosY + z0 * sinY;
                        const float z1 = -x0 * sinY + z0 * cosY;
                        const float y2 =  y0 * cosX - z1 * sinX;
                        const float z2 =  y0 * sinX + z1 * cosX;
                        sx = cx + x1 * ballR;
                        sy = cy + y2 * ballR;
                        sz = z2;
                    };

                    const auto meshCol = isStudioStyle ? Palette::yellow : Palette::ice;
                    for (int latIdx = -2; latIdx <= 2; ++latIdx)
                    {
                        const float lat = (float) latIdx * 0.46f;
                        const float rLat = std::cos (lat);
                        const float y0   = std::sin (lat);
                        const bool isEq  = (latIdx == 0);
                        juce::Path latPath;
                        bool penDown = false;
                        for (int step = 0; step <= 24; ++step)
                        {
                            const float lon = -juce::MathConstants<float>::pi + (float) step * juce::MathConstants<float>::twoPi / 24.0f;
                            float sx, sy, sz;
                            project3D (rLat * std::sin (lon), y0, rLat * std::cos (lon), sx, sy, sz);
                            if (sz > -0.08f)
                            {
                                if (! penDown) { latPath.startNewSubPath (sx, sy); penDown = true; }
                                else           { latPath.lineTo (sx, sy); }
                            }
                            else penDown = false;
                        }
                        g.setColour (isEq ? meshCol.withAlpha (0.62f) : meshCol.withAlpha (0.24f));
                        g.strokePath (latPath, juce::PathStrokeType (isEq ? 1.8f : 1.0f));
                    }

                    for (int lonIdx = -2; lonIdx <= 2; ++lonIdx)
                    {
                        const float lon = (float) lonIdx * 0.52f;
                        const float sinLon = std::sin (lon), cosLon = std::cos (lon);
                        const bool isPrime = (lonIdx == 0);
                        juce::Path lonPath;
                        bool penDown = false;
                        for (int step = 0; step <= 24; ++step)
                        {
                            const float lat = -juce::MathConstants<float>::halfPi + (float) step * juce::MathConstants<float>::pi / 24.0f;
                            const float rLat = std::cos (lat);
                            float sx, sy, sz;
                            project3D (rLat * sinLon, std::sin (lat), rLat * cosLon, sx, sy, sz);
                            if (sz > -0.08f)
                            {
                                if (! penDown) { lonPath.startNewSubPath (sx, sy); penDown = true; }
                                else           { lonPath.lineTo (sx, sy); }
                            }
                            else penDown = false;
                        }
                        g.setColour ((isPrime ? (knobInnerArtOn ? Palette::salmon : Palette::blue) : meshCol).withAlpha (isPrime ? (knobInnerArtOn ? 0.62f : 0.45f) : 0.20f));
                        g.strokePath (lonPath, juce::PathStrokeType (isPrime ? 1.5f : 0.9f));
                    }

                    // ★ 球体中心 (cx, cy) から操作極 (ox, oy) へ伸びる「コメット・テイル（彗星軌道・水流ストリーム）」
                    if (std::hypot (ox - cx, oy - cy) > 4.0f)
                    {
                        const float ctrlX = (cx + ox) * 0.5f - (oy - cy) * 0.22f;
                        const float ctrlY = (cy + oy) * 0.5f + (ox - cx) * 0.22f;
                        juce::Path cometArc;
                        cometArc.startNewSubPath (cx, cy);
                        cometArc.quadraticTo (ctrlX, ctrlY, ox, oy);
                        g.setColour (Palette::ice.withAlpha (knobInnerArtOn ? 0.35f : 0.24f));
                        g.strokePath (cometArc, juce::PathStrokeType (knobInnerArtOn ? 4.5f : 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                        g.setColour ((knobInnerArtOn ? Palette::yellow : Palette::blue).withAlpha (0.82f));
                        g.strokePath (cometArc, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                        for (int tn = 1; tn <= 5; ++tn)
                        {
                            const float tt = (float) tn / 6.0f;
                            const float omt = 1.0f - tt;
                            const float tx = omt * omt * cx + 2.0f * omt * tt * ctrlX + tt * tt * ox;
                            const float ty = omt * omt * cy + 2.0f * omt * tt * ctrlY + tt * tt * oy;
                            const float tr = 1.4f + tt * 2.2f;
                            g.setColour (juce::Colours::white.withAlpha (0.35f + tt * 0.55f));
                            g.fillEllipse (tx - tr, ty - tr, tr * 2.0f, tr * 2.0f);
                        }
                    }

                    // 球面上の操作極 (ox, oy) を囲む3Dエネルギー・レティクル＆浮遊玉ボケ衛星
                    const float inLv = juce::jlimit (0.0f, 1.0f, processor.getInputLevel() * 3.5f);
                    const float pulseR = 14.0f + (vAct + fAct + sAct + hAct + inLv) * 10.0f;
                    if (knobInnerArtOn && (themeMode == 0 || themeMode == 14))
                    {
                        // 3D空間内を浮遊して操作極に追従する4色のボケ光球サテライト
                        const float satVals[4] = { vVal, fVal, sVal, hVal };
                        const float satActs[4] = { vAct, fAct, sAct, hAct };
                        const juce::Colour satCols[4] = { Palette::salmon, Palette::yellow, Palette::ice, Palette::green };
                        const float baseAng[4] = { -2.40f, -0.85f, 0.65f, 2.25f };
                        for (int s = 0; s < 4; ++s)
                        {
                            const float rSat = 16.0f + satVals[s] * 0.16f + satActs[s] * 9.0f;
                            const float aSat = baseAng[s] + (argonOrbX - 0.5f) * 1.1f + (argonOrbY - 0.5f) * 0.9f;
                            const float sx = ox + std::cos (aSat) * rSat;
                            const float sy = oy + std::sin (aSat) * rSat;
                            const float br = 7.0f + satVals[s] * 0.05f + satActs[s] * 4.5f;
                            g.setGradientFill (juce::ColourGradient (satCols[s].withAlpha (0.52f), sx, sy,
                                                                     satCols[s].withAlpha (0.0f), sx + br, sy, true));
                            g.fillEllipse (sx - br, sy - br, br * 2.0f, br * 2.0f);
                            g.setColour (Palette::metalHi.withAlpha (0.65f));
                            g.fillEllipse (sx - 2.2f, sy - 2.2f, 4.4f, 4.4f);
                        }
                    }
                    const auto retCol = knobInnerArtOn ? Palette::yellow : Palette::blue;
                    const auto ringCol = knobInnerArtOn ? Palette::salmon : Palette::ice;
                    g.setGradientFill (juce::ColourGradient (retCol.withAlpha (knobInnerArtOn ? 0.58f : 0.34f), ox, oy,
                                                             retCol.withAlpha (0.0f),  ox + pulseR * 1.8f, oy, true));
                    g.fillEllipse (ox - pulseR * 1.8f, oy - pulseR * 1.8f, pulseR * 3.6f, pulseR * 3.6f);

                    g.setColour (ringCol.withAlpha (0.68f));
                    g.drawEllipse (ox - pulseR, oy - pulseR, pulseR * 2.0f, pulseR * 2.0f, 1.5f);
                    if (isNatureAura)
                    {
                        g.setColour (Palette::ice.withAlpha (0.35f));
                        g.drawEllipse (ox - pulseR * 1.45f, oy - pulseR * 1.45f, pulseR * 2.9f, pulseR * 2.9f, 1.1f);
                    }

                    // 球面上の3Dポインター・ホットスポット核
                    g.setGradientFill (juce::ColourGradient (retCol.brighter (0.30f), ox - 4.0f, oy - 4.0f,
                                                             retCol.darker (0.28f),   ox + 6.0f, oy + 7.0f, true));
                    g.fillEllipse (ox - 8.5f, oy - 8.5f, 17.0f, 17.0f);
                    g.setColour (Palette::ink);
                    g.drawEllipse (ox - 8.5f, oy - 8.5f, 17.0f, 17.0f, 1.6f);
                    if (isNatureAura)
                        drawSparkle4 (ox, oy, 8.5f, juce::Colours::white);
                    else
                    {
                        g.setColour (juce::Colours::white.withAlpha (0.90f));
                        g.fillEllipse (ox - 4.2f, oy - 4.2f, 3.6f, 2.8f);
                    }

                    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (! knobInnerArtOn ? 0.08f : (themeMode == 0 ? 0.16f : 0.28f)), cx - ballR * 0.25f, cy - ballR * 0.92f,
                                                             juce::Colours::transparentWhite, cx - ballR * 0.10f, cy - ballR * (! knobInnerArtOn ? 0.48f : (themeMode == 0 ? 0.42f : 0.05f)), false));
                    g.fillEllipse (cx - ballR * 0.74f, cy - ballR * 0.92f, ballR * 1.48f, ballR * (! knobInnerArtOn ? 0.44f : (themeMode == 0 ? 0.50f : 0.88f)));

                    g.setColour (juce::Colours::black.withAlpha (Palette::panel.getPerceivedBrightness() > 0.55f ? 0.12f : 0.36f));
                    g.drawEllipse (cx - ballR + 1.0f, cy - ballR + 1.0f, (ballR - 1.0f) * 2.0f, (ballR - 1.0f) * 2.0f, 2.4f);
                }

                g.setColour ((! knobInnerArtOn ? Palette::panelLn : rimAccent).withAlpha (0.82f));
                g.drawEllipse (cx - ballR, cy - ballR, ballR * 2.0f, ballR * 2.0f, 1.4f);

                // ★ ライブ・マスタリングプリズム HUD ステータス表示
                if (argonPadRect.getHeight() >= 170)
                {
                    const float densDb = processor.getMasteringDensityDb() + processor.getRearBusAuthorityDb();
                    const float crestDb = processor.getVocalCrestFactorDb();
                    const juce::String hudTxt = language->T ("倍音密度 +", "Density +")
                                              + juce::String (densDb, 1) + "dB  |  "
                                              + language->T ("芯圧 Crest ", "Crest ")
                                              + juce::String (crestDb, 1) + "dB";
                    const juce::Rectangle<int> hudRect (argonPadRect.getX() + 18,
                                                        (int) (cy + ballR - 23.0f),
                                                        argonPadRect.getWidth() - 36, 17);
                    const bool lightHud = (! knobInnerArtOn && Palette::panel.getPerceivedBrightness() > 0.55f) || (themeMode == 2);
                    const juce::Colour hudBg = ! knobInnerArtOn ? Palette::panel2 : (lightHud ? Palette::panel : juce::Colour (0xff040816));
                    g.setGradientFill (juce::ColourGradient (hudBg.withAlpha (lightHud ? 0.88f : 0.74f), (float) hudRect.getCentreX(), (float) hudRect.getCentreY(),
                                                             hudBg.withAlpha (0.0f),                     (float) hudRect.getRight(),   (float) hudRect.getCentreY(), true));
                    g.fillRoundedRectangle (hudRect.toFloat(), 8.5f);
                    g.setColour ((! knobInnerArtOn || lightHud) ? Palette::ink : Palette::metalHi);
                    fitText (g, hudTxt, hudRect.reduced (6, 0), juce::Justification::centred, 11.2f, true);
                }
            }
        }

        // 四隅・上下のHUD軸ラベル（v8.0.0: 左右ラベルを水平赤道 cy-10 に配置し、下部ステータス帯との文字被りを完全解消！）
        if (staticPass && (accessMode == 0 || accessMode == 2))
        {
            const bool compactPad = (argonPadRect.getWidth() < 240);
            const int eqY = juce::roundToInt (cy - 10.0f);
            g.setColour (Palette::ink.withAlpha (0.92f));
            fitText (g, compactPad ? language->T ("◀倍音", "<VELV") : language->T ("◀ ベルベット", "< VELVET"),
                     { argonPadRect.getX() + 5, eqY, compactPad ? 58 : 88, 20 },
                     juce::Justification::centredLeft, 13.5f, true);
            fitText (g, compactPad ? language->T ("空気▶", "SILK>") : language->T ("シルク空気 ▶", "SILK AIR >"),
                     { argonPadRect.getRight() - (compactPad ? 63 : 93), eqY, compactPad ? 58 : 88, 20 },
                     juce::Justification::centredRight, 13.5f, true);
            fitText (g, compactPad ? language->T ("▲ 声芯・近接", "^ FOCUS") : language->T ("▲ 声芯フォーカス・近接", "^ FOCUS & ASMR"),
                     argonPadRect.withHeight (20).withTrimmedLeft (8).withTrimmedRight (70).translated (0, 2),
                     juce::Justification::centred, 13.5f, true);
            fitText (g, language->T ("▼ 3D立体ステージハロー", "v 3D STAGE HALO"),
                     argonPadRect.withY (argonPadRect.getBottom() - 21).withHeight (20).reduced (10, 0),
                     juce::Justification::centred, 13.5f, true);
        }

        // ★ タブレット・タッチ操作対応：2Dオーブ右上の1タップ「↺ 0%」リセットピル
        if (! staticPass && ! argonResetRect.isEmpty())
        {
            const bool anyArgonOn = (vVal > 0.5f || fVal > 0.5f || sVal > 0.5f || hVal > 0.5f);
            const bool lightRst   = (! nightTheme()) && Palette::panel.getPerceivedBrightness() > 0.55f;
            const auto rf = argonResetRect.toFloat();
            g.setColour (anyArgonOn ? (lightRst ? Palette::panel.interpolatedWith (Palette::salmon, 0.28f) : Palette::salmon.withAlpha (0.34f))
                                    : (lightRst ? Palette::panel.brighter (0.04f) : Palette::bgTop.darker (0.35f).withAlpha (0.86f)));
            g.fillRoundedRectangle (rf, 6.0f);
            g.setColour (anyArgonOn ? Palette::salmon.withAlpha (0.95f) : (lightRst ? Palette::panelLn.darker (0.18f) : Palette::panelLn.withAlpha (0.72f)));
            g.drawRoundedRectangle (rf.reduced (0.5f), 6.0f, anyArgonOn ? 1.5f : 1.0f);
            g.setColour (anyArgonOn ? Palette::ink : (lightRst ? Palette::ink.withAlpha (0.88f) : Palette::inkSoft));
            fitText (g, language->T ("↺ 0%", "↺ 0%"), argonResetRect.reduced (3, 0), juce::Justification::centred, 13.5f, true);
        }
    }

    // ---- ★ Argon Velvet Engine 4本のフェーダー ----
    if (! staticPass && ! argonBarRects[0].isEmpty() && g.clipRegionIntersects (argonBarRects[0].getUnion (argonBarRects[3]).expanded (8)))
    {
        const float vals[4] = { vVal, fVal, sVal, hVal };
        const char* barJaFull[4]  = { "倍音 VELVET", "声芯 FOCUS", "空気 SILK", "立体 HALO" };
        const char* barJaShort[4] = { "倍音",        "声芯",       "空気",      "立体"      };
        const char* barEnFull[4]  = { "VELVET",      "FOCUS",      "SILK AIR",  "3D HALO"   };
        const char* barEnShort[4] = { "VELV",        "FOC",        "SILK",      "HALO"      };
        const juce::Colour barCols[4] = {
            knobInnerArtOn ? Palette::salmon : Palette::green,
            Palette::yellow,
            Palette::ice,
            Palette::blue
        };
        const bool kawaiiBars = knobInnerArtOn && (isLiverStyle || isYuruStyle);

        for (int b = 0; b < 4; ++b)
        {
            const auto r = argonBarRects[(size_t) b];
            if (r.isEmpty()) continue;
            const auto rf = r.toFloat();
            const bool compactBar = (r.getWidth() < 168);
            const float norm = juce::jlimit (0.0f, 1.0f, vals[b] * 0.01f);
            const float barRad = kawaiiBars ? rf.getHeight() * 0.5f : 6.0f;

            if (liteMode)
            {
                g.setColour (Palette::track);
                g.fillRoundedRectangle (rf, barRad);
                if (norm > 0.005f)
                {
                    g.setColour (barCols[b].withAlpha (0.55f));
                    g.fillRoundedRectangle (r.withWidth (juce::jmax (6, juce::roundToInt (r.getWidth() * norm))).toFloat(), barRad);
                }
            }
            else if (! knobInnerArtOn)
            {
                // ★ モダン・プロスタジオ・クリーン水平メーターバー（装飾アートOFF時：宝石球体やキャンディ反射のない端正なスタジオバー）
                const bool lightBar = Palette::panel.getPerceivedBrightness() > 0.52f;
                g.setColour (lightBar ? Palette::panel2 : Palette::panel2.withAlpha (0.85f));
                g.fillRoundedRectangle (rf, barRad);

                const float dotX = rf.getX() + 7.0f, dotY = rf.getCentreY();
                g.setColour (barCols[b]);
                g.fillEllipse (dotX - 2.4f, dotY - 2.4f, 4.8f, 4.8f);

                const float lblW = compactBar ? 42.0f : juce::jmin (90.0f, rf.getWidth() * 0.43f);
                const float pctW = compactBar ? 40.0f : 46.0f;
                const float trkX = rf.getX() + lblW + 3.0f;
                const float trkW = juce::jmax (18.0f, rf.getWidth() - lblW - pctW - 6.0f);
                const juce::Rectangle<float> trkRect (trkX, rf.getY() + 6.0f, trkW, juce::jmax (6.0f, rf.getHeight() - 12.0f));
                const float trkRad = trkRect.getHeight() * 0.5f;

                g.setColour (lightBar ? Palette::track.darker (0.10f) : Palette::track);
                g.fillRoundedRectangle (trkRect, trkRad);
                if (norm > 0.005f)
                {
                    const float fillW = juce::jmax (trkRad * 2.0f, trkW * norm);
                    g.setColour (barCols[b].withAlpha (lightBar ? 0.88f : 0.85f));
                    g.fillRoundedRectangle ({ trkX, trkRect.getY(), juce::jmin (trkW, fillW), trkRect.getHeight() }, trkRad);
                }
                const float thumbX = trkX + trkRad + norm * juce::jmax (0.0f, trkW - trkRad * 2.0f);
                g.setColour (lightBar ? juce::Colours::white : Palette::ink);
                g.fillEllipse (thumbX - 3.6f, trkRect.getCentreY() - 3.6f, 7.2f, 7.2f);
                g.setColour (barCols[b].darker (lightBar ? 0.15f : 0.0f));
                g.drawEllipse (thumbX - 3.6f, trkRect.getCentreY() - 3.6f, 7.2f, 7.2f, 1.3f);
            }
            else if (kawaiiBars)
            {
                // ♥🍰 V-Liver / Yuru-fuwa: クチュール・リップグロス／リキッドファンデーション・ガラスバイアル（貴金属キャップ付き）
                g.setGradientFill (juce::ColourGradient (
                    nightTheme() ? Palette::panel2.darker (0.18f) : Palette::panel.brighter (0.05f), rf.getX(), rf.getY(),
                    nightTheme() ? Palette::panel.darker (0.08f)  : Palette::panel2,                 rf.getX(), rf.getBottom(), false));
                g.fillRoundedRectangle (rf, barRad);

                const float goldCapW = 10.0f;
                const juce::Rectangle<float> goldCapR (rf.getX() + 1.0f, rf.getY() + 1.0f, goldCapW, rf.getHeight() - 2.0f);
                g.setGradientFill (juce::ColourGradient (Palette::metalHi,  goldCapR.getX(), goldCapR.getY(),
                                                         Palette::metalMid, goldCapR.getX(), goldCapR.getBottom(), false));
                g.fillRoundedRectangle (goldCapR, barRad - 1.0f);
                g.setColour (Palette::metalDark.withAlpha (0.65f));
                g.drawLine (goldCapR.getRight(), goldCapR.getY() + 1.5f, goldCapR.getRight(), goldCapR.getBottom() - 1.5f, 1.2f);

                const float tubeX = rf.getX() + goldCapW + 1.5f;
                const float tubeMaxW = juce::jmax (8.0f, rf.getRight() - tubeX - 3.0f);
                const int fillW = juce::roundToInt (tubeMaxW * norm);
                if (fillW > 2)
                {
                    const juce::Rectangle<float> fillRf (tubeX, rf.getY() + 2.2f, (float) fillW, rf.getHeight() - 4.4f);
                    g.setGradientFill (juce::ColourGradient (barCols[b].withAlpha (0.38f), fillRf.getX(), fillRf.getY(),
                                                             barCols[b].withAlpha (0.78f), fillRf.getRight(), fillRf.getY(), false));
                    g.fillRoundedRectangle (fillRf, (rf.getHeight() - 4.4f) * 0.45f);

                    juce::Path clipP;
                    clipP.addRoundedRectangle (fillRf, (rf.getHeight() - 4.4f) * 0.45f);
                    juce::Graphics::ScopedSaveState ss (g);
                    g.reduceClipRegion (clipP);
                    g.setColour (juce::Colours::white.withAlpha (nightTheme() ? 0.16f : 0.34f));
                    for (float sx = fillRf.getX() - 14.0f; sx < fillRf.getRight() + 8.0f; sx += 16.0f)
                        g.drawLine (sx, fillRf.getBottom(), sx + 9.0f, fillRf.getY(), 2.4f);
                }

                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (nightTheme() ? 0.24f : 0.78f),
                                                         tubeX + 4.0f, rf.getY() + 1.8f,
                                                         juce::Colours::transparentWhite,
                                                         tubeX + 4.0f, rf.getY() + rf.getHeight() * 0.48f, false));
                g.fillRoundedRectangle (tubeX + 2.0f, rf.getY() + 1.8f, tubeMaxW - 6.0f, rf.getHeight() * 0.36f, 3.0f);

                const float cxCap = tubeX + 6.0f + norm * (tubeMaxW - 12.0f);
                const float cyCap = rf.getCentreY();
                if (isLiverStyle)
                {
                    drawHeartShape (cxCap, cyCap + 0.8f, 8.2f, Palette::metalHi);
                    drawHeartShape (cxCap, cyCap + 0.4f, 6.5f, barCols[b]);
                    g.setColour (juce::Colours::white.withAlpha (0.92f));
                    g.fillEllipse (cxCap - 2.6f, cyCap - 2.6f, 2.2f, 1.8f);
                }
                else
                {
                    g.setColour (Palette::ink.withAlpha (0.72f));
                    g.fillEllipse (cxCap - 7.0f, cyCap - 7.0f, 14.0f, 14.0f);
                    g.setColour (juce::Colour (0xfffff8f0));
                    g.fillEllipse (cxCap - 6.0f, cyCap - 6.0f, 12.0f, 12.0f);
                    g.setColour (barCols[b]);
                    g.fillEllipse (cxCap - 4.5f, cyCap - 4.5f, 9.0f, 9.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.88f));
                    g.fillEllipse (cxCap - 2.0f, cyCap - 2.3f, 2.8f, 2.2f);
                }
            }
            else
            {
                // ★ 発光リキッドライト・ガラスチューブ＆3Dボケジュエル・タッチフェーダー
                g.setGradientFill (juce::ColourGradient (
                    pastelTheme() ? Palette::panel2.darker (0.05f) : Palette::panel2.brighter (0.08f).withAlpha (0.62f), rf.getX(), rf.getY(),
                    pastelTheme() ? Palette::panel.darker (0.08f)  : Palette::bgTop.darker (0.28f).withAlpha (0.74f),    rf.getX(), rf.getBottom(), false));
                g.fillRoundedRectangle (rf, 7.5f);

                // 左端のジュエルインジケータードット
                const float dotX = rf.getX() + 7.5f, dotY = rf.getCentreY();
                g.setColour (barCols[b].withAlpha (0.38f));
                g.fillEllipse (dotX - 3.6f, dotY - 3.6f, 7.2f, 7.2f);
                g.setColour (barCols[b].brighter (0.25f));
                g.fillEllipse (dotX - 2.0f, dotY - 2.0f, 4.0f, 4.0f);

                const float lblW = juce::jmin (92.0f, rf.getWidth() * 0.44f);
                const float pctW = 46.0f;
                const float trkX = rf.getX() + lblW + 4.0f;
                const float trkW = juce::jmax (24.0f, rf.getWidth() - lblW - pctW - 8.0f);
                const juce::Rectangle<float> trkRect (trkX, rf.getY() + 4.2f, trkW, rf.getHeight() - 8.4f);
                const float trkRad = trkRect.getHeight() * 0.48f;

                // 待機中(0%)でも美しい光学ガラスの奥行きと10分割マイクロ目盛りが見えるトラック
                g.setGradientFill (juce::ColourGradient (Palette::bgTop.darker (0.45f).withAlpha (0.75f), trkRect.getX(), trkRect.getY(),
                                                         barCols[b].withAlpha (0.22f), trkRect.getRight(), trkRect.getY(), false));
                g.fillRoundedRectangle (trkRect, trkRad);
                g.setColour (barCols[b].withAlpha (0.35f));
                g.drawRoundedRectangle (trkRect, trkRad, 0.9f);
                for (int dt = 1; dt < 8; ++dt)
                {
                    const float dx = trkX + trkW * ((float) dt / 8.0f);
                    g.setColour (Palette::metalHi.withAlpha (0.25f));
                    g.fillEllipse (dx - 1.0f, trkRect.getCentreY() - 1.0f, 2.0f, 2.0f);
                }

                if (norm > 0.005f)
                {
                    const float fillW = juce::jmax (6.0f, trkW * norm);
                    const juce::Rectangle<float> fillRect (trkX, trkRect.getY(), fillW, trkRect.getHeight());
                    g.setGradientFill (juce::ColourGradient (barCols[b].withAlpha (0.68f), fillRect.getX(), fillRect.getY(),
                                                             barCols[b].interpolatedWith (Palette::metalHi, 0.38f).withAlpha (0.96f), fillRect.getRight(), fillRect.getY(), false));
                    g.fillRoundedRectangle (fillRect, trkRad);
                }

                // 3Dボケジュエル・スライダーサム（つまみ）
                const float thumbX = trkX + 5.0f + norm * juce::jmax (2.0f, trkW - 10.0f);
                const float thumbY = trkRect.getCentreY();
                const float thumbR = juce::jmin (6.8f, rf.getHeight() * 0.36f);
                g.setColour (barCols[b].withAlpha (0.45f));
                g.fillEllipse (thumbX - thumbR * 1.45f, thumbY - thumbR * 1.45f, thumbR * 2.9f, thumbR * 2.9f);
                g.setGradientFill (juce::ColourGradient (Palette::metalHi, thumbX - thumbR, thumbY - thumbR,
                                                         barCols[b].darker (0.15f), thumbX + thumbR, thumbY + thumbR, false));
                g.fillEllipse (thumbX - thumbR, thumbY - thumbR, thumbR * 2.0f, thumbR * 2.0f);
                g.setColour (juce::Colours::white.withAlpha (0.95f));
                g.fillEllipse (thumbX - thumbR * 0.45f, thumbY - thumbR * 0.45f, thumbR * 0.9f, thumbR * 0.9f);
            }

            if (! knobInnerArtOn)
            {
                const bool lightBar = Palette::panel.getPerceivedBrightness() > 0.52f;
                g.setColour (lightBar ? Palette::panelLn.darker (0.08f) : Palette::panelLn);
                g.drawRoundedRectangle (rf.reduced (0.5f), barRad, 1.0f);
            }
            else if (themeMode != 0)
            {
                g.setColour (kawaiiBars ? Palette::metalMid : (oceanStarTheme() ? Palette::metalMid.interpolatedWith (barCols[b], 0.45f).withAlpha (0.82f) : barCols[b].withAlpha (0.88f)));
                g.drawRoundedRectangle (rf.reduced (0.5f), barRad, 1.3f);
            }
            else
            {
                g.setColour (barCols[b].withAlpha (0.26f));
                g.drawRoundedRectangle (rf.reduced (0.5f), barRad, 0.85f);
            }
            g.setColour (Palette::ink);
            const int lblRectW = kawaiiBars ? (r.getWidth() - 52)
                               : compactBar ? 44
                                            : juce::roundToInt (juce::jmin (92.0f, rf.getWidth() * 0.44f));
            const char* barTxt = language->english
                               ? (compactBar ? barEnShort[b] : barEnFull[b])
                               : (compactBar ? barJaShort[b] : barJaFull[b]);
            fitText (g, juce::String::fromUTF8 (barTxt),
                     r.withWidth (lblRectW).withTrimmedLeft (kawaiiBars ? 12 : 13).reduced (1, 1),
                     juce::Justification::centredLeft, 13.0f, true);
            const int pctBoxW = compactBar ? 40 : 46;
            fitText (g, juce::String (juce::roundToInt (vals[b])) + "%",
                     r.withTrimmedLeft (r.getWidth() - pctBoxW).reduced (4, 1),
                     juce::Justification::centredRight, compactBar ? 12.8f : 13.5f, true);
        }
    }

    // ---- Argon Voice DNA 4つのワンタッチ・ターゲットピル ----
    if (! staticPass && ! argonTargetRects[0].isEmpty()
        && g.clipRegionIntersects (argonTargetRects[0].getUnion (argonTargetRects[3]).expanded (8)))
    {
        const bool compactPill = (argonTargetRects[0].getWidth() < 96);
        const char* tJaFull[4]  = {
            knobInnerArtOn ? "★ VELVET 歌枠"  : "01 VELVET 歌枠",
            knobInnerArtOn ? "♥ ASMR 囁き"    : "02 WHISPER 囁き",
            knobInnerArtOn ? "✦ CRYSTAL 抜け" : "03 CRYSTAL 抜け",
            knobInnerArtOn ? "◆ HALO 立体"    : "04 HALO 立体"
        };
        const char* tJaShort[4] = {
            knobInnerArtOn ? "★ 歌枠"   : "01 歌枠",
            knobInnerArtOn ? "♥ ASMR"   : "02 囁き",
            knobInnerArtOn ? "✦ 透明抜け" : "03 抜け",
            knobInnerArtOn ? "◆ 3D立体" : "04 立体"
        };
        const char* tEn[4]      = {
            knobInnerArtOn ? "VELVET"  : "01 VELVET",
            knobInnerArtOn ? "ASMR"    : "02 WHISPER",
            knobInnerArtOn ? "CRYSTAL" : "03 CRYSTAL",
            knobInnerArtOn ? "3D HALO" : "04 HALO"
        };
        const juce::Colour tCols[4] = {
            knobInnerArtOn ? Palette::salmon : Palette::green,
            Palette::yellow,
            Palette::ice,
            Palette::blue
        };
        const bool kawaiiPills = (isLiverStyle || isYuruStyle);
        const bool lightPills  = (! nightTheme()) && (kawaiiPills || Palette::panel.getPerceivedBrightness() > 0.55f);
        for (int t = 0; t < 4; ++t)
        {
            const auto r = argonTargetRects[(size_t) t];
            const auto rf = r.toFloat();
            const float tRad = kawaiiPills ? rf.getHeight() * 0.5f : (knobInnerArtOn ? 8.5f : 7.0f);
            const bool active = (argonActiveTarget == t);
            if (! knobInnerArtOn)
            {
                const auto fillCol = lightPills
                    ? (active ? tCols[t].withAlpha (0.20f) : Palette::panel2.brighter (0.02f))
                    : (active ? tCols[t].withAlpha (0.24f) : Palette::panel2.withAlpha (0.90f));
                g.setColour (fillCol);
                g.fillRoundedRectangle (rf, tRad);
                g.setColour (tCols[t].withAlpha (active ? 0.94f : 0.28f));
                g.fillRoundedRectangle (rf.getX() + 10.0f, rf.getBottom() - 2.8f, rf.getWidth() - 20.0f, active ? 2.2f : 1.4f, 0.9f);
                g.setColour (active ? tCols[t] : (lightPills ? Palette::panelLn.darker (0.14f) : Palette::panelLn));
                g.drawRoundedRectangle (rf.reduced (0.5f), tRad, active ? 1.6f : 1.0f);
                g.setColour (active ? Palette::ink : (lightPills ? Palette::ink.withAlpha (0.88f) : Palette::inkSoft.interpolatedWith (Palette::ink, 0.65f)));
                const char* jaTxt = compactPill ? tJaShort[t] : tJaFull[t];
                fitText (g, juce::String::fromUTF8 (language->english ? tEn[t] : jaTxt),
                         r.reduced (4, 0), juce::Justification::centred, 14.0f, active || lightPills);
                continue;
            }
            if (! liteMode)
            {
                g.setColour (lightPills ? tCols[t].withAlpha (active ? 0.28f : 0.14f)
                                        : juce::Colours::black.withAlpha (active ? 0.32f : 0.18f));
                g.fillRoundedRectangle (rf.translated (0.0f, 2.0f), tRad);
            }
            if (lightPills)
            {
                // クチュール・エナメル＆ボタニカル明色・クッションピル
                g.setGradientFill (juce::ColourGradient (
                    active ? tCols[t].brighter (0.55f)  : Palette::panel.brighter (0.05f), rf.getX(), rf.getY(),
                    active ? tCols[t].withAlpha (0.42f) : Palette::panel2.darker (0.03f),  rf.getX(), rf.getBottom(), false));
                g.fillRoundedRectangle (rf, tRad);
                g.setColour (juce::Colours::white.withAlpha (0.68f));
                g.fillRoundedRectangle (rf.getX() + 4.0f, rf.getY() + 1.5f, rf.getWidth() - 8.0f, rf.getHeight() * 0.40f, tRad * 0.45f);
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (
                    active ? tCols[t].withAlpha (0.46f) : Palette::panel2.brighter (0.14f).withAlpha (0.66f), rf.getX(), rf.getY(),
                    active ? tCols[t].darker (0.15f).withAlpha (0.32f) : Palette::bgTop.darker (0.12f).withAlpha (0.76f), rf.getX(), rf.getBottom(), false));
                g.fillRoundedRectangle (rf, tRad);
                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (active ? 0.24f : 0.14f), rf.getX(), rf.getY() + 1.0f,
                                                         juce::Colours::transparentWhite, rf.getX(), rf.getY() + rf.getHeight() * 0.45f, false));
                g.fillRoundedRectangle (rf.reduced (2.0f, 1.0f).withHeight (rf.getHeight() * 0.42f), tRad * 0.8f);
            }
            if (! liteMode)
            {
                g.setColour (tCols[t].withAlpha (active ? 0.96f : 0.65f));
                g.fillRoundedRectangle (rf.getX() + 10.0f, rf.getBottom() - 3.2f, rf.getWidth() - 20.0f, 2.2f, 1.1f);
            }
            g.setColour (active ? tCols[t] : (kawaiiPills ? Palette::metalMid : Palette::metalMid.interpolatedWith (tCols[t], 0.45f).withAlpha (0.68f)));
            g.drawRoundedRectangle (rf.reduced (0.5f), tRad, active ? 1.8f : 1.2f);
            g.setColour (active ? Palette::ink : Palette::ink.withAlpha (0.90f));
            const char* jaTxt = compactPill ? tJaShort[t] : tJaFull[t];
            fitText (g, juce::String::fromUTF8 (language->english ? tEn[t] : jaTxt),
                     r.reduced (4, 0), juce::Justification::centred, 14.0f, true);
        }
    }

    if (staticPass)
    {
        card (overviewOutput, (knobInnerArtOn && themeMode == 0) ? Palette::yellow.interpolatedWith (Palette::salmon, 0.42f)
                            : ! knobInnerArtOn ? Palette::ice
                            : Palette::green);
        g.setColour (Palette::ink);
        const bool compactOut = (overviewOutput.getWidth() < 340);
        const int titleW = (overviewOutput.getWidth() >= 400 && ! ioInMonoRect.isEmpty())
                         ? (ioInMonoRect.getX() - overviewOutput.getX() - 28)
                         : (isClassicV4 ? 120 : (compactOut ? 60 : 124));
        fitText (g, isClassicV4 ? language->T ("入出力", "I/O") : (compactOut ? language->T ("計器", "I/O") : language->T ("計器・入出力", "TELEMETRY & I/O")),
                 juce::Rectangle<int> (overviewOutput.getX() + 24, overviewOutput.getY() + 8, juce::jmax (44, titleW), 28),
                 juce::Justification::centredLeft, isClassicV4 ? 18.0f : 15.5f, true);
    }

    // ---- 計器＆入出力カード内の「🎤入力: モノラル/ステレオ」「🔊出力: モノラル/ステレオ」直結ピル描画 ----
    if (! staticPass && g.clipRegionIntersects (overviewOutput.expanded (8)))
    {
        auto drawIoPill = [&] (juce::Rectangle<int> r, bool active, juce::Colour col, const juce::String& label)
        {
            if (r.isEmpty()) return;
            const auto rf = r.toFloat();
            const float rad = rf.getHeight() * 0.46f;
            if (knobInnerArtOn && themeMode == 0 && accessMode == 0 && ! liteMode)
            {
                const juce::Colour mCol = col.interpolatedWith (Palette::yellow, 0.48f);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff091530).withAlpha (0.94f), rf.getX(), rf.getY(),
                                                         juce::Colour (0xff040918).withAlpha (0.97f), rf.getX(), rf.getBottom(), false));
                g.fillRoundedRectangle (rf, rad);
                if (active)
                {
                    g.setGradientFill (juce::ColourGradient (mCol.withAlpha (0.28f), rf.getCentreX(), rf.getBottom(),
                                                             mCol.withAlpha (0.0f),  rf.getCentreX(), rf.getY() + rf.getHeight() * 0.40f, false));
                    g.fillRoundedRectangle (rf, rad);
                }
                g.setColour (active ? mCol.interpolatedWith (Palette::metalHi, 0.42f).withAlpha (0.92f)
                                    : Palette::metalMid.interpolatedWith (Palette::panelLn, 0.45f).withAlpha (0.58f));
                g.drawRoundedRectangle (rf.reduced (0.5f), rad, active ? 1.45f : 1.0f);
                g.setColour (active ? Palette::ink : Palette::inkSoft);
                fitText (g, label, r.reduced (4, 0), juce::Justification::centred, 12.5f, active);
                return;
            }
            const bool lightIo = (! nightTheme()) && (pastelTheme() || Palette::panel.getPerceivedBrightness() > 0.55f);
            g.setColour (active ? (lightIo ? col : col.withAlpha (0.36f))
                                : (lightIo ? Palette::panel.brighter (0.04f) : Palette::panel2.withAlpha (0.92f)));
            g.fillRoundedRectangle (rf, rad);
            g.setColour (active ? (lightIo ? col.darker (0.28f) : col)
                                : (lightIo ? Palette::panelLn.darker (0.16f) : Palette::panelLn));
            g.drawRoundedRectangle (rf.reduced (0.5f), rad, active ? 1.6f : 1.1f);
            g.setColour (active ? (lightIo ? Palette::readableOn (col) : Palette::ink)
                                : (lightIo ? Palette::ink : Palette::inkSoft));
            fitText (g, label, r.reduced (4, 0), juce::Justification::centred, 12.5f, active || lightIo);
        };
        const int rMode = juce::jlimit (0, 4, processor.getInputRouteMode());
        const bool inMonoActive = (rMode != 4);
        const bool outMonoActive = processor.getOutputMonoMode();
        const bool shortIo = (ioInMonoRect.getWidth() < 90);
        const char* inJaFull[5]  = { "入力:自動モノ", "入力:IN1モノ", "入力:IN2モノ", "入力:1+2モノ", "入力:ステレオ" };
        const char* inJaShort[5] = { "入:自動",       "入:IN1",       "入:IN2",       "入:1+2",       "入:2ch"        };
        const char* inEn[5]      = { "IN:AUTO-M",     "IN:1-MONO",    "IN:2-MONO",    "IN:1+2-M",     "IN:STEREO"     };
        const juce::String inTxt = juce::String::fromUTF8 (language->english ? inEn[rMode] : (shortIo ? inJaShort[rMode] : inJaFull[rMode]));
        const juce::String outTxt = outMonoActive
            ? (shortIo ? language->T ("出:モノ", "OUT:M") : language->T ("出力:モノラル", "OUT:MONO"))
            : (shortIo ? language->T ("出:2ch",  "OUT:2ch") : language->T ("出力:ステレオ", "OUT:STEREO"));
        drawIoPill (ioInMonoRect,  inMonoActive,  Palette::green, inTxt);
        drawIoPill (ioOutMonoRect, outMonoActive, Palette::blue,  outTxt);

        if (! ioExprRect.isEmpty())
        {
            const int exprMode = processor.getVocalExprMode();
            const bool exprActive = (exprMode != 0);
            const auto exprCol = (exprMode == 1) ? Palette::salmon : ((exprMode == 2) ? Palette::blue : Palette::green);
            const bool compactExpr = (ioExprRect.getWidth() < 168);
            const juce::String exprTxt = (exprMode == 1)
                ? (compactExpr ? language->T ("声量:10割", "Dyn:100%")
                               : language->T ("声量幅:10割ダイレクト", "Dyn:Full 100%"))
                : (exprMode == 2)
                    ? (compactExpr ? language->T ("一定キープ", "Dyn:Steady")
                                   : language->T ("声量幅:一定キープ", "Dyn:Steady"))
                    : (compactExpr ? language->T ("声量:標準", "Dyn:Auto")
                                   : language->T ("声量幅:標準バランス", "Dyn:Balanced"));
            drawIoPill (ioExprRect, exprActive, exprCol, exprTxt);
        }
        if (! ioMonMuteRect.isEmpty())
        {
            const bool mm = processor.getMonitorMute();
            const bool compactMon = (ioMonMuteRect.getWidth() < 86);
            const juce::String monTxt = mm
                ? (compactMon ? language->T ("返し消", "Mute") : language->T ("返しミュート", "Self-Mute"))
                : (compactMon ? language->T ("返しON", "Mon:ON") : language->T ("返し音:ON", "Monitor:ON"));
            drawIoPill (ioMonMuteRect, mm, Palette::salmon, monTxt);
        }
    }

    // ---- 5ch リアルタイム計器盤（Kawaii時はパステル・ペンライト粒＆ハートピーク、通常時はスタジオLEDバーグラフ） ----
    if (! staticPass && g.clipRegionIntersects (overviewOutput.expanded (8)))
    {
        const float inDb  = juce::Decibels::gainToDecibels (processor.getInputLevel(),  -60.0f);
        const float outDb = juce::Decibels::gainToDecibels (processor.getOutputLevel(), -60.0f);
        const float grDb  = juce::jlimit (0.0f, 24.0f, processor.getGainReductionDb());
        const float vPct  = processor.apvts.getRawParameterValue ("argon_velvet")->load();
        const float fPct  = processor.apvts.getRawParameterValue ("argon_focus")->load();
        const float hPct  = processor.apvts.getRawParameterValue ("argon_halo")->load();

        // メーター描画領域: Studio Rack(mode 2) と Classic(mode 3) は上部全幅、Argon(0) と Liver(1) は左半分
        const int meterW = (overviewLayoutMode == 0 || overviewLayoutMode == 1)
                         ? (overviewOutput.getWidth() - 236)
                         : (overviewOutput.getWidth() - 24);
        const int numRows = isClassicV4 ? 2 : ((overviewLayoutMode == 3) ? 3 : 5);
        const bool compactOutH = (overviewLayoutMode == 0 && overviewOutput.getHeight() <= 212);
        const int rowStep = isClassicV4 ? 22
                          : (overviewLayoutMode == 3) ? 16
                          : compactOutH ? 24
                          : (overviewLayoutMode == 0) ? 26
                          : 30;
        const int rowStartY = isClassicV4 ? 42
                            : (overviewLayoutMode == 3) ? 38
                            : compactOutH ? 43
                            : 45;
        const bool kawaiiMeters = (isLiverStyle || isYuruStyle);

        struct MeterRow { juce::String name; float norm; juce::String valTxt; juce::Colour col; bool levelZone; };
        const float fhPct = juce::jmax (fPct, hPct);
        const MeterRow rows[5] = {
            { language->T ("入力", "IN"),
              juce::jlimit (0.0f, 1.0f, (inDb + 60.0f) / 60.0f),
              inDb <= -59.5f ? "-inf" : (juce::String (juce::roundToInt (inDb)) + "dB"),
              inDb > -1.0f ? Palette::salmon : Palette::green, true },
            { language->T ("出力", "OUT"),
              juce::jlimit (0.0f, 1.0f, (outDb + 60.0f) / 60.0f),
              outDb <= -59.5f ? "-inf" : (juce::String (juce::roundToInt (outDb)) + "dB"),
              outDb > -1.0f ? Palette::salmon : (outDb >= -20.0f ? Palette::green : Palette::ice), true },
            { language->T ("圧縮", "COMP"),
              juce::jlimit (0.0f, 1.0f, grDb / 18.0f),
              "-" + juce::String (grDb, 1) + "dB",
              Palette::yellow, false },
            { language->T ("倍音", "VELV"),
              juce::jlimit (0.0f, 1.0f, vPct * 0.01f),
              juce::String (juce::roundToInt (vPct)) + "%",
              knobInnerArtOn ? Palette::salmon : Palette::green, false },
            { language->T ("声芯", "FOC"),
              juce::jlimit (0.0f, 1.0f, fhPct * 0.01f),
              juce::String (juce::roundToInt (fhPct)) + "%",
              Palette::blue, false }
        };
        for (int i = 0; i < numRows; ++i)
        {
            const int ry = overviewOutput.getY() + rowStartY + i * rowStep;
            auto labR = juce::Rectangle<int> (overviewOutput.getX() + 14, ry, 44, 18);
            auto valR = juce::Rectangle<int> (overviewOutput.getX() + 14 + meterW - 52, ry, 52, 18);
            const int barH = (overviewLayoutMode == 3) ? 8 : 11;
            auto barR = juce::Rectangle<int> (labR.getRight() + 4, ry + (18 - barH) / 2,
                                              juce::jmax (16, valR.getX() - labR.getRight() - 8), barH);
            g.setColour (Palette::ink);
            fitText (g, rows[i].name, labR, juce::Justification::centredLeft, 14.0f, true);

            if (liteMode || barR.getWidth() < 28)
            {
                g.setColour (Palette::track);
                g.fillRoundedRectangle (barR.toFloat(), 4.0f);
                if (rows[i].norm > 0.005f)
                {
                    g.setColour (rows[i].col);
                    g.fillRoundedRectangle (barR.withWidth (juce::jmax (4, juce::roundToInt (barR.getWidth() * rows[i].norm))).toFloat(), 4.0f);
                }
            }
            else if (kawaiiMeters)
            {
                // ♥🍰 パール＆ローズジュエル・インジケーターバー
                const auto brf = barR.toFloat();
                g.setColour (Palette::track.withAlpha (0.85f));
                g.fillRoundedRectangle (brf, brf.getHeight() * 0.5f);
                g.setColour (Palette::panelLn.withAlpha (0.85f));
                g.drawRoundedRectangle (brf.reduced (0.5f), brf.getHeight() * 0.5f, 1.0f);

                const int numSegs = (barR.getWidth() < 64) ? 8 : 14;
                const float padX = 2.5f;
                const float segStep = (brf.getWidth() - padX * 2.0f) / (float) numSegs;
                const float segW = juce::jmax (2.2f, segStep - 1.6f);
                const float segH = brf.getHeight() - 3.2f;
                for (int s = 0; s < numSegs; ++s)
                {
                    const float sNorm = (float) (s + 1) / (float) numSegs;
                    const bool lit = (rows[i].norm >= sNorm - (0.5f / (float) numSegs));
                    juce::Colour segCol = rows[i].col;
                    if (rows[i].levelZone)
                    {
                        segCol = (sNorm > 0.88f) ? Palette::salmon
                               : (sNorm > 0.70f) ? Palette::yellow
                               : Palette::green;
                    }
                    const float sx = brf.getX() + padX + (float) s * segStep;
                    const float sy = brf.getY() + 1.6f;
                    g.setColour (lit ? segCol : segCol.withAlpha (0.22f));
                    g.fillRoundedRectangle (sx, sy, segW, segH, segH * 0.5f);
                    if (lit)
                    {
                        g.setColour (juce::Colours::white.withAlpha (0.80f));
                        g.fillEllipse (sx + segW * 0.25f, sy + 1.0f, segW * 0.45f, 2.0f);
                    }
                }
            }
            else
            {
                // すっきり見やすい連続レベルメーターバー
                const auto brf = barR.toFloat();
                g.setColour (pastelTheme() ? Palette::track.darker (0.08f)
                                           : (knobInnerArtOn ? Palette::bgTop.darker (0.30f).withAlpha (0.85f) : Palette::track));
                g.fillRoundedRectangle (brf, 4.0f);
                g.setColour (Palette::panelLn.withAlpha (knobInnerArtOn ? 0.55f : 0.65f));
                g.drawRoundedRectangle (brf.reduced (0.5f), 4.0f, 1.0f);

                if (rows[i].norm > 0.008f)
                {
                    const float fillW = juce::jmax (4.0f, (brf.getWidth() - 2.0f) * rows[i].norm);
                    const juce::Rectangle<float> fillR (brf.getX() + 1.0f, brf.getY() + 1.2f, fillW, brf.getHeight() - 2.4f);
                    if (knobInnerArtOn && themeMode == 0 && accessMode == 0)
                    {
                        const juce::Colour c0 = rows[i].levelZone ? Palette::ice : rows[i].col.darker (0.15f);
                        const juce::Colour c1 = rows[i].levelZone ? Palette::yellow : rows[i].col.interpolatedWith (Palette::metalHi, 0.42f);
                        juce::ColourGradient mg (c0.withAlpha (0.86f), fillR.getX(), fillR.getCentreY(),
                                                 c1.withAlpha (0.96f), fillR.getRight(), fillR.getCentreY(), false);
                        if (rows[i].levelZone)
                            mg.addColour (0.55, Palette::green.interpolatedWith (Palette::yellow, 0.45f).withAlpha (0.92f));
                        g.setGradientFill (mg);
                        g.fillRoundedRectangle (fillR, 3.2f);
                        g.setColour (Palette::metalHi.withAlpha (0.92f));
                        g.fillEllipse (fillR.getRight() - 3.6f, fillR.getCentreY() - 1.8f, 3.6f, 3.6f);
                    }
                    else
                    {
                        g.setColour (rows[i].col.withAlpha (0.90f));
                        g.fillRoundedRectangle (fillR, 3.2f);
                    }
                }
            }
            g.setColour (Palette::inkSoft);
            fitText (g, rows[i].valTxt, valR, juce::Justification::centredRight, 14.0f, false);
        }

        // ★ 初心者にも一目で分かる「音量ゾーン目安バー（小さい ／ 適正◎ ／ 大きめ）」描画
        if (! isClassicV4 && overviewLayoutMode != 3 && ! ioExprRect.isEmpty())
        {
            const int lastRowBot = overviewOutput.getY() + rowStartY + (numRows - 1) * rowStep + 18;
            const int availH = ioExprRect.getY() - lastRowBot;
            if (availH >= 15)
            {
                const int zy = lastRowBot + 2;
                const int zh = juce::jmin (overviewLayoutMode == 1 ? 46 : 16, availH - 4);
                const juce::Rectangle<int> zr (overviewOutput.getX() + 14, zy, meterW, zh);
                const int wQuiet = zr.getWidth() * 34 / 100;
                const int wGood  = zr.getWidth() * 44 / 100;
                const int wLoud  = zr.getWidth() - wQuiet - wGood;
                const int bandH  = (zh >= 36) ? 16 : zh;
                const juce::Rectangle<float> rQ ((float) zr.getX(),                (float) zr.getY(), (float) wQuiet - 1.5f, (float) bandH);
                const juce::Rectangle<float> rG ((float) (zr.getX() + wQuiet),     (float) zr.getY(), (float) wGood  - 1.5f, (float) bandH);
                const juce::Rectangle<float> rL ((float) (zr.getX() + wQuiet + wGood), (float) zr.getY(), (float) wLoud,     (float) bandH);
                const bool inGood = (outDb >= -26.0f && outDb <= -2.0f);
                const bool inLoud = (outDb > -2.0f);
                const bool inLow  = (outDb > -56.0f && outDb < -26.0f);

                g.setColour (Palette::ice.withAlpha (inLow ? 0.30f : 0.14f));
                g.fillRoundedRectangle (rQ, 3.5f);
                g.setColour (Palette::green.withAlpha (inGood ? 0.36f : 0.18f));
                g.fillRoundedRectangle (rG, 3.5f);
                g.setColour (Palette::salmon.withAlpha (inLoud ? 0.36f : 0.16f));
                g.fillRoundedRectangle (rL, 3.5f);

                g.setColour (inLow ? Palette::ink : Palette::inkSoft);
                fitText (g, language->T ("小さい", "Quiet"), rQ.toNearestInt().reduced (2, 0), juce::Justification::centred, 11.0f, inLow);
                g.setColour (inGood ? Palette::ink : Palette::accentOn (Palette::green, Palette::panel));
                fitText (g, language->T ("◎適正ゾーン", "◎Good Zone"), rG.toNearestInt().reduced (2, 0), juce::Justification::centred, 11.5f, true);
                g.setColour (inLoud ? Palette::salmon : Palette::inkSoft);
                fitText (g, language->T ("注意", "Loud"), rL.toNearestInt().reduced (2, 0), juce::Justification::centred, 11.0f, inLoud);

                if (zh >= 36)
                {
                    const juce::String statusGuide = (outDb <= -56.0f)
                        ? language->T ("声を出すと音量ゾーンを判定します", "Sing to check level zone")
                        : inLoud
                            ? language->T ("やや大きめ：最終音量%を下げます", "Hot: lower Volume %")
                            : inGood
                                ? language->T ("◎ 適正な出力レベルです", "◎ Optimal vocal level")
                                : language->T ("やや小さめ：最終音量%を上げます", "Quiet: raise Volume %");
                    g.setColour (inLoud ? Palette::salmon : (inGood ? Palette::accentOn (Palette::green, Palette::panel) : Palette::inkSoft));
                    fitText (g, statusGuide, zr.withTrimmedTop (18), juce::Justification::centredLeft, 12.0f, inGood || inLoud);
                }
            }
        }
    }

    // ---- ★ ユニバーサル・アクセシビリティ専用：中段「視覚サポート案内 ＆ ワンタッチ4モード切替デッキ」 ----
    if (! staticPass && accessMode > 0 && overviewLayoutMode == 0)
    {
        const auto leftVista  = juce::Rectangle<float> ((float) tuner.getX(),          (float) (tuner.getBottom() + 5),
                                                        (float) tuner.getWidth(),      (float) (overviewCards[0].getY() - tuner.getBottom() - 10));
        const auto rightVista = juce::Rectangle<float> ((float) overviewOutput.getX(), (float) (overviewOutput.getBottom() + 5),
                                                        (float) overviewOutput.getWidth(), (float) (overviewCards[2].getY() - overviewOutput.getBottom() - 10));

        const float dnPct   = processor.apvts.getRawParameterValue ("denoise")->load();
        const float mudDb   = processor.apvts.getRawParameterValue ("mud")->load();
        const float compPct = processor.apvts.getRawParameterValue ("comp2")->load();
        const float revPct  = processor.apvts.getRawParameterValue ("revmix")->load();

        // 1. 左デッキ：スタイル別の視覚ガイド（◉くっきり大文字＝形状記号＆特大文字凡例 / ★かんたん3ステップ＝順路チャート / ●マット・具体表記＝フラット数値一覧）
        if (leftVista.getHeight() >= 48.0f && g.clipRegionIntersects (leftVista.toNearestInt().expanded (4)))
        {
            const float vistaAlpha = (accessMode == 2) ? (oceanStarTheme() ? 0.42f : 0.86f) : 1.0f;
            g.setColour (Palette::panel.withMultipliedAlpha (vistaAlpha));
            g.fillRoundedRectangle (leftVista, 12.0f);
            g.setColour ((accessMode == 1) ? Palette::yellow : (accessMode == 2 && oceanStarTheme() ? Palette::metalMid.withAlpha (0.72f) : Palette::panelLn));
            g.drawRoundedRectangle (leftVista.reduced (0.8f), 12.0f, (accessMode == 1) ? 2.2f : 1.4f);

            if (accessMode == 1)
            {
                // ◉ くっきり・大文字モード：色だけでなく「形（▼/▲/○）」と極太文字で判別できる高コントラスト案内
                g.setColour (Palette::yellow);
                fitText (g, language->T ("◉ くっきり・大文字モード（超高コントラスト・太針・形記号表示）",
                                         "◉ HIGH CONTRAST & LARGE TEXT MODE (BOLD NEEDLE & SHAPE ICONS)"),
                         leftVista.toNearestInt().reduced (12, 4).withHeight (24), juce::Justification::centredLeft, 15.0f, true);

                struct ShapeGuide { juce::String txt; juce::Colour col; };
                const ShapeGuide guides[3] = {
                    { language->T ("▼ 削る・抑える (雑音 ", "▼ CUT / CLEAN (") + juce::String (juce::roundToInt (dnPct)) + "%)", Palette::green },
                    { language->T ("▲ 足す・揃える (声量 ", "▲ BOOST / LEVEL (") + juce::String (juce::roundToInt (compPct)) + "%)", Palette::yellow },
                    { language->T ("○ 待機中 (0% / 変化なし)", "○ STANDBY (0%)"), Palette::inkSoft }
                };
                const float gGap = 6.0f;
                const float gW = (leftVista.getWidth() - 20.0f - gGap * 2.0f) / 3.0f;
                for (int gi = 0; gi < 3; ++gi)
                {
                    const juce::Rectangle<float> gr (leftVista.getX() + 10.0f + (float) gi * (gW + gGap), leftVista.getY() + 32.0f, gW, 34.0f);
                    g.setColour (Palette::bgTop);
                    g.fillRoundedRectangle (gr, 7.0f);
                    g.setColour (guides[gi].col);
                    g.drawRoundedRectangle (gr, 7.0f, 2.0f);
                    g.setColour (Palette::ink);
                    fitText (g, guides[gi].txt, gr.toNearestInt().reduced (6, 2), juce::Justification::centred, 14.5f, true);
                }
            }
            else if (accessMode == 2)
            {
                // ★ かんたん3ステップ・ガイドモード：次にどこを触ればいいか一目で分かる「STEP 1 ➔ STEP 2 ➔ STEP 3」順路チャート
                g.setColour (Palette::yellow);
                fitText (g, language->T ("★ かんたん3ステップ・ガイド（★印の主役ノブ3つを順番に回すだけで完成！）",
                                         "★ 3-STEP QUICK GUIDE (TURN THE 3 ★ HERO KNOBS IN ORDER)"),
                         leftVista.toNearestInt().reduced (12, 4).withHeight (22), juce::Justification::centredLeft, 14.5f, true);

                struct StepBox { juce::String step; juce::String desc; juce::Colour col; bool done; };
                const StepBox steps[3] = {
                    { "STEP 1", language->T ("★ノイズ除去で雑音消し", "1. Clean Noise"), Palette::green,  dnPct > 1.0f },
                    { "STEP 2", language->T ("★音量そろえで声量均一", "2. Level Voice"), Palette::blue,   compPct > 1.0f },
                    { "STEP 3", language->T ("★残響の量で余韻を足す", "3. Add Reverb"),  Palette::yellow, revPct > 1.0f }
                };
                const float sGap = 14.0f;
                const float sW = (leftVista.getWidth() - 20.0f - sGap * 2.0f) / 3.0f;
                for (int si = 0; si < 3; ++si)
                {
                    const juce::Rectangle<float> sr (leftVista.getX() + 10.0f + (float) si * (sW + sGap), leftVista.getY() + 30.0f, sW, 36.0f);
                    g.setColour (steps[si].done ? steps[si].col.withAlpha (0.20f) : Palette::bgTop);
                    g.fillRoundedRectangle (sr, 8.0f);
                    g.setColour (steps[si].col);
                    g.drawRoundedRectangle (sr, 8.0f, steps[si].done ? 2.0f : 1.2f);
                    g.setColour (steps[si].col);
                    fitText (g, steps[si].step, sr.toNearestInt().withHeight (16).reduced (6, 1), juce::Justification::centredLeft, 12.0f, true);
                    g.setColour (Palette::ink);
                    fitText (g, steps[si].desc, sr.toNearestInt().withTrimmedTop (15).reduced (6, 1), juce::Justification::centredLeft, 13.0f, true);
                    if (si < 2)
                    {
                        g.setColour (Palette::yellow);
                        fitText (g, juce::String::fromUTF8 ("▶"),
                                 juce::Rectangle<int> ((int) sr.getRight(), (int) sr.getY() + 6, (int) sGap, 24),
                                 juce::Justification::centred, 12.5f, true);
                    }
                }
            }
            else
            {
                // ● マット・具体表記モード：光やアニメを抑えた静かなフラット数値ステータス表
                g.setColour (Palette::ink);
                fitText (g, language->T ("● マット・具体表記モード（発光や点滅を抑えた配色 ／ 具体的な機能名で統一）",
                                         "● MATTE & CONCRETE LABELS MODE (LOW GLARE / LITERAL LABELS)"),
                         leftVista.toNearestInt().reduced (12, 4).withHeight (22), juce::Justification::centredLeft, 14.0f, true);

                struct CalmStat { juce::String label; juce::String val; bool active; };
                const CalmStat stats[4] = {
                    { language->T ("背景ノイズ除去", "Denoise"),   juce::String (juce::roundToInt (dnPct)) + "%",   dnPct > 1.0f },
                    { language->T ("中低域(250Hz)",  "250Hz EQ"),  juce::String (mudDb, 1) + "dB",                  std::abs (mudDb) > 0.1f },
                    { language->T ("音量の均一化",   "Leveling"),  juce::String (juce::roundToInt (compPct)) + "%", compPct > 1.0f },
                    { language->T ("残響ブレンド",   "Reverb"),    juce::String (juce::roundToInt (revPct)) + "%",  revPct > 1.0f }
                };
                const float cGap = 6.0f;
                const float cW = (leftVista.getWidth() - 20.0f - cGap * 3.0f) / 4.0f;
                for (int ci = 0; ci < 4; ++ci)
                {
                    const juce::Rectangle<float> cr (leftVista.getX() + 10.0f + (float) ci * (cW + cGap), leftVista.getY() + 30.0f, cW, 36.0f);
                    g.setColour (Palette::bgTop);
                    g.fillRoundedRectangle (cr, 6.0f);
                    g.setColour (stats[ci].active ? Palette::green : Palette::panelLn);
                    g.drawRoundedRectangle (cr, 6.0f, stats[ci].active ? 1.5f : 1.0f);
                    g.setColour (Palette::inkSoft);
                    fitText (g, stats[ci].label, cr.toNearestInt().withHeight (17).reduced (4, 1), juce::Justification::centred, 12.0f, false);
                    g.setColour (stats[ci].active ? Palette::ink : Palette::inkSoft);
                    fitText (g, stats[ci].val, cr.toNearestInt().withTrimmedTop (16).reduced (4, 1), juce::Justification::centred, 13.5f, stats[ci].active);
                }
            }
        }

        // 2. 右デッキ：画面の見やすさ・操作スタイル 4モード・ワンタッチ切替バー（いつでも1クリックで切替可能）
        if (rightVista.getHeight() >= 48.0f && g.clipRegionIntersects (rightVista.toNearestInt().expanded (4)))
        {
            const float vistaAlpha = (accessMode == 2) ? (oceanStarTheme() ? 0.42f : 0.86f) : 1.0f;
            g.setColour (Palette::panel.withMultipliedAlpha (vistaAlpha));
            g.fillRoundedRectangle (rightVista, 12.0f);
            g.setColour ((accessMode == 1) ? Palette::ice : (accessMode == 2 && oceanStarTheme() ? Palette::metalMid.withAlpha (0.72f) : Palette::panelLn));
            g.drawRoundedRectangle (rightVista.reduced (0.8f), 12.0f, (accessMode == 1) ? 2.2f : 1.4f);

            const juce::String rightHeader = (accessMode == 1)
                ? language->T ("画面の見やすさ・操作スタイル切替（現在：◉ くっきり大文字）", "DISPLAY & CONTROL STYLE (HIGH CONTRAST)")
                : (accessMode == 2)
                ? language->T ("画面の見やすさ・操作スタイル切替（現在：★ かんたん3ステップ）", "DISPLAY & CONTROL STYLE (3-STEP GUIDE)")
                : language->T ("画面の見やすさ・操作スタイル切替（現在：● マット・具体表記）", "DISPLAY & CONTROL STYLE (MATTE & CONCRETE)");
            g.setColour (Palette::ink);
            fitText (g, rightHeader, rightVista.toNearestInt().reduced (12, 5).withHeight (22), juce::Justification::centredLeft, 14.0f, true);

            const char* modeJa[4] = { "標準デザイン", "◉ くっきり大文字", "★ かんたん3ステップ", "● マット・具体表記" };
            const char* modeEn[4] = { "Standard",     "◉ High Contrast",  "★ 3-Step Guide",      "● Matte & Concrete" };
            const juce::Colour modeCols[4] = { Palette::inkSoft, Palette::yellow, Palette::blue, Palette::green };
            for (int a = 0; a < 4; ++a)
            {
                const auto pr = accessPillRects[(size_t) a];
                if (pr.isEmpty()) continue;
                const auto prf = pr.toFloat();
                const bool isCur = (accessMode == a);
                g.setColour (isCur ? modeCols[a].withAlpha ((accessMode == 3) ? 0.28f : 0.35f) : Palette::bgTop);
                g.fillRoundedRectangle (prf, 7.0f);
                g.setColour (isCur ? modeCols[a] : Palette::panelLn);
                g.drawRoundedRectangle (prf.reduced (0.5f), 7.0f, isCur ? 2.2f : 1.1f);
                g.setColour (isCur ? Palette::ink : Palette::inkSoft);
                fitText (g, juce::String::fromUTF8 (language->english ? modeEn[a] : modeJa[a]),
                         pr.reduced (4, 1), juce::Justification::centred, (accessMode == 1) ? 14.0f : 13.0f, isCur);
            }
        }
    }

    // ---- ✦ 風景・季節コレクション専用：中段「水平線・星空パノラマウィンドウ (Open Sky & Sea Horizon Vista)」 ----
    if (oceanStarTheme() && accessMode == 0 && overviewLayoutMode == 0 && ! effLite)
    {
        const auto leftVista  = juce::Rectangle<float> ((float) tuner.getX(),          (float) (tuner.getBottom() + 5),
                                                        (float) tuner.getWidth(),      (float) (overviewCards[0].getY() - tuner.getBottom() - 10));
        const auto rightVista = juce::Rectangle<float> ((float) overviewOutput.getX(), (float) (overviewOutput.getBottom() + 5),
                                                        (float) overviewOutput.getWidth(), (float) (overviewCards[2].getY() - overviewOutput.getBottom() - 10));

        // 1. 左パノラマ窓：背景の絶景を素通しで見せつつ世界観ごとの象徴モチーフを添える
        if (leftVista.getHeight() >= 48.0f && g.clipRegionIntersects (leftVista.toNearestInt().expanded (4)))
        {
            if (staticPass)
            {
                g.setGradientFill (juce::ColourGradient (Palette::bgTop.withAlpha (0.12f), leftVista.getX(), leftVista.getY(),
                                                         Palette::mirrorBot.withAlpha (0.18f), leftVista.getX(), leftVista.getBottom(), false));
                g.fillRoundedRectangle (leftVista, 13.0f);
                g.setColour (Palette::metalMid.withAlpha (0.62f));
                g.drawRoundedRectangle (leftVista.reduced (0.6f), 13.0f, 1.2f);
                g.setColour (Palette::metalHi.withAlpha (0.28f));
                g.drawRoundedRectangle (leftVista.reduced (3.2f), 10.5f, 0.8f);

                const float hy = leftVista.getBottom() - 15.0f;
                if (themeMode == 15)
                {
                    // 🌊 02 瑞々しい碧海: パノラマ水紋コースティクス＆ぷるんと浮かぶ8つの立体3D水滴・気泡
                    ThemePainter::drawCausticWaveMesh (g, leftVista.reduced (6.0f, 4.0f), Palette::ice, 0.36f, 5);
                    for (int d = 0; d < 8; ++d)
                    {
                        const float dx = leftVista.getX() + 28.0f + (leftVista.getWidth() - 56.0f) * ((float) d / 7.0f);
                        const float dy = leftVista.getY() + 26.0f + std::sin ((float) d * 1.5f) * 12.0f;
                        const float dr = (d % 2 == 0) ? 7.2f : 4.6f;
                        ThemePainter::drawWaterDroplet (g, dx, dy, dr, (d % 3 == 0) ? Palette::green : Palette::ice, 0.90f);
                    }
                }
                else if (themeMode == 16)
                {
                    // 🌅 03 朝焼けの海: 水平線から昇る太陽コロナ・光芒＆朝焼け彩雲
                    const float sunCx = leftVista.getCentreX();
                    for (int ray = -3; ray <= 3; ++ray)
                    {
                        const float rx = sunCx + (float) ray * 42.0f;
                        g.setColour (juce::Colour (0x55ffea9f));
                        g.drawLine (sunCx, hy, rx, leftVista.getY() + 18.0f, 2.2f);
                    }
                    {
                        juce::Graphics::ScopedSaveState ss (g);
                        g.reduceClipRegion (leftVista.toNearestInt().withBottom ((int) hy));
                        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffffff), sunCx, hy - 4.0f,
                                                                 juce::Colour (0xffff9e00), sunCx + 24.0f, hy, true));
                        g.fillEllipse (sunCx - 22.0f, hy - 18.0f, 44.0f, 36.0f);
                    }
                    for (int cl = 0; cl < 4; ++cl)
                    {
                        const float cx = leftVista.getX() + 65.0f + (float) cl * 105.0f;
                        const float cy = leftVista.getY() + 34.0f + (cl % 2) * 8.0f;
                        g.setGradientFill (juce::ColourGradient (juce::Colour (0x88ff6b8b), cx, cy - 8.0f,
                                                                 juce::Colour (0xccffbe0b), cx, cy + 8.0f, false));
                        g.fillRoundedRectangle (cx - 38.0f, cy - 6.0f, 76.0f, 12.0f, 6.0f);
                    }
                    g.setColour (juce::Colour (0xffffea9f).withAlpha (0.85f));
                    g.drawLine (leftVista.getX() + 16.0f, hy, leftVista.getRight() - 16.0f, hy, 1.8f);
                }
                else if (themeMode == 17)
                {
                    // 🍁 04 晩秋から初冬へ: 白い朝靄・川霧と舞い散る紅葉（🍁）＆初雪の結晶（❄）
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0x48e2e8f0), leftVista.getCentreX(), hy - 10.0f,
                                                             juce::Colours::transparentWhite, leftVista.getCentreX(), hy + 10.0f, false));
                    g.fillRect (leftVista.getX() + 10.0f, hy - 12.0f, leftVista.getWidth() - 20.0f, 22.0f);
                    for (int m = 0; m < 7; ++m)
                    {
                        const float px = leftVista.getX() + 36.0f + (leftVista.getWidth() - 72.0f) * ((float) m / 6.0f);
                        const float py = leftVista.getY() + 33.0f + std::sin ((float) m * 1.7f) * 10.0f;
                        if (m % 2 == 0)
                            ThemePainter::drawMapleLeaf (g, px, py, 11.2f, (float) m * 0.7f,
                                                         (m % 4 == 0) ? juce::Colour (0xffff2e4c) : juce::Colour (0xffff9e00), 0.96f);
                        else
                            ThemePainter::drawSnowCrystal (g, px, py, 7.8f, (float) m * 0.5f, juce::Colour (0xffe0f2fe), 0.94f);
                    }
                }
                else
                {
                    // 🌌 01 天の川銀河 / 👑 05 蒼海オペラ座: 星座アストロラーベ天球図＆流星
                    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, leftVista.getX() + 12.0f, hy,
                                                             Palette::metalHi.withAlpha (0.55f), leftVista.getCentreX(), hy, false));
                    g.fillRect (leftVista.getX() + 12.0f, hy, leftVista.getWidth() * 0.5f - 12.0f, 1.1f);
                    g.setGradientFill (juce::ColourGradient (Palette::metalHi.withAlpha (0.55f), leftVista.getCentreX(), hy,
                                                             juce::Colours::transparentWhite, leftVista.getRight() - 12.0f, hy, false));
                    g.fillRect (leftVista.getCentreX(), hy, leftVista.getWidth() * 0.5f - 12.0f, 1.1f);

                    const float stX[7] = { 0.08f, 0.21f, 0.36f, 0.51f, 0.66f, 0.80f, 0.92f };
                    const float stY[7] = { 0.64f, 0.44f, 0.56f, 0.30f, 0.48f, 0.36f, 0.60f };
                    juce::Path constel;
                    for (int s = 0; s < 7; ++s)
                    {
                        const float px = leftVista.getX() + leftVista.getWidth() * stX[s];
                        const float py = leftVista.getY() + leftVista.getHeight() * stY[s];
                        if (s == 0) constel.startNewSubPath (px, py);
                        else        constel.lineTo (px, py);
                    }
                    g.setColour (Palette::metalHi.withAlpha (0.52f));
                    g.strokePath (constel, juce::PathStrokeType (1.2f));
                    for (int s = 0; s < 7; ++s)
                    {
                        const float px = leftVista.getX() + leftVista.getWidth() * stX[s];
                        const float py = leftVista.getY() + leftVista.getHeight() * stY[s];
                        ThemePainter::drawStar8 (g, px, py, (s == 3) ? 6.8f : 4.8f, (s % 2 == 0) ? Palette::yellow : Palette::ice);
                    }
                }

                const juce::String themePoem = (themeMode == 14) ? language->T ("01 星降る天の川銀河と蛍火の夜 — GALACTIC MILKY WAY", "01 GALACTIC MILKY WAY & FIREFLY")
                                             : (themeMode == 15) ? language->T ("02 瑞々しい碧海と水紋ラグーン — LUSH AQUA CAUSTICS", "02 LUSH AQUA SEA & CAUSTICS")
                                             : (themeMode == 16) ? language->T ("03 朝焼けの海と暁の水平線 — RADIANT DAWN SUNRISE", "03 RADIANT DAWN & SUNRISE SEA")
                                             : (themeMode == 17) ? language->T ("04 晩秋から初冬へ・茜空と初雪の水鏡 — AUTUMN TO WINTER", "04 LATE AUTUMN & FIRST SNOW")
                                                                 : language->T ("05 蒼海オペラ座と黄金シャンデリア — GRAND OPERA SAPPHIRE", "05 GRAND OPERA SAPPHIRE");
                const juce::Rectangle<float> leftTitlePill (leftVista.getX() + 8.0f, leftVista.getY() + 4.0f, leftVista.getWidth() - 136.0f, 20.0f);
                g.setColour (Palette::bgTop.darker (0.48f).withAlpha (0.72f));
                g.fillRoundedRectangle (leftTitlePill, 9.0f);
                g.setColour (Palette::ink.withAlpha (0.98f));
                fitText (g, themePoem, leftTitlePill.toNearestInt().reduced (8, 0), juce::Justification::centredLeft, 14.0f, true);
            }

            if (! staticPass)
            {
                // 右上のインタラクティブ・タッチオーラバッジ
                const juce::Rectangle<float> auraBadge (leftVista.getRight() - 122.0f, leftVista.getY() + 4.0f, 112.0f, 20.0f);
                g.setColour (Palette::bgTop.darker (0.45f).withAlpha (0.82f));
                g.fillRoundedRectangle (auraBadge, 10.0f);
                g.setColour (Palette::metalHi.withAlpha (0.72f));
                g.drawRoundedRectangle (auraBadge, 10.0f, 1.0f);
                g.setColour (Palette::yellow);
                static const char* const kMoodBadge[3] = { "TOUCH AURA", "PRISM WAVE", "DEEP ECHO" };
                fitText (g, juce::String::fromUTF8 (kMoodBadge[g_vistaMood % 3]), auraBadge.toNearestInt().reduced (4, 0), juce::Justification::centred, 14.0f, true);

                // ★ 音の変化ビジュアライザー (Before 原音ノイズ波形 vs After 整音・美声波形 ＆ 4連リアルタイム効果カプセル)
                const float dnPct   = processor.apvts.getRawParameterValue ("denoise")->load();
                const float mudDb   = processor.apvts.getRawParameterValue ("mud")->load();
                const float compPct = processor.apvts.getRawParameterValue ("comp2")->load();
                const float velvPct = juce::jmax (vVal, fVal);

                // 中段：Before（点線の荒れた原音波形）→ After（滑らかに整音・声量均一化された発光波形）のリアルタイム比較
                const float waveY = leftVista.getY() + 40.0f;
                const float waveX0 = leftVista.getX() + 14.0f;
                const float waveW  = leftVista.getWidth() - 28.0f;
                juce::Path rawWave, cleanWave;
                for (int wi = 0; wi <= 56; ++wi)
                {
                    const float t = (float) wi / 56.0f;
                    const float wx = waveX0 + waveW * t;
                    const float env = std::sin (t * juce::MathConstants<float>::pi);
                    // 原音（ノイズのギザギザ＋音量ムラ）
                    const float jitter = std::sin (t * 85.0f) * 3.2f + std::cos (t * 43.0f) * 2.4f;
                    const float rawDy  = (std::sin (t * 18.0f) * 8.5f + jitter) * env;
                    // 処理後（雑音が消え、声量が揃い、倍音の艶が乗った滑らかな正弦波）
                    const float cleanAmp = 7.2f * (0.75f + 0.25f * (compPct * 0.01f));
                    const float cleanDy  = std::sin (t * 18.0f + 0.25f) * cleanAmp * env;
                    if (wi == 0)
                    {
                        rawWave.startNewSubPath (wx, waveY + rawDy);
                        cleanWave.startNewSubPath (wx, waveY + cleanDy);
                    }
                    else
                    {
                        rawWave.lineTo (wx, waveY + rawDy);
                        cleanWave.lineTo (wx, waveY + cleanDy);
                    }
                }
                g.setColour (Palette::inkSoft.withAlpha (0.45f));
                g.strokePath (rawWave, juce::PathStrokeType (1.1f));
                g.setColour (Palette::green.withAlpha (0.32f));
                g.strokePath (cleanWave, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setGradientFill (juce::ColourGradient (Palette::green, waveX0, waveY,
                                                         Palette::yellow, waveX0 + waveW, waveY, false));
                g.strokePath (cleanWave, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

                // 下段：今どの処理がどれだけ効いているか一目で分かる4連「音の変化カプセル」
                struct EffChip { juce::String text; float norm; juce::Colour col; };
                const EffChip chips[4] = {
                    { language->T ("雑音 ", "NR ")    + juce::String (juce::roundToInt (dnPct)) + "%",
                      juce::jlimit (0.0f, 1.0f, dnPct / 60.0f), Palette::green },
                    { language->T ("こもり ", "MUD ") + juce::String (mudDb, 1) + "dB",
                      juce::jlimit (0.0f, 1.0f, std::abs (mudDb) / 6.0f), Palette::ice },
                    { language->T ("声量 ", "COMP ")  + juce::String (juce::roundToInt (compPct)) + "%",
                      juce::jlimit (0.0f, 1.0f, compPct / 80.0f), Palette::blue },
                    { language->T ("倍音 ", "GLOW ")  + juce::String (juce::roundToInt (velvPct)) + "%",
                      juce::jlimit (0.0f, 1.0f, velvPct / 90.0f), Palette::yellow }
                };
                const float chipGap = 5.0f;
                const float chipW = (leftVista.getWidth() - 16.0f - chipGap * 3.0f) / 4.0f;
                const float chipY = leftVista.getBottom() - 25.0f;
                for (int cIdx = 0; cIdx < 4; ++cIdx)
                {
                    const float cx = leftVista.getX() + 8.0f + (float) cIdx * (chipW + chipGap);
                    const juce::Rectangle<float> cr (cx, chipY, chipW, 20.0f);
                    const bool on = chips[cIdx].norm > 0.04f;
                    g.setColour (Palette::bgTop.darker (0.55f).withAlpha (0.86f));
                    g.fillRoundedRectangle (cr, 6.0f);
                    if (on)
                    {
                        g.setColour (chips[cIdx].col.withAlpha (0.30f));
                        g.fillRoundedRectangle (cr.getX() + 2.0f, cr.getBottom() - 3.2f, (cr.getWidth() - 4.0f) * chips[cIdx].norm, 2.2f, 1.0f);
                    }
                    g.setColour (on ? chips[cIdx].col.withAlpha (0.85f) : Palette::panelLn.withAlpha (0.45f));
                    g.drawRoundedRectangle (cr, 6.0f, on ? 1.2f : 0.8f);
                    g.setColour (on ? Palette::ink : Palette::inkSoft);
                    fitText (g, chips[cIdx].text, cr.toNearestInt().reduced (4, 0), juce::Justification::centred, 14.0f, on);
                }
            }
        }

        // 2. 右パノラマ窓：水鏡リフレクション音響波紋＋32バンド・ウォーターミラー倍音ファウンテン＋立体空間の広がりカプセル
        if (rightVista.getHeight() >= 48.0f && g.clipRegionIntersects (rightVista.toNearestInt().expanded (4)))
        {
            if (staticPass)
            {
                g.setGradientFill (juce::ColourGradient (Palette::bgTop.withAlpha (0.12f), rightVista.getX(), rightVista.getY(),
                                                         Palette::mirrorBot.withAlpha (0.20f), rightVista.getX(), rightVista.getBottom(), false));
                g.fillRoundedRectangle (rightVista, 13.0f);
                g.setColour (Palette::metalMid.withAlpha (0.62f));
                g.drawRoundedRectangle (rightVista.reduced (0.6f), 13.0f, 1.2f);
                g.setColour (Palette::metalHi.withAlpha (0.28f));
                g.drawRoundedRectangle (rightVista.reduced (3.2f), 10.5f, 0.8f);

                const juce::String rightTitle = (themeMode == 15) ? language->T ("水紋コースティクス ＆ 瑞々しい倍音ストリーム", "AQUA CAUSTICS & HARMONIC STREAM")
                                              : (themeMode == 16) ? language->T ("朝日の光の道 ＆ 暁の倍音リフレクション", "SUNRISE GOLDEN PATH & HARMONICS")
                                              : (themeMode == 17) ? language->T ("散り紅葉と初雪が溶け合う静寂の水鏡波紋", "FALLING MAPLE & FIRST SNOW RIPPLES")
                                                                  : language->T ("水鏡の倍音・残響リフレクション — SEA-MIRROR HORIZON", "SEA-MIRROR HARMONIC HORIZON");
                const juce::Rectangle<float> rightTitlePill (rightVista.getX() + 8.0f, rightVista.getY() + 4.0f, rightVista.getWidth() - 136.0f, 20.0f);
                g.setColour (Palette::bgTop.darker (0.48f).withAlpha (0.72f));
                g.fillRoundedRectangle (rightTitlePill, 9.0f);
                g.setColour (Palette::ink.withAlpha (0.98f));
                fitText (g, rightTitle, rightTitlePill.toNearestInt().reduced (8, 0), juce::Justification::centredLeft, 14.0f, true);

                const juce::Rectangle<float> rtaBadge (rightVista.getRight() - 122.0f, rightVista.getY() + 4.0f, 112.0f, 20.0f);
                g.setColour (Palette::bgTop.darker (0.45f).withAlpha (0.82f));
                g.fillRoundedRectangle (rtaBadge, 10.0f);
                g.setColour (Palette::metalHi.withAlpha (0.72f));
                g.drawRoundedRectangle (rtaBadge, 10.0f, 1.0f);
                g.setColour (Palette::ice);
                fitText (g, juce::String::fromUTF8 ("MIRROR 32ch"), rtaBadge.toNearestInt().reduced (4, 0), juce::Justification::centred, 14.0f, true);
            }

            if (! staticPass)
            {
                const float wy = rightVista.getY() + rightVista.getHeight() * 0.48f;
                const float wx0 = rightVista.getX() + 18.0f;
                const float ww  = rightVista.getWidth() - 36.0f;
                const float amp = rightVista.getHeight() * 0.24f;

                const float revMixPct = processor.apvts.getRawParameterValue ("revmix")->load();
                const float dlyPct    = processor.apvts.getRawParameterValue ("delay")->load();
                const float widPct    = processor.apvts.getRawParameterValue ("width")->load();

                // ★ 立体音場ウイング＆やまびこリング（Width・Reverb・Delayの効き具合で左右の翼と残響リングが広がる！）
                {
                    const float vcx = rightVista.getCentreX();
                    const float wingSpan = 42.0f + juce::jlimit (0.0f, 1.0f, std::abs (widPct) / 80.0f) * (ww * 0.42f);
                    g.setGradientFill (juce::ColourGradient (Palette::ice.withAlpha (0.34f), vcx, wy,
                                                             Palette::ice.withAlpha (0.0f),  vcx - wingSpan, wy, false));
                    g.fillEllipse (vcx - wingSpan, wy - 14.0f, wingSpan * 2.0f, 28.0f);
                    if (dlyPct > 1.0f)
                    {
                        for (int ec = 1; ec <= 3; ++ec)
                        {
                            const float er = 22.0f + (float) ec * 26.0f * (0.4f + 0.6f * (dlyPct / 60.0f));
                            g.setColour (Palette::yellow.withAlpha (0.42f / (float) ec));
                            g.drawEllipse (vcx - er, wy - er * 0.28f, er * 2.0f, er * 0.56f, 1.2f);
                        }
                    }
                }

                juce::Path skyWave, seaMirror;
                skyWave.startNewSubPath (wx0, wy);
                seaMirror.startNewSubPath (wx0, wy);
                for (int p = 0; p <= 48; ++p)
                {
                    const float t = (float) p / 48.0f;
                    const float px = wx0 + ww * t;
                    const float env = std::sin (t * juce::MathConstants<float>::pi);
                    const float wv  = (0.52f * std::sin (t * 18.8f + vVal * 0.04f)
                                     + 0.30f * std::cos (t * 31.4f - sVal * 0.03f)
                                     + 0.18f * std::sin (t * 9.4f)) * env;
                    const float dy = std::abs (wv) * amp + 2.0f * env;
                    skyWave.lineTo (px, wy - dy);
                    seaMirror.lineTo (px, wy + dy * 0.78f);
                }
                skyWave.lineTo (wx0 + ww, wy);
                skyWave.closeSubPath();
                seaMirror.lineTo (wx0 + ww, wy);
                seaMirror.closeSubPath();

                g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.48f), rightVista.getCentreX(), wy - amp,
                                                         Palette::ice.withAlpha (0.12f),    rightVista.getCentreX(), wy, false));
                g.fillPath (skyWave);
                g.setColour (Palette::yellow.withAlpha (0.85f));
                g.strokePath (skyWave, juce::PathStrokeType (1.3f));

                g.setGradientFill (juce::ColourGradient (Palette::salmon.withAlpha (0.38f), rightVista.getCentreX(), wy,
                                                         Palette::blue.withAlpha (0.08f),   rightVista.getCentreX(), wy + amp, false));
                g.fillPath (seaMirror);
                g.setColour (Palette::ice.withAlpha (0.65f));
                g.strokePath (seaMirror, juce::PathStrokeType (1.0f));

                // ★ 32バンド・シンメトリック水鏡スペクトラム・ファウンテン（水平線の上下に光の柱が鏡面反射する）
                for (int b = 0; b < 32; ++b)
                {
                    const float t = ((float) b + 0.5f) / 32.0f;
                    const float bx = wx0 + ww * t;
                    const float env = std::sin (t * juce::MathConstants<float>::pi);
                    const float bh  = (0.28f + 0.72f * std::abs (std::sin (t * 15.7f + (vVal + fVal) * 0.03f))) * amp * 0.85f * env;
                    const juce::Colour bCol = (b % 3 == 0) ? Palette::yellow : (b % 2 == 0) ? Palette::ice : Palette::salmon;
                    g.setColour (bCol.withAlpha (0.62f));
                    g.fillRoundedRectangle (bx - 1.5f, wy - bh, 3.0f, bh, 1.2f);
                    g.setColour (bCol.withAlpha (0.32f));
                    g.fillRoundedRectangle (bx - 1.5f, wy + 1.5f, 3.0f, bh * 0.68f, 1.2f);
                }

                g.setColour (Palette::metalHi.withAlpha (0.85f));
                g.drawLine (wx0, wy, wx0 + ww, wy, 1.4f);

                if (themeMode == 15)
                {
                    for (int b = 0; b < 5; ++b)
                        ThemePainter::drawWaterDroplet (g, wx0 + 40.0f + (float) b * 82.0f, wy - 6.0f + (b % 2) * 12.0f,
                                                        4.2f + (b % 2) * 2.2f, Palette::green, 0.85f);
                }
                else if (themeMode == 17)
                {
                    g.setColour (juce::Colour (0x77fde6c4));
                    g.drawEllipse (rightVista.getCentreX() - 48.0f, wy + 2.0f, 96.0f, 14.0f, 1.1f);
                    ThemePainter::drawMapleLeaf   (g, rightVista.getCentreX() - 12.0f, wy + 7.0f, 7.5f, 0.9f, juce::Colour (0xffe11d48), 0.90f);
                    ThemePainter::drawSnowCrystal (g, rightVista.getRight() - 42.0f, wy - 14.0f, 6.2f, 0.3f, juce::Colour (0xffe0f2fe), 0.85f);
                }

                // 下段：空間・残響・やまびこ・左右の広がりがどう効いているか一目で伝わる3連「空間変化カプセル」
                struct SpChip { juce::String text; float norm; juce::Colour col; };
                const SpChip spChips[3] = {
                    { language->T ("残響余韻 ", "REV ")   + juce::String (juce::roundToInt (revMixPct)) + "%",
                      juce::jlimit (0.0f, 1.0f, revMixPct / 50.0f), Palette::yellow },
                    { language->T ("やまびこ ", "ECHO ")  + juce::String (juce::roundToInt (dlyPct)) + "%",
                      juce::jlimit (0.0f, 1.0f, dlyPct / 55.0f), Palette::salmon },
                    { language->T ("左右拡大 +", "WIDE +") + juce::String (juce::roundToInt (widPct)) + "%",
                      juce::jlimit (0.0f, 1.0f, std::abs (widPct) / 70.0f), Palette::ice }
                };
                const float chipGap = 6.0f;
                const float chipW = (rightVista.getWidth() - 16.0f - chipGap * 2.0f) / 3.0f;
                const float chipY = rightVista.getBottom() - 25.0f;
                for (int cIdx = 0; cIdx < 3; ++cIdx)
                {
                    const float cx = rightVista.getX() + 8.0f + (float) cIdx * (chipW + chipGap);
                    const juce::Rectangle<float> cr (cx, chipY, chipW, 20.0f);
                    const bool on = spChips[cIdx].norm > 0.04f;
                    g.setColour (Palette::bgTop.darker (0.55f).withAlpha (0.86f));
                    g.fillRoundedRectangle (cr, 6.0f);
                    if (on)
                    {
                        g.setColour (spChips[cIdx].col.withAlpha (0.30f));
                        g.fillRoundedRectangle (cr.getX() + 2.0f, cr.getBottom() - 3.2f, (cr.getWidth() - 4.0f) * spChips[cIdx].norm, 2.2f, 1.0f);
                    }
                    g.setColour (on ? spChips[cIdx].col.withAlpha (0.85f) : Palette::panelLn.withAlpha (0.45f));
                    g.drawRoundedRectangle (cr, 6.0f, on ? 1.2f : 0.8f);
                    g.setColour (on ? Palette::ink : Palette::inkSoft);
                    fitText (g, spChips[cIdx].text, cr.toNearestInt().reduced (4, 0), juce::Justification::centred, 14.0f, on);
                }
            }
        }

        // 3. ★ インタラクティブ・タッチ水紋＆パーティクルバースト描画（クリック・ドラッグ位置から広がる波紋と世界観粒子）
        if (! staticPass)
        {
            const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
            bool anyRipple = false;
            for (const auto& rp : g_ripples)
                if (rp.active) anyRipple = true;
            if (! anyRipple && leftVista.getHeight() >= 48.0f)
            {
                g_ripples[0] = { leftVista.getCentreX() + 28.0f,  leftVista.getY() + leftVista.getHeight() * 0.54f,  nowMs - 480u, 1u, true };
                g_ripples[1] = { rightVista.getCentreX() - 36.0f, rightVista.getY() + rightVista.getHeight() * 0.50f, nowMs - 720u, 4u, true };
            }
            if (g.clipRegionIntersects (leftVista.toNearestInt().getUnion (rightVista.toNearestInt()).expanded (60)))
            {
                for (auto& rp : g_ripples)
                {
                    if (! rp.active) continue;
                    const float ageSec = (float) (nowMs - rp.birthMs) * 0.001f;
                    if (ageSec < 0.0f || ageSec > 1.85f)
                    {
                        rp.active = false;
                        continue;
                    }
                    const float prog  = ageSec / 1.85f;
                    const float alpha = (1.0f - prog) * (1.0f - prog);
                    const float rad1  = 10.0f + prog * 78.0f;
                    const float rad2  = 4.0f  + prog * 46.0f;
                    g.setColour (Palette::ice.withAlpha (alpha * 0.65f));
                    g.drawEllipse (rp.x - rad1, rp.y - rad1 * 0.55f, rad1 * 2.0f, rad1 * 1.10f, 1.6f);
                    g.setColour (Palette::yellow.withAlpha (alpha * 0.55f));
                    g.drawEllipse (rp.x - rad2, rp.y - rad2 * 0.55f, rad2 * 2.0f, rad2 * 1.10f, 1.2f);
                    for (int p = 0; p < 4; ++p)
                    {
                        const float pa = (float) p * juce::MathConstants<float>::halfPi + prog * 2.2f + (float) (rp.seed % 7);
                        const float px = rp.x + std::cos (pa) * (12.0f + prog * 48.0f);
                        const float py = rp.y + std::sin (pa) * (8.0f  + prog * 28.0f) - prog * 16.0f;
                        if (themeMode == 15)
                            ThemePainter::drawWaterDroplet (g, px, py, 4.2f * (1.0f - prog * 0.4f), Palette::ice, alpha * 0.90f);
                        else if (themeMode == 17)
                        {
                            if (p % 2 == 0)
                                ThemePainter::drawMapleLeaf (g, px, py, 6.8f, pa, juce::Colour (0xffe11d48), alpha * 0.90f);
                            else
                                ThemePainter::drawSnowCrystal (g, px, py, 5.5f, pa, juce::Colour (0xffe0f2fe), alpha * 0.90f);
                        }
                        else
                            ThemePainter::drawStar8 (g, px, py, 5.2f * (1.0f - prog * 0.3f), Palette::yellow.withAlpha (alpha));
                    }
                }
            }
        }
    }

    const char* namesJaStd[]      = { "01 整える",           "02 声をつくる",       "03 空間をつくる" };
    const char* namesJaStep[]     = { "STEP 1 雑音を消す",   "STEP 2 声を揃える",   "STEP 3 残響を足す" };
    const char* namesJaConcrete[] = { "01 雑音・不要帯域除去", "02 音量均一・周波数", "03 残響・空間幅" };
    const char* namesEn[]         = { "01 CLEAN",            "02 CHARACTER",        "03 SPACE" };
    // 標準スタジオUI(!knobInnerArtOn)は Clean=Emerald / Tone=Warm Amber / Space=Titanium Ice の3系統ハードウェア配色
    const juce::Colour accents[] = {
        Palette::green,
        ! knobInnerArtOn ? Palette::yellow
                         : ((themeMode == 0 || (isLiverStyle && (accessMode == 0 || accessMode == 2))) ? Palette::yellow : Palette::blue),
        ! knobInnerArtOn ? Palette::ice
                         : ((themeMode == 0) ? Palette::salmon
                                             : ((isLiverStyle && (accessMode == 0 || accessMode == 2)) ? Palette::blue : Palette::yellow))
    };

    // ★ セクションカード間を結ぶ「オプティカル信号フロー・ライトパイプ」（装飾アートON時のみ表示）
    if (staticPass && knobInnerArtOn && ! effLite && accessMode != 3)
    {
        auto drawBridge = [&] (const juce::Rectangle<int>& cL, const juce::Rectangle<int>& cR, juce::Colour colL, juce::Colour colR)
        {
            const float x0 = (float) cL.getRight() + 1.0f;
            const float x1 = (float) cR.getX() - 1.0f;
            const float ym = (float) (cL.getY() + 26);
            if (x1 > x0 + 2.0f && (x1 - x0) <= 28.0f)
            {
                g.setGradientFill (juce::ColourGradient (colL.withAlpha (0.85f), x0, ym,
                                                         colR.withAlpha (0.85f), x1, ym, false));
                g.fillRoundedRectangle (x0, ym - 2.0f, x1 - x0, 4.0f, 2.0f);
                const float xm = (x0 + x1) * 0.5f;
                g.setColour (juce::Colours::white.withAlpha (0.90f));
                g.fillEllipse (xm - 2.2f, ym - 2.2f, 4.4f, 4.4f);
            }
        };
        drawBridge (overviewCards[0], overviewCards[1], accents[0], accents[1]);
        drawBridge (overviewCards[1], overviewCards[2], accents[1], accents[2]);
        if (! overviewMonitor.isEmpty())
        {
            drawBridge (overviewCards[1], overviewMonitor, accents[1], Palette::salmon);
            drawBridge (overviewMonitor, overviewCards[2], Palette::salmon, accents[2]);
        }
    }

    Knob* const cardKnobs[3][4] = {
        { &denoiseK, &gate,   &lowCut,    &mudK    },
        { &comp2K,   &deessK, &presenceK, &warmthK },
        { &revMixK,  &revSizeK, &delayK,  &widthK  }
    };

    for (int i = 0; i < 3; ++i)
    {
        auto r = overviewCards[(size_t) i];
        if (! g.clipRegionIntersects (r.expanded (8))) continue;
        if (staticPass)
        {
            card (r, accents[i]);

            const int pwrX = (i == 0 && ! micSafuPillRect.isEmpty())
                                 ? (micSafuPillRect.getX() - 6)
                           : (i == 1 && ! overviewKeyPillRect.isEmpty())
                                 ? (overviewKeyPillRect.getX() - 6)
                           : (i == 1 && ! jpopPolishPillRect.isEmpty())
                                 ? (jpopPolishPillRect.getX() - 6)
                                 : overviewSectionPower[(size_t) i].getX();
            const int titleMaxW = juce::jmax (80, pwrX - (r.getX() + 32));
            auto titleR = juce::Rectangle<int> (r.getX() + 26, r.getY() + 8, titleMaxW, 34);
            g.setColour ((accessMode == 2) ? accents[i] : Palette::ink);
            const char* namesJaClassic[] = { "整える", "声をつくる", "空間をつくる" };
            const char* namesEnClassic[] = { "CLEAN",  "CHARACTER",  "SPACE" };
            const char* curJa = isClassicV4       ? namesJaClassic[i]
                              : (accessMode == 2) ? namesJaStep[i]
                              : (accessMode == 3) ? namesJaConcrete[i]
                                                  : namesJaStd[i];
            const char* curEn = isClassicV4 ? namesEnClassic[i] : namesEn[i];
            fitText (g, juce::String::fromUTF8 (language->english ? curEn : curJa),
                     titleR, juce::Justification::centredLeft, (accessMode == 1) ? 19.0f : 18.0f, true);

            if (isClassicV4 && i == 1)
            {
                g.setColour (Palette::inkSoft);
                fitText (g, language->T ("音量の差と、声の質感を整える", "Balance volume differences and shape vocal tone"),
                         juce::Rectangle<int> (r.getX() + 26, r.getY() + 48, r.getWidth() - 52, 26),
                         juce::Justification::centredLeft, 15.0f, false);
            }
            continue;
        }

        // ---- 🎙️ v5.9.0 マイク劣化・パリパリ／サフー修復 切替ピル描画（動的パス・全19テーマWCAG高コントラスト） ----
        if (i == 0 && ! micSafuPillRect.isEmpty() && g.clipRegionIntersects (micSafuPillRect.expanded (4)))
        {
            const auto srf = micSafuPillRect.toFloat();
            const float sRad = srf.getHeight() * 0.5f;
            const int sm = juce::jlimit (0, 2, processor.getMicSafuMode());
            const float cleanDb = processor.getMicSafuCleanDb();
            const juce::Colour sCol = (sm == 2) ? Palette::salmon
                                    : (sm == 1) ? Palette::green
                                                : Palette::panelLn;
            if (! liteMode && sm > 0)
            {
                g.setColour (sCol.withAlpha (0.28f));
                g.fillRoundedRectangle (srf.translated (0.0f, 1.2f), sRad);
            }
            g.setGradientFill (juce::ColourGradient (Palette::panel2.brighter (0.08f), srf.getX(), srf.getY(),
                                                     Palette::panel.darker (0.10f),   srf.getX(), srf.getBottom(), false));
            g.fillRoundedRectangle (srf, sRad);
            g.setColour (sm > 0 ? sCol.withAlpha (0.92f) : Palette::panelLn.withAlpha (0.75f));
            g.drawRoundedRectangle (srf.reduced (0.6f), sRad, sm > 0 ? 1.7f : 1.1f);

            const float gx = srf.getX() + 9.0f, gy = srf.getCentreY();
            g.setColour (sm > 0 ? sCol : Palette::inkSoft);
            g.fillEllipse (gx - 3.4f, gy - 3.4f, 6.8f, 6.8f);
            if (sm > 0)
            {
                g.setColour (juce::Colours::white.withAlpha (0.90f));
                g.fillEllipse (gx - 1.4f, gy - 1.4f, 1.8f, 1.5f);
            }

            const juce::String sTxt = (sm > 0 && cleanDb >= 0.4f)
                ? (language->T ("修復 -", "Fix -") + juce::String (cleanDb, 1) + "dB")
                : processor.getMicSafuModeName (language->english);
            g.setColour (Palette::ink);
            fitText (g, sTxt, micSafuPillRect.withTrimmedLeft (15).reduced (3, 0),
                     juce::Justification::centred, 12.5f, true);
        }

        // ---- ✨ v5.7.0 J-Pop 完パケ艶＆喉締めオートリリーフ 切替ピル描画（動的パス・全19テーマWCAG高コントラスト） ----
        if (i == 1 && ! jpopPolishPillRect.isEmpty() && g.clipRegionIntersects (jpopPolishPillRect.expanded (4)))
        {
            const auto jrf = jpopPolishPillRect.toFloat();
            const float jRad = jrf.getHeight() * 0.5f;
            const int jm = juce::jlimit (0, 2, processor.getJpopPolishMode());
            const float reliefDb = processor.getJpopPolishReliefDb();
            const juce::Colour jCol = (jm == 2) ? Palette::salmon
                                    : (jm == 1) ? Palette::yellow
                                                : Palette::panelLn;
            if (! liteMode && jm > 0)
            {
                g.setColour (jCol.withAlpha (0.28f));
                g.fillRoundedRectangle (jrf.translated (0.0f, 1.2f), jRad);
            }
            g.setGradientFill (juce::ColourGradient (Palette::panel2.brighter (0.08f), jrf.getX(), jrf.getY(),
                                                     Palette::panel.darker (0.10f),   jrf.getX(), jrf.getBottom(), false));
            g.fillRoundedRectangle (jrf, jRad);
            g.setColour (jm > 0 ? jCol.withAlpha (0.92f) : Palette::panelLn.withAlpha (0.75f));
            g.drawRoundedRectangle (jrf.reduced (0.6f), jRad, jm > 0 ? 1.7f : 1.1f);

            const float gx = jrf.getX() + 9.0f, gy = jrf.getCentreY();
            g.setColour (jm > 0 ? jCol : Palette::inkSoft);
            g.fillEllipse (gx - 3.4f, gy - 3.4f, 6.8f, 6.8f);
            if (jm > 0)
            {
                g.setColour (juce::Colours::white.withAlpha (0.90f));
                g.fillEllipse (gx - 1.4f, gy - 1.4f, 1.8f, 1.5f);
            }

            const juce::String jTxt = (jm > 0 && reliefDb >= 0.4f)
                ? (language->T ("艶 -", "Pol -") + juce::String (reliefDb, 1) + "dB")
                : processor.getJpopPolishModeName (language->english);
            g.setColour (Palette::ink);
            fitText (g, jTxt, jpopPolishPillRect.withTrimmedLeft (15).reduced (3, 0),
                     juce::Justification::centred, 12.5f, true);
        }

        // ---- 🎹 v6.0.0 総合画面 曲キー・スケール 1クリック直結セレクターピル描画 ----
        if (i == 1 && ! overviewKeyPillRect.isEmpty() && g.clipRegionIntersects (overviewKeyPillRect.expanded (4)))
        {
            const auto krf  = overviewKeyPillRect.toFloat();
            const float kRad = krf.getHeight() * 0.5f;
            const int curKey   = juce::jlimit (0, 11, (int) std::lround (processor.apvts.getRawParameterValue ("at_key")->load()));
            const int curScale = juce::jlimit (0, 8,  (int) std::lround (processor.apvts.getRawParameterValue ("at_scale")->load()));
            const bool keyLocked = (curScale > 0);
            const juce::Colour kCol = keyLocked ? Palette::blue : Palette::panelLn;

            g.setGradientFill (juce::ColourGradient (Palette::panel2.brighter (0.08f), krf.getX(), krf.getY(),
                                                     Palette::panel.darker (0.10f),   krf.getX(), krf.getBottom(), false));
            g.fillRoundedRectangle (krf, kRad);
            g.setColour (keyLocked ? kCol.withAlpha (0.90f) : Palette::panelLn.withAlpha (0.75f));
            g.drawRoundedRectangle (krf.reduced (0.6f), kRad, keyLocked ? 1.6f : 1.1f);

            const float gx = krf.getX() + 9.0f, gy = krf.getCentreY();
            g.setColour (keyLocked ? kCol : Palette::inkSoft);
            g.fillEllipse (gx - 3.2f, gy - 3.2f, 6.4f, 6.4f);

            static const char* const kKeyNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            static const char* const kScShort[9]   = { "", " Maj", " Min", " HMin", " PMaj", " PMin", " Blu", " Dor", " Mix" };
            const juce::String keyLabel = (curScale == 0)
                ? language->T ("Key: 半音階▼", "Key: Chrom▼")
                : ("Key: " + juce::String (kKeyNames[curKey]) + kScShort[curScale] + juce::String::fromUTF8 ("▼"));
            g.setColour (Palette::ink);
            fitText (g, keyLabel, overviewKeyPillRect.withTrimmedLeft (15).reduced (3, 0),
                     juce::Justification::centred, 12.2f, true);
        }

        // 各カード内の4つのツマミが「いま音を変えているか (effInt > 0.02f)」を集計
        float kEff[4] = {};
        int   kDir[4] = {};
        juce::String kTagJa[4], kTagEn[4];
        for (int kIdx = 0; kIdx < 4; ++kIdx)
        {
            auto& sl = cardKnobs[i][kIdx]->slider;
            const float pos = (float) sl.valueToProportionOfLength (sl.getValue());
            GzzioLnF::queryKnobEffect (sl, pos, kEff[kIdx], kDir[kIdx], kTagJa[kIdx], kTagEn[kIdx]);
            if (! sl.isEnabled()) kEff[kIdx] = 0.0f;
        }

        // ★ 3ウイング配置 / 天球・水鏡ホライズン配置 (overviewLayoutMode == 0): ペルソナ別にノブ台座＆軌道を装飾
        //   さらに「効いているツマミ」の台座だけオーラ発光し、「待機中(0% / 0dB / -80dB)」の台座は静かに沈む！
        if ((overviewLayoutMode == 0 || (accessMode > 0 && overviewLayoutMode != 2)) && ! effLite)
        {
            if (accessMode == 1 || accessMode == 3 || (accessMode == 2 && ! oceanStarTheme()))
            {
                // ★ 見やすさ・操作スタイルモード専用の水平4連ノブ台座＆優先度コールアウト描画
                auto body = r.reduced ((i == 1) ? 12 : 10).withTrimmedTop (120);
                const int cw = body.getWidth() / 4;
                for (int kIdx = 0; kIdx < 4; ++kIdx)
                {
                    const int kx0 = body.getX() + kIdx * cw;
                    const int kw  = (kIdx == 3) ? (body.getRight() - kx0) : cw;
                    const auto cellF = juce::Rectangle<int> (kx0, body.getY(), kw, body.getHeight()).reduced (3, 1).toFloat();
                    const bool kOn = (kEff[kIdx] > 0.02f);
                    const bool isPrimaryHero = (kIdx == 0) || (i == 1 && kIdx == 2);

                    if (accessMode == 1)
                    {
                        // ◉ くっきり大文字モード：背景と明確に分離する高コントラスト・ソリッド枠台座
                        g.setColour (Palette::bgTop);
                        g.fillRoundedRectangle (cellF, 8.0f);
                        const juce::Colour bCol = kOn ? ((kDir[kIdx] < 0) ? Palette::green : Palette::yellow) : Palette::panelLn.withAlpha (0.55f);
                        g.setColour (bCol);
                        g.drawRoundedRectangle (cellF.reduced (0.5f), 8.0f, kOn ? 2.2f : 1.1f);
                    }
                    else if (accessMode == 2)
                    {
                        // ★ かんたん3ステップモード：主役ノブ（★まずここ）を強調枠で囲み、待機ノブは静かに減光
                        if (isPrimaryHero || kOn)
                        {
                            g.setColour (kOn ? accents[i].withAlpha (0.14f) : Palette::panel2.withAlpha (0.45f));
                            g.fillRoundedRectangle (cellF, 9.0f);
                            g.setColour (kOn ? accents[i] : Palette::yellow.withAlpha (0.75f));
                            g.drawRoundedRectangle (cellF.reduced (0.6f), 9.0f, isPrimaryHero ? 2.0f : 1.4f);
                        }
                        if (kIdx == 0)
                        {
                            // 各ステップで一番最初に触るべき主役ノブの最上段（ラベルの上）に「★まずここ」ピルを表示
                            const juce::Rectangle<float> starBadge (cellF.getX() + 6.0f, cellF.getY() + 2.5f, cellF.getWidth() - 12.0f, 14.5f);
                            g.setColour (Palette::yellow);
                            g.fillRoundedRectangle (starBadge, 4.0f);
                            g.setColour (Palette::readableOn (Palette::yellow));
                            fitText (g, language->T ("★まずここ", "★START HERE"), starBadge.toNearestInt().reduced (2, 0), juce::Justification::centred, 11.0f, true);
                        }
                    }
                    else
                    {
                        // ● マット・具体表記モード：完全水平・均一なマット枠台座（光・グラデーション一切なし）
                        g.setColour (Palette::bgTop.withAlpha (0.65f));
                        g.fillRoundedRectangle (cellF, 6.0f);
                        g.setColour (kOn ? accents[i].withAlpha (0.85f) : Palette::panelLn.withAlpha (0.55f));
                        g.drawRoundedRectangle (cellF.reduced (0.5f), 6.0f, kOn ? 1.5f : 1.0f);
                    }
                }
            }
            else if (oceanStarTheme())
            {
                // ✦ 風景・季節コレクション専用：4基のノブを結ぶ軌道と世界観別エフェクト（水紋・紅葉・雪・星雲・朝日）
                auto body = r.reduced ((i == 1) ? 12 : 10).withTrimmedTop (120);
                const int cw = body.getWidth() / 4;
                const int dy[4] = { (accessMode == 2) ? 0 : 10, (accessMode == 2) ? 0 : -4, (accessMode == 2) ? 0 : -4, (accessMode == 2) ? 0 : 10 };
                juce::Path arcOrbit;
                for (int kIdx = 0; kIdx < 4; ++kIdx)
                {
                    const float kx = (float) (body.getX() + kIdx * cw + cw / 2);
                    const float ky = (float) (body.getY() + 24 + (body.getHeight() - 46) / 2 + dy[kIdx]);
                    if (kIdx == 0) arcOrbit.startNewSubPath (kx, ky);
                    else           arcOrbit.lineTo (kx, ky);

                    const float haloR = (i == 1) ? 42.0f : 36.0f;
                    const bool kOn = (kEff[kIdx] > 0.02f);
                    const juce::Colour kCol = (kDir[kIdx] < 0) ? accents[i].interpolatedWith (Palette::ice, 0.35f)
                                                               : accents[i].interpolatedWith (Palette::yellow, 0.35f);
                    if (kOn)
                    {
                        g.setGradientFill (juce::ColourGradient (kCol.withAlpha (0.28f + 0.22f * kEff[kIdx]), kx, ky - haloR,
                                                                 Palette::mirrorBot.withAlpha (0.34f), kx, ky + haloR, false));
                        g.fillEllipse (kx - haloR, ky - haloR, haloR * 2.0f, haloR * 2.0f);
                        g.setColour (kCol.withAlpha (0.72f + 0.25f * kEff[kIdx]));
                        g.drawEllipse (kx - haloR, ky - haloR, haloR * 2.0f, haloR * 2.0f, 1.5f);
                        // 効いているノブの外周に広がる音響波紋リング
                        g.setColour (kCol.withAlpha (0.36f * kEff[kIdx]));
                        g.drawEllipse (kx - haloR - 4.5f, ky - haloR - 4.5f, (haloR + 4.5f) * 2.0f, (haloR + 4.5f) * 2.0f, 1.1f);
                    }
                    else
                    {
                        // 待機中（0% / -80dB / 0dB）は静かなスリープ台座
                        g.setColour (Palette::bgTop.darker (0.45f).withAlpha (0.38f));
                        g.fillEllipse (kx - haloR, ky - haloR, haloR * 2.0f, haloR * 2.0f);
                        g.setColour (Palette::panelLn.withAlpha (0.28f));
                        g.drawEllipse (kx - haloR, ky - haloR, haloR * 2.0f, haloR * 2.0f, 0.9f);
                    }
                    if (accessMode == 2 && kIdx == 0)
                    {
                        const auto cellF = juce::Rectangle<int> (body.getX(), body.getY(), cw, body.getHeight()).reduced (3, 1).toFloat();
                        const juce::Rectangle<float> starBadge (cellF.getX() + 6.0f, cellF.getY() + 2.5f, cellF.getWidth() - 12.0f, 14.5f);
                        g.setColour (Palette::yellow);
                        g.fillRoundedRectangle (starBadge, 4.0f);
                        g.setColour (Palette::readableOn (Palette::yellow));
                        fitText (g, language->T ("★まずここ", "★START HERE"), starBadge.toNearestInt().reduced (2, 0), juce::Justification::centred, 11.0f, true);
                    }
                }
                g.setColour (Palette::metalHi.withAlpha (0.45f));
                g.strokePath (arcOrbit, juce::PathStrokeType (1.2f));
                for (int kIdx = 0; kIdx < 3; ++kIdx)
                {
                    const float mx = (float) (body.getX() + (kIdx + 1) * cw);
                    const float my = (float) (body.getY() + 24 + (body.getHeight() - 46) / 2 + (dy[kIdx] + dy[kIdx + 1]) / 2);
                    if (themeMode == 15)
                        ThemePainter::drawWaterDroplet (g, mx, my, 4.8f, Palette::ice, 0.88f);
                    else if (themeMode == 17)
                    {
                        if (kIdx % 2 == 0)
                            ThemePainter::drawMapleLeaf (g, mx, my, 6.2f, 0.4f, juce::Colour (0xffe11d48), 0.86f);
                        else
                            ThemePainter::drawSnowCrystal (g, mx, my, 5.4f, 0.2f, juce::Colour (0xffe0f2fe), 0.86f);
                    }
                    else
                        drawSparkle4 (mx, my, 4.4f, Palette::metalHi.withAlpha (0.82f));
                }
            }
            else
            {
                const bool softPedestal = knobInnerArtOn && (isLiverStyle || isYuruStyle || pastelTheme());
                if (i == 0 || i == 2)
                {
                    auto body = r.reduced (14).withTrimmedTop (122);
                    const int heroW = body.getWidth() * 51 / 100;
                    const auto heroRect = body.removeFromLeft (heroW).reduced (2).toFloat();
                    body.removeFromLeft (6);
                    const bool heroOn = (kEff[0] > 0.02f);

                    if (! knobInnerArtOn)
                    {
                        // Clean Pro-Studio Pedestal: 光輪や24本スパークル針を排し、端正な円形リセスと細い仕切り線のみで整列
                        const float hcx = heroRect.getCentreX(), hcy = heroRect.getCentreY() - 6.0f;
                        const float hRad = juce::jmin (heroRect.getWidth(), heroRect.getHeight()) * 0.42f;
                        g.setColour (Palette::panel2.withAlpha (0.55f));
                        g.fillEllipse (hcx - hRad, hcy - hRad, hRad * 2.0f, hRad * 2.0f);
                        g.setColour (heroOn ? accents[i].withAlpha (0.55f) : Palette::panelLn);
                        g.drawEllipse (hcx - hRad, hcy - hRad, hRad * 2.0f, hRad * 2.0f, 1.0f);

                        const float divX = heroRect.getRight() + 3.0f;
                        g.setColour (Palette::panelLn.withAlpha (0.75f));
                        g.drawLine (divX, heroRect.getY() + 10.0f, divX, heroRect.getBottom() - 10.0f, 1.0f);

                        const int satH = body.getHeight() / 3;
                        for (int s = 0; s < 3; ++s)
                        {
                            const bool satOn = (kEff[s + 1] > 0.02f);
                            const auto satR = juce::Rectangle<int> (body.getX(), body.getY() + s * satH, body.getWidth(), satH).reduced (2, 2).toFloat();
                            if (s > 0)
                            {
                                const float lineY = (float) (body.getY() + s * satH);
                                g.setColour (Palette::panelLn.withAlpha (0.65f));
                                g.drawLine (satR.getX() + 6.0f, lineY, satR.getRight() - 6.0f, lineY, 1.0f);
                            }
                            g.setColour (satOn ? accents[i] : Palette::panelLn);
                            g.fillRoundedRectangle (satR.getX() + 2.5f, satR.getCentreY() - 8.0f, 2.5f, 16.0f, 1.25f);
                        }
                    }
                    else if (softPedestal)
                    {
                        // ♥🍰 プレストチーク・サテンクッション台座＆貴金属リム（効いている時は華やかに発光）
                        g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (heroOn ? (0.26f + 0.16f * kEff[0]) : 0.08f), heroRect.getX(), heroRect.getY(),
                                                                 Palette::panel2.withAlpha (0.84f), heroRect.getCentreX(), heroRect.getBottom(), false));
                        g.fillRoundedRectangle (heroRect, 16.0f);
                        g.setColour (isLiverStyle ? Palette::metalMid.withAlpha (heroOn ? 0.95f : 0.45f) : accents[i].withAlpha (heroOn ? 0.72f : 0.28f));
                        g.drawRoundedRectangle (heroRect.reduced (0.8f), 16.0f, heroOn ? 1.8f : 1.1f);
                        g.setColour ((themeMode == 11) ? Palette::metalHi.withAlpha (0.35f) : juce::Colours::white.withAlpha (0.80f));
                        g.drawRoundedRectangle (heroRect.reduced (3.0f), 13.5f, 1.0f);

                        const int satH = body.getHeight() / 3;
                        for (int s = 0; s < 3; ++s)
                        {
                            const bool satOn = (kEff[s + 1] > 0.02f);
                            const auto satR = juce::Rectangle<int> (body.getX(), body.getY() + s * satH, body.getWidth(), satH).reduced (2, 3).toFloat();
                            g.setGradientFill (juce::ColourGradient (
                                satOn ? accents[i].withAlpha (0.22f + 0.14f * kEff[s + 1])
                                      : (nightTheme() ? Palette::panel2.darker (0.15f).withAlpha (0.68f) : Palette::panel2.withAlpha (0.68f)),
                                satR.getX(), satR.getY(),
                                Palette::panel2.withAlpha (0.88f), satR.getX(), satR.getBottom(), false));
                            g.fillRoundedRectangle (satR, 12.0f);
                            g.setColour (satOn ? accents[i].withAlpha (0.85f)
                                               : (isLiverStyle ? Palette::metalMid.withAlpha (0.38f) : Palette::panelLn.withAlpha (0.45f)));
                            g.drawRoundedRectangle (satR, 12.0f, satOn ? 1.6f : 1.0f);
                            drawHeartShape (satR.getX() + 6.5f, satR.getCentreY(), 3.8f,
                                            satOn ? accents[i].withAlpha (0.95f) : Palette::inkSoft.withAlpha (0.35f));
                        }
                    }
                    else
                    {
                        // ★ フラッグシップ・オープンガラス設計（入れ子の四角い枠線を完全撤廃し、円形アストロラーベ花火光輪と極細光仕切り線でノブを浮遊配置）
                        const float hcx = heroRect.getCentreX(), hcy = heroRect.getCentreY() - 6.0f;
                        const float hRad = juce::jmin (heroRect.getWidth(), heroRect.getHeight()) * 0.44f;
                        const juce::Colour heroGlow = accents[i].interpolatedWith (Palette::yellow, 0.42f);
                        g.setGradientFill (juce::ColourGradient (heroGlow.withAlpha (heroOn ? (0.30f + 0.14f * kEff[0]) : 0.16f), hcx, hcy,
                                                                 heroGlow.withAlpha (0.0f), hcx + hRad * 1.28f, hcy, true));
                        g.fillEllipse (hcx - hRad * 1.28f, hcy - hRad * 1.28f, hRad * 2.56f, hRad * 2.56f);
                        g.setColour (Palette::metalHi.interpolatedWith (accents[i], 0.42f).withAlpha (heroOn ? 0.50f : 0.24f));
                        g.drawEllipse (hcx - hRad * 0.94f, hcy - hRad * 0.94f, hRad * 1.88f, hRad * 1.88f, 0.95f);
                        g.setColour (heroGlow.withAlpha (heroOn ? 0.26f : 0.12f));
                        g.drawEllipse (hcx - hRad * 1.06f, hcy - hRad * 1.06f, hRad * 2.12f, hRad * 2.12f, 0.75f);
                        for (int deg = 0; deg < 24; ++deg)
                        {
                            const float da = (float) deg * juce::MathConstants<float>::twoPi / 24.0f;
                            const bool isCard = (deg % 6 == 0);
                            const bool isMaj  = (deg % 2 == 0);
                            const float r0 = hRad * 0.95f, r1 = hRad * (isCard ? 1.12f : (isMaj ? 1.05f : 1.01f));
                            g.setColour ((isCard ? Palette::yellow : Palette::metalHi).withAlpha (heroOn ? (isCard ? 0.68f : 0.38f) : 0.18f));
                            g.drawLine (hcx + r0 * std::cos (da), hcy + r0 * std::sin (da),
                                        hcx + r1 * std::cos (da), hcy + r1 * std::sin (da), isCard ? 1.3f : 0.85f);
                            if (isCard && heroOn)
                                drawSparkle4 (hcx + (r1 + 2.5f) * std::cos (da), hcy + (r1 + 2.5f) * std::sin (da), 3.4f, Palette::metalHi);
                        }

                        // 主役ノブ区画と右3連サテライト区画を隔てる極細の光学ヘアライン仕切り
                        const float divX = heroRect.getRight() + 3.0f;
                        g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (0.0f), divX, heroRect.getY() + 8.0f,
                                                                 accents[i].interpolatedWith (Palette::metalHi, 0.45f).withAlpha (0.34f), divX, heroRect.getCentreY(), false));
                        g.drawLine (divX, heroRect.getY() + 8.0f, divX, heroRect.getCentreY(), 1.0f);
                        g.setGradientFill (juce::ColourGradient (accents[i].interpolatedWith (Palette::metalHi, 0.45f).withAlpha (0.34f), divX, heroRect.getCentreY(),
                                                                 accents[i].withAlpha (0.0f), divX, heroRect.getBottom() - 8.0f, false));
                        g.drawLine (divX, heroRect.getCentreY(), divX, heroRect.getBottom() - 8.0f, 1.0f);

                        // 右側: 3連サテライトノブ（四角い箱を排し、極細の水平光学ヘアラインと左端ジュエル・ライトバーのみで上品に整列）
                        const int satH = body.getHeight() / 3;
                        for (int s = 0; s < 3; ++s)
                        {
                            const bool satOn = (kEff[s + 1] > 0.02f);
                            const auto satR = juce::Rectangle<int> (body.getX(), body.getY() + s * satH, body.getWidth(), satH).reduced (2, 2).toFloat();
                            if (satOn)
                            {
                                const float scx = satR.getX() + 34.0f, scy = satR.getCentreY();
                                const float sRad = satR.getHeight() * 0.46f;
                                g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (0.20f + 0.10f * kEff[s + 1]), scx, scy,
                                                                         accents[i].withAlpha (0.0f), scx + sRad, scy, true));
                                g.fillEllipse (scx - sRad, scy - sRad, sRad * 2.0f, sRad * 2.0f);
                            }
                            if (s > 0)
                            {
                                const float lineY = (float) (body.getY() + s * satH);
                                g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (0.0f), satR.getX() + 6.0f, lineY,
                                                                         Palette::metalMid.interpolatedWith (accents[i], 0.45f).withAlpha (0.28f), satR.getCentreX(), lineY, false));
                                g.drawLine (satR.getX() + 6.0f, lineY, satR.getRight() - 6.0f, lineY, 0.85f);
                            }

                            // 左端のランタンジュエル・ライトパイプドット
                            const juce::Colour barC = satOn ? accents[i].brighter (0.25f) : accents[i].interpolatedWith (Palette::metalHi, 0.40f);
                            g.setColour (barC.withAlpha (satOn ? 0.90f : 0.42f));
                            g.fillRoundedRectangle (satR.getX() + 2.5f, satR.getCentreY() - 9.0f, satOn ? 2.8f : 2.0f, 18.0f, 1.2f);
                        }
                    }
                }
                else if (i == 1)
                {
                    // 中央下 Card 1: 4連ノブ整列（標準スタジオUI時は端正なヘアライン仕切りのみ、装飾ON時は天球コンジット軌道）
                    auto body = r.reduced (12).withTrimmedTop (122);
                    const int wHero = body.getWidth() * 27 / 100;
                    const int wSub  = (body.getWidth() - wHero * 2) / 2;
                    const int ws[4] = { wHero, wSub, wHero, wSub };
                    const bool isH[4] = { true, false, true, false };
                    int cx = body.getX();
                    if (knobInnerArtOn)
                    {
                        g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (0.0f), (float) body.getX() + 18.0f, (float) (body.getCentreY() + 8),
                                                                 Palette::yellow.withAlpha (0.38f), (float) body.getCentreX(), (float) (body.getCentreY() + 8), false));
                        g.drawHorizontalLine (body.getCentreY() + 8, (float) body.getX() + 18.0f, (float) body.getRight() - 18.0f);
                    }
                    for (int kIdx = 0; kIdx < 4; ++kIdx)
                    {
                        const bool kOn = (kEff[kIdx] > 0.02f);
                        const auto hr = juce::Rectangle<int> (cx, body.getY(), ws[kIdx], body.getHeight()).reduced (3, 2).toFloat();
                        if (! knobInnerArtOn)
                        {
                            if (isH[kIdx])
                            {
                                const float kcx = hr.getCentreX(), kcy = hr.getCentreY() - 4.0f;
                                const float kRad = juce::jmin (hr.getWidth(), hr.getHeight()) * 0.41f;
                                g.setColour (Palette::panel2.withAlpha (0.50f));
                                g.fillEllipse (kcx - kRad, kcy - kRad, kRad * 2.0f, kRad * 2.0f);
                                g.setColour (kOn ? accents[i].withAlpha (0.55f) : Palette::panelLn);
                                g.drawEllipse (kcx - kRad, kcy - kRad, kRad * 2.0f, kRad * 2.0f, 1.0f);
                            }
                            if (kIdx > 0)
                            {
                                const float vx = (float) cx;
                                g.setColour (Palette::panelLn.withAlpha (0.65f));
                                g.drawLine (vx, hr.getY() + 16.0f, vx, hr.getBottom() - 16.0f, 1.0f);
                            }
                        }
                        else if (softPedestal)
                        {
                            if (isH[kIdx])
                            {
                                g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (kOn ? 0.22f : 0.08f), hr.getX(), hr.getY(),
                                                                         accents[i].interpolatedWith (Palette::yellow, 0.35f).withAlpha (kOn ? 0.26f : 0.12f), hr.getCentreX(), hr.getBottom(), false));
                                g.fillRoundedRectangle (hr, 15.0f);
                                g.setColour (Palette::metalMid.withAlpha (kOn ? 0.90f : 0.45f));
                                g.drawRoundedRectangle (hr.reduced (0.5f), 15.0f, kOn ? 1.5f : 1.0f);
                            }
                        }
                        else
                        {
                            const float kcx = hr.getCentreX(), kcy = hr.getCentreY() + (isH[kIdx] ? -4.0f : 4.0f);
                            const float kRad = juce::jmin (hr.getWidth(), hr.getHeight()) * (isH[kIdx] ? 0.44f : 0.38f);
                            const juce::Colour kGlow = accents[i].interpolatedWith (Palette::yellow, isH[kIdx] ? 0.42f : 0.25f);
                            g.setGradientFill (juce::ColourGradient (kGlow.withAlpha (kOn ? (isH[kIdx] ? 0.26f : 0.18f) : 0.10f), kcx, kcy,
                                                                     kGlow.withAlpha (0.0f), kcx + kRad * 1.22f, kcy, true));
                            g.fillEllipse (kcx - kRad * 1.22f, kcy - kRad * 1.22f, kRad * 2.44f, kRad * 2.44f);
                            if (isH[kIdx])
                            {
                                g.setColour (Palette::metalHi.interpolatedWith (accents[i], 0.45f).withAlpha (kOn ? 0.42f : 0.20f));
                                g.drawEllipse (kcx - kRad * 0.94f, kcy - kRad * 0.94f, kRad * 1.88f, kRad * 1.88f, 0.85f);
                            }
                            if (kIdx > 0)
                            {
                                const float vx = (float) cx;
                                g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (0.0f), vx, hr.getY() + 14.0f,
                                                                         Palette::metalMid.withAlpha (0.22f), vx, hr.getCentreY(), false));
                                g.drawLine (vx, hr.getY() + 14.0f, vx, hr.getBottom() - 14.0f, 0.8f);
                            }
                        }
                        cx += ws[kIdx];
                    }
                }
            }
        }

        // ♥ V-LIVER STAGE 配置では装飾アートON時のみ背後に貴金属の五線譜とカメオ装飾＋効いているノブのオーラハローを添える
        if (knobInnerArtOn && overviewLayoutMode == 1 && ! effLite && (accessMode == 0 || accessMode == 2))
        {
            g.setColour ((isLiverStyle ? Palette::metalMid : accents[i]).withAlpha (0.22f));
            const int staffY = r.getY() + 190;
            for (int sl = 0; sl < 5; ++sl)
                g.drawHorizontalLine (staffY + sl * 9, (float) r.getX() + 14.0f, (float) r.getRight() - 14.0f);
            for (int n = 0; n < 4; ++n)
            {
                const float nx = (float) r.getX() + 56.0f + (float) n * ((float) (r.getWidth() - 112) / 3.0f);
                const float ny = (float) staffY + (float) ((n + i) % 4) * 9.0f;
                const bool kOn = (kEff[n] > 0.02f);
                if (kOn)
                {
                    const auto sb = cardKnobs[i][n]->slider.getBounds().toFloat();
                    const float scx = sb.getCentreX(), scy = sb.getCentreY() - 10.0f;
                    g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (0.26f * kEff[n]), scx, scy,
                                                             accents[i].withAlpha (0.0f), scx + 42.0f, scy, true));
                    g.fillEllipse (scx - 42.0f, scy - 42.0f, 84.0f, 84.0f);
                }
                g.setColour (accents[i].withAlpha (kOn ? 0.55f : 0.25f));
                g.fillEllipse (nx - 4.2f, ny - 3.2f, 8.4f, 6.4f);
                g.drawLine (nx + 3.6f, ny, nx + 3.6f, ny - 16.0f, 1.4f);
                g.drawLine (nx + 3.6f, ny - 16.0f, nx + 9.0f, ny - 12.5f, 1.4f);
                if (n % 2 == 0)
                    drawHeartShape (nx + 24.0f, (float) staffY - 6.0f, 4.8f, accents[i].withAlpha (kOn ? 0.65f : 0.30f));
                else
                    drawSparkle4 (nx + 24.0f, (float) staffY + 42.0f, 4.8f, Palette::metalMid.withAlpha (kOn ? 0.80f : 0.45f));
            }
        }
        else if (knobInnerArtOn && overviewLayoutMode >= 2 && ! effLite && (accessMode == 0 || accessMode == 2))
        {
            for (int n = 0; n < 4; ++n)
            {
                const auto sb = cardKnobs[i][n]->slider.getBounds().toFloat();
                const float scx = sb.getCentreX(), scy = sb.getCentreY() - 10.0f;
                const float rad = juce::jmin (sb.getWidth(), sb.getHeight()) * 0.44f;
                if (kEff[n] > 0.02f)
                {
                    g.setGradientFill (juce::ColourGradient (accents[i].withAlpha (0.24f * kEff[n]), scx, scy,
                                                             accents[i].withAlpha (0.0f), scx + rad, scy, true));
                    g.fillEllipse (scx - rad, scy - rad, rad * 2.0f, rad * 2.0f);
                }
            }
        }

    }

    // パステル・ライバーテーマではぷにぐじマスコットとジュースサーバーも総合画面に優しく添える（装飾アートON時のみ）
    if (! effLite && knobInnerArtOn)
    {
        if (staticPass && pastelTheme() && kawaiiMascot.isValid())
        {
            const float mh = 180.0f;
            const float mw = mh * (float) kawaiiMascot.getWidth() / (float) juce::jmax (1, kawaiiMascot.getHeight());
            g.setOpacity (nightTheme() ? 0.14f : 0.18f);
            g.drawImage (kawaiiMascot,
                         juce::Rectangle<float> ((float) getWidth() - mw - 72.0f, (float) getHeight() - mh - 14.0f, mw, mh));
            g.setOpacity (1.0f);
        }
        if (staticPass && juiceTheme())
            drawJuiceServer (g);
    }

    // ★ 指が太い人・タッチ操作対応：現在「🎯 ワンタップ微調整ドック」の操作対象になっているツマミのラベル下に
    //   洗練されたオプティカル・フォーカスアンダーラインを描画（不自然な四隅カギ括弧を廃止）
    if (! staticPass)
    {
        Knob* const targetK = (lastTouchedKnob != nullptr && lastTouchedKnob->slider.isVisible()) ? lastTouchedKnob : &presenceK;
        if (targetK != nullptr && targetK->label.isVisible() && g.clipRegionIntersects (targetK->label.getBounds().expanded (6)))
        {
            const auto lb = targetK->label.getBounds().toFloat();
            const float barW = juce::jmin (44.0f, lb.getWidth() * 0.56f);
            const float bx0  = lb.getCentreX() - barW * 0.5f;
            const float by   = lb.getBottom() - 1.5f;
            g.setGradientFill (juce::ColourGradient (Palette::ice.withAlpha (0.0f), bx0, by,
                                                     Palette::yellow.withAlpha (0.85f), lb.getCentreX(), by, false));
            g.fillRoundedRectangle (bx0, by - 0.8f, barW * 0.5f, 1.6f, 0.8f);
            g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.85f), lb.getCentreX(), by,
                                                     Palette::ice.withAlpha (0.0f), bx0 + barW, by, false));
            g.fillRoundedRectangle (lb.getCentreX(), by - 0.8f, barW * 0.5f, 1.6f, 0.8f);
        }
    }

    if (g.clipRegionIntersects (overviewHelp.expanded (6)))
    {
        const float rad = (accessMode == 3) ? 6.0f : 10.0f;
        if (staticPass)
        {
            if (knobInnerArtOn && themeMode == 0 && accessMode == 0 && ! liteMode)
            {
                const auto hf = overviewHelp.toFloat();
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff071026).withAlpha (0.92f), hf.getX(), hf.getY(),
                                                         juce::Colour (0xff030714).withAlpha (0.96f), hf.getX(), hf.getBottom(), false));
                g.fillRoundedRectangle (hf, 12.0f);
                g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.16f), hf.getCentreX(), hf.getBottom(),
                                                         Palette::yellow.withAlpha (0.0f),  hf.getCentreX(), hf.getY(), false));
                g.fillRoundedRectangle (hf, 12.0f);
                g.setColour (Palette::metalMid.withAlpha (0.64f));
                g.drawRoundedRectangle (hf.reduced (0.5f), 12.0f, 1.15f);
            }
            else
            {
                const auto hf = overviewHelp.toFloat();
                g.setColour ((knobInnerArtOn ? Palette::panel2 : Palette::panel).withMultipliedAlpha (cardAlpha));
                g.fillRoundedRectangle (hf, 11.0f);
                g.setColour (Palette::panelLn);
                g.drawRoundedRectangle (hf.reduced (0.5f), 11.0f, 1.0f);
            }

            // 微調整ドック＆ライブSEパッドの整理トレイ枠（ごちゃつきを防ぎ2ブロックに整頓）
            const bool lightDock = (! nightTheme()) && Palette::panel.getPerceivedBrightness() > 0.55f;
            if (! fineTargetRect.isEmpty() && ! fineResetRect.isEmpty())
            {
                const auto fineTray = fineTargetRect.getUnion (fineResetRect).expanded (4, 3).toFloat();
                g.setColour (lightDock ? Palette::panel2.darker (0.05f).withAlpha (0.82f)
                                       : Palette::bgBot.withAlpha (0.58f));
                g.fillRoundedRectangle (fineTray, rad + 2.0f);
                g.setColour (lightDock ? Palette::panelLn.darker (0.14f) : Palette::panelLn.withAlpha (0.52f));
                g.drawRoundedRectangle (fineTray, rad + 2.0f, 1.0f);
            }
            const auto lastSeRect = ! customSeRects[3].isEmpty() ? customSeRects[3] : liveSeRects[3];
            if (! chorusPillRect.isEmpty() && ! lastSeRect.isEmpty())
            {
                const auto seTray = chorusPillRect.getUnion (lastSeRect).expanded (4, 3).toFloat();
                g.setColour (lightDock ? Palette::panel2.darker (0.05f).withAlpha (0.82f)
                                       : Palette::bgBot.withAlpha (0.58f));
                g.fillRoundedRectangle (seTray, rad + 2.0f);
                g.setColour (lightDock ? Palette::panelLn.darker (0.14f) : Palette::panelLn.withAlpha (0.52f));
                g.drawRoundedRectangle (seTray, rad + 2.0f, 1.0f);
            }

            if (! fineMinusRect.isEmpty())
            {
                const auto mf = fineMinusRect.toFloat();
                g.setColour (lightDock ? Palette::panel.brighter (0.04f) : (knobInnerArtOn ? Palette::bgTop.darker (0.35f).withAlpha (0.92f) : Palette::panel2));
                g.fillRoundedRectangle (mf, rad);
                g.setColour (! knobInnerArtOn ? (lightDock ? Palette::panelLn.darker (0.14f) : Palette::panelLn)
                                              : (lightDock ? Palette::ice.darker (0.10f) : Palette::ice.withAlpha (0.78f)));
                g.drawRoundedRectangle (mf.reduced (0.5f), rad, 1.1f);
                g.setColour (Palette::ink);
                g.fillRoundedRectangle (mf.getCentreX() - 8.0f, mf.getCentreY() - 1.6f, 16.0f, 3.2f, 1.5f);
            }
            if (! finePlusRect.isEmpty())
            {
                const auto pf = finePlusRect.toFloat();
                g.setColour (lightDock ? Palette::panel.brighter (0.04f) : (knobInnerArtOn ? Palette::bgTop.darker (0.35f).withAlpha (0.92f) : Palette::panel2));
                g.fillRoundedRectangle (pf, rad);
                g.setColour (! knobInnerArtOn ? (lightDock ? Palette::panelLn.darker (0.14f) : Palette::panelLn)
                                              : (lightDock ? Palette::yellowDk : Palette::yellow.withAlpha (0.85f)));
                g.drawRoundedRectangle (pf.reduced (0.5f), rad, 1.1f);
                g.setColour (! knobInnerArtOn ? Palette::ink : (lightDock ? Palette::yellowDk : Palette::yellow));
                g.fillRoundedRectangle (pf.getCentreX() - 8.0f, pf.getCentreY() - 1.6f, 16.0f, 3.2f, 1.5f);
                g.fillRoundedRectangle (pf.getCentreX() - 1.6f, pf.getCentreY() - 8.0f, 3.2f, 16.0f, 1.5f);
            }
            if (! fineResetRect.isEmpty())
            {
                const auto rf = fineResetRect.toFloat();
                g.setColour (lightDock ? Palette::panel.brighter (0.04f) : (knobInnerArtOn ? Palette::bgTop.darker (0.35f).withAlpha (0.92f) : Palette::panel2));
                g.fillRoundedRectangle (rf, rad);
                g.setColour (! knobInnerArtOn ? (lightDock ? Palette::panelLn.darker (0.14f) : Palette::panelLn)
                                              : (lightDock ? Palette::salmon.darker (0.12f) : Palette::salmon.withAlpha (0.82f)));
                g.drawRoundedRectangle (rf.reduced (0.5f), rad, 1.1f);
                g.setColour (! knobInnerArtOn ? (lightDock ? Palette::ink : Palette::inkSoft.interpolatedWith (Palette::ink, 0.72f)) : Palette::ink);
                fitText (g, language->T ("初期値", "INIT"),
                         fineResetRect.reduced (4, 0), juce::Justification::centred, 14.0f, true);
            }
        }
        else
        {
            const bool lightDock = (! nightTheme()) && Palette::panel.getPerceivedBrightness() > 0.55f;
           #if VOCALGZZIO_TRIAL
            const auto defaultHint = language->T ("体験版：60秒ごとに0.6秒だけ音量が下がります。中央の丸や4本のバーで声の温かさ・芯・明るさ・広がりを調整できます。操作部にカーソルを合わせると説明が表示されます。", "Trial: sound dips for 0.6s every 60s. Use the orb or four bars for warmth, focus, air and stereo space. Hover over a control for help.");
           #else
            const auto defaultHint = language->T ("中央の丸や4本のバーで、声の温かさ・芯・明るさ・広がりを調整できます。操作部にカーソルを合わせると使い方が表示されます。「押して原音と比較」で効果を聴き比べてください。", "Use the orb or four bars for warmth, focus, air and stereo space. Hover over a control for help, and hold Compare to hear the unprocessed input.");
           #endif
            const bool showTempHint = (dnMsgTicks > 0 && infoText.isNotEmpty()) || overviewHint.isNotEmpty();
            if (showTempHint || padSlotCurrRect.isEmpty())
            {
                const auto hint = dnMsgTicks > 0 && infoText.isNotEmpty() ? infoText
                                : overviewHint.isNotEmpty() ? overviewHint : defaultHint;
                g.setColour (Palette::inkSoft.interpolatedWith (Palette::ink, 0.68f));
                g.setFont (GzzioLnF::uiFont (16.0f * juce::jlimit (1.0f, 1.20f, fontScale / 1.5f), false));
                g.drawFittedText (hint, overviewHelp.reduced (14, 5).withTrimmedRight (fineTargetRect.isEmpty() ? 0 : 798), juce::Justification::centredLeft, 2, 0.90f);
            }
            else
            {
                // ---- 🎮 PS / Switch / Xbox ワイヤレスコントローラー歌唱ライブドック（マウスでもクリック操作可能！） ----
                auto drawPadBtn = [&] (juce::Rectangle<int> br, bool active, juce::Colour col, const juce::String& label, float fontSz = 12.8f)
                {
                    if (br.isEmpty()) return;
                    const auto bf = br.toFloat();
                    g.setColour (active ? (lightDock ? col : col.withAlpha (0.36f))
                                        : (lightDock ? Palette::panel.brighter (0.04f) : Palette::bgBot.withAlpha (0.88f)));
                    g.fillRoundedRectangle (bf, rad);
                    g.setColour (active ? (lightDock ? col.darker (0.28f) : col)
                                        : (lightDock ? Palette::panelLn.darker (0.16f) : Palette::panelLn.withAlpha (0.72f)));
                    g.drawRoundedRectangle (bf.reduced (0.5f), rad, active ? 1.8f : 1.0f);
                    g.setColour (active ? (lightDock ? Palette::readableOn (col) : Palette::ink)
                                        : Palette::ink);
                    fitText (g, label, br.reduced (4, 0), juce::Justification::centred, fontSz, active || lightDock);
                };

                const int slot = processor.getPadTargetSlot();
                const bool hasPadDock = curGamepadState.connected;
                const int wahPct = juce::roundToInt (processor.getPadWahAmount() * 100.0f);
                const int volPct = juce::roundToInt (processor.getOutputVolumePct());
                const int revPct = juce::roundToInt (processor.apvts.getRawParameterValue ("revmix")->load());
                const int hrmPct = juce::roundToInt (processor.apvts.getRawParameterValue ("jn_mix")->load());
                const juce::String pfx = hasPadDock ? "L2/R2 " : "";
                const juce::String slotTxt = (slot == 0)
                    ? (pfx + language->T ("表現:音量 ", "EXP:VOL ") + juce::String (volPct) + "%")
                    : (slot == 1)
                        ? (pfx + language->T ("表現:ワウ ", "EXP:WAH ") + juce::String (wahPct) + "%")
                        : (slot == 2)
                            ? (pfx + language->T ("表現:残響 ", "EXP:REV ") + juce::String (revPct) + "%")
                            : (pfx + language->T ("表現:ハモリ ", "EXP:HARM ") + juce::String (hrmPct) + "%");
                const juce::Colour slotCol = (slot == 0) ? Palette::green
                                           : (slot == 1) ? Palette::yellow
                                           : (slot == 2) ? Palette::ice
                                                         : Palette::salmon;

                drawPadBtn (padSlotPrevRect, false, Palette::blue, juce::String::fromUTF8 (hasPadDock ? "◀L1" : "◀"), 12.2f);
                drawPadBtn (padSlotCurrRect, true,  slotCol, slotTxt, 13.0f);
                drawPadBtn (padSlotNextRect, false, Palette::blue, juce::String::fromUTF8 (hasPadDock ? "R1▶" : "▶"), 12.2f);

                drawPadBtn (padAmbRect,     processor.getPadAmbientActive(),      Palette::blue,
                            hasPadDock ? language->T ("↑アンビエント", "↑Ambient") : language->T ("幻想残響", "Ambient"), 12.2f);
                drawPadBtn (padRewriteRect, processor.getPadRewriteDelayActive(), Palette::yellow,
                            hasPadDock ? language->T ("→刻みディレイ", "→Stutter DLY") : language->T ("刻みディレイ", "Stutter DLY"), 12.2f);
                drawPadBtn (padPingPongRect, processor.getPadPingPongActive(),    Palette::ice,
                            hasPadDock ? language->T ("←ピンポンL⇄R", "←Ping-Pong") : language->T ("左右ピンポン", "Ping-Pong"), 12.2f);
                drawPadBtn (padL3LockRect,  processor.getPadL3Locked(),           Palette::green,
                            processor.getPadL3Locked() ? language->T ("質感:固定", "LOCKED")
                                                       : (hasPadDock ? language->T ("L3:確定", "L3:SET") : language->T ("質感固定", "LOCK")), 12.2f);
            }

            // ---- ★ 指が太い人・タッチ操作対応：「ワンタップ微調整ドック (ターゲット)」描画 ----
            Knob* const targetK = (lastTouchedKnob != nullptr && lastTouchedKnob->slider.isVisible()) ? lastTouchedKnob : &presenceK;
            if (! fineTargetRect.isEmpty() && targetK != nullptr)
            {
                const auto tf = fineTargetRect.toFloat();
                const juce::String kName = targetK->label.getText().trim();
                const juce::String kVal  = targetK->slider.getTextFromValue (targetK->slider.getValue()).trim();
                const auto tgtBg  = lightDock ? Palette::panel.brighter (0.04f) : Palette::bgBot.withAlpha (0.88f);
                const auto tgtAcc = knobInnerArtOn ? Palette::ice : Palette::blue;
                g.setColour (tgtBg);
                g.fillRoundedRectangle (tf, rad);
                g.setColour (lightDock ? tgtAcc.darker (0.14f) : tgtAcc.withAlpha (0.68f));
                g.drawRoundedRectangle (tf.reduced (0.5f), rad, 1.15f);
                g.setColour (Palette::accentOn (tgtAcc, tgtBg, 4.5f));
                fitText (g, kName, fineTargetRect.withHeight (19).reduced (5, 0).translated (0, 1),
                         juce::Justification::centred, 14.0f, true);
                g.setColour (Palette::ink);
                fitText (g, kVal, fineTargetRect.withTrimmedTop (18).reduced (5, 0),
                         juce::Justification::centred, 14.5f, true);
            }

            // ---- v5.0/v5.1: フッター右デッキ「サビ演出 / サビ自動」＋「4種ライブSEポン出しパッド」描画 ----
            if (! chorusPillRect.isEmpty())
            {
                const auto cf = chorusPillRect.toFloat();
                const bool cManual = processor.getChorusBoostMode();
                const bool cAuto   = processor.getAutoChorusMode();
                const bool cTrig   = cAuto && processor.isAutoChorusTriggered();
                const bool cOn     = cManual || cAuto;
                const auto pillCol = cManual ? Palette::salmon
                                   : cTrig   ? Palette::green
                                   : cAuto   ? Palette::ice
                                             : Palette::panelLn;
                g.setColour (cOn ? (lightDock ? pillCol : pillCol.withAlpha (0.34f))
                                 : (lightDock ? Palette::panel.brighter (0.04f) : Palette::bgTop.darker (0.35f).withAlpha (0.88f)));
                g.fillRoundedRectangle (cf, rad);
                g.setColour (cOn ? (lightDock ? pillCol.darker (0.28f) : pillCol)
                                 : (lightDock ? Palette::panelLn.darker (0.18f) : Palette::panelLn.withAlpha (0.75f)));
                g.drawRoundedRectangle (cf.reduced (0.5f), rad, cOn ? 1.8f : 1.1f);
                g.setColour (cOn ? (lightDock ? Palette::readableOn (pillCol) : Palette::ink)
                                 : (lightDock ? Palette::ink : Palette::inkSoft));
                const juce::String cTxt = cManual
                    ? language->T ("サビ演出:ON", "CHORUS:ON")
                    : cAuto
                        ? (cTrig ? language->T ("サビ自動:ON", "AUTO:ON") : language->T ("サビ自動", "AUTO"))
                        : language->T ("サビ演出", "CHORUS");
                fitText (g, cTxt,
                         chorusPillRect.reduced (4, 0), juce::Justification::centred, 14.0f, true);
            }
            static const char* const kSeShortJa[4] = { "拍手", "キラ", "ドラム", "ベル" };
            static const char* const kSeShortEn[4] = { "CLAP", "GLOW", "ROLL",   "BELL" };
            const int activeSe = processor.getActiveLiveSe();
            for (int s = 0; s < 4; ++s)
            {
                const auto& sr = liveSeRects[(size_t) s];
                if (! sr.isEmpty())
                {
                    const auto sf = sr.toFloat();
                    const bool sOn = (activeSe == s);
                    if (sOn && ! liteMode)
                    {
                        gzzio::horology_celestial::LiveSePadHorologyVisualizer::drawSePadEmblem (
                            g, sf.withWidth (juce::jmin (sf.getHeight(), 22.0f)).reduced (2.0f), s, true, 0.85f);
                    }
                    g.setColour (sOn ? (lightDock ? Palette::yellow : Palette::yellow.withAlpha (0.34f))
                                     : (lightDock ? Palette::panel.brighter (0.04f) : Palette::bgTop.darker (0.35f).withAlpha (0.88f)));
                    g.fillRoundedRectangle (sf, rad);
                    g.setColour (sOn ? (lightDock ? Palette::yellow.darker (0.28f) : Palette::yellow)
                                     : (lightDock ? Palette::panelLn.darker (0.18f) : Palette::panelLn.withAlpha (0.70f)));
                    g.drawRoundedRectangle (sf.reduced (0.5f), rad, sOn ? 1.8f : 1.0f);
                    g.setColour (sOn ? (lightDock ? Palette::readableOn (Palette::yellow) : Palette::yellow) : Palette::ink);
                    fitText (g, language->T (kSeShortJa[s], kSeShortEn[s]),
                             sr.reduced (4, 0), juce::Justification::centred, 14.0f, sOn || lightDock);
                }

                const auto& cr = customSeRects[(size_t) s];
                if (! cr.isEmpty())
                {
                    const auto cf = cr.toFloat();
                    const bool loaded = processor.hasCustomSeLoaded (s);
                    const bool cOn    = (activeSe == 4 + s);
                    const auto borderCol = cOn    ? (lightDock ? Palette::yellow.darker (0.28f) : Palette::yellow)
                                         : loaded ? (lightDock ? Palette::ice.darker (0.18f) : Palette::ice.withAlpha (0.80f))
                                                  : (lightDock ? Palette::panelLn.darker (0.14f) : Palette::panelLn.withAlpha (0.55f));
                    g.setColour (cOn ? (lightDock ? Palette::yellow : Palette::yellow.withAlpha (0.34f))
                                     : loaded ? (lightDock ? Palette::panel.interpolatedWith (Palette::ice, 0.18f) : Palette::ice.withAlpha (0.16f))
                                              : (lightDock ? Palette::panel2.brighter (0.02f) : Palette::bgTop.darker (0.40f).withAlpha (0.84f)));
                    g.fillRoundedRectangle (cf, rad);
                    g.setColour (borderCol);
                    g.drawRoundedRectangle (cf.reduced (0.5f), rad, cOn ? 1.8f : 1.0f);
                    g.setColour (cOn ? (lightDock ? Palette::readableOn (Palette::yellow) : Palette::yellow)
                                     : loaded ? Palette::ink
                                              : (lightDock ? Palette::ink.withAlpha (0.84f) : Palette::inkSoft));
                    juce::String cLabel;
                    if (loaded)
                    {
                        auto t = processor.getCustomSeTitle (s);
                        if (t.length() > 5)
                            t = t.substring (0, 5) + "..";
                        cLabel = "[" + juce::String (s + 1) + "] " + t;
                    }
                    else
                    {
                        cLabel = language->T ("+音源 ", "+SE ") + juce::String (s + 1);
                    }
                    fitText (g, cLabel, cr.reduced (4, 0), juce::Justification::centred, 14.0f, cOn || loaded || lightDock);
                }
            }
        }
    }
    }; // end runPass

    OverviewBackdropKey wantKey {
        getWidth(), getHeight(), themeMode, overviewLayoutMode, accessMode,
        processor.getLegacyVersionId(), themePainter.getActiveSeasonIndex(),
        effectiveLiteMode(), language->english, knobInnerArtOn,
        overviewSectionPower[0].getToggleState(),
        overviewSectionPower[1].getToggleState(),
        overviewSectionPower[2].getToggleState()
    };
    wantKey.langId = getGlobalLanguageId();
    if (! overviewBackdropCache.isValid() || ! (overviewBackdropKey == wantKey))
    {
        overviewBackdropKey = wantKey;
        overviewBackdropCache = juce::Image (juce::Image::ARGB,
                                             juce::jmax (1, getWidth()),
                                             juce::jmax (1, getHeight()),
                                             true);
        juce::Graphics bgG (overviewBackdropCache);
        runPass (bgG, true);
    }
    const auto clipBlit = dstG.getClipBounds().getIntersection (juce::Rectangle<int> (0, 0, overviewBackdropCache.getWidth(), overviewBackdropCache.getHeight()));
    if (! clipBlit.isEmpty())
        dstG.drawImage (overviewBackdropCache,
                        clipBlit.getX(), clipBlit.getY(), clipBlit.getWidth(), clipBlit.getHeight(),
                        clipBlit.getX(), clipBlit.getY(), clipBlit.getWidth(), clipBlit.getHeight(), false);
    runPass (dstG, false);
}

//==============================================================================
// v6.1.0: VIVID TACTILE STUDIO × 5 REFERENCE MIX × FOUR SEASONS PANORAMIC DECK
//==============================================================================
void VocalGzzioContent::showVividToast (const juce::String& msg, juce::Colour col)
{
    vividToastText    = msg;
    vividToastCol     = col;
    const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
    const juce::uint32 leadMs = isShowing() ? 35u : 320u;
    vividToastStartMs = (nowMs > leadMs + 2u) ? (nowMs - leadMs) : 1u;
    overviewHint      = msg;
    repaint();
}

void VocalGzzioContent::triggerVividRipple (juce::Point<int> pt, juce::Colour col)
{
    vividRipplePt      = pt.toFloat();
    vividRippleCol     = col;
    vividRippleStartMs = juce::Time::getMillisecondCounter();
    if (vividRippleStartMs == 0) vividRippleStartMs = 1;
}

void VocalGzzioContent::applyReferenceMixPresetByIndex (int refIdx, bool showToast)
{
    if (refIdx < 0 || refIdx >= gzzio::kNumRefMixPresets)
        return;

    const auto& rm = gzzio::kRefMixPresets[refIdx];
    gzzio::applyRefMixPreset (refIdx, [this] (const char* id, float realVal)
    {
        if (auto* p = processor.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (realVal));
            p->endChangeGesture();
        }
    });
    processor.setJpopPolishMode (rm.jpopPolish);
    processor.setSyncroomLiveMode (rm.syncroomOn);
    if (rm.syncroomOn)
        processor.setSyncroomGuardMode (rm.syncGuardMode);
    processor.setBnSpecialMode (rm.bnModeOn);
    processor.setUiStateProperty ("ui_ref_mix_preset", refIdx + 1);
    vividActiveRefMix = refIdx;
    vividActiveScene  = (refIdx == 1) ? 1 : 0;
    vividCoolWarmPos  = juce::jlimit (0.0f, 1.0f, 0.50f + (rm.warmth - 18.0f) * 0.011f - (rm.silk - 54.0f) * 0.005f);
    overviewBackdropKey.w = 0;
    syncArgonOrbFromParams();
    syncQuickAssistButtons();

    if (showToast)
    {
        const juce::String title = juce::String::fromUTF8 (language->english ? rm.nameEn : rm.name);
        showVividToast (title + language->T (" を適用しました", " applied"),
                        rm.bnModeOn ? juce::Colour (0xfffbbf24) : juce::Colour (0xfff97316));
    }
    else
    {
        repaint();
    }
}

void VocalGzzioContent::resizedVividHeroOverview()
{
    const int w = getWidth();
    themePainter.setBounds (getLocalBounds());
    overviewBackdropKey.w   = 0;
    vividPaletteBtnRect     = {};
    vividKeyPillRect        = {};
    vividWaveCapsuleRect    = {};
    vividAcousticStageRect  = {};
    vividSyncroomPillRect   = {};
    vividAutoMcPillRect     = {};
    vividAntiHowlPillRect   = {};
    vividBnModePillRect     = {};
    vividOpenMainRect       = {};
    vividOpenEasyRect       = {};
    vividOpenYuruRect       = {};
    vividAccessBtnRect      = {};
    vividOpenCarbonRect     = {};
    vividOpenDetailRect     = {};
    vividTopMuteRect        = {};
    vividTopLiteRect        = {};
    vividTopLangRect        = {};
    for (auto& r : vividRefMixPillRects) r = {};

    if (themeMode == 2)
    {
        // 日本の四季4選 パノラマUI配置（★統一5画面ナビ＆🔇消音・⚡軽量・🌐10言語・👁大字/色弱統合）
        vividBrandVerRect   = { 20, 14, 212, 38 };
        vividBnModePillRect = { 236, 18, 108, 32 };
        vividPaletteBtnRect = { 348, 18, 114, 32 };
        vividKeyPillRect    = { 466, 18,  96, 32 };
        overviewKeyPillRect = vividKeyPillRect;

        int wx = 566;
        const int pillWs[5] = { 62, 62, 64, 64, 68 };
        vividWorldPillRects[1] = { wx, 18, pillWs[0], 32 }; wx += pillWs[0] + 3;
        vividWorldPillRects[2] = { wx, 18, pillWs[1], 32 }; wx += pillWs[1] + 3;
        vividWorldPillRects[3] = { wx, 18, pillWs[2], 32 }; wx += pillWs[2] + 3;
        vividWorldPillRects[4] = { wx, 18, pillWs[3], 32 }; wx += pillWs[3] + 4;
        vividWorldPillRects[0] = { wx, 18, pillWs[4], 32 }; wx += pillWs[4] + 5;

        vividTopMuteRect    = { wx, 18, 56, 32 }; wx += 56 + 3;
        vividTopLiteRect    = { wx, 18, 54, 32 }; wx += 54 + 3;
        vividTopLangRect    = { wx, 18, 48, 32 }; wx += 48 + 3;
        vividAccessBtnRect  = { wx, 18, 66, 32 }; wx += 66 + 5;

        vividOpenMainRect   = { wx, 18, 72, 32 }; wx += 72 + 3;
        vividOpenEasyRect   = { wx, 18, 82, 32 }; wx += 82 + 3;
        vividOpenYuruRect   = { wx, 18, 86, 32 }; wx += 86 + 3;
        vividOpenCarbonRect = { wx, 18, 72, 32 }; wx += 72 + 3;
        vividOpenDetailRect = { wx, 18, juce::jmax (74, w - 20 - wx), 32 };
        sizePopBtn.setBounds (vividAccessBtnRect);

        vividWedgeRect          = { 1396, 78, 154, 784 };
        vividWheelRect          = { 1450, 128, 46, 668 };
        vividControlHitRects[4] = vividWedgeRect;

        vividControlHitRects[1] = { 62,  570, 224, 224 };
        vividControlHitRects[0] = { 318, 590, 186, 204 };
        vividLearnNoiseRect     = { 442, 572, 98,  28  };

        int rx = 600;
        for (int r = 0; r < 4; ++r)
        {
            vividRockerRects[(size_t) r] = { rx, 574, 146, 44 };
            rx += 146 + 10;
        }
        vividAutoSetupRect = { rx, 574, 136, 44 };

        vividCoolWarmTrackRect  = { 716, 650, 622, 34 };
        vividControlHitRects[2] = { 596, 638, 756, 56 };
        vividControlHitRects[3] = { 596, 718, 756, 56 };

        vividL2ArcRect            = {};
        vividR2ArcRect            = {};
        vividL1BtnRect            = { 40,  818, 68,  38 };
        vividCarouselCardRects[0] = {};
        vividCarouselCardRects[1] = { 114, 816, 210, 42 };
        vividCarouselCardRects[2] = {};
        vividR1BtnRect            = { 330, 818, 68,  38 };

        int ax = 414;
        const int aw = (1374 - ax - 6 * 6) / 7;
        for (int i = 0; i < 7; ++i)
        {
            vividActionBtnRects[(size_t) i] = { ax, 818, aw, 38 };
            ax += aw + 6;
        }
    }
    else
    {
        // =====================================================================
        // ★ v8.0.0 OBSIDIAN ACOUSTIC CONSOLE / 🌸 ゆるふわパティスリー共通 12px 建築グリッド配置 (1582 x 892)
        //   上部バーの5連テーマ混雑を『🎨 テーマ・四季 ▼』1ボタンへ統合し、全ボタンの視認性と余白を大幅拡大！
        // =====================================================================
        const int uiEraNow = processor.getActiveUiEra();
        const bool isV611BackNum = (processor.getLegacyVersionId() > 0 && uiEraNow == 610);

        vividBrandVerRect = { 24, 14, 192, 38 };

        vividWorldPillRects[0] = { 224, 18, 126, 30 };
        for (int i = 1; i < 5; ++i)
            vividWorldPillRects[(size_t) i] = {};

        int rx = 362;
        for (int r = 0; r < 4; ++r)
        {
            vividRockerRects[(size_t) r] = { rx, 18, 82, 30 };
            rx += 82 + 3;
        }

        vividAutoSetupRect  = { 708, 16, 114, 34 };

        vividTopMuteRect    = { 832,  18, 66, 30 };
        vividTopLiteRect    = { 901,  18, 62, 30 };
        vividTopLangRect    = { 966,  18, 54, 30 };
        vividAccessBtnRect  = { 1023, 18, 74, 30 };
        sizePopBtn.setBounds (vividAccessBtnRect);

        // ★ 統一5画面ナビゲーションスイッチャー（x = 1106..1556, (1148,32) / (1220,32) / (1320,32) 完全維持！）
        vividOpenMainRect   = { 1110, 18, 76, 30 };
        vividOpenEasyRect   = { 1188, 18, 86, 30 };
        vividOpenYuruRect   = { 1276, 18, 92, 30 };
        vividOpenCarbonRect = { 1370, 18, 86, 30 };
        vividOpenDetailRect = { 1458, 18, 94, 30 };

        vividPaletteBtnRect = { 28, 60, 154, 54 };
        int mx = 190;
        const int mixW = 142, mixGap = 6;
        for (int m = 0; m < 6; ++m)
        {
            vividRefMixPillRects[(size_t) m] = { mx, 60, mixW, 54 };
            mx += mixW + mixGap;
        }
        const int activeSlot = (vividActiveRefMix == 6) ? 5 : vividActiveRefMix;
        if (activeSlot >= 0 && activeSlot < 6 && vividRefMixSlideX < 0.0f)
            vividRefMixSlideX = (float) vividRefMixPillRects[(size_t) activeSlot].getX();

        vividKeyPillRect     = { 1082, 60, 174, 54 };
        overviewKeyPillRect  = vividKeyPillRect;
        vividWaveCapsuleRect = { 1264, 60, 290, 54 };

        if (isV611BackNum)
        {
            vividAcousticStageRect  = {};
            const int modY = 126, modH = 546;
            vividLearnNoiseRect     = { 216, modY + 7, 92, 22 };
            vividControlHitRects[0] = { 28,  modY + 34, 290, modH - 34 };
            vividControlHitRects[1] = { 330, modY,      290, modH };
            vividCoolWarmTrackRect  = { 650, modY + 340, 254, 38 };
            vividControlHitRects[2] = { 632, modY,      290, modH };
            vividControlHitRects[3] = { 934, modY,      290, modH };
        }
        else
        {
            vividAcousticStageRect  = { 28, 126, 1196, 224 };
            const bool hasV630Hud   = (uiEraNow >= 630);
            const bool hasV640Hud   = (uiEraNow >= 640);
            const bool hasV660Hud   = (uiEraNow >= 660);
            if (hasV640Hud)
            {
                vividSyncroomPillRect = { 189, 140, 146, 22 };
                vividAutoMcPillRect   = { 340, 140, 126, 22 };
                vividAntiHowlPillRect = { 471, 140, 156, 22 };
                if (hasV660Hud)
                    vividBnModePillRect = { 632, 140, 124, 22 };
            }
            else if (hasV630Hud)
            {
                vividSyncroomPillRect = { 226, 140, 178, 22 };
                vividAutoMcPillRect   = { 410, 140, 156, 22 };
            }
            const int modY = 362, modH = 310;
            vividLearnNoiseRect     = { 216, modY + 7, 92, 22 };
            vividControlHitRects[0] = { 28,  modY + 34, 290, modH - 34 };
            vividControlHitRects[1] = { 330, modY,      290, modH };
            vividCoolWarmTrackRect  = { 650, modY + 174, 254, 34 };
            vividControlHitRects[2] = { 632, modY,      290, modH };
            vividControlHitRects[3] = { 934, modY,      290, modH };
        }

        vividWedgeRect          = { 1252, 174, 134, 430 };
        vividWheelRect          = { 1396, 174, 142, 430 };
        vividControlHitRects[4] = { 1236, 126, 318, 546 };

        vividL2ArcRect            = { 44,   698, 214, 98 };
        vividR2ArcRect            = { 1324, 698, 214, 98 };
        vividL1BtnRect            = { 280,  720, 74,  54 };
        vividCarouselCardRects[0] = { 364,  710, 206, 74 };
        vividCarouselCardRects[1] = { 582,  700, 418, 94 };
        vividGamepadMapRect       = { 862,  706, 130, 24 };
        vividCarouselCardRects[2] = { 1012, 710, 206, 74 };
        vividR1BtnRect            = { 1228, 720, 74,  54 };

        int ax = 46;
        const int aw = 206, agap = 8;
        for (int i = 0; i < 7; ++i)
        {
            vividActionBtnRects[(size_t) i] = { ax, 812, aw, 50 };
            ax += aw + agap;
        }
    }
}

void VocalGzzioContent::paintVividHeroOverview (juce::Graphics& dstG)
{
    const bool isSeasons   = (themeMode == 2);
    const bool isYuru      = (themeMode == 1 || themeMode == 8);
    const bool isYuruNight = (themeMode == 8);
    const bool isHiCon     = (accessMode == 1);
    const bool isGuide     = (accessMode == 2);
    const bool isCud       = (accessMode == 3);
    const bool isYuruDay   = (themeMode == 1 && ! isHiCon && ! isCud);
    const int  pastelMode  = (! isYuru || isHiCon || isCud) ? 0 : (isYuruNight ? 2 : 1);

    GzzioLnF::setUseKawaiiFont (isYuru && (accessMode == 0 || accessMode == 2) && getGlobalLanguageId() <= 1);
    const int w = getWidth(), h = getHeight();
    const int seasonIdx = themePainter.getActiveSeasonIndex();
    const bool en = language->english;
    const int uiEraNow = processor.getActiveUiEra();
    const bool isV611BackNum = (! isSeasons && processor.getLegacyVersionId() > 0 && uiEraNow == 610);

    const float vividFontMult = juce::jlimit (1.0f, 1.34f, (fontScale / 1.5f) * (isHiCon ? 1.18f : 1.0f));
    const bool bnModeActive = (uiEraNow >= 660) && processor.getBnSpecialMode();

    OverviewBackdropKey wantKey {
        w, h, themeMode, overviewLayoutMode, accessMode,
        processor.getLegacyVersionId(), seasonIdx,
        liteMode, en, knobInnerArtOn,
        false, false, false
    };
    wantKey.fontPct = juce::roundToInt (fontScale * 100.0f);
    wantKey.bnMode  = bnModeActive;
    wantKey.langId  = getGlobalLanguageId();
    if (! overviewBackdropCache.isValid() || ! (overviewBackdropKey == wantKey))
    {
        overviewBackdropKey = wantKey;
        overviewBackdropCache = juce::Image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
        juce::Graphics bg (overviewBackdropCache);

        if (isSeasons)
        {
            const auto& master = ThemePainter::getSeasonMasterImage (seasonIdx);
            if (master.isValid())
            {
                bg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                bg.drawImage (master, juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h),
                              juce::RectanglePlacement::fillDestination);
            }
            else
            {
                bg.fillAll (juce::Colour (0xff101824));
            }
            bg.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.58f), 0.0f, 0.0f,
                                                      juce::Colours::transparentBlack, 0.0f, 84.0f, false));
            bg.fillRect (0, 0, w, 84);
        }
        else if (isYuru && ! isHiCon && ! isCud)
        {
            // ★ v7.0.0『🌸 ゆるふわ』パステル・パティスリー完全復活（水彩玉ボケ＋苺ミルククリーム筐体＋右上さくらんぼディスペンサー）
            themePainter.setBounds (getLocalBounds());
            if (! (! effectiveLiteMode() && themePainter.paint (bg)))
            {
                bg.setGradientFill (juce::ColourGradient (Palette::bgTop, 0.0f, 0.0f, Palette::bgBot, 0.0f, (float) h, false));
                bg.fillRect (getLocalBounds());
            }

            const juce::Rectangle<float> chassis (10.0f, 6.0f, (float) w - 20.0f, (float) h - 12.0f);
            bg.setColour ((isYuruNight ? juce::Colour (0xff181526) : juce::Colour (0xfffffaf5)).withAlpha (0.86f));
            bg.fillRoundedRectangle (chassis, 18.0f);
            bg.setColour (isYuruNight ? juce::Colour (0xff4c466e) : juce::Colour (0xffe5b8a8));
            bg.drawRoundedRectangle (chassis.reduced (0.6f), 18.0f, 1.5f);

            vg_vivid::drawPastelRecessedDock (bg, { 220.0f,  15.0f, 134.0f, 36.0f }, isYuruNight, 10.0f);
            vg_vivid::drawPastelRecessedDock (bg, { 358.0f,  15.0f, 344.0f, 36.0f }, isYuruNight, 10.0f);
            vg_vivid::drawPastelRecessedDock (bg, { 828.0f,  15.0f, 273.0f, 36.0f }, isYuruNight, 10.0f);
            vg_vivid::drawPastelRecessedDock (bg, { 1106.0f, 15.0f, 450.0f, 36.0f }, isYuruNight, 10.0f);

            bg.setColour (isYuruNight ? juce::Colour (0xff3c3658) : juce::Colour (0xffe6c2b3));
            bg.drawHorizontalLine (55, 28.0f, (float) w - 28.0f);

            const juce::Font hdrTitleF = GzzioLnF::uiFont (17.8f * juce::jmin (1.28f, vividFontMult), true);
            const juce::Font hdrSubF   = GzzioLnF::uiFont (13.6f * juce::jmin (1.26f, vividFontMult), true);
            const float modTop = isV611BackNum ? 126.0f : 362.0f;
            const float modH   = isV611BackNum ? 546.0f : 310.0f;

            vg_vivid::drawPastelModuleFrame (bg, { 28.0f,  modTop, 290.0f, modH }, Palette::green,
                                             "01", language->T ("クリーン", "CLEAN"),
                                             isGuide ? language->T ("★STEP 1", "STEP 1") : "",
                                             hdrTitleF, hdrSubF, isYuruNight, true);
            vg_vivid::drawPastelModuleFrame (bg, { 330.0f, modTop, 290.0f, modH }, Palette::salmon,
                                             "02", language->T ("声の抜け", "CLARITY"),
                                             isGuide ? language->T ("★STEP 2", "STEP 2") : language->T ("3.4kHz 抜け", "3.4kHz FOCUS"),
                                             hdrTitleF, hdrSubF, isYuruNight, true);
            vg_vivid::drawPastelModuleFrame (bg, { 632.0f, modTop, 290.0f, modH }, Palette::yellow,
                                             "03", language->T ("声色トーン", "VOICE TONE"),
                                             isGuide ? language->T ("★STEP 2", "STEP 2") : language->T ("寒暖バランス", "COOL / WARM"),
                                             hdrTitleF, hdrSubF, isYuruNight, true);
            vg_vivid::drawPastelModuleFrame (bg, { 934.0f, modTop, 290.0f, modH }, Palette::blue,
                                             "04", language->T ("ひろがり（残響）", "3D SPACE"),
                                             isGuide ? language->T ("★STEP 3", "STEP 3") : language->T ("立体余韻", "VOCAL POCKET"),
                                             hdrTitleF, hdrSubF, isYuruNight, true);
            vg_vivid::drawPastelModuleFrame (bg, { 1236.0f, 126.0f, 318.0f, 546.0f }, Palette::salmon,
                                             "OUT", language->T ("声の大きさ", "MASTER LEVEL"),
                                             isGuide ? language->T ("★STEP 3", "STEP 3") : language->T ("最終音量", "STUDIO FADER"),
                                             hdrTitleF, hdrSubF, isYuruNight, true);

            vg_vivid::drawPastelBay (bg, { 28.0f, 684.0f, 1526.0f, 192.0f }, isYuruNight, 15.0f);
            vg_vivid::drawPastelRecessedDock (bg, { 270.0f, 696.0f, 1042.0f, 102.0f }, isYuruNight, 12.0f);
        }
        else
        {
            bg.fillAll (isHiCon ? juce::Colour (0xff030508) : juce::Colour (0xff05070b));
            const juce::Rectangle<float> chassis (10.0f, 6.0f, (float) w - 20.0f, (float) h - 12.0f);
            bg.setGradientFill (juce::ColourGradient (isHiCon ? juce::Colour (0xff080d16) : juce::Colour (0xff101520), chassis.getX(), chassis.getY(),
                                                      isHiCon ? juce::Colour (0xff05080e) : juce::Colour (0xff0a0d14), chassis.getX(), chassis.getBottom(), false));
            bg.fillRoundedRectangle (chassis, 16.0f);
            bg.setColour (isHiCon ? juce::Colour (0xff94a3b8) : juce::Colour (0xff242e42));
            bg.drawRoundedRectangle (chassis.reduced (0.5f), 16.0f, isHiCon ? 1.8f : 1.2f);
            bg.setColour (juce::Colours::white.withAlpha (0.07f));
            bg.drawHorizontalLine (7, 28.0f, (float) w - 28.0f);

            vg_vivid::drawCornerScrew (bg, { 20.0f,          16.0f });
            vg_vivid::drawCornerScrew (bg, { (float) w - 20.0f, 16.0f });
            vg_vivid::drawCornerScrew (bg, { 20.0f,          (float) h - 16.0f });
            vg_vivid::drawCornerScrew (bg, { (float) w - 20.0f, (float) h - 16.0f });

            vg_vivid::drawRecessedDock (bg, { 220.0f,  15.0f, 134.0f, 36.0f }, 9.0f);
            vg_vivid::drawRecessedDock (bg, { 358.0f,  15.0f, 344.0f, 36.0f }, 9.0f);
            vg_vivid::drawRecessedDock (bg, { 828.0f,  15.0f, 273.0f, 36.0f }, 9.0f);
            vg_vivid::drawRecessedDock (bg, { 1106.0f, 15.0f, 450.0f, 36.0f }, 9.0f);

            bg.setColour (isHiCon ? juce::Colour (0xff475569) : juce::Colour (0xff1a2232));
            bg.drawHorizontalLine (55, 28.0f, (float) w - 28.0f);

            const juce::Font hdrTitleF = GzzioLnF::uiFont (17.8f * juce::jmin (1.28f, vividFontMult), true);
            const juce::Font hdrSubF   = GzzioLnF::uiFont (13.6f * juce::jmin (1.26f, vividFontMult), true);
            const float modTop = isV611BackNum ? 126.0f : 362.0f;
            const float modH   = isV611BackNum ? 546.0f : 310.0f;

            const juce::Colour m1Col  = isCud ? juce::Colour (0xff56b4e9) : juce::Colour (0xff10e89e);
            const juce::Colour m2Col  = isCud ? juce::Colour (0xfff0e442) : juce::Colour (0xff00d8ff);
            const juce::Colour m3Col  = isCud ? juce::Colour (0xffe69f00) : juce::Colour (0xffff8a2a);
            const juce::Colour m4Col  = isCud ? juce::Colour (0xffcc79a7) : juce::Colour (0xffa78bfa);
            const juce::Colour outCol = isCud ? juce::Colour (0xfff0e442) : juce::Colour (0xffff9f1c);

            vg_vivid::drawHardwareModuleFrame (bg, { 28.0f,  modTop, 290.0f, modH }, m1Col,
                                               "01", language->T ("クリーン", "CLEAN"),
                                               isGuide ? language->T ("★STEP 1", "STEP 1") : "",
                                               hdrTitleF, hdrSubF, true, accessMode);
            vg_vivid::drawHardwareModuleFrame (bg, { 330.0f, modTop, 290.0f, modH }, m2Col,
                                               "02", language->T ("声の抜け", "CLARITY"),
                                               isGuide ? language->T ("★STEP 2", "STEP 2") : language->T ("3.4kHz 抜け", "3.4kHz FOCUS"),
                                               hdrTitleF, hdrSubF, true, accessMode);
            vg_vivid::drawHardwareModuleFrame (bg, { 632.0f, modTop, 290.0f, modH }, m3Col,
                                               "03", language->T ("声色トーン", "VOICE TONE"),
                                               isGuide ? language->T ("★STEP 2", "STEP 2") : language->T ("寒暖バランス", "COOL / WARM"),
                                               hdrTitleF, hdrSubF, true, accessMode);
            vg_vivid::drawHardwareModuleFrame (bg, { 934.0f, modTop, 290.0f, modH }, m4Col,
                                               "04", language->T ("ひろがり（残響）", "3D SPACE"),
                                               isGuide ? language->T ("★STEP 3", "STEP 3") : language->T ("立体余韻", "VOCAL POCKET"),
                                               hdrTitleF, hdrSubF, true, accessMode);

            vg_vivid::drawHardwareModuleFrame (bg, { 1236.0f, 126.0f, 318.0f, 546.0f }, outCol,
                                               "OUT", language->T ("声の大きさ", "MASTER LEVEL"),
                                               isGuide ? language->T ("★STEP 3", "STEP 3") : language->T ("最終音量", "STUDIO FADER"),
                                               hdrTitleF, hdrSubF, true, accessMode);

            vg_vivid::drawObsidianBay (bg, { 28.0f, 684.0f, 1526.0f, 192.0f }, 14.0f);
            if (isHiCon)
            {
                bg.setColour (juce::Colour (0xff64748b));
                bg.drawRoundedRectangle (juce::Rectangle<float> (28.0f, 684.0f, 1526.0f, 192.0f).reduced (0.8f), 14.0f, 1.6f);
            }
            vg_vivid::drawRecessedDock (bg, { 270.0f, 696.0f, 1042.0f, 102.0f }, 12.0f);
        }
    }
    const auto clipBlit = dstG.getClipBounds().getIntersection (juce::Rectangle<int> (0, 0, overviewBackdropCache.getWidth(), overviewBackdropCache.getHeight()));
    if (! clipBlit.isEmpty())
        dstG.drawImage (overviewBackdropCache,
                        clipBlit.getX(), clipBlit.getY(), clipBlit.getWidth(), clipBlit.getHeight(),
                        clipBlit.getX(), clipBlit.getY(), clipBlit.getWidth(), clipBlit.getHeight(), false);

    auto& g = dstG;
    const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
    auto rawVal = [this] (const char* id, float fallback = 0.0f) -> float
    {
        if (auto* v = processor.apvts.getRawParameterValue (id))
            return v->load();
        return fallback;
    };
    const float cleanNorm    = juce::jlimit (0.0f, 1.0f, rawVal ("denoise", 28.0f) / 100.0f);
    const float presDb       = rawVal ("presence", 1.5f);
    const float presNorm     = juce::jlimit (0.0f, 1.0f, (presDb + 6.0f) / 15.0f);
    const float warmthPct    = rawVal ("drive", 15.0f);
    const float silkPct      = rawVal ("argon_silk", 54.0f);
    const float velvetPct    = rawVal ("argon_velvet", 28.0f);
    const float coolWarmNorm = (vividDragging == 2)
                             ? vividCoolWarmPos
                             : juce::jlimit (0.0f, 1.0f, 0.50f + (warmthPct - 18.0f) * 0.011f - (silkPct - 54.0f) * 0.005f);
    const float spaceNorm    = juce::jlimit (0.0f, 1.0f, rawVal ("revmix", 24.0f) / 65.0f);
    const float outVolPct    = processor.getOutputVolumePct();
    const float volNorm      = juce::jlimit (0.0f, 1.0f, outVolPct / 160.0f);
    const float inGainLin    = processor.getInputLevel();
    const float inDb         = juce::Decibels::gainToDecibels (inGainLin, -60.0f);
    const float outDb        = juce::Decibels::gainToDecibels (processor.getOutputLevel(), -60.0f);
    const float liveLevel01  = juce::jlimit (0.0f, 1.0f, (outDb + 54.0f) / 52.0f);

    const bool harmonyOn     = (rawVal ("jn_on") > 0.5f) && (rawVal ("mod_henshin", 1.0f) > 0.5f);
    const bool monMuteOn     = processor.isStandalone() ? processor.getMonitorMute() : processor.compareBypass.load();
    const bool coughMuted    = processor.getCoughMute();
    const bool chorusOn      = processor.getChorusBoostMode() || processor.getAutoChorusMode();
    const bool compareOn     = processor.compareBypass.load();
    const bool ambOn         = processor.getPadAmbientActive();
    const bool rewriteOn     = processor.getPadRewriteDelayActive();
    const bool pingPongOn    = processor.getPadPingPongActive();
    const bool isLearning    = processor.isDenoiseLearning();
    const bool isAutoRunning = processor.isAutoSetupRunning() || (easyComboPhase != 0);

    const int curKey   = juce::jlimit (0, 11, (int) std::lround (rawVal ("at_key", 0.0f)));
    const int curScale = juce::jlimit (0, 8,  (int) std::lround (rawVal ("at_scale", 0.0f)));
    static const char* const kKeyNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char* const kScShort[9]   = { "", " Maj", " Min", " HMin", " PMaj", " PMin", " Blu", " Dor", " Mix" };
    const juce::String keyValueOnly = (curScale == 0)
        ? language->T ("半音階 ▼", "Chromatic ▼")
        : (juce::String (kKeyNames[curKey]) + kScShort[curScale] + juce::String::fromUTF8 (" ▼"));
    const juce::String keyPillText = language->T ("曲キー: ", "Key: ") + keyValueOnly;

    const float autoProg01 = isAutoRunning
        ? std::fmod ((float) (nowMs - vividAutoStartMs) / 10000.0f, 1.0f)
        : (padStartHoldTicks > 0 ? juce::jlimit (0.0f, 1.0f, (float) padStartHoldTicks / 10.0f) : 0.0f);
    const float autoDone01 = (! isAutoRunning && vividAutoDoneMs != 0 && (nowMs - vividAutoDoneMs) < 1700)
        ? juce::jlimit (0.0f, 1.0f, 1.0f - (float) (nowMs - vividAutoDoneMs) / 1700.0f) : 0.0f;

    const float learnProg01 = isLearning
        ? std::fmod ((float) (nowMs - vividLearnStartMs) / 3500.0f, 1.0f)
        : (padSelectHoldTicks > 0 ? juce::jlimit (0.0f, 1.0f, (float) padSelectHoldTicks / 10.0f) : 0.0f);
    const float learnDone01 = (! isLearning && vividLearnDoneMs != 0 && (nowMs - vividLearnDoneMs) < 1700)
        ? juce::jlimit (0.0f, 1.0f, 1.0f - (float) (nowMs - vividLearnDoneMs) / 1700.0f) : 0.0f;

    float shakePx = 0.0f;
    if (vividShakeStartMs != 0 && (nowMs - vividShakeStartMs) < 420)
    {
        const float st = (float) (nowMs - vividShakeStartMs) / 420.0f;
        shakePx = std::sin (st * juce::MathConstants<float>::twoPi * 3.5f) * (1.0f - st) * 6.5f;
    }

    auto drawCrispText = [&] (const juce::String& txt, juce::Rectangle<int> r, float px, juce::Colour col, bool bold = true,
                              juce::Justification just = juce::Justification::centred, bool onDarkBadge = false)
    {
        const float scaledPx = juce::jmax (12.0f, px) * vividFontMult;
        juce::Colour resolved = col;
        if (isHiCon && col.getPerceivedBrightness() < 0.72f)
        {
            resolved = juce::Colours::white;
        }
        else if (isYuruDay && ! onDarkBadge)
        {
            if (col.getSaturation() < 0.22f && col.getPerceivedBrightness() > 0.68f)
                resolved = juce::Colour (0xff361d17);
            else if (col.getPerceivedBrightness() > 0.56f)
                resolved = Palette::accentOn (col, juce::Colour (0xfffff7f0), 4.8f);
        }
        g.setColour (resolved);
        g.setFont (GzzioLnF::fitFont (GzzioLnF::uiFont (scaledPx, bold), txt, juce::jmax (8, r.getWidth() - 4)));
        g.drawText (txt, r, just, false);
    };

    float toastVis = 0.0f;
    if (vividToastStartMs != 0)
    {
        const juce::uint32 dt = nowMs - vividToastStartMs;
        if (dt < 220)       toastVis = (float) dt / 220.0f;
        else if (dt < 1950) toastVis = 1.0f;
        else if (dt < 2450) toastVis = 1.0f - (float) (dt - 1950) / 500.0f;
    }

    auto drawWorldPills = [&] ()
    {
        if (! isSeasons && vividWorldPillRects[1].isEmpty() && ! vividWorldPillRects[0].isEmpty())
        {
            // v8.0.0: 統合『🎨 テーマ・四季 ▼』セレクター（5ボタンの窮屈な並びを1つの洗練されたメニューピルへ統合）
            const auto& pr = vividWorldPillRects[0];
            const auto pf = pr.toFloat();
            const juce::Colour thCol = isYuru ? (isYuruNight ? juce::Colour (0xffc084fc) : Palette::salmon)
                                              : juce::Colour (0xffff8a2a);
            if (isYuruDay)
            {
                g.setColour (juce::Colour (0xfffffaf6));
                g.fillRoundedRectangle (pf, 6.5f);
                g.setColour (juce::Colour (0xffdfb5a4));
                g.drawRoundedRectangle (pf.reduced (0.5f), 6.5f, 1.1f);
            }
            else
            {
                g.setColour (juce::Colour (0xff1a2234));
                g.fillRoundedRectangle (pf, 6.5f);
                g.setColour (thCol.withAlpha (0.78f));
                g.drawRoundedRectangle (pf.reduced (0.5f), 6.5f, 1.2f);
            }
            const juce::String thLbl = isYuru
                ? (isYuruNight ? language->T ("🌙 ゆる夜・四季▼", "🌙 Berry / Theme▼")
                               : language->T ("🌸 苺カフェ・四季▼", "🌸 Pastel / Theme▼"))
                : language->T ("🎨 背景・四季 ▼", "🎨 Theme / View ▼");
            drawCrispText (thLbl, pr.reduced (4, 0), 13.6f,
                           isYuruDay ? juce::Colour (0xff381e18) : juce::Colours::white, true, juce::Justification::centred, ! isYuruDay);
        }
        else
        {
            const char* wJa[5] = { "スタジオ黒", "春・桜", "夏・海", "秋紅葉", "冬・雪" };
            const char* wEn[5] = { "Dark",      "Spring", "Summer", "Autumn", "Winter" };
            const juce::Colour wCols[5] = {
                juce::Colour (0xffff8a2a),
                juce::Colour (0xffe86f88),
                juce::Colour (0xff00d8ff),
                juce::Colour (0xfff97316),
                juce::Colour (0xff7dd3fc)
            };
            for (int i = 0; i < 5; ++i)
            {
                const auto& pr = vividWorldPillRects[(size_t) i];
                if (pr.isEmpty()) continue;
                const bool act = (i == 0) ? (! isSeasons && ! isYuru) : (isSeasons && seasonIdx == (i - 1));
                const auto pf = pr.toFloat();
                if (isSeasons)
                {
                    g.setColour (act ? wCols[i].withAlpha (0.42f) : juce::Colour (0xff121722).withAlpha (0.72f));
                    g.fillRoundedRectangle (pf, 7.0f);
                    g.setColour (act ? wCols[i] : juce::Colour (0xff2b3446));
                    g.drawRoundedRectangle (pf.reduced (0.5f), 7.0f, act ? 1.5f : 1.0f);
                }
                else if (act)
                {
                    g.setColour (isYuruDay ? wCols[i].withAlpha (0.22f) : juce::Colour (0xff222b3d));
                    g.fillRoundedRectangle (pf, 6.5f);
                    g.setColour (wCols[i].withAlpha (0.85f));
                    g.drawRoundedRectangle (pf.reduced (0.5f), 6.5f, 1.2f);
                    g.setColour (wCols[i]);
                    g.fillRoundedRectangle (pf.getX() + 10.0f, pf.getBottom() - 2.6f, pf.getWidth() - 20.0f, 2.0f, 1.0f);
                }
                drawCrispText (language->T (wJa[i], wEn[i]), pr.reduced (2, 0), 12.6f,
                               act ? juce::Colours::white : juce::Colour (0xffcbd5e1), true, juce::Justification::centred, isSeasons);
            }
        }

        auto drawUtilPill = [&] (juce::Rectangle<int> r, bool active, juce::Colour acc, const juce::String& lbl)
        {
            if (r.isEmpty()) return;
            const auto rf = r.toFloat();
            if (isSeasons)
            {
                g.setColour (active ? acc.withAlpha (0.45f) : juce::Colour (0xff121824).withAlpha (0.84f));
                g.fillRoundedRectangle (rf, 6.5f);
                g.setColour (active ? acc : juce::Colour (0xff3c4a63));
                g.drawRoundedRectangle (rf.reduced (0.5f), 6.5f, active ? 1.6f : 1.0f);
                drawCrispText (lbl, r.reduced (2, 0), 13.5f, juce::Colours::white, true, juce::Justification::centred, true);
                return;
            }
            if (isYuruDay)
            {
                g.setColour (active ? acc : juce::Colour (0xfffffaf6));
                g.fillRoundedRectangle (rf, 6.5f);
                g.setColour (active ? acc.darker (0.20f) : juce::Colour (0xffdfb5a4));
                g.drawRoundedRectangle (rf.reduced (0.5f), 6.5f, active ? 1.5f : 1.0f);
                drawCrispText (lbl, r.reduced (2, 0), 13.5f, active ? juce::Colours::white : juce::Colour (0xff381e18),
                               true, juce::Justification::centred, active);
                return;
            }
            g.setColour (active ? acc.withAlpha (0.30f) : juce::Colour (0xff172032));
            g.fillRoundedRectangle (rf, 6.5f);
            g.setColour (active ? acc : acc.withAlpha (0.62f));
            g.drawRoundedRectangle (rf.reduced (0.5f), 6.5f, active ? 1.6f : 1.0f);
            drawCrispText (lbl, r.reduced (2, 0), 13.5f, juce::Colours::white, true, juce::Justification::centred, true);
        };

        drawUtilPill (vividTopMuteRect, coughMuted, isCud ? juce::Colour (0xffd55e00) : juce::Colour (0xfff43f5e),
                      coughMuted ? language->T ("🔇消音中", "🔇MUTED") : language->T ("🔇消音", "🔇MUTE"));
        drawUtilPill (vividTopLiteRect, liteMode || processor.getDawLiveEcoMode(),
                      isCud ? juce::Colour (0xff56b4e9) : juce::Colour (0xff10e89e),
                      (liteMode || processor.getDawLiveEcoMode()) ? language->T ("⚡軽量ON", "⚡LITE") : language->T ("⚡軽量", "⚡LITE"));

        const int curLangId = juce::jlimit (0, (int) gz::i18n::Count - 1, getGlobalLanguageId());
        drawUtilPill (vividTopLangRect, curLangId != 0, juce::Colour (0xff38bdf8),
                      juce::String::fromUTF8 (gz::i18n::shortBadge (curLangId)));

        const bool accActive = (accessMode > 0) || (fontScale > 1.62f);
        const juce::Colour accCol = (accessMode == 1) ? juce::Colour (0xffffea00)
                                  : (accessMode == 3) ? juce::Colour (0xff56b4e9)
                                  : (accessMode == 2) ? juce::Colour (0xff38bdf8)
                                                      : juce::Colour (0xfffbbf24);
        const juce::String accLbl = (accessMode == 1)
            ? language->T ("◉特大字", "◉Large")
            : (accessMode == 2)
                ? language->T ("★順路", "★3-Step")
                : (accessMode == 3)
                    ? language->T ("●色弱CUD", "●CUD")
                    : language->T ("大字/色弱▼", "Text/CUD▼");
        drawUtilPill (vividAccessBtnRect, accActive, accCol, accLbl);

        struct NavSpec { juce::Rectangle<int> rect; bool active; juce::Colour col; juce::String label; };
        const NavSpec navs[5] = {
            { vividOpenMainRect,   ! isYuru, isCud ? juce::Colour (0xffe69f00) : juce::Colour (0xffff8a2a),
              language->T ("🎛 メイン", "🎛 Main") },
            { vividOpenEasyRect,   false,    isCud ? juce::Colour (0xff56b4e9) : juce::Colour (0xff10e89e),
              language->T ("★ かんたん", "★ Easy") },
            { vividOpenYuruRect,   isYuru,   isCud ? juce::Colour (0xffcc79a7) : juce::Colour (0xfff47296),
              isYuru ? (isYuruNight ? language->T ("🌙 ゆる夜", "🌙 YuruN") : language->T ("🌸 ゆるふわ", "🌸 Pastel"))
                     : language->T ("🌸 ゆるふわ", "🌸 Pastel") },
            { vividOpenCarbonRect, false,    juce::Colour (0xff38bdf8),
              language->T ("🎚 14ノブ", "🎚 14-Knob") },
            { vividOpenDetailRect, false,    juce::Colour (0xffa78bfa),
              language->T ("🔧 詳細調整", "🔧 Detail") }
        };
        for (const auto& nv : navs)
        {
            if (nv.rect.isEmpty()) continue;
            const auto nf = nv.rect.toFloat();
            if (isYuruDay)
            {
                g.setColour (nv.active ? nv.col : juce::Colour (0xfffffcf9));
                g.fillRoundedRectangle (nf, 6.5f);
                g.setColour (nv.active ? nv.col.darker (0.22f) : juce::Colour (0xffdfb5a4));
                g.drawRoundedRectangle (nf.reduced (0.5f), 6.5f, nv.active ? 1.7f : 1.0f);
                drawCrispText (nv.label, nv.rect.reduced (2, 0), 13.8f,
                               nv.active ? juce::Colours::white : juce::Colour (0xff381e18),
                               true, juce::Justification::centred, nv.active);
            }
            else
            {
                g.setColour (nv.active ? nv.col.withAlpha (0.34f)
                                       : (isSeasons ? juce::Colour (0xff141925).withAlpha (0.84f) : juce::Colour (0xff172030)));
                g.fillRoundedRectangle (nf, 6.5f);
                g.setColour (nv.active ? nv.col : juce::Colour (0xff3c4c6b));
                g.drawRoundedRectangle (nf.reduced (0.5f), 6.5f, nv.active ? 1.7f : 1.0f);
                if (nv.active)
                {
                    g.setColour (nv.col.brighter (0.25f));
                    g.fillRoundedRectangle (nf.getX() + 10.0f, nf.getBottom() - 3.0f, nf.getWidth() - 20.0f, 2.2f, 1.1f);
                }
                drawCrispText (nv.label, nv.rect.reduced (2, 0), 13.8f, juce::Colours::white, true, juce::Justification::centred, true);
            }
        }
    };

    if (isSeasons)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.setFont (GzzioLnF::uiFont (24.0f, true));
        g.drawText ("VocalGzzio", juce::Rectangle<int> (24, 17, 134, 34), juce::Justification::centredLeft, false);
        drawCrispText ("VocalGzzio", { 22, 15, 134, 34 }, 24.0f, juce::Colours::white, true, juce::Justification::centredLeft, true);
        {
            const int legId = processor.getLegacyVersionId();
            const auto& vSpec = getLegacyVersionSpec (legId);
            const juce::Rectangle<float> sVerPill (154.0f, 18.0f, 76.0f, 32.0f);
            g.setColour (juce::Colour (0xd80e131d));
            g.fillRoundedRectangle (sVerPill, 8.0f);
            g.setColour (juce::Colour (0xff7dd3fc).withAlpha (0.90f));
            g.drawRoundedRectangle (sVerPill.reduced (0.5f), 8.0f, 1.3f);
            const juce::String sVerTxt = juce::String (legId > 0 ? vSpec.verTag : ("v" + juce::String (JucePlugin_VersionString)))
                                       + juce::String::fromUTF8 (" ▼");
            drawCrispText (sVerTxt, sVerPill.toNearestInt().reduced (3, 0), 13.0f, juce::Colours::white, true, juce::Justification::centred, true);
        }

        if (! vividBnModePillRect.isEmpty())
        {
            const auto bnf = vividBnModePillRect.toFloat();
            g.setColour (bnModeActive ? juce::Colour (0xee78350f) : juce::Colour (0xd8141222));
            g.fillRoundedRectangle (bnf, 8.0f);
            g.setColour (bnModeActive ? juce::Colour (0xfffde047) : juce::Colour (0xfffda4af));
            g.drawRoundedRectangle (bnf.reduced (0.5f), 8.0f, bnModeActive ? 1.7f : 1.2f);
            drawCrispText (bnModeActive ? language->T ("★BN:ON", "★BN:ON") : language->T ("★BN特別", "★BN MODE"),
                           vividBnModePillRect.reduced (3, 0), 13.0f, juce::Colours::white, true, juce::Justification::centred, true);
        }

        for (int topBtn = 0; topBtn < 2; ++topBtn)
        {
            const auto& br = (topBtn == 0) ? vividPaletteBtnRect : vividKeyPillRect;
            if (br.isEmpty()) continue;
            const auto bf = br.toFloat();
            g.setColour (juce::Colour (0xd80e131d));
            g.fillRoundedRectangle (bf, 8.0f);
            g.setColour ((topBtn == 0) ? juce::Colour (0xfff97316) : juce::Colour (0xff7dd3fc));
            g.drawRoundedRectangle (bf.reduced (0.5f), 8.0f, 1.3f);
            const juce::String bTxt = (topBtn == 0)
                ? (vividActiveRefMix >= 0 && vividActiveRefMix < gzzio::kNumRefMixPresets
                    ? language->T (gzzio::kRefMixPresets[vividActiveRefMix].shortNameJa,
                                   gzzio::kRefMixPresets[vividActiveRefMix].shortNameEn) + juce::String::fromUTF8 (" ▼")
                    : language->T ("全88種MIX ▼", "88 Presets ▼"))
                : keyValueOnly;
            drawCrispText (bTxt, br.reduced (4, 0), 13.0f, juce::Colours::white, true, juce::Justification::centred, true);
        }

        drawWorldPills();

        juce::Colour glassTop, glassBot, borderCol, inkMain, inkSub, accPrimary, accSecondary;
        const char* poeticJa[4] = { "華やぎ・抜け", "爽快・抜け", "深み・抜け", "透明感・抜け" };
        if (seasonIdx == 0)
        {
            glassTop = juce::Colour (0xeefaf1ec); glassBot = juce::Colour (0xe6ebd8d0);
            borderCol = juce::Colour (0xfff7d6cb); inkMain = juce::Colour (0xff3d2428); inkSub = juce::Colour (0xff785258);
            accPrimary = juce::Colour (0xffe56b86); accSecondary = juce::Colour (0xff6ab074);
        }
        else if (seasonIdx == 1)
        {
            glassTop = juce::Colour (0xe61c586c); glassBot = juce::Colour (0xeb10394a);
            borderCol = juce::Colour (0xff6cd4eb); inkMain = juce::Colour (0xfff2fbff); inkSub = juce::Colour (0xffb2e2f2);
            accPrimary = juce::Colour (0xffffaa2b); accSecondary = juce::Colour (0xff26d0ce);
        }
        else if (seasonIdx == 2)
        {
            glassTop = juce::Colour (0xee2e1d15); glassBot = juce::Colour (0xf21b100b);
            borderCol = juce::Colour (0xffd69e4e); inkMain = juce::Colour (0xfffdf2e3); inkSub = juce::Colour (0xffd9b996);
            accPrimary = juce::Colour (0xfff26430); accSecondary = juce::Colour (0xfff5b841);
        }
        else
        {
            glassTop = juce::Colour (0xead6e1ed); glassBot = juce::Colour (0xe6b4c4d8);
            borderCol = juce::Colour (0xfff2f7fc); inkMain = juce::Colour (0xff1a2838); inkSub = juce::Colour (0xff485c73);
            accPrimary = juce::Colour (0xfff59f2a); accSecondary = juce::Colour (0xff1ca8cc);
        }

        const auto towerF = vividWedgeRect.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.36f));
        g.fillRoundedRectangle (towerF.translated (0.0f, 5.0f), 16.0f);
        g.setGradientFill (juce::ColourGradient (glassTop.withMultipliedAlpha (0.90f), towerF.getX(), towerF.getY(),
                                                 glassBot.withMultipliedAlpha (0.94f), towerF.getX(), towerF.getBottom(), false));
        g.fillRoundedRectangle (towerF, 16.0f);
        g.setColour (borderCol.withAlpha (0.85f));
        g.drawRoundedRectangle (towerF.reduced (0.8f), 16.0f, 1.5f);

        const juce::Rectangle<float> faderSlot (towerF.getCentreX() - 10.0f, towerF.getY() + 56.0f, 20.0f, towerF.getHeight() - 138.0f);
        g.setColour (juce::Colours::black.withAlpha (0.42f));
        g.fillRoundedRectangle (faderSlot, 10.0f);

        const float fillH = faderSlot.getHeight() * volNorm;
        const juce::Rectangle<float> litBar (faderSlot.getX() + 3.0f, faderSlot.getBottom() - fillH, faderSlot.getWidth() - 6.0f, fillH);
        g.setGradientFill (juce::ColourGradient (accPrimary.brighter (0.3f), litBar.getCentreX(), litBar.getY(),
                                                 accPrimary, litBar.getCentreX(), litBar.getBottom(), false));
        g.fillRoundedRectangle (litBar, 7.0f);

        const float capY = faderSlot.getBottom() - fillH;
        const juce::Rectangle<float> fCap (towerF.getCentreX() - 22.0f, capY - 16.0f, 44.0f, 32.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (fCap.translated (0.0f, 3.0f), 8.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, fCap.getX(), fCap.getY(),
                                                 borderCol.darker (0.25f), fCap.getX(), fCap.getBottom(), false));
        g.fillRoundedRectangle (fCap, 8.0f);
        g.setColour (inkMain.withAlpha (0.45f));
        g.drawHorizontalLine (juce::roundToInt (capY), fCap.getX() + 8.0f, fCap.getRight() - 8.0f);
        drawCrispText (language->T ("出力", "OUTPUT"),
                       { vividWedgeRect.getX(), vividWedgeRect.getBottom() - 62, vividWedgeRect.getWidth(), 26 }, 18.0f, inkMain, true, juce::Justification::centred, true);
        drawCrispText (juce::String (juce::roundToInt (outVolPct)) + "%",
                       { vividWedgeRect.getX(), vividWedgeRect.getBottom() - 36, vividWedgeRect.getWidth(), 28 }, 22.0f, inkSub, true, juce::Justification::centred, true);

        const juce::Rectangle<float> deckF (30.0f, 556.0f, 1346.0f, 248.0f);
        g.setColour (juce::Colours::black.withAlpha (0.38f));
        g.fillRoundedRectangle (deckF.translated (0.0f, 5.0f), 18.0f);
        g.setGradientFill (juce::ColourGradient (glassTop, deckF.getX(), deckF.getY(), glassBot, deckF.getX(), deckF.getBottom(), false));
        g.fillRoundedRectangle (deckF, 18.0f);

        if (seasonIdx == 1)
        {
            const juce::Rectangle<float> foamCard (34.0f, 560.0f, 526.0f, 240.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xf2f4faff), foamCard.getX(), foamCard.getY(),
                                                     juce::Colour (0xeadceaf5), foamCard.getX(), foamCard.getBottom(), false));
            g.fillRoundedRectangle (foamCard, 15.0f);
        }
        g.setColour (borderCol.withAlpha (0.90f));
        g.drawRoundedRectangle (deckF.reduced (0.8f), 18.0f, 1.6f);

        const juce::Colour dialInk = (seasonIdx == 1) ? juce::Colour (0xff163a52) : inkMain;
        vg_vivid::drawSeasonSculptedDial (g, seasonIdx, { 174.0f, 666.0f }, 72.0f, presNorm, true);
        drawCrispText (language->T (poeticJa[seasonIdx], "Clarity"), { 74, 756, 200, 32 }, 18.0f, dialInk, true, juce::Justification::centred, true);

        vg_vivid::drawSeasonSculptedDial (g, seasonIdx, { 410.0f, 676.0f }, 52.0f, cleanNorm, false);
        drawCrispText (language->T ("クリーン", "Clean"), { 330, 756, 160, 32 }, 17.5f, dialInk, true, juce::Justification::centred, true);

        {
            const auto lf = vividLearnNoiseRect.toFloat();
            g.setColour (isLearning ? accPrimary : dialInk.withAlpha (0.12f));
            g.fillRoundedRectangle (lf, 12.0f);
            drawCrispText (isLearning ? language->T ("測定中…", "Learning…") : language->T ("ノイズ学習", "Learn"),
                           vividLearnNoiseRect, 12.5f, isLearning ? juce::Colours::white : dialInk, true, juce::Justification::centred, true);
        }

        const char* rJa[4] = { "うた", "弾き語り", "ハモリ", processor.isStandalone() ? "返しミュート" : "原音比較" };
        const char* rEn[4] = { "Vocal", "Acoustic", "Harmony", processor.isStandalone() ? "Mute Mon" : "Compare" };
        const bool rAct[4] = { vividActiveScene == 0, vividActiveScene == 1, harmonyOn, monMuteOn };
        for (int r = 0; r < 4; ++r)
        {
            const auto& rr = vividRockerRects[(size_t) r];
            const auto rf = rr.toFloat();
            g.setColour (rAct[r] ? accPrimary.withAlpha (0.88f) : inkMain.withAlpha (0.10f));
            g.fillRoundedRectangle (rf, 10.0f);
            g.setColour (rAct[r] ? accPrimary.brighter (0.25f) : borderCol.withAlpha (0.45f));
            g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.2f);
            drawCrispText (language->T (rJa[r], rEn[r]), rr, 15.0f,
                           rAct[r] ? juce::Colours::white : inkMain, true, juce::Justification::centred, true);
        }
        {
            const auto af = vividAutoSetupRect.toFloat();
            g.setColour (isAutoRunning ? accPrimary : accSecondary.withAlpha (0.28f));
            g.fillRoundedRectangle (af, 10.0f);
            g.setColour (accSecondary);
            g.drawRoundedRectangle (af.reduced (0.5f), 10.0f, 1.3f);
            drawCrispText (isAutoRunning ? language->T ("測定中…", "Running…") : language->T ("うた自動", "Auto Setup"),
                           vividAutoSetupRect, 15.0f, isAutoRunning ? juce::Colours::white : inkMain, true, juce::Justification::centred, true);
        }

        auto drawSeasonHSlider = [&] (int yCenter, const juce::String& lbl, float val01, juce::Colour barCol)
        {
            drawCrispText (lbl, { 594, yCenter - 16, 114, 32 }, 16.5f, inkMain, true, juce::Justification::centredLeft, true);
            const juce::Rectangle<float> tr (716.0f, (float) yCenter - 8.0f, 622.0f, 16.0f);
            g.setColour (juce::Colours::black.withAlpha (0.34f));
            g.fillRoundedRectangle (tr, 8.0f);
            const float fw = tr.getWidth() * juce::jlimit (0.0f, 1.0f, val01);
            g.setGradientFill (juce::ColourGradient (barCol.darker (0.1f), tr.getX(), tr.getCentreY(),
                                                     barCol.brighter (0.25f), tr.getX() + fw, tr.getCentreY(), false));
            g.fillRoundedRectangle (tr.withWidth (juce::jmax (12.0f, fw)), 8.0f);
            const float knobX = tr.getX() + fw;
            const juce::Rectangle<float> cap (knobX - 16.0f, (float) yCenter - 14.0f, 32.0f, 28.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (cap.translated (0.0f, 2.5f), 7.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white, cap.getX(), cap.getY(),
                                                     borderCol.darker (0.2f), cap.getX(), cap.getBottom(), false));
            g.fillRoundedRectangle (cap, 7.0f);
        };
        drawSeasonHSlider (666, language->T ("ぬくもり", "Warmth"), coolWarmNorm, accPrimary);
        drawSeasonHSlider (744, language->T ("響き・余韻", "Space"), spaceNorm, accSecondary);

        const juce::Rectangle<float> cBar (30.0f, 812.0f, 1346.0f, 50.0f);
        g.setColour (juce::Colour (0xe20c1018));
        g.fillRoundedRectangle (cBar, 14.0f);
        g.setColour (borderCol.withAlpha (0.45f));
        g.drawRoundedRectangle (cBar.reduced (0.5f), 14.0f, 1.1f);

        const int slot = juce::jlimit (0, 3, processor.getPadTargetSlot());
        const char* sNamesJa[4] = { "ライブ表現: 音量", "ライブ表現: ワウ", "ライブ表現: 残響", "ライブ表現: ハモリ量" };
        const char* sNamesEn[4] = { "Live FX: Volume",  "Live FX: Wah",     "Live FX: Reverb",  "Live FX: Harmony" };
        for (const auto* br : { &vividL1BtnRect, &vividR1BtnRect })
        {
            g.setColour (juce::Colour (0xff192130));
            g.fillRoundedRectangle (br->toFloat(), 8.0f);
            const juce::String bLbl = (br == &vividL1BtnRect)
                ? juce::String::fromUTF8 (curGamepadState.connected ? "◀ L1" : "◀")
                : juce::String::fromUTF8 (curGamepadState.connected ? "R1 ▶" : "▶");
            drawCrispText (bLbl, *br, 13.5f, juce::Colour (0xffcbd5e1), true, juce::Justification::centred, true);
        }
        const auto sCardF = vividCarouselCardRects[1].toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b2538), sCardF.getX(), sCardF.getY(),
                                                 juce::Colour (0xff0f1522), sCardF.getX(), sCardF.getBottom(), false));
        g.fillRoundedRectangle (sCardF, 9.0f);
        g.setColour (accPrimary);
        g.drawRoundedRectangle (sCardF.reduced (0.6f), 9.0f, 1.5f);
        drawCrispText (language->T (sNamesJa[slot], sNamesEn[slot]), vividCarouselCardRects[1], 14.5f, juce::Colours::white, true, juce::Justification::centred, true);

        const char* actLblsJa[7] = { "ミュート", "ハモリ", "サビ演出", "原音比較", "アンビエント", "刻みディレイ", "ピンポン" };
        const char* actLblsEn[7] = { "Mute",    "Harmony", "Chorus+", "Compare",  "Ambient",     "Stutter",     "PingPong" };
        const bool actStates[7] = { coughMuted, harmonyOn, chorusOn, compareOn, ambOn, rewriteOn, pingPongOn };
        const juce::Colour actCols[7] = {
            juce::Colour (0xfff43f5e), juce::Colour (0xff10b981), juce::Colour (0xfff97316),
            juce::Colour (0xff38bdf8), juce::Colour (0xff22d3ee), juce::Colour (0xfffbbf24), juce::Colour (0xff60a5fa)
        };
        for (int i = 0; i < 7; ++i)
        {
            const auto& ar = vividActionBtnRects[(size_t) i];
            g.setColour (actStates[i] ? actCols[i].withAlpha (0.30f) : juce::Colour (0xff151b28));
            g.fillRoundedRectangle (ar.toFloat(), 9.0f);
            g.setColour (actStates[i] ? actCols[i] : actCols[i].withAlpha (0.45f));
            g.drawRoundedRectangle (ar.toFloat().reduced (0.5f), 9.0f, actStates[i] ? 1.5f : 1.0f);
            if (i < 4)
            {
                const int symMap[4] = { 3, 0, 1, 2 };
                vg_vivid::drawSymbolGlyph (g, symMap[i], { (float) ar.getX() + 17.0f, (float) ar.getCentreY() }, 6.8f, actCols[i], 2.0f);
            }
            else
            {
                vg_vivid::drawArrowGlyph (g, i - 4, { (float) ar.getX() + 17.0f, (float) ar.getCentreY() }, 6.8f, actCols[i], 2.0f);
            }
            drawCrispText (language->T (actLblsJa[i], actLblsEn[i]), ar.withTrimmedLeft (28), 13.0f,
                           actStates[i] ? juce::Colours::white : juce::Colour (0xffe2e8f0), true, juce::Justification::centredLeft, true);
        }

        if (vividRippleStartMs != 0 && (nowMs - vividRippleStartMs) < 280)
            vg_vivid::drawPressRipple (g, vividRipplePt, (float) (nowMs - vividRippleStartMs) / 280.0f, vividRippleCol);
        vg_vivid::drawToastNotification (g, w, vividToastText, toastVis, vividToastCol, GzzioLnF::uiFont (16.5f, true));
        return;
    }

    // =========================================================================
    // ★ v8.0.0 OBSIDIAN ACOUSTIC CONSOLE / 🌸 ゆるふわパティスリー フラッグシップ本描画
    //   （Dirty-Rect RectangleList 精密カリング対応：OSが複数のdirty rectを合体した1回のWM_PAINTでも、動く計器3領域以外を 0 CPU で完全スキップ！）
    // =========================================================================
    const bool paintTopHdr     = g.clipRegionIntersects (juce::Rectangle<int> (0, 0, w, 58));
    const bool paintRow2Cards  = g.clipRegionIntersects (juce::Rectangle<int> (0, 56, 1260, 66));
    const bool paintWaveCap    = (! vividWaveCapsuleRect.isEmpty() && g.clipRegionIntersects (vividWaveCapsuleRect.expanded (10)));
    const bool paintStage      = (! vividAcousticStageRect.isEmpty() && g.clipRegionIntersects (vividAcousticStageRect.expanded (4)));
    const bool paintKnobsRow   = g.clipRegionIntersects (juce::Rectangle<int> (0, isV611BackNum ? 120 : 356, 1232, isV611BackNum ? 558 : 324));
    const bool paintOutMeter   = (! vividWedgeRect.isEmpty() && g.clipRegionIntersects (vividWedgeRect.expanded (6)));
    const bool paintOutFader   = g.clipRegionIntersects (juce::Rectangle<int> (1396, 126, 168, 550))
                              || g.clipRegionIntersects (juce::Rectangle<int> (1236, 126, 320, 44))
                              || g.clipRegionIntersects (juce::Rectangle<int> (1236, 610, 320, 72));
    const bool paintBottomDeck = g.clipRegionIntersects (juce::Rectangle<int> (0, 680, w, h - 680));

    if (paintTopHdr)
    {
        const juce::Rectangle<float> emb (25.0f, 19.0f, 26.0f, 28.0f);
        if (isYuru && ! isHiCon && ! isCud)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff47296), emb.getX(), emb.getY(),
                                                     juce::Colour (0xffc93b63), emb.getRight(), emb.getBottom(), false));
            g.fillRoundedRectangle (emb, 9.0f);
            g.setColour (juce::Colours::white.withAlpha (0.88f));
            g.fillRoundedRectangle (emb.getCentreX() - 8.0f, emb.getCentreY() - 4.5f, 16.0f, 4.0f, 2.0f);
            g.fillRoundedRectangle (emb.getCentreX() - 8.0f, emb.getCentreY() + 1.5f, 16.0f, 4.0f, 2.0f);
            g.setColour (juce::Colour (0xfffff3c4));
            g.fillEllipse (emb.getCentreX() - 2.6f, emb.getY() + 4.0f, 5.2f, 5.2f);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d283a), emb.getX(), emb.getY(),
                                                     juce::Colour (0xff0b1019), emb.getX(), emb.getBottom(), false));
            g.fillRoundedRectangle (emb, 7.5f);
            g.setColour (juce::Colour (0xff00d8ff).withAlpha (0.75f));
            g.drawRoundedRectangle (emb.reduced (0.5f), 7.5f, 1.1f);
            g.setColour (juce::Colour (0xff10e89e));
            g.fillRoundedRectangle (emb.getX() + 5.5f,  emb.getCentreY() - 5.0f, 2.6f, 10.0f, 1.2f);
            g.setColour (juce::Colour (0xff00d8ff));
            g.fillRoundedRectangle (emb.getX() + 11.6f, emb.getCentreY() - 8.5f, 2.6f, 17.0f, 1.2f);
            g.setColour (juce::Colour (0xffff8a2a));
            g.fillRoundedRectangle (emb.getX() + 17.7f, emb.getCentreY() - 6.0f, 2.6f, 12.0f, 1.2f);
        }

        drawCrispText ("VocalGzzio", { 54, 16, 98, 34 }, 19.5f, juce::Colour (0xfff8fafc), true, juce::Justification::centredLeft);

        const int legId = processor.getLegacyVersionId();
        const auto& vSpec = getLegacyVersionSpec (legId);
        const juce::Rectangle<float> vPill (153.0f, 19.0f, 62.0f, 28.0f);
        g.setColour (isYuruDay ? juce::Colour (0xfffff5ee) : juce::Colour (0xff090d16));
        g.fillRoundedRectangle (vPill, 6.0f);
        g.setColour (isYuruDay ? Palette::salmon : juce::Colour (0xff38bdf8).withAlpha (0.85f));
        g.drawRoundedRectangle (vPill.reduced (0.5f), 6.0f, 1.2f);
        const juce::String vTagStr = juce::String (legId > 0 ? vSpec.verTag : ("v" + juce::String (JucePlugin_VersionString)))
                                   + juce::String::fromUTF8 ("▼");
        drawCrispText (vTagStr, vPill.toNearestInt().reduced (2, 0), 13.2f, juce::Colours::white, true);

        drawWorldPills();

        const char* rJa[4] = { "うた", "弾き語り", "ハモリ", processor.isStandalone() ? "返し消音" : "原音比較" };
        const char* rEn[4] = { "Vocal", "Acoustic", "Harmony", processor.isStandalone() ? "Mute Mon" : "Compare" };
        const bool rAct[4] = { vividActiveScene == 0, vividActiveScene == 1, harmonyOn, monMuteOn };
        const juce::Colour cAcc[4] = {
            isCud ? juce::Colour (0xff56b4e9) : (isYuruDay ? Palette::blue   : juce::Colour (0xff00d8ff)),
            isCud ? juce::Colour (0xffe69f00) : (isYuruDay ? Palette::yellow : juce::Colour (0xffff8a2a)),
            isCud ? juce::Colour (0xfff0e442) : (isYuruDay ? Palette::green  : juce::Colour (0xff10e89e)),
            isCud ? juce::Colour (0xffd55e00) : (isYuruDay ? Palette::salmon : juce::Colour (0xfff43f5e))
        };
        for (int r = 0; r < 4; ++r)
        {
            const auto& segR = vividRockerRects[(size_t) r];
            const float pDepth = (vividPressedBtnId == (20 + r)) ? 1.5f : 0.0f;
            const auto sf = segR.toFloat().translated (0.0f, pDepth);

            if (rAct[r])
            {
                g.setColour (isYuruDay ? cAcc[r].withAlpha (0.20f) : cAcc[r].withAlpha (0.26f));
                g.fillRoundedRectangle (sf, 6.5f);
                g.setColour (cAcc[r]);
                g.drawRoundedRectangle (sf.reduced (0.5f), 6.5f, isCud || isHiCon ? 1.8f : 1.3f);
            }

            const float ledX = sf.getX() + 9.0f, ledY = sf.getCentreY();
            if (rAct[r])
            {
                g.setColour (isYuruDay ? cAcc[r] : cAcc[r].brighter (0.30f));
                g.fillEllipse (ledX - 3.2f, ledY - 3.2f, 6.4f, 6.4f);
            }
            else
            {
                g.setColour (isYuruDay ? juce::Colour (0xffa87e70) : juce::Colour (0xff94a3b8));
                g.drawEllipse (ledX - 3.0f, ledY - 3.0f, 6.0f, 6.0f, 1.3f);
            }

            drawCrispText (language->T (rJa[r], rEn[r]),
                           segR.translated (0, (int) pDepth).withTrimmedLeft (15).reduced (1, 0), 13.6f,
                           rAct[r] ? juce::Colours::white : juce::Colour (0xffcbd5e1), true, juce::Justification::centredLeft);
        }

        const float autoDepth = (vividPressedBtnId == 30) ? 1.8f : 0.0f;
        const auto af = vividAutoSetupRect.toFloat().translated (0.0f, autoDepth);
        const juce::Colour ctaTop = isYuru ? Palette::salmon.brighter (0.12f)
                                           : (isAutoRunning ? juce::Colour (0xfff97316) : juce::Colour (0xffd95b16));
        const juce::Colour ctaBot = isYuru ? Palette::salmon.darker (0.18f)
                                           : (isAutoRunning ? juce::Colour (0xffb45309) : juce::Colour (0xff8c3108));
        g.setGradientFill (juce::ColourGradient (ctaTop, af.getX(), af.getY(), ctaBot, af.getX(), af.getBottom(), false));
        g.fillRoundedRectangle (af, 8.5f);
        g.setColour (isYuru ? juce::Colours::white.withAlpha (0.75f) : juce::Colour (0xffffba6b));
        g.drawRoundedRectangle (af.reduced (0.5f), 8.5f, 1.3f);

        const bool showAutoRing = isAutoRunning || padStartHoldTicks > 0 || autoDone01 > 0.02f;
        if (showAutoRing)
        {
            vg_vivid::drawProgressOrCheckRing (g, { af.getX() + 14.0f, af.getCentreY() }, 7.0f,
                                               autoProg01, autoDone01, juce::Colour (0xfffff3c4));
        }
        else
        {
            juce::Path bolt;
            const float bx = af.getX() + 13.0f, by = af.getCentreY();
            bolt.startNewSubPath (bx + 1.8f, by - 6.2f);
            bolt.lineTo          (bx - 4.0f, by + 0.8f);
            bolt.lineTo          (bx + 0.4f, by + 0.8f);
            bolt.lineTo          (bx - 1.8f, by + 6.6f);
            bolt.lineTo          (bx + 4.2f, by - 0.8f);
            bolt.lineTo          (bx - 0.2f, by - 0.8f);
            bolt.closeSubPath();
            g.setColour (juce::Colour (0xfffff7ed));
            g.fillPath (bolt);
        }
        drawCrispText (isAutoRunning ? language->T ("測定中…", "Running…")
                                     : (autoDone01 > 0.02f ? language->T ("完了！", "Done!") : language->T ("うた自動", "Auto Setup")),
                       vividAutoSetupRect.translated (0, (int) autoDepth).withTrimmedLeft (20), 14.2f,
                       juce::Colours::white, true, juce::Justification::centred, true);
    }

    // Row 2: 6大リファレンスMIX ＋ 曲キー ＋ 入力波形モニター
    if (paintRow2Cards)
    {
        const float palDepth = (vividPressedBtnId == 40) ? 1.8f : 0.0f;
        const auto pf = vividPaletteBtnRect.toFloat().translated (0.0f, palDepth);
        if (pastelMode > 0) vg_vivid::drawPastelBay (g, pf, isYuruNight, 10.0f);
        else                vg_vivid::drawObsidianBay (g, pf, 10.0f);
        g.setColour ((isYuruDay ? Palette::salmon : juce::Colour (0xffff8a2a)).withAlpha (0.90f));
        g.drawRoundedRectangle (pf.reduced (0.5f), 10.0f, 1.4f);
        drawCrispText (language->T ("3軸パレット・試聴", "PRESET BROWSER"),
                       { vividPaletteBtnRect.getX() + 10, vividPaletteBtnRect.getY() + 5 + (int) palDepth, vividPaletteBtnRect.getWidth() - 18, 17 },
                       13.2f, isYuruDay ? Palette::salmon : juce::Colour (0xfffde047), true, juce::Justification::centredLeft);
        drawCrispText (language->T ("全プリセット (88) ▼", "All Presets (88) ▼"),
                       { vividPaletteBtnRect.getX() + 10, vividPaletteBtnRect.getY() + 23 + (int) palDepth, vividPaletteBtnRect.getWidth() - 14, 25 },
                       15.6f, juce::Colours::white, true, juce::Justification::centredLeft);

        static constexpr int kHeroMixMap[6] = { 0, 1, 2, 3, 4, 6 };
        const juce::Colour mixCols[6] = {
            isCud ? juce::Colour (0xffe69f00) : (isYuruDay ? Palette::salmon : juce::Colour (0xffff6b2c)),
            isCud ? juce::Colour (0xfff0e442) : (isYuruDay ? Palette::yellow : juce::Colour (0xfff59e0b)),
            isCud ? juce::Colour (0xff56b4e9) : (isYuruDay ? Palette::ice    : juce::Colour (0xff00d8ff)),
            isCud ? juce::Colour (0xffcc79a7) : (isYuruDay ? Palette::salmon : juce::Colour (0xfffb7185)),
            isCud ? juce::Colour (0xff38bdf8) : (isYuruDay ? Palette::green  : juce::Colour (0xff10e89e)),
            isYuruDay ? Palette::blue : juce::Colour (0xfffbbf24)
        };
        const char* mixSubJa[6] = {
            "一本芯・高抜けロック",
            "アコギ分離・目の前",
            "吐息浮上・ホール余韻",
            "高音刺さりゼロ包容",
            "爽快高音＋3度重唱",
            "冬落ちサビ〜開放"
        };
        const char* mixSubEn[6] = {
            "Single-Core Rock",
            "30cm Acoustic",
            "Whisper & Hall",
            "Zero-Harsh Velvet",
            "High + 3rd Harm",
            "Winter Climax BN"
        };

        int selectedCardSlot = -1;
        for (int m = 0; m < 6; ++m)
        {
            const int refIdx = kHeroMixMap[m];
            const auto& mr = vividRefMixPillRects[(size_t) m];
            const bool isBnCard = (m == 5);
            const bool isSel = (vividActiveRefMix == refIdx) || (isBnCard && bnModeActive && vividActiveRefMix < 0);
            if (isSel) selectedCardSlot = m;
            const float mDepth = (vividPressedBtnId == (50 + m)) ? 1.8f : 0.0f;
            const auto mf = mr.toFloat().translated (0.0f, mDepth);
            const juce::Colour mc = mixCols[m];

            if (isYuruDay)
            {
                g.setGradientFill (juce::ColourGradient (isSel ? mc.withAlpha (0.20f) : juce::Colour (0xfffffcf9), mf.getX(), mf.getY(),
                                                         isSel ? juce::Colour (0xfffff2ea) : juce::Colour (0xfffff5ee), mf.getX(), mf.getBottom(), false));
            }
            else if (pastelMode == 2)
            {
                g.setGradientFill (juce::ColourGradient (isSel ? mc.withAlpha (0.28f) : juce::Colour (0xff29253c), mf.getX(), mf.getY(),
                                                         juce::Colour (0xff1f1c2e), mf.getX(), mf.getBottom(), false));
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (isSel ? mc.withAlpha (0.30f) : (isBnCard ? juce::Colour (0xff1c1726) : juce::Colour (0xff141a26)),
                                                         mf.getX(), mf.getY(),
                                                         isSel ? juce::Colour (0xff121826) : juce::Colour (0xff0d111a),
                                                         mf.getX(), mf.getBottom(), false));
            }
            g.fillRoundedRectangle (mf, 10.0f);

            g.setColour (isSel ? mc : mc.withAlpha (0.82f));
            g.fillRoundedRectangle (mf.getX() + 5.5f, mf.getY() + 8.0f, 3.8f, mf.getHeight() - 16.0f, 1.9f);

            if (! isSel)
            {
                g.setColour (isYuruDay ? juce::Colour (0xffe0b7a6)
                                       : (isBnCard ? mc.withAlpha (0.62f) : (isHiCon ? juce::Colour (0xff64748b) : juce::Colour (0xff2a364d))));
                g.drawRoundedRectangle (mf.reduced (0.5f), 10.0f, isBnCard ? 1.3f : 1.0f);
            }

            const auto& def = gzzio::kRefMixPresets[refIdx];
            drawCrispText (language->T (def.shortNameJa, def.shortNameEn),
                           { mr.getX() + 13, mr.getY() + 5 + (int) mDepth, mr.getWidth() - 18, 23 },
                           15.2f, juce::Colours::white, true, juce::Justification::centredLeft);
            drawCrispText (language->T (mixSubJa[m], mixSubEn[m]),
                           { mr.getX() + 13, mr.getY() + 28 + (int) mDepth, mr.getWidth() - 16, 20 },
                           13.4f, isSel ? (isYuruDay ? mc : mc.brighter (0.45f)) : juce::Colour (0xffcbd5e1),
                           true, juce::Justification::centredLeft);
        }

        if (selectedCardSlot >= 0 && selectedCardSlot < 6)
        {
            const auto& targR = vividRefMixPillRects[(size_t) selectedCardSlot];
            const float sx = (vividRefMixSlideX >= 0.0f) ? vividRefMixSlideX : (float) targR.getX();
            const juce::Rectangle<float> slideF (sx, (float) targR.getY(), (float) targR.getWidth(), (float) targR.getHeight());
            g.setColour (mixCols[selectedCardSlot]);
            g.drawRoundedRectangle (slideF.reduced (0.6f), 10.0f, 2.0f);
        }

        {
            const auto kf = vividKeyPillRect.toFloat();
            const bool keySet = (curScale > 0);
            if (pastelMode > 0) vg_vivid::drawPastelRecessedDock (g, kf, isYuruNight, 10.0f);
            else                vg_vivid::drawRecessedDock (g, kf, 10.0f);
            g.setColour (keySet ? (isYuruDay ? Palette::ice : juce::Colour (0xff38bdf8))
                                : (isYuruDay ? juce::Colour (0xffdfb5a4) : (isHiCon ? juce::Colour (0xff94a3b8) : juce::Colour (0xff32415a))));
            g.drawRoundedRectangle (kf.reduced (0.5f), 10.0f, keySet ? 1.6f : 1.1f);

            drawCrispText (language->T ("曲キー・ハモリ調号", "HARMONY & PITCH KEY"),
                           { vividKeyPillRect.getX() + 11, vividKeyPillRect.getY() + 5, vividKeyPillRect.getWidth() - 18, 17 },
                           13.2f, keySet ? juce::Colour (0xff7dd3fc) : juce::Colour (0xffcbd5e1), true, juce::Justification::centredLeft);
            drawCrispText (keyValueOnly,
                           { vividKeyPillRect.getX() + 11, vividKeyPillRect.getY() + 23, vividKeyPillRect.getWidth() - 18, 25 },
                           16.8f, juce::Colours::white, true, juce::Justification::centredLeft);
        }
    }

    if (paintWaveCap)
    {
        {
            const bool isClip = (inGainLin > 0.95f);
            juce::String waveStatus;
            if (isClip)
                waveStatus = language->T ("✖ 音割れ! 入力下げ", "✖ CLIP! Lower Gain");
            else if (inDb > -42.0f)
                waveStatus = juce::String::fromUTF8 ("● ") + juce::String (juce::roundToInt (inDb)) + language->T (" dB · 適正", " dB · OK");
            else
                waveStatus = processor.isStandalone()
                    ? language->T ("○ 待機中 (設定▼)", "○ Ready (Audio▼)")
                    : language->T ("○ 待機中 (-∞ dB)", "○ Standby (-inf dB)");

            std::array<float, 24> orderedWave {};
            for (size_t i = 0; i < 24; ++i)
                orderedWave[i] = vividWaveHist[(size_t) ((vividWaveWritePos + (int) i) % 24)];

            vg_vivid::drawLiveVoiceWaveformCapsule (g, vividWaveCapsuleRect, orderedWave, inDb, isClip, shakePx,
                                                    GzzioLnF::uiFont (15.6f * juce::jmin (1.16f, vividFontMult), true),
                                                    waveStatus, accessMode, en, pastelMode);
        }
    }

    // Row 3 上段：『歌声ライブ音響＆倍音スペクトラム・ステージ』
    if (paintStage)
    {
        vg_vivid::AcousticStageParams sp;
        sp.cleanNorm    = cleanNorm;
        sp.lowcutHz     = rawVal ("lowcut", 100.0f);
        sp.mudDb        = rawVal ("mud", -3.0f);
        sp.presNorm     = presNorm;
        sp.presDb       = presDb;
        sp.coolWarmNorm = coolWarmNorm;
        sp.deessPct     = rawVal ("deess", 35.0f);
        sp.airDb        = rawVal ("air", 2.5f);
        sp.silkPct      = silkPct;
        sp.spaceNorm    = spaceNorm;
        sp.liveIn01     = juce::jlimit (0.0f, 1.0f, (inDb + 54.0f) / 48.0f);
        sp.liveOut01    = liveLevel01;
        // v8.3.0: 音程補正OFFでも軽量化モードでもライブF0を継続取得し、音響ステージ＆チューナーが固まらないようにする
        processor.requestVocalTunerF0();
        const float liveAtHz = processor.getAutoTuneHz();
        sp.detectedHz   = (liveAtHz > 0.0f) ? liveAtHz : processor.getSharedVocalF0Hz();
        sp.pitchCorrSt  = processor.getAutoTuneCorrection();
        sp.lufsShort    = processor.getCarbonShortTermLufs();
        sp.truePeakDb   = processor.getCarbonTruePeakDbtp();
        sp.compGrDb     = processor.getGainReductionDb();
        sp.deessGrDb    = processor.getCarbonDeEssGrDb();
        sp.pitchOn      = (rawVal ("at_on", 1.0f) > 0.5f) && (rawVal ("mod_henshin", 1.0f) > 0.5f) && ! processor.getSyncroomLiveMode();
        sp.harmonyOn    = harmonyOn;
        const int  uiEra        = processor.getActiveUiEra();
        const int  rawGuardMode = processor.getSyncroomGuardMode();
        sp.showSyncroomControls = (uiEra >= 630);
        sp.showAntiHowlControl  = (uiEra >= 640);
        sp.syncroomOn   = sp.showSyncroomControls && processor.getSyncroomLiveMode();
        sp.autoMcMode   = sp.showSyncroomControls ? processor.getAutoMcMode() : 0;
        sp.guardMode    = sp.showAntiHowlControl
                        ? (((uiEra < 650 && rawGuardMode >= 3)
                         || (uiEra < 660 && rawGuardMode >= 4)
                         || (uiEra < 670 && rawGuardMode >= 5)
                         || (uiEra < 680 && rawGuardMode >= 6)
                         || (uiEra < 810 && rawGuardMode >= 7)) ? 1 : rawGuardMode)
                        : 0;
        sp.mcTalkActive = sp.showSyncroomControls && processor.isAutoMcTalkActive();
        sp.howlActive   = sp.showAntiHowlControl  && processor.isSyncroomHowlGuardActive();
        sp.howlNotchHz  = processor.getSyncroomHowlNotchHz();
        sp.howlCutDb    = processor.getSyncroomHowlCutDb();
        sp.syncRiderDb  = processor.getSyncroomRiderDb();
        sp.syncGuardDb  = processor.getSyncroomGuardGrDb();
        sp.nightLiftDb  = processor.getSyncroomNightVoiceLiftDb();
        sp.bnModeOn     = (uiEra >= 660) && processor.getBnSpecialMode();
        sp.bnBloomScale = processor.getBnSpatialBloomScale();
        sp.accessMode   = accessMode;
        sp.english      = en;
        sp.pastelMode   = pastelMode;
        sp.liteMode     = effectiveLiteMode();
        if (vividActiveRefMix >= 0 && vividActiveRefMix < gzzio::kNumRefMixPresets)
        {
            const auto& rm = gzzio::kRefMixPresets[vividActiveRefMix];
            sp.activeMixLabel = language->T (rm.name, rm.nameEn);
            sp.activeMixShort = language->T (rm.shortNameJa, rm.shortNameEn);
        }

        const int activeNodeDrag = (vividDragging >= 10 && vividDragging <= 13) ? (vividDragging - 10)
                                 : (vividDragging >= 0  && vividDragging <= 3  ? vividDragging : -1);
        vg_vivid::drawVocalAcousticStage (g, vividAcousticStageRect.toFloat(), sp, vividStageNodePts,
                                          activeNodeDrag,
                                          GzzioLnF::uiFont (13.8f * juce::jmin (1.16f, vividFontMult), true),
                                          GzzioLnF::uiFont (13.0f * juce::jmin (1.16f, vividFontMult), true));
    }

    // Row 3 下段：4基のモジュール ＋ 右端マスタリングストリップ
    if (paintKnobsRow)
    {
    const float modTop = isV611BackNum ? 126.0f : 362.0f;
    const float modH   = isV611BackNum ? 546.0f : 310.0f;
    const float knobCy = modTop + (isV611BackNum ? 268.0f : 144.0f);
    const float knobR  = isV611BackNum ? 82.0f : 63.0f;
    const int   oledY  = juce::roundToInt (modTop + modH - 54.0f);
    const juce::Colour k1Start = isCud ? juce::Colour (0xff0072b2) : juce::Colour (0xff059669);
    const juce::Colour k1End   = isCud ? juce::Colour (0xff56b4e9) : (isYuruDay ? Palette::green  : juce::Colour (0xff10e89e));
    const juce::Colour k2Start = isCud ? juce::Colour (0xffe69f00) : juce::Colour (0xff0284c7);
    const juce::Colour k2End   = isCud ? juce::Colour (0xfff0e442) : (isYuruDay ? Palette::salmon : juce::Colour (0xff00d8ff));

    // ---- Module 01: クリーン（ゆるふわ時は人気の縦型フルーツジュース・グラススライダー復活！） ----
    if (pastelMode > 0)
        vg_vivid::drawPastelVerticalJuiceGlass (g, { 164.0f, knobCy + 4.0f }, knobR, cleanNorm,
                                                juce::Colour (0xff52d69c), Palette::green,
                                                false, "0%", "50%", "100%", isYuruNight);
    else
        vg_vivid::drawPrecisionStudioKnob (g, { 173.0f, knobCy }, knobR, cleanNorm,
                                           k1Start, k1End,
                                           false, "0%", "50%", "100%", accessMode);
    {
        const auto lf = vividLearnNoiseRect.toFloat();
        g.setColour (isLearning ? k1Start : (isYuruDay ? juce::Colour (0xfffffaf6) : juce::Colour (0xff152033)));
        g.fillRoundedRectangle (lf, 5.5f);
        g.setColour (k1End.withAlpha (isLearning ? 1.0f : 0.78f));
        g.drawRoundedRectangle (lf.reduced (0.5f), 5.5f, 1.2f);
        const bool showLearnRing = isLearning || padSelectHoldTicks > 0 || learnDone01 > 0.02f;
        if (showLearnRing)
        {
            vg_vivid::drawProgressOrCheckRing (g, { lf.getX() + 12.0f, lf.getCentreY() }, 6.0f,
                                               learnProg01, learnDone01, k1End.brighter (0.3f));
        }
        drawCrispText (isLearning ? language->T ("測定中…", "Learning…")
                                  : (learnDone01 > 0.02f ? language->T ("学習完了", "Learned") : language->T ("ノイズ学習", "Noise Learn")),
                       vividLearnNoiseRect.withTrimmedLeft (showLearnRing ? 18 : 0), 13.6f,
                       juce::Colours::white, true, juce::Justification::centred, isLearning);
    }
    drawCrispText (juce::String (juce::roundToInt (cleanNorm * 100.0f)) + "%",
                   { 48, oledY, 108, 40 }, 25.0f, k1End, true, juce::Justification::centredLeft);
    drawCrispText (language->T ("環境ノイズ浄化", "Room Noise Cut"),
                   { 152, oledY, 146, 40 }, 15.0f, juce::Colour (0xffdbe4f0), true, juce::Justification::centredRight);

    // ---- Module 02: 声の抜け（ゆるふわ時は縦型ストロベリージュース・グラス！） ----
    if (pastelMode > 0)
        vg_vivid::drawPastelVerticalJuiceGlass (g, { 466.0f, knobCy + 4.0f }, knobR, presNorm,
                                                juce::Colour (0xfff983a3), Palette::salmon,
                                                true, "-6dB", "0dB", "+9dB", isYuruNight);
    else
        vg_vivid::drawPrecisionStudioKnob (g, { 475.0f, knobCy }, knobR, presNorm,
                                           k2Start, k2End,
                                           true, "-6dB", "0dB", "+9dB", accessMode);
    drawCrispText ((presDb >= 0.0f ? "+" : "") + juce::String (presDb, 1) + " dB",
                   { 350, oledY, 126, 40 }, 24.5f, k2End, true, juce::Justification::centredLeft);
    drawCrispText (language->T ("最前列フォーカス", "Front Presence"),
                   { 476, oledY, 124, 40 }, 15.0f, juce::Colour (0xffdbe4f0), true, juce::Justification::centredRight);

    // ---- Module 03: 声色トーン ----
    vg_vivid::drawStudioToneModuleControls (g, { 632.0f, modTop, 290.0f, modH }, vividCoolWarmTrackRect.toFloat(),
                                            coolWarmNorm, silkPct, velvetPct,
                                            GzzioLnF::uiFont (13.6f * juce::jmin (1.26f, vividFontMult), true),
                                            accessMode, pastelMode,
                                            language->T ("◀ 透明エアー", "◀ Crystal Air"),
                                            language->T ("真空管の艶 ▶", "Tube Velvet ▶"));
    {
        const int tonePct = juce::roundToInt ((coolWarmNorm - 0.5f) * 200.0f);
        drawCrispText (language->T ("クール", "COOL"),
                       { 650, oledY, 76, 40 }, 15.2f, isCud ? juce::Colour (0xff56b4e9) : juce::Colour (0xff38bdf8), true, juce::Justification::centredLeft);
        drawCrispText ((tonePct > 0 ? "+" : "") + juce::String (tonePct) + "%",
                       { 726, oledY, 102, 40 }, 24.0f, juce::Colours::white, true, juce::Justification::centred);
        drawCrispText (language->T ("あたたかい", "WARM"),
                       { 822, oledY, 82, 40 }, 15.2f, isCud ? juce::Colour (0xffe69f00) : juce::Colour (0xffff9f43), true, juce::Justification::centredRight);
    }

    // ---- Module 04: ひろがり（ゆるふわ時は縦型ブルーベリージュース・グラス！） ----
    if (pastelMode > 0)
        vg_vivid::drawPastelVerticalJuiceGlass (g, { 1070.0f, knobCy + 4.0f }, knobR, spaceNorm,
                                                juce::Colour (0xffb794f4), Palette::blue,
                                                false, "0%", "30%", "65%", isYuruNight);
    else
        vg_vivid::drawSpatialRadarKnob (g, { 1079.0f, knobCy }, knobR, spaceNorm, accessMode);
    {
        const int revType = juce::jlimit (1, 3, (int) std::lround (rawVal ("rev_type", 2.0f)));
        const char* revNamesJa[4] = { "", "ルーム ", "プレート ", "ホール " };
        const char* revNamesEn[4] = { "", "Room ",  "Plate ",   "Hall " };
        drawCrispText (language->T (revNamesJa[revType], revNamesEn[revType])
                       + juce::String (juce::roundToInt (rawVal ("revmix", 24.0f))) + "%",
                       { 954, oledY, 142, 40 }, 22.5f, isYuruDay ? Palette::blue : juce::Colour (0xffddd6fe), true, juce::Justification::centredLeft);
        drawCrispText (bnModeActive ? language->T ("冬50/58ms開花", "50/58ms Bloom")
                                    : language->T ("語尾ダッキング", "Auto Ducking"),
                       { 1094, oledY, 110, 40 }, 14.8f, bnModeActive ? juce::Colour (0xfffde047) : juce::Colour (0xffdbe4f0), true, juce::Justification::centredRight);
    }
    } // end paintKnobsRow

    // ---- Right Mastering Strip: MASTER OUT / 声の大きさ ----
    if (paintOutMeter || paintOutFader)
        vg_vivid::drawMasteringOutputStrip (g, vividWedgeRect.toFloat(), vividWheelRect.toFloat(), volNorm, liveLevel01, accessMode, pastelMode);
    if (paintOutFader)
    {
        const float gainDb = (outVolPct > 0.5f) ? (20.0f * std::log10 (outVolPct / 100.0f)) : -60.0f;
        const juce::String dbStr = (outVolPct <= 0.5f) ? "-INF dB"
                                 : ((gainDb >= -0.05f ? "+" : "") + juce::String (gainDb, 1) + " dB");
        drawCrispText (juce::String (juce::roundToInt (outVolPct)) + "%",
                       { 1256, 618, 128, 40 }, 25.5f, isYuruDay ? Palette::salmon : juce::Colour (0xffff9f1c), true, juce::Justification::centredLeft);
        drawCrispText (dbStr + (std::abs (outVolPct - 100.0f) < 0.6f ? juce::String::fromUTF8 (" · UNITY") : juce::String()),
                       { 1384, 618, 150, 40 }, 14.2f, juce::Colour (0xffcbd5e1), true, juce::Justification::centredRight);
    }

    // Row 4: ライブパフォーマンス＆ワンタッチ演出デッキ（v8.0.0: 偽数値・未接続時のPS記号や(L2対応)表記を一掃し、スタジオ標準の実測表示へ刷新）
    if (paintBottomDeck)
    {
        const bool hasPad  = curGamepadState.connected;
        const float l2Live = hasPad ? curGamepadState.l2 : 0.0f;
        const float r2Live = juce::jmax (hasPad ? curGamepadState.r2 : 0.0f,
                                         processor.getPadWahAmount());

        const juce::Font podTitleF = GzzioLnF::uiFont (18.0f * juce::jmin (1.26f, vividFontMult), true);
        const juce::Font podSubF   = GzzioLnF::uiFont (13.8f * juce::jmin (1.24f, vividFontMult), true);

        vg_vivid::drawTriggerExpressionPod (g, vividL2ArcRect.toFloat(),
                                            hasPad ? "L2 PEDAL" : language->T ("↺ 表現リセット", "↺ FX RESET"),
                                            hasPad ? language->T ("L2押し込みで滑らかに戻す", "Lower / Return Smoothly")
                                                   : language->T ("クリックで表現効果を0%へ戻す", "Click to Reset Live FX"),
                                            l2Live, isCud ? juce::Colour (0xff56b4e9) : (isYuruDay ? Palette::ice : juce::Colour (0xff00d8ff)),
                                            podTitleF, podSubF, pastelMode);
        vg_vivid::drawTriggerExpressionPod (g, vividR2ArcRect.toFloat(),
                                            hasPad ? "R2 PEDAL" : language->T ("タッチ表現バー", "LIVE EXPRESS"),
                                            hasPad ? language->T ("R2押し込みで効果を演奏", "Engage / Drag to Express")
                                                   : language->T ("左右ドラッグでリアルタイム演奏", "Drag Left / Right to Express"),
                                            r2Live, isCud ? juce::Colour (0xffe69f00) : (isYuruDay ? Palette::salmon : juce::Colour (0xffff8a2a)),
                                            podTitleF, podSubF, pastelMode);

        const int slot = juce::jlimit (0, 3, processor.getPadTargetSlot());
        const int prevSlot = (slot + 3) % 4;
        const int nextSlot = (slot + 1) % 4;
        const char* mainTitleJa[4] = { "出力ボリューム  ·  VOLUME", "ボーカルワウ  ·  WAH", "空間リバーブ余韻  ·  SPACE", "ハモリ重唱厚み  ·  HARMONY" };
        const char* sideTitleJa[4] = { "音量", "ワウ", "空間残響", "ハモリ量" };
        const char* mainTitleEn[4] = { "OUTPUT VOLUME", "VOCAL WAH", "SPACE REVERB", "HARMONY BLEND" };
        const char* subTitleJa[4]  = {
            hasPad ? "R2 / L2 トリガーで出力音量を滑らかに増減" : "クリックで対象切替・右の表現バーで音量の抑揚をリアルタイム操作します",
            hasPad ? "R2 トリガー押し込みでワウ開閉（クリックで即試奏）" : "クリックで試奏ON/OFF・右の表現バーを左右にドラッグしてワウを演奏します",
            hasPad ? "R2 / L2 トリガーで空間残響をリアルタイム増減" : "サビ終わりや余韻を広げたい瞬間に、右の表現バーで残響を滑らかに増減します",
            hasPad ? "R2 / L2 トリガーでハモリ重唱の厚みを増減" : "サビだけハモリを厚く重ねるなど、右の表現バーで重唱ブレンド量を操作します"
        };
        const char* subTitleEn[4]  = {
            hasPad ? "R2 / L2 Analog Trigger Output Expression" : "Click to switch target; drag right Expression Bar for smooth volume swells",
            hasPad ? "R2 Analog Pedal Vocal Wah (Click to Audition)" : "Click to audition Vocal Wah, or drag right Expression Bar to sweep live",
            hasPad ? "R2 / L2 Analog Trigger Reverb Send" : "Smoothly swell space reverb tail during chorus endings with right Expression Bar",
            hasPad ? "R2 / L2 Analog Trigger Harmony Blend" : "Dynamically blend vocal harmony thickness in real time with right Expression Bar"
        };

        for (int sb = 0; sb < 2; ++sb)
        {
            const bool isL1 = (sb == 0);
            const float dep = ((isL1 && (vividPressedBtnId == 60 || curGamepadState.l1))
                            || (! isL1 && (vividPressedBtnId == 61 || curGamepadState.r1))) ? 2.0f : 0.0f;
            const auto br = (isL1 ? vividL1BtnRect : vividR1BtnRect).toFloat().translated (0.0f, dep);
            if (isYuruDay)
            {
                g.setColour (juce::Colour (0xfffffcf9));
                g.fillRoundedRectangle (br, 9.0f);
                g.setColour (juce::Colour (0xffdfb5a4));
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (pastelMode == 2 ? juce::Colour (0xff2b2740) : juce::Colour (0xff1c2436), br.getX(), br.getY(),
                                                         pastelMode == 2 ? juce::Colour (0xff1e1b2d) : juce::Colour (0xff101622), br.getX(), br.getBottom(), false));
                g.fillRoundedRectangle (br, 9.0f);
                g.setColour (pastelMode == 2 ? juce::Colour (0xff494468) : juce::Colour (0xff2e3c56));
            }
            g.drawRoundedRectangle (br.reduced (0.5f), 9.0f, 1.1f);
            drawCrispText (juce::String::fromUTF8 (isL1 ? (hasPad ? "◀ L1" : "◀") : (hasPad ? "R1 ▶" : "▶")),
                           br.toNearestInt(), 14.5f, juce::Colour (0xffe2e8f0), true);
        }

        for (int side = 0; side < 2; ++side)
        {
            const int sIdx = (side == 0) ? prevSlot : nextSlot;
            const auto& cr = vividCarouselCardRects[side == 0 ? 0 : 2];
            const auto cf  = cr.toFloat();
            g.setColour (isYuruDay ? juce::Colour (0xfffff8f3) : (pastelMode == 2 ? juce::Colour (0xff221e33) : juce::Colour (0xff0f1522)));
            g.fillRoundedRectangle (cf, 10.0f);
            g.setColour (isYuruDay ? juce::Colour (0xffe0b7a6) : (pastelMode == 2 ? juce::Colour (0xff433e60) : juce::Colour (0xff222d42)));
            g.drawRoundedRectangle (cf.reduced (0.5f), 10.0f, 1.0f);
            drawCrispText (side == 0 ? language->T ("◀ 前の効果", "◀ PREV FX") : language->T ("次の効果 ▶", "NEXT FX ▶"),
                           { cr.getX() + 10, cr.getY() + 8, cr.getWidth() - 20, 17 }, 13.4f, juce::Colour (0xffb8c9df), true);
            drawCrispText (language->T (sideTitleJa[sIdx], mainTitleEn[sIdx]),
                           { cr.getX() + 10, cr.getY() + 26, cr.getWidth() - 20, 36 }, 19.2f, juce::Colour (0xffe2e8f0), true);
        }

        {
            const float heroDep = (vividPressedBtnId == 62) ? 2.0f : 0.0f;
            const auto& hr = vividCarouselCardRects[1];
            const auto hf  = hr.toFloat().translated (0.0f, heroDep);

            if (isYuruDay)
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffffdfb), hf.getX(), hf.getY(),
                                                         juce::Colour (0xfffff0e6), hf.getX(), hf.getBottom(), false));
                g.fillRoundedRectangle (hf, 12.0f);
                g.setGradientFill (juce::ColourGradient (Palette::salmon, hf.getX(), hf.getY(),
                                                         Palette::blue, hf.getRight(), hf.getBottom(), false));
                g.drawRoundedRectangle (hf.reduced (0.8f), 12.0f, 1.9f);
            }
            else
            {
                g.setColour (juce::Colour (0xffff8a2a).withAlpha (0.14f));
                g.fillRoundedRectangle (hf.expanded (2.5f), 14.0f);
                g.setGradientFill (juce::ColourGradient (pastelMode == 2 ? juce::Colour (0xff312b4a) : juce::Colour (0xff192338), hf.getX(), hf.getY(),
                                                         pastelMode == 2 ? juce::Colour (0xff1d192e) : juce::Colour (0xff0b101b), hf.getX(), hf.getBottom(), false));
                g.fillRoundedRectangle (hf, 12.0f);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff8a2a), hf.getX(), hf.getY(),
                                                         juce::Colour (0xff00d8ff), hf.getRight(), hf.getBottom(), false));
                g.drawRoundedRectangle (hf.reduced (0.8f), 12.0f, 1.9f);
            }

            const juce::Rectangle<float> fxTag (hf.getX() + 14.0f, hf.getY() + 9.0f, 96.0f, 20.0f);
            g.setColour ((isYuruDay ? Palette::salmon : juce::Colour (0xffff8a2a)).withAlpha (0.20f));
            g.fillRoundedRectangle (fxTag, 4.5f);
            g.setColour (isYuruDay ? Palette::salmon : juce::Colour (0xffffb703));
            g.fillEllipse (fxTag.getX() + 6.0f, fxTag.getCentreY() - 3.0f, 6.0f, 6.0f);
            drawCrispText (language->T ("ライブ表現", "LIVE FX"), fxTag.toNearestInt().withTrimmedLeft (14), 12.0f,
                           isYuruDay ? Palette::salmon : juce::Colour (0xffffea80), true, juce::Justification::centredLeft);

            // v8.3.0: ゲームパッドのボタン割当カスタマイズ画面を1クリックで開く専用ピル
            if (! vividGamepadMapRect.isEmpty())
            {
                const auto gmf = vividGamepadMapRect.toFloat();
                g.setColour ((isYuruDay ? Palette::blue : juce::Colour (0xff38bdf8)).withAlpha (0.20f));
                g.fillRoundedRectangle (gmf, 5.5f);
                g.setColour ((isYuruDay ? Palette::blue : juce::Colour (0xff38bdf8)).withAlpha (0.85f));
                g.drawRoundedRectangle (gmf.reduced (0.5f), 5.5f, 1.1f);
                drawCrispText (language->T ("ボタン割当編集", "Pad Map"), vividGamepadMapRect, 12.6f,
                               isYuruDay ? Palette::blue : juce::Colour (0xff7dd3fc), true, juce::Justification::centred);
            }

            juce::String heroTop = language->T (mainTitleJa[slot], mainTitleEn[slot]);
            if (slot == 1 && processor.getPadWahAmount() > 0.02f)
                heroTop += "  " + juce::String (juce::roundToInt (processor.getPadWahAmount() * 100.0f)) + "%";

            drawCrispText (heroTop,
                           { hr.getX() + 16, hr.getY() + 26 + (int) heroDep, hr.getWidth() - 32, 32 },
                           23.5f, juce::Colours::white, true);
            drawCrispText (language->T (subTitleJa[slot], subTitleEn[slot]),
                           { hr.getX() + 16, hr.getY() + 58 + (int) heroDep, hr.getWidth() - 32, 22 },
                           14.4f, juce::Colour (0xffdbe4f0), true);

            const float barMaxW = hf.getWidth() - 36.0f;
            const juce::Rectangle<float> expTrack (hf.getX() + 18.0f, hf.getBottom() - 8.5f, barMaxW, 3.5f);
            g.setColour (isYuruDay ? juce::Colour (0xffe5c8bc) : juce::Colour (0xff1a2438));
            g.fillRoundedRectangle (expTrack, 1.8f);
            if (r2Live > 0.01f)
            {
                g.setGradientFill (juce::ColourGradient (isYuruDay ? Palette::ice : juce::Colour (0xff00d8ff), expTrack.getX(), expTrack.getY(),
                                                         isYuruDay ? Palette::salmon : juce::Colour (0xffff8a2a), expTrack.getX() + barMaxW * r2Live, expTrack.getY(), false));
                g.fillRoundedRectangle (expTrack.withWidth (juce::jmax (8.0f, barMaxW * r2Live)), 1.8f);
            }
        }

        const char* actJa[7] = { "マイク消音", "自動ハモリ", "サビ演出", "原音比較", "幻想リバーブ", "刻みディレイ", "左右ピンポン" };
        const char* actEn[7] = { "Mic Mute",  "Harmony",    "Chorus+",  "Compare",  "Ambient",     "Stutter",     "Ping-Pong" };
        const bool actOn[7]  = { coughMuted, harmonyOn, chorusOn, compareOn, ambOn, rewriteOn, pingPongOn };
        const bool padHeld[7] = {
            curGamepadState.btnWest, curGamepadState.btnNorth, curGamepadState.btnEast, curGamepadState.btnSouth,
            curGamepadState.dUp, curGamepadState.dRight, curGamepadState.dLeft
        };
        const juce::Colour actCols[7] = {
            isCud ? juce::Colour (0xffd55e00) : (isYuruDay ? Palette::salmon : juce::Colour (0xfff43f5e)),
            isCud ? juce::Colour (0xff56b4e9) : (isYuruDay ? Palette::green  : juce::Colour (0xff10e89e)),
            isCud ? juce::Colour (0xffe69f00) : (isYuruDay ? Palette::yellow : juce::Colour (0xffff8a2a)),
            isCud ? juce::Colour (0xfff0e442) : (isYuruDay ? Palette::ice    : juce::Colour (0xff00d8ff)),
            isCud ? juce::Colour (0xff56b4e9) : (isYuruDay ? Palette::ice    : juce::Colour (0xff22d3ee)),
            isCud ? juce::Colour (0xfff0e442) : (isYuruDay ? Palette::yellow : juce::Colour (0xfffbbf24)),
            isCud ? juce::Colour (0xffcc79a7) : (isYuruDay ? Palette::blue   : juce::Colour (0xff818cf8))
        };
        for (int i = 0; i < 7; ++i)
        {
            const bool isPressedNow = (vividPressedBtnId == (70 + i)) || padHeld[i];
            const float dep = isPressedNow ? 2.0f : 0.0f;
            const auto& ar = vividActionBtnRects[(size_t) i];
            const auto af  = ar.toFloat().translated (0.0f, dep);
            const float pRad = 10.0f;

            if (! isPressedNow)
            {
                g.setColour (isYuruDay ? juce::Colour (0xffc99582).withAlpha (0.24f) : juce::Colours::black.withAlpha (0.55f));
                g.fillRoundedRectangle (af.translated (0.0f, 2.5f), pRad);
            }

            if (isYuruDay)
            {
                g.setGradientFill (juce::ColourGradient (actOn[i] ? actCols[i].withAlpha (0.22f) : juce::Colour (0xfffffcf9), af.getX(), af.getY(),
                                                         actOn[i] ? juce::Colour (0xffffefe6) : juce::Colour (0xfffff5ee), af.getX(), af.getBottom(), false));
                g.fillRoundedRectangle (af, pRad);
                g.setColour (actOn[i] ? actCols[i] : juce::Colour (0xffdfb5a4));
                g.drawRoundedRectangle (af.reduced (0.5f), pRad, actOn[i] ? 2.0f : 1.1f);
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (actOn[i] ? actCols[i].withAlpha (0.32f) : (pastelMode == 2 ? juce::Colour (0xff29253c) : juce::Colour (0xff19202e)), af.getX(), af.getY(),
                                                         actOn[i] ? juce::Colour (0xff111826) : (pastelMode == 2 ? juce::Colour (0xff1e1b2d) : juce::Colour (0xff101520)), af.getX(), af.getBottom(), false));
                g.fillRoundedRectangle (af, pRad);
                g.setColour (actOn[i] ? actCols[i] : (isHiCon ? juce::Colour (0xff64748b) : (pastelMode == 2 ? juce::Colour (0xff494468) : juce::Colour (0xff324058))));
                g.drawRoundedRectangle (af.reduced (0.5f), pRad, actOn[i] ? 2.0f : 1.1f);
            }

            const juce::Rectangle<float> ledSlit (af.getCentreX() - 28.0f, af.getY() + 3.5f, 56.0f, 3.2f);
            g.setColour (actOn[i] ? actCols[i] : actCols[i].withAlpha (0.32f));
            g.fillRoundedRectangle (ledSlit, 1.5f);

            if (hasPad)
            {
                const juce::Point<float> symC (af.getX() + 23.0f, af.getCentreY() + 2.0f);
                g.setColour (isYuruDay ? juce::Colour (0xfffff3eb) : juce::Colour (0xff090d14));
                g.fillEllipse (symC.x - 12.0f, symC.y - 12.0f, 24.0f, 24.0f);
                g.setColour (actCols[i].withAlpha (actOn[i] ? 1.0f : 0.72f));
                g.drawEllipse (symC.x - 12.0f, symC.y - 12.0f, 24.0f, 24.0f, actOn[i] ? 1.6f : 1.1f);
                if (i < 4)
                {
                    const int symMap[4] = { 3, 0, 1, 2 };
                    vg_vivid::drawSymbolGlyph (g, symMap[i], symC, 6.4f, actCols[i], 2.2f);
                }
                else
                {
                    vg_vivid::drawArrowGlyph (g, i - 4, symC, 6.4f, actCols[i], 2.2f);
                }
                drawCrispText (language->T (actJa[i], actEn[i]),
                               ar.translated (0, (int) dep).withTrimmedLeft (40).withTrimmedRight (42), 14.5f,
                               juce::Colours::white, true, juce::Justification::centredLeft);
            }
            else
            {
                // v8.0.0: ゲームパッド未接続時はPS風記号(□△○✕)を出さず、端正なスタジオ機材LEDパイロットランプ＋明快ラベルを表示
                const juce::Point<float> ledC (af.getX() + 18.0f, af.getCentreY() + 1.5f);
                g.setColour (isYuruDay ? juce::Colour (0xfff8e6dc) : juce::Colour (0xff0a0f18));
                g.fillEllipse (ledC.x - 7.5f, ledC.y - 7.5f, 15.0f, 15.0f);
                g.setColour (actCols[i].withAlpha (actOn[i] ? 0.95f : 0.48f));
                g.drawEllipse (ledC.x - 7.5f, ledC.y - 7.5f, 15.0f, 15.0f, 1.2f);
                if (actOn[i])
                {
                    g.setColour (actCols[i].withAlpha (0.35f));
                    g.fillEllipse (ledC.x - 9.5f, ledC.y - 9.5f, 19.0f, 19.0f);
                    g.setColour (actCols[i]);
                    g.fillEllipse (ledC.x - 4.5f, ledC.y - 4.5f, 9.0f, 9.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.85f));
                    g.fillEllipse (ledC.x - 1.8f, ledC.y - 2.2f, 2.6f, 2.2f);
                }
                else
                {
                    g.setColour (actCols[i].withAlpha (0.28f));
                    g.fillEllipse (ledC.x - 3.2f, ledC.y - 3.2f, 6.4f, 6.4f);
                }
                drawCrispText (language->T (actJa[i], actEn[i]),
                               ar.translated (0, (int) dep).withTrimmedLeft (31).withTrimmedRight (42), 15.6f,
                               juce::Colours::white, true, juce::Justification::centredLeft);
            }

            drawCrispText (actOn[i] ? language->T ("●入", "●ON") : language->T ("○切", "○OFF"),
                           { ar.getRight() - 44, ar.getY() + 4 + (int) dep, 38, ar.getHeight() - 4 }, 13.2f,
                           actOn[i] ? (isYuruDay ? actCols[i] : actCols[i].brighter (0.40f)) : juce::Colour (0xffb8c9df),
                           true, juce::Justification::centredRight);
        }
    }

    if (vividRippleStartMs != 0 && (nowMs - vividRippleStartMs) < 280)
        vg_vivid::drawPressRipple (g, vividRipplePt, (float) (nowMs - vividRippleStartMs) / 280.0f, vividRippleCol);

    const int upIssueMain = processor.getUpstreamInputIssue();
    if (upIssueMain > 0 && toastVis <= 0.01f)
        vg_vivid::drawToastNotification (g, w,
                                         gz::i18n::upstreamIssueMessage (getGlobalLanguageId(), upIssueMain),
                                         1.0f, juce::Colour (0xfff59e0b), GzzioLnF::uiFont (16.2f, true));
    else if (compareOn && toastVis <= 0.01f)
        vg_vivid::drawToastNotification (g, w,
                                         language->T ("原音比較中（エフェクトを通さない素のマイク声）", "Comparing Raw Dry Voice"),
                                         1.0f, juce::Colour (0xff00d8ff), GzzioLnF::uiFont (16.5f, true));
    else
        vg_vivid::drawToastNotification (g, w, vividToastText, toastVis, vividToastCol, GzzioLnF::uiFont (16.5f, true));
}

bool VocalGzzioContent::handleVividHeroMouseDown (juce::Point<int> pt)
{
    auto setParamReal = [this] (const char* id, float realVal)
    {
        if (auto* p = processor.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (realVal));
            p->endChangeGesture();
        }
    };

    if (! vividSyncroomPillRect.isEmpty() && vividSyncroomPillRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff10e89e));
        const bool next = ! processor.getSyncroomLiveMode();
        processor.setSyncroomLiveMode (next);
        showVividToast (next
            ? language->T ("SYNCROOM 0.0ms 合奏モード ON — 追加遅延ゼロ・2.85kHzバンド抜け・Aメロ浮上・-1.0dBTP不割ガード起動",
                           "SYNCROOM 0.0ms Live Mode ON — Zero latency, Band Pocket, Rider & -1.0 dBTP Guard active")
            : language->T ("SYNCROOM 0.0ms 合奏モード OFF — 通常スタジオ処理へ戻しました",
                           "SYNCROOM 0.0ms Live Mode OFF"),
            juce::Colour (0xff10e89e));
        repaint();
        return true;
    }
    if (! vividAutoMcPillRect.isEmpty() && vividAutoMcPillRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff00d8ff));
        processor.cycleAutoMcMode();
        const int mc = processor.getAutoMcMode();
        const juce::String msg = (mc == 1)
            ? language->T ("MC自動ドライ ON — 歌い終わって喋り出すと残響を自動で -18dB 絞り、歌い出すと自動で戻ります",
                           "Auto-MC Talk Dry ON — Automatically ducks reverb when speaking between songs")
            : (mc == 2)
                ? language->T ("MCトーク固定 DRY — 曲間トーク用に残響をロック減衰しました（もう一度押すと解除）",
                               "MC Talk Dry LOCKED — Reverb muted for inter-song chat")
                : language->T ("MC自動ドライ OFF — 常時リバーブ有効", "Auto-MC Talk Dry OFF");
        showVividToast (msg, mc == 2 ? juce::Colour (0xfff97316) : juce::Colour (0xff00d8ff));
        repaint();
        return true;
    }
    if (! vividAntiHowlPillRect.isEmpty() && vividAntiHowlPillRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xffa78bfa));
        const int uiEra    = processor.getActiveUiEra();
        const int maxModes = (uiEra >= 810) ? 8 : ((uiEra >= 680) ? 7 : ((uiEra >= 670) ? 6 : ((uiEra >= 660) ? 5 : ((uiEra >= 650) ? 4 : 3))));
        if (! processor.getSyncroomLiveMode() && processor.getSyncroomGuardMode() == 1)
        {
            processor.setSyncroomLiveMode (true);
            showVividToast (language->T ("SYNCROOM 0.0ms 合奏 ＋ ハウリング瞬間遮断・吹かれ防御・クリック音漏れ抑制を起動しました",
                                         "SYNCROOM 0.0ms Live + 0ms Anti-Howl, De-Plosive & Click-Bleed Guard Active"),
                            juce::Colour (0xffa78bfa));
        }
        else
        {
            processor.setSyncroomGuardMode ((processor.getSyncroomGuardMode() + 1) % maxModes);

            const int gm = processor.getSyncroomGuardMode();
            if (gm > 0 && ! processor.getSyncroomLiveMode())
                processor.setSyncroomLiveMode (true);
            const juce::String msg = (gm == 1)
                ? language->T ("ハウリング＆音漏れ防御 ON — 0.0msで突発ハウリング(-18dB)・吹かれ爆発・クリック音漏れを自動抑制します",
                               "0.0ms Anti-Howl, De-Plosive & Click-Bleed Guard ON")
                : (gm == 2)
                    ? language->T ("相手送り: 合奏超タイト ON — ハウリング防御に加え、合奏相手がテンポを取りやすいタイト残響に自動制御します",
                                   "Partner-Friendly Groove-Tight Space + Anti-Howl Guard ON")
                : (gm == 3)
                    ? language->T ("夜・小声フルボイス ON — 部屋のサー音は凍結したまま、小声でも声帯倍音の芯を0.0ms復元してバンドに負けない歌声へ増幅します",
                                   "Night Whisper-to-Full-Voice ON — 0.0ms glottal harmonic core synthesis & noise-freeze upward authority rider")
                : (gm == 4)
                    ? language->T ("吹かれ防御＆音程明瞭 ON — 0.0msでパ行の吹かれ・机衝撃・過大ブレスを整え、密閉イヤモニの骨導こもりを解消して音程芯を際立たせます",
                                   "0.0ms De-Plosive, Zero-Lisp Gasp Tamer & IEM Pitch-Focus Clarity ON")
                : (gm == 5)
                    ? language->T ("デュエット分離＆スマホ明瞭 ON — 0.0msで語頭子音リズムを際立たせ、2人の声被りを分離し、スマホ小型スピーカーでも低音を太く届けます",
                                   "0.0ms Duet Anti-Collision Pocket, Consonant Rhythm Snap & Smartphone Bass Translation ON")
                : (gm == 6)
                    ? language->T ("防音室浄化＆高音鎮静 ON — 0.0msでだんぼっち等の580Hz箱鳴り・密閉こもりを消し、サビ高音の3kHz耳刺さりをシルク鎮静＆距離ムラを自動補正します",
                                   "0.0ms Soundproof-Booth De-Boxer, High-Belt 3kHz Silk Tamer & Mic-Distance Balancer ON")
                : (gm == 7)
                    ? language->T ("オケ馴染み接着＆OBS不割 ON — 0.0msアナログテープ接着と歌唱中残響ダッキングで伴奏からの声浮きを消し、OBS/合奏合算でも割れない -3.5dBTP 安全天井を起動します",
                                   "0.0ms Abbey-Road Oke-Glue Tape Cohesion & OBS -3.5dBTP Safe-Headroom Ceiling ON")
                    : language->T ("ハウリング＆吹かれ防御 OFF", "SYNCROOM Guard OFF");
            const juce::Colour tCol = (gm == 7) ? juce::Colour (0xfffbbf24)
                                    : (gm == 6) ? juce::Colour (0xffe879f9)
                                    : (gm == 5) ? juce::Colour (0xff34d399)
                                    : (gm == 4) ? juce::Colour (0xff2dd4bf)
                                    : (gm == 3) ? juce::Colour (0xff38bdf8)
                                    : (gm == 2) ? juce::Colour (0xfff59e0b)
                                                : juce::Colour (0xffa78bfa);
            showVividToast (msg, tCol);
        }
        repaint();
        return true;
    }
    if (! vividBnModePillRect.isEmpty() && vividBnModePillRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xfffbbf24));
        const bool next = ! processor.getBnSpecialMode();
        processor.setBnSpecialMode (next);
        if (next && processor.apvts.getRawParameterValue ("revon")->load() < 0.5f && processor.getAutoMcMode() != 2)
        {
            setParamReal ("mod_hirogari", 1.0f);
            setParamReal ("revon", 1.0f);
            setParamReal ("rev_type", 3.0f);
            if (processor.apvts.getRawParameterValue ("revmix")->load() < 8.0f)
                setParamReal ("revmix", 24.0f);
            if (processor.apvts.getRawParameterValue ("duck")->load() < 15.0f)
                setParamReal ("duck", 46.0f);
        }
        overviewBackdropKey.w = 0;
        showVividToast (next
            ? language->T ("★ 特別版 BNモード ON — 落ちサビ30cm微熱チェスト＆息遣い・高音泣きミックス芯・50/58ms冬ホール開花を起動しました",
                           "★ Special BN Mode ON — 30cm intimate chest warmth, tearful mix-voice bridge & 50/58ms winter hall bloom active")
            : language->T ("★ 特別版 BNモード OFF — 通常スタジオ特性へ戻しました",
                           "★ Special BN Mode OFF"),
            juce::Colour (0xfffbbf24));
        repaint();
        return true;
    }
    if (! vividBrandVerRect.isEmpty() && vividBrandVerRect.expanded (4, 4).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        openLegacyVersionPopup (localAreaToGlobal (vividBrandVerRect));
        return true;
    }

    if (! vividPaletteBtnRect.isEmpty() && vividPaletteBtnRect.expanded (2, 3).contains (pt))
    {
        vividPressedBtnId = 40;
        triggerVividRipple (pt, juce::Colour (0xfff97316));
        openPresetPalette (0, vividPaletteBtnRect, false);
        repaint();
        return true;
    }
    static constexpr int kHeroClickMixMap[6] = { 0, 1, 2, 3, 4, 6 };
    for (int m = 0; m < 6; ++m)
    {
        if (! vividRefMixPillRects[(size_t) m].isEmpty() && vividRefMixPillRects[(size_t) m].expanded (2, 3).contains (pt))
        {
            vividPressedBtnId = 50 + m;
            triggerVividRipple (pt, m == 5 ? juce::Colour (0xfffbbf24) : juce::Colour (0xfff97316));
            applyReferenceMixPresetByIndex (kHeroClickMixMap[m], true);
            return true;
        }
    }
    if (! vividKeyPillRect.isEmpty() && vividKeyPillRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        openOverviewKeyPopup (localAreaToGlobal (vividKeyPillRect));
        return true;
    }
    if (! vividWaveCapsuleRect.isEmpty() && vividWaveCapsuleRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff10b981));
        if (processor.isStandalone())
            openStandaloneAudioSettings();
        else
            showVividToast (language->T ("マイク入力レベルが -24〜-6 dB（適正表示）に入るようインターフェースを調整してください",
                                         "Aim for -24 to -6 dB input level on your audio interface"),
                            juce::Colour (0xff10b981));
        return true;
    }

    if (themeMode != 2 && vividWorldPillRects[1].isEmpty()
        && ! vividWorldPillRects[0].isEmpty() && vividWorldPillRects[0].expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xfff97316));
        juce::PopupMenu m;
        m.addSectionHeader (language->T ("🎨 背景テーマ ＆ 日本の四季パノラマ切替", "🎨 Studio Theme & Four-Seasons Panorama"));
        m.addItem (1, language->T ("🎛 スタジオ黒 (Obsidian Studio Console)", "🎛 Obsidian Studio Dark"), true, themeMode == 0);
        m.addItem (2, language->T ("🌸 ゆるふわ・ひる (苺ミルクパティスリー)", "🌸 Yurufuwa Pastel Day"), true, themeMode == 1);
        m.addItem (3, language->T ("🌙 ゆるふわ・よる (夜カフェ・ベリー)", "🌙 Yurufuwa Berry Night"), true, themeMode == 8);
        m.addSeparator();
        const int curSeason = themePainter.getActiveSeasonIndex();
        m.addItem (10, language->T ("🌸 日本の四季：春・桜パノラマ", "🌸 Four Seasons: Spring Sakura"), true, themeMode == 2 && curSeason == 0);
        m.addItem (11, language->T ("🌊 日本の四季：夏・蒼海パノラマ", "🌊 Four Seasons: Summer Ocean"), true, themeMode == 2 && curSeason == 1);
        m.addItem (12, language->T ("🍁 日本の四季：秋・紅葉パノラマ", "🍁 Four Seasons: Autumn Maple"), true, themeMode == 2 && curSeason == 2);
        m.addItem (13, language->T ("❄️ 日本の四季：冬・銀雪パノラマ", "❄️ Four Seasons: Winter Snow"), true, themeMode == 2 && curSeason == 3);
        juce::Component::SafePointer<VocalGzzioContent> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (vividWorldPillRects[0])),
                         [safe] (int res)
                         {
                             if (safe == nullptr || res <= 0) return;
                             if (res == 1)      { safe->setThemeMode (0); safe->setOverviewLayoutMode (4, true); }
                             else if (res == 2) { safe->yuruNight = false; safe->setThemeMode (1); safe->setOverviewLayoutMode (4, true); }
                             else if (res == 3) { safe->yuruNight = true;  safe->setThemeMode (8); safe->setOverviewLayoutMode (4, true); }
                             else if (res >= 10 && res <= 13)
                             {
                                 safe->setThemeMode (2);
                                 safe->forceSeason (res - 10);
                                 safe->setOverviewLayoutMode (4, true);
                             }
                             safe->overviewBackdropKey.w = 0;
                             safe->repaint();
                         });
        return true;
    }
    for (int i = 0; i < 5; ++i)
    {
        if (! vividWorldPillRects[(size_t) i].isEmpty() && vividWorldPillRects[(size_t) i].expanded (2, 3).contains (pt))
        {
            triggerVividRipple (pt, juce::Colour (0xfff97316));
            if (i == 0)
            {
                setThemeMode (0);
                setOverviewLayoutMode (4, true);
            }
            else
            {
                setThemeMode (2);
                forceSeason (i - 1);
                setOverviewLayoutMode (4, true);
            }
            overviewBackdropKey.w = 0;
            repaint();
            return true;
        }
    }

    if (! vividTopMuteRect.isEmpty() && vividTopMuteRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xfff43f5e));
        processor.toggleCoughMute();
        syncQuickAssistButtons();
        showVividToast (processor.getCoughMute()
                            ? language->T ("🔇 マイク瞬間ミュート ON（8ms無音フェード・残響鳴り残りゼロ）", "🔇 Instant Mic Mute ON (8ms pop-free fade)")
                            : language->T ("🔊 マイクミュートを解除しました", "🔊 Mic Mute OFF"),
                        juce::Colour (0xfff43f5e));
        repaint();
        return true;
    }
    if (! vividTopLiteRect.isEmpty() && vividTopLiteRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff10e89e));
        const bool nextLite = ! (liteMode || processor.getDawLiveEcoMode());
        setLiteMode (nextLite);
        showVividToast (nextLite
                            ? language->T ("⚡ 超軽量モード ON — 描画＆高負荷補助DSPを最軽量化し、REAPER等の音途切れを防ぎます",
                                           "⚡ Ultra-Lite Mode ON — Minimized UI & heavy secondary DSP load for crackle-free DAW monitoring")
                            : language->T ("⚡ 超軽量モード OFF — 通常のフルスタジオ品質へ戻しました",
                                           "⚡ Ultra-Lite Mode OFF — Restored full studio quality"),
                        juce::Colour (0xff10e89e));
        return true;
    }
    if (! vividTopLangRect.isEmpty() && vividTopLangRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        openGlobalLanguagePopup (localAreaToGlobal (vividTopLangRect));
        return true;
    }
    if (! vividAccessBtnRect.isEmpty() && vividAccessBtnRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xfffbbf24));
        sizePopBtn.setBounds (vividAccessBtnRect);
        if (sizePopBtn.onClick)
            sizePopBtn.onClick();
        return true;
    }

    if (! vividOpenMainRect.isEmpty() && vividOpenMainRect.expanded (1, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xffff8a2a));
        setThemeMode (0);
        setOverviewLayoutMode (4, true);
        overviewBackdropKey.w = 0;
        showVividToast (language->T ("🎛 メイン（スタジオ黒コンソール）画面へ切り替えました", "Switched to Main Obsidian Studio Console"),
                        juce::Colour (0xffff8a2a));
        return true;
    }
    if (! vividOpenEasyRect.isEmpty() && vividOpenEasyRect.expanded (1, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff10e89e));
        setOverview (false);
        setAdvanced (false);
        resized();
        repaint();
        return true;
    }
    if (! vividOpenYuruRect.isEmpty() && vividOpenYuruRect.expanded (1, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xfff47296));
        const int nextTheme = (themeMode == 1) ? 8 : ((themeMode == 8) ? 1 : (yuruNight ? 8 : 1));
        yuruNight = (nextTheme == 8);
        setThemeMode (nextTheme);
        setOverviewLayoutMode (4, true);
        overviewBackdropKey.w = 0;
        showVividToast (nextTheme == 8
                            ? language->T ("🌙 ゆるふわ・よる（ベリーカフェ＆果汁グラス）画面へ切り替えました（もう一度押すと昼へ切替）",
                                           "Switched to Yurufuwa Night Berry Cafe (Click again for Day Patisserie)")
                            : language->T ("🌸 ゆるふわ（苺ミルクパティスリー＆果汁グラス）画面へ切り替えました（もう一度押すと夜へ切替）",
                                           "Switched to Yurufuwa Pastel Patisserie (Click again for Night Berry)"),
                        juce::Colour (0xfff47296));
        return true;
    }
    if (! vividOpenCarbonRect.isEmpty() && vividOpenCarbonRect.expanded (1, 3).contains (pt))
    {
        if (themeMode == 2) setThemeMode (0);
        setOverviewLayoutMode (0, true);
        return true;
    }
    if (! vividOpenDetailRect.isEmpty() && vividOpenDetailRect.expanded (1, 3).contains (pt))
    {
        setOverview (false);
        setAdvanced (true);
        resized();
        repaint();
        return true;
    }

    // 4. 4連スライドトグル（うた / 弾き語り / ハモリ / 返しミュート・原音比較）
    for (int r = 0; r < 4; ++r)
    {
        if (! vividRockerRects[(size_t) r].isEmpty() && vividRockerRects[(size_t) r].expanded (2, 3).contains (pt))
        {
            vividPressedBtnId = 20 + r;
            triggerVividRipple (pt, juce::Colour (0xff38bdf8));
            if (r == 0) // うた（抜け感ボーカル）
            {
                vividActiveScene  = 0;
                vividActiveRefMix = -1;
                finishPresetBox.setSelectedId (2, juce::sendNotificationSync);
                setParamReal ("mod_henshin", 1.0f);
                setParamReal ("at_on", 1.0f);
                showVividToast (language->T ("「うた（歌詞を前へ）」モードに切り替えました", "Switched to Vocal Forward Mode"),
                                juce::Colour (0xff38bdf8));
            }
            else if (r == 1) // 弾き語り（アコギ親密ポケット）
            {
                vividActiveScene  = 1;
                vividActiveRefMix = -1;
                finishPresetBox.setSelectedId (3, juce::sendNotificationSync);
                showVividToast (language->T ("「弾き語り（生楽器と溶け合う親密モード）」に切り替えました", "Switched to Acoustic Intimate Mode"),
                                juce::Colour (0xfff97316));
            }
            else if (r == 2) // ハモリ
            {
                const bool next = processor.apvts.getRawParameterValue ("jn_on")->load() <= 0.5f;
                setParamReal ("mod_henshin", 1.0f);
                setParamReal ("jn_on", next ? 1.0f : 0.0f);
                if (next && (int) processor.apvts.getRawParameterValue ("jn_harm")->load() == 0)
                    setParamReal ("jn_harm", 1.0f);
                showVividToast (next ? language->T ("ハモリ ON — 曲キーに合わせて透明コーラスを重ねます", "Harmony ON")
                                     : language->T ("ハモリ OFF", "Harmony OFF"),
                                juce::Colour (0xff10b981));
            }
            else if (r == 3) // 返しミュート / 原音比較
            {
                if (processor.isStandalone())
                {
                    const bool next = ! processor.getMonitorMute();
                    processor.setMonitorMute (next);
                    showVividToast (next ? language->T ("自分のヘッドホン返しをミュートしました（OBS配信音はそのまま出ます）", "Self-Monitor Muted")
                                         : language->T ("ヘッドホン返しミュートを解除しました", "Self-Monitor Active"),
                                    juce::Colour (0xfff43f5e));
                }
                else
                {
                    processor.compareBypass.store (! processor.compareBypass.load());
                }
            }
            repaint();
            return true;
        }
    }

    // 5. うた自動 / ノイズ学習
    if (! vividAutoSetupRect.isEmpty() && vividAutoSetupRect.expanded (2, 3).contains (pt))
    {
        vividPressedBtnId = 30;
        triggerVividRipple (pt, juce::Colour (0xfff97316));
        if (! gz::isTestDataIsolated() && processor.getInputLevel() < 0.0005f)
            vividShakeStartMs = juce::Time::getMillisecondCounter();
        vividAutoStartMs = juce::Time::getMillisecondCounter();
        if (songSetupButton.onClick) songSetupButton.onClick();
        else processor.requestAutoSetup (1);
        showVividToast (language->T ("うた自動測定を開始 — いつも通り数秒歌ってください", "Auto Setup Started — Sing for a few seconds"),
                        juce::Colour (0xfff97316));
        return true;
    }
    if (! vividLearnNoiseRect.isEmpty() && vividLearnNoiseRect.expanded (2, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff10b981));
        vividLearnStartMs = juce::Time::getMillisecondCounter();
        processor.requestDenoiseLearn();
        showVividToast (language->T ("ノイズ学習中 — 声を出さずに部屋の静けさを聴かせてください", "Learning Room Noise — Stay quiet briefly"),
                        juce::Colour (0xff10b981));
        return true;
    }

    // 6. 下部コントローラーデッキ（L1 / R1 / カルーセル / L2 / R2 / 7連象徴ボタン）
    if (! vividL1BtnRect.isEmpty() && vividL1BtnRect.expanded (4, 4).contains (pt))
    {
        vividPressedBtnId = 60;
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        processor.setPadTargetSlot ((processor.getPadTargetSlot() + 3) % 4);
        repaint();
        return true;
    }
    if (! vividR1BtnRect.isEmpty() && vividR1BtnRect.expanded (4, 4).contains (pt))
    {
        vividPressedBtnId = 61;
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        processor.setPadTargetSlot ((processor.getPadTargetSlot() + 1) % 4);
        repaint();
        return true;
    }
    if (! vividCarouselCardRects[0].isEmpty() && vividCarouselCardRects[0].contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        processor.setPadTargetSlot ((processor.getPadTargetSlot() + 3) % 4);
        repaint();
        return true;
    }
    if (! vividCarouselCardRects[2].isEmpty() && vividCarouselCardRects[2].contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        processor.setPadTargetSlot ((processor.getPadTargetSlot() + 1) % 4);
        repaint();
        return true;
    }
    if (! vividCarouselCardRects[1].isEmpty() && vividCarouselCardRects[1].contains (pt))
    {
        vividPressedBtnId = 62;
        triggerVividRipple (pt, juce::Colour (0xfff97316));
        if (processor.getPadTargetSlot() == 1)
            processor.setPadWahAmount (processor.getPadWahAmount() > 0.35f ? 0.0f : 0.72f);
        else
            processor.setPadTargetSlot ((processor.getPadTargetSlot() + 1) % 4);
        repaint();
        return true;
    }

    for (int i = 0; i < 7; ++i)
    {
        if (! vividActionBtnRects[(size_t) i].isEmpty() && vividActionBtnRects[(size_t) i].expanded (2, 3).contains (pt))
        {
            vividPressedBtnId = 70 + i;
            triggerVividRipple (pt, juce::Colour (0xfff97316));
            if (i == 0)
            {
                processor.toggleCoughMute();
                showVividToast (processor.getCoughMute() ? language->T ("咳払い瞬間ミュート ON", "Instant Mute ON")
                                                         : language->T ("ミュート解除", "Mute OFF"),
                                juce::Colour (0xfff43f5e));
            }
            else if (i == 1)
            {
                const bool next = processor.apvts.getRawParameterValue ("jn_on")->load() <= 0.5f;
                setParamReal ("mod_henshin", 1.0f);
                setParamReal ("jn_on", next ? 1.0f : 0.0f);
                showVividToast (next ? language->T ("ハモリ ON", "Harmony ON") : language->T ("ハモリ OFF", "Harmony OFF"),
                                juce::Colour (0xff10b981));
            }
            else if (i == 2)
            {
                const bool next = ! processor.getChorusBoostMode();
                processor.setChorusBoostMode (next);
                processor.setAutoChorusMode (false);
                showVividToast (next ? language->T ("サビ盛り上げ演出 ON", "Chorus Boost ON")
                                     : language->T ("サビ盛り上げ演出 OFF", "Chorus Boost OFF"),
                                juce::Colour (0xfff97316));
            }
            else if (i == 3)
            {
                vividCompareHeld = true;
                processor.compareBypass.store (true);
            }
            else if (i == 4)
            {
                const bool next = ! processor.getPadAmbientActive();
                processor.setPadAmbientActive (next);
                showVividToast (next ? language->T ("幻想アンビエント ON", "Ambient Bloom ON")
                                     : language->T ("幻想アンビエント OFF", "Ambient Bloom OFF"),
                                juce::Colour (0xff22d3ee));
            }
            else if (i == 5)
            {
                const bool next = ! processor.getPadRewriteDelayActive();
                processor.setPadRewriteDelayActive (next);
                showVividToast (next ? language->T ("刻みリピートディレイ ON", "Stutter Delay ON")
                                     : language->T ("刻みリピートディレイ OFF", "Stutter Delay OFF"),
                                juce::Colour (0xfffbbf24));
            }
            else if (i == 6)
            {
                const bool next = ! processor.getPadPingPongActive();
                processor.setPadPingPongActive (next);
                showVividToast (next ? language->T ("左右ピンポンディレイ ON", "Ping-Pong Delay ON")
                                     : language->T ("左右ピンポンディレイ OFF", "Ping-Pong Delay OFF"),
                                juce::Colour (0xff60a5fa));
            }
            repaint();
            return true;
        }
    }

    if (! vividGamepadMapRect.isEmpty() && vividGamepadMapRect.expanded (3, 3).contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff38bdf8));
        openGamepadMapPopup (localAreaToGlobal (vividGamepadMapRect));
        return true;
    }

    if (! vividL2ArcRect.isEmpty() && vividL2ArcRect.contains (pt))
    {
        triggerVividRipple (pt, juce::Colour (0xff00d8ff));
        processor.setPadWahAmount (0.0f);
        processor.setPadAmbientActive (false);
        processor.setPadRewriteDelayActive (false);
        processor.setPadPingPongActive (false);
        showVividToast (language->T ("↺ ライブ表現エフェクトを 0%（通常状態）へリセットしました", "↺ Live Expression FX reset to 0%"),
                        juce::Colour (0xff00d8ff));
        repaint();
        return true;
    }
    if (! vividR2ArcRect.isEmpty() && vividR2ArcRect.contains (pt))
    {
        vividDragging = 6;
        vividDragStartPt = pt;
        vividDragStartVal = processor.getPadWahAmount();
        handleVividHeroMouseDrag (pt);
        return true;
    }

    // 6b. v6.2.0 歌声ライブ音響ステージ上の 4つのアンカーノード直接ドラッグ（FabFilter方式）
    if (! vividAcousticStageRect.isEmpty() && vividAcousticStageRect.contains (pt))
    {
        int bestNode = -1;
        float bestDist = 28.0f;
        for (int n = 0; n < 4; ++n)
        {
            const float d = pt.toFloat().getDistanceFrom (vividStageNodePts[(size_t) n]);
            if (d < bestDist) { bestDist = d; bestNode = n; }
        }
        if (bestNode >= 0)
        {
            vividDragging = bestNode;
            vividDragStartPt = pt;
            if (bestNode == 0)      vividDragStartVal = processor.apvts.getRawParameterValue ("denoise")->load() / 100.0f;
            else if (bestNode == 1) vividDragStartVal = (processor.apvts.getRawParameterValue ("presence")->load() + 6.0f) / 15.0f;
            else if (bestNode == 2) vividDragStartVal = vividCoolWarmPos;
            else if (bestNode == 3) vividDragStartVal = juce::jlimit (0.0f, 1.0f, processor.apvts.getRawParameterValue ("revmix")->load() / 65.0f);
            repaint();
            return true;
        }
    }

    // 7. 5大メインコントロールのドラッグ開始
    for (int c = 0; c < 5; ++c)
    {
        if (! vividControlHitRects[(size_t) c].isEmpty() && vividControlHitRects[(size_t) c].contains (pt))
        {
            vividDragging = c;
            vividDragStartPt = pt;
            if (c == 0)
            {
                vividDragStartVal = processor.apvts.getRawParameterValue ("denoise")->load() / 100.0f;
                if (themeMode == 1 || themeMode == 8) handleVividHeroMouseDrag (pt);
            }
            else if (c == 1)
            {
                vividDragStartVal = (processor.apvts.getRawParameterValue ("presence")->load() + 6.0f) / 15.0f;
                if (themeMode == 1 || themeMode == 8) handleVividHeroMouseDrag (pt);
            }
            else if (c == 2)
            {
                vividDragStartVal = vividCoolWarmPos;
                handleVividHeroMouseDrag (pt);
            }
            else if (c == 3)
            {
                vividDragStartVal = juce::jlimit (0.0f, 1.0f, processor.apvts.getRawParameterValue ("revmix")->load() / 65.0f);
                if (themeMode == 2 || themeMode == 1 || themeMode == 8) handleVividHeroMouseDrag (pt);
            }
            else if (c == 4)
            {
                vividDragStartVal = juce::jlimit (0.0f, 1.0f, processor.getOutputVolumePct() / 160.0f);
            }
            return true;
        }
    }

    return false;
}

void VocalGzzioContent::handleVividHeroMouseDrag (juce::Point<int> pt)
{
    if (vividDragging < 0) return;

    auto setParamReal = [this] (const char* id, float realVal)
    {
        if (auto* p = processor.apvts.getParameter (id))
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (realVal));
    };

    const float dyNorm = (float) (vividDragStartPt.y - pt.y) / 180.0f;

    const bool isYuruDirectGlass = ((themeMode == 1 || themeMode == 8) && accessMode == 0);
    auto yuruGlassNorm = [&] (int ctrlIdx) noexcept
    {
        const auto hr = vividControlHitRects[(size_t) ctrlIdx];
        const float topY = (float) hr.getY() + 26.0f;
        const float hBar = juce::jmax (60.0f, (float) hr.getHeight() - 52.0f);
        return juce::jlimit (0.0f, 1.0f, 1.0f - ((float) pt.y - topY) / hBar);
    };

    if (vividDragging == 0) // クリーン（denoise 0..100%、ゆるふわ縦型グラスは高さへ直接追従！）
    {
        const float n = (isYuruDirectGlass && vividControlHitRects[0].contains (vividDragStartPt))
                        ? yuruGlassNorm (0)
                        : juce::jlimit (0.0f, 1.0f, vividDragStartVal + dyNorm);
        if (n > 0.01f) { setParamReal ("mod_souji", 1.0f); setParamReal ("dn_on", 1.0f); }
        setParamReal ("denoise", n * 100.0f);
    }
    else if (vividDragging == 1) // 声の抜け（presence -6..+9 dB + argon_focus 連動）
    {
        const float n = (isYuruDirectGlass && vividControlHitRects[1].contains (vividDragStartPt))
                        ? yuruGlassNorm (1)
                        : juce::jlimit (0.0f, 1.0f, vividDragStartVal + dyNorm);
        setParamReal ("mod_neiro", 1.0f);
        setParamReal ("presence", -6.0f + n * 15.0f);
        setParamReal ("argon_focus", 20.0f + n * 68.0f);
    }
    else if (vividDragging == 2) // クール ◀▶ あたたかい（水平スライダーまたは音響ステージ上下ドラッグ追従）
    {
        float n = 0.5f;
        if (themeMode != 2 && ! vividAcousticStageRect.isEmpty() && vividAcousticStageRect.contains (vividDragStartPt))
        {
            n = juce::jlimit (0.0f, 1.0f, vividDragStartVal + dyNorm);
        }
        else
        {
            const auto tr = (themeMode == 2) ? juce::Rectangle<int> (716, 640, 622, 40) : vividCoolWarmTrackRect.expanded (-16, 0);
            n = juce::jlimit (0.0f, 1.0f, (float) (pt.x - tr.getX()) / (float) juce::jmax (1, tr.getWidth()));
        }
        vividCoolWarmPos = n;
        setParamReal ("mod_neiro", 1.0f);
        setParamReal ("mod_totonoe", 1.0f);
        setParamReal ("drive",        n * 54.0f);
        setParamReal ("mud",          -4.2f + n * 4.6f);
        setParamReal ("argon_silk",   84.0f - n * 52.0f);
        setParamReal ("argon_velvet", 22.0f + n * 66.0f);
    }
    else if (vividDragging == 3) // ひろがり（ゆるふわ時は縦型グラス直接追従、四季時は水平、通常時は上下ドラッグ）
    {
        float n = 0.0f;
        if (themeMode == 2)
            n = juce::jlimit (0.0f, 1.0f, (float) (pt.x - 716) / 622.0f);
        else if (isYuruDirectGlass && vividControlHitRects[3].contains (vividDragStartPt))
            n = yuruGlassNorm (3);
        else
            n = juce::jlimit (0.0f, 1.0f, vividDragStartVal + dyNorm);
        if (n > 0.01f) { setParamReal ("mod_hirogari", 1.0f); setParamReal ("revon", 1.0f); }
        else           { setParamReal ("revon", 0.0f); }
        setParamReal ("revmix", n * 65.0f);
        setParamReal ("argon_halo", 0.0f);
    }
    else if (vividDragging == 4) // 声の大きさ（0..160%〜200%、右端100mmフェーダー直接クリック＆ドラッグ対応）
    {
        float n = 0.0f;
        if (themeMode == 2)
        {
            const float topY = (float) vividWedgeRect.getY() + 56.0f;
            const float hBar = (float) vividWedgeRect.getHeight() - 134.0f;
            n = juce::jlimit (0.0f, 1.25f, 1.0f - ((float) pt.y - topY) / juce::jmax (1.0f, hBar));
        }
        else if (vividWheelRect.expanded (12, 12).contains (vividDragStartPt))
        {
            const float topY = (float) vividWheelRect.getY() + 20.0f;
            const float hBar = (float) vividWheelRect.getHeight() - 40.0f;
            n = juce::jlimit (0.0f, 1.0f, 1.0f - ((float) pt.y - topY) / juce::jmax (1.0f, hBar));
        }
        else
        {
            n = juce::jlimit (0.0f, 1.25f, vividDragStartVal + dyNorm);
        }
        processor.setOutputVolumePct (std::round (n * 160.0f));
    }
    else if (vividDragging == 6) // R2 アナログトリガーポッド（水平/垂直ドラッグでワウ試奏可能）
    {
        const float nx = (float) (pt.x - (vividR2ArcRect.getX() + 10)) / (float) juce::jmax (1, vividR2ArcRect.getWidth() - 20);
        const float n  = juce::jlimit (0.0f, 1.0f, nx);
        processor.setPadTargetSlot (1);
        processor.setPadWahAmount (n);
    }
    repaint();
}

void VocalGzzioContent::handleVividHeroMouseUp()
{
    vividDragging     = -1;
    vividPressedBtnId = -1;
    if (vividCompareHeld)
    {
        vividCompareHeld = false;
        processor.compareBypass.store (false);
    }
    repaint();
}

bool VocalGzzioContent::handleVividHeroDoubleClick (juce::Point<int> pt)
{
    auto setParamReal = [this] (const char* id, float realVal)
    {
        if (auto* p = processor.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (realVal));
            p->endChangeGesture();
        }
    };

    if (vividControlHitRects[0].contains (pt)) { setParamReal ("denoise", 28.0f); repaint(); return true; }
    if (vividControlHitRects[1].contains (pt)) { setParamReal ("presence", 1.5f); repaint(); return true; }
    if (vividControlHitRects[2].contains (pt))
    {
        vividCoolWarmPos = 0.50f;
        setParamReal ("drive", 18.0f);
        setParamReal ("mud", -2.0f);
        setParamReal ("argon_silk", 54.0f);
        setParamReal ("argon_velvet", 54.0f);
        repaint();
        return true;
    }
    if (vividControlHitRects[3].contains (pt)) { setParamReal ("revmix", 24.0f); repaint(); return true; }
    if (vividControlHitRects[4].contains (pt)) { processor.setOutputVolumePct (100.0f); repaint(); return true; }
    return false;
}

bool VocalGzzioContent::handleVividHeroWheel (juce::Point<int> pt, float deltaNorm)
{
    auto setParamReal = [this] (const char* id, float realVal)
    {
        if (auto* p = processor.apvts.getParameter (id))
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (realVal));
    };

    if (vividControlHitRects[0].contains (pt))
    {
        const float next = juce::jlimit (0.0f, 100.0f, processor.apvts.getRawParameterValue ("denoise")->load() + deltaNorm * 100.0f);
        if (next > 0.5f) { setParamReal ("mod_souji", 1.0f); setParamReal ("dn_on", 1.0f); }
        setParamReal ("denoise", next);
        repaint();
        return true;
    }
    if (vividControlHitRects[1].contains (pt))
    {
        const float next = juce::jlimit (-6.0f, 9.0f, processor.apvts.getRawParameterValue ("presence")->load() + deltaNorm * 15.0f);
        setParamReal ("mod_neiro", 1.0f);
        setParamReal ("presence", next);
        repaint();
        return true;
    }
    if (vividControlHitRects[2].contains (pt))
    {
        vividCoolWarmPos = juce::jlimit (0.0f, 1.0f, vividCoolWarmPos + deltaNorm);
        setParamReal ("drive", vividCoolWarmPos * 54.0f);
        setParamReal ("argon_silk", 84.0f - vividCoolWarmPos * 52.0f);
        setParamReal ("argon_velvet", 22.0f + vividCoolWarmPos * 66.0f);
        repaint();
        return true;
    }
    if (vividControlHitRects[3].contains (pt))
    {
        const float next = juce::jlimit (0.0f, 80.0f, processor.apvts.getRawParameterValue ("revmix")->load() + deltaNorm * 65.0f);
        if (next > 0.5f) { setParamReal ("mod_hirogari", 1.0f); setParamReal ("revon", 1.0f); }
        setParamReal ("revmix", next);
        repaint();
        return true;
    }
    if (vividControlHitRects[4].contains (pt))
    {
        processor.setOutputVolumePct (std::round (juce::jlimit (0.0f, 200.0f, processor.getOutputVolumePct() + deltaNorm * 160.0f)));
        repaint();
        return true;
    }
    return false;
}

//==============================================================================
// v5.0: インタラクティブ・プリセットパレット（カーソル乗せリアルタイム解説＆音作りレシピプレビュー）
//   - プリセットを選ぶ「前」に、パレット内のカードへカーソルを合わせるだけで
//     詳しい説明・用途・7項目の音作りパラメータレシピが下部の大型解説ドック（および本体の案内欄）に即座に表示される
//   - 気に入ったプリセットをクリック（左クリック＝選択＆決定、右クリックまたは📌連続比較ON＝開いたまま試聴）で適用
//   - 上部タブで「★全体仕上がり(6種)」「①声質・発声・悩み(20種)」「②マイク・環境(20種)」「③曲調・ジャンル(20種)」「🎭キャラ声(6種)」を自在に横断可能
//==============================================================================
class PresetPalettePopup : public juce::Component,
                           public EditorPopupLifecycleHook
{
public:
    struct RecipeBar
    {
        juce::String label;
        juce::String valueText;
        float norm { 0.0f };
        juce::Colour colour;
    };
    struct CardSlot
    {
        int index { 0 };
        juce::Rectangle<int> bounds;
        juce::String categoryName;
    };
    struct SectionHeader
    {
        juce::String title;
        juce::Rectangle<int> bounds;
    };

    static juce::StringArray wrapPaletteText (const juce::Font& f, const juce::String& t, int width, int maxLines)
    {
        juce::StringArray out;
        if (t.isEmpty() || width <= 8 || maxLines <= 0) { out.add (t); return out; }
        juce::String rest = t;
        while (rest.isNotEmpty())
        {
            if (out.size() == maxLines - 1 || GzzioLnF::stringWidth (f, rest) <= width)
            {
                out.add (rest);
                break;
            }
            int n = 1;
            while (n < rest.length() && GzzioLnF::stringWidth (f, rest.substring (0, n + 1)) <= width)
                ++n;
            if (rest.substring (0, n).containsChar (' '))
            {
                const int sp = rest.substring (0, n + 1).lastIndexOfChar (' ');
                if (sp > 0) n = sp;
            }
            else
            {
                const juce::String head = rest.substring (0, n);
                for (int i = head.length() - 1; i >= n / 2; --i)
                {
                    if (head[i] == juce::juce_wchar (0x30FB)
                        || head[i] == juce::juce_wchar (0x3001)
                        || head[i] == juce::juce_wchar (0x3002))
                    {
                        n = i + 1;
                        break;
                    }
                }
            }
            out.add (rest.substring (0, n).trimEnd());
            rest = rest.substring (n).trimStart();
        }
        return out;
    }

    static void drawPaletteText (juce::Graphics& g,
                                 const juce::String& text,
                                 juce::Rectangle<int> bounds,
                                 juce::Justification just,
                                 float fontPx,
                                 bool bold,
                                 float minFontPx = 20.0f)
    {
        if (text.isEmpty() || bounds.getWidth() <= 4 || bounds.getHeight() <= 4)
            return;
        float fh = juce::jmin (fontPx, (float) bounds.getHeight() * 0.95f);
        juce::Font f = GzzioLnF::uiFont (fh, bold);
        const int availW = bounds.getWidth() - 2;
        while (fh > minFontPx && GzzioLnF::stringWidth (f, text) > availW)
        {
            fh -= 0.5f;
            f = GzzioLnF::uiFont (fh, bold);
        }
        g.setFont (f);
        g.drawFittedText (text, bounds, just, 1, 0.88f);
    }

    PresetPalettePopup (VocalGzzioContent& ownerContent, int initialTab, bool keepOpenByDefault)
        : owner (ownerContent),
          safeOwner (&ownerContent),
          language (ownerContent.language),
          activeTab (juce::jlimit (0, 4, initialTab)),
          keepOpen (keepOpenByDefault)
    {
        setComponentID ("presetPalette");
        setSize (1536, 752);
        rebuildLayout();
    }

    ~PresetPalettePopup() override
    {
        // v8.2.1: ModalComponentManager の次フレーム非同期破棄では owner (VocalGzzioContent) が既に解放済みのため、
        // detachBeforeEditorDestroyed() 実行後または safeOwner 消滅後は解放済み owner を絶対参照しない！
        if (! detached && safeOwner != nullptr)
        {
            safeOwner->finishPresetBox.hidePopup();
            safeOwner->voiceBox.hidePopup();
            safeOwner->micBox.hidePopup();
            safeOwner->eqPresetBox.hidePopup();
            safeOwner->charBox.hidePopup();
        }
    }

    void detachBeforeEditorDestroyed() noexcept override
    {
        detached = true;
    }

    void switchTab (int newTab)
    {
        if (detached || safeOwner == nullptr)
            return;
        newTab = juce::jlimit (0, 4, newTab);
        if (activeTab == newTab && ! cardSlots.empty())
            return;
        activeTab = newTab;
        hoveredIndex = -1;
        hoverEstablishedByMove = false;
        rebuildLayout();
        pushPreviewToOwner (inspectedIndex());
        repaint();
    }

    int currentSelectedIndexForTab (int tab) const noexcept
    {
        switch (tab)
        {
            case 0:
                if (owner.vividActiveRefMix >= 0 && owner.vividActiveRefMix < gzzio::kNumRefMixPresets)
                    return owner.vividActiveRefMix;
                return (owner.finishPresetBox.getSelectedId() > 0)
                     ? (gzzio::kNumRefMixPresets + owner.finishPresetBox.getSelectedId() - 1)
                     : -1;
            case 1: return owner.voiceBox.getSelectedId() - 1;
            case 2: return owner.micBox.getSelectedId() - 1;
            case 3: return owner.eqPresetBox.getSelectedId() - 1;
            case 4: return owner.charBox.getSelectedId() - 1;
            default: return -1;
        }
    }

    int itemCountForTab (int tab) const noexcept
    {
        switch (tab)
        {
            case 0: return gzzio::kNumRefMixPresets + gzzio::kNumFinishPresets;
            case 1: return gzzio::kNumVoicePresets;
            case 2: return gzzio::kNumMicPresets;
            case 3: return gzzio::kNumEqPresets;
            case 4: return gzzio::kNumCharPresets;
            default: return 0;
        }
    }

    int inspectedIndex() const noexcept
    {
        if (hoveredIndex >= 0 && hoveredIndex < itemCountForTab (activeTab))
            return hoveredIndex;
        const int sel = currentSelectedIndexForTab (activeTab);
        if (sel >= 0 && sel < itemCountForTab (activeTab))
            return sel;
        return 0;
    }

    juce::Colour tabAccent (int tab) const noexcept
    {
        switch (tab)
        {
            case 0: return Palette::yellow;
            case 1: return Palette::salmon;
            case 2: return Palette::ice;
            case 3: return Palette::green;
            default: return Palette::blue;
        }
    }

    juce::String itemName (int tab, int idx) const
    {
        const bool en = language->english;
        switch (tab)
        {
            case 0:
            {
                if (idx < gzzio::kNumRefMixPresets)
                {
                    const auto& rm = gzzio::kRefMixPresets[juce::jlimit (0, gzzio::kNumRefMixPresets - 1, idx)];
                    return juce::String::fromUTF8 (en ? rm.nameEn : rm.name);
                }
                const int fIdx = juce::jlimit (0, gzzio::kNumFinishPresets - 1, idx - gzzio::kNumRefMixPresets);
                const auto& p = gzzio::kFinishPresets[fIdx];
                return juce::String::fromUTF8 (en ? p.nameEn : p.name);
            }
            case 1:
            {
                const auto& p = gzzio::kVoicePresets[juce::jlimit (0, gzzio::kNumVoicePresets - 1, idx)];
                return juce::String::fromUTF8 (en ? p.nameEn : p.name);
            }
            case 2:
            {
                const auto& p = gzzio::kMicPresets[juce::jlimit (0, gzzio::kNumMicPresets - 1, idx)];
                return juce::String::fromUTF8 (en ? p.name : p.nameJa);
            }
            case 3:
            {
                const auto& p = gzzio::kEqPresets[juce::jlimit (0, gzzio::kNumEqPresets - 1, idx)];
                return juce::String::fromUTF8 (en ? p.nameEn : p.name);
            }
            default:
            {
                const auto& p = gzzio::kCharPresets[juce::jlimit (0, gzzio::kNumCharPresets - 1, idx)];
                return juce::String::fromUTF8 (en ? p.nameEn : p.name);
            }
        }
    }

    juce::String itemDescription (int tab, int idx) const
    {
        const bool en = language->english;
        switch (tab)
        {
            case 0:
            {
                if (idx < gzzio::kNumRefMixPresets)
                {
                    const auto& rm = gzzio::kRefMixPresets[juce::jlimit (0, gzzio::kNumRefMixPresets - 1, idx)];
                    return juce::String::fromUTF8 (en ? rm.descEn : rm.desc);
                }
                const int fIdx = juce::jlimit (0, gzzio::kNumFinishPresets - 1, idx - gzzio::kNumRefMixPresets);
                const auto& p = gzzio::kFinishPresets[fIdx];
                return juce::String::fromUTF8 (en ? p.descEn : p.desc);
            }
            case 1:
            {
                const auto& p = gzzio::kVoicePresets[juce::jlimit (0, gzzio::kNumVoicePresets - 1, idx)];
                return juce::String::fromUTF8 (en ? p.descEn : p.desc);
            }
            case 2:
            {
                const auto& p = gzzio::kMicPresets[juce::jlimit (0, gzzio::kNumMicPresets - 1, idx)];
                return juce::String::fromUTF8 (en ? p.descEn : p.desc);
            }
            case 3:
            {
                const auto& p = gzzio::kEqPresets[juce::jlimit (0, gzzio::kNumEqPresets - 1, idx)];
                return juce::String::fromUTF8 (en ? p.descEn : p.desc);
            }
            default:
            {
                const auto& p = gzzio::kCharPresets[juce::jlimit (0, gzzio::kNumCharPresets - 1, idx)];
                if (! en) return juce::String::fromUTF8 (p.desc);
                if (p.vcOn)
                    return juce::String::fromUTF8 (p.nameEn) + ": Pitch " + juce::String (p.vcPitch, 1)
                        + " st, Formant " + juce::String (p.vcForm, 1) + " st (Mix " + juce::String (p.vcMix, 0) + "%).";
                return juce::String::fromUTF8 (p.nameEn) + ": Robot " + juce::String (p.roboMix, 0)
                    + "% (" + juce::String (p.roboFreq, 0) + " Hz) + Megaphone " + juce::String (p.megaAmt, 0) + "%.";
            }
        }
    }

    juce::String itemQuickTag (int tab, int idx) const
    {
        switch (tab)
        {
            case 0:
            {
                if (idx < gzzio::kNumRefMixPresets)
                {
                    const auto& rm = gzzio::kRefMixPresets[juce::jlimit (0, gzzio::kNumRefMixPresets - 1, idx)];
                    return (rm.harmonyOn ? language->T ("透明ハモリON / ", "Harmony ON / ") : language->T ("圧縮 ", "Comp "))
                         + juce::String ((int) rm.level) + "% / Rev " + juce::String ((int) rm.reverb) + "%";
                }
                const int fIdx = juce::jlimit (0, gzzio::kNumFinishPresets - 1, idx - gzzio::kNumRefMixPresets);
                const auto& p = gzzio::kFinishPresets[fIdx];
                return language->T ("ならし圧縮 ", "Comp ") + juce::String ((int) p.level) + "% / Rev " + juce::String ((int) p.reverb) + "%";
            }
            case 1:
            {
                const auto& p = gzzio::kVoicePresets[juce::jlimit (0, gzzio::kNumVoicePresets - 1, idx)];
                return "Velvet " + juce::String ((int) p.velvet) + "% / Silk " + juce::String ((int) p.silk) + "%";
            }
            case 2:
            {
                const auto& p = gzzio::kMicPresets[juce::jlimit (0, gzzio::kNumMicPresets - 1, idx)];
                return "HPF " + juce::String ((int) p.lc) + "Hz / Air " + (p.air >= 0.0f ? "+" : "") + juce::String (p.air, 1) + "dB";
            }
            case 3:
            {
                const auto& p = gzzio::kEqPresets[juce::jlimit (0, gzzio::kNumEqPresets - 1, idx)];
                return "Focus " + juce::String ((int) p.focus) + "% / Air +" + juce::String (p.air, 1) + "dB";
            }
            default:
            {
                const auto& p = gzzio::kCharPresets[juce::jlimit (0, gzzio::kNumCharPresets - 1, idx)];
                if (p.vcOn)
                {
                    auto fmtSt = [] (float v) { return (v >= 0.0f ? "+" : "") + juce::String (v, 1) + "st"; };
                    return "Pitch " + fmtSt (p.vcPitch) + " / Form " + fmtSt (p.vcForm);
                }
                return "Robo " + juce::String ((int) p.roboMix) + "% / Mega " + juce::String ((int) p.megaAmt) + "%";
            }
        }
    }

    std::vector<RecipeBar> itemRecipeBars (int tab, int idx) const
    {
        std::vector<RecipeBar> bars;
        auto fmtSignedDb = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
        switch (tab)
        {
            case 0:
            {
                if (idx < gzzio::kNumRefMixPresets)
                {
                    const auto& rm = gzzio::kRefMixPresets[juce::jlimit (0, gzzio::kNumRefMixPresets - 1, idx)];
                    bars.push_back ({ language->T ("ローカット", "Low Cut"),    juce::String ((int) rm.lowcut) + " Hz", juce::jlimit (0.0f, 1.0f, rm.lowcut / 160.0f), Palette::ice });
                    bars.push_back ({ language->T ("こもり整理", "Mud Cut"),    fmtSignedDb (rm.mud),                   juce::jlimit (0.0f, 1.0f, std::abs (rm.mud) / 6.0f), Palette::blue });
                    bars.push_back ({ language->T ("ならし圧縮", "Leveling"),   juce::String ((int) rm.level) + "%",    juce::jlimit (0.0f, 1.0f, rm.level / 100.0f), Palette::green });
                    bars.push_back ({ language->T ("ヌケ感",     "Presence"),   fmtSignedDb (rm.presence),              juce::jlimit (0.0f, 1.0f, (rm.presence + 4.0f) / 10.0f), Palette::yellow });
                    bars.push_back ({ language->T ("空気エアー", "Silk Air"),   juce::String ((int) rm.silk) + "%",     juce::jlimit (0.0f, 1.0f, rm.silk / 95.0f), Palette::ice });
                    bars.push_back ({ language->T ("リバーブ",   "Reverb"),     juce::String ((int) rm.reverb) + "%",   juce::jlimit (0.0f, 1.0f, rm.reverb / 50.0f), Palette::blue });
                    bars.push_back ({ language->T ("透明ハモリ", "Harmony"),    rm.harmonyOn ? (juce::String ((int) rm.harmonyMix) + "%") : "OFF", rm.harmonyOn ? juce::jlimit (0.1f, 1.0f, rm.harmonyMix / 40.0f) : 0.04f, Palette::salmon });
                    break;
                }
                const int fIdx = juce::jlimit (0, gzzio::kNumFinishPresets - 1, idx - gzzio::kNumRefMixPresets);
                const auto& p = gzzio::kFinishPresets[fIdx];
                bars.push_back ({ language->T ("ローカット", "Low Cut"),    juce::String ((int) p.lowcut) + " Hz", juce::jlimit (0.0f, 1.0f, p.lowcut / 160.0f), Palette::ice });
                bars.push_back ({ language->T ("こもり整理", "Mud Cut"),    fmtSignedDb (p.mud),                   juce::jlimit (0.0f, 1.0f, std::abs (p.mud) / 6.0f), Palette::blue });
                bars.push_back ({ language->T ("ならし圧縮", "Leveling"),   juce::String ((int) p.level) + "%",    juce::jlimit (0.0f, 1.0f, p.level / 100.0f), Palette::green });
                bars.push_back ({ language->T ("ヌケ感",     "Presence"),   fmtSignedDb (p.presence),              juce::jlimit (0.0f, 1.0f, (p.presence + 4.0f) / 10.0f), Palette::yellow });
                bars.push_back ({ language->T ("空気感",     "Air"),        fmtSignedDb (p.air),                   juce::jlimit (0.0f, 1.0f, p.air / 6.0f), Palette::ice });
                bars.push_back ({ language->T ("サ行おさえ", "De-Esser"),   juce::String ((int) p.deess) + "%",    juce::jlimit (0.0f, 1.0f, p.deess / 100.0f), Palette::salmon });
                bars.push_back ({ language->T ("リバーブ",   "Reverb"),     juce::String ((int) p.reverb) + "%",   juce::jlimit (0.0f, 1.0f, p.reverb / 50.0f), Palette::blue });
                break;
            }
            case 1:
            {
                const auto& p = gzzio::kVoicePresets[juce::jlimit (0, gzzio::kNumVoicePresets - 1, idx)];
                bars.push_back ({ language->T ("ならし圧縮", "Leveling"),   juce::String ((int) p.c2) + "%",       juce::jlimit (0.0f, 1.0f, p.c2 / 80.0f), Palette::green });
                bars.push_back ({ language->T ("音量キープ", "Auto Rider"), juce::String ((int) p.ride) + "%",     juce::jlimit (0.0f, 1.0f, p.ride / 85.0f), Palette::yellow });
                bars.push_back ({ language->T ("共振おさえ", "Smooth"),     juce::String ((int) p.res) + "%",      juce::jlimit (0.0f, 1.0f, p.res / 80.0f), Palette::blue });
                bars.push_back ({ language->T ("ことば子音", "Consonant"),  juce::String ((int) p.cons) + "%",     juce::jlimit (0.0f, 1.0f, p.cons / 60.0f), Palette::ice });
                bars.push_back ({ language->T ("倍音厚み",   "Velvet"),     juce::String ((int) p.velvet) + "%",   juce::jlimit (0.0f, 1.0f, p.velvet / 90.0f), Palette::salmon });
                bars.push_back ({ language->T ("声芯フォーカス","Focus"),   juce::String ((int) p.focus) + "%",    juce::jlimit (0.0f, 1.0f, p.focus / 90.0f), Palette::yellow });
                bars.push_back ({ language->T ("シルク空気感","Silk Air"),  juce::String ((int) p.silk) + "%",     juce::jlimit (0.0f, 1.0f, p.silk / 95.0f), Palette::ice });
                break;
            }
            case 2:
            {
                const auto& p = gzzio::kMicPresets[juce::jlimit (0, gzzio::kNumMicPresets - 1, idx)];
                bars.push_back ({ language->T ("ローカット", "Low Cut"),    juce::String ((int) p.lc) + " Hz",     juce::jlimit (0.0f, 1.0f, p.lc / 150.0f), Palette::ice });
                bars.push_back ({ language->T ("近接こもり", "Mud Cut"),    fmtSignedDb (p.mud),                   juce::jlimit (0.0f, 1.0f, std::abs (p.mud) / 6.0f), Palette::blue });
                bars.push_back ({ language->T ("耳痛ピーク", "Harsh Cut"),  fmtSignedDb (p.harsh),                 juce::jlimit (0.0f, 1.0f, std::abs (p.harsh) / 5.0f), Palette::salmon });
                bars.push_back ({ language->T ("高域エアー", "Air Comp"),   fmtSignedDb (p.air),                   juce::jlimit (0.0f, 1.0f, (p.air + 1.0f) / 6.0f), Palette::yellow });
                bars.push_back ({ language->T ("サ行おさえ", "De-Esser"),   juce::String ((int) p.ds) + "%",       juce::jlimit (0.0f, 1.0f, p.ds / 80.0f), Palette::green });
                bars.push_back ({ language->T ("距離ならし", "Proximity"),  juce::String ((int) p.prox) + "%",     juce::jlimit (0.0f, 1.0f, p.prox / 90.0f), Palette::ice });
                bars.push_back ({ language->T ("吹かれ防止", "Pop Guard"),  juce::String ((int) p.pop) + "%",      juce::jlimit (0.0f, 1.0f, p.pop / 85.0f), Palette::salmon });
                break;
            }
            case 3:
            {
                const auto& p = gzzio::kEqPresets[juce::jlimit (0, gzzio::kNumEqPresets - 1, idx)];
                bars.push_back ({ language->T ("ローカット", "Low Cut"),    juce::String ((int) p.lc) + " Hz",     juce::jlimit (0.0f, 1.0f, p.lc / 140.0f), Palette::ice });
                bars.push_back ({ language->T ("中低域整理", "Mud Cut"),    fmtSignedDb (p.mud),                   juce::jlimit (0.0f, 1.0f, std::abs (p.mud) / 5.0f), Palette::blue });
                bars.push_back ({ language->T ("存在感ヌケ", "Presence"),   fmtSignedDb (p.pres),                  juce::jlimit (0.0f, 1.0f, p.pres / 5.0f), Palette::yellow });
                bars.push_back ({ language->T ("高域キラキラ","Air"),       fmtSignedDb (p.air),                   juce::jlimit (0.0f, 1.0f, p.air / 5.0f), Palette::ice });
                bars.push_back ({ language->T ("倍音ベルベット","Velvet"),  juce::String ((int) p.velvet) + "%",   juce::jlimit (0.0f, 1.0f, p.velvet / 90.0f), Palette::salmon });
                bars.push_back ({ language->T ("声芯フォーカス","Focus"),   juce::String ((int) p.focus) + "%",    juce::jlimit (0.0f, 1.0f, p.focus / 90.0f), Palette::green });
                bars.push_back ({ language->T ("3Dハロー空間","3D Halo"),   juce::String ((int) p.halo) + "%",     juce::jlimit (0.0f, 1.0f, p.halo / 75.0f), Palette::blue });
                break;
            }
            default:
            {
                const auto& p = gzzio::kCharPresets[juce::jlimit (0, gzzio::kNumCharPresets - 1, idx)];
                const char* megaJa[3] = { "拡声器", "ラジオ", "Lo-Fi" };
                const char* megaEn[3] = { "Bullhorn", "Radio", "Lo-Fi" };
                const int mt = juce::jlimit (0, 2, p.megaType);
                auto fmtSt = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " st"; };
                bars.push_back ({ language->T ("声の高さ",   "Pitch Shift"), fmtSt (p.vcPitch),                        juce::jlimit (0.0f, 1.0f, (p.vcPitch + 12.0f) / 24.0f), Palette::salmon });
                bars.push_back ({ language->T ("声質・体格", "Formant"),     fmtSt (p.vcForm),                         juce::jlimit (0.0f, 1.0f, (p.vcForm + 12.0f) / 24.0f),  Palette::yellow });
                bars.push_back ({ language->T ("ボイチェン量","VC Mix"),     juce::String ((int) (p.vcOn ? p.vcMix : 0.0f)) + "%", juce::jlimit (0.0f, 1.0f, (p.vcOn ? p.vcMix : 0.0f) / 100.0f), Palette::green });
                bars.push_back ({ language->T ("ロボ周波数", "Robo Freq"),  juce::String ((int) p.roboFreq) + " Hz",   juce::jlimit (0.0f, 1.0f, p.roboFreq / 350.0f), Palette::ice });
                bars.push_back ({ language->T ("ロボ声量",   "Robo Mix"),   juce::String ((int) p.roboMix) + "%",      juce::jlimit (0.0f, 1.0f, p.roboMix / 100.0f), Palette::blue });
                bars.push_back ({ language->T ("メガホン種別","Mega Type"), language->T (megaJa[mt], megaEn[mt]),      (float) (mt + 1) / 3.0f, Palette::yellow });
                bars.push_back ({ language->T ("メガホン量", "Mega Mix"),   juce::String ((int) p.megaAmt) + "%",      juce::jlimit (0.0f, 1.0f, p.megaAmt / 100.0f), Palette::salmon });
                break;
            }
        }
        return bars;
    }

    void pushPreviewToOwner (int idx)
    {
        if (idx < 0 || idx >= itemCountForTab (activeTab))
            return;
        const juce::String previewPrefix = language->T ("【プリセット解説プレビュー】", "[Preset Preview] ");
        const juce::String text = previewPrefix + itemName (activeTab, idx) + " — " + itemDescription (activeTab, idx);
        owner.overviewHint = text;
        owner.infoText     = text;
        if (activeTab == 4)
            owner.fxInfoText = text;
        if (owner.isOverview() && ! owner.overviewHelp.isEmpty())
            owner.repaint (owner.overviewHelp);
        else
            owner.repaint (0, owner.getHeight() - 160, owner.getWidth(), 160);
    }

    void applySelection (int tab, int idx, bool closeAfterSelect)
    {
        if (idx < 0 || idx >= itemCountForTab (tab))
            return;
        switch (tab)
        {
            case 0:
                if (idx < gzzio::kNumRefMixPresets)
                {
                    owner.applyReferenceMixPresetByIndex (idx, true);
                }
                else
                {
                    owner.vividActiveRefMix = -1;
                    owner.finishPresetBox.setSelectedId ((idx - gzzio::kNumRefMixPresets) + 1, juce::sendNotificationSync);
                }
                break;
            case 1: owner.voiceBox.setSelectedId        (idx + 1, juce::sendNotificationSync); break;
            case 2: owner.micBox.setSelectedId          (idx + 1, juce::sendNotificationSync); break;
            case 3: owner.eqPresetBox.setSelectedId     (idx + 1, juce::sendNotificationSync); break;
            case 4: owner.charBox.setSelectedId         (idx + 1, juce::sendNotificationSync); break;
            default: break;
        }
        owner.repaint();
        repaint();

        if (closeAfterSelect)
        {
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                cb->dismiss();
        }
    }

    void rebuildLayout()
    {
        cardSlots.clear();
        sectionHeaders.clear();

        keepOpenRect  = { getWidth() - 564, 6, 294, 36 };
        clearAxisRect = { getWidth() - 264, 6, 152, 36 };
        closeRect     = { getWidth() - 106, 6,  94, 36 };

        const int stripLeft  = 236;
        const int stripRight = keepOpenRect.getX() - 8;
        const int stripW     = (stripRight - stripLeft - 2 * 6) / 3;
        for (int a = 0; a < 3; ++a)
            comboStripRects[(size_t) a] = { stripLeft + a * (stripW + 6), 6, stripW, 36 };

        const int tabW = (getWidth() - 24 - 4 * 6) / 5;
        for (int t = 0; t < 5; ++t)
            tabRects[(size_t) t] = { 12 + t * (tabW + 6), 46, tabW, 46 };

        dockRect          = { 12, 560, getWidth() - 24, 186 };
        dockLargeModeRect = { dockRect.getX() + 430, dockRect.getY() + 5, 238, 32 };
        dockPrevRect      = { dockRect.getX() + 674, dockRect.getY() + 5, 102, 32 };
        dockNextRect      = { dockRect.getX() + 782, dockRect.getY() + 5, 102, 32 };
        dockAuditionRect  = { dockRect.getRight() - 624, dockRect.getY() + 5, 290, 32 };
        dockApplyRect     = { dockRect.getRight() - 326, dockRect.getY() + 5, 314, 32 };

        const int gridLeft = 12;
        const int gridW    = getWidth() - 24;
        const int colGap   = 12;
        const int colW     = (gridW - colGap) / 2;

        // ★ 6項目の大型カードタブ（全体仕上がり / キャラ声）は全幅見出し＋2列グリッド (750×136px)
        auto addFullWidthGroup = [&] (const juce::String& secTitle, int firstIdx, int endIdx, int cardH, int rowGap, int headerH)
        {
            int y = 96;
            sectionHeaders.push_back ({ secTitle, { gridLeft, y, gridW, headerH } });
            y += headerH + 4;
            const int count = endIdx - firstIdx;
            for (int i = 0; i < count; ++i)
            {
                const int col = i % 2;
                const int row = i / 2;
                const juce::Rectangle<int> r (gridLeft + col * (colW + colGap),
                                              y + row * (cardH + rowGap),
                                              colW, cardH);
                cardSlots.push_back ({ firstIdx + i, r, secTitle });
            }
        };

        // ★ 20項目タブは通常時: 左列(10項目)・右列(10項目)の独立2カラム段組み (750×37〜40px)、
        //    指が太い人向け「🖐 特大カード表示」時 (largeCardPage == 1 or 2):
        //    1ページ10項目 (左右5項目ずつ・高さ64〜76px・行間7〜8px = 通常の2倍高さ＆4倍隙間) で展開！
        int colY[2] = { 96, 96 };
        auto addColumnGroup = [&] (int col, const juce::String& secTitle, int firstIdx, int endIdx, int cardH, int rowGap, int headerH)
        {
            const int x = gridLeft + col * (colW + colGap);
            sectionHeaders.push_back ({ secTitle, { x, colY[col], colW, headerH } });
            colY[col] += headerH + 2;
            for (int idx = firstIdx; idx < endIdx; ++idx)
            {
                const juce::Rectangle<int> r (x, colY[col], colW, cardH);
                cardSlots.push_back ({ idx, r, secTitle });
                colY[col] += cardH + rowGap;
            }
            colY[col] += 4;
        };

        if (activeTab == 0)
        {
            addColumnGroup (0, language->T ("01 歌ってみた・SYNCROOM・特別版BNモード リファレンスMIX（10種・1クリック再現）",
                                            "01 Reference Vocal, SYNCROOM & Special BN Mode Recipes (10 Complete Setups)"),
                            0, gzzio::kNumRefMixPresets, 40, 3, 28);
            addColumnGroup (1, language->T ("02 基本の目的別・全体仕上がり（6種）",
                                            "02 Standard Quick Finish Presets (6 Types)"),
                            gzzio::kNumRefMixPresets, gzzio::kNumRefMixPresets + gzzio::kNumFinishPresets, 64, 6, 32);
        }
        else if (activeTab == 1)
        {
            if (largeCardPage == 1)
            {
                addColumnGroup (0, language->female_head(), 0,  4, 76, 8, 32);
                addColumnGroup (1, language->male_head(),   4, 10, 64, 7, 32);
            }
            else if (largeCardPage == 2)
            {
                addColumnGroup (0, language->voice_style_head(), 10, 14, 76, 8, 32);
                addColumnGroup (1, language->voice_fix_head(),   14, 20, 64, 7, 32);
            }
            else
            {
                addColumnGroup (0, language->female_head(),      0,  4, 37, 2, 29);
                addColumnGroup (0, language->male_head(),        4, 10, 37, 2, 29);
                addColumnGroup (1, language->voice_style_head(), 10, 14, 37, 2, 29);
                addColumnGroup (1, language->voice_fix_head(),   14, 20, 37, 2, 29);
            }
        }
        else if (activeTab == 2)
        {
            if (largeCardPage == 1)
            {
                addColumnGroup (0, language->dyn_head(),  0,  5, 76, 8, 32);
                addColumnGroup (1, language->cond_head(), 5, 10, 76, 8, 32);
            }
            else if (largeCardPage == 2)
            {
                addColumnGroup (0, language->env_head() + " (11-15)", 10, 15, 76, 8, 32);
                addColumnGroup (1, language->env_head() + " (16-20)", 15, 20, 76, 8, 32);
            }
            else
            {
                addColumnGroup (0, language->dyn_head(),   0,  5, 37, 2, 29);
                addColumnGroup (0, language->cond_head(),  5, 10, 37, 2, 29);
                addColumnGroup (1, language->env_head(),  10, 20, 40, 3, 29);
            }
        }
        else if (activeTab == 3)
        {
            if (largeCardPage == 1)
            {
                addColumnGroup (0, language->genre_anison_head(), 0,  5, 76, 8, 32);
                addColumnGroup (1, language->genre_rock_head(),   5, 10, 76, 8, 32);
            }
            else if (largeCardPage == 2)
            {
                addColumnGroup (0, language->genre_ballad_head(), 10, 16, 64, 7, 32);
                addColumnGroup (1, language->genre_talk_head(),   16, 20, 76, 8, 32);
            }
            else
            {
                addColumnGroup (0, language->genre_anison_head(),  0,  7, 37, 2, 29);
                addColumnGroup (0, language->genre_rock_head(),    7, 10, 37, 2, 29);
                addColumnGroup (1, language->genre_ballad_head(), 10, 16, 37, 2, 29);
                addColumnGroup (1, language->genre_talk_head(),   16, 20, 37, 2, 29);
            }
        }
        else
        {
            addColumnGroup (0, language->T ("01 ボイスチェンジャー（カワボ / イケボ / 声質変換 6種）",
                                            "01 Voice Changer (Pitch & Formant Shift - 6 Presets)"),
                            0, 6, 64, 7, 32);
            addColumnGroup (1, language->T ("02 特殊キャラ演出（ロボット / 宇宙人 / 電話 / 拡声器 6種）",
                                            "02 Character & Performance FX (Robot / Alien / Radio - 6 Presets)"),
                            6, gzzio::kNumCharPresets, 64, 7, 32);
        }
    }

    void resized() override
    {
        rebuildLayout();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto pt = e.getPosition();
        int newHoverCard = -1;
        for (const auto& c : cardSlots)
        {
            if (c.bounds.contains (pt))
            {
                newHoverCard = c.index;
                break;
            }
        }
        int newHoverTab = -1;
        for (int t = 0; t < 5; ++t)
        {
            if (tabRects[(size_t) t].contains (pt))
            {
                newHoverTab = t;
                break;
            }
        }

        if (newHoverCard != hoveredIndex || newHoverTab != hoveredTab)
        {
            hoveredIndex = newHoverCard;
            hoveredTab   = newHoverTab;
            hoverEstablishedByMove = (newHoverCard >= 0);
            if (hoveredIndex >= 0)
                pushPreviewToOwner (hoveredIndex);
            repaint();
        }
    }

    // ★ 指が太い人・タッチ操作対応：カード間の隙間（2〜8px）をタップしても空振りせず、
    //   指の中心座標に最も近いカードへ自動スナップする重心解決ヘルパー
    const CardSlot* findCardSlotAt (juce::Point<int> pt) const noexcept
    {
        for (const auto& c : cardSlots)
            if (c.bounds.contains (pt))
                return &c;

        const CardSlot* best = nullptr;
        int bestDistY = 15;
        for (const auto& c : cardSlots)
        {
            if (c.bounds.expanded (8, 12).contains (pt))
            {
                const int dy = std::abs (pt.y - c.bounds.getCentreY());
                if (dy < bestDistY)
                {
                    bestDistY = dy;
                    best = &c;
                }
            }
        }
        return best;
    }

    // ★ タブレットPC・タッチ画面対応（指スライド・スクラブプレビュー）：
    //   カード一覧の上を指やペンでなぞる（mouseDrag）だけで、カーソルホバーと同様に
    //   各プリセットの説明と7項目レシピがリアルタイムで下部ドックに切り替わる！
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (const auto* c = findCardSlotAt (e.getPosition()))
        {
            if (hoveredIndex != c->index)
            {
                hoveredIndex = c->index;
                hoverEstablishedByMove = false;
                pushPreviewToOwner (hoveredIndex);
                repaint();
            }
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoveredIndex != -1 || hoveredTab != -1)
        {
            hoveredIndex = -1;
            hoveredTab   = -1;
            hoverEstablishedByMove = false;
            repaint();
        }
    }

    void stepPresetBy (int delta)
    {
        const int count = itemCountForTab (activeTab);
        if (count <= 0) return;
        const int nextIdx = (inspectedIndex() + delta + count) % count;
        hoveredIndex = nextIdx;
        hoverEstablishedByMove = false;
        if (largeCardPage > 0 && count == 20)
        {
            const int neededPage = (nextIdx < 10) ? 1 : 2;
            if (largeCardPage != neededPage)
            {
                largeCardPage = neededPage;
                rebuildLayout();
            }
        }
        applySelection (activeTab, nextIdx, false);
        pushPreviewToOwner (nextIdx);
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (detached || safeOwner == nullptr)
            return;
        const auto pt = e.getPosition();

        if (closeRect.expanded (2, 4).contains (pt))
        {
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                cb->dismiss();
            return;
        }
        if (keepOpenRect.expanded (2, 4).contains (pt))
        {
            keepOpen = ! keepOpen;
            repaint();
            return;
        }
        if (clearAxisRect.expanded (2, 4).contains (pt))
        {
            owner.voiceBox.setSelectedId (0, juce::dontSendNotification);
            owner.micBox.setSelectedId (0, juce::dontSendNotification);
            owner.eqPresetBox.setSelectedId (0, juce::dontSendNotification);
            owner.processor.setUiStateProperty ("ui_voice_preset", 0);
            owner.processor.setUiStateProperty ("ui_mic_preset",   0);
            owner.processor.setUiStateProperty ("ui_eq_preset",    0);
            owner.overviewHint = language->T ("【3軸プリセット選択クリア】①声質・②マイク・③曲調の選択表示をクリアしました。",
                                              "[3-Axis Selection Cleared] Cleared Voice, Mic, and Genre preset selections.");
            owner.repaint();
            repaint();
            return;
        }

        // ★ 指が太い人向け：特大カード表示切替（「📋20一覧」➔「🖐特大 1-10」➔「🖐特大 11-20」）
        if (dockLargeModeRect.expanded (2, 4).contains (pt))
        {
            largeCardPage = (largeCardPage + 1) % 3;
            rebuildLayout();
            repaint();
            return;
        }

        // ★ 指が太い人向け：リストの細かい行を狙わずに親指連打で1つずつ前後へ試聴できる「◀ 前へ」「次へ ▶」ボタン
        if (dockPrevRect.expanded (2, 4).contains (pt))
        {
            stepPresetBy (-1);
            return;
        }
        if (dockNextRect.expanded (2, 4).contains (pt))
        {
            stepPresetBy (+1);
            return;
        }

        // ★ 下部ドック右上の大型タッチ／クリックボタン：
        //   「🔊 開いたまま試聴」と「✓ このプリセットで決定」（右クリック不要でタブレットでも快適操作）
        if (dockAuditionRect.expanded (2, 4).contains (pt))
        {
            applySelection (activeTab, inspectedIndex(), false);
            return;
        }
        if (dockApplyRect.expanded (2, 4).contains (pt))
        {
            applySelection (activeTab, inspectedIndex(), true);
            return;
        }

        for (int t = 0; t < 5; ++t)
        {
            if (tabRects[(size_t) t].expanded (2, 4).contains (pt))
            {
                switchTab (t);
                return;
            }
        }
        for (int a = 0; a < 3; ++a)
        {
            if (comboStripRects[(size_t) a].expanded (2, 4).contains (pt))
            {
                switchTab (a + 1);
                return;
            }
        }

        if (const auto* c = findCardSlotAt (pt))
        {
            const bool isRightOrShift = e.mods.isPopupMenu() || e.mods.isShiftDown();
            // ★ タブレット・タッチ操作対応（2ステップ・プレビュー＆決定方式）：
            //   タッチ操作（または事前のマウスホバー移動なしで直接カードをタップした場合）は、
            //   「1回目のタップ」ではパレットを閉じずにそのカードの説明と7項目レシピを下部ドックへプレビュー表示し、
            //   「同じカードをもう一度タップ（2回目）」または下部ドックの「[✓ このプリセットで決定]」で確定適用する！
            //   （マウスで事前にカーソルを乗せてホバープレビュー済みのカードをクリックした場合は1クリックで即決定）
            if ((e.source.isTouch() || ! hoverEstablishedByMove) && hoveredIndex != c->index && ! keepOpen && ! isRightOrShift)
            {
                hoveredIndex = c->index;
                hoverEstablishedByMove = false;
                pushPreviewToOwner (c->index);
                repaint();
                return;
            }
            hoveredIndex = c->index;
            const bool shouldClose = (! keepOpen) && (! isRightOrShift);
            applySelection (activeTab, c->index, shouldClose);
            return;
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto full = getLocalBounds().toFloat();
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (full, 12.0f);
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (full.reduced (0.5f), 12.0f, 1.6f);

        // ---- 1. 最上段：パレット見出し ＋ 3軸ステータス帯 ＋ 操作モードボタン群 (y = 6..42) ----
        g.setColour (Palette::ink);
        drawPaletteText (g,
                         language->T ("プリセット・パレット", "Preset Palette"),
                         { 14, 6, 218, 36 }, juce::Justification::centredLeft, 24.5f, true, 21.0f);

        const int selIds[3] = {
            owner.voiceBox.getSelectedId() - 1,
            owner.micBox.getSelectedId() - 1,
            owner.eqPresetBox.getSelectedId() - 1
        };
        const char* axisPrefixJa[3] = { "01 声質: ", "02 マイク: ", "03 曲調: " };
        const char* axisPrefixEn[3] = { "01 Voice: ", "02 Mic: ",   "03 Genre: " };
        for (int a = 0; a < 3; ++a)
        {
            const auto& sr = comboStripRects[(size_t) a];
            const bool hasSel = (selIds[a] >= 0 && selIds[a] < itemCountForTab (a + 1));
            const auto acc    = tabAccent (a + 1);
            g.setColour (hasSel ? acc.withAlpha (0.22f) : Palette::bgTop.darker (0.20f).withAlpha (0.72f));
            g.fillRoundedRectangle (sr.toFloat(), 7.0f);
            g.setColour (hasSel ? acc.withAlpha (0.88f) : Palette::panelLn.withAlpha (0.65f));
            g.drawRoundedRectangle (sr.toFloat().reduced (0.5f), 7.0f, hasSel ? 1.6f : 1.0f);
            juce::String valTxt = hasSel ? itemName (a + 1, selIds[a])
                                         : language->T ("未選択", "None");
            const int pPos = valTxt.indexOf (juce::String::fromUTF8 ("（"));
            if (pPos > 0) valTxt = valTxt.substring (0, pPos);
            g.setColour (hasSel ? Palette::ink : Palette::inkSoft);
            drawPaletteText (g, language->T (axisPrefixJa[a], axisPrefixEn[a]) + valTxt,
                             sr.reduced (8, 0), juce::Justification::centredLeft, 21.5f, true, 18.5f);
        }

        auto drawPillBtn = [&] (juce::Rectangle<int> r, bool active, juce::Colour col, const juce::String& txt)
        {
            const auto rf = r.toFloat();
            g.setColour (active ? col.withAlpha (0.28f) : Palette::panel2);
            g.fillRoundedRectangle (rf, 8.0f);
            g.setColour (active ? col : Palette::panelLn);
            g.drawRoundedRectangle (rf.reduced (0.5f), 8.0f, active ? 1.8f : 1.1f);
            g.setColour (active ? Palette::ink : Palette::inkSoft);
            drawPaletteText (g, txt, r.reduced (8, 0), juce::Justification::centred, 22.0f, true, 19.0f);
        };

        drawPillBtn (keepOpenRect, keepOpen, Palette::yellow,
                     keepOpen ? language->T ("開いたまま比較: ON", "Keep Open: ON")
                              : language->T ("クリックで即決定",   "Click & Close"));
        const bool any3Axis = (owner.voiceBox.getSelectedId() > 0 || owner.micBox.getSelectedId() > 0 || owner.eqPresetBox.getSelectedId() > 0);
        drawPillBtn (clearAxisRect, any3Axis, Palette::salmon,
                     language->T ("3軸クリア", "Clear 3-Axis"));
        drawPillBtn (closeRect, true, Palette::green,
                     language->T ("✓ 閉じる", "✓ Done"));

        // ---- 2. 5カテゴリ切替タブバー (y = 46..92, 26.5px太字) ----
        static const char* const kTabJa[5] = {
            "名盤MIX・仕上がり (16)",
            "01 声質・発声・悩み (20)",
            "02 マイク・環境補正 (20)",
            "03 曲調・ジャンル (20)",
            "04 ボイチェン・演出 (12)"
        };
        static const char* const kTabEn[5] = {
            "Ref MIX & Finish (16)",
            "01 Voice & Fix (20)",
            "02 Mic & Room (20)",
            "03 Genre & Style (20)",
            "04 Voice Changer (12)"
        };
        for (int t = 0; t < 5; ++t)
        {
            const auto& tr = tabRects[(size_t) t];
            const auto tf  = tr.toFloat();
            const bool isCur = (activeTab == t);
            const bool isHov = (hoveredTab == t);
            const auto acc   = tabAccent (t);
            g.setColour (isCur ? acc.withAlpha (0.32f) : isHov ? acc.withAlpha (0.18f) : Palette::panel2);
            g.fillRoundedRectangle (tf, 9.0f);
            if (isCur)
            {
                g.setColour (acc);
                g.fillRoundedRectangle (tf.getX() + 12.0f, tf.getBottom() - 4.2f, tf.getWidth() - 24.0f, 3.4f, 1.6f);
            }
            g.setColour (isCur ? acc : isHov ? acc.withAlpha (0.80f) : Palette::panelLn);
            g.drawRoundedRectangle (tf.reduced (0.5f), 9.0f, isCur ? 2.2f : 1.2f);
            g.setColour (isCur ? Palette::ink : Palette::inkSoft);
            drawPaletteText (g, language->T (kTabJa[t], kTabEn[t]),
                             tr.reduced (8, 0), juce::Justification::centred, 26.5f, true, 22.0f);
        }

        // ---- 3. カテゴリ見出し ＆ プリセットカード一覧 ----
        const auto activeAcc = tabAccent (activeTab);
        for (const auto& sh : sectionHeaders)
        {
            g.setColour (activeAcc.withAlpha (0.18f));
            g.fillRoundedRectangle (sh.bounds.toFloat(), 6.0f);
            g.setColour (activeAcc);
            g.fillRoundedRectangle ((float) sh.bounds.getX() + 4.0f, (float) sh.bounds.getY() + 4.0f,
                                    4.5f, (float) sh.bounds.getHeight() - 8.0f, 2.0f);
            g.setColour (Palette::ink);
            drawPaletteText (g, sh.title, sh.bounds.withTrimmedLeft (15), juce::Justification::centredLeft, 23.5f, true, 20.5f);
        }

        const int curSelected = currentSelectedIndexForTab (activeTab);
        const bool tallCards  = false;

        for (const auto& c : cardSlots)
        {
            const auto cf      = c.bounds.toFloat();
            const bool isSel   = (c.index == curSelected);
            const bool isHover = (c.index == hoveredIndex);

            g.setColour (isHover ? activeAcc.withAlpha (0.30f)
                       : isSel   ? activeAcc.withAlpha (0.20f)
                                 : Palette::panel2.withAlpha (0.94f));
            g.fillRoundedRectangle (cf, tallCards ? 10.0f : 7.0f);

            g.setColour (isHover ? activeAcc.brighter (0.18f)
                       : isSel   ? activeAcc
                                 : Palette::panelLn.withAlpha (0.72f));
            g.drawRoundedRectangle (cf.reduced (0.5f), tallCards ? 10.0f : 7.0f,
                                    isHover ? 2.2f : isSel ? 1.8f : 1.0f);

            // 左端の選択マーク / 番号バッジ
            const juce::Rectangle<int> markR (c.bounds.getX() + 6, c.bounds.getY() + (tallCards ? 6 : 3),
                                              36, tallCards ? 34 : (c.bounds.getHeight() - 6));
            if (isSel)
            {
                g.setColour (activeAcc);
                g.fillRoundedRectangle (markR.toFloat(), 5.0f);
                g.setColour (Palette::readableOn (activeAcc));
                drawPaletteText (g, juce::String::fromUTF8 ("✓"), markR, juce::Justification::centred, 24.0f, true, 20.0f);
            }
            else
            {
                g.setColour (isHover ? activeAcc.withAlpha (0.24f) : Palette::bgTop.darker (0.25f).withAlpha (0.60f));
                g.fillRoundedRectangle (markR.toFloat(), 5.0f);
                g.setColour (isHover ? activeAcc : Palette::inkSoft);
                drawPaletteText (g, juce::String (c.index + 1).paddedLeft ('0', 2), markR, juce::Justification::centred, 22.0f, true, 19.5f);
            }

            if (tallCards)
            {
                // ★全体仕上がり(6種) / 🎭キャラ声(6種) は大型カード (750×136px) で名前＋要約＋レシピタグも特大表示
                const juce::Rectangle<int> titleR (markR.getRight() + 10, c.bounds.getY() + 6, c.bounds.getWidth() - 256, 36);
                g.setColour (Palette::ink);
                drawPaletteText (g, itemName (activeTab, c.index), titleR, juce::Justification::centredLeft, 29.0f, true, 24.0f);

                const juce::Rectangle<int> tagR (c.bounds.getRight() - 202, c.bounds.getY() + 6, 194, 34);
                g.setColour (isHover ? activeAcc : Palette::bgTop.darker (0.25f).withAlpha (0.82f));
                g.fillRoundedRectangle (tagR.toFloat(), 7.0f);
                g.setColour (isHover ? Palette::readableOn (activeAcc) : Palette::inkSoft.brighter (0.12f));
                drawPaletteText (g, isHover ? language->T ("決定 / 再タップ", "Tap / Click")
                                            : itemQuickTag (activeTab, c.index),
                                 tagR.reduced (6, 0), juce::Justification::centred, 21.5f, true, 19.0f);

                // カード内の2行説明プレビュー（23.5px太字）
                const auto descFont = GzzioLnF::uiFont (23.5f, true);
                const auto descRows = wrapPaletteText (descFont, itemDescription (activeTab, c.index), c.bounds.getWidth() - 24, 2);
                g.setColour (Palette::inkSoft.brighter (0.18f));
                g.setFont (descFont);
                for (int r = 0; r < descRows.size(); ++r)
                    g.drawText (descRows[r],
                                juce::Rectangle<int> (c.bounds.getX() + 12, c.bounds.getY() + 46 + r * 28, c.bounds.getWidth() - 24, 28),
                                juce::Justification::centredLeft);

                // カード下部のクイックレシピ要約（22.5px太字）
                g.setColour (activeAcc.brighter (0.18f));
                drawPaletteText (g, itemQuickTag (activeTab, c.index),
                                 juce::Rectangle<int> (c.bounds.getX() + 12, c.bounds.getBottom() - 32, c.bounds.getWidth() - 24, 28),
                                 juce::Justification::centredLeft, 22.5f, true, 20.0f);
            }
            else if (c.bounds.getHeight() >= 60)
            {
                // ★ 指が太い人向け「特大カード表示」(750×64〜76px):
                //   上段に 27.5px 太字のプリセット名＋レシピタグ、下段に 21.5px 太字の1行説明を表示！
                const int tagW = isHover ? 176 : 186;
                const juce::Rectangle<int> tagR (c.bounds.getRight() - tagW - 6, c.bounds.getY() + 5, tagW, 30);
                g.setColour (isHover ? activeAcc : (isSel ? activeAcc.withAlpha (0.30f) : Palette::bgTop.darker (0.25f).withAlpha (0.82f)));
                g.fillRoundedRectangle (tagR.toFloat(), 6.0f);
                g.setColour (isHover ? Palette::readableOn (activeAcc) : (isSel ? Palette::ink : Palette::inkSoft.brighter (0.14f)));
                drawPaletteText (g, isHover ? language->T ("決定 / 再タップ", "Tap / Click")
                                  : isSel   ? language->T ("✓ 現在選択中",    "✓ Active")
                                            : itemQuickTag (activeTab, c.index),
                                 tagR.reduced (6, 0), juce::Justification::centred, 20.5f, true, 18.0f);

                const juce::Rectangle<int> titleR (markR.getRight() + 10, c.bounds.getY() + 4,
                                                   tagR.getX() - markR.getRight() - 16, 32);
                g.setColour (Palette::ink);
                drawPaletteText (g, itemName (activeTab, c.index), titleR, juce::Justification::centredLeft, 27.5f, true, 22.5f);

                const juce::Rectangle<int> descR (markR.getRight() + 10, c.bounds.getY() + 36,
                                                  c.bounds.getRight() - markR.getRight() - 18, c.bounds.getHeight() - 40);
                g.setColour (Palette::inkSoft.brighter (0.22f));
                drawPaletteText (g, itemDescription (activeTab, c.index), descR, juce::Justification::centredLeft, 21.5f, true, 18.5f);
            }
            else
            {
                // 20種パレット大型カード (750×37〜40px):
                // プリセット名を 26.5px 太字で画面いっぱいに大きく表示し、ホバー/選択時は右端にピルを出す
                int rightReserved = 8;
                if (isHover || isSel)
                {
                    const int tagW = isHover ? 168 : 114;
                    const juce::Rectangle<int> tagR (c.bounds.getRight() - tagW - 6, c.bounds.getY() + 3, tagW, c.bounds.getHeight() - 6);
                    g.setColour (isHover ? activeAcc : activeAcc.withAlpha (0.28f));
                    g.fillRoundedRectangle (tagR.toFloat(), 6.0f);
                    g.setColour (isHover ? Palette::readableOn (activeAcc) : Palette::ink);
                    drawPaletteText (g, isHover ? language->T ("決定 / 再タップ", "Tap / Click")
                                                : language->T ("✓ 選択中", "✓ Active"),
                                     tagR.reduced (6, 0), juce::Justification::centred, 22.5f, true, 19.5f);
                    rightReserved = tagW + 14;
                }

                const juce::Rectangle<int> nameR (markR.getRight() + 8, c.bounds.getY(),
                                                  c.bounds.getWidth() - (markR.getRight() - c.bounds.getX()) - 8 - rightReserved,
                                                  c.bounds.getHeight());

                const juce::String cardTitle = itemName (activeTab, c.index);
                const int parenPos = cardTitle.indexOf (juce::String::fromUTF8 ("（"));
                if (parenPos > 0)
                {
                    const juce::String mainPart = cardTitle.substring (0, parenPos);
                    const juce::String subPart  = cardTitle.substring (parenPos);
                    const juce::Font mainFont   = GzzioLnF::uiFont (26.5f, true);
                    const juce::Font subFont    = GzzioLnF::uiFont (23.5f, true);
                    const int mainW = GzzioLnF::stringWidth (mainFont, mainPart);
                    const int subW  = GzzioLnF::stringWidth (subFont, subPart);
                    if (mainW + subW + 6 <= nameR.getWidth())
                    {
                        g.setColour (Palette::ink);
                        g.setFont (mainFont);
                        g.drawText (mainPart, nameR.withWidth (mainW + 4), juce::Justification::centredLeft, false);

                        g.setColour (isHover || isSel ? Palette::ink : Palette::inkSoft.brighter (0.18f));
                        g.setFont (subFont);
                        g.drawText (subPart, nameR.withTrimmedLeft (mainW + 2), juce::Justification::centredLeft, false);
                    }
                    else
                    {
                        g.setColour (Palette::ink);
                        drawPaletteText (g, cardTitle, nameR, juce::Justification::centredLeft, 26.5f, true, 21.5f);
                    }
                }
                else
                {
                    g.setColour (Palette::ink);
                    drawPaletteText (g, cardTitle, nameR, juce::Justification::centredLeft, 26.5f, true, 21.5f);
                }
            }
        }

        // ---- 4. 下部「🔍 カーソル乗せリアルタイム解説 ＆ 7項目音作りレシピ」大型ドック (1512×186px) ----
        const auto df = dockRect.toFloat();
        g.setGradientFill (juce::ColourGradient (Palette::bgTop.darker (0.18f), df.getX(), df.getY(),
                                                 Palette::panel2.darker (0.10f), df.getX(), df.getBottom(), false));
        g.fillRoundedRectangle (df, 11.0f);
        g.setColour (hoveredIndex >= 0 ? activeAcc : Palette::panelLn.brighter (0.18f));
        g.drawRoundedRectangle (df.reduced (0.6f), 11.0f, hoveredIndex >= 0 ? 2.4f : 1.5f);

        const int inspIdx = inspectedIndex();
        const bool isInspSelected = (inspIdx == curSelected);

        // ドック1段目: 状態バッジ ＋ 指が太い人向け「特大カード切替」「◀ 前へ」「次へ ▶」 ＋ 「開いたまま試聴」「✓ このプリセットで決定」大型ボタン
        const juce::Rectangle<int> modeBadgeR (dockRect.getX() + 12, dockRect.getY() + 5, 412, 32);
        const auto badgeCol = (hoveredIndex >= 0) ? activeAcc : (isInspSelected ? Palette::green : Palette::blue);
        g.setColour (badgeCol.withAlpha (0.28f));
        g.fillRoundedRectangle (modeBadgeR.toFloat(), 6.0f);
        g.setColour (badgeCol);
        g.drawRoundedRectangle (modeBadgeR.toFloat().reduced (0.5f), 6.0f, 1.5f);
        g.setColour (Palette::ink);
        const juce::String modeTxt = (hoveredIndex >= 0)
            ? language->T ("● 解説プレビュー中（再タップで決定）", "● PREVIEWING (Tap again to apply)")
            : isInspSelected
                ? language->T ("✓ 現在選択中のプリセット解説", "✓ CURRENTLY SELECTED PRESET")
                : language->T ("カードにふれる／なぞると説明を表示", "Touch, drag or hover any card");
        drawPaletteText (g, modeTxt, modeBadgeR.reduced (6, 0), juce::Justification::centred, 21.0f, true, 18.5f);

        const juce::String largeModeTxt = (largeCardPage == 0)
            ? language->T ("特大カード (01-10)", "Large Cards (1-10)")
            : (largeCardPage == 1)
                ? language->T ("特大 (11-20へ) ▶", "Large (11-20) ▶")
                : language->T ("20項目一覧へ戻す", "All 20 View");
        drawPillBtn (dockLargeModeRect, largeCardPage > 0, Palette::yellow, largeModeTxt);
        drawPillBtn (dockPrevRect, false, Palette::inkSoft, language->T ("◀ 前へ", "◀ Prev"));
        drawPillBtn (dockNextRect, false, Palette::inkSoft, language->T ("次へ ▶", "Next ▶"));

        drawPillBtn (dockAuditionRect, true, Palette::ice,
                     language->T ("▶ 開いたまま試聴", "▶ Audition Here"));
        drawPillBtn (dockApplyRect, true, activeAcc,
                     language->T ("✓ このプリセットで決定", "✓ Apply & Close"));

        // ドック2段目: プリセット名（特大太字 31.0px）
        const juce::String fullTitle = itemName (activeTab, inspIdx)
            + (isInspSelected ? language->T ("  [✓ 現在選択中]", "  [✓ ACTIVE]") : "");
        g.setColour (activeAcc.brighter (0.20f));
        drawPaletteText (g, fullTitle,
                         { dockRect.getX() + 14, dockRect.getY() + 38, dockRect.getWidth() - 28, 36 },
                         juce::Justification::centredLeft, 31.0f, true, 24.0f);

        // ドック3段目: プリセット詳細説明文（折り返し2行・25.5px太字）
        const auto descFont = GzzioLnF::uiFont (25.5f, true);
        const auto descLines = wrapPaletteText (descFont, itemDescription (activeTab, inspIdx), dockRect.getWidth() - 28, 2);
        g.setColour (Palette::ink);
        g.setFont (descFont);
        for (int i = 0; i < descLines.size(); ++i)
        {
            g.drawText (descLines[i],
                        juce::Rectangle<int> (dockRect.getX() + 14, dockRect.getY() + 76 + i * 28, dockRect.getWidth() - 28, 28),
                        juce::Justification::centredLeft);
        }

        // ドック4段目: 音作りパラメータ・レシピメーターバー（最大7項目・22px太字大型表示）
        const auto bars = itemRecipeBars (activeTab, inspIdx);
        if (! bars.empty())
        {
            const int numB = (int) bars.size();
            const int gapB = 8;
            const int barW = (dockRect.getWidth() - 24 - (numB - 1) * gapB) / numB;
            const int barY = dockRect.getBottom() - 52;
            for (int b = 0; b < numB; ++b)
            {
                const juce::Rectangle<int> br (dockRect.getX() + 12 + b * (barW + gapB), barY, barW, 46);
                const auto bf = br.toFloat();
                g.setColour (Palette::panel.withAlpha (0.94f));
                g.fillRoundedRectangle (bf, 6.0f);
                g.setColour (Palette::panelLn.withAlpha (0.78f));
                g.drawRoundedRectangle (bf.reduced (0.5f), 6.0f, 1.1f);

                g.setColour (Palette::inkSoft.brighter (0.15f));
                drawPaletteText (g, bars[(size_t) b].label,
                                 { br.getX() + 6, br.getY() + 3, br.getWidth() - 84, 26 },
                                 juce::Justification::centredLeft, 21.5f, true, 18.5f);
                g.setColour (Palette::ink);
                drawPaletteText (g, bars[(size_t) b].valueText,
                                 { br.getRight() - 82, br.getY() + 3, 76, 26 },
                                 juce::Justification::centredRight, 23.0f, true, 19.5f);

                // メーターゲージ
                const juce::Rectangle<float> trackR (bf.getX() + 6.0f, bf.getBottom() - 11.0f, bf.getWidth() - 12.0f, 7.0f);
                g.setColour (Palette::bgTop.darker (0.35f));
                g.fillRoundedRectangle (trackR, 3.5f);
                const float fillW = trackR.getWidth() * juce::jlimit (0.04f, 1.0f, bars[(size_t) b].norm);
                g.setColour (bars[(size_t) b].colour);
                g.fillRoundedRectangle (trackR.withWidth (fillW), 3.5f);
            }
        }
    }

private:
    VocalGzzioContent& owner;
    juce::Component::SafePointer<VocalGzzioContent> safeOwner;
    bool detached { false };
    std::shared_ptr<tip::Language> language;
    int activeTab { 0 };
    int hoveredIndex { -1 };
    int hoveredTab { -1 };
    int largeCardPage { 0 }; // 0 = 20項目一覧, 1 = 🖐特大カード(01-10), 2 = 🖐特大カード(11-20)
    bool hoverEstablishedByMove { false };
    bool keepOpen { false };

    std::vector<CardSlot> cardSlots;
    std::vector<SectionHeader> sectionHeaders;
    std::array<juce::Rectangle<int>, 5> tabRects;
    std::array<juce::Rectangle<int>, 3> comboStripRects;
    juce::Rectangle<int> keepOpenRect, clearAxisRect, closeRect, dockRect, dockLargeModeRect, dockPrevRect, dockNextRect, dockAuditionRect, dockApplyRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetPalettePopup)
};

void VocalGzzioContent::openPresetPalette (int initialTab, juce::Rectangle<int> localAnchorBounds, bool keepOpenDefault)
{
    const juce::uint32 now = juce::Time::getMillisecondCounter();

    // すでにプリセットパレットが開いている場合：
    //  - クリック直後(350ms以内)の mouseUp 再発火なら無視して二重生成を防ぐ
    //  - 別のプリセット欄が押された場合はそのタブへ即座に切り替える
    for (auto* c : getChildren())
    {
        if (auto* box = dynamic_cast<juce::CallOutBox*> (c))
        {
            if (auto* pal = dynamic_cast<PresetPalettePopup*> (box->findChildWithID ("presetPalette")))
            {
                if (now - lastPaletteOpenMs < 350 && lastPaletteTab == initialTab)
                    return;
                pal->switchTab (initialTab);
                lastPaletteOpenMs = now;
                lastPaletteTab    = initialTab;
                return;
            }
        }
    }

    lastPaletteOpenMs = now;
    lastPaletteTab    = initialTab;

    auto panel = std::make_unique<PresetPalettePopup> (*this, initialTab, keepOpenDefault);
    panel->pushPreviewToOwner (panel->inspectedIndex());
    const juce::Rectangle<int> anchor = isOverview()
        ? juce::Rectangle<int> (getWidth() / 2 - 2, 108, 4, 2)
        : localAnchorBounds;
    auto& box = launchManagedCallOut (std::move (panel), anchor);
    box.setArrowSize (0.0f);
    box.updatePosition (anchor, { 0, 106, getWidth(), getHeight() - 106 });
}

void VocalGzzioContent::openPresetMatrixMenu (juce::Rectangle<int> anchorScreenBounds)
{
    openPresetPalette (1, getLocalArea (nullptr, anchorScreenBounds), true);
}
