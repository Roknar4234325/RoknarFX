#include "StripComponents.h"
#include <cmath>

// ============================================================================
// StereoMeterComponent
// ============================================================================

void StereoMeterComponent::updateLevels(float newPeakL, float newPeakR)
{
    auto decay = [](float current, float incoming)
    {
        if (incoming >= current)
            return incoming;
        return current * 0.82f;
    };

    const float clampedL = juce::jlimit(0.0f, 1.5f, newPeakL);
    const float clampedR = juce::jlimit(0.0f, 1.5f, newPeakR);

    const float nextL = decay(levelL, clampedL);
    const float nextR = decay(levelR, clampedR);

    auto updateHold = [](float& hold, int& counter, float incoming)
    {
        if (incoming >= hold)
        {
            hold = incoming;
            counter = 24; // ~0.8s @ 30 Hz
            return true;
        }
        if (counter > 0)
        {
            --counter;
            return false;
        }
        if (hold > 0.001f)
        {
            hold *= 0.90f;
            return true;
        }
        return false;
    };

    const bool holdChangedL = updateHold(peakHoldL, holdCounterL, clampedL);
    const bool holdChangedR = updateHold(peakHoldR, holdCounterR, clampedR);

    if (std::abs(nextL - levelL) > 0.002f || std::abs(nextR - levelR) > 0.002f || holdChangedL || holdChangedR)
    {
        levelL = nextL;
        levelR = nextR;
        repaint();
    }
}

void StereoMeterComponent::drawBar(juce::Graphics& g, juce::Rectangle<float> area, float level, float peakHold)
{
    g.setColour(MixerLookAndFeel::bgDark);
    g.fillRoundedRectangle(area, 2.0f);

    auto toNorm = [](float val)
    {
        const float db = val > 0.0001f ? juce::Decibels::gainToDecibels(val, -60.0f) : -60.0f;
        return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    };

    const float norm = toNorm(level);
    const float holdNorm = toNorm(peakHold);

    // Segmented LED meter
    constexpr float segH = 3.0f;
    constexpr float segGap = 1.5f;
    const float step = segH + segGap;
    const int totalSegs = static_cast<int>(area.getHeight() / step);
    const int litSegs = static_cast<int>(std::round(norm * static_cast<float>(totalSegs)));

    for (int s = 0; s < totalSegs; ++s)
    {
        const float frac = static_cast<float>(s + 1) / static_cast<float>(juce::jmax(1, totalSegs));
        const float sy = area.getBottom() - static_cast<float>(s + 1) * step + segGap * 0.5f;
        if (sy < area.getY())
            break;

        juce::Colour segCol = MixerLookAndFeel::accentGreen;
        if (frac > 0.85f)
            segCol = MixerLookAndFeel::accentRed;
        else if (frac > 0.70f)
            segCol = MixerLookAndFeel::accentAmber;

        g.setColour(s < litSegs ? segCol : segCol.withAlpha(0.10f));
        g.fillRoundedRectangle(area.getX() + 0.5f, sy, area.getWidth() - 1.0f, segH, 1.0f);
    }

    // Peak hold indicator line
    if (holdNorm > 0.02f)
    {
        const float hy = juce::jlimit(area.getY(), area.getBottom() - 2.0f,
                                      area.getBottom() - area.getHeight() * holdNorm);
        g.setColour(holdNorm > 0.85f ? MixerLookAndFeel::accentGlow : MixerLookAndFeel::textMain);
        g.fillRect(area.getX() + 0.5f, hy, area.getWidth() - 1.0f, 2.0f);
    }
}

void StereoMeterComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(1.0f);
    const float gap = 2.0f;
    const float barW = (bounds.getWidth() - gap) * 0.5f;
    drawBar(g, bounds.withWidth(barW), levelL, peakHoldL);
    drawBar(g, bounds.withLeft(bounds.getX() + barW + gap).withWidth(barW), levelR, peakHoldR);
}

// ============================================================================
// InputStripComponent
// ============================================================================

InputStripComponent::InputStripComponent(AudioEngine& engine, int stripIndex)
    : audioEngine(engine), index(stripIndex)
{
    const juce::String defaultName = (index < 2)
        ? ("IN " + juce::String(index + 1))
        : ("VIRT " + juce::String(index - 1));

    titleLabel.setText(defaultName, juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    titleLabel.setJustificationType(juce::Justification::centred);
    titleLabel.setColour(juce::Label::textColourId,
                         index < 2 ? MixerLookAndFeel::accentRed : MixerLookAndFeel::accentGlow);
    addAndMakeVisible(titleLabel);

    deviceCombo.setTextWhenNothingSelected("Select Input...");
    deviceCombo.onChange = [this]
    {
        const int sel = deviceCombo.getSelectedId();
        if (sel == 1)
            audioEngine.setInputDevice(index, {});
        else if (sel > 1)
            audioEngine.setInputDevice(index, deviceCombo.getText());
    };
    addAndMakeVisible(deviceCombo);

    // Gate
    gateBtn.setClickingTogglesState(true);
    gateBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.82f));
    gateBtn.onClick = [this]
    {
        const bool on = gateBtn.getToggleState();
        audioEngine.getInputDSPParams(index).gateEnabled.store(on, std::memory_order_relaxed);
        gateThreshSlider.setEnabled(on);
    };
    addAndMakeVisible(gateBtn);

    configureKnob(gateThreshSlider, gateThreshLabel, "NR/THR", -80.0, 0.0, -42.0, " dB");
    gateThreshSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).gateThresholdDb.store(
            static_cast<float>(gateThreshSlider.getValue()), std::memory_order_relaxed);
    };
    gateThreshSlider.setEnabled(false);

    // EQ
    eqBtn.setClickingTogglesState(true);
    eqBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.82f));
    eqBtn.onClick = [this]
    {
        const bool on = eqBtn.getToggleState();
        audioEngine.getInputDSPParams(index).eqEnabled.store(on, std::memory_order_relaxed);
        eqLowSlider.setEnabled(on);
        eqMidSlider.setEnabled(on);
        eqHighSlider.setEnabled(on);
    };
    addAndMakeVisible(eqBtn);

    configureKnob(eqLowSlider, eqLowLabel, "LOW", -12.0, 12.0, 0.0, " dB");
    eqLowSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).eqLowGainDb.store(
            static_cast<float>(eqLowSlider.getValue()), std::memory_order_relaxed);
    };
    configureKnob(eqMidSlider, eqMidLabel, "MID", -12.0, 12.0, 0.0, " dB");
    eqMidSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).eqMidGainDb.store(
            static_cast<float>(eqMidSlider.getValue()), std::memory_order_relaxed);
    };
    configureKnob(eqHighSlider, eqHighLabel, "HIGH", -12.0, 12.0, 0.0, " dB");
    eqHighSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).eqHighGainDb.store(
            static_cast<float>(eqHighSlider.getValue()), std::memory_order_relaxed);
    };
    eqLowSlider.setEnabled(false);
    eqMidSlider.setEnabled(false);
    eqHighSlider.setEnabled(false);

    // Compressor
    compBtn.setClickingTogglesState(true);
    compBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.82f));
    compBtn.onClick = [this]
    {
        const bool on = compBtn.getToggleState();
        audioEngine.getInputDSPParams(index).compEnabled.store(on, std::memory_order_relaxed);
        compThreshSlider.setEnabled(on);
        compRatioSlider.setEnabled(on);
        compMakeupSlider.setEnabled(on);
    };
    addAndMakeVisible(compBtn);

    configureKnob(compThreshSlider, compThreshLabel, "THR", -60.0, 0.0, -18.0, " dB");
    compThreshSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).compThresholdDb.store(
            static_cast<float>(compThreshSlider.getValue()), std::memory_order_relaxed);
    };
    configureKnob(compRatioSlider, compRatioLabel, "RAT", 1.0, 20.0, 4.0, ":1");
    compRatioSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).compRatio.store(
            static_cast<float>(compRatioSlider.getValue()), std::memory_order_relaxed);
    };
    configureKnob(compMakeupSlider, compMakeupLabel, "GAIN", 0.0, 24.0, 0.0, " dB");
    compMakeupSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).compMakeupDb.store(
            static_cast<float>(compMakeupSlider.getValue()), std::memory_order_relaxed);
    };
    compThreshSlider.setEnabled(false);
    compRatioSlider.setEnabled(false);
    compMakeupSlider.setEnabled(false);

    // Echo (Delay)
    echoBtn.setClickingTogglesState(true);
    echoBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.82f));
    echoBtn.onClick = [this]
    {
        const bool on = echoBtn.getToggleState();
        audioEngine.getInputDSPParams(index).echoEnabled.store(on, std::memory_order_relaxed);
        echoTimeSlider.setEnabled(on);
        echoFeedbackSlider.setEnabled(on);
        echoMixSlider.setEnabled(on);
    };
    addAndMakeVisible(echoBtn);

    configureKnob(echoTimeSlider, echoTimeLabel, "TIME", 40.0, 800.0, 240.0, " ms");
    echoTimeSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).echoTimeMs.store(
            static_cast<float>(echoTimeSlider.getValue()), std::memory_order_relaxed);
    };
    configureKnob(echoFeedbackSlider, echoFeedbackLabel, "FDBK", 0.0, 85.0, 35.0, "%");
    echoFeedbackSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).echoFeedback.store(
            static_cast<float>(echoFeedbackSlider.getValue() * 0.01), std::memory_order_relaxed);
    };
    configureKnob(echoMixSlider, echoMixLabel, "MIX", 0.0, 100.0, 25.0, "%");
    echoMixSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).echoMix.store(
            static_cast<float>(echoMixSlider.getValue() * 0.01), std::memory_order_relaxed);
    };
    echoTimeSlider.setEnabled(false);
    echoFeedbackSlider.setEnabled(false);
    echoMixSlider.setEnabled(false);

    // Reverb
    reverbBtn.setClickingTogglesState(true);
    reverbBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.82f));
    reverbBtn.onClick = [this]
    {
        const bool on = reverbBtn.getToggleState();
        audioEngine.getInputDSPParams(index).reverbEnabled.store(on, std::memory_order_relaxed);
        reverbSizeSlider.setEnabled(on);
        reverbMixSlider.setEnabled(on);
    };
    addAndMakeVisible(reverbBtn);

    configureKnob(reverbSizeSlider, reverbSizeLabel, "SIZE", 0.0, 100.0, 55.0, "%");
    reverbSizeSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).reverbSize.store(
            static_cast<float>(reverbSizeSlider.getValue() * 0.01), std::memory_order_relaxed);
    };
    configureKnob(reverbMixSlider, reverbMixLabel, "MIX", 0.0, 100.0, 28.0, "%");
    reverbMixSlider.onValueChange = [this]
    {
        audioEngine.getInputDSPParams(index).reverbMix.store(
            static_cast<float>(reverbMixSlider.getValue() * 0.01), std::memory_order_relaxed);
    };
    reverbSizeSlider.setEnabled(false);
    reverbMixSlider.setEnabled(false);

    // VST3 FX Rack
    vstHeaderLabel.setText("VST3 FX", juce::dontSendNotification);
    vstHeaderLabel.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    vstHeaderLabel.setColour(juce::Label::textColourId, MixerLookAndFeel::textDim);
    addAndMakeVisible(vstHeaderLabel);

    for (int s = 0; s < AudioEngine::NumVstSlots; ++s)
    {
        vstBypassBtns[s].setButtonText(juce::String(s + 1));
        vstBypassBtns[s].setClickingTogglesState(true);
        vstBypassBtns[s].setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.85f));
        vstBypassBtns[s].setTooltip("Enable / Bypass VST3 slot " + juce::String(s + 1));
        vstBypassBtns[s].onClick = [this, s]
        {
            const bool active = vstBypassBtns[s].getToggleState();
            audioEngine.setInputVstBypassed(index, s, !active);
        };
        addAndMakeVisible(vstBypassBtns[s]);

        vstSlotBtns[s].onClick = [this, s]
        {
            if (audioEngine.hasInputVst(index, s))
                audioEngine.openInputVstEditor(index, s);
            else
                showVstMenu(s);
        };
        addAndMakeVisible(vstSlotBtns[s]);

        vstUnloadBtns[s].setButtonText("X");
        vstUnloadBtns[s].setTooltip("Unload VST3 plugin");
        vstUnloadBtns[s].setColour(juce::TextButton::textColourOffId, MixerLookAndFeel::accentGlow);
        vstUnloadBtns[s].onClick = [this, s]
        {
            audioEngine.unloadInputVst(index, s);
            updateVstSlotUi(s);
        };
        addAndMakeVisible(vstUnloadBtns[s]);

        updateVstSlotUi(s);
    }

    // Routing buttons A1, A2, B1, B2
    const char* busNames[] = { "A1", "A2", "B1", "B2" };
    for (int b = 0; b < AudioEngine::NumBuses; ++b)
    {
        routeBtns[b].setButtonText(busNames[b]);
        routeBtns[b].setClickingTogglesState(true);
        routeBtns[b].setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.82f));
        routeBtns[b].onClick = [this, b]
        {
            audioEngine.setRoute(index, b, routeBtns[b].getToggleState());
        };
        addAndMakeVisible(routeBtns[b]);
    }

    // Mute / Solo
    muteBtn.setClickingTogglesState(true);
    muteBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.7f));
    muteBtn.onClick = [this]
    {
        audioEngine.setInputMuted(index, muteBtn.getToggleState());
    };
    addAndMakeVisible(muteBtn);

    soloBtn.setClickingTogglesState(true);
    soloBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentAmber.withAlpha(0.7f));
    soloBtn.onClick = [this]
    {
        audioEngine.setInputSolo(index, soloBtn.getToggleState());
    };
    addAndMakeVisible(soloBtn);

    // Fader
    faderSlider.setSliderStyle(juce::Slider::LinearVertical);
    faderSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    faderSlider.setRange(-60.0, 12.0, 0.1);
    faderSlider.setDoubleClickReturnValue(true, 0.0);
    faderSlider.setValue(0.0, juce::dontSendNotification);
    faderSlider.onValueChange = [this]
    {
        const float db = static_cast<float>(faderSlider.getValue());
        audioEngine.getInputDSPParams(index).gainDb.store(db, std::memory_order_relaxed);
        dbLabel.setText(db <= -59.5f ? "-inf" : juce::String(db, 1) + " dB", juce::dontSendNotification);
    };
    addAndMakeVisible(faderSlider);

    dbLabel.setText("0.0 dB", juce::dontSendNotification);
    dbLabel.setFont(juce::FontOptions(11.0f));
    dbLabel.setJustificationType(juce::Justification::centred);
    dbLabel.setColour(juce::Label::textColourId, MixerLookAndFeel::textDim);
    addAndMakeVisible(dbLabel);

    addAndMakeVisible(meter);

    refreshDeviceList();
    syncFromEngine();
}

void InputStripComponent::configureKnob(juce::Slider& slider, juce::Label& label, const juce::String& text,
                                        double minVal, double maxVal, double defVal, const juce::String& suffix)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange(minVal, maxVal, 0.5);
    slider.setDoubleClickReturnValue(true, defVal);
    slider.setValue(defVal, juce::dontSendNotification);
    slider.setPopupDisplayEnabled(true, true, this);
    slider.setTextValueSuffix(suffix);
    addAndMakeVisible(slider);

    label.setText(text, juce::dontSendNotification);
    label.setFont(juce::FontOptions(9.5f));
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, MixerLookAndFeel::textDim);
    addAndMakeVisible(label);
}

void InputStripComponent::refreshDeviceList()
{
    const juce::String current = audioEngine.getInputDeviceName(index);
    deviceCombo.clear(juce::dontSendNotification);
    deviceCombo.addItem("None", 1);

    const auto names = audioEngine.getInputDeviceNames();
    int id = 2;
    int selectedId = 1;
    for (const auto& name : names)
    {
        deviceCombo.addItem(name, id);
        if (name == current)
            selectedId = id;
        ++id;
    }
    deviceCombo.setSelectedId(selectedId, juce::dontSendNotification);
}

void InputStripComponent::syncFromEngine()
{
    const auto& p = audioEngine.getInputDSPParams(index);

    const bool gateOn = p.gateEnabled.load(std::memory_order_relaxed);
    gateBtn.setToggleState(gateOn, juce::dontSendNotification);
    gateThreshSlider.setValue(p.gateThresholdDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    gateThreshSlider.setEnabled(gateOn);

    const bool eqOn = p.eqEnabled.load(std::memory_order_relaxed);
    eqBtn.setToggleState(eqOn, juce::dontSendNotification);
    eqLowSlider.setValue(p.eqLowGainDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    eqMidSlider.setValue(p.eqMidGainDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    eqHighSlider.setValue(p.eqHighGainDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    eqLowSlider.setEnabled(eqOn);
    eqMidSlider.setEnabled(eqOn);
    eqHighSlider.setEnabled(eqOn);

    const bool compOn = p.compEnabled.load(std::memory_order_relaxed);
    compBtn.setToggleState(compOn, juce::dontSendNotification);
    compThreshSlider.setValue(p.compThresholdDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    compRatioSlider.setValue(p.compRatio.load(std::memory_order_relaxed), juce::dontSendNotification);
    compMakeupSlider.setValue(p.compMakeupDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    compThreshSlider.setEnabled(compOn);
    compRatioSlider.setEnabled(compOn);
    compMakeupSlider.setEnabled(compOn);

    const bool echoOn = p.echoEnabled.load(std::memory_order_relaxed);
    echoBtn.setToggleState(echoOn, juce::dontSendNotification);
    echoTimeSlider.setValue(p.echoTimeMs.load(std::memory_order_relaxed), juce::dontSendNotification);
    echoFeedbackSlider.setValue(p.echoFeedback.load(std::memory_order_relaxed) * 100.0f, juce::dontSendNotification);
    echoMixSlider.setValue(p.echoMix.load(std::memory_order_relaxed) * 100.0f, juce::dontSendNotification);
    echoTimeSlider.setEnabled(echoOn);
    echoFeedbackSlider.setEnabled(echoOn);
    echoMixSlider.setEnabled(echoOn);

    const bool reverbOn = p.reverbEnabled.load(std::memory_order_relaxed);
    reverbBtn.setToggleState(reverbOn, juce::dontSendNotification);
    reverbSizeSlider.setValue(p.reverbSize.load(std::memory_order_relaxed) * 100.0f, juce::dontSendNotification);
    reverbMixSlider.setValue(p.reverbMix.load(std::memory_order_relaxed) * 100.0f, juce::dontSendNotification);
    reverbSizeSlider.setEnabled(reverbOn);
    reverbMixSlider.setEnabled(reverbOn);

    for (int b = 0; b < AudioEngine::NumBuses; ++b)
        routeBtns[b].setToggleState(audioEngine.getRoute(index, b), juce::dontSendNotification);

    muteBtn.setToggleState(audioEngine.isInputMuted(index), juce::dontSendNotification);
    soloBtn.setToggleState(audioEngine.isInputSolo(index), juce::dontSendNotification);

    const float db = p.gainDb.load(std::memory_order_relaxed);
    faderSlider.setValue(db, juce::dontSendNotification);
    dbLabel.setText(db <= -59.5f ? "-inf" : juce::String(db, 1) + " dB", juce::dontSendNotification);

    for (int s = 0; s < AudioEngine::NumVstSlots; ++s)
        updateVstSlotUi(s);

    refreshDeviceList();
}

void InputStripComponent::updateVstSlotUi(int slotIdx)
{
    const bool loaded = audioEngine.hasInputVst(index, slotIdx);
    const bool active = loaded && !audioEngine.isInputVstBypassed(index, slotIdx);

    vstBypassBtns[slotIdx].setEnabled(loaded);
    vstBypassBtns[slotIdx].setToggleState(active, juce::dontSendNotification);
    vstUnloadBtns[slotIdx].setEnabled(loaded);

    if (loaded)
    {
        vstSlotBtns[slotIdx].setButtonText(audioEngine.getInputVstName(index, slotIdx));
        vstSlotBtns[slotIdx].setTooltip("Open plugin GUI");
    }
    else
    {
        vstSlotBtns[slotIdx].setButtonText("+ VST3 #" + juce::String(slotIdx + 1));
        vstSlotBtns[slotIdx].setTooltip("Load VST3 plugin");
    }
}

void InputStripComponent::showVstMenu(int slotIdx)
{
    juce::PopupMenu menu;
    const auto vstFiles = audioEngine.getVstHost().listInstalledVst3Files();

    constexpr int browseId = 10000;
    menu.addItem(browseId, "Browse .vst3 file...");

    if (!vstFiles.isEmpty())
    {
        menu.addSeparator();
        for (int i = 0; i < vstFiles.size(); ++i)
            menu.addItem(i + 1, vstFiles[i].getFileNameWithoutExtension());
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(vstSlotBtns[slotIdx]),
                       [this, slotIdx, vstFiles, browseId](int result)
    {
        if (result == 0)
            return;

        auto loadSelectedFile = [this, slotIdx](const juce::File& f)
        {
            if (!f.exists())
                return;

            const auto types = audioEngine.getVstHost().discoverTypesInFile(f);
            if (types.isEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       "VST3 Load Error",
                                                       "No valid VST3 plugin found in: " + f.getFileName());
                return;
            }

            if (types.size() == 1)
            {
                juce::String err;
                if (!audioEngine.loadInputVst(index, slotIdx, types.getFirst().createIdentifierString(), err))
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                           "VST3 Load Error", err);
                updateVstSlotUi(slotIdx);
                return;
            }

            // Multi-plugin shell (e.g. WaveShell): show sub-plugins to pick from
            juce::PopupMenu subMenu;
            for (int i = 0; i < types.size(); ++i)
            {
                if (!types[i].isInstrument)
                    subMenu.addItem(i + 1, types[i].name);
            }
            subMenu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(vstSlotBtns[slotIdx]),
                                  [this, slotIdx, types](int subResult)
            {
                const int idx = subResult - 1;
                if (idx >= 0 && idx < types.size())
                {
                    juce::String err;
                    if (!audioEngine.loadInputVst(index, slotIdx, types[idx].createIdentifierString(), err))
                        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                               "VST3 Load Error", err);
                    updateVstSlotUi(slotIdx);
                }
            });
        };

        if (result == browseId)
        {
            juce::File initialDir("C:\\Program Files\\Common Files\\VST3");
            if (!initialDir.exists())
                initialDir = juce::File::getSpecialLocation(juce::File::userDesktopDirectory);

            vstFileChooser = std::make_unique<juce::FileChooser>(
                "Select VST3 Plugin", initialDir, "*.vst3");

            vstFileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                        | juce::FileBrowserComponent::canSelectFiles
                                        | juce::FileBrowserComponent::canSelectDirectories,
                                        [loadSelectedFile](const juce::FileChooser& fc)
            {
                loadSelectedFile(fc.getResult());
            });
            return;
        }

        const int idx = result - 1;
        if (idx >= 0 && idx < vstFiles.size())
            loadSelectedFile(vstFiles[idx]);
    });
}

void InputStripComponent::updateMeter()
{
    meter.updateLevels(audioEngine.consumeInputPeakL(index),
                       audioEngine.consumeInputPeakR(index));
}

void InputStripComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(2.0f);
    juce::ColourGradient cardGrad(MixerLookAndFeel::stripBg, bounds.getTopLeft(),
                                  MixerLookAndFeel::stripBgBot, bounds.getBottomLeft(), false);
    g.setGradientFill(cardGrad);
    g.fillRoundedRectangle(bounds, 8.0f);

    // Top accent bar
    g.saveState();
    juce::Path clipPath;
    clipPath.addRoundedRectangle(bounds, 8.0f);
    g.reduceClipRegion(clipPath);
    g.setColour(index < 2 ? MixerLookAndFeel::accentRed : MixerLookAndFeel::accentGlow);
    g.fillRect(bounds.getX(), bounds.getY(), bounds.getWidth(), 3.0f);
    g.restoreState();

    g.setColour(MixerLookAndFeel::borderCol);
    g.drawRoundedRectangle(bounds, 8.0f, 1.0f);
}

void InputStripComponent::resized()
{
    auto area = getLocalBounds().reduced(8);

    titleLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(4);
    deviceCombo.setBounds(area.removeFromTop(24));
    area.removeFromTop(8);

    // Gate row
    {
        auto row = area.removeFromTop(48);
        gateBtn.setBounds(row.removeFromLeft(52).reduced(0, 10));
        row.removeFromLeft(6);
        auto knobCol = row.removeFromLeft(44);
        gateThreshLabel.setBounds(knobCol.removeFromBottom(12));
        gateThreshSlider.setBounds(knobCol);
    }
    area.removeFromTop(4);

    // EQ row
    {
        auto header = area.removeFromTop(18);
        eqBtn.setBounds(header.removeFromLeft(44));
        area.removeFromTop(2);
        auto knobs = area.removeFromTop(46);
        const int kw = knobs.getWidth() / 3;
        auto k1 = knobs.removeFromLeft(kw);
        eqLowLabel.setBounds(k1.removeFromBottom(12));
        eqLowSlider.setBounds(k1);
        auto k2 = knobs.removeFromLeft(kw);
        eqMidLabel.setBounds(k2.removeFromBottom(12));
        eqMidSlider.setBounds(k2);
        auto k3 = knobs;
        eqHighLabel.setBounds(k3.removeFromBottom(12));
        eqHighSlider.setBounds(k3);
    }
    area.removeFromTop(6);

    // Comp row
    {
        auto header = area.removeFromTop(18);
        compBtn.setBounds(header.removeFromLeft(52));
        area.removeFromTop(2);
        auto knobs = area.removeFromTop(46);
        const int kw = knobs.getWidth() / 3;
        auto k1 = knobs.removeFromLeft(kw);
        compThreshLabel.setBounds(k1.removeFromBottom(12));
        compThreshSlider.setBounds(k1);
        auto k2 = knobs.removeFromLeft(kw);
        compRatioLabel.setBounds(k2.removeFromBottom(12));
        compRatioSlider.setBounds(k2);
        auto k3 = knobs;
        compMakeupLabel.setBounds(k3.removeFromBottom(12));
        compMakeupSlider.setBounds(k3);
    }
    area.removeFromTop(6);

    // Echo row
    {
        auto header = area.removeFromTop(18);
        echoBtn.setBounds(header.removeFromLeft(52));
        area.removeFromTop(2);
        auto knobs = area.removeFromTop(44);
        const int kw = knobs.getWidth() / 3;
        auto k1 = knobs.removeFromLeft(kw);
        echoTimeLabel.setBounds(k1.removeFromBottom(12));
        echoTimeSlider.setBounds(k1);
        auto k2 = knobs.removeFromLeft(kw);
        echoFeedbackLabel.setBounds(k2.removeFromBottom(12));
        echoFeedbackSlider.setBounds(k2);
        auto k3 = knobs;
        echoMixLabel.setBounds(k3.removeFromBottom(12));
        echoMixSlider.setBounds(k3);
    }
    area.removeFromTop(6);

    // Reverb row
    {
        auto header = area.removeFromTop(18);
        reverbBtn.setBounds(header.removeFromLeft(62));
        area.removeFromTop(2);
        auto knobs = area.removeFromTop(44);
        const int kw = knobs.getWidth() / 2;
        auto k1 = knobs.removeFromLeft(kw);
        reverbSizeLabel.setBounds(k1.removeFromBottom(12));
        reverbSizeSlider.setBounds(k1);
        auto k2 = knobs;
        reverbMixLabel.setBounds(k2.removeFromBottom(12));
        reverbMixSlider.setBounds(k2);
    }
    area.removeFromTop(6);

    // VST3 FX Rack (2 slots)
    {
        vstHeaderLabel.setBounds(area.removeFromTop(14));
        area.removeFromTop(2);
        for (int s = 0; s < AudioEngine::NumVstSlots; ++s)
        {
            auto row = area.removeFromTop(22);
            vstBypassBtns[s].setBounds(row.removeFromLeft(22).reduced(0, 1));
            row.removeFromLeft(3);
            vstUnloadBtns[s].setBounds(row.removeFromRight(20).reduced(0, 1));
            row.removeFromRight(3);
            vstSlotBtns[s].setBounds(row.reduced(0, 1));
            area.removeFromTop(3);
        }
    }
    area.removeFromTop(4);

    // Bottom Mute/Solo + dB
    auto muteRow = area.removeFromBottom(24);
    const int hw = muteRow.getWidth() / 2;
    muteBtn.setBounds(muteRow.removeFromLeft(hw).reduced(2, 0));
    soloBtn.setBounds(muteRow.reduced(2, 0));
    area.removeFromBottom(4);

    // Routing grid (2x2)
    auto routeRow2 = area.removeFromBottom(22);
    auto routeRow1 = area.removeFromBottom(22);
    routeBtns[0].setBounds(routeRow1.removeFromLeft(routeRow1.getWidth() / 2).reduced(2, 1));
    routeBtns[1].setBounds(routeRow1.reduced(2, 1));
    routeBtns[2].setBounds(routeRow2.removeFromLeft(routeRow2.getWidth() / 2).reduced(2, 1));
    routeBtns[3].setBounds(routeRow2.reduced(2, 1));
    area.removeFromBottom(6);

    dbLabel.setBounds(area.removeFromBottom(16));
    area.removeFromBottom(2);

    // Fader + Meter side by side
    const int meterW = 18;
    meter.setBounds(area.removeFromRight(meterW).reduced(0, 6));
    area.removeFromRight(6);
    faderSlider.setBounds(area);
}

// ============================================================================
// OutputBusComponent
// ============================================================================

OutputBusComponent::OutputBusComponent(AudioEngine& engine, int busIndex)
    : audioEngine(engine), index(busIndex)
{
    const char* names[] = { "A1 (OUT)", "A2 (OUT)", "B1 (VIRT)", "B2 (VIRT)" };
    titleLabel.setText(names[index], juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    titleLabel.setJustificationType(juce::Justification::centred);
    titleLabel.setColour(juce::Label::textColourId,
                         index < 2 ? MixerLookAndFeel::accentRed : MixerLookAndFeel::accentAmber);
    addAndMakeVisible(titleLabel);

    deviceCombo.setTextWhenNothingSelected("Select Out...");
    deviceCombo.onChange = [this]
    {
        const int sel = deviceCombo.getSelectedId();
        if (sel == 1)
            audioEngine.setOutputDevice(index, {});
        else if (sel > 1)
            audioEngine.setOutputDevice(index, deviceCombo.getText());
    };
    addAndMakeVisible(deviceCombo);

    muteBtn.setClickingTogglesState(true);
    muteBtn.setColour(juce::TextButton::buttonOnColourId, MixerLookAndFeel::accentRed.withAlpha(0.7f));
    muteBtn.onClick = [this]
    {
        audioEngine.setBusMuted(index, muteBtn.getToggleState());
    };
    addAndMakeVisible(muteBtn);

    faderSlider.setSliderStyle(juce::Slider::LinearVertical);
    faderSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    faderSlider.setRange(-60.0, 12.0, 0.1);
    faderSlider.setDoubleClickReturnValue(true, 0.0);
    faderSlider.setValue(0.0, juce::dontSendNotification);
    faderSlider.onValueChange = [this]
    {
        const float db = static_cast<float>(faderSlider.getValue());
        audioEngine.setBusGainDb(index, db);
        dbLabel.setText(db <= -59.5f ? "-inf" : juce::String(db, 1) + " dB", juce::dontSendNotification);
    };
    addAndMakeVisible(faderSlider);

    dbLabel.setText("0.0 dB", juce::dontSendNotification);
    dbLabel.setFont(juce::FontOptions(11.0f));
    dbLabel.setJustificationType(juce::Justification::centred);
    dbLabel.setColour(juce::Label::textColourId, MixerLookAndFeel::textDim);
    addAndMakeVisible(dbLabel);

    addAndMakeVisible(meter);

    refreshDeviceList();
    syncFromEngine();
}

void OutputBusComponent::refreshDeviceList()
{
    const juce::String current = audioEngine.getOutputDeviceName(index);
    deviceCombo.clear(juce::dontSendNotification);
    deviceCombo.addItem("None", 1);

    const auto names = audioEngine.getOutputDeviceNames();
    int id = 2;
    int selectedId = 1;
    for (const auto& name : names)
    {
        deviceCombo.addItem(name, id);
        if (name == current)
            selectedId = id;
        ++id;
    }
    deviceCombo.setSelectedId(selectedId, juce::dontSendNotification);
}

void OutputBusComponent::syncFromEngine()
{
    muteBtn.setToggleState(audioEngine.isBusMuted(index), juce::dontSendNotification);
    const float db = audioEngine.getBusGainDb(index);
    faderSlider.setValue(db, juce::dontSendNotification);
    dbLabel.setText(db <= -59.5f ? "-inf" : juce::String(db, 1) + " dB", juce::dontSendNotification);
    refreshDeviceList();
}

void OutputBusComponent::updateMeter()
{
    meter.updateLevels(audioEngine.consumeBusPeakL(index),
                       audioEngine.consumeBusPeakR(index));
}

void OutputBusComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(2.0f);
    juce::ColourGradient cardGrad(MixerLookAndFeel::stripBg, bounds.getTopLeft(),
                                  MixerLookAndFeel::stripBgBot, bounds.getBottomLeft(), false);
    g.setGradientFill(cardGrad);
    g.fillRoundedRectangle(bounds, 8.0f);

    // Top accent bar
    g.saveState();
    juce::Path clipPath;
    clipPath.addRoundedRectangle(bounds, 8.0f);
    g.reduceClipRegion(clipPath);
    g.setColour(index < 2 ? MixerLookAndFeel::accentRed : MixerLookAndFeel::accentAmber);
    g.fillRect(bounds.getX(), bounds.getY(), bounds.getWidth(), 3.0f);
    g.restoreState();

    g.setColour(MixerLookAndFeel::borderCol);
    g.drawRoundedRectangle(bounds, 8.0f, 1.0f);
}

void OutputBusComponent::resized()
{
    auto area = getLocalBounds().reduced(8);

    titleLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(4);
    deviceCombo.setBounds(area.removeFromTop(24));
    area.removeFromTop(8);

    muteBtn.setBounds(area.removeFromBottom(24));
    area.removeFromBottom(4);

    dbLabel.setBounds(area.removeFromBottom(16));
    area.removeFromBottom(2);

    const int meterW = 16;
    meter.setBounds(area.removeFromRight(meterW).reduced(0, 6));
    area.removeFromRight(4);
    faderSlider.setBounds(area);
}
