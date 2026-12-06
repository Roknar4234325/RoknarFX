#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class MixerLookAndFeel : public juce::LookAndFeel_V4
{
public:
    // Black & Crimson Studio Palette
    static inline const juce::Colour bgDark       { 0xff09090b };
    static inline const juce::Colour stripBg      { 0xff111216 };
    static inline const juce::Colour stripBgBot   { 0xff0c0d10 };
    static inline const juce::Colour panelBg      { 0xff181920 };
    static inline const juce::Colour borderCol    { 0xff27272f };
    static inline const juce::Colour accentRed    { 0xffef233c }; // Primary Crimson
    static inline const juce::Colour accentGlow   { 0xffff4d6d }; // Bright Crimson Highlight
    static inline const juce::Colour accentRose   { 0xffe11d48 }; // Secondary Rose/Crimson
    static inline const juce::Colour accentGreen  { 0xff22c55e }; // Meter Safe Zone
    static inline const juce::Colour accentAmber  { 0xfff59e0b }; // Meter Mid / Virt Bus
    static inline const juce::Colour textMain     { 0xfff1f5f9 };
    static inline const juce::Colour textDim      { 0xff8b949e };

    MixerLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, bgDark);
        setColour(juce::Label::textColourId, textMain);
        setColour(juce::ComboBox::backgroundColourId, panelBg);
        setColour(juce::ComboBox::textColourId, textMain);
        setColour(juce::ComboBox::outlineColourId, borderCol);
        setColour(juce::ComboBox::arrowColourId, textDim);
        setColour(juce::PopupMenu::backgroundColourId, stripBg);
        setColour(juce::PopupMenu::textColourId, textMain);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, accentRed.withAlpha(0.28f));
        setColour(juce::PopupMenu::highlightedTextColourId, textMain);
        setColour(juce::TextButton::buttonColourId, panelBg);
        setColour(juce::TextButton::buttonOnColourId, accentRed);
        setColour(juce::TextButton::textColourOffId, textDim);
        setColour(juce::TextButton::textColourOnId, textMain);
        setColour(juce::Slider::textBoxTextColourId, textMain);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        const float corner = 5.0f;
        const bool isOn = button.getToggleState();

        juce::Colour base = isOn
            ? button.findColour(juce::TextButton::buttonOnColourId)
            : backgroundColour;

        if (shouldDrawButtonAsDown)
            base = base.brighter(0.15f);
        else if (shouldDrawButtonAsHighlighted)
            base = isOn ? base.brighter(0.10f) : base.brighter(0.08f);

        juce::ColourGradient grad(base.brighter(0.06f), bounds.getTopLeft(),
                                  base.darker(0.12f), bounds.getBottomLeft(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(isOn ? accentGlow.withAlpha(0.75f)
                         : (shouldDrawButtonAsHighlighted ? borderCol.brighter(0.25f) : borderCol));
        g.drawRoundedRectangle(bounds, corner, 1.0f);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                      juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        const float corner = 5.0f;

        g.setColour(isButtonDown ? panelBg.brighter(0.08f) : panelBg);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(box.hasKeyboardFocus(true) ? accentRed.withAlpha(0.7f) : borderCol);
        g.drawRoundedRectangle(bounds, corner, 1.0f);

        // Sleek chevron arrow
        const float arrowX = static_cast<float>(width) - 14.0f;
        const float arrowY = static_cast<float>(height) * 0.5f - 1.5f;
        juce::Path chevron;
        chevron.startNewSubPath(arrowX - 3.5f, arrowY);
        chevron.lineTo(arrowX, arrowY + 3.5f);
        chevron.lineTo(arrowX + 3.5f, arrowY);

        g.setColour(box.isEnabled() ? textDim : textDim.withAlpha(0.35f));
        g.strokePath(chevron, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const float radius = static_cast<float>(juce::jmin(width, height)) * 0.42f;
        const float centreX = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float centreY = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // Track background arc
        juce::Path bgArc;
        bgArc.addCentredArc(centreX, centreY, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(borderCol);
        g.strokePath(bgArc, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active crimson arc
        if (sliderPos > 0.005f)
        {
            juce::Path valArc;
            valArc.addCentredArc(centreX, centreY, radius, radius, 0.0f, rotaryStartAngle, angle, true);
            g.setColour(slider.isEnabled() ? accentRed : textDim.withAlpha(0.25f));
            g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Brushed dark knob body
        const float innerR = radius * 0.72f;
        juce::ColourGradient knobGrad(juce::Colour(0xff23252f), centreX, centreY - innerR,
                                      juce::Colour(0xff121318), centreX, centreY + innerR, false);
        g.setGradientFill(knobGrad);
        g.fillEllipse(centreX - innerR, centreY - innerR, innerR * 2.0f, innerR * 2.0f);

        g.setColour(slider.isEnabled() ? borderCol.brighter(0.15f) : borderCol);
        g.drawEllipse(centreX - innerR, centreY - innerR, innerR * 2.0f, innerR * 2.0f, 1.0f);

        // Pointer
        juce::Path p;
        const float pointerLen = innerR * 0.82f;
        p.addRoundedRectangle(-1.2f, -pointerLen, 2.4f, pointerLen * 0.55f, 1.0f);
        p.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));
        g.setColour(slider.isEnabled() ? accentGlow : textDim.withAlpha(0.35f));
        g.fillPath(p);
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearVertical)
        {
            LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
            return;
        }

        const float trackW = 5.0f;
        const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float top = static_cast<float>(y) + 10.0f;
        const float bottom = static_cast<float>(y + height) - 10.0f;
        const float trackH = bottom - top;

        // Subtle dB tick marks on both sides
        g.setColour(borderCol.withAlpha(0.85f));
        constexpr int numTicks = 7;
        for (int i = 0; i <= numTicks; ++i)
        {
            const float ty = top + (trackH * static_cast<float>(i)) / static_cast<float>(numTicks);
            const float tickLen = (i == 1 || i == numTicks) ? 7.0f : 4.5f;
            g.drawHorizontalLine(static_cast<int>(ty), cx - 12.0f - tickLen, cx - 12.0f);
            g.drawHorizontalLine(static_cast<int>(ty), cx + 12.0f, cx + 12.0f + tickLen);
        }

        // Track slot
        g.setColour(bgDark);
        g.fillRoundedRectangle(cx - trackW * 0.5f, top, trackW, trackH, 2.5f);
        g.setColour(borderCol.withAlpha(0.6f));
        g.drawRoundedRectangle(cx - trackW * 0.5f, top, trackW, trackH, 2.5f, 0.75f);

        // Active crimson fill
        const float clampedPos = juce::jlimit(top, bottom, sliderPos);
        juce::ColourGradient fillGrad(accentGlow, cx, clampedPos,
                                      accentRed.darker(0.3f), cx, bottom, false);
        g.setGradientFill(fillGrad);
        g.fillRoundedRectangle(cx - trackW * 0.5f, clampedPos, trackW, bottom - clampedPos, 2.5f);

        // Metallic fader cap
        const float capW = 26.0f;
        const float capH = 14.0f;
        auto capRect = juce::Rectangle<float>(cx - capW * 0.5f, clampedPos - capH * 0.5f, capW, capH);
        juce::ColourGradient capGrad(juce::Colour(0xff2c2f3b), capRect.getTopLeft(),
                                     juce::Colour(0xff171820), capRect.getBottomLeft(), false);
        g.setGradientFill(capGrad);
        g.fillRoundedRectangle(capRect, 3.5f);

        g.setColour(juce::Colour(0xff424656));
        g.drawRoundedRectangle(capRect, 3.5f, 1.0f);

        // Crimson center hairline on cap
        g.setColour(accentRed);
        g.fillRect(cx - capW * 0.36f, clampedPos - 0.9f, capW * 0.72f, 1.8f);
    }
};
