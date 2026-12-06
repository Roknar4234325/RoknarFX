#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEngine.h"
#include "MixerLookAndFeel.h"

class StereoMeterComponent : public juce::Component
{
public:
    StereoMeterComponent() = default;

    void updateLevels(float newPeakL, float newPeakR);
    void paint(juce::Graphics& g) override;

private:
    void drawBar(juce::Graphics& g, juce::Rectangle<float> area, float level, float peakHold);

    float levelL = 0.0f;
    float levelR = 0.0f;
    float peakHoldL = 0.0f;
    float peakHoldR = 0.0f;
    int holdCounterL = 0;
    int holdCounterR = 0;
};

class InputStripComponent : public juce::Component
{
public:
    InputStripComponent(AudioEngine& engine, int stripIndex);

    void refreshDeviceList();
    void syncFromEngine();
    void updateMeter();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void configureKnob(juce::Slider& slider, juce::Label& label, const juce::String& text,
                       double minVal, double maxVal, double defVal, const juce::String& suffix);
    void showVstMenu(int slotIdx);
    void updateVstSlotUi(int slotIdx);

    AudioEngine& audioEngine;
    int index;

    juce::Label titleLabel;
    juce::ComboBox deviceCombo;

    // DSP: Gate
    juce::TextButton gateBtn { "GATE" };
    juce::Slider gateThreshSlider;
    juce::Label gateThreshLabel;

    // DSP: 3-Band EQ
    juce::TextButton eqBtn { "EQ" };
    juce::Slider eqLowSlider, eqMidSlider, eqHighSlider;
    juce::Label eqLowLabel, eqMidLabel, eqHighLabel;

    // DSP: Compressor
    juce::TextButton compBtn { "COMP" };
    juce::Slider compThreshSlider, compRatioSlider, compMakeupSlider;
    juce::Label compThreshLabel, compRatioLabel, compMakeupLabel;

    // DSP: Echo (Delay)
    juce::TextButton echoBtn { "ECHO" };
    juce::Slider echoTimeSlider, echoFeedbackSlider, echoMixSlider;
    juce::Label echoTimeLabel, echoFeedbackLabel, echoMixLabel;

    // DSP: Reverb
    juce::TextButton reverbBtn { "REVERB" };
    juce::Slider reverbSizeSlider, reverbMixSlider;
    juce::Label reverbSizeLabel, reverbMixLabel;

    // VST3 FX Rack
    juce::Label vstHeaderLabel;
    std::array<juce::TextButton, AudioEngine::NumVstSlots> vstBypassBtns;
    std::array<juce::TextButton, AudioEngine::NumVstSlots> vstSlotBtns;
    std::array<juce::TextButton, AudioEngine::NumVstSlots> vstUnloadBtns;
    std::unique_ptr<juce::FileChooser> vstFileChooser;

    // Routing Matrix
    std::array<juce::TextButton, AudioEngine::NumBuses> routeBtns;

    // Mute / Solo
    juce::TextButton muteBtn { "MUTE" };
    juce::TextButton soloBtn { "SOLO" };

    // Fader & Meter
    juce::Slider faderSlider;
    juce::Label dbLabel;
    StereoMeterComponent meter;
};

class OutputBusComponent : public juce::Component
{
public:
    OutputBusComponent(AudioEngine& engine, int busIndex);

    void refreshDeviceList();
    void syncFromEngine();
    void updateMeter();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    AudioEngine& audioEngine;
    int index;

    juce::Label titleLabel;
    juce::ComboBox deviceCombo;
    juce::TextButton muteBtn { "MUTE" };
    juce::Slider faderSlider;
    juce::Label dbLabel;
    StereoMeterComponent meter;
};
