#include "ProfileManager.h"

juce::File ProfileManager::getProfilesDirectory()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("RoknarFX")
                   .getChildFile("profiles");
    if (!dir.exists())
        dir.createDirectory();
    return dir;
}

juce::StringArray ProfileManager::listProfiles()
{
    juce::StringArray names;
    auto dir = getProfilesDirectory();
    for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.json"))
        names.add(f.getFileNameWithoutExtension());
    names.sort(true);
    return names;
}

bool ProfileManager::saveProfile(const AudioEngine& engine, const juce::String& profileName)
{
    if (profileName.isEmpty())
        return false;

    auto* root = new juce::DynamicObject();

    juce::Array<juce::var> inputsArr;
    for (int i = 0; i < AudioEngine::NumInputs; ++i)
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty("device", engine.getInputDeviceName(i));
        obj->setProperty("muted", engine.isInputMuted(i));
        obj->setProperty("solo", engine.isInputSolo(i));

        juce::Array<juce::var> routes;
        for (int b = 0; b < AudioEngine::NumBuses; ++b)
            routes.add(engine.getRoute(i, b));
        obj->setProperty("routes", routes);

        const auto& dsp = const_cast<AudioEngine&>(engine).getInputDSPParams(i);
        obj->setProperty("gateEnabled", dsp.gateEnabled.load(std::memory_order_relaxed));
        obj->setProperty("gateThresholdDb", dsp.gateThresholdDb.load(std::memory_order_relaxed));
        obj->setProperty("eqEnabled", dsp.eqEnabled.load(std::memory_order_relaxed));
        obj->setProperty("eqLowGainDb", dsp.eqLowGainDb.load(std::memory_order_relaxed));
        obj->setProperty("eqMidGainDb", dsp.eqMidGainDb.load(std::memory_order_relaxed));
        obj->setProperty("eqHighGainDb", dsp.eqHighGainDb.load(std::memory_order_relaxed));
        obj->setProperty("compEnabled", dsp.compEnabled.load(std::memory_order_relaxed));
        obj->setProperty("compThresholdDb", dsp.compThresholdDb.load(std::memory_order_relaxed));
        obj->setProperty("compRatio", dsp.compRatio.load(std::memory_order_relaxed));
        obj->setProperty("compMakeupDb", dsp.compMakeupDb.load(std::memory_order_relaxed));
        obj->setProperty("echoEnabled", dsp.echoEnabled.load(std::memory_order_relaxed));
        obj->setProperty("echoTimeMs", dsp.echoTimeMs.load(std::memory_order_relaxed));
        obj->setProperty("echoFeedback", dsp.echoFeedback.load(std::memory_order_relaxed));
        obj->setProperty("echoMix", dsp.echoMix.load(std::memory_order_relaxed));
        obj->setProperty("reverbEnabled", dsp.reverbEnabled.load(std::memory_order_relaxed));
        obj->setProperty("reverbSize", dsp.reverbSize.load(std::memory_order_relaxed));
        obj->setProperty("reverbMix", dsp.reverbMix.load(std::memory_order_relaxed));
        obj->setProperty("gainDb", dsp.gainDb.load(std::memory_order_relaxed));

        inputsArr.add(juce::var(obj));
    }
    root->setProperty("inputs", inputsArr);

    juce::Array<juce::var> busesArr;
    for (int b = 0; b < AudioEngine::NumBuses; ++b)
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty("device", engine.getOutputDeviceName(b));
        obj->setProperty("muted", engine.isBusMuted(b));
        obj->setProperty("gainDb", engine.getBusGainDb(b));
        busesArr.add(juce::var(obj));
    }
    root->setProperty("buses", busesArr);

    const auto file = getProfilesDirectory().getChildFile(profileName + ".json");
    return file.replaceWithText(juce::JSON::toString(juce::var(root)));
}

bool ProfileManager::loadProfile(AudioEngine& engine, const juce::String& profileName)
{
    const auto file = getProfilesDirectory().getChildFile(profileName + ".json");
    if (!file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(file);
    if (!parsed.isObject())
        return false;

    engine.refreshDeviceList();

    if (const auto* inputsArr = parsed.getProperty("inputs", {}).getArray())
    {
        for (int i = 0; i < juce::jmin(AudioEngine::NumInputs, inputsArr->size()); ++i)
        {
            const auto& v = (*inputsArr)[i];
            engine.setInputDevice(i, v.getProperty("device", "").toString());
            engine.setInputMuted(i, static_cast<bool>(v.getProperty("muted", false)));
            engine.setInputSolo(i, static_cast<bool>(v.getProperty("solo", false)));

            if (const auto* routes = v.getProperty("routes", {}).getArray())
            {
                for (int b = 0; b < juce::jmin(AudioEngine::NumBuses, routes->size()); ++b)
                    engine.setRoute(i, b, static_cast<bool>((*routes)[b]));
            }

            auto& dsp = engine.getInputDSPParams(i);
            dsp.gateEnabled.store(static_cast<bool>(v.getProperty("gateEnabled", false)), std::memory_order_relaxed);
            dsp.gateThresholdDb.store(static_cast<float>(v.getProperty("gateThresholdDb", -42.0)), std::memory_order_relaxed);
            dsp.eqEnabled.store(static_cast<bool>(v.getProperty("eqEnabled", false)), std::memory_order_relaxed);
            dsp.eqLowGainDb.store(static_cast<float>(v.getProperty("eqLowGainDb", 0.0)), std::memory_order_relaxed);
            dsp.eqMidGainDb.store(static_cast<float>(v.getProperty("eqMidGainDb", 0.0)), std::memory_order_relaxed);
            dsp.eqHighGainDb.store(static_cast<float>(v.getProperty("eqHighGainDb", 0.0)), std::memory_order_relaxed);
            dsp.compEnabled.store(static_cast<bool>(v.getProperty("compEnabled", false)), std::memory_order_relaxed);
            dsp.compThresholdDb.store(static_cast<float>(v.getProperty("compThresholdDb", -18.0)), std::memory_order_relaxed);
            dsp.compRatio.store(static_cast<float>(v.getProperty("compRatio", 4.0)), std::memory_order_relaxed);
            dsp.compMakeupDb.store(static_cast<float>(v.getProperty("compMakeupDb", 0.0)), std::memory_order_relaxed);
            dsp.echoEnabled.store(static_cast<bool>(v.getProperty("echoEnabled", false)), std::memory_order_relaxed);
            dsp.echoTimeMs.store(static_cast<float>(v.getProperty("echoTimeMs", 240.0)), std::memory_order_relaxed);
            dsp.echoFeedback.store(static_cast<float>(v.getProperty("echoFeedback", 0.35)), std::memory_order_relaxed);
            dsp.echoMix.store(static_cast<float>(v.getProperty("echoMix", 0.25)), std::memory_order_relaxed);
            dsp.reverbEnabled.store(static_cast<bool>(v.getProperty("reverbEnabled", false)), std::memory_order_relaxed);
            dsp.reverbSize.store(static_cast<float>(v.getProperty("reverbSize", 0.55)), std::memory_order_relaxed);
            dsp.reverbMix.store(static_cast<float>(v.getProperty("reverbMix", 0.28)), std::memory_order_relaxed);
            dsp.gainDb.store(static_cast<float>(v.getProperty("gainDb", 0.0)), std::memory_order_relaxed);
        }
    }

    if (const auto* busesArr = parsed.getProperty("buses", {}).getArray())
    {
        for (int b = 0; b < juce::jmin(AudioEngine::NumBuses, busesArr->size()); ++b)
        {
            const auto& v = (*busesArr)[b];
            engine.setOutputDevice(b, v.getProperty("device", "").toString());
            engine.setBusMuted(b, static_cast<bool>(v.getProperty("muted", false)));
            engine.setBusGainDb(b, static_cast<float>(v.getProperty("gainDb", 0.0)));
        }
    }

    return true;
}
