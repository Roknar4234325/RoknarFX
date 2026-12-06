#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "MixerLookAndFeel.h"

class NeonLogoComponent : public juce::Component
{
public:
    NeonLogoComponent()
    {
        setInterceptsMouseClicks(false, false);
    }

    void paint(juce::Graphics& g) override
    {
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int targetW = juce::roundToInt(getWidth() * scale);
        const int targetH = juce::roundToInt(getHeight() * scale);

        if (targetW <= 0 || targetH <= 0)
            return;

        if (!cachedImage.isValid() || cachedW != targetW || cachedH != targetH)
            rebuildCache(targetW, targetH, scale);

        g.drawImage(cachedImage, getLocalBounds().toFloat(),
                    juce::RectanglePlacement::stretchToFit);
    }

    void resized() override
    {
        cachedImage = {};
    }

private:
    void rebuildCache(int targetW, int targetH, float scale)
    {
        cachedW = targetW;
        cachedH = targetH;
        cachedImage = juce::Image(juce::Image::ARGB, targetW, targetH, true);

        juce::Graphics g(cachedImage);
        g.addTransform(juce::AffineTransform::scale(scale));

        const float w = static_cast<float>(getWidth());
        const float h = static_cast<float>(getHeight());

        // --- 1. Neon Emblem Badge (left) ---
        const float badgeSize = juce::jmin(30.0f, h - 6.0f);
        const float badgeX = 4.0f;
        const float badgeY = (h - badgeSize) * 0.5f;
        const juce::Rectangle<float> badgeRect(badgeX, badgeY, badgeSize, badgeSize);

        juce::Path badgePath;
        badgePath.addRoundedRectangle(badgeRect, 7.0f);

        // Outer neon glow for badge
        juce::DropShadow badgeOuterGlow(MixerLookAndFeel::accentRed.withAlpha(0.75f), 12, { 0, 0 });
        badgeOuterGlow.drawForPath(g, badgePath);

        // Dark obsidian interior
        juce::ColourGradient badgeBg(juce::Colour(0xff14121a), badgeRect.getTopLeft(),
                                     juce::Colour(0xff09090b), badgeRect.getBottomRight(), false);
        g.setGradientFill(badgeBg);
        g.fillPath(badgePath);

        // Neon rim
        g.setColour(MixerLookAndFeel::accentRed.withAlpha(0.95f));
        g.strokePath(badgePath, juce::PathStrokeType(1.6f));
        g.setColour(MixerLookAndFeel::accentGlow.withAlpha(0.65f));
        g.strokePath(badgePath, juce::PathStrokeType(0.8f));

        // Audio waveform / equalizer bars inside badge
        const float cx = badgeRect.getCentreX();
        const float cy = badgeRect.getCentreY();
        const float barW = 2.4f;
        const float gap = 2.0f;
        const float heights[5] = { 7.0f, 14.0f, 19.0f, 12.0f, 8.0f };
        const float totalBarsW = 5.0f * barW + 4.0f * gap;
        float bx = cx - totalBarsW * 0.5f;

        juce::Path wavePath;
        for (int i = 0; i < 5; ++i)
        {
            const float bh = heights[i];
            wavePath.addRoundedRectangle(bx, cy - bh * 0.5f, barW, bh, 1.2f);
            bx += barW + gap;
        }

        juce::DropShadow waveGlow(MixerLookAndFeel::accentGlow.withAlpha(0.9f), 7, { 0, 0 });
        waveGlow.drawForPath(g, wavePath);

        juce::ColourGradient waveGrad(juce::Colour(0xffffccd5), cx, cy - 10.0f,
                                      MixerLookAndFeel::accentRed, cx, cy + 10.0f, false);
        g.setGradientFill(waveGrad);
        g.fillPath(wavePath);

        // --- 2. Neon "ROKNARFX" Typography ---
        const float textStartX = badgeRect.getRight() + 10.0f;
        const float textAreaW = juce::jmax(10.0f, w - textStartX - 2.0f);

        juce::Font mainFont(juce::FontOptions(19.5f, juce::Font::bold));
        mainFont.setExtraKerningFactor(0.08f);

        juce::GlyphArrangement roknarGlyphs;
        roknarGlyphs.addLineOfText(mainFont, "ROKNAR", textStartX, cy + 6.5f);

        const float roknarRight = roknarGlyphs.getBoundingBox(0, -1, true).getRight();

        juce::GlyphArrangement fxGlyphs;
        fxGlyphs.addLineOfText(mainFont, "FX", roknarRight + 1.5f, cy + 6.5f);

        juce::Path roknarPath;
        roknarGlyphs.createPath(roknarPath);

        juce::Path fxPath;
        fxGlyphs.createPath(fxPath);

        // Subtle crimson neon halo behind "ROKNAR"
        juce::DropShadow roknarHalo(MixerLookAndFeel::accentRed.withAlpha(0.55f), 9, { 0, 0 });
        roknarHalo.drawForPath(g, roknarPath);

        // Crisp metallic-white gradient fill for "ROKNAR"
        juce::ColourGradient roknarGrad(juce::Colour(0xffffffff), textStartX, cy - 8.0f,
                                        juce::Colour(0xffcbd5e1), textStartX, cy + 8.0f, false);
        g.setGradientFill(roknarGrad);
        g.fillPath(roknarPath);

        // Strong double-pass neon crimson bloom for "FX"
        juce::DropShadow fxOuterGlow(MixerLookAndFeel::accentRed.withAlpha(0.95f), 14, { 0, 0 });
        fxOuterGlow.drawForPath(g, fxPath);

        juce::DropShadow fxInnerGlow(MixerLookAndFeel::accentGlow.withAlpha(0.85f), 5, { 0, 0 });
        fxInnerGlow.drawForPath(g, fxPath);

        // Hot neon tube core for "FX"
        juce::ColourGradient fxGrad(juce::Colour(0xffffe4e8), roknarRight, cy - 8.0f,
                                    MixerLookAndFeel::accentGlow, roknarRight, cy + 8.0f, false);
        g.setGradientFill(fxGrad);
        g.fillPath(fxPath);

        // Thin neon underline accent under the wordmark
        const float lineEndX = juce::jmin(w - 4.0f, fxGlyphs.getBoundingBox(0, -1, true).getRight());
        if (lineEndX > textStartX + 10.0f)
        {
            juce::Path underline;
            underline.startNewSubPath(textStartX, cy + 11.5f);
            underline.lineTo(lineEndX, cy + 11.5f);

            juce::ColourGradient lineGrad(MixerLookAndFeel::accentRed.withAlpha(0.9f), textStartX, cy + 11.5f,
                                          MixerLookAndFeel::accentGlow.withAlpha(0.0f), lineEndX, cy + 11.5f, false);
            g.setGradientFill(lineGrad);
            g.strokePath(underline, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        juce::ignoreUnused(textAreaW);
    }

    juce::Image cachedImage;
    int cachedW = 0;
    int cachedH = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NeonLogoComponent)
};
