#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <array>

namespace vg_vivid
{

// ベクター図形で PlayStation / Switch 共通の象徴記号（△ ○ × □ ◇）を描画するヘルパー（絵文字依存ゼロ）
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

// ソリッド・マットアノダイズド・モジュールベイ描画（ぼやっとしたAIガラス光彩を排除し、1px精密境界で引き締める）
inline void drawObsidianBay (juce::Graphics& g, juce::Rectangle<float> r, float rad = 14.0f)
{
    g.setColour (juce::Colours::black.withAlpha (0.50f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.0f), rad);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff161a23), r.getX(), r.getY(),
                                             juce::Colour (0xff0e1118), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);

    // 1px 構造ボーダー（上縁のみ控えめなハイライト）
    g.setColour (juce::Colour (0xff283040));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f), r.getX() + rad, r.getRight() - rad);
}

// 精密ソリッド・インジケータアーク描画（過剰なネオンハローを控え、輪郭の鋭いスタジオ計器光にする）
inline void drawNeonArc (juce::Graphics& g, juce::Point<float> c, float radius, float aStart, float aEnd,
                         juce::Colour colStart, juce::Colour colEnd, float coreThickness = 5.0f, float glowAlpha = 0.25f)
{
    if (std::abs (aEnd - aStart) < 0.005f)
        return;

    juce::Path arc;
    arc.addCentredArc (c.x, c.y, radius, radius, 0.0f, aStart, aEnd, true);

    const juce::Colour midCol = colStart.interpolatedWith (colEnd, 0.5f);
    if (glowAlpha > 0.02f)
    {
        g.setColour (midCol.withAlpha (glowAlpha * 0.28f));
        g.strokePath (arc, juce::PathStrokeType (coreThickness * 2.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float x0 = c.x + std::sin (aStart) * radius, y0 = c.y - std::cos (aStart) * radius;
    const float x1 = c.x + std::sin (aEnd)   * radius, y1 = c.y - std::cos (aEnd)   * radius;
    g.setGradientFill (juce::ColourGradient (colStart, x0, y0, colEnd, x1, y1, false));
    g.strokePath (arc, juce::PathStrokeType (coreThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setGradientFill (juce::ColourGradient (colStart.interpolatedWith (juce::Colours::white, 0.38f), x0, y0,
                                             colEnd.interpolatedWith   (juce::Colours::white, 0.38f), x1, y1, false));
    g.strokePath (arc, juce::PathStrokeType (coreThickness * 0.34f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// 1. 『クリーン（△）』— 大型8角形削り出しチタンダイヤル（ソリッドマット＋エメラルド精密リング）
inline void drawOctagonCleanKnob (juce::Graphics& g, juce::Point<float> c, float r, float norm01)
{
    const float a0 = -juce::MathConstants<float>::pi * 0.76f;
    const float a1 =  juce::MathConstants<float>::pi * 0.76f;
    const float ang = a0 + juce::jlimit (0.0f, 1.0f, norm01) * (a1 - a0);
    const juce::Colour emStart (0xff10b981), emEnd (0xff34d399);

    juce::Path bgArc;
    bgArc.addCentredArc (c.x, c.y, r * 1.13f, r * 1.13f, 0.0f, a0, a1, true);
    g.setColour (juce::Colour (0xff07090d));
    g.strokePath (bgArc, juce::PathStrokeType (8.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (0xff1f2937));
    g.strokePath (bgArc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    drawNeonArc (g, c, r * 1.13f, a0, ang, emStart, emEnd, 5.2f, 0.24f);

    auto makeOct = [&] (float rad, float rot, juce::Point<float> off = {})
    {
        juce::Path p;
        for (int i = 0; i < 8; ++i)
        {
            const float a = rot + (float) i * juce::MathConstants<float>::twoPi / 8.0f + juce::MathConstants<float>::pi / 8.0f;
            const float px = c.x + off.x + std::sin (a) * rad;
            const float py = c.y + off.y - std::cos (a) * rad;
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        p.closeSubPath();
        return p;
    };

    g.setColour (juce::Colours::black.withAlpha (0.68f));
    g.fillPath (makeOct (r * 0.96f, ang * 0.35f, { 0.0f, 6.0f }));

    const float rot = ang * 0.35f;
    const float rOuter = r * 0.95f, rInner = r * 0.78f;
    for (int i = 0; i < 8; ++i)
    {
        const float fa0 = rot + (float) i * juce::MathConstants<float>::twoPi / 8.0f + juce::MathConstants<float>::pi / 8.0f;
        const float fa1 = fa0 + juce::MathConstants<float>::twoPi / 8.0f;
        const float midA = 0.5f * (fa0 + fa1);
        const float light = 0.5f + 0.5f * std::cos (midA + 0.68f);
        juce::Path facet;
        facet.startNewSubPath (c.x + std::sin (fa0) * rInner, c.y - std::cos (fa0) * rInner);
        facet.lineTo          (c.x + std::sin (fa0) * rOuter, c.y - std::cos (fa0) * rOuter);
        facet.lineTo          (c.x + std::sin (fa1) * rOuter, c.y - std::cos (fa1) * rOuter);
        facet.lineTo          (c.x + std::sin (fa1) * rInner, c.y - std::cos (fa1) * rInner);
        facet.closeSubPath();
        g.setColour (juce::Colour (0xff151922).interpolatedWith (juce::Colour (0xff525d70), light * light));
        g.fillPath (facet);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.strokePath (facet, juce::PathStrokeType (0.9f));
    }

    juce::Path topOct = makeOct (rInner, rot);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (topOct);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff323947), c.x - rInner * 0.6f, c.y - rInner * 0.6f,
                                                 juce::Colour (0xff191d26), c.x + rInner * 0.6f, c.y + rInner * 0.6f, false));
        g.fillAll();
    }
    g.setColour (juce::Colours::white.withAlpha (0.20f));
    g.strokePath (topOct, juce::PathStrokeType (1.1f));

    drawSymbolGlyph (g, 0, c, r * 0.16f, emEnd.withAlpha (0.90f), 2.1f);
    const float p0x = c.x + std::sin (ang) * (rInner * 0.52f), p0y = c.y - std::cos (ang) * (rInner * 0.52f);
    const float p1x = c.x + std::sin (ang) * (rOuter * 0.92f), p1y = c.y - std::cos (ang) * (rOuter * 0.92f);
    g.setColour (juce::Colour (0xffe8fff6));
    g.drawLine (p0x, p0y, p1x, p1y, 2.6f);
}

// 2. 『声の抜け（×）』— 斜め削り出しブレード・ポインターノブ
inline void drawBladePresenceKnob (juce::Graphics& g, juce::Point<float> c, float r, float norm01)
{
    const float a0 = -juce::MathConstants<float>::pi * 0.75f;
    const float a1 =  juce::MathConstants<float>::pi * 0.75f;
    const float ang = a0 + juce::jlimit (0.0f, 1.0f, norm01) * (a1 - a0);
    const juce::Colour cyStart (0xff0ea5e9), cyEnd (0xff38bdf8);

    juce::Path trk;
    trk.addCentredArc (c.x, c.y, r * 1.06f, r * 1.06f, 0.0f, a0, a1, true);
    g.setColour (juce::Colour (0xff070a10));
    g.strokePath (trk, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (0xff1f2937));
    g.strokePath (trk, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    drawNeonArc (g, c, r * 1.06f, a0, ang, cyStart, cyEnd, 4.8f, 0.24f);

    const float dishR = r * 0.88f;
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.fillEllipse (c.x - dishR, c.y - dishR + 5.0f, dishR * 2.0f, dishR * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff232a38), c.x - dishR * 0.6f, c.y - dishR * 0.6f,
                                             juce::Colour (0xff0e1219), c.x + dishR * 0.6f, c.y + dishR * 0.6f, false));
    g.fillEllipse (c.x - dishR, c.y - dishR, dishR * 2.0f, dishR * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawEllipse (c.x - dishR + 1.0f, c.y - dishR + 1.0f, (dishR - 1.0f) * 2.0f, (dishR - 1.0f) * 2.0f, 1.0f);

    const float ux = std::sin (ang), uy = -std::cos (ang);
    const float nx = -uy,            ny = ux;
    const float tipDist  = r * 1.10f;
    const float tailDist = r * 0.90f;
    const float halfW    = r * 0.21f;

    {
        juce::Path sh;
        sh.startNewSubPath (c.x + ux * tipDist,  c.y + uy * tipDist  + 5.0f);
        sh.lineTo          (c.x + nx * halfW,    c.y + ny * halfW    + 5.0f);
        sh.lineTo          (c.x - ux * tailDist + nx * halfW * 0.55f, c.y - uy * tailDist + ny * halfW * 0.55f + 5.0f);
        sh.lineTo          (c.x - ux * tailDist - nx * halfW * 0.55f, c.y - uy * tailDist - ny * halfW * 0.55f + 5.0f);
        sh.lineTo          (c.x - nx * halfW,    c.y - ny * halfW    + 5.0f);
        sh.closeSubPath();
        g.setColour (juce::Colours::black.withAlpha (0.60f));
        g.fillPath (sh);
    }

    juce::Path leftBevel, rightBevel;
    leftBevel.startNewSubPath (c.x + ux * tipDist,  c.y + uy * tipDist);
    leftBevel.lineTo          (c.x - ux * tailDist, c.y - uy * tailDist);
    leftBevel.lineTo          (c.x - ux * tailDist - nx * halfW * 0.62f, c.y - uy * tailDist - ny * halfW * 0.62f);
    leftBevel.lineTo          (c.x - nx * halfW,    c.y - ny * halfW);
    leftBevel.closeSubPath();

    rightBevel.startNewSubPath (c.x + ux * tipDist,  c.y + uy * tipDist);
    rightBevel.lineTo          (c.x + nx * halfW,    c.y + ny * halfW);
    rightBevel.lineTo          (c.x - ux * tailDist + nx * halfW * 0.62f, c.y - uy * tailDist + ny * halfW * 0.62f);
    rightBevel.lineTo          (c.x - ux * tailDist, c.y - uy * tailDist);
    rightBevel.closeSubPath();

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff78879e), c.x - nx * halfW, c.y - ny * halfW,
                                             juce::Colour (0xff2b3342), c.x, c.y, false));
    g.fillPath (leftBevel);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d2330), c.x, c.y,
                                             juce::Colour (0xff0e1219), c.x + nx * halfW, c.y + ny * halfW, false));
    g.fillPath (rightBevel);

    g.setColour (juce::Colours::white.withAlpha (0.40f));
    g.drawLine (c.x - ux * tailDist * 0.90f, c.y - uy * tailDist * 0.90f,
                c.x + ux * tipDist  * 0.95f, c.y + uy * tipDist  * 0.95f, 1.3f);

    const float slit0x = c.x + ux * (r * 0.36f), slit0y = c.y + uy * (r * 0.36f);
    const float slit1x = c.x + ux * (r * 1.00f), slit1y = c.y + uy * (r * 1.00f);
    g.setColour (cyEnd);
    g.drawLine (slit0x, slit0y, slit1x, slit1y, 2.8f);
}

// 3. 『クール ◀▶ あたたかい（○）』— 寒暖2色ソリッドトラック＆削り出し金属フェーダー
inline void drawCoolWarmBiColorSlider (juce::Graphics& g, juce::Rectangle<float> slotRect, float norm01)
{
    const float pos = juce::jlimit (0.0f, 1.0f, norm01);
    const float rad = slotRect.getHeight() * 0.5f;
    const juce::Colour coolCol (0xff0ea5e9), warmCol (0xfff97316);

    g.setColour (juce::Colour (0xff07090e));
    g.fillRoundedRectangle (slotRect, rad);
    g.setColour (juce::Colour (0xff283040));
    g.drawRoundedRectangle (slotRect.reduced (0.5f), rad, 1.0f);

    auto tube = slotRect.reduced (6.0f, 8.0f);
    const float tRad = tube.getHeight() * 0.5f;
    {
        juce::Path clip;
        clip.addRoundedRectangle (tube, tRad);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (clip);

        juce::ColourGradient biGrad (coolCol, tube.getX(), tube.getCentreY(),
                                     warmCol, tube.getRight(), tube.getCentreY(), false);
        biGrad.addColour (0.46, juce::Colour (0xff1e293b));
        biGrad.addColour (0.54, juce::Colour (0xff291d18));
        g.setGradientFill (biGrad);
        g.fillRect (tube);

        auto centerSlot = tube.reduced (14.0f, tube.getHeight() * 0.30f);
        g.setColour (juce::Colour (0xff0d1017));
        g.fillRoundedRectangle (centerSlot, centerSlot.getHeight() * 0.5f);
    }

    const float thumbW = 42.0f, thumbH = slotRect.getHeight() + 6.0f;
    const float minX = slotRect.getX() + 16.0f + thumbW * 0.5f;
    const float maxX = slotRect.getRight() - 16.0f - thumbW * 0.5f;
    const float tx = minX + pos * (maxX - minX);
    const juce::Rectangle<float> thumb (tx - thumbW * 0.5f, slotRect.getCentreY() - thumbH * 0.5f, thumbW, thumbH);

    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.fillRoundedRectangle (thumb.translated (0.0f, 3.5f), 8.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb8c2d1), thumb.getX(), thumb.getY(),
                                             juce::Colour (0xff4b5565), thumb.getX(), thumb.getBottom(), false));
    g.fillRoundedRectangle (thumb, 7.5f);

    g.setColour ( pos < 0.48f ? coolCol : (pos > 0.52f ? warmCol : juce::Colours::white.withAlpha (0.75f)) );
    g.fillRoundedRectangle (thumb.getCentreX() - 2.0f, thumb.getY() + 6.0f, 4.0f, thumb.getHeight() - 12.0f, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawRoundedRectangle (thumb.reduced (0.5f), 7.5f, 1.0f);
}

// 4. 『ひろがり（◇）』— 脱AI紫青ネオン：精密スタジオ音響同心リング（アイスシアン＆柿色アンバー指針）
inline void drawPlanetarySpaceRings (juce::Graphics& g, juce::Point<float> c, float r, float norm01)
{
    const float v = juce::jlimit (0.0f, 1.0f, norm01);
    const juce::Colour outerC (0xff38bdf8), midC (0xff60a5fa), warmAcc (0xfff97316);

    const float radii[3]  = { r * 1.06f, r * 0.82f, r * 0.59f };
    const float widths[3] = { 4.8f, 4.0f, 3.4f };
    const float a0 = -juce::MathConstants<float>::pi * 0.76f;
    const float aFull = juce::MathConstants<float>::pi * 1.52f;

    for (int i = 0; i < 3; ++i)
    {
        const float ri = radii[i];
        // 精密目盛りベース円
        g.setColour (juce::Colour (0xff07090e));
        g.drawEllipse (c.x - ri, c.y - ri, ri * 2.0f, ri * 2.0f, widths[i] + 4.0f);
        g.setColour (juce::Colour (0xff222a38));
        g.drawEllipse (c.x - ri, c.y - ri, ri * 2.0f, ri * 2.0f, 1.4f);

        // 残響量に応じて外輪まで段階的に満ちるアコースティック・アーク
        const float ringScale = juce::jlimit (0.0f, 1.0f, v * (1.12f - (float) i * 0.12f));
        const juce::Colour cA = (i == 0) ? outerC : (i == 1 ? midC : warmAcc);
        const juce::Colour cB = (i == 0) ? warmAcc : outerC;
        drawNeonArc (g, c, ri, a0, a0 + ringScale * aFull, cA, cB, widths[i], 0.20f);
    }

    // 12個の精密スタジオ目盛りドット
    for (int t = 0; t <= 10; ++t)
    {
        const float ta = a0 + ((float) t / 10.0f) * aFull;
        const float tx = c.x + std::sin (ta) * (r * 1.17f);
        const float ty = c.y - std::cos (ta) * (r * 1.17f);
        const bool lit = ((float) t / 10.0f) <= v + 0.01f;
        g.setColour (lit ? outerC : juce::Colour (0xff334155));
        g.fillEllipse (tx - 1.8f, ty - 1.8f, 3.6f, 3.6f);
    }

    const float coreR = r * 0.42f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff222836), c.x - coreR * 0.5f, c.y - coreR * 0.5f,
                                             juce::Colour (0xff0c0f16), c.x + coreR * 0.7f, c.y + coreR * 0.7f, false));
    g.fillEllipse (c.x - coreR, c.y - coreR, coreR * 2.0f, coreR * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawEllipse (c.x - coreR, c.y - coreR, coreR * 2.0f, coreR * 2.0f, 1.1f);

    drawSymbolGlyph (g, 4, c, coreR * 0.34f, outerC.withAlpha (0.92f), 2.1f);
}

// 5. 『声の大きさ』— dB目盛り付き22段ウェッジメーター ＋ 3Dダイヤローレット縦ホイール
inline void drawVolumeWedgeAndWheel (juce::Graphics& g, juce::Rectangle<float> wedgeArea, juce::Rectangle<float> wheelSlot,
                                     float volNorm01, float liveLevel01)
{
    const float botW = wedgeArea.getWidth() * 0.36f;
    const float topW = wedgeArea.getWidth() * 0.94f;
    const float cx   = wedgeArea.getCentreX() + 10.0f;

    juce::Path bezel;
    bezel.startNewSubPath (cx - topW * 0.54f, wedgeArea.getY() - 6.0f);
    bezel.lineTo          (cx + topW * 0.54f, wedgeArea.getY() - 6.0f);
    bezel.lineTo          (cx + botW * 0.62f, wedgeArea.getBottom() + 6.0f);
    bezel.lineTo          (cx - botW * 0.62f, wedgeArea.getBottom() + 6.0f);
    bezel.closeSubPath();
    g.setColour (juce::Colour (0xff07090e));
    g.fillPath (bezel);
    g.setColour (juce::Colour (0xff262f3f));
    g.strokePath (bezel, juce::PathStrokeType (1.0f));

    // 左端の意味ある dB 目盛り（Point ⑨：単位と基準値がひと目でわかる設計）
    struct DbTick { float norm; const char* lbl; };
    static constexpr DbTick kTicks[4] = {
        { 0.92f, " 0" },
        { 0.72f, "-6" },
        { 0.48f, "-12" },
        { 0.22f, "-24" }
    };
    g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    for (const auto& tk : kTicks)
    {
        const float ty = wedgeArea.getBottom() - tk.norm * wedgeArea.getHeight();
        g.setColour (juce::Colour (0xff64748b));
        g.drawText (tk.lbl, juce::Rectangle<int> (juce::roundToInt (wedgeArea.getX() - 18.0f), juce::roundToInt (ty - 7.0f), 26, 14),
                    juce::Justification::centredRight, false);
    }

    constexpr int kSegs = 22;
    const float segStep = wedgeArea.getHeight() / (float) kSegs;
    const float segH    = segStep * 0.68f;

    for (int s = 0; s < kSegs; ++s)
    {
        const float t = (float) s / (float) (kSegs - 1);
        const float wSeg = botW + t * (topW - botW);
        const float sy   = wedgeArea.getBottom() - (float) (s + 1) * segStep + (segStep - segH) * 0.5f;
        const bool lit   = (t <= volNorm01 + 0.02f);
        const bool hot   = (t <= liveLevel01 + 0.02f);

        // 意味のある3段階カラー（緑=適正〜-12dB、シアン=標準基準、柿アンバー=ピーク付近）
        const juce::Colour segCol = (t < 0.55f)
            ? juce::Colour (0xff10b981)
            : (t < 0.82f ? juce::Colour (0xff38bdf8) : juce::Colour (0xfff97316));

        const float halfGap = 1.8f;
        const float colW    = (wSeg - halfGap * 2.0f) * 0.5f;
        const juce::Rectangle<float> leftBar  (cx - halfGap - colW, sy, colW, segH);
        const juce::Rectangle<float> rightBar (cx + halfGap,        sy, colW, segH);

        if (lit)
        {
            g.setColour (hot ? segCol.brighter (0.30f) : segCol.withAlpha (0.88f));
            g.fillRoundedRectangle (leftBar,  2.0f);
            g.fillRoundedRectangle (rightBar, 2.0f);
        }
        else
        {
            g.setColour (juce::Colour (0xff1c2331));
            g.fillRoundedRectangle (leftBar,  2.0f);
            g.fillRoundedRectangle (rightBar, 2.0f);
        }
    }

    // 右: 3D ダイヤローレット縦サムホイール
    g.setColour (juce::Colour (0xff06080c));
    g.fillRoundedRectangle (wheelSlot, 10.0f);
    g.setColour (juce::Colour (0xff283040));
    g.drawRoundedRectangle (wheelSlot, 10.0f, 1.0f);

    auto wheel = wheelSlot.reduced (7.0f, 22.0f);
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRoundedRectangle (wheel.expanded (1.5f, 3.5f), 11.0f);

    juce::ColourGradient cyl (juce::Colour (0xff141820), wheel.getCentreX(), wheel.getY(),
                              juce::Colour (0xff10131a), wheel.getCentreX(), wheel.getBottom(), false);
    cyl.addColour (0.22, juce::Colour (0xff525c6e));
    cyl.addColour (0.45, juce::Colour (0xffc2cbd9));
    cyl.addColour (0.54, juce::Colour (0xffdce4f0));
    cyl.addColour (0.68, juce::Colour (0xff646f82));
    g.setGradientFill (cyl);
    g.fillRoundedRectangle (wheel, 10.0f);

    {
        juce::Path wClip;
        wClip.addRoundedRectangle (wheel.reduced (1.5f), 9.0f);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (wClip);

        const float phase = std::fmod (volNorm01 * 48.0f, 1.0f);
        const int numRidges = 26;
        for (int rIdx = -2; rIdx <= numRidges + 2; ++rIdx)
        {
            const float nt = ((float) rIdx - phase) / (float) numRidges;
            const float ang = (nt - 0.5f) * juce::MathConstants<float>::pi * 0.92f;
            if (std::abs (ang) >= juce::MathConstants<float>::halfPi)
                continue;
            const float yPos = wheel.getCentreY() + std::sin (ang) * (wheel.getHeight() * 0.5f);
            const float vis  = std::cos (ang);
            g.setColour (juce::Colours::black.withAlpha (0.48f));
            g.drawLine (wheel.getX() + 3.0f, yPos - 3.2f * vis, wheel.getRight() - 3.0f, yPos + 3.2f * vis, 1.2f);
            g.drawLine (wheel.getX() + 3.0f, yPos + 3.2f * vis, wheel.getRight() - 3.0f, yPos - 3.2f * vis, 1.2f);
            g.setColour (juce::Colours::white.withAlpha (0.22f * vis));
            g.drawHorizontalLine (juce::roundToInt (yPos), wheel.getX() + 4.0f, wheel.getRight() - 4.0f);
        }
    }
    g.setColour (juce::Colours::white.withAlpha (0.28f));
    g.drawRoundedRectangle (wheel.reduced (0.5f), 10.0f, 1.0f);
}

// マイクロインタラクション 02：つまみが滑るスライド式トグル＆ロッカースイッチ（anim01 = 0.0..1.0 イージング位置）
inline void drawIlluminatedRocker (juce::Graphics& g, juce::Rectangle<int> box, bool active,
                                   juce::Colour accentCol, juce::Colour /*unused*/, float slidePos01 = -1.0f, float pressDepthPx = 0.0f)
{
    const float pos = (slidePos01 >= 0.0f) ? juce::jlimit (0.0f, 1.0f, slidePos01) : (active ? 1.0f : 0.0f);
    const auto rf = box.toFloat().translated (0.0f, pressDepthPx);

    g.setColour (juce::Colour (0xff080a0f));
    g.fillRoundedRectangle (rf, rf.getHeight() * 0.5f);
    g.setColour (active ? accentCol.withAlpha (0.85f) : juce::Colour (0xff2b3445));
    g.drawRoundedRectangle (rf.reduced (0.5f), rf.getHeight() * 0.5f, active ? 1.5f : 1.0f);

    // トラック背景充填
    if (pos > 0.02f)
    {
        g.setColour (accentCol.withAlpha (0.28f * pos));
        g.fillRoundedRectangle (rf.reduced (2.0f), (rf.getHeight() - 4.0f) * 0.5f);
    }

    // 左右へ滑る丸つまみ（トグルスイッチ・アニメーション）
    const float knobD = rf.getHeight() - 6.0f;
    const float minX  = rf.getX() + 3.5f;
    const float maxX  = rf.getRight() - 3.5f - knobD;
    const float kx    = minX + pos * (maxX - minX);
    const juce::Rectangle<float> knobR (kx, rf.getY() + 3.0f, knobD, knobD);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (knobR.translated (0.0f, 1.5f));
    g.setColour (pos > 0.5f ? accentCol.brighter (0.35f) : juce::Colour (0xff94a3b8));
    g.fillEllipse (knobR);
}

// マイクロインタラクション 04 & 11：円形プログレスリング ➔ 完了チェックマーク描画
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

// マイクロインタラクション 29 & 12：リアルタイム音声入力波形カプセル ＋ 適正ゾーン／無音・音割れシェイク警告
inline void drawLiveVoiceWaveformCapsule (juce::Graphics& g, juce::Rectangle<int> box,
                                          const std::array<float, 24>& waveHist, float inDb, bool clipping, float shakeOffsetPx,
                                          const juce::Font& font, const juce::String& statusText)
{
    const auto rf = box.toFloat().translated (shakeOffsetPx, 0.0f);
    const juce::Colour stateCol = clipping ? juce::Colour (0xfff43f5e)
                                : (inDb > -42.0f ? juce::Colour (0xff10b981) : juce::Colour (0xff64748b));

    g.setColour (juce::Colour (0xff0c1018));
    g.fillRoundedRectangle (rf, 9.0f);
    g.setColour (clipping ? stateCol : stateCol.withAlpha (0.55f));
    g.drawRoundedRectangle (rf.reduced (0.5f), 9.0f, clipping ? 1.8f : 1.1f);

    // 左半分：24本リアルタイム音声入力ミニ波形バー
    const float waveX0 = rf.getX() + 10.0f;
    const float waveW  = 86.0f;
    const float midY   = rf.getCentreY();
    const float maxHalfH = rf.getHeight() * 0.36f;
    const float stepX  = waveW / 24.0f;
    for (size_t i = 0; i < 24; ++i)
    {
        const float amp = juce::jlimit (0.08f, 1.0f, waveHist[i]);
        const float bh  = amp * maxHalfH;
        const float bx  = waveX0 + (float) i * stepX;
        g.setColour (stateCol.withAlpha (0.45f + 0.55f * amp));
        g.fillRoundedRectangle (bx, midY - bh, juce::jmax (1.8f, stepX - 1.4f), bh * 2.0f, 1.0f);
    }

    // 右半分：具体的な入力 dB 数値 ＆ 適正ステータス
    g.setColour (clipping ? juce::Colour (0xffffb4c0) : juce::Colour (0xffe2e8f0));
    g.setFont (font);
    g.drawFittedText (statusText,
                      juce::Rectangle<int> (juce::roundToInt (waveX0 + waveW + 6.0f), box.getY(),
                                            juce::roundToInt (rf.getRight() - (waveX0 + waveW + 12.0f)), box.getHeight()),
                      juce::Justification::centredLeft, 1, 0.85f);
}

// マイクロインタラクション 09：画面上部からスッと降りて知らせる高視認トースト通知ピル
inline void drawToastNotification (juce::Graphics& g, int canvasW, const juce::String& message,
                                   float visibility01, juce::Colour accentCol, const juce::Font& font)
{
    if (visibility01 <= 0.01f || message.isEmpty())
        return;

    const float v = juce::jlimit (0.0f, 1.0f, visibility01);
    const float ease = 1.0f - std::pow (1.0f - v, 3.0f);
    const int pillW = juce::jlimit (320, canvasW - 120, font.getStringWidth (message) + 64);
    const int pillH = 40;
    const float px  = (float) (canvasW - pillW) * 0.5f;
    const float py  = -26.0f + ease * 42.0f; // 上端から y=16px へスッとスライドイン

    const juce::Rectangle<float> r (px, py, (float) pillW, (float) pillH);
    g.setColour (juce::Colours::black.withAlpha (0.65f * v));
    g.fillRoundedRectangle (r.translated (0.0f, 4.0f), 20.0f);
    g.setColour (juce::Colour (0xff161e2e).withAlpha (0.97f * v));
    g.fillRoundedRectangle (r, 20.0f);
    g.setColour (accentCol.withAlpha (0.95f * v));
    g.drawRoundedRectangle (r.reduced (0.7f), 20.0f, 1.6f);

    // 左チェックアイコン丸バッジ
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

// マイクロインタラクション 10：タップ／クリック箇所から広がるクリーン波紋リップル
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
