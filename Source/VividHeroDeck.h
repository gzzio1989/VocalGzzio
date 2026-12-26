#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <array>

namespace vg_vivid
{

// PlayStation / Switch 共通の象徴ベクター記号（△ ○ × □ ◇）描画（絵文字依存ゼロ）
inline void drawSymbolGlyph (juce::Graphics& g, int symbolType, juce::Point<float> c, float r, juce::Colour col, float strokeW = 2.2f)
{
    g.setColour (col);
    if (symbolType == 0) // △ Triangle
    {
        juce::Path p;
        p.startNewSubPath (c.x, c.y - r * 0.95f);
        p.lineTo (c.x + r * 0.92f, c.y + r * 0.72f);
        p.lineTo (c.x - r * 0.92f, c.y + r * 0.72f);
        p.closeSubPath();
        g.strokePath (p, juce::PathStrokeType (strokeW, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }
    else if (symbolType == 1) // ○ Circle
    {
        g.drawEllipse (c.x - r * 0.84f, c.y - r * 0.84f, r * 1.68f, r * 1.68f, strokeW);
    }
    else if (symbolType == 2) // × Cross
    {
        const float d = r * 0.72f;
        g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d, strokeW);
        g.drawLine (c.x + d, c.y - d, c.x - d, c.y + d, strokeW);
    }
    else if (symbolType == 3) // □ Square
    {
        const float d = r * 0.76f;
        g.drawRoundedRectangle (c.x - d, c.y - d, d * 2.0f, d * 2.0f, 2.0f, strokeW);
    }
    else if (symbolType == 4) // ◇ Diamond
    {
        juce::Path p;
        p.startNewSubPath (c.x, c.y - r);
        p.lineTo (c.x + r * 0.88f, c.y);
        p.lineTo (c.x, c.y + r);
        p.lineTo (c.x - r * 0.88f, c.y);
        p.closeSubPath();
        g.strokePath (p, juce::PathStrokeType (strokeW, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }
}

inline void drawArrowGlyph (juce::Graphics& g, int dir, juce::Point<float> c, float r, juce::Colour col, float strokeW = 2.1f)
{
    g.setColour (col);
    juce::Path p;
    if (dir == 0) // Up
    {
        p.startNewSubPath (c.x, c.y + r * 0.85f);
        p.lineTo (c.x, c.y - r * 0.85f);
        p.startNewSubPath (c.x - r * 0.62f, c.y - r * 0.18f);
        p.lineTo (c.x, c.y - r * 0.85f);
        p.lineTo (c.x + r * 0.62f, c.y - r * 0.18f);
    }
    else if (dir == 1) // Right
    {
        p.startNewSubPath (c.x - r * 0.85f, c.y);
        p.lineTo (c.x + r * 0.85f, c.y);
        p.startNewSubPath (c.x + r * 0.18f, c.y - r * 0.62f);
        p.lineTo (c.x + r * 0.85f, c.y);
        p.lineTo (c.x + r * 0.18f, c.y + r * 0.62f);
    }
    else // Left
    {
        p.startNewSubPath (c.x + r * 0.85f, c.y);
        p.lineTo (c.x - r * 0.85f, c.y);
        p.startNewSubPath (c.x - r * 0.18f, c.y - r * 0.62f);
        p.lineTo (c.x - r * 0.85f, c.y);
        p.lineTo (c.x - r * 0.18f, c.y + r * 0.62f);
    }
    g.strokePath (p, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// スタジオラック外周の削り出し六角トルクスビス
inline void drawCornerScrew (juce::Graphics& g, juce::Point<float> c, float r = 4.4f)
{
    g.setColour (juce::Colour (0xff05070b));
    g.fillEllipse (c.x - r - 0.8f, c.y - r - 0.8f, (r + 0.8f) * 2.0f, (r + 0.8f) * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b3344), c.x - r, c.y - r,
                                             juce::Colour (0xff121620), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawEllipse (c.x - r + 0.4f, c.y - r + 0.4f, (r - 0.4f) * 2.0f, (r - 0.4f) * 2.0f, 0.8f);

    juce::Path hex;
    for (int i = 0; i < 6; ++i)
    {
        const float a = (float) i * juce::MathConstants<float>::twoPi / 6.0f + 0.25f;
        const float px = c.x + std::sin (a) * (r * 0.46f);
        const float py = c.y - std::cos (a) * (r * 0.46f);
        if (i == 0) hex.startNewSubPath (px, py); else hex.lineTo (px, py);
    }
    hex.closeSubPath();
    g.setColour (juce::Colour (0xff07090e));
    g.fillPath (hex);
}

// 凹型ダークガラス・セグメントドック（散らかった1px枠線ボタン群を1つの静謐なスタジオ溝に統合）
inline void drawRecessedDock (juce::Graphics& g, juce::Rectangle<float> r, float rad = 10.0f)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff06080d), r.getX(), r.getY(),
                                             juce::Colour (0xff0a0e16), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);

    // 上部の内側シャドウ＆下縁の微細キャッチライト
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f), r.getX() + rad * 0.7f, r.getRight() - rad * 0.7f);
    g.setColour (juce::Colour (0xff1e2636));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.045f));
    g.drawHorizontalLine (juce::roundToInt (r.getBottom() - 0.5f), r.getX() + rad * 0.7f, r.getRight() - rad * 0.7f);
}

// ヘアライン・アノダイズド金属モジュール筐体（基本ベイ）
inline void drawObsidianBay (juce::Graphics& g, juce::Rectangle<float> r, float rad = 13.0f)
{
    g.setColour (juce::Colours::black.withAlpha (0.58f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.5f), rad);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff171d29), r.getX(), r.getY(),
                                             juce::Colour (0xff0d1119), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);

    // 微細ブラッシュドヘアライン質感
    {
        juce::Path clip;
        clip.addRoundedRectangle (r.reduced (1.0f), rad - 1.0f);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (clip);
        for (int y = (int) r.getY() + 3; y < (int) r.getBottom() - 2; y += 3)
        {
            g.setColour ((y % 6 == 0) ? juce::Colours::white.withAlpha (0.014f)
                                      : juce::Colours::black.withAlpha (0.025f));
            g.drawHorizontalLine (y, r.getX() + 2.0f, r.getRight() - 2.0f);
        }
    }

    g.setColour (juce::Colour (0xff273144));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.085f));
    g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f), r.getX() + rad * 0.8f, r.getRight() - rad * 0.8f);
}

// 🌸 v7.0.0『ゆるふわ』パステル・パティスリー専用モジュールカード＆凹型溝描画（昼の苺ミルククリーム／夜のベリーカフェ両対応）
inline void drawPastelRecessedDock (juce::Graphics& g, juce::Rectangle<float> r, bool nightMode, float rad = 11.0f)
{
    g.setColour (nightMode ? juce::Colour (0xff1a1828) : juce::Colour (0xfff3ddd0));
    g.fillRoundedRectangle (r, rad);
    g.setColour (nightMode ? juce::Colour (0xff3c3756) : juce::Colour (0xffdfb5a4));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.1f);
}

inline void drawPastelBay (juce::Graphics& g, juce::Rectangle<float> r, bool nightMode, float rad = 14.0f)
{
    g.setColour (nightMode ? juce::Colours::black.withAlpha (0.38f) : juce::Colour (0xffc99582).withAlpha (0.20f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.0f), rad);

    g.setGradientFill (juce::ColourGradient (nightMode ? juce::Colour (0xff29263c) : juce::Colour (0xfffffcf9), r.getX(), r.getY(),
                                             nightMode ? juce::Colour (0xff201d30) : juce::Colour (0xfffff4ec), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    g.setColour (nightMode ? juce::Colour (0xff494468) : juce::Colour (0xffe0b7a6));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.2f);
}

inline void drawPastelModuleFrame (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour accentCol,
                                   const juce::String& idxTag, const juce::String& titleTxt,
                                   const juce::String& subTagTxt, const juce::Font& titleFont,
                                   const juce::Font& subFont, bool nightMode, bool hasBottomOled = true)
{
    drawPastelBay (g, r, nightMode, 15.0f);
    const juce::Rectangle<float> hdr (r.getX() + 1.0f, r.getY() + 1.0f, r.getWidth() - 2.0f, 35.0f);
    {
        juce::Path hClip;
        hClip.addRoundedRectangle (r.reduced (1.0f), 14.0f);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (hClip);
        g.setColour (accentCol.withAlpha (nightMode ? 0.18f : 0.13f));
        g.fillRect (hdr);
        g.setColour (accentCol);
        g.fillRoundedRectangle (r.getX() + 10.0f, r.getY() + 8.0f, 4.2f, 19.0f, 2.1f);
    }
    g.setColour (nightMode ? juce::Colour (0xff433e60) : juce::Colour (0xffe6c2b3));
    g.drawHorizontalLine (juce::roundToInt (hdr.getBottom()), r.getX() + 4.0f, r.getRight() - 4.0f);

    const juce::Rectangle<float> badge (r.getX() + 18.0f, r.getY() + 7.0f, 34.0f, 21.0f);
    g.setColour (accentCol.withAlpha (nightMode ? 0.28f : 0.18f));
    g.fillRoundedRectangle (badge, 7.0f);
    g.setColour (accentCol);
    g.drawRoundedRectangle (badge.reduced (0.4f), 7.0f, 1.2f);
    g.setFont (subFont);
    g.drawText (idxTag, badge.toNearestInt(), juce::Justification::centred, false);

    g.setColour (nightMode ? juce::Colour (0xfff5f0fa) : juce::Colour (0xff381e18));
    g.setFont (titleFont);
    g.drawText (titleTxt,
                juce::Rectangle<int> (juce::roundToInt (badge.getRight() + 8.0f), juce::roundToInt (r.getY() + 3.0f),
                                      juce::roundToInt (r.getWidth() - 144.0f), 28),
                juce::Justification::centredLeft, false);

    if (subTagTxt.isNotEmpty())
    {
        g.setColour (nightMode ? juce::Colour (0xffcbc5df) : juce::Colour (0xff6b4238));
        g.setFont (subFont);
        g.drawText (subTagTxt,
                    juce::Rectangle<int> (juce::roundToInt (r.getRight() - 108.0f), juce::roundToInt (r.getY() + 4.0f), 96, 26),
                    juce::Justification::centredRight, false);
    }

    if (hasBottomOled)
    {
        const juce::Rectangle<float> oled (r.getX() + 14.0f, r.getBottom() - 56.0f, r.getWidth() - 28.0f, 44.0f);
        drawPastelRecessedDock (g, oled, nightMode, 9.0f);
    }
}

// 🌸 v7.0.0 / v8.3.0『ゆるふわ』専用：縦型フルーツジュース・グラススライダー（縦方向に注がれる液面・氷・泡・ストローの直感操作感を完全復活！）
inline void drawPastelVerticalJuiceGlass (juce::Graphics& g, juce::Point<float> c, float r, float norm01,
                                          juce::Colour juiceTop, juce::Colour juiceDeep,
                                          bool bipolarCenterZero,
                                          const char* minLbl, const char* midLbl, const char* maxLbl,
                                          bool nightMode)
{
    const float v = juce::jlimit (0.0f, 1.0f, norm01);
    const juce::Colour inkCol  = nightMode ? juce::Colour (0xfff5f0fa) : juce::Colour (0xff47251d);
    const juce::Colour tickOff = nightMode ? juce::Colour (0xff564f78) : juce::Colour (0xffd5ada0);

    const float glassWTop = r * 1.18f;
    const float glassWBot = r * 0.90f;
    const float glassH    = r * 2.16f;
    const float topY      = c.y - glassH * 0.50f + 4.0f;
    const float botY      = topY + glassH;

    // 1. カフェストロー（グラス奥から斜め上へ）
    {
        const float strawX0 = c.x + glassWBot * 0.16f;
        const float strawY0 = botY - 12.0f;
        const float strawX1 = c.x + glassWTop * 0.44f;
        const float strawY1 = topY - 16.0f;
        g.setColour (nightMode ? juce::Colour (0xfffce7f3) : juce::Colours::white.withAlpha (0.94f));
        g.drawLine (strawX0, strawY0, strawX1, strawY1, 6.2f);
        g.setColour (juiceDeep.withAlpha (0.72f));
        g.drawLine (strawX0, strawY0, strawX1, strawY1, 2.6f);
    }

    // 2. テーパー付きクリスタルグラス外形パス
    juce::Path glassPath;
    glassPath.startNewSubPath (c.x - glassWTop * 0.5f, topY);
    glassPath.lineTo (c.x + glassWTop * 0.5f, topY);
    glassPath.lineTo (c.x + glassWBot * 0.5f, botY - 10.0f);
    glassPath.quadraticTo (c.x + glassWBot * 0.5f, botY, c.x + glassWBot * 0.5f - 10.0f, botY);
    glassPath.lineTo (c.x - glassWBot * 0.5f + 10.0f, botY);
    glassPath.quadraticTo (c.x - glassWBot * 0.5f, botY, c.x - glassWBot * 0.5f, botY - 10.0f);
    glassPath.closeSubPath();

    // グラス背面影＋透明感ベース
    g.setColour (nightMode ? juce::Colours::black.withAlpha (0.35f) : juce::Colour (0xffc99582).withAlpha (0.24f));
    g.fillEllipse (c.x - glassWBot * 0.52f, botY - 4.0f, glassWBot * 1.04f, 11.0f);
    g.setGradientFill (juce::ColourGradient (nightMode ? juce::Colour (0xff2b2640) : juce::Colour (0xfffffcf9), c.x, topY,
                                             nightMode ? juce::Colour (0xff1d1a2e) : juce::Colour (0xfffff1e8), c.x, botY, false));
    g.fillPath (glassPath);

    // 3. 縦方向に満たされるフルーツジュース液面＋氷キューブ＋シュワ泡（クリップ内描画）
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (glassPath);

        const float liqTop = botY - 6.0f - v * (glassH - 18.0f);
        if (v > 0.01f)
        {
            juce::Path liq;
            liq.startNewSubPath (c.x - glassWTop * 0.6f, botY + 4.0f);
            liq.lineTo (c.x - glassWTop * 0.6f, liqTop);
            liq.cubicTo (c.x - glassWTop * 0.18f, liqTop - 4.5f,
                         c.x + glassWTop * 0.18f, liqTop + 4.5f,
                         c.x + glassWTop * 0.6f,  liqTop);
            liq.lineTo (c.x + glassWTop * 0.6f, botY + 4.0f);
            liq.closeSubPath();

            g.setGradientFill (juce::ColourGradient (juiceTop.brighter (0.12f), c.x, liqTop,
                                                     juiceDeep, c.x, botY, false));
            g.fillPath (liq);

            // 氷キューブ（液面近くに浮かぶ半透明角氷）
            if (v > 0.22f)
            {
                const float iceY = juce::jmin (botY - 26.0f, liqTop + 8.0f);
                g.setColour (juce::Colours::white.withAlpha (nightMode ? 0.26f : 0.44f));
                g.fillRoundedRectangle (c.x - 16.0f, iceY, 15.0f, 14.0f, 3.5f);
                g.fillRoundedRectangle (c.x + 3.0f,  iceY + 5.0f, 13.0f, 12.0f, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.drawRoundedRectangle (c.x - 16.0f, iceY, 15.0f, 14.0f, 3.5f, 1.0f);
            }

            // 炭酸の小さな泡
            g.setColour (juce::Colours::white.withAlpha (0.50f));
            const float spanY = juce::jmax (12.0f, botY - 12.0f - liqTop);
            g.fillEllipse (c.x - 12.0f, liqTop + spanY * 0.28f, 4.2f, 4.2f);
            g.fillEllipse (c.x + 9.0f,  liqTop + spanY * 0.52f, 3.4f, 3.4f);
            g.fillEllipse (c.x - 3.0f,  liqTop + spanY * 0.74f, 2.8f, 2.8f);

            // クリーム色の液面メニスカス
            g.setColour (juce::Colours::white.withAlpha (0.78f));
            g.drawLine (c.x - glassWTop * 0.44f, liqTop + 0.8f, c.x + glassWTop * 0.44f, liqTop + 0.8f, 2.4f);
        }

        // 0dB 中央基準ライン（声の抜けバイポーラ用）
        if (bipolarCenterZero)
        {
            const float zeroY = botY - 6.0f - 0.40f * (glassH - 18.0f);
            g.setColour (inkCol.withAlpha (0.42f));
            g.drawHorizontalLine (juce::roundToInt (zeroY), c.x - glassWTop * 0.46f, c.x + glassWTop * 0.46f);
        }

        // グラス左側の光沢ハイライト
        g.setColour (juce::Colours::white.withAlpha (nightMode ? 0.16f : 0.52f));
        g.fillRoundedRectangle (c.x - glassWTop * 0.36f, topY + 10.0f, 6.5f, glassH - 26.0f, 3.2f);
    }

    // 4. グラス輪郭・飲み口リング
    g.setColour (nightMode ? juce::Colour (0xff6b6396) : juce::Colour (0xffd9a796));
    g.strokePath (glassPath, juce::PathStrokeType (2.0f));
    g.setColour (juce::Colours::white.withAlpha (nightMode ? 0.30f : 0.75f));
    g.drawLine (c.x - glassWTop * 0.46f, topY + 1.5f, c.x + glassWTop * 0.46f, topY + 1.5f, 2.0f);

    // 5. 右側の縦目盛り＆見やすいラベル（上=MAX / 中=MID / 下=MIN）
    const float scaleX = c.x + glassWTop * 0.5f + 8.0f;
    for (int i = 0; i <= 10; ++i)
    {
        const float ti = (float) i / 10.0f;
        const float ty = botY - 6.0f - ti * (glassH - 18.0f);
        const bool isMaj = (i == 0 || i == 5 || i == 10) || (bipolarCenterZero && i == 4);
        const bool lit   = bipolarCenterZero
            ? ((v >= 0.40f && ti >= 0.40f && ti <= v + 0.02f) || (v < 0.40f && ti <= 0.40f && ti >= v - 0.02f))
            : (ti <= v + 0.02f);
        g.setColour (lit ? juiceDeep : (isMaj ? inkCol.withAlpha (0.55f) : tickOff));
        g.drawLine (scaleX, ty, scaleX + (isMaj ? 10.0f : 5.5f), ty, isMaj ? 2.0f : 1.1f);
    }

    // 液面ポインタ三角（現在高さを一目で示す）
    const float curY = botY - 6.0f - v * (glassH - 18.0f);
    juce::Path ptr;
    ptr.addTriangle (scaleX - 1.0f, curY, scaleX - 8.5f, curY - 4.5f, scaleX - 8.5f, curY + 4.5f);
    g.setColour (juiceDeep);
    g.fillPath (ptr);

    g.setFont (juce::Font (juce::FontOptions (12.8f, juce::Font::bold)));
    g.setColour (inkCol);
    const int lx = juce::roundToInt (scaleX + 13.0f);
    g.drawText (maxLbl, juce::Rectangle<int> (lx, juce::roundToInt (topY + 2.0f), 46, 16), juce::Justification::centredLeft, false);
    g.drawText (midLbl, juce::Rectangle<int> (lx, juce::roundToInt (botY - 6.0f - (bipolarCenterZero ? 0.40f : 0.50f) * (glassH - 18.0f) - 8.0f), 46, 16), juce::Justification::centredLeft, false);
    g.drawText (minLbl, juce::Rectangle<int> (lx, juce::roundToInt (botY - 16.0f), 46, 16), juce::Justification::centredLeft, false);
}

// 🌸 v7.0.0『ゆるふわ』専用：フルーツ果汁グラス・ロータリーダイヤル（苺ミルク・メロンミント・ブルーベリーラベンダーの波打つ液面とパール縁）
inline void drawPastelJuiceKnob (juce::Graphics& g, juce::Point<float> c, float r, float norm01,
                                 juce::Colour juiceTop, juce::Colour juiceDeep,
                                 bool bipolarCenterZero,
                                 const char* minLbl, const char* midLbl, const char* maxLbl,
                                 bool nightMode)
{
    const float v   = juce::jlimit (0.0f, 1.0f, norm01);
    const float a0  = -juce::MathConstants<float>::pi * 0.76f;
    const float a1  =  juce::MathConstants<float>::pi * 0.76f;
    const float ang = a0 + v * (a1 - a0);
    const juce::Colour inkCol = nightMode ? juce::Colour (0xfff5f0fa) : juce::Colour (0xff47251d);
    const juce::Colour tickOff = nightMode ? juce::Colour (0xff564f78) : juce::Colour (0xffd5ada0);

    constexpr int kNumTicks = 31;
    const float tickR0 = r * 1.13f;
    for (int i = 0; i < kNumTicks; ++i)
    {
        const float ti = (float) i / (float) (kNumTicks - 1);
        const float ta = a0 + ti * (a1 - a0);
        const bool isMajor = (i % 6 == 0) || (i == kNumTicks / 2);
        const float len = isMajor ? 6.6f : 3.6f;
        const bool lit = bipolarCenterZero
            ? ((v >= 0.40f && ti >= 0.40f && ti <= v + 0.01f) || (v < 0.40f && ti <= 0.40f && ti >= v - 0.01f))
            : (ti <= v + 0.01f);
        g.setColour (lit ? juiceDeep : (isMajor ? inkCol.withAlpha (0.58f) : tickOff));
        g.drawLine (c.x + std::sin (ta) * tickR0, c.y - std::cos (ta) * tickR0,
                    c.x + std::sin (ta) * (tickR0 + len), c.y - std::cos (ta) * (tickR0 + len),
                    isMajor ? 1.9f : 1.1f);
    }

    g.setFont (juce::Font (juce::FontOptions (12.6f, juce::Font::bold)));
    g.setColour (inkCol);
    const float lblR = r * 1.34f;
    g.drawText (minLbl, juce::Rectangle<int> (juce::roundToInt (c.x + std::sin (a0) * lblR - 23.0f),
                                              juce::roundToInt (c.y - std::cos (a0) * lblR - 8.0f), 46, 16),
                juce::Justification::centred, false);
    g.drawText (midLbl, juce::Rectangle<int> (juce::roundToInt (c.x - 23.0f),
                                              juce::roundToInt (c.y - lblR - 10.0f), 46, 16),
                juce::Justification::centred, false);
    g.drawText (maxLbl, juce::Rectangle<int> (juce::roundToInt (c.x + std::sin (a1) * lblR - 21.0f),
                                              juce::roundToInt (c.y - std::cos (a1) * lblR - 8.0f), 46, 16),
                juce::Justification::centred, false);

    const float arcR = r * 1.02f;
    juce::Path trk;
    trk.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (nightMode ? juce::Colour (0xff1a1728) : juce::Colour (0xffeed5c8));
    g.strokePath (trk, juce::PathStrokeType (7.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (bipolarCenterZero)
    {
        const float zeroA = a0 + 0.40f * (a1 - a0);
        juce::Path litArc;
        litArc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (zeroA, ang), juce::jmax (zeroA, ang), true);
        g.setColour (juiceDeep);
        g.strokePath (litArc, juce::PathStrokeType (5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else if (v > 0.005f)
    {
        juce::Path litArc;
        litArc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, ang, true);
        g.setGradientFill (juce::ColourGradient (juiceTop, c.x - arcR, c.y, juiceDeep, c.x + arcR, c.y, false));
        g.strokePath (litArc, juce::PathStrokeType (5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // パールクリーム外輪 ＋ 透き通る果汁ガラス球体
    const float outerR = r * 0.88f;
    g.setColour (nightMode ? juce::Colours::black.withAlpha (0.42f) : juce::Colour (0xffc48b78).withAlpha (0.28f));
    g.fillEllipse (c.x - outerR, c.y - outerR + 4.5f, outerR * 2.0f, outerR * 2.0f);

    g.setGradientFill (juce::ColourGradient (nightMode ? juce::Colour (0xff494368) : juce::Colour (0xffffffff), c.x - outerR, c.y - outerR,
                                             nightMode ? juce::Colour (0xff27233a) : juce::Colour (0xfff0d4c6), c.x + outerR, c.y + outerR, false));
    g.fillEllipse (c.x - outerR, c.y - outerR, outerR * 2.0f, outerR * 2.0f);

    const float glassR = r * 0.77f;
    g.setGradientFill (juce::ColourGradient (nightMode ? juce::Colour (0xff231f35) : juce::Colour (0xfffffaf6), c.x, c.y - glassR,
                                             nightMode ? juce::Colour (0xff1a1728) : juce::Colour (0xfff9e7dc), c.x, c.y + glassR, false));
    g.fillEllipse (c.x - glassR, c.y - glassR, glassR * 2.0f, glassR * 2.0f);

    // 果汁液面の波打ちクリップ充填
    {
        juce::Path glassClip;
        glassClip.addEllipse (c.x - glassR + 1.5f, c.y - glassR + 1.5f, (glassR - 1.5f) * 2.0f, (glassR - 1.5f) * 2.0f);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (glassClip);

        const float fillRatio = juce::jlimit (0.16f, 0.92f, 0.16f + v * 0.76f);
        const float surfY = c.y + glassR - fillRatio * (glassR * 2.0f);
        juce::Path wave;
        wave.startNewSubPath (c.x - glassR - 4.0f, c.y + glassR + 4.0f);
        wave.lineTo (c.x - glassR - 4.0f, surfY);
        for (int s = 0; s <= 16; ++s)
        {
            const float wx = (c.x - glassR - 4.0f) + (float) s * ((glassR * 2.0f + 8.0f) / 16.0f);
            const float wy = surfY + std::sin ((float) s * 0.65f + v * 5.0f) * 3.4f;
            wave.lineTo (wx, wy);
        }
        wave.lineTo (c.x + glassR + 4.0f, c.y + glassR + 4.0f);
        wave.closeSubPath();

        g.setGradientFill (juce::ColourGradient (juiceTop.withAlpha (0.86f), c.x, surfY,
                                                 juiceDeep.withAlpha (0.94f), c.x, c.y + glassR, false));
        g.fillPath (wave);

        // 炭酸しゅわしゅわ気泡3粒
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.fillEllipse (c.x - glassR * 0.34f, juce::jmin (c.y + glassR * 0.45f, surfY + 14.0f), 4.6f, 4.6f);
        g.fillEllipse (c.x + glassR * 0.22f, juce::jmin (c.y + glassR * 0.55f, surfY + 22.0f), 3.4f, 3.4f);
    }

    // ガラス上部の三日月ハイライト ＆ パール縁取り針
    g.setColour (juce::Colours::white.withAlpha (nightMode ? 0.28f : 0.68f));
    g.drawEllipse (c.x - glassR + 1.0f, c.y - glassR + 1.0f, (glassR - 1.0f) * 2.0f, (glassR - 1.0f) * 2.0f, 1.4f);

    const float p0x = c.x + std::sin (ang) * (glassR * 0.24f), p0y = c.y - std::cos (ang) * (glassR * 0.24f);
    const float p1x = c.x + std::sin (ang) * (glassR * 0.88f), p1y = c.y - std::cos (ang) * (glassR * 0.88f);
    g.setColour (nightMode ? juce::Colour (0xff1c182b) : juce::Colour (0xff4a241b));
    g.drawLine (p0x, p0y, p1x, p1y, 5.2f);
    g.setColour (juce::Colours::white);
    g.drawLine (p0x, p0y, p1x, p1y, 2.5f);
}

// v6.2.0 / v6.6.0 精密ハードウェア・モジュールベイ（老眼特大くっきり枠・色弱CUD・かんたん3ステップバッジ対応）
inline void drawHardwareModuleFrame (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour accentCol,
                                     const juce::String& idxTag, const juce::String& titleTxt,
                                     const juce::String& subTagTxt, const juce::Font& titleFont,
                                     const juce::Font& subFont, bool hasBottomOled = true,
                                     int accessMode = 0)
{
    drawObsidianBay (g, r, 13.0f);
    if (accessMode == 1)
    {
        g.setColour (juce::Colour (0xff05080e));
        g.fillRoundedRectangle (r.reduced (1.0f), 12.0f);
        g.setColour (juce::Colour (0xffcbd5e1));
        g.drawRoundedRectangle (r.reduced (0.8f), 12.5f, 1.8f);
    }
    else if (accessMode == 3)
    {
        g.setColour (accentCol.withAlpha (0.55f));
        g.drawRoundedRectangle (r.reduced (0.7f), 12.5f, 1.5f);
    }

    // 上部ヘッダー溝（高さ 34px）
    const juce::Rectangle<float> hdr (r.getX() + 1.0f, r.getY() + 1.0f, r.getWidth() - 2.0f, 34.0f);
    {
        juce::Path hClip;
        hClip.addRoundedRectangle (r.reduced (1.0f), 12.0f);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (hClip);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0c1018), hdr.getX(), hdr.getY(),
                                                 juce::Colour (0xff101520), hdr.getX(), hdr.getBottom(), false));
        g.fillRect (hdr);

        // 左端アクセントキーライン
        g.setColour (accentCol.withAlpha (0.95f));
        g.fillRoundedRectangle (r.getX() + 10.0f, r.getY() + 8.0f, 3.8f, 19.0f, 1.8f);
    }
    g.setColour (accessMode == 1 ? juce::Colour (0xff64748b) : juce::Colour (0xff263246));
    g.drawHorizontalLine (juce::roundToInt (hdr.getBottom()), r.getX() + 2.0f, r.getRight() - 2.0f);

    // インデックスバッジ (01..04 / OUT)
    const juce::Rectangle<float> badge (r.getX() + 18.0f, r.getY() + 7.0f, 34.0f, 21.0f);
    g.setColour (accentCol.withAlpha (accessMode == 1 ? 0.28f : 0.20f));
    g.fillRoundedRectangle (badge, 5.0f);
    g.setColour (accentCol.withAlpha (0.90f));
    g.drawRoundedRectangle (badge.reduced (0.4f), 5.0f, 1.2f);
    g.setColour (accessMode == 1 ? juce::Colours::white : accentCol.brighter (0.45f));
    g.setFont (subFont);
    g.drawText (idxTag, badge.toNearestInt(), juce::Justification::centred, false);

    // モジュール見出し
    g.setColour (juce::Colours::white);
    g.setFont (titleFont);
    g.drawText (titleTxt,
                juce::Rectangle<int> (juce::roundToInt (badge.getRight() + 8.0f), juce::roundToInt (r.getY() + 3.0f),
                                      juce::roundToInt (r.getWidth() - 144.0f), 28),
                juce::Justification::centredLeft, false);

    // 右上スタジオ補助タグ（高視認コントラストに引き上げ・STEPガイド対応）
    if (subTagTxt.isNotEmpty())
    {
        if (accessMode == 2)
        {
            const juce::Rectangle<float> stepBox (r.getRight() - 96.0f, r.getY() + 7.0f, 86.0f, 21.0f);
            g.setColour (accentCol.withAlpha (0.26f));
            g.fillRoundedRectangle (stepBox, 5.0f);
            g.setColour (accentCol);
            g.drawRoundedRectangle (stepBox.reduced (0.4f), 5.0f, 1.2f);
            g.setColour (juce::Colours::white);
            g.setFont (subFont);
            g.drawText (subTagTxt, stepBox.toNearestInt(), juce::Justification::centred, false);
        }
        else
        {
            g.setColour (accessMode == 1 ? juce::Colour (0xffffea80) : juce::Colour (0xffb8c9df));
            g.setFont (subFont);
            g.drawText (subTagTxt,
                        juce::Rectangle<int> (juce::roundToInt (r.getRight() - 118.0f), juce::roundToInt (r.getY() + 4.0f), 106, 26),
                        juce::Justification::centredRight, false);
        }
    }

    // 下部凹型 OLED 数値リードアウトウィンドウ
    if (hasBottomOled)
    {
        const juce::Rectangle<float> oled (r.getX() + 14.0f, r.getBottom() - 56.0f, r.getWidth() - 28.0f, 44.0f);
        drawRecessedDock (g, oled, 9.0f);
        if (accessMode == 1)
        {
            g.setColour (juce::Colour (0xff94a3b8));
            g.drawRoundedRectangle (oled.reduced (0.5f), 9.0f, 1.4f);
        }
        else
        {
            g.setColour (accentCol.withAlpha (0.28f));
            g.drawHorizontalLine (juce::roundToInt (oled.getY() + 1.0f), oled.getX() + 10.0f, oled.getRight() - 10.0f);
        }
    }
}

// 精密ライトパイプ・インジケータアーク描画（先端グロービーズ付き）
inline void drawNeonArc (juce::Graphics& g, juce::Point<float> c, float radius, float aStart, float aEnd,
                         juce::Colour colStart, juce::Colour colEnd, float coreThickness = 4.6f, float glowAlpha = 0.30f,
                         bool drawTipBead = true)
{
    if (std::abs (aEnd - aStart) < 0.004f)
        return;

    juce::Path arc;
    arc.addCentredArc (c.x, c.y, radius, radius, 0.0f, aStart, aEnd, true);

    const juce::Colour midCol = colStart.interpolatedWith (colEnd, 0.55f);
    if (glowAlpha > 0.02f)
    {
        g.setColour (midCol.withAlpha (glowAlpha * 0.26f));
        g.strokePath (arc, juce::PathStrokeType (coreThickness * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float x0 = c.x + std::sin (aStart) * radius, y0 = c.y - std::cos (aStart) * radius;
    const float x1 = c.x + std::sin (aEnd)   * radius, y1 = c.y - std::cos (aEnd)   * radius;
    g.setGradientFill (juce::ColourGradient (colStart, x0, y0, colEnd, x1, y1, false));
    g.strokePath (arc, juce::PathStrokeType (coreThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setGradientFill (juce::ColourGradient (colStart.interpolatedWith (juce::Colours::white, 0.45f), x0, y0,
                                             colEnd.interpolatedWith   (juce::Colours::white, 0.55f), x1, y1, false));
    g.strokePath (arc, juce::PathStrokeType (coreThickness * 0.34f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (drawTipBead)
    {
        g.setColour (colEnd.withAlpha (0.35f));
        g.fillEllipse (x1 - coreThickness * 1.15f, y1 - coreThickness * 1.15f, coreThickness * 2.3f, coreThickness * 2.3f);
        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.fillEllipse (x1 - coreThickness * 0.42f, y1 - coreThickness * 0.42f, coreThickness * 0.84f, coreThickness * 0.84f);
    }
}

// ==============================================================================
// ★ v6.2.0 主役センターピース：『歌声ライブ音響＆倍音スペクトラム・ステージ』(Panoramic OLED Acoustic Stage)
//   - FabFilter Pro-Q 4 / Neural DSP / Universal Audio 水準のリアルタイム音響彫刻ビジュアライザー
//   - 実パラメータ（ローカット・ノイズ浄化・中低域寒暖・3.5kHz抜け・超高域保護De-Ess・シルク空気感・空間残響ハロー）
//     から複合音響カーブと48帯域倍音スペクトラムをリアルタイム描画し、4つの操作アンカーノード座標を返す
// ==============================================================================
struct AcousticStageParams
{
    float cleanNorm    { 0.28f };
    float lowcutHz     { 100.0f };
    float mudDb        { -3.0f };
    float presNorm     { 0.50f };
    float presDb       { 1.5f };
    float coolWarmNorm { 0.50f };
    float deessPct     { 35.0f };
    float airDb        { 2.5f };
    float silkPct      { 54.0f };
    float spaceNorm    { 0.25f };
    float liveIn01     { 0.35f };
    float liveOut01    { 0.45f };
    float detectedHz   { 0.0f };
    float pitchCorrSt  { 0.0f };
    float lufsShort    { -16.5f };
    float truePeakDb   { -1.8f };
    float compGrDb     { 0.0f };
    float deessGrDb    { 0.0f };
    bool  pitchOn      { true };
    bool  harmonyOn    { false };
    bool  showSyncroomControls { true };
    bool  showAntiHowlControl  { true };
    bool  syncroomOn   { false };
    int   autoMcMode   { 0 }; // 0=OFF, 1=AUTO(歌⇔MC自動), 2=LOCK(MC固定)
    int   guardMode    { 1 }; // 0=OFF, 1=ハウリング＆音漏れ防御, 2=相手送り:合奏超タイト, 3=夜・小声フルボイス, 4=吹かれ防御＆音程明瞭
    bool  mcTalkActive { false };
    bool  howlActive   { false };
    float howlNotchHz  { 0.0f };
    float howlCutDb    { 0.0f };
    float syncRiderDb  { 0.0f };
    float syncGuardDb  { 0.0f };
    float nightLiftDb  { 0.0f };
    bool  bnModeOn     { false };
    float bnBloomScale { 1.0f };
    int   accessMode   { 0 }; // 0=標準, 1=◉老眼特大くっきり, 2=★かんたん3ステップ, 3=●色弱配慮CUD
    juce::String activeMixLabel;
    juce::String activeMixShort;
    bool  english      { false };
    int   pastelMode   { 0 }; // 0=Studio Dark, 1=ゆるふわ昼クリーム, 2=ゆるふわ夜ベリー
    bool  liteMode     { false };
};

inline void drawVocalAcousticStage (juce::Graphics& g, juce::Rectangle<float> box,
                                    const AcousticStageParams& p,
                                    std::array<juce::Point<float>, 4>& outNodes,
                                    int activeDragIdx,
                                    const juce::Font& hudBoldFont,
                                    const juce::Font& hudSmallFont)
{
    const bool isPastelDay   = (p.pastelMode == 1 && p.accessMode != 1);
    const bool isPastelNight = (p.pastelMode == 2 && p.accessMode != 1);
    // 1. 外装ベゼル ＋ ディスプレイ面（ゆるふわ時は温かいローズアイボリー／ベリーベルベット仕様）
    if (isPastelDay || isPastelNight)
        drawPastelBay (g, box, isPastelNight, 14.0f);
    else
        drawObsidianBay (g, box, 14.0f);
    const juce::Rectangle<float> screen = box.reduced (8.0f, 8.0f);

    g.setGradientFill (juce::ColourGradient (isPastelDay ? juce::Colour (0xfffff7f2) : (isPastelNight ? juce::Colour (0xff1c192b) : juce::Colour (0xff050810)),
                                             screen.getCentreX(), screen.getY(),
                                             isPastelDay ? juce::Colour (0xfffbe9df) : (isPastelNight ? juce::Colour (0xff231f35) : juce::Colour (0xff080d18)),
                                             screen.getCentreX(), screen.getBottom(), false));
    g.fillRoundedRectangle (screen, 10.0f);

    // 画面中央の微細な音響オーラ背景光
    {
        const juce::Colour auraBase = isPastelDay ? juce::Colour (0xfff47296) : juce::Colour (0xff00d8ff);
        juce::ColourGradient aura (auraBase.withAlpha ((isPastelDay ? 0.11f : 0.075f) + 0.04f * p.presNorm),
                                   screen.getX() + screen.getWidth() * 0.56f, screen.getY() + screen.getHeight() * 0.48f,
                                   juce::Colours::transparentBlack,
                                   screen.getX() + screen.getWidth() * 0.12f, screen.getBottom(), true);
        g.setGradientFill (aura);
        g.fillRoundedRectangle (screen, 10.0f);
    }

    // 上部 HUD テレメトリバー領域 (34px) と グラフプロット領域の分離（ゆるふわ昼画面では苺ミルクガラスで完全調和）
    const juce::Rectangle<float> hudBar (screen.getX(), screen.getY(), screen.getWidth(), 34.0f);
    g.setColour ((isPastelDay ? juce::Colour (0xfffff2ea) : (isPastelNight ? juce::Colour (0xff19162a) : juce::Colour (0xff090e19))).withAlpha (0.96f));
    g.fillRoundedRectangle (hudBar, 10.0f);
    g.setColour (isPastelDay ? juce::Colour (0xffe0b5a4) : juce::Colour (0xff1b2436));
    g.drawHorizontalLine (juce::roundToInt (hudBar.getBottom()), screen.getX() + 4.0f, screen.getRight() - 4.0f);

    const juce::Rectangle<float> plot (screen.getX() + 38.0f, hudBar.getBottom() + 8.0f,
                                       screen.getWidth() - 52.0f, screen.getBottom() - hudBar.getBottom() - 26.0f);
    const float zeroY = plot.getY() + plot.getHeight() * 0.52f;
    const float dbScalePx = plot.getHeight() / 24.0f; // +12 dB .. -12 dB

    auto hzToX = [&] (float hz) -> float
    {
        const float lo = std::log10 (40.0f), hi = std::log10 (20000.0f);
        const float t = (std::log10 (juce::jlimit (40.0f, 20000.0f, hz)) - lo) / (hi - lo);
        return plot.getX() + t * plot.getWidth();
    };
    auto dbToY = [&] (float db) -> float
    {
        return juce::jlimit (plot.getY() + 3.0f, plot.getBottom() - 3.0f,
                             zeroY - juce::jlimit (-12.5f, 12.5f, db) * dbScalePx);
    };

    // 2. 精密スタジオ周波数＆dBグリッド線（老眼・色弱でもくっきり読めるコントラストへ強化）
    const bool isHiCon = (p.accessMode == 1);
    const bool isCud   = (p.accessMode == 3);
    g.setFont (hudSmallFont);
    static constexpr float kGridHz[9] = { 60.0f, 120.0f, 250.0f, 500.0f, 1000.0f, 2500.0f, 5000.0f, 10000.0f, 16000.0f };
    static const char* const kGridLbl[9] = { "60", "120", "250", "500", "1k", "2.5k", "5k", "10k", "16k" };
    for (int i = 0; i < 9; ++i)
    {
        const float gx = hzToX (kGridHz[i]);
        g.setColour (isPastelDay ? juce::Colour (0xffe8cbbe) : (isHiCon ? juce::Colour (0xff263449) : juce::Colour (0xff182234)));
        g.drawVerticalLine (juce::roundToInt (gx), plot.getY(), plot.getBottom());
        g.setColour (isPastelDay ? juce::Colour (0xff5c352c) : (isHiCon ? juce::Colours::white : juce::Colour (0xffa8b8d0)));
        g.drawText (kGridLbl[i], juce::Rectangle<int> (juce::roundToInt (gx - 22.0f), juce::roundToInt (plot.getBottom() + 2.0f), 44, 17),
                    juce::Justification::centred, false);
    }

    static constexpr float kGridDb[5] = { 9.0f, 3.0f, 0.0f, -6.0f, -12.0f };
    static const char* const kDbLbl[5] = { "+9", "+3", " 0", "-6", "-12" };
    for (int i = 0; i < 5; ++i)
    {
        const float gy = dbToY (kGridDb[i]);
        const bool isZero = (std::abs (kGridDb[i]) < 0.1f);
        g.setColour (isPastelDay ? (isZero ? juce::Colour (0xffcfa393) : juce::Colour (0xffecd2c7))
                                 : (isZero ? (isHiCon ? juce::Colour (0xff64748b) : juce::Colour (0xff2d3f5c)) : juce::Colour (0xff162030)));
        g.drawHorizontalLine (juce::roundToInt (gy), plot.getX(), plot.getRight());
        g.setColour (isPastelDay ? (isZero ? juce::Colour (0xff381e18) : juce::Colour (0xff6b4238))
                                 : (isHiCon ? (isZero ? juce::Colour (0xffffea00) : juce::Colours::white)
                                            : (isZero ? juce::Colour (0xffdbeafe) : juce::Colour (0xff9fb0c9))));
        g.drawText (kDbLbl[i], juce::Rectangle<int> (juce::roundToInt (screen.getX() + 2.0f), juce::roundToInt (gy - 8.0f), 33, 16),
                    juce::Justification::centredRight, false);
    }

    // 複合ボーカル音響レスポンス評価関数 (dB)
    auto evalCurveDb = [&] (float hz) -> float
    {
        // ① ローカット ＆ 環境ノイズ浄化ロールオフ
        const float effCutHz = juce::jmax (55.0f, p.lowcutHz + p.cleanNorm * 35.0f);
        const float hpRatio  = effCutHz / juce::jmax (20.0f, hz);
        const float hpDb     = -10.5f * std::pow (hpRatio, 2.3f) / (1.0f + std::pow (hpRatio, 1.3f));

        // ② 寒暖トーン＆中低域ポケット (240 Hz 温かいボディ vs こもり整理)
        const float warmGain = (p.coolWarmNorm - 0.5f) * 6.8f + (p.mudDb + 2.5f) * 0.55f;
        const float dWarm    = std::log2 (hz / 260.0f);
        const float warmBell = warmGain * std::exp (-0.5f * (dWarm * dWarm) / (0.72f * 0.72f));

        // こもりポケット (360 Hz 整理)
        const float dMud     = std::log2 (hz / 410.0f);
        const float mudDip   = juce::jmin (0.0f, p.mudDb * 0.55f) * std::exp (-0.5f * (dMud * dMud) / (0.55f * 0.55f));

        // ③ 声の抜け・最前列フォーカス (3.4 kHz プレゼンスピーク)
        const float presGain = p.presDb * 0.92f + (p.presNorm - 0.4f) * 2.2f;
        const float dPres    = std::log2 (hz / 3400.0f);
        const float presBell = presGain * std::exp (-0.5f * (dPres * dPres) / (0.68f * 0.68f));

        // Split-Band 超高域保護ディエッサーの歯擦音ガードポケット (6.5 kHz)
        const float dSib     = std::log2 (hz / 6500.0f);
        const float sibGuard = -(p.deessPct / 100.0f) * 2.6f * std::exp (-0.5f * (dSib * dSib) / (0.34f * 0.34f));

        // ④ 超高域シルク空気感＆空間エアーシェルフ (10.5 kHz+)
        const float airT     = 1.0f / (1.0f + std::pow (9200.0f / hz, 2.4f));
        const float airShelf = (p.airDb * 0.85f + (p.silkPct - 40.0f) * 0.055f + (0.5f - p.coolWarmNorm) * 2.4f) * airT;

        // ⑤ v6.3.0 / v6.4.0 SYNCROOM 合奏モード有効時：115 Hz カブリ除去 ＋ 2.85 kHz バンド貫通ポケット (+2.4 dB) ＋ ハウリング瞬間ノッチ可視化
        float syncDelta = 0.0f;
        if (p.syncroomOn)
        {
            const float srHp = 115.0f / juce::jmax (20.0f, hz);
            const float srCut = -4.2f * std::pow (srHp, 2.2f) / (1.0f + std::pow (srHp, 1.4f));
            const float dBand = std::log2 (hz / 2850.0f);
            const float srPkt = 2.4f * std::exp (-0.5f * (dBand * dBand) / (0.58f * 0.58f));
            syncDelta = srCut + srPkt;
        }
        if (p.guardMode == 3)
        {
            // v6.5.0 夜・小声フルボイス：5cm近接ボワつきシェルフ整理 ＋ 声帯閉鎖2次・3次倍音コア復元 (+2.6 dB @ 1.85 kHz)
            const float proxHp = 135.0f / juce::jmax (20.0f, hz);
            const float proxTrim = -2.4f * std::pow (proxHp, 1.9f) / (1.0f + std::pow (proxHp, 1.3f));
            const float dHarm = std::log2 (hz / 1850.0f);
            const float harmCore = 2.6f * std::exp (-0.5f * (dHarm * dHarm) / (0.74f * 0.74f));
            syncDelta += proxTrim + harmCore;
        }
        else if (p.guardMode == 4)
        {
            // v6.6.0 吹かれ防御＆音程明瞭：密閉イヤモニ頭蓋骨伝導こもりポケット (-2.5 dB @ 310 Hz) ＋ 音程認識コア倍音 (+2.4 dB @ 1.08 kHz)
            const float dOcc = std::log2 (hz / 310.0f);
            const float occTrim = -2.5f * std::exp (-0.5f * (dOcc * dOcc) / (0.52f * 0.52f));
            const float dPitch = std::log2 (hz / 1080.0f);
            const float pitchCore = 2.4f * std::exp (-0.5f * (dPitch * dPitch) / (0.64f * 0.64f));
            syncDelta += occTrim + pitchCore;
        }
        else if (p.guardMode == 5)
        {
            // v6.7.0 デュエット分離＆スマホ明瞭：スマホ小型スピーカー 2f0/3f0 基音アンカー (+2.0 dB @ 285 Hz)
            //                              ＋ 430 Hz デュエット声被り分離ポケット (-2.2 dB) ＋ 2.15 kHz 非歯擦・子音リズム明瞭スナップ (+2.5 dB)
            const float dPh   = std::log2 (hz / 285.0f);
            const float dDuet = std::log2 (hz / 430.0f);
            const float dSnap = std::log2 (hz / 2150.0f);
            syncDelta += 2.0f * std::exp (-0.5f * (dPh * dPh) / (0.44f * 0.44f))
                       - 2.2f * std::exp (-0.5f * (dDuet * dDuet) / (0.46f * 0.46f))
                       + 2.5f * std::exp (-0.5f * (dSnap * dSnap) / (0.66f * 0.66f));
        }
        else if (p.guardMode == 6)
        {
            // v6.8.0 防音室浄化＆高音鎮静：580 Hz 段ボール/防音室箱鳴りデボックス (-3.4 dB) ＋ 270 Hz 密閉こもり整理 (-1.6 dB)
            //                          ＋ 3.15 kHz サビ高音耳刺さり動的シルク鎮静 (-2.2 dB) ＋ 8.5 kHz 開放エアー (+2.0 dB)
            const float dBoothMud = std::log2 (hz / 270.0f);
            const float dBox      = std::log2 (hz / 580.0f);
            const float dBelt     = std::log2 (hz / 3150.0f);
            const float dAir      = std::log2 (hz / 8500.0f);
            syncDelta += -1.6f * std::exp (-0.5f * (dBoothMud * dBoothMud) / (0.48f * 0.48f))
                       - 3.4f * std::exp (-0.5f * (dBox * dBox) / (0.34f * 0.34f))
                       - 2.2f * std::exp (-0.5f * (dBelt * dBelt) / (0.52f * 0.52f))
                       + 2.0f * std::exp (-0.5f * (dAir * dAir) / (0.72f * 0.72f));
        }
        else if (p.guardMode == 7)
        {
            // v8.1.0 オケ馴染みテープ接着＆OBS不割 (-3.5 dBTP)：320 Hz オケ衝突ポケット整理 (-1.9 dB) ＋ 1.4 kHz テープ接着コア (+1.5 dB) ＋ 7.5 kHz シャリつきベルベット吸収 (-1.4 dB)
            const float dGlueMud  = std::log2 (hz / 320.0f);
            const float dGlueCore = std::log2 (hz / 1400.0f);
            const float dFizz     = std::log2 (hz / 7500.0f);
            syncDelta += -1.9f * std::exp (-0.5f * (dGlueMud * dGlueMud) / (0.50f * 0.50f))
                       + 1.5f * std::exp (-0.5f * (dGlueCore * dGlueCore) / (0.64f * 0.64f))
                       - 1.4f * std::exp (-0.5f * (dFizz * dFizz) / (0.68f * 0.68f));
        }
        if (p.howlActive && p.howlNotchHz >= 650.0f)
        {
            const float dHowl = std::log2 (hz / p.howlNotchHz);
            syncDelta -= juce::jmin (10.5f, p.howlCutDb * 0.6f) * std::exp (-0.5f * (dHowl * dHowl) / (0.14f * 0.14f));
        }
        if (p.bnModeOn)
        {
            // ★ 特別版 BNモード：185Hz 微熱チェスト (+2.2dB) ＋ 368Hz こもり整理 (-2.2dB)
            //                    ＋ 1.35kHz 切ない泣きミックス倍音ブリッジ (+2.8dB) ＋ 3.56kHz 喉締めベルベット吸収 (-2.4dB) ＋ 10.5kHz 冬吐息エアー (+1.9dB)
            const float dCh  = std::log2 (hz / 185.0f);
            const float dMd  = std::log2 (hz / 368.0f);
            const float dTr  = std::log2 (hz / 1350.0f);
            const float dGl  = std::log2 (hz / 3560.0f);
            const float bnAir = 1.9f / (1.0f + std::pow (8200.0f / hz, 2.2f));
            syncDelta += 2.2f * std::exp (-0.5f * (dCh * dCh) / (0.58f * 0.58f))
                       - 2.2f * std::exp (-0.5f * (dMd * dMd) / (0.50f * 0.50f))
                       + 2.8f * std::exp (-0.5f * (dTr * dTr) / (0.72f * 0.72f))
                       - 2.4f * std::exp (-0.5f * (dGl * dGl) / (0.48f * 0.48f))
                       + bnAir;
        }

        return juce::jlimit (-11.8f, 11.2f, hpDb + warmBell + mudDip + presBell + sibGuard + airShelf + syncDelta);
    };

    // 3. 背景 52バンド・リアルタイム歌声倍音スペクトラムピラー（v8.0.0: 無音時の偽スペクトラム表示を完全撤廃し、実入力信号がある時のみ駆動！）
    const float liveSignal01 = juce::jlimit (0.0f, 1.0f, juce::jmax (p.liveIn01, p.liveOut01));
    if (liveSignal01 > 0.022f)
    {
        const int kBars = p.liteMode ? 26 : 52;
        const float f0 = (p.detectedHz > 65.0f && p.detectedHz < 1100.0f) ? p.detectedHz : 220.0f;
        const float barStep = plot.getWidth() / (float) kBars;

        for (int b = 0; b < kBars; ++b)
        {
            const float t = ((float) b + 0.5f) / (float) kBars;
            const float hz = 40.0f * std::pow (20000.0f / 40.0f, t);

            // 歌声フォルマント包絡 (F1=520Hz, F2=1750Hz, F3=3400Hz, Air=11kHz) + 倍音櫛構造
            const float f1 = std::exp (-0.5f * std::pow (std::log2 (hz / 480.0f)  / 0.75f, 2.0f));
            const float f2 = 0.78f * std::exp (-0.5f * std::pow (std::log2 (hz / 1650.0f) / 0.65f, 2.0f));
            const float f3 = 0.85f * std::exp (-0.5f * std::pow (std::log2 (hz / 3400.0f) / 0.62f, 2.0f));
            const float fA = 0.46f * std::exp (-0.5f * std::pow (std::log2 (hz / 10800.0f) / 0.80f, 2.0f));
            const float harmComb = 0.78f + 0.22f * std::cos (juce::MathConstants<float>::twoPi * std::log2 (juce::jmax (1.0f, hz / f0)) * 3.0f);

            const float eqBoost01 = juce::jlimit (-0.32f, 0.42f, evalCurveDb (hz) / 22.0f);
            const float formantPeak = juce::jmax (juce::jmax (f1, f2), juce::jmax (f3, fA));
            const float normH = juce::jlimit (0.015f, 0.90f,
                                              ((0.15f + 0.66f * formantPeak) * harmComb + eqBoost01) * liveSignal01);

            const float bh = normH * (plot.getHeight() - 8.0f);
            const float bx = plot.getX() + (float) b * barStep + 1.2f;
            const float bw = juce::jmax (2.2f, barStep - 2.6f);

            const juce::Colour bCol = isPastelDay
                ? ((t < 0.35f) ? juce::Colour (0xff2eb88a).interpolatedWith (juce::Colour (0xfff29f4b), t / 0.35f)
                               : juce::Colour (0xfff29f4b).interpolatedWith (juce::Colour (0xffe8608a), (t - 0.35f) / 0.65f))
                : ((t < 0.25f)
                    ? juce::Colour (0xff10b981).interpolatedWith (juce::Colour (0xfff59e0b), t / 0.25f)
                    : (t < 0.68f
                        ? juce::Colour (0xfff59e0b).interpolatedWith (juce::Colour (0xff00d8ff), (t - 0.25f) / 0.43f)
                        : juce::Colour (0xff00d8ff).interpolatedWith (juce::Colour (0xff818cf8), (t - 0.68f) / 0.32f)));

            g.setGradientFill (juce::ColourGradient (bCol.withAlpha (isPastelDay ? 0.34f : 0.30f), bx, plot.getBottom() - bh,
                                                     bCol.withAlpha (0.03f), bx, plot.getBottom(), false));
            g.fillRoundedRectangle (bx, plot.getBottom() - bh, bw, bh, 1.5f);
            g.setColour (bCol.brighter (isPastelDay ? 0.05f : 0.25f).withAlpha (0.52f));
            g.fillRoundedRectangle (bx, plot.getBottom() - bh, bw, 2.0f, 1.0f);
        }
    }

    // 4. 空間残響ハローリボン（spaceNorm に応じてメインカーブ上方に広がる立体余韻ヴェール / MCドライ時は自動減衰！）
    const int kPts = p.liteMode ? 72 : 140;
    const float effSpaceNorm = p.spaceNorm * (p.mcTalkActive ? 0.15f : 1.0f);
    if (p.syncroomOn)
    {
        // SYNCROOM 2.85kHz バンド貫通ポケット帯域オーラ ＆ -1.0 dBTP サビ絶対不割レーザーガードライン
        const float pktX0 = hzToX (1800.0f), pktX1 = hzToX (4200.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff10e89e).withAlpha (0.09f), (pktX0 + pktX1) * 0.5f, plot.getY(),
                                                 juce::Colours::transparentBlack, (pktX0 + pktX1) * 0.5f, plot.getBottom(), false));
        g.fillRoundedRectangle (pktX0, plot.getY() + 2.0f, pktX1 - pktX0, plot.getHeight() - 4.0f, 6.0f);

        const bool obsSafe7 = (p.guardMode == 7);
        const float ceilY = dbToY (obsSafe7 ? 6.4f : 8.2f);
        g.setColour ((obsSafe7 ? juce::Colour (0xff38bdf8) : juce::Colour (0xfff59e0b)).withAlpha (0.66f));
        for (float dx = plot.getX(); dx < plot.getRight() - 8.0f; dx += 10.0f)
            g.drawHorizontalLine (juce::roundToInt (ceilY), dx, juce::jmin (plot.getRight(), dx + 6.0f));

        const float guardX = p.bnModeOn ? (plot.getX() + 358.0f) : (plot.getRight() - 284.0f);
        const juce::Rectangle<float> guardTag (guardX, plot.getY() + 4.0f, 280.0f, 19.0f);
        g.setColour ((isPastelDay ? juce::Colour (0xfffff8ee) : juce::Colour (0xff090e18)).withAlpha (0.94f));
        g.fillRoundedRectangle (guardTag, 4.0f);
        if (isPastelDay)
        {
            g.setColour (obsSafe7 ? juce::Colour (0xff0284c7) : juce::Colour (0xffe09f3e));
            g.drawRoundedRectangle (guardTag.reduced (0.4f), 4.0f, 1.0f);
        }
        g.setColour (isPastelDay ? (obsSafe7 ? juce::Colour (0xff075985) : juce::Colour (0xff8c4a08))
                                 : (obsSafe7 ? juce::Colour (0xff7dd3fc) : juce::Colour (0xfffbbf24)));
        g.setFont (hudSmallFont);
        const juce::String guardLbl = obsSafe7
            ? (p.english ? juce::String::fromUTF8 ("0.0ms MIX GLUE  ·  -3.5 dBTP OBS SAFE")
                         : juce::String::fromUTF8 ("SYNCROOM 0.0ms · -3.5 dBTP OBS合算不割"))
            : (p.english ? juce::String::fromUTF8 ("0.0ms SYNCROOM  ·  -1.0 dBTP GUARD")
                         : juce::String::fromUTF8 ("SYNCROOM 0.0ms  ·  -1.0 dBTP サビ不割ガード"));
        g.drawText (guardLbl, guardTag.toNearestInt().reduced (4, 0), juce::Justification::centredRight, false);
    }
    if (p.bnModeOn)
    {
        const float bnX0 = hzToX (950.0f), bnX1 = hzToX (2350.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffbbf24).withAlpha (0.14f), (bnX0 + bnX1) * 0.5f, plot.getY(),
                                                 juce::Colours::transparentBlack, (bnX0 + bnX1) * 0.5f, plot.getBottom(), false));
        g.fillRoundedRectangle (bnX0, plot.getY() + 2.0f, bnX1 - bnX0, plot.getHeight() - 4.0f, 6.0f);

        const juce::Rectangle<float> bnTag (plot.getX() + 6.0f, plot.getY() + 4.0f, 344.0f, 19.0f);
        g.setColour ((isPastelDay ? juce::Colour (0xfffff8ee) : juce::Colour (0xff14101c)).withAlpha (0.95f));
        g.fillRoundedRectangle (bnTag, 5.0f);
        g.setColour (isPastelDay ? juce::Colour (0xffd97706) : juce::Colour (0xfffbbf24));
        g.drawRoundedRectangle (bnTag.reduced (0.4f), 5.0f, 1.2f);
        g.setColour (isPastelDay ? juce::Colour (0xff5c2d0c) : juce::Colour (0xfffff3c4));
        g.setFont (hudSmallFont);
        const juce::String bnLbl = p.english
            ? juce::String::fromUTF8 ("★ SPECIAL BN MODE · 30cm Intimate <-> 50/58ms Winter Bloom")
            : juce::String::fromUTF8 ("★ 特別版 BNモード · 落ちサビ微熱近接 ⇄ 50/58ms 冬ホール開花");
        g.drawText (bnLbl, bnTag.toNearestInt().reduced (6, 0), juce::Justification::centredLeft, false);
    }
    if (effSpaceNorm > 0.02f)
    {
        juce::Path haloPath;
        for (int i = 0; i <= kPts; ++i)
        {
            const float t  = (float) i / (float) kPts;
            const float hz = 40.0f * std::pow (20000.0f / 40.0f, t);
            const float x  = plot.getX() + t * plot.getWidth();
            const float haloLiftDb = effSpaceNorm * (1.4f + 4.4f * std::sin (juce::jlimit (0.0f, 1.0f, (t - 0.12f) / 0.82f) * juce::MathConstants<float>::pi));
            const float y  = dbToY (evalCurveDb (hz) + haloLiftDb);
            if (i == 0) haloPath.startNewSubPath (x, y); else haloPath.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xff818cf8).withAlpha (0.14f + 0.26f * effSpaceNorm));
        g.strokePath (haloPath, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colour (0xffc4b5fd).withAlpha (0.24f + 0.32f * effSpaceNorm));
        g.strokePath (haloPath, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 5. メイン音響彫刻カーブ（下方の多色透過グラデーション充填 ＋ 鮮烈なネオン2層ストローク）
    juce::Path curveLine, curveFill;
    for (int i = 0; i <= kPts; ++i)
    {
        const float t  = (float) i / (float) kPts;
        const float hz = 40.0f * std::pow (20000.0f / 40.0f, t);
        const float x  = plot.getX() + t * plot.getWidth();
        const float y  = dbToY (evalCurveDb (hz));
        if (i == 0)
        {
            curveLine.startNewSubPath (x, y);
            curveFill.startNewSubPath (x, plot.getBottom());
            curveFill.lineTo (x, y);
        }
        else
        {
            curveLine.lineTo (x, y);
            curveFill.lineTo (x, y);
        }
    }
    curveFill.lineTo (plot.getRight(), plot.getBottom());
    curveFill.closeSubPath();

    {
        juce::ColourGradient fillGrad (juce::Colour (0xff10b981).withAlpha (0.22f), plot.getX(), zeroY - 24.0f,
                                       juce::Colour (0xff818cf8).withAlpha (0.22f), plot.getRight(), zeroY - 24.0f, false);
        fillGrad.addColour (0.26, juce::Colour (0xfff59e0b).withAlpha (0.20f));
        fillGrad.addColour (0.62, juce::Colour (0xff00d8ff).withAlpha (0.28f));
        g.setGradientFill (fillGrad);
        g.fillPath (curveFill);

        // 下端へ向けて溶かすフェードマスク
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, plot.getCentreX(), plot.getY() + plot.getHeight() * 0.35f,
                                                 (isPastelDay ? juce::Colour (0xfffbe9df) : juce::Colour (0xff070b14)).withAlpha (0.86f), plot.getCentreX(), plot.getBottom(), false));
        g.fillPath (curveFill);
    }

    // ソフトブルーム外光 -> 鮮烈グラデーション芯線 -> ホワイトホットフィラメント
    {
        juce::ColourGradient lineGrad (juce::Colour (0xff10e89e), plot.getX(), zeroY,
                                       juce::Colour (0xffa78bfa), plot.getRight(), zeroY, false);
        lineGrad.addColour (0.28, juce::Colour (0xffff9233));
        lineGrad.addColour (0.62, juce::Colour (0xff00d8ff));

        g.setColour (juce::Colour (0xff00d8ff).withAlpha (0.18f));
        g.strokePath (curveLine, juce::PathStrokeType (6.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setGradientFill (lineGrad);
        g.strokePath (curveLine, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (juce::Colours::white.withAlpha (0.48f));
        g.strokePath (curveLine, juce::PathStrokeType (0.95f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 6. 下段4モジュールと直結した 4つのインタラクティブ音響アンカーノード（ドラッグ操作＋機能ラベル付き！）
    //    outNodes Index: [0]=Clean(105Hz), [1]=Presence(3400Hz), [2]=Tone(270Hz), [3]=Space(10500Hz)
    const float nodeHz[4] = { 105.0f, 3400.0f, 270.0f, 10500.0f };
    const juce::Colour nodeCols[4] = {
        isCud ? juce::Colour (0xff56b4e9) : (isPastelDay ? juce::Colour (0xff189e6f) : juce::Colour (0xff10e89e)), // 0: Clean
        isCud ? juce::Colour (0xfff0e442) : (isPastelDay ? juce::Colour (0xffd9486f) : juce::Colour (0xff00d8ff)), // 1: Presence
        isCud ? juce::Colour (0xffe69f00) : (isPastelDay ? juce::Colour (0xffd97706)
                                                         : (p.coolWarmNorm < 0.48f ? juce::Colour (0xff38bdf8) : juce::Colour (0xffff8a2a))), // 2: Tone
        isCud ? juce::Colour (0xffcc79a7) : (isPastelDay ? juce::Colour (0xff7c52c9) : juce::Colour (0xffa78bfa))  // 3: Space
    };
    const char* nodeTag[4] = { "01", "02", "03", "04" };
    const char* nodeRoleJa[4] = { "低音整理", "声の抜け", "太さ・艶", "空気・余韻" };
    const char* nodeRoleEn[4] = { "Low Cut",  "Clarity",  "Body",     "Air/Space" };

    for (int n = 0; n < 4; ++n)
    {
        const float nx = hzToX (nodeHz[n]);
        const float extraLift = (n == 3) ? (p.spaceNorm * 3.8f) : 0.0f;
        const float ny = dbToY (evalCurveDb (nodeHz[n]) + extraLift);
        outNodes[(size_t) n] = { nx, ny };

        const bool isAct = (activeDragIdx == n);
        const juce::Colour nc = nodeCols[n];

        // 垂直ガイドライン
        g.setColour (nc.withAlpha (isAct ? 0.55f : 0.26f));
        g.drawVerticalLine (juce::roundToInt (nx), ny + 10.0f, plot.getBottom());

        // 外輪グローリング ＋ 削り出しコア ＋ 番号バッジ（老眼特大時はノード拡大）
        const float nr = (isHiCon ? 11.2f : 9.6f) + (isAct ? 2.0f : 0.0f);
        g.setColour (nc.withAlpha (isAct ? 0.36f : 0.20f));
        g.fillEllipse (nx - nr * 1.55f, ny - nr * 1.55f, nr * 3.1f, nr * 3.1f);

        g.setColour (isPastelDay ? juce::Colour (0xfffffcf9) : juce::Colour (0xff070b13));
        g.fillEllipse (nx - nr, ny - nr, nr * 2.0f, nr * 2.0f);
        g.setColour (nc);
        g.drawEllipse (nx - nr, ny - nr, nr * 2.0f, nr * 2.0f, isAct ? 2.6f : (isHiCon ? 2.4f : 1.9f));

        g.setColour (isPastelDay ? juce::Colour (0xff381e18) : juce::Colours::white);
        g.setFont (hudSmallFont);
        g.drawText (nodeTag[n], juce::Rectangle<int> (juce::roundToInt (nx - 12.0f), juce::roundToInt (ny - 8.0f), 24, 16),
                    juce::Justification::centred, false);

        // ノード役割ミニタグ（上部バナー帯と絶対に干渉しないよう天井付近ではノード下側へ自動退避）
        const float tagW = 62.0f, tagH = 15.0f;
        const float tagX = juce::jlimit (plot.getX() + 2.0f, plot.getRight() - tagW - 2.0f, nx - tagW * 0.5f);
        const float tagY = (ny - nr - 18.0f >= plot.getY() + 26.0f) ? (ny - nr - 17.5f) : (ny + nr + 4.0f);
        const juce::Rectangle<float> roleBox (tagX, tagY, tagW, tagH);
        g.setColour ((isPastelDay ? juce::Colour (0xfffff7f2) : juce::Colour (0xff090e18)).withAlpha (0.88f));
        g.fillRoundedRectangle (roleBox, 3.8f);
        g.setColour (nc.withAlpha (isPastelDay ? 0.55f : 0.45f));
        g.drawRoundedRectangle (roleBox.reduced (0.3f), 3.8f, 0.8f);
        g.setColour (isPastelDay ? juce::Colour (0xff47251d) : juce::Colour (0xffe2e8f0));
        g.drawFittedText (juce::String::fromUTF8 (p.english ? nodeRoleEn[n] : nodeRoleJa[n]),
                          roleBox.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.86f);
    }

    // 7. 上部 HUD バー：ライブ音程モニター ＆ SYNCROOM/MC/防御/BN ＆ BS.1770 実測 LUFS / True Peak / GR 計器
    {
        const juce::Colour hudIdleBg     = isPastelDay ? juce::Colour (0xfffffaf6) : juce::Colour (0xff0f1726);
        const juce::Colour hudIdleBorder = isPastelDay ? juce::Colour (0xffdfb5a4) : juce::Colour (0xff384b6b);
        const juce::Colour hudMainInk    = isPastelDay ? juce::Colour (0xff381e18) : juce::Colours::white;
        const juce::Colour hudSoftInk    = isPastelDay ? juce::Colour (0xff5c352c) : juce::Colour (0xffdbe4f0);

        // 左: PITCH / TUNER ステータス
        juce::String pitchStr;
        juce::Colour pitchCol = isPastelDay ? juce::Colour (0xff158f63) : juce::Colour (0xff10e89e);
        if (p.detectedHz > 55.0f && p.detectedHz < 1400.0f)
        {
            static const char* const kNotes[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            const float midiF = 69.0f + 12.0f * std::log2 (p.detectedHz / 440.0f);
            const int midiNote = juce::roundToInt (midiF);
            const int cents = juce::roundToInt ((midiF - (float) midiNote) * 100.0f);
            const int noteIdx = ((midiNote % 12) + 12) % 12;
            const int oct = (midiNote / 12) - 1;
            pitchStr = juce::String (kNotes[noteIdx]) + juce::String (oct)
                     + "  " + juce::String (juce::roundToInt (p.detectedHz)) + " Hz  "
                     + (cents >= 0 ? "+" : "") + juce::String (cents) + " ct";
        }
        else
        {
            pitchStr = p.english
                ? (p.pitchOn ? "PITCH AUTO: READY" : "PITCH: BYPASS")
                : (p.pitchOn ? juce::String::fromUTF8 ("音程補正: 自然追従 ON") : juce::String::fromUTF8 ("音程補正: OFF"));
            pitchCol = p.pitchOn ? (isPastelDay ? juce::Colour (0xff0e7fa6) : juce::Colour (0xff38bdf8))
                                 : (isPastelDay ? juce::Colour (0xff8a6558) : juce::Colour (0xff64748b));
        }

        const float pitchW = p.showAntiHowlControl ? 138.0f : (p.showSyncroomControls ? 172.0f : 198.0f);
        const juce::Rectangle<float> pitchPill (hudBar.getX() + 10.0f, hudBar.getY() + 6.0f, pitchW, 22.0f);
        g.setColour (p.pitchOn ? pitchCol.withAlpha (isPastelDay ? 0.14f : 0.16f) : hudIdleBg);
        g.fillRoundedRectangle (pitchPill, 6.0f);
        g.setColour (p.pitchOn ? pitchCol.withAlpha (0.78f) : hudIdleBorder);
        g.drawRoundedRectangle (pitchPill.reduced (0.5f), 6.0f, p.pitchOn ? 1.3f : 1.0f);
        g.setColour (pitchCol);
        if (p.pitchOn) g.fillEllipse (pitchPill.getX() + 7.0f, pitchPill.getCentreY() - 3.3f, 6.6f, 6.6f);
        else           g.drawEllipse (pitchPill.getX() + 7.0f, pitchPill.getCentreY() - 3.3f, 6.6f, 6.6f, 1.4f);
        g.setColour (hudMainInk);
        g.setFont (hudBoldFont);
        g.drawFittedText (pitchStr, pitchPill.toNearestInt().withTrimmedLeft (17).reduced (2, 0), juce::Justification::centredLeft, 1, 0.85f);

        if (p.showSyncroomControls)
        {
            // v6.3.0: ① [ ⚡ SYNCROOM 0ms 合奏 ] ワンクリック・ゼロ遅延セッションカプセル
            const float srW = p.showAntiHowlControl ? 146.0f : 178.0f;
            const juce::Rectangle<float> srPill (pitchPill.getRight() + 5.0f, hudBar.getY() + 6.0f, srW, 22.0f);
            const juce::Colour srAcc = isCud ? juce::Colour (0xff56b4e9) : (isPastelDay ? juce::Colour (0xff158f63) : juce::Colour (0xff10e89e));
            if (p.syncroomOn)
            {
                g.setColour (srAcc.withAlpha (isPastelDay ? 0.18f : 0.28f));
                g.fillRoundedRectangle (srPill, 6.0f);
                g.setColour (srAcc);
                g.drawRoundedRectangle (srPill.reduced (0.5f), 6.0f, 1.6f);
            }
            else
            {
                g.setColour (hudIdleBg);
                g.fillRoundedRectangle (srPill, 6.0f);
                g.setColour (hudIdleBorder);
                g.drawRoundedRectangle (srPill.reduced (0.5f), 6.0f, 1.1f);
            }
            g.setColour (p.syncroomOn ? srAcc : (isPastelDay ? juce::Colour (0xff9a7062) : juce::Colour (0xff94a3b8)));
            if (p.syncroomOn) g.fillEllipse (srPill.getX() + 7.0f, srPill.getCentreY() - 3.3f, 6.6f, 6.6f);
            else              g.drawEllipse (srPill.getX() + 7.0f, srPill.getCentreY() - 3.3f, 6.6f, 6.6f, 1.4f);
            g.setColour (p.syncroomOn ? hudMainInk : hudSoftInk);
            g.setFont (hudBoldFont);
            const juce::String srTxt = p.english
                ? (p.syncroomOn ? "SYNCROOM 0.0ms" : "SYNCROOM 0ms")
                : (p.syncroomOn ? juce::String::fromUTF8 ("SYNCROOM 0.0ms") : juce::String::fromUTF8 ("SYNCROOM 0ms"));
            g.drawFittedText (srTxt, srPill.toNearestInt().withTrimmedLeft (16).reduced (2, 0), juce::Justification::centredLeft, 1, 0.85f);

            // v6.3.0: ② [ 🎙 MC自動ドライ ] 歌⇔トーク残響自動カットカプセル
            const float mcW = p.showAntiHowlControl ? 126.0f : 156.0f;
            const juce::Rectangle<float> mcPill (srPill.getRight() + 5.0f, hudBar.getY() + 6.0f, mcW, 22.0f);
            const juce::Colour mcCol = (p.autoMcMode == 2) ? (isPastelDay ? juce::Colour (0xffc95b0c) : juce::Colour (0xffe69f00))
                                     : (p.autoMcMode == 1) ? (p.mcTalkActive ? (isPastelDay ? juce::Colour (0xffb45309) : juce::Colour (0xfff0e442))
                                                                             : (isPastelDay ? juce::Colour (0xff0e7fa6) : juce::Colour (0xff38bdf8)))
                                                           : (isPastelDay ? juce::Colour (0xff9a7062) : juce::Colour (0xff94a3b8));
            g.setColour (p.autoMcMode > 0 ? mcCol.withAlpha (isPastelDay ? 0.16f : 0.22f) : hudIdleBg);
            g.fillRoundedRectangle (mcPill, 6.0f);
            g.setColour (p.autoMcMode > 0 ? mcCol.withAlpha (0.90f) : hudIdleBorder);
            g.drawRoundedRectangle (mcPill.reduced (0.5f), 6.0f, p.autoMcMode > 0 ? 1.5f : 1.1f);
            g.setColour (mcCol);
            if (p.autoMcMode > 0) g.fillEllipse (mcPill.getX() + 7.0f, mcPill.getCentreY() - 3.3f, 6.6f, 6.6f);
            else                  g.drawEllipse (mcPill.getX() + 7.0f, mcPill.getCentreY() - 3.3f, 6.6f, 6.6f, 1.4f);

            juce::String mcTxt;
            if (p.autoMcMode == 2)
                mcTxt = p.english ? "MC TALK: DRY" : juce::String::fromUTF8 ("MC固定ドライ");
            else if (p.autoMcMode == 1)
                mcTxt = p.mcTalkActive ? (p.english ? "AUTO: MC DRY" : juce::String::fromUTF8 ("MC自動: トーク"))
                                       : (p.english ? "AUTO-MC: SING" : juce::String::fromUTF8 ("MC自動: 歌唱中"));
            else
                mcTxt = p.english ? "Auto-MC: OFF" : juce::String::fromUTF8 ("MC自動: OFF");

            g.setColour (p.autoMcMode > 0 ? hudMainInk : hudSoftInk);
            g.setFont (hudBoldFont);
            g.drawFittedText (mcTxt, mcPill.toNearestInt().withTrimmedLeft (16).reduced (2, 0), juce::Justification::centredLeft, 1, 0.85f);

            if (p.showAntiHowlControl)
            {
                // v6.4.0..v6.8.0: ③ [ ハウリング＆音漏れ防御 / 合奏超タイト / 夜・小声フルボイス / 吹かれ防御＆音程明瞭 / デュエット＆スマホ明瞭 / 防音室浄化＆高音鎮静 ] カプセル
                const juce::Rectangle<float> gdPill (mcPill.getRight() + 5.0f, hudBar.getY() + 6.0f, 156.0f, 22.0f);
                const bool gdEffective = (p.guardMode >= 2 && p.guardMode <= 7) || (p.guardMode == 1 && p.syncroomOn);
                const juce::Colour gdCol = p.howlActive      ? (isCud ? juce::Colour (0xffd55e00) : juce::Colour (0xfff43f5e))
                                         : (p.guardMode == 7) ? (isCud ? juce::Colour (0xffe69f00) : (isPastelDay ? juce::Colour (0xffb45309) : juce::Colour (0xfffbbf24)))
                                         : (p.guardMode == 6) ? (isCud ? juce::Colour (0xffcc79a7) : (isPastelDay ? juce::Colour (0xffb83280) : juce::Colour (0xffe879f9)))
                                         : (p.guardMode == 5) ? (isCud ? juce::Colour (0xfff0e442) : (isPastelDay ? juce::Colour (0xff158f63) : juce::Colour (0xff34d399)))
                                         : (p.guardMode == 4) ? (isCud ? juce::Colour (0xff56b4e9) : (isPastelDay ? juce::Colour (0xff0d8a7e) : juce::Colour (0xff2dd4bf)))
                                         : (p.guardMode == 3) ? (isPastelDay ? juce::Colour (0xff0e7fa6) : juce::Colour (0xff38bdf8))
                                         : (p.guardMode == 2) ? (isPastelDay ? juce::Colour (0xffc96a08) : juce::Colour (0xfff59e0b))
                                         : gdEffective        ? (isPastelDay ? juce::Colour (0xff7c52c9) : juce::Colour (0xffa78bfa))
                                                              : (isPastelDay ? juce::Colour (0xff9a7062) : juce::Colour (0xff94a3b8));
                g.setColour (gdEffective || p.howlActive ? gdCol.withAlpha (isPastelDay ? 0.16f : 0.22f) : hudIdleBg);
                g.fillRoundedRectangle (gdPill, 6.0f);
                g.setColour (gdEffective || p.howlActive ? gdCol.withAlpha (0.95f) : hudIdleBorder);
                g.drawRoundedRectangle (gdPill.reduced (0.5f), 6.0f, (gdEffective || p.howlActive) ? 1.5f : 1.1f);
                g.setColour (gdCol);
                if (gdEffective || p.howlActive) g.fillEllipse (gdPill.getX() + 7.0f, gdPill.getCentreY() - 3.3f, 6.6f, 6.6f);
                else                             g.drawEllipse (gdPill.getX() + 7.0f, gdPill.getCentreY() - 3.3f, 6.6f, 6.6f, 1.4f);

                juce::String gdTxt;
                if (p.howlActive)
                    gdTxt = (p.english ? "HOWL CUT " : juce::String::fromUTF8 ("ハウリング遮断 "))
                          + juce::String (juce::roundToInt (p.howlNotchHz)) + "Hz";
                else if (p.guardMode == 7)
                    gdTxt = p.english ? "OKE GLUE & OBS SAFE" : juce::String::fromUTF8 ("オケ馴染み＆OBS不割");
                else if (p.guardMode == 6)
                    gdTxt = p.english ? "BOOTH DE-BOX & SILK" : juce::String::fromUTF8 ("防音室浄化＆高音鎮静");
                else if (p.guardMode == 5)
                    gdTxt = p.english ? "DUET & PHONE CLEAR" : juce::String::fromUTF8 ("デュエット＆スマホ明瞭");
                else if (p.guardMode == 4)
                    gdTxt = p.english ? "DE-PLOSIVE & PITCH" : juce::String::fromUTF8 ("吹かれ防御＆音程明瞭");
                else if (p.guardMode == 3)
                    gdTxt = p.english ? "NIGHT FULL-VOICE" : juce::String::fromUTF8 ("夜・小声フルボイス");
                else if (p.guardMode == 2)
                    gdTxt = p.english ? "SEND: TIGHT GROOVE" : juce::String::fromUTF8 ("相手送り: 合奏タイト");
                else if (p.guardMode == 1)
                    gdTxt = p.english
                        ? (p.syncroomOn ? "ANTI-HOWL & BLEED" : "ANTI-HOWL: STBY")
                        : (p.syncroomOn ? juce::String::fromUTF8 ("防御: ハウリング＆音漏れ")
                                        : juce::String::fromUTF8 ("防御待機 (合奏連動)"));
                else
                    gdTxt = p.english ? "Anti-Howl: OFF" : juce::String::fromUTF8 ("ハウリング防御: OFF");

                g.setColour (hudMainInk);
                g.setFont (hudBoldFont);
                g.drawFittedText (gdTxt, gdPill.toNearestInt().withTrimmedLeft (16).reduced (2, 0), juce::Justification::centredLeft, 1, 0.84f);

                // v6.6.0: ④ [ ★ BN特別モード ] 冬バラード落ちサビ〜ラスサビ開放ワンクリック切替カプセル
                const juce::Rectangle<float> bnPill (gdPill.getRight() + 5.0f, hudBar.getY() + 6.0f, 124.0f, 22.0f);
                const juce::Colour bnCol = p.bnModeOn ? (isPastelDay ? juce::Colour (0xffc96a08) : juce::Colour (0xfffbbf24))
                                                      : (isPastelDay ? juce::Colour (0xffd9486f) : juce::Colour (0xfffda4af));
                if (p.bnModeOn)
                {
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff59e0b).withAlpha (isPastelDay ? 0.24f : 0.36f), bnPill.getX(), bnPill.getY(),
                                                             juce::Colour (0xfffb7185).withAlpha (isPastelDay ? 0.18f : 0.28f), bnPill.getRight(), bnPill.getBottom(), false));
                    g.fillRoundedRectangle (bnPill, 6.0f);
                    g.setColour (isPastelDay ? juce::Colour (0xffc96a08) : juce::Colour (0xfffde047));
                    g.drawRoundedRectangle (bnPill.reduced (0.5f), 6.0f, 1.6f);
                }
                else
                {
                    g.setColour (hudIdleBg);
                    g.fillRoundedRectangle (bnPill, 6.0f);
                    g.setColour (isPastelDay ? hudIdleBorder : bnCol.withAlpha (0.65f));
                    g.drawRoundedRectangle (bnPill.reduced (0.5f), 6.0f, 1.1f);
                }
                g.setColour (p.bnModeOn ? (isPastelDay ? juce::Colour (0xffc96a08) : juce::Colour (0xfffde047)) : bnCol);
                if (p.bnModeOn) g.fillEllipse (bnPill.getX() + 7.0f, bnPill.getCentreY() - 3.3f, 6.6f, 6.6f);
                else            g.drawEllipse (bnPill.getX() + 7.0f, bnPill.getCentreY() - 3.3f, 6.6f, 6.6f, 1.4f);
                g.setColour (p.bnModeOn ? hudMainInk : (isPastelDay ? hudSoftInk : juce::Colour (0xfffce7f3)));
                g.setFont (hudBoldFont);
                const juce::String bnTxt = p.english
                    ? juce::String::fromUTF8 (p.bnModeOn ? "★ BN MODE: ON" : "★ BN SPECIAL")
                    : (p.bnModeOn ? juce::String::fromUTF8 ("★ BNモード: ON") : juce::String::fromUTF8 ("★ BN特別モード"));
                g.drawFittedText (bnTxt, bnPill.toNearestInt().withTrimmedLeft (16).reduced (2, 0), juce::Justification::centredLeft, 1, 0.85f);
            }
            else
            {
                // v6.3.0 バックナンバー再現時：中央ショートMIXラベル
                g.setColour (hudSoftInk);
                g.setFont (hudSmallFont);
                const juce::String mixBadge = p.activeMixShort.isNotEmpty()
                    ? p.activeMixShort
                    : (p.english ? juce::String ("CARBON DSP") : juce::String::fromUTF8 ("4ノード直接操作"));
                g.drawText (mixBadge,
                            juce::Rectangle<int> (juce::roundToInt (mcPill.getRight() + 8.0f), juce::roundToInt (hudBar.getY() + 5.0f),
                                                  108, 24),
                            juce::Justification::centredLeft, false);
            }
        }
        else
        {
            // v6.2.0 バックナンバー再現時
            g.setColour (hudSoftInk);
            g.setFont (hudBoldFont);
            const juce::String stageTitle = p.activeMixLabel.isNotEmpty()
                ? p.activeMixLabel
                : (p.english ? juce::String::fromUTF8 ("VOCAL ACOUSTIC STAGE  ·  CARBON 64-BIT DSP")
                             : juce::String::fromUTF8 ("歌声ライブ音響ステージ  ·  4ノード直接ドラッグ対応"));
            g.drawText (stageTitle,
                        juce::Rectangle<int> (juce::roundToInt (pitchPill.getRight() + 12.0f), juce::roundToInt (hudBar.getY() + 5.0f),
                                              390, 24),
                        juce::Justification::centredLeft, false);
        }

        // 右: ITU-R BS.1770-4 LUFS / True Peak / Comp GR / Air De-Ess GR 4連精密チップ（v8.0.0: 無音時は正直に -∞ 待機表示！）
        struct TeleChip { juce::String lbl; juce::String val; juce::Colour col; };
        const bool lufsLive = (p.lufsShort > -59.0f);
        const bool tpLive   = (p.truePeakDb > -59.0f);
        const juce::String lufsTxt = lufsLive ? (juce::String (p.lufsShort, 1) + " LUFS") : juce::String::fromUTF8 ("-∞ LUFS");
        const juce::String tpTxt   = tpLive   ? (juce::String (p.truePeakDb, 1) + " dBTP") : juce::String::fromUTF8 ("-∞ dBTP");
        const TeleChip chips[4] = {
            { "LUFS",   lufsTxt, lufsLive ? (isCud ? juce::Colour (0xff56b4e9) : (isPastelDay ? juce::Colour (0xff158f63) : juce::Colour (0xff10e89e)))
                                          : (isPastelDay ? juce::Colour (0xff8a6558) : juce::Colour (0xff94a3b8)) },
            { "PEAK",   tpTxt,   p.truePeakDb > -0.5f ? (isCud ? juce::Colour (0xffd55e00) : juce::Colour (0xfff43f5e))
                                                      : (tpLive ? (isPastelDay ? juce::Colour (0xff0e7fa6) : juce::Colour (0xff38bdf8))
                                                                : (isPastelDay ? juce::Colour (0xff8a6558) : juce::Colour (0xff94a3b8))) },
            { "COMP",   "-" + juce::String (std::abs (p.compGrDb), 1) + "dB", isCud ? juce::Colour (0xfff0e442) : (isPastelDay ? juce::Colour (0xffb45309) : juce::Colour (0xfffbbf24)) },
            { "DE-ESS", "-" + juce::String (std::abs (p.deessGrDb), 1) + "dB", isCud ? juce::Colour (0xffe69f00) : (isPastelDay ? juce::Colour (0xff7c52c9) : juce::Colour (0xffc4b5fd)) }
        };
        float cxRight = hudBar.getRight() - 10.0f;
        const float cw = p.showAntiHowlControl ? 108.0f : (p.showSyncroomControls ? 124.0f : 132.0f);
        const float cGap = p.showAntiHowlControl ? 4.0f : 5.0f;
        for (int cIdx = 3; cIdx >= 0; --cIdx)
        {
            const juce::Rectangle<float> cr (cxRight - cw, hudBar.getY() + 6.0f, cw, 22.0f);
            g.setColour (isPastelDay ? juce::Colour (0xfffffaf6) : juce::Colour (0xff0f1624));
            g.fillRoundedRectangle (cr, 5.5f);
            g.setColour (isPastelDay ? juce::Colour (0xffdfb5a4) : (isHiCon ? juce::Colour (0xff64748b) : juce::Colour (0xff2b3a54)));
            g.drawRoundedRectangle (cr.reduced (0.4f), 5.5f, 1.0f);

            g.setColour (isPastelDay ? juce::Colour (0xff6b4238) : (isHiCon ? juce::Colours::white : juce::Colour (0xffb8c9df)));
            g.setFont (hudSmallFont);
            g.drawText (chips[cIdx].lbl, cr.toNearestInt().withWidth (44).withTrimmedLeft (4), juce::Justification::centredLeft, false);

            g.setColour (chips[cIdx].col);
            g.setFont (hudBoldFont);
            g.drawFittedText (chips[cIdx].val, cr.toNearestInt().withTrimmedLeft (40).withTrimmedRight (4), juce::Justification::centredRight, 1, 0.85f);
            cxRight -= (cw + cGap);
        }
    }

    g.setColour (isPastelDay ? juce::Colour (0xffe0b5a4) : juce::Colour (0xff222e42));
    g.drawRoundedRectangle (screen.reduced (0.5f), 10.0f, 1.0f);
}

// ==============================================================================
// ★ 精密ローレット削り出しスタジオ・ロータリーノブ（31目盛り・64溝金属リング・スピン加工トップ）
//   - Module 1 (クリーン: Emerald) および Module 2 (声の抜け: Electric Cyan, bipolar対応) 共通高品質設計
// ==============================================================================
inline void drawPrecisionStudioKnob (juce::Graphics& g, juce::Point<float> c, float r, float norm01,
                                     juce::Colour colStart, juce::Colour colEnd,
                                     bool bipolarCenterZero = false,
                                     const char* minLbl = "0", const char* midLbl = "50", const char* maxLbl = "100",
                                     int accessMode = 0)
{
    const float v   = juce::jlimit (0.0f, 1.0f, norm01);
    const float a0  = -juce::MathConstants<float>::pi * 0.76f;
    const float a1  =  juce::MathConstants<float>::pi * 0.76f;
    const float ang = a0 + v * (a1 - a0);
    const bool  hiCon = (accessMode == 1);

    // 1. 外周 31本精密キャリブレーション目盛り
    constexpr int kNumTicks = 31;
    const float tickR0 = r * 1.13f;
    for (int i = 0; i < kNumTicks; ++i)
    {
        const float ti = (float) i / (float) (kNumTicks - 1);
        const float ta = a0 + ti * (a1 - a0);
        const bool isMajor = (i % 6 == 0) || (i == kNumTicks / 2);
        const float len = isMajor ? 6.8f : 3.8f;
        const bool lit = bipolarCenterZero
            ? ((v >= 0.40f && ti >= 0.40f && ti <= v + 0.01f) || (v < 0.40f && ti <= 0.40f && ti >= v - 0.01f))
            : (ti <= v + 0.01f);

        const float xIn  = c.x + std::sin (ta) * tickR0;
        const float yIn  = c.y - std::cos (ta) * tickR0;
        const float xOut = c.x + std::sin (ta) * (tickR0 + len);
        const float yOut = c.y - std::cos (ta) * (tickR0 + len);

        g.setColour (lit ? colEnd.withAlpha (isMajor ? 1.0f : 0.80f)
                         : juce::Colour (isMajor ? (hiCon ? 0xff94a3b8 : 0xff64748b) : 0xff2b364a));
        g.drawLine (xIn, yIn, xOut, yOut, isMajor ? (hiCon ? 2.2f : 1.8f) : 1.1f);
    }

    // 目盛り数値ラベル（老眼でもくっきり読める 12.5〜14.5pt 高コントラスト表記）
    g.setFont (juce::Font (juce::FontOptions (hiCon ? 14.2f : 12.5f, juce::Font::bold)));
    g.setColour (hiCon ? juce::Colours::white : juce::Colour (0xffcbd5e1));
    const float lblR = r * 1.34f;
    g.drawText (minLbl, juce::Rectangle<int> (juce::roundToInt (c.x + std::sin (a0) * lblR - 23.0f),
                                              juce::roundToInt (c.y - std::cos (a0) * lblR - 8.0f), 46, 16),
                juce::Justification::centred, false);
    g.drawText (midLbl, juce::Rectangle<int> (juce::roundToInt (c.x - 23.0f),
                                              juce::roundToInt (c.y - lblR - 10.0f), 46, 16),
                juce::Justification::centred, false);
    g.drawText (maxLbl, juce::Rectangle<int> (juce::roundToInt (c.x + std::sin (a1) * lblR - 21.0f),
                                              juce::roundToInt (c.y - std::cos (a1) * lblR - 8.0f), 46, 16),
                juce::Justification::centred, false);

    // 2. 凹型ライトパイプ溝 ＆ ネオンアーク
    const float arcR = r * 1.02f;
    juce::Path trk;
    trk.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (juce::Colour (0xff05070c));
    g.strokePath (trk, juce::PathStrokeType (7.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (0xff232e42));
    g.strokePath (trk, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float arcThick = hiCon ? 5.8f : 4.6f;
    if (bipolarCenterZero)
    {
        const float zeroA = a0 + 0.40f * (a1 - a0); // -6..+9 dB における 0 dB = 0.40
        drawNeonArc (g, c, arcR, juce::jmin (zeroA, ang), juce::jmax (zeroA, ang), colStart, colEnd, arcThick, 0.30f, false);
        const float tipX = c.x + std::sin (ang) * arcR, tipY = c.y - std::cos (ang) * arcR;
        g.setColour (colEnd.withAlpha (0.45f));
        g.fillEllipse (tipX - 5.5f, tipY - 5.5f, 11.0f, 11.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (tipX - 2.3f, tipY - 2.3f, 4.6f, 4.6f);
    }
    else
    {
        drawNeonArc (g, c, arcR, a0, ang, colStart, colEnd, arcThick, 0.30f, true);
    }

    // 3. 凹型ポケットウェル ＋ アンビエントドロップシャドウ ＋ CNC面取り金属ベゼルスカート
    const float wellR  = r * 0.94f;
    const float skirtR = r * 0.89f;
    g.setColour (juce::Colour (0xff04060b));
    g.fillEllipse (c.x - wellR, c.y - wellR, wellR * 2.0f, wellR * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawEllipse (c.x - wellR, c.y - wellR, wellR * 2.0f, wellR * 2.0f, 1.0f);

    g.setColour (juce::Colours::black.withAlpha (0.76f));
    g.fillEllipse (c.x - skirtR - 1.0f, c.y - skirtR + 6.5f, (skirtR + 1.0f) * 2.0f, (skirtR + 1.0f) * 2.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff435068), c.x - skirtR, c.y - skirtR,
                                             juce::Colour (0xff0c1018), c.x + skirtR, c.y + skirtR, false));
    g.fillEllipse (c.x - skirtR, c.y - skirtR, skirtR * 2.0f, skirtR * 2.0f);

    // 4. 64溝ローレット（Knurled）チタン外周グリップリング
    const float knurlOuter = r * 0.865f;
    const float knurlInner = r * 0.735f;
    constexpr int kFlutes = 64;
    for (int f = 0; f < kFlutes; ++f)
    {
        const float fa = ang * 0.45f + (float) f * juce::MathConstants<float>::twoPi / (float) kFlutes;
        const float light = 0.5f + 0.5f * std::cos (fa + 0.72f);
        const juce::Colour flCol = (f % 2 == 0)
            ? juce::Colour (0xff171d2a).interpolatedWith (juce::Colour (0xff6b7b96), light * light)
            : juce::Colour (0xff090c13);
        g.setColour (flCol);
        g.drawLine (c.x + std::sin (fa) * knurlInner, c.y - std::cos (fa) * knurlInner,
                    c.x + std::sin (fa) * knurlOuter, c.y - std::cos (fa) * knurlOuter, 1.85f);
    }

    // 5. スピン加工コンケーブ（凹面）アノダイズド・トップキャップ（異方性金属光沢＋CNC面取りリム）
    const float capR = r * 0.725f;
    {
        juce::ColourGradient capGrad (juce::Colour (0xff3c475e), c.x - capR * 0.75f, c.y - capR * 0.75f,
                                      juce::Colour (0xff121722), c.x + capR * 0.75f, c.y + capR * 0.75f, false);
        capGrad.addColour (0.42, juce::Colour (0xff242c3c));
        capGrad.addColour (0.58, juce::Colour (0xff2e384b));
        g.setGradientFill (capGrad);
        g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    }

    // 微細な旋盤同心ヘアライン
    g.setColour (juce::Colours::white.withAlpha (0.055f));
    g.drawEllipse (c.x - capR * 0.74f, c.y - capR * 0.74f, capR * 1.48f, capR * 1.48f, 0.8f);
    g.drawEllipse (c.x - capR * 0.46f, c.y - capR * 0.46f, capR * 0.92f, capR * 0.92f, 0.8f);

    // CNC ダイヤモンドカット上縁スペキュラリム
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.42f), c.x - capR * 0.4f, c.y - capR,
                                             juce::Colours::white.withAlpha (0.03f), c.x + capR * 0.4f, c.y + capR, false));
    g.drawEllipse (c.x - capR + 0.6f, c.y - capR + 0.6f, (capR - 0.6f) * 2.0f, (capR - 0.6f) * 2.0f, 1.35f);

    // 中央エングレーブ凹みドット
    g.setColour (juce::Colour (0xff0b0f17));
    g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
    g.setColour (colEnd.withAlpha (0.45f));
    g.drawEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f, 1.0f);

    // 6. 発光インデックス・ポインタースリット（老眼特大時は極太高視認針）
    const float p0x = c.x + std::sin (ang) * (capR * 0.30f), p0y = c.y - std::cos (ang) * (capR * 0.30f);
    const float p1x = c.x + std::sin (ang) * (capR * 0.90f), p1y = c.y - std::cos (ang) * (capR * 0.90f);
    g.setColour (colEnd.withAlpha (hiCon ? 0.65f : 0.42f));
    g.drawLine (p0x, p0y, p1x, p1y, hiCon ? 7.2f : 5.4f);
    g.setColour (juce::Colours::white);
    g.drawLine (p0x, p0y, p1x, p1y, hiCon ? 3.5f : 2.4f);
}

// ==============================================================================
// ★ Module 3: 『03 声色トーン（COOL ◀▶ WARM）』— 倍音ウィングメーター ＋ 精密スタジオ水平フェーダー
// ==============================================================================
inline void drawStudioToneModuleControls (juce::Graphics& g, juce::Rectangle<float> moduleBox,
                                          juce::Rectangle<float> trackSlot,
                                          float norm01, float silkPct, float velvetPct,
                                          const juce::Font& microFont,
                                          int accessMode = 0,
                                          int pastelMode = 0,
                                          const juce::String& silkSubLabel = juce::String::fromUTF8 ("◀ 透明エアー"),
                                          const juce::String& velvetSubLabel = juce::String::fromUTF8 ("真空管の艶 ▶"))
{
    const float pos = juce::jlimit (0.0f, 1.0f, norm01);
    const bool  hiCon = (accessMode == 1);
    const bool  isCud = (accessMode == 3);
    const bool  pDay  = (pastelMode == 1 && ! hiCon);
    const bool  pNgt  = (pastelMode == 2 && ! hiCon);
    const juce::Colour coolCol = isCud ? juce::Colour (0xff56b4e9) : (pDay ? juce::Colour (0xff0e7fa6) : juce::Colour (0xff00d8ff));
    const juce::Colour warmCol = isCud ? juce::Colour (0xffe69f00) : (pDay ? juce::Colour (0xffc9466a) : juce::Colour (0xffff8a2a));

    // 1. 上段：SILK AIR (左シアン翼) vs VELVET BODY (右アンバー翼) 12セグメント倍音バランスアナライザ
    const juce::Rectangle<float> balBox (moduleBox.getX() + 16.0f, moduleBox.getY() + 46.0f,
                                         moduleBox.getWidth() - 32.0f, 74.0f);
    if (pDay || pNgt) drawPastelRecessedDock (g, balBox, pNgt, 9.0f);
    else              drawRecessedDock (g, balBox, 9.0f);

    g.setFont (microFont);
    g.setColour (pDay ? coolCol : coolCol.brighter (0.20f));
    g.drawFittedText ("SILK " + juce::String (juce::roundToInt (silkPct)) + "%",
                      juce::Rectangle<int> (juce::roundToInt (balBox.getX() + 8.0f), juce::roundToInt (balBox.getY() + 5.0f), 118, 17),
                      juce::Justification::centredLeft, 1, 0.88f);
    g.setColour (pDay ? warmCol : warmCol.brighter (0.20f));
    g.drawFittedText ("VELVET " + juce::String (juce::roundToInt (velvetPct)) + "%",
                      juce::Rectangle<int> (juce::roundToInt (balBox.getRight() - 126.0f), juce::roundToInt (balBox.getY() + 5.0f), 118, 17),
                      juce::Justification::centredRight, 1, 0.88f);

    const float midX = balBox.getCentreX();
    const float barY = balBox.getY() + 28.0f;
    const float barH = 14.0f;
    const float wingW = (balBox.getWidth() - 28.0f) * 0.5f;
    const float silkNorm   = juce::jlimit (0.0f, 1.0f, silkPct / 92.0f);
    const float velvetNorm = juce::jlimit (0.0f, 1.0f, velvetPct / 92.0f);
    const juce::Colour unlitTrack = pDay ? juce::Colour (0xffe8cfc3) : (pNgt ? juce::Colour (0xff28243c) : juce::Colour (0xff121926));

    // v8.0.0: ブロック玩具風セグメントを廃止し、精密スタジオ連続ライトパイプリボン＆微細目盛りへ刷新
    const juce::Rectangle<float> leftTrack  (midX - 4.0f - wingW, barY, wingW, barH);
    const juce::Rectangle<float> rightTrack (midX + 4.0f,         barY, wingW, barH);
    g.setColour (unlitTrack);
    g.fillRoundedRectangle (leftTrack,  4.0f);
    g.fillRoundedRectangle (rightTrack, 4.0f);
    g.setColour (pDay ? juce::Colour (0xffd8b4a4) : juce::Colour (0xff222f46));
    g.drawRoundedRectangle (leftTrack.reduced (0.4f),  4.0f, 0.9f);
    g.drawRoundedRectangle (rightTrack.reduced (0.4f), 4.0f, 0.9f);

    if (silkNorm > 0.01f)
    {
        const float fw = juce::jmax (4.0f, wingW * silkNorm);
        const juce::Rectangle<float> fillL (midX - 4.0f - fw, barY + 1.2f, fw, barH - 2.4f);
        g.setGradientFill (juce::ColourGradient (coolCol.withAlpha (0.45f), midX - 4.0f, barY,
                                                 coolCol, fillL.getX(), barY, false));
        g.fillRoundedRectangle (fillL, 3.0f);
    }
    if (velvetNorm > 0.01f)
    {
        const float fw = juce::jmax (4.0f, wingW * velvetNorm);
        const juce::Rectangle<float> fillR (midX + 4.0f, barY + 1.2f, fw, barH - 2.4f);
        g.setGradientFill (juce::ColourGradient (warmCol.withAlpha (0.45f), midX + 4.0f, barY,
                                                 warmCol, fillR.getRight(), barY, false));
        g.fillRoundedRectangle (fillR, 3.0f);
    }
    for (int tk = 1; tk < 4; ++tk)
    {
        const float off = wingW * ((float) tk * 0.25f);
        g.setColour ((pDay ? juce::Colour (0xff784c40) : juce::Colours::black).withAlpha (0.28f));
        g.drawVerticalLine (juce::roundToInt (midX - 4.0f - off), barY + 2.0f, barY + barH - 2.0f);
        g.drawVerticalLine (juce::roundToInt (midX + 4.0f + off), barY + 2.0f, barY + barH - 2.0f);
    }
    g.setColour (pDay ? juce::Colour (0xff6b4238) : juce::Colours::white.withAlpha (0.65f));
    g.fillRoundedRectangle (midX - 1.2f, barY - 2.5f, 2.4f, barH + 5.0f, 1.0f);

    g.setColour (pDay ? juce::Colour (0xff4a2a22) : (hiCon ? juce::Colours::white : juce::Colour (0xffcbd5e1)));
    g.drawFittedText (silkSubLabel,
                      juce::Rectangle<int> (juce::roundToInt (balBox.getX() + 8.0f), juce::roundToInt (balBox.getBottom() - 22.0f), 118, 17),
                      juce::Justification::centredLeft, 1, 0.88f);
    g.drawFittedText (velvetSubLabel,
                      juce::Rectangle<int> (juce::roundToInt (balBox.getRight() - 126.0f), juce::roundToInt (balBox.getBottom() - 22.0f), 118, 17),
                      juce::Justification::centredRight, 1, 0.88f);

    // 2. 中段：キャリブレーション目盛り (-100 / -50 / 0 / +50 / +100)
    const float minX = trackSlot.getX() + 20.0f;
    const float maxX = trackSlot.getRight() - 20.0f;
    static const char* const kScaleLbls[5] = { "-100", "-50", "0", "+50", "+100" };
    g.setFont (microFont);
    for (int i = 0; i <= 20; ++i)
    {
        const float ti = (float) i / 20.0f;
        const float tx = minX + ti * (maxX - minX);
        const bool major = (i % 5 == 0);
        g.setColour (major ? (pDay ? juce::Colour (0xff522e25) : (hiCon ? juce::Colours::white : juce::Colour (0xffa8b8d0)))
                           : (pDay ? juce::Colour (0xffd5ada0) : juce::Colour (0xff2e3a50)));
        g.drawVerticalLine (juce::roundToInt (tx), trackSlot.getY() - (major ? 10.0f : 6.0f), trackSlot.getY() - 2.0f);
        if (major)
        {
            g.drawText (kScaleLbls[i / 5],
                        juce::Rectangle<int> (juce::roundToInt (tx - 22.0f), juce::roundToInt (trackSlot.getY() - 26.0f), 44, 15),
                        juce::Justification::centred, false);
        }
    }

    // 3. 凹型水平フェーダースロット ＆ センター基準双方向ライトパイプ
    if (pDay || pNgt) drawPastelRecessedDock (g, trackSlot, pNgt, trackSlot.getHeight() * 0.5f);
    else              drawRecessedDock (g, trackSlot, trackSlot.getHeight() * 0.5f);
    const juce::Rectangle<float> groove (minX, trackSlot.getCentreY() - 4.5f, maxX - minX, 9.0f);
    g.setColour (pDay ? juce::Colour (0xffdfbfb2) : juce::Colour (0xff04060a));
    g.fillRoundedRectangle (groove, 4.5f);

    const float centerPx = groove.getCentreX();
    const float thumbX   = minX + pos * (maxX - minX);
    if (std::abs (thumbX - centerPx) > 2.0f)
    {
        const float lx = juce::jmin (centerPx, thumbX);
        const float rw = std::abs (thumbX - centerPx);
        const juce::Colour activeCol = (pos < 0.5f) ? coolCol : warmCol;
        g.setGradientFill (juce::ColourGradient (activeCol.withAlpha (0.45f), centerPx, groove.getCentreY(),
                                                 activeCol, thumbX, groove.getCentreY(), false));
        g.fillRoundedRectangle (lx, groove.getY() + 1.0f, rw, groove.getHeight() - 2.0f, 3.5f);
    }

    // 4. 3D 削り出しダークガンメタル＆ブラッシュドチタン水平フェーダーキャップ
    const juce::Rectangle<float> cap (thumbX - 15.0f, trackSlot.getCentreY() - 18.0f, 30.0f, 36.0f);
    g.setColour (juce::Colours::black.withAlpha (0.76f));
    g.fillRoundedRectangle (cap.translated (0.0f, 3.5f), 5.5f);

    juce::ColourGradient capGrad (juce::Colour (0xff5c687d), cap.getX(), cap.getY(),
                                  juce::Colour (0xff232a38), cap.getRight(), cap.getY(), false);
    capGrad.addColour (0.20, juce::Colour (0xffb8c5d9));
    capGrad.addColour (0.50, juce::Colour (0xff313a4d));
    capGrad.addColour (0.80, juce::Colour (0xff9aa8be));
    g.setGradientFill (capGrad);
    g.fillRoundedRectangle (cap, 5.0f);

    for (float dx : { -6.0f, -3.5f, 3.5f, 6.0f })
    {
        g.setColour (juce::Colours::black.withAlpha (0.38f));
        g.drawVerticalLine (juce::roundToInt (cap.getCentreX() + dx), cap.getY() + 6.0f, cap.getBottom() - 6.0f);
    }

    const juce::Colour idxCol = (pos < 0.47f) ? coolCol : (pos > 0.53f ? warmCol : juce::Colours::white);
    g.setColour (idxCol);
    g.fillRoundedRectangle (cap.getCentreX() - 1.3f, cap.getY() + 5.5f, 2.6f, cap.getHeight() - 11.0f, 1.3f);
    g.setColour (juce::Colours::white.withAlpha (0.42f));
    g.drawRoundedRectangle (cap.reduced (0.5f), 5.0f, 1.0f);
}

// ==============================================================================
// ★ Module 4: 『04 ひろがり（残響）』— 3重発光空間レーダーリング ＋ 削り出しセンターノブ
// ==============================================================================
inline void drawSpatialRadarKnob (juce::Graphics& g, juce::Point<float> c, float r, float norm01, int accessMode = 0)
{
    const float v  = juce::jlimit (0.0f, 1.0f, norm01);
    const bool  hiCon = (accessMode == 1);
    const float a0 = -juce::MathConstants<float>::pi * 0.76f;
    const float a1 =  juce::MathConstants<float>::pi * 0.76f;
    const float aSpan = a1 - a0;

    // 外周 31目盛り
    constexpr int kTicks = 31;
    for (int i = 0; i < kTicks; ++i)
    {
        const float ti = (float) i / (float) (kTicks - 1);
        const float ta = a0 + ti * aSpan;
        const bool major = (i % 6 == 0);
        const bool lit   = (ti <= v + 0.01f);
        const float rIn  = r * 1.13f;
        const float rOut = rIn + (major ? 6.5f : 3.6f);
        g.setColour (lit ? juce::Colour (0xffa78bfa).withAlpha (major ? 1.0f : 0.78f)
                         : juce::Colour (major ? (hiCon ? 0xff94a3b8 : 0xff64748b) : 0xff2b364a));
        g.drawLine (c.x + std::sin (ta) * rIn,  c.y - std::cos (ta) * rIn,
                    c.x + std::sin (ta) * rOut, c.y - std::cos (ta) * rOut, major ? (hiCon ? 2.1f : 1.7f) : 1.0f);
    }

    // レーダー十字レチクル
    g.setColour (juce::Colour (0xff233047));
    g.drawHorizontalLine (juce::roundToInt (c.y), c.x - r * 1.08f, c.x + r * 1.08f);
    g.drawVerticalLine   (juce::roundToInt (c.x), c.y - r * 1.08f, c.y + r * 1.08f);

    // L / C / R ステレオ音場ガイドラベル（高視認 12.8〜14.5pt 太字）
    g.setFont (juce::Font (juce::FontOptions (hiCon ? 14.5f : 12.8f, juce::Font::bold)));
    g.setColour (hiCon ? juce::Colours::white : juce::Colour (0xffcbd5e1));
    g.drawText ("L", juce::Rectangle<int> (juce::roundToInt (c.x - r * 1.48f - 8.0f), juce::roundToInt (c.y - 8.0f), 22, 16), juce::Justification::centred, false);
    g.drawText ("C", juce::Rectangle<int> (juce::roundToInt (c.x - 11.0f), juce::roundToInt (c.y - r * 1.37f - 9.0f), 22, 16), juce::Justification::centred, false);
    g.drawText ("R", juce::Rectangle<int> (juce::roundToInt (c.x + r * 1.48f - 14.0f), juce::roundToInt (c.y - 8.0f), 22, 16), juce::Justification::centred, false);

    // 3重シンメトリック立体音場オーラリング（12時＝センター定位から左右 L/R へ対称に広がる3D残響ステージ！）
    const float radii[3]  = { r * 1.02f, r * 0.84f, r * 0.67f };
    const float widths[3] = { 4.4f, 3.8f, 3.4f };
    const juce::Colour cStarts[3] = { juce::Colour (0xff38bdf8), juce::Colour (0xff00d8ff), juce::Colour (0xfff59e0b) };
    const juce::Colour cEnds[3]   = { juce::Colour (0xffa78bfa), juce::Colour (0xff7dd3fc), juce::Colour (0xffffb703) };

    for (int i = 0; i < 3; ++i)
    {
        const float ri = radii[i];
        g.setColour (juce::Colour (0xff06080e));
        g.drawEllipse (c.x - ri, c.y - ri, ri * 2.0f, ri * 2.0f, widths[i] + 3.2f);
        g.setColour (juce::Colour (0xff1e2738));
        g.drawEllipse (c.x - ri, c.y - ri, ri * 2.0f, ri * 2.0f, 1.2f);

        const float halfSpread = juce::jlimit (0.14f, 1.0f, 0.16f + v * (0.90f - (float) i * 0.08f)) * (aSpan * 0.5f);
        drawNeonArc (g, c, ri, -halfSpread, halfSpread, cStarts[i], cEnds[i], widths[i], 0.30f, false);

        // 左右両端のステレオ拡散グロービーズ
        for (float sgn : { -1.0f, 1.0f })
        {
            const float bx = c.x + std::sin (sgn * halfSpread) * ri;
            const float by = c.y - std::cos (sgn * halfSpread) * ri;
            g.setColour (cEnds[i].withAlpha (0.42f));
            g.fillEllipse (bx - 4.0f, by - 4.0f, 8.0f, 8.0f);
            g.setColour (juce::Colours::white.withAlpha (0.90f));
            g.fillEllipse (bx - 1.5f, by - 1.5f, 3.0f, 3.0f);
        }
    }

    // 中心の削り出しアノダイズド・ロータリーコア
    const float coreR = r * 0.50f;
    const float ang   = a0 + v * aSpan;
    g.setColour (juce::Colours::black.withAlpha (0.76f));
    g.fillEllipse (c.x - coreR, c.y - coreR + 4.5f, coreR * 2.0f, coreR * 2.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c475e), c.x - coreR * 0.65f, c.y - coreR * 0.65f,
                                             juce::Colour (0xff10141e), c.x + coreR * 0.7f, c.y + coreR * 0.7f, false));
    g.fillEllipse (c.x - coreR, c.y - coreR, coreR * 2.0f, coreR * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.34f));
    g.drawEllipse (c.x - coreR + 0.5f, c.y - coreR + 0.5f, (coreR - 0.5f) * 2.0f, (coreR - 0.5f) * 2.0f, 1.2f);

    // 中央エングレーブ凹みドット（AI幾何学ダイヤを廃止し、精密旋盤センターに統一）
    g.setColour (juce::Colour (0xff0b0f17));
    g.fillEllipse (c.x - 4.6f, c.y - 4.6f, 9.2f, 9.2f);
    g.setColour (juce::Colour (0xffa78bfa).withAlpha (0.52f));
    g.drawEllipse (c.x - 4.6f, c.y - 4.6f, 9.2f, 9.2f, 1.0f);
    const float p0x = c.x + std::sin (ang) * (coreR * 0.34f), p0y = c.y - std::cos (ang) * (coreR * 0.34f);
    const float p1x = c.x + std::sin (ang) * (coreR * 0.88f), p1y = c.y - std::cos (ang) * (coreR * 0.88f);
    g.setColour (juce::Colours::white);
    g.drawLine (p0x, p0y, p1x, p1y, 2.2f);
}

// ==============================================================================
// ★ Right Mastering Strip: 『MASTER OUT / 声の大きさ』
//   - ガレージシャッター状の旧ホイールを完全廃止！
//   - L/R デュアル34段マスタリングLEDバーグラフ ＋ dB目盛り ＋ 100mm本格スタジオコンソールフェーダー
// ==============================================================================
inline void drawMasteringOutputStrip (juce::Graphics& g, juce::Rectangle<float> meterArea,
                                      juce::Rectangle<float> faderArea,
                                      float volNorm01, float liveLevel01,
                                      int accessMode = 0,
                                      int pastelMode = 0)
{
    const bool hiCon = (accessMode == 1);
    const bool isCud = (accessMode == 3);
    const bool pDay  = (pastelMode == 1 && ! hiCon);
    const bool pNgt  = (pastelMode == 2 && ! hiCon);
    // 1. 左：凹型 OLED デュアルチャンネル L/R 34段 LED バーグラフ（RectangleList 精密差分再描画対応）
    if (g.clipRegionIntersects (meterArea.toNearestInt().expanded (4)))
    {
    if (pDay || pNgt) drawPastelRecessedDock (g, meterArea, pNgt, 10.0f);
    else              drawRecessedDock (g, meterArea, 10.0f);

    const float padTop = 16.0f, padBot = 24.0f;
    const float barTop = meterArea.getY() + padTop;
    const float barH   = meterArea.getHeight() - padTop - padBot;

    // dB ルーラー目盛り（老眼・色弱配慮の高コントラスト 12.2〜13.6pt）
    struct DbMark { float norm; const char* txt; };
    static constexpr DbMark kMarks[8] = {
        { 0.96f, "+3" }, { 0.84f, " 0" }, { 0.72f, "-3" }, { 0.60f, "-6" },
        { 0.45f, "-12" }, { 0.32f, "-18" }, { 0.20f, "-24" }, { 0.07f, "-48" }
    };
    g.setFont (juce::Font (juce::FontOptions (hiCon ? 13.4f : 12.0f, juce::Font::bold)));
    for (const auto& m : kMarks)
    {
        const float my = barTop + (1.0f - m.norm) * barH;
        const bool isZero = (std::abs (m.norm - 0.84f) < 0.02f);
        g.setColour (isZero ? (pDay ? juce::Colour (0xffb83254) : juce::Colour (0xfffde047))
                            : (pDay ? juce::Colour (0xff522e25) : (hiCon ? juce::Colours::white : juce::Colour (0xffb8c9df))));
        g.drawText (m.txt, juce::Rectangle<int> (juce::roundToInt (meterArea.getX() + 3.0f), juce::roundToInt (my - 7.0f), 31, 15),
                    juce::Justification::centredRight, false);
        g.setColour (isZero ? (pDay ? juce::Colour (0xffb83254).withAlpha (0.55f) : juce::Colour (0xfffde047).withAlpha (0.65f))
                            : (pDay ? juce::Colour (0xffe2c5b8) : juce::Colour (0xff263449)));
        g.drawHorizontalLine (juce::roundToInt (my), meterArea.getX() + 36.0f, meterArea.getRight() - 10.0f);
    }

    // L / R 2列の精密 34 セグメント LED バー（色弱CUD時は Okabe-Ito 明度段階＋境界線表示）
    constexpr int kSegs = 34;
    const float segStep = barH / (float) kSegs;
    const float segH    = juce::jmax (3.0f, segStep * 0.68f);
    const float colsLeft = meterArea.getX() + 40.0f;
    const float colsW    = meterArea.getRight() - 11.0f - colsLeft;
    const float colW     = (colsW - 6.0f) * 0.5f;

    // v8.0.0: 無音時にフェーダー位置で勝手に -3dB まで点灯していた偽メーターを廃止し、実出力レベルのみを正直に駆動！
    const float dispL = (liveLevel01 > 0.015f)
                      ? juce::jlimit (0.0f, 1.0f, liveLevel01 * (0.42f + 0.90f * volNorm01))
                      : 0.0f;
    const float dispR = (dispL > 0.0f)
                      ? juce::jlimit (0.0f, 1.0f, dispL * 0.985f)
                      : 0.0f;
    const int peakSegL = (dispL > 0.02f) ? juce::jlimit (0, kSegs - 1, juce::roundToInt (dispL * (float) (kSegs - 1))) : -1;
    const int peakSegR = (dispR > 0.02f) ? juce::jlimit (0, kSegs - 1, juce::roundToInt (dispR * (float) (kSegs - 1))) : -1;

    for (int s = 0; s < kSegs; ++s)
    {
        const float t  = (float) s / (float) (kSegs - 1);
        const float sy = barTop + barH - (float) (s + 1) * segStep + (segStep - segH) * 0.5f;

        const juce::Colour zoneCol = isCud
            ? ((t < 0.76f) ? juce::Colour (0xff56b4e9)
                           : (t < 0.90f ? juce::Colour (0xfff0e442) : juce::Colour (0xffd55e00)))
            : ((t < 0.52f) ? juce::Colour (0xff10e89e)
                           : (t < 0.76f ? juce::Colour (0xff00d8ff)
                                        : (t < 0.90f ? juce::Colour (0xffff9f1c) : juce::Colour (0xfff43f5e))));

        for (int ch = 0; ch < 2; ++ch)
        {
            const float bx  = colsLeft + (float) ch * (colW + 6.0f);
            const float val = (ch == 0) ? dispL : dispR;
            const int pkIdx = (ch == 0) ? peakSegL : peakSegR;
            const bool isLit  = (val > 0.015f) && (t <= val + 0.008f);
            const bool isPeak = (pkIdx >= 0 && s == pkIdx);

            if (isLit || isPeak)
            {
                g.setColour (isPeak ? zoneCol.brighter (0.45f) : zoneCol.withAlpha (0.90f));
                g.fillRoundedRectangle (bx, sy, colW, segH, 1.6f);
                if (isCud && t >= 0.90f)
                {
                    g.setColour (juce::Colours::white);
                    g.drawRoundedRectangle (bx, sy, colW, segH, 1.4f, 0.9f);
                }
            }
            else
            {
                g.setColour (pDay ? juce::Colour (0xffe8cfc3) : (pNgt ? juce::Colour (0xff2a253d) : juce::Colour (0xff131a28)));
                g.fillRoundedRectangle (bx, sy, colW, segH, 1.6f);
            }
        }
    }

    // L / R フッターラベル
    g.setFont (juce::Font (juce::FontOptions (hiCon ? 14.0f : 12.8f, juce::Font::bold)));
    g.setColour (pDay ? juce::Colour (0xff47251d) : (hiCon ? juce::Colours::white : juce::Colour (0xffdbe4f0)));
    g.drawText ("L", juce::Rectangle<int> (juce::roundToInt (colsLeft), juce::roundToInt (meterArea.getBottom() - 21.0f), juce::roundToInt (colW), 16),
                juce::Justification::centred, false);
    g.drawText ("R", juce::Rectangle<int> (juce::roundToInt (colsLeft + colW + 6.0f), juce::roundToInt (meterArea.getBottom() - 21.0f), juce::roundToInt (colW), 16),
                juce::Justification::centred, false);
    }

    // 2. 右：100mm スタジオ・マスタリングコンソール縦フェーダー（歌唱中のメーター差分再描画時は丸ごとスキップ！）
    if (! g.clipRegionIntersects (faderArea.toNearestInt().expanded (4)))
        return;
    if (pDay || pNgt) drawPastelRecessedDock (g, faderArea, pNgt, 10.0f);
    else              drawRecessedDock (g, faderArea, 10.0f);
    const float trackTop = faderArea.getY() + 20.0f;
    const float trackBot = faderArea.getBottom() - 20.0f;
    const float trackH   = trackBot - trackTop;
    const float fcx      = faderArea.getX() + 42.0f;

    struct FaderTick { float norm; const char* lbl; bool unity; };
    static constexpr FaderTick kFTicks[7] = {
        { 1.000f, "160%", false },
        { 0.812f, "130%", false },
        { 0.625f, "100%", true  },
        { 0.468f, " 75%", false },
        { 0.312f, " 50%", false },
        { 0.156f, " 25%", false },
        { 0.000f, "  0%", false }
    };
    g.setFont (juce::Font (juce::FontOptions (hiCon ? 13.4f : 12.2f, juce::Font::bold)));
    for (const auto& ft : kFTicks)
    {
        const float fy = trackBot - ft.norm * trackH;
        g.setColour (ft.unity ? (pDay ? juce::Colour (0xffb83254) : juce::Colour (0xfffde047))
                              : (pDay ? juce::Colour (0xffa87e70) : juce::Colour (0xff475569)));
        g.drawHorizontalLine (juce::roundToInt (fy), fcx - 31.0f, fcx - 23.0f);
        g.drawHorizontalLine (juce::roundToInt (fy), fcx + 23.0f, fcx + 33.0f);

        g.setColour (ft.unity ? (pDay ? juce::Colour (0xffb83254) : juce::Colour (0xfffde047))
                              : (pDay ? juce::Colour (0xff47251d) : (hiCon ? juce::Colours::white : juce::Colour (0xffcbd5e1))));
        g.drawText (ft.lbl,
                    juce::Rectangle<int> (juce::roundToInt (fcx + 35.0f), juce::roundToInt (fy - 8.0f), 54, 16),
                    juce::Justification::centredLeft, false);
    }
    for (int sub = 0; sub <= 24; ++sub)
    {
        const float fy = trackBot - ((float) sub / 24.0f) * trackH;
        g.setColour (pDay ? juce::Colour (0xffdfbfb2) : juce::Colour (0xff1e293b));
        g.drawHorizontalLine (juce::roundToInt (fy), fcx - 28.0f, fcx - 24.0f);
        g.drawHorizontalLine (juce::roundToInt (fy), fcx + 24.0f, fcx + 29.0f);
    }

    // 凹型フェーダースロット溝 ＋ 発光レベル充填バー
    const juce::Rectangle<float> slot (fcx - 5.5f, trackTop, 11.0f, trackH);
    g.setColour (pDay ? juce::Colour (0xffd8b4a4) : juce::Colour (0xff030508));
    g.fillRoundedRectangle (slot, 5.5f);
    g.setColour (juce::Colour (0xff1d2638));
    g.drawRoundedRectangle (slot.reduced (0.4f), 5.5f, 0.9f);

    const float clampedPos = juce::jlimit (0.0f, 1.0f, volNorm01);
    const float fillH = clampedPos * (trackH - 6.0f);
    if (fillH > 2.0f)
    {
        const juce::Rectangle<float> fillR (slot.getX() + 2.2f, slot.getBottom() - 3.0f - fillH, slot.getWidth() - 4.4f, fillH);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff9f1c), fillR.getCentreX(), fillR.getY(),
                                                 juce::Colour (0xff00d8ff), fillR.getCentreX(), fillR.getBottom(), false));
        g.fillRoundedRectangle (fillR, 3.2f);
    }

    // 3D 削り出しスタジオ・マスタリングフェーダーキャップ (44 x 32 px: 目盛りと一切干渉しない精密プロポーション)
    const float capCy = trackBot - clampedPos * trackH;
    const juce::Rectangle<float> cap (fcx - 22.0f, capCy - 16.0f, 44.0f, 32.0f);

    g.setColour (juce::Colours::black.withAlpha (0.80f));
    g.fillRoundedRectangle (cap.translated (0.0f, 4.5f), 5.5f);

    juce::ColourGradient fGrad (juce::Colour (0xff7c889e), cap.getX(), cap.getY(),
                                juce::Colour (0xff232a38), cap.getX(), cap.getBottom(), false);
    fGrad.addColour (0.18, juce::Colour (0xffc8d3e6));
    fGrad.addColour (0.48, juce::Colour (0xff323b4d));
    fGrad.addColour (0.80, juce::Colour (0xff9aa6bc));
    g.setGradientFill (fGrad);
    g.fillRoundedRectangle (cap, 5.0f);

    for (float dy : { -8.0f, -5.2f, 5.2f, 8.0f })
    {
        g.setColour (juce::Colours::black.withAlpha (0.40f));
        g.drawHorizontalLine (juce::roundToInt (capCy + dy), cap.getX() + 6.0f, cap.getRight() - 6.0f);
    }

    g.setColour (juce::Colour (0xffffb703));
    g.fillRoundedRectangle (cap.getX() + 3.5f, capCy - 1.5f, cap.getWidth() - 7.0f, 3.0f, 1.4f);
    g.setColour (juce::Colours::white.withAlpha (0.90f));
    g.fillRect (cap.getX() + 5.5f, capCy - 0.5f, cap.getWidth() - 11.0f, 1.0f);

    g.setColour (juce::Colours::white.withAlpha (0.42f));
    g.drawRoundedRectangle (cap.reduced (0.5f), 5.0f, 1.0f);
}

// ==============================================================================
// ★ 下部コントローラーデッキ用：L2 / R2 アナログトリガー・エクスプレッションポッド
// ==============================================================================
inline void drawTriggerExpressionPod (juce::Graphics& g, juce::Rectangle<float> pod,
                                      const juce::String& badgeTxt, const juce::String& roleTxt,
                                      float amount01, juce::Colour accentCol,
                                      const juce::Font& titleFont, const juce::Font& subFont,
                                      int pastelMode = 0)
{
    const bool pDay = (pastelMode == 1);
    const bool pNgt = (pastelMode == 2);
    if (pDay || pNgt) drawPastelRecessedDock (g, pod, pNgt, 11.0f);
    else              drawRecessedDock (g, pod, 11.0f);
    const float v = juce::jlimit (0.0f, 1.0f, amount01);

    // 上段：トリガーバッジ + パーセント数値
    const juce::Rectangle<float> badge (pod.getX() + 10.0f, pod.getY() + 9.0f, 108.0f, 20.0f);
    g.setColour (accentCol.withAlpha (0.18f));
    g.fillRoundedRectangle (badge, 5.0f);
    g.setColour (accentCol.withAlpha (0.75f));
    g.drawRoundedRectangle (badge.reduced (0.4f), 5.0f, 1.0f);
    g.setColour (pDay ? accentCol.darker (0.25f) : accentCol.brighter (0.25f));
    g.setFont (subFont);
    g.drawFittedText (badgeTxt, badge.toNearestInt().reduced (3, 0), juce::Justification::centred, 1, 0.85f);

    g.setColour (pDay ? juce::Colour (0xff381e18) : juce::Colours::white);
    g.setFont (titleFont);
    g.drawText (juce::String (juce::roundToInt (v * 100.0f)) + "%",
                juce::Rectangle<int> (juce::roundToInt (pod.getRight() - 72.0f), juce::roundToInt (pod.getY() + 7.0f), 62, 24),
                juce::Justification::centredRight, false);

    // 中段：v8.0.0 連続スタジオ・リニアライトパイプ＆微細目盛り（16ブロック玩具風ゲージを刷新）
    const float barX = pod.getX() + 12.0f;
    const float barW = pod.getWidth() - 24.0f;
    const float barY = pod.getY() + 39.0f;
    const float barH = 14.0f;
    const juce::Rectangle<float> trk (barX, barY, barW, barH);
    g.setColour (pDay ? juce::Colour (0xffe8cfc3) : (pNgt ? juce::Colour (0xff262238) : juce::Colour (0xff0e1420)));
    g.fillRoundedRectangle (trk, 4.5f);
    g.setColour (pDay ? juce::Colour (0xffd8b4a4) : juce::Colour (0xff243248));
    g.drawRoundedRectangle (trk.reduced (0.4f), 4.5f, 0.9f);

    if (v > 0.01f)
    {
        const float fw = juce::jmax (5.0f, (barW - 2.4f) * v);
        const juce::Rectangle<float> fillR (barX + 1.2f, barY + 1.2f, fw, barH - 2.4f);
        g.setGradientFill (juce::ColourGradient (accentCol.withAlpha (0.50f), fillR.getX(), fillR.getCentreY(),
                                                 accentCol, fillR.getRight(), fillR.getCentreY(), false));
        g.fillRoundedRectangle (fillR, 3.5f);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRoundedRectangle (fillR.getRight() - 2.4f, fillR.getY() + 1.0f, 2.0f, fillR.getHeight() - 2.0f, 1.0f);
    }
    for (int tk = 1; tk < 4; ++tk)
    {
        const float tx = barX + barW * ((float) tk * 0.25f);
        g.setColour ((pDay ? juce::Colour (0xff784c40) : juce::Colours::white).withAlpha (0.16f));
        g.drawVerticalLine (juce::roundToInt (tx), barY + 2.5f, barY + barH - 2.5f);
    }

    // 下段：役割説明
    g.setColour (pDay ? juce::Colour (0xff5c352c) : juce::Colour (0xffcbd5e1));
    g.setFont (subFont);
    g.drawFittedText (roleTxt,
                      juce::Rectangle<int> (juce::roundToInt (pod.getX() + 10.0f), juce::roundToInt (pod.getBottom() - 28.0f),
                                            juce::roundToInt (pod.getWidth() - 20.0f), 20),
                      juce::Justification::centredLeft, 1, 0.88f);
}

// スライド式トグル＆ロッカースイッチ
inline void drawIlluminatedRocker (juce::Graphics& g, juce::Rectangle<int> box, bool active,
                                   juce::Colour accentCol, juce::Colour /*unused*/, float slidePos01 = -1.0f, float pressDepthPx = 0.0f)
{
    const float pos = (slidePos01 >= 0.0f) ? juce::jlimit (0.0f, 1.0f, slidePos01) : (active ? 1.0f : 0.0f);
    const auto rf = box.toFloat().translated (0.0f, pressDepthPx);

    g.setColour (juce::Colour (0xff070a10));
    g.fillRoundedRectangle (rf, rf.getHeight() * 0.5f);
    g.setColour (active ? accentCol.withAlpha (0.85f) : juce::Colour (0xff263042));
    g.drawRoundedRectangle (rf.reduced (0.5f), rf.getHeight() * 0.5f, active ? 1.4f : 1.0f);

    if (pos > 0.02f)
    {
        g.setColour (accentCol.withAlpha (0.28f * pos));
        g.fillRoundedRectangle (rf.reduced (2.0f), (rf.getHeight() - 4.0f) * 0.5f);
    }

    const float knobD = rf.getHeight() - 6.0f;
    const float minX  = rf.getX() + 3.0f;
    const float maxX  = rf.getRight() - 3.0f - knobD;
    const float kx    = minX + pos * (maxX - minX);
    const juce::Rectangle<float> knobR (kx, rf.getY() + 3.0f, knobD, knobD);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (knobR.translated (0.0f, 1.2f));
    g.setColour (pos > 0.5f ? accentCol.brighter (0.35f) : juce::Colour (0xff8a99b0));
    g.fillEllipse (knobR);
}

// 円形プログレスリング ➔ 完了チェックマーク描画
inline void drawProgressOrCheckRing (juce::Graphics& g, juce::Point<float> c, float r, float progress01, float doneCheckAlpha01, juce::Colour col)
{
    if (doneCheckAlpha01 > 0.02f)
    {
        const float a = juce::jlimit (0.0f, 1.0f, doneCheckAlpha01);
        g.setColour (juce::Colour (0xff10b981).withAlpha (0.25f * a));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        g.setColour (juce::Colour (0xff34d399).withAlpha (a));
        g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 2.0f);

        juce::Path chk;
        chk.startNewSubPath (c.x - r * 0.45f, c.y + r * 0.02f);
        chk.lineTo          (c.x - r * 0.10f, c.y + r * 0.38f);
        chk.lineTo          (c.x + r * 0.48f, c.y - r * 0.34f);
        g.strokePath (chk, juce::PathStrokeType (2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    const float p = juce::jlimit (0.05f, 1.0f, progress01);
    g.setColour (col.withAlpha (0.22f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 2.2f);
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, r, r, 0.0f, 0.0f, p * juce::MathConstants<float>::twoPi, true);
    g.setColour (col);
    g.strokePath (arc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// リアルタイム音声入力波形 OLED カプセル ＋ 適正ゾーン／音割れシェイク警告（色弱CUD＆老眼高コントラスト対応）
inline void drawLiveVoiceWaveformCapsule (juce::Graphics& g, juce::Rectangle<int> box,
                                          const std::array<float, 24>& waveHist, float inDb, bool clipping, float shakeOffsetPx,
                                          const juce::Font& font, const juce::String& statusText,
                                          int accessMode = 0, bool english = false,
                                          int pastelMode = 0)
{
    const auto rf = box.toFloat().translated (shakeOffsetPx, 0.0f);
    const bool isCud   = (accessMode == 3);
    const bool isHiCon = (accessMode == 1);
    const bool pDay    = (pastelMode == 1 && ! isHiCon);
    const bool pNgt    = (pastelMode == 2 && ! isHiCon);
    const juce::Colour stateCol = clipping ? (isCud ? juce::Colour (0xffd55e00) : juce::Colour (0xfff43f5e))
                                : (inDb > -42.0f ? (isCud ? juce::Colour (0xff56b4e9) : (pDay ? juce::Colour (0xff118456) : juce::Colour (0xff10e89e)))
                                                 : (pDay ? juce::Colour (0xff8a5d50) : juce::Colour (0xff94a3b8)));

    if (pDay || pNgt) drawPastelRecessedDock (g, rf, pNgt, 10.0f);
    else              drawRecessedDock (g, rf, 10.0f);
    g.setColour (clipping ? stateCol : (isHiCon ? juce::Colour (0xffcbd5e1) : stateCol.withAlpha (0.62f)));
    g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, clipping ? 2.1f : (isHiCon ? 1.6f : 1.2f));

    // 左側：24本ミラーオシロスコープ波形バー
    const float waveX0 = rf.getX() + 12.0f;
    const float waveW  = 92.0f;
    const float midY   = rf.getCentreY();
    const float maxHalfH = rf.getHeight() * 0.34f;
    const float stepX  = waveW / 24.0f;
    g.setColour (stateCol.withAlpha (0.20f));
    g.drawHorizontalLine (juce::roundToInt (midY), waveX0, waveX0 + waveW);

    const bool waveActive = (inDb > -46.0f);
    for (size_t i = 0; i < 24; ++i)
    {
        const float rawAmp = waveHist[i];
        const float amp = (waveActive || rawAmp > 0.03f) ? juce::jlimit (0.04f, 1.0f, rawAmp) : 0.0f;
        const float bx  = waveX0 + (float) i * stepX;
        if (amp > 0.01f)
        {
            const float bh = amp * maxHalfH;
            g.setColour (stateCol.withAlpha (0.52f + 0.48f * amp));
            g.fillRoundedRectangle (bx, midY - bh, juce::jmax (2.0f, stepX - 1.5f), bh * 2.0f, 1.0f);
        }
        else
        {
            g.setColour (stateCol.withAlpha (0.28f));
            g.fillRoundedRectangle (bx, midY - 0.8f, juce::jmax (2.0f, stepX - 1.5f), 1.6f, 0.8f);
        }
    }

    // 右側：2段階層ステータス（上：入力レベル監視、下：実測 dB ＆ 形状付き適正判定）
    const juce::Rectangle<int> txtR (juce::roundToInt (waveX0 + waveW + 10.0f), box.getY() + 4,
                                     juce::roundToInt (rf.getRight() - (waveX0 + waveW + 14.0f)), box.getHeight() - 8);
    g.setColour (pDay ? juce::Colour (0xff6b4238) : (isHiCon ? juce::Colour (0xffffea80) : juce::Colour (0xffcbd5e1)));
    g.setFont (juce::Font (juce::FontOptions (isHiCon ? 12.8f : 12.0f, juce::Font::bold)));
    g.drawFittedText (english ? "INPUT MONITOR" : juce::String::fromUTF8 ("入力レベル監視"),
                      txtR.withHeight (16), juce::Justification::centredLeft, 1, 0.88f);

    g.setColour (clipping ? (pDay ? juce::Colour (0xffb91c1c) : juce::Colour (0xffffd166))
                          : (pDay ? juce::Colour (0xff381e18) : juce::Colours::white));
    g.setFont (font);
    g.drawFittedText (statusText, txtR.withTrimmedTop (16), juce::Justification::centredLeft, 1, 0.85f);
}

// 高視認トースト通知ピル
inline void drawToastNotification (juce::Graphics& g, int canvasW, const juce::String& message,
                                   float visibility01, juce::Colour accentCol, const juce::Font& font)
{
    if (visibility01 <= 0.01f || message.isEmpty())
        return;

    const float v = juce::jlimit (0.0f, 1.0f, visibility01);
    const float ease = 1.0f - std::pow (1.0f - v, 3.0f);
    const int pillW = juce::jlimit (300, juce::jmin (820, canvasW - 420), juce::GlyphArrangement::getStringWidthInt (font, message) + 56);
    const int pillH = 32;
    const float px  = 42.0f + ((float) (juce::jmin (1196, canvasW - 80) - pillW)) * 0.5f;
    // 上部ボタン群・MIXバー・4つのEQノードすべてと干渉しない音響ステージ下部中央へスマート表示
    const float py  = 352.0f - ease * 16.0f;

    const juce::Rectangle<float> r (px, py, (float) pillW, (float) pillH);
    g.setColour (juce::Colours::black.withAlpha (0.70f * v));
    g.fillRoundedRectangle (r.translated (0.0f, 4.0f), 20.0f);
    g.setColour (juce::Colour (0xff121926).withAlpha (0.97f * v));
    g.fillRoundedRectangle (r, 20.0f);
    g.setColour (accentCol.withAlpha (0.95f * v));
    g.drawRoundedRectangle (r.reduced (0.7f), 20.0f, 1.6f);

    const juce::Point<float> cc (r.getX() + 22.0f, r.getCentreY());
    g.setColour (accentCol.withAlpha (0.24f * v));
    g.fillEllipse (cc.x - 10.0f, cc.y - 10.0f, 20.0f, 20.0f);
    juce::Path chk;
    chk.startNewSubPath (cc.x - 4.5f, cc.y + 0.3f);
    chk.lineTo          (cc.x - 1.0f, cc.y + 4.0f);
    chk.lineTo          (cc.x + 5.0f, cc.y - 3.6f);
    g.setColour (accentCol.brighter (0.25f).withAlpha (v));
    g.strokePath (chk, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (juce::Colours::white.withAlpha (v));
    g.setFont (font);
    g.drawFittedText (message,
                      juce::Rectangle<int> (juce::roundToInt (r.getX() + 38.0f), juce::roundToInt (r.getY()),
                                            pillW - 52, pillH),
                      juce::Justification::centredLeft, 1, 0.90f);
}

// タップ／クリック箇所から広がるクリーン波紋リップル
inline void drawPressRipple (juce::Graphics& g, juce::Point<float> center, float progress01, juce::Colour col)
{
    if (progress01 <= 0.0f || progress01 >= 1.0f)
        return;
    const float rad   = 8.0f + progress01 * 46.0f;
    const float alpha = (1.0f - progress01) * (1.0f - progress01) * 0.55f;
    g.setColour (col.withAlpha (alpha));
    g.drawEllipse (center.x - rad, center.y - rad, rad * 2.0f, rad * 2.0f, 2.0f);
}

// 四季パノラマ画面用の彫刻ダイヤル描画（0=春桜花弁 / 1=夏蒼海ブレード / 2=秋紅葉漆器 / 3=冬氷晶フルート）
inline void drawSeasonSculptedDial (juce::Graphics& g, int seasonIdx, juce::Point<float> c, float r, float norm01, bool isPrimary)
{
    const float a0 = -juce::MathConstants<float>::pi * 0.75f;
    const float a1 =  juce::MathConstants<float>::pi * 0.75f;
    const float ang = a0 + juce::jlimit (0.0f, 1.0f, norm01) * (a1 - a0);

    juce::Colour ringCol, bodyHi, bodyLo, rimCol;
    if (seasonIdx == 0)
    {
        ringCol = isPrimary ? juce::Colour (0xffe86f88) : juce::Colour (0xff6db878);
        bodyHi  = isPrimary ? juce::Colour (0xfff79eb0) : juce::Colour (0xff9ed99c);
        bodyLo  = isPrimary ? juce::Colour (0xffc9536d) : juce::Colour (0xff549c60);
        rimCol  = juce::Colour (0xfff5d5c8);
    }
    else if (seasonIdx == 1)
    {
        ringCol = isPrimary ? juce::Colour (0xff1a75ff) : juce::Colour (0xff00b4d8);
        bodyHi  = isPrimary ? juce::Colour (0xff5ca4ff) : juce::Colour (0xff56cfe1);
        bodyLo  = isPrimary ? juce::Colour (0xff0d3b8c) : juce::Colour (0xff095266);
        rimCol  = juce::Colour (0xffcfe8f5);
    }
    else if (seasonIdx == 2)
    {
        ringCol = isPrimary ? juce::Colour (0xffe84a27) : juce::Colour (0xfff2a93b);
        bodyHi  = isPrimary ? juce::Colour (0xffe05336) : juce::Colour (0xfff5b84c);
        bodyLo  = isPrimary ? juce::Colour (0xff6e180b) : juce::Colour (0xff78440e);
        rimCol  = juce::Colour (0xffe6b873);
    }
    else
    {
        ringCol = isPrimary ? juce::Colour (0xff38d9f5) : juce::Colour (0xff7cc6fe);
        bodyHi  = isPrimary ? juce::Colour (0xff8cf0ff) : juce::Colour (0xffd8e6f5);
        bodyLo  = isPrimary ? juce::Colour (0xff157a94) : juce::Colour (0xff6b8299);
        rimCol  = juce::Colour (0xffe8f2fc);
    }

    g.setColour (juce::Colours::black.withAlpha (0.34f));
    g.fillEllipse (c.x - r, c.y - r + 5.0f, r * 2.0f, r * 2.0f);

    drawNeonArc (g, c, r * 1.08f, a0, ang, ringCol.darker (0.15f), ringCol.brighter (0.25f), 4.5f, 0.25f);

    g.setGradientFill (juce::ColourGradient (rimCol, c.x - r, c.y - r, rimCol.darker (0.45f), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r * 0.96f, c.y - r * 0.96f, r * 1.92f, r * 1.92f);

    const float capR = r * 0.85f;
    g.setGradientFill (juce::ColourGradient (bodyHi, c.x - capR * 0.6f, c.y - capR * 0.7f,
                                             bodyLo, c.x + capR * 0.7f, c.y + capR * 0.7f, false));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);

    if (seasonIdx == 0 && isPrimary)
    {
        for (int p = 0; p < 8; ++p)
        {
            const float pa = ang * 0.4f + (float) p * juce::MathConstants<float>::twoPi / 8.0f;
            juce::Path petal;
            petal.startNewSubPath (c.x, c.y);
            petal.quadraticTo (c.x + std::sin (pa - 0.28f) * capR * 0.88f, c.y - std::cos (pa - 0.28f) * capR * 0.88f,
                               c.x + std::sin (pa) * capR * 0.96f,         c.y - std::cos (pa) * capR * 0.96f);
            petal.quadraticTo (c.x + std::sin (pa + 0.28f) * capR * 0.88f, c.y - std::cos (pa + 0.28f) * capR * 0.88f,
                               c.x, c.y);
            g.setColour ((p % 2 == 0) ? juce::Colours::white.withAlpha (0.20f) : juce::Colours::black.withAlpha (0.08f));
            g.fillPath (petal);
        }
    }

    const float x0 = c.x + std::sin (ang) * (capR * 0.30f), y0 = c.y - std::cos (ang) * (capR * 0.30f);
    const float x1 = c.x + std::sin (ang) * (capR * 0.90f), y1 = c.y - std::cos (ang) * (capR * 0.90f);
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.drawLine (x0, y0, x1, y1, isPrimary ? 3.2f : 2.5f);
}

} // namespace vg_vivid
