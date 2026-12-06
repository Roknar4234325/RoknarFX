#pragma once

#include <juce_core/juce_core.h>
#include "AudioEngine.h"

class ProfileManager
{
public:
    static juce::File getProfilesDirectory();
    static juce::StringArray listProfiles();

    static bool saveProfile(const AudioEngine& engine, const juce::String& profileName);
    static bool loadProfile(AudioEngine& engine, const juce::String& profileName);
    static bool deleteProfile(const juce::String& profileName);

    static void resetToDefaults(AudioEngine& engine);
    static bool saveSession(const AudioEngine& engine);
    static bool loadSession(AudioEngine& engine);
};
