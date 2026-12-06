#include "AudioEngine.h"

AudioEngine::InputStrip::InputStrip()
{
    for (auto& r : routeToBus)
        r.store(false, std::memory_order_relaxed);
    routeToBus[0].store(true, std::memory_order_relaxed); // Default route to A1
    workBuffer.setSize(2, 4096);
    vstBuffer.setSize(8, 4096);
}

void AudioEngine::InputStrip::audioDeviceAboutToStart(juce::AudioIODevice* dev)
{
    const double sr = dev->getCurrentSampleRate();
    const int bs = dev->getCurrentBufferSizeSamples();
    const int prepBs = juce::jmax(2048, bs);
    sampleRate.store(sr, std::memory_order_relaxed);
    workBuffer.setSize(2, juce::jmax(4096, bs), false, true, true);
    vstBuffer.setSize(8, juce::jmax(4096, bs), false, true, true);
    dsp.prepare(sr, juce::jmax(512, bs), 2);

    const juce::ScopedLock sl(vstLock);
    for (auto& slot : vstSlots)
    {
        if (slot.plugin != nullptr)
        {
            slot.plugin->setRateAndBufferSizeDetails(sr, prepBs);
            slot.plugin->prepareToPlay(sr, prepBs);
            slot.plugin->suspendProcessing(false);
        }
    }
}

void AudioEngine::InputStrip::audioDeviceStopped()
{
    dsp.reset();
}

void AudioEngine::InputStrip::audioDeviceIOCallbackWithContext(
    const float* const* inputChannelData,
    int numInputChannels,
    float* const* /*outputChannelData*/,
    int /*numOutputChannels*/,
    int numSamples,
    const juce::AudioIODeviceCallbackContext& /*context*/)
{
    if (numSamples <= 0 || numInputChannels <= 0 || inputChannelData == nullptr)
        return;

    if (workBuffer.getNumSamples() < numSamples)
        return;

    // Copy input to stereo workBuffer
    if (inputChannelData[0] != nullptr)
        workBuffer.copyFrom(0, 0, inputChannelData[0], numSamples);
    else
        workBuffer.clear(0, 0, numSamples);

    if (numInputChannels > 1 && inputChannelData[1] != nullptr)
        workBuffer.copyFrom(1, 0, inputChannelData[1], numSamples);
    else
        workBuffer.copyFrom(1, 0, workBuffer.getReadPointer(0), numSamples);

    const bool anySolo = engine->isAnySoloActive();
    const bool isMuted = muted.load(std::memory_order_relaxed);
    const bool isSoloed = soloed.load(std::memory_order_relaxed);
    const bool effectiveMute = isMuted || (anySolo && !isSoloed);

    juce::AudioBuffer<float> slice(workBuffer.getArrayOfWritePointers(), 2, numSamples);

    {
        const juce::ScopedTryLock tryVst(vstLock);
        if (tryVst.isLocked() && vstBuffer.getNumSamples() >= numSamples)
        {
            for (auto& slot : vstSlots)
            {
                if (slot.plugin != nullptr && !slot.bypassed.load(std::memory_order_relaxed))
                {
                    const int inCh = slot.plugin->getTotalNumInputChannels();
                    const int outCh = slot.plugin->getTotalNumOutputChannels();
                    const int needCh = juce::jlimit(1, vstBuffer.getNumChannels(), juce::jmax(inCh, outCh));

                    vstBuffer.copyFrom(0, 0, workBuffer.getReadPointer(0), numSamples);
                    if (needCh > 1)
                        vstBuffer.copyFrom(1, 0, workBuffer.getReadPointer(1), numSamples);
                    for (int c = 2; c < needCh; ++c)
                        vstBuffer.clear(c, 0, numSamples);

                    dummyMidi.clear();
                    juce::AudioBuffer<float> vstSlice(vstBuffer.getArrayOfWritePointers(), needCh, numSamples);
                    slot.plugin->processBlock(vstSlice, dummyMidi);

                    workBuffer.copyFrom(0, 0, vstBuffer.getReadPointer(0), numSamples);
                    if (outCh == 1 || needCh == 1)
                        workBuffer.copyFrom(1, 0, vstBuffer.getReadPointer(0), numSamples);
                    else
                        workBuffer.copyFrom(1, 0, vstBuffer.getReadPointer(1), numSamples);
                }
            }
        }
    }

    dsp.process(slice, effectiveMute);

    const float* left = slice.getReadPointer(0);
    const float* right = slice.getReadPointer(1);

    for (int b = 0; b < NumBuses; ++b)
    {
        if (routeToBus[b].load(std::memory_order_relaxed) && engine->buses[b].device != nullptr)
        {
            engine->matrixFifos[index][b].push(left, right, numSamples);
        }
    }
}

void AudioEngine::OutputBus::audioDeviceAboutToStart(juce::AudioIODevice* dev)
{
    const double sr = dev->getCurrentSampleRate();
    const int bs = dev->getCurrentBufferSizeSamples();
    sampleRate.store(sr, std::memory_order_relaxed);
    mixBuffer.setSize(2, juce::jmax(4096, bs), false, true, true);
    smoothedGain.reset(sr, 0.02);
    smoothedGain.setCurrentAndTargetValue(1.0f);
}

void AudioEngine::OutputBus::audioDeviceStopped()
{
    peakL.store(0.0f, std::memory_order_relaxed);
    peakR.store(0.0f, std::memory_order_relaxed);
}

void AudioEngine::OutputBus::audioDeviceIOCallbackWithContext(
    const float* const* /*inputChannelData*/,
    int /*numInputChannels*/,
    float* const* outputChannelData,
    int numOutputChannels,
    int numSamples,
    const juce::AudioIODeviceCallbackContext& /*context*/)
{
    if (numOutputChannels <= 0 || outputChannelData == nullptr || numSamples <= 0)
        return;

    for (int c = 0; c < numOutputChannels; ++c)
    {
        if (outputChannelData[c] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[c], numSamples);
    }

    if (mixBuffer.getNumSamples() < numSamples)
        return;

    mixBuffer.clear(0, numSamples);
    float* mixL = mixBuffer.getWritePointer(0);
    float* mixR = mixBuffer.getWritePointer(1);

    for (int i = 0; i < NumInputs; ++i)
    {
        if (engine->inputs[i].device != nullptr &&
            engine->inputs[i].routeToBus[index].load(std::memory_order_relaxed))
        {
            engine->matrixFifos[i][index].popAdd(mixL, mixR, numSamples);
        }
    }

    // Apply master bus gain & mute
    float targetGain = 0.0f;
    if (!muted.load(std::memory_order_relaxed))
    {
        const float db = gainDb.load(std::memory_order_relaxed);
        targetGain = (db <= -59.5f) ? 0.0f : juce::Decibels::decibelsToGain(db);
    }
    smoothedGain.setTargetValue(targetGain);

    float maxL = 0.0f;
    float maxR = 0.0f;
    for (int s = 0; s < numSamples; ++s)
    {
        const float g = smoothedGain.getNextValue();
        const float l = juce::jlimit(-1.0f, 1.0f, mixL[s] * g);
        const float r = juce::jlimit(-1.0f, 1.0f, mixR[s] * g);
        mixL[s] = l;
        mixR[s] = r;
        maxL = juce::jmax(maxL, std::abs(l));
        maxR = juce::jmax(maxR, std::abs(r));
    }

    float prevL = peakL.load(std::memory_order_relaxed);
    if (maxL > prevL) peakL.store(maxL, std::memory_order_relaxed);
    float prevR = peakR.load(std::memory_order_relaxed);
    if (maxR > prevR) peakR.store(maxR, std::memory_order_relaxed);

    if (outputChannelData[0] != nullptr)
        juce::FloatVectorOperations::copy(outputChannelData[0], mixL, numSamples);
    if (numOutputChannels > 1 && outputChannelData[1] != nullptr)
        juce::FloatVectorOperations::copy(outputChannelData[1], mixR, numSamples);
}

// ============================================================================
// AudioEngine
// ============================================================================

AudioEngine::AudioEngine()
{
    deviceType.reset(juce::AudioIODeviceType::createAudioIODeviceType_WASAPI(
        juce::WASAPIDeviceMode::shared));

    for (int i = 0; i < NumInputs; ++i)
    {
        inputs[i].engine = this;
        inputs[i].index = i;
    }
    for (int b = 0; b < NumBuses; ++b)
    {
        buses[b].engine = this;
        buses[b].index = b;
    }

    refreshDeviceList();
}

AudioEngine::~AudioEngine()
{
    closeAllVstEditors();
    for (auto& inp : inputs)
    {
        if (inp.device != nullptr)
        {
            inp.device->stop();
            inp.device->close();
            inp.device.reset();
        }
    }
    for (auto& bus : buses)
    {
        if (bus.device != nullptr)
        {
            bus.device->stop();
            bus.device->close();
            bus.device.reset();
        }
    }
}

void AudioEngine::refreshDeviceList()
{
    if (deviceType == nullptr)
        return;

    deviceType->scanForDevices();
    inputDeviceNames = deviceType->getDeviceNames(true);
    outputDeviceNames = deviceType->getDeviceNames(false);
}

juce::StringArray AudioEngine::getInputDeviceNames() const { return inputDeviceNames; }
juce::StringArray AudioEngine::getOutputDeviceNames() const { return outputDeviceNames; }

bool AudioEngine::setInputDevice(int inputIdx, const juce::String& deviceName)
{
    if (inputIdx < 0 || inputIdx >= NumInputs || deviceType == nullptr)
        return false;

    auto& strip = inputs[inputIdx];
    if (strip.device != nullptr)
    {
        strip.device->stop();
        strip.device->close();
        strip.device.reset();
    }
    strip.deviceName = {};

    for (int b = 0; b < NumBuses; ++b)
        matrixFifos[inputIdx][b].reset();

    if (deviceName.isEmpty() || deviceName == "None")
        return true;

    std::unique_ptr<juce::AudioIODevice> dev(deviceType->createDevice({}, deviceName));
    if (dev == nullptr)
        return false;

    auto rates = dev->getAvailableSampleRates();
    double targetRate = rates.contains(48000.0) ? 48000.0 : (rates.isEmpty() ? 48000.0 : rates[0]);
    int bufSize = dev->getDefaultBufferSize();
    if (bufSize <= 0) bufSize = 480;

    juce::BigInteger inChans;
    inChans.setRange(0, juce::jmin(2, dev->getInputChannelNames().size()), true);
    if (inChans.isZero())
        inChans.setBit(0);

    const juce::String err = dev->open(inChans, {}, targetRate, bufSize);
    if (err.isNotEmpty())
        return false;

    strip.device = std::move(dev);
    strip.deviceName = deviceName;
    strip.device->start(&strip);
    return true;
}

bool AudioEngine::setOutputDevice(int busIdx, const juce::String& deviceName)
{
    if (busIdx < 0 || busIdx >= NumBuses || deviceType == nullptr)
        return false;

    auto& bus = buses[busIdx];
    if (bus.device != nullptr)
    {
        bus.device->stop();
        bus.device->close();
        bus.device.reset();
    }
    bus.deviceName = {};

    for (int i = 0; i < NumInputs; ++i)
        matrixFifos[i][busIdx].reset();

    if (deviceName.isEmpty() || deviceName == "None")
        return true;

    std::unique_ptr<juce::AudioIODevice> dev(deviceType->createDevice(deviceName, {}));
    if (dev == nullptr)
        return false;

    auto rates = dev->getAvailableSampleRates();
    double targetRate = rates.contains(48000.0) ? 48000.0 : (rates.isEmpty() ? 48000.0 : rates[0]);
    int bufSize = dev->getDefaultBufferSize();
    if (bufSize <= 0) bufSize = 480;

    juce::BigInteger outChans;
    outChans.setRange(0, juce::jmin(2, dev->getOutputChannelNames().size()), true);
    if (outChans.isZero())
        outChans.setBit(0);

    const juce::String err = dev->open({}, outChans, targetRate, bufSize);
    if (err.isNotEmpty())
        return false;

    bus.device = std::move(dev);
    bus.deviceName = deviceName;
    bus.device->start(&bus);
    return true;
}

juce::String AudioEngine::getInputDeviceName(int inputIdx) const
{
    return (inputIdx >= 0 && inputIdx < NumInputs) ? inputs[inputIdx].deviceName : juce::String();
}

juce::String AudioEngine::getOutputDeviceName(int busIdx) const
{
    return (busIdx >= 0 && busIdx < NumBuses) ? buses[busIdx].deviceName : juce::String();
}

void AudioEngine::setInputMuted(int inputIdx, bool mute)
{
    if (inputIdx >= 0 && inputIdx < NumInputs)
        inputs[inputIdx].muted.store(mute, std::memory_order_relaxed);
}

bool AudioEngine::isInputMuted(int inputIdx) const
{
    return (inputIdx >= 0 && inputIdx < NumInputs) ? inputs[inputIdx].muted.load(std::memory_order_relaxed) : false;
}

void AudioEngine::setInputSolo(int inputIdx, bool solo)
{
    if (inputIdx >= 0 && inputIdx < NumInputs)
        inputs[inputIdx].soloed.store(solo, std::memory_order_relaxed);
}

bool AudioEngine::isInputSolo(int inputIdx) const
{
    return (inputIdx >= 0 && inputIdx < NumInputs) ? inputs[inputIdx].soloed.load(std::memory_order_relaxed) : false;
}

void AudioEngine::setRoute(int inputIdx, int busIdx, bool enabled)
{
    if (inputIdx >= 0 && inputIdx < NumInputs && busIdx >= 0 && busIdx < NumBuses)
        inputs[inputIdx].routeToBus[busIdx].store(enabled, std::memory_order_relaxed);
}

bool AudioEngine::getRoute(int inputIdx, int busIdx) const
{
    if (inputIdx >= 0 && inputIdx < NumInputs && busIdx >= 0 && busIdx < NumBuses)
        return inputs[inputIdx].routeToBus[busIdx].load(std::memory_order_relaxed);
    return false;
}

DSPParams& AudioEngine::getInputDSPParams(int inputIdx)
{
    return inputs[juce::jlimit(0, NumInputs - 1, inputIdx)].dsp.params;
}

float AudioEngine::consumeInputPeakL(int inputIdx)
{
    return (inputIdx >= 0 && inputIdx < NumInputs) ? inputs[inputIdx].dsp.consumePeakL() : 0.0f;
}

float AudioEngine::consumeInputPeakR(int inputIdx)
{
    return (inputIdx >= 0 && inputIdx < NumInputs) ? inputs[inputIdx].dsp.consumePeakR() : 0.0f;
}

void AudioEngine::setBusMuted(int busIdx, bool mute)
{
    if (busIdx >= 0 && busIdx < NumBuses)
        buses[busIdx].muted.store(mute, std::memory_order_relaxed);
}

bool AudioEngine::isBusMuted(int busIdx) const
{
    return (busIdx >= 0 && busIdx < NumBuses) ? buses[busIdx].muted.load(std::memory_order_relaxed) : false;
}

void AudioEngine::setBusGainDb(int busIdx, float db)
{
    if (busIdx >= 0 && busIdx < NumBuses)
        buses[busIdx].gainDb.store(db, std::memory_order_relaxed);
}

float AudioEngine::getBusGainDb(int busIdx) const
{
    return (busIdx >= 0 && busIdx < NumBuses) ? buses[busIdx].gainDb.load(std::memory_order_relaxed) : 0.0f;
}

float AudioEngine::consumeBusPeakL(int busIdx)
{
    return (busIdx >= 0 && busIdx < NumBuses) ? buses[busIdx].peakL.exchange(0.0f, std::memory_order_relaxed) : 0.0f;
}

float AudioEngine::consumeBusPeakR(int busIdx)
{
    return (busIdx >= 0 && busIdx < NumBuses) ? buses[busIdx].peakR.exchange(0.0f, std::memory_order_relaxed) : 0.0f;
}

double AudioEngine::getInputSampleRate(int inputIdx) const
{
    return (inputIdx >= 0 && inputIdx < NumInputs) ? inputs[inputIdx].sampleRate.load(std::memory_order_relaxed) : 48000.0;
}

double AudioEngine::getBusSampleRate(int busIdx) const
{
    return (busIdx >= 0 && busIdx < NumBuses) ? buses[busIdx].sampleRate.load(std::memory_order_relaxed) : 48000.0;
}

bool AudioEngine::isAnySoloActive() const noexcept
{
    for (const auto& inp : inputs)
        if (inp.soloed.load(std::memory_order_relaxed))
            return true;
    return false;
}

bool AudioEngine::loadInputVst(int inputIdx, int slotIdx, const juce::String& fileOrIdentifier, juce::String& outError)
{
    if (inputIdx < 0 || inputIdx >= NumInputs || slotIdx < 0 || slotIdx >= NumVstSlots)
        return false;

    auto& strip = inputs[inputIdx];
    const double sr = strip.sampleRate.load(std::memory_order_relaxed);
    const int bs = strip.device != nullptr ? strip.device->getCurrentBufferSizeSamples() : 512;

    auto instance = vstHost.loadPlugin(fileOrIdentifier, sr, bs, outError);
    if (instance == nullptr)
        return false;

    const juce::String name = instance->getName();
    std::unique_ptr<juce::AudioPluginInstance> oldPlugin;

    {
        auto& slot = strip.vstSlots[slotIdx];
        slot.editorWindow.reset();

        const juce::ScopedLock sl(strip.vstLock);
        oldPlugin = std::move(slot.plugin);
        slot.plugin = std::move(instance);
        slot.fileOrIdentifier = fileOrIdentifier;
        slot.pluginName = name;
        slot.bypassed.store(false, std::memory_order_relaxed);
    }

    return true;
}

void AudioEngine::unloadInputVst(int inputIdx, int slotIdx)
{
    if (inputIdx < 0 || inputIdx >= NumInputs || slotIdx < 0 || slotIdx >= NumVstSlots)
        return;

    auto& strip = inputs[inputIdx];
    auto& slot = strip.vstSlots[slotIdx];
    slot.editorWindow.reset();

    std::unique_ptr<juce::AudioPluginInstance> oldPlugin;
    {
        const juce::ScopedLock sl(strip.vstLock);
        oldPlugin = std::move(slot.plugin);
        slot.fileOrIdentifier.clear();
        slot.pluginName.clear();
        slot.bypassed.store(false, std::memory_order_relaxed);
    }
}

void AudioEngine::setInputVstBypassed(int inputIdx, int slotIdx, bool bypass)
{
    if (inputIdx >= 0 && inputIdx < NumInputs && slotIdx >= 0 && slotIdx < NumVstSlots)
        inputs[inputIdx].vstSlots[slotIdx].bypassed.store(bypass, std::memory_order_relaxed);
}

bool AudioEngine::isInputVstBypassed(int inputIdx, int slotIdx) const
{
    if (inputIdx >= 0 && inputIdx < NumInputs && slotIdx >= 0 && slotIdx < NumVstSlots)
        return inputs[inputIdx].vstSlots[slotIdx].bypassed.load(std::memory_order_relaxed);
    return false;
}

juce::String AudioEngine::getInputVstName(int inputIdx, int slotIdx) const
{
    if (inputIdx >= 0 && inputIdx < NumInputs && slotIdx >= 0 && slotIdx < NumVstSlots)
        return inputs[inputIdx].vstSlots[slotIdx].pluginName;
    return {};
}

juce::String AudioEngine::getInputVstFile(int inputIdx, int slotIdx) const
{
    if (inputIdx >= 0 && inputIdx < NumInputs && slotIdx >= 0 && slotIdx < NumVstSlots)
        return inputs[inputIdx].vstSlots[slotIdx].fileOrIdentifier;
    return {};
}

bool AudioEngine::hasInputVst(int inputIdx, int slotIdx) const
{
    if (inputIdx >= 0 && inputIdx < NumInputs && slotIdx >= 0 && slotIdx < NumVstSlots)
        return inputs[inputIdx].vstSlots[slotIdx].plugin != nullptr;
    return false;
}

void AudioEngine::openInputVstEditor(int inputIdx, int slotIdx)
{
    if (inputIdx < 0 || inputIdx >= NumInputs || slotIdx < 0 || slotIdx >= NumVstSlots)
        return;

    auto& slot = inputs[inputIdx].vstSlots[slotIdx];
    if (slot.plugin == nullptr)
        return;

    if (slot.editorWindow != nullptr)
    {
        slot.editorWindow->toFront(true);
        return;
    }

    if (auto* editor = slot.plugin->createEditorIfNeeded())
    {
        const juce::String title = "IN " + juce::String(inputIdx + 1) + " - " + slot.pluginName;
        slot.editorWindow = std::make_unique<PluginEditorWindow>(
            title, editor, [this, inputIdx, slotIdx]
            {
                if (inputIdx >= 0 && inputIdx < NumInputs && slotIdx >= 0 && slotIdx < NumVstSlots)
                    inputs[inputIdx].vstSlots[slotIdx].editorWindow.reset();
            });
    }
}

void AudioEngine::closeAllVstEditors()
{
    for (auto& inp : inputs)
        for (auto& slot : inp.vstSlots)
            slot.editorWindow.reset();
}

juce::String AudioEngine::getInputVstStateBase64(int inputIdx, int slotIdx) const
{
    if (inputIdx < 0 || inputIdx >= NumInputs || slotIdx < 0 || slotIdx >= NumVstSlots)
        return {};

    const auto& slot = inputs[inputIdx].vstSlots[slotIdx];
    if (slot.plugin == nullptr)
        return {};

    juce::MemoryBlock mem;
    slot.plugin->getStateInformation(mem);
    return mem.toBase64Encoding();
}

void AudioEngine::setInputVstStateBase64(int inputIdx, int slotIdx, const juce::String& base64)
{
    if (inputIdx < 0 || inputIdx >= NumInputs || slotIdx < 0 || slotIdx >= NumVstSlots || base64.isEmpty())
        return;

    auto& slot = inputs[inputIdx].vstSlots[slotIdx];
    if (slot.plugin == nullptr)
        return;

    juce::MemoryBlock mem;
    if (mem.fromBase64Encoding(base64))
        slot.plugin->setStateInformation(mem.getData(), static_cast<int>(mem.getSize()));
}
