#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEngine.h"
#include "MixerLookAndFeel.h"
#include "NeonLogoComponent.h"
#include "StripComponents.h"
#include <array>
#include <functional>
#include <memory>

class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    explicit MainComponent(std::function<void()> onMinimizeToTray);
    ~MainComponent() override;

    void loadProfileByName(const juce::String& name);
    void saveDefaultProfile();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshProfilesCombo(const juce::String& selectName = {});
    void syncAllStrips();

    MixerLookAndFeel lookAndFeel;
    AudioEngine audioEngine;
    std::function<void()> minimizeCallback;

    // Top bar
    NeonLogoComponent brandLogo;
    juce::TextButton refreshBtn { "Refresh Devices" };
    juce::ComboBox profileCombo;
    juce::TextButton deleteProfileBtn { "X" };
    juce::TextButton saveProfileBtn { "Save" };
    juce::TextButton saveAsBtn { "Save As..." };
    juce::TextButton trayBtn { "Hide to Tray" };

    std::array<std::unique_ptr<InputStripComponent>, AudioEngine::NumInputs> inputStrips;
    std::array<std::unique_ptr<OutputBusComponent>, AudioEngine::NumBuses> busStrips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
