#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "ChannelDSP.h"
#include "VstHostManager.h"
#include <array>
#include <atomic>
#include <memory>

class LockFreeStereoFifo
{
public:
    static constexpr int Capacity = 8192;

    LockFreeStereoFifo() : fifo(Capacity)
    {
        buffer.setSize(2, Capacity);
        buffer.clear();
    }

    void reset()
    {
        fifo.reset();
        buffer.clear();
    }

    int getNumReady() const noexcept { return fifo.getNumReady(); }

    void push(const float* left, const float* right, int numSamples)
    {
        // Drop oldest if overflowing to keep latency bounded
        const int freeSpace = fifo.getFreeSpace();
        if (numSamples > freeSpace)
        {
            const int toDiscard = juce::jmin(fifo.getNumReady(), numSamples - freeSpace + 256);
            fifo.finishedRead(toDiscard);
        }

        int start1, size1, start2, size2;
        fifo.prepareToWrite(numSamples, start1, size1, start2, size2);
        if (size1 > 0)
        {
            buffer.copyFrom(0, start1, left, size1);
            buffer.copyFrom(1, start1, right, size1);
        }
        if (size2 > 0)
        {
            buffer.copyFrom(0, start2, left + size1, size2);
            buffer.copyFrom(1, start2, right + size1, size2);
        }
        fifo.finishedWrite(size1 + size2);
    }

    int popAdd(float* dstL, float* dstR, int numSamples)
    {
        const int ready = fifo.getNumReady();
        if (ready == 0)
            return 0;

        // Keep latency tight: if more than ~40ms (2048 samples @ 48k) queued, trim excess
        if (ready > 2048)
        {
            const int trim = ready - 1024;
            fifo.finishedRead(trim);
        }

        const int toRead = juce::jmin(numSamples, fifo.getNumReady());
        int start1, size1, start2, size2;
        fifo.prepareToRead(toRead, start1, size1, start2, size2);

        if (size1 > 0)
        {
            juce::FloatVectorOperations::add(dstL, buffer.getReadPointer(0, start1), size1);
            juce::FloatVectorOperations::add(dstR, buffer.getReadPointer(1, start1), size1);
        }
        if (size2 > 0)
        {
            juce::FloatVectorOperations::add(dstL + size1, buffer.getReadPointer(0, start2), size2);
            juce::FloatVectorOperations::add(dstR + size1, buffer.getReadPointer(1, start2), size2);
        }
        fifo.finishedRead(size1 + size2);
        return size1 + size2;
    }

private:
    juce::AbstractFifo fifo;
    juce::AudioBuffer<float> buffer;
};

class AudioEngine
{
public:
    static constexpr int NumInputs = 4;
    static constexpr int NumBuses  = 4;
    static constexpr int NumVstSlots = 2;

    AudioEngine();
    ~AudioEngine();

    void refreshDeviceList();
    juce::StringArray getInputDeviceNames() const;
    juce::StringArray getOutputDeviceNames() const;

    bool setInputDevice(int inputIdx, const juce::String& deviceName);
    bool setOutputDevice(int busIdx, const juce::String& deviceName);

    juce::String getInputDeviceName(int inputIdx) const;
    juce::String getOutputDeviceName(int busIdx) const;

    void setInputMuted(int inputIdx, bool mute);
    bool isInputMuted(int inputIdx) const;
    void setInputSolo(int inputIdx, bool solo);
    bool isInputSolo(int inputIdx) const;
    void setRoute(int inputIdx, int busIdx, bool enabled);
    bool getRoute(int inputIdx, int busIdx) const;

    DSPParams& getInputDSPParams(int inputIdx);
    float consumeInputPeakL(int inputIdx);
    float consumeInputPeakR(int inputIdx);

    void setBusMuted(int busIdx, bool mute);
    bool isBusMuted(int busIdx) const;
    void setBusGainDb(int busIdx, float db);
    float getBusGainDb(int busIdx) const;
    float consumeBusPeakL(int busIdx);
    float consumeBusPeakR(int busIdx);

    double getInputSampleRate(int inputIdx) const;
    double getBusSampleRate(int busIdx) const;

    VstHostManager& getVstHost() noexcept { return vstHost; }
    bool loadInputVst(int inputIdx, int slotIdx, const juce::String& fileOrIdentifier, juce::String& outError);
    void unloadInputVst(int inputIdx, int slotIdx);
    void setInputVstBypassed(int inputIdx, int slotIdx, bool bypass);
    bool isInputVstBypassed(int inputIdx, int slotIdx) const;
    juce::String getInputVstName(int inputIdx, int slotIdx) const;
    juce::String getInputVstFile(int inputIdx, int slotIdx) const;
    bool hasInputVst(int inputIdx, int slotIdx) const;
    void openInputVstEditor(int inputIdx, int slotIdx);
    void closeAllVstEditors();
    juce::String getInputVstStateBase64(int inputIdx, int slotIdx) const;
    void setInputVstStateBase64(int inputIdx, int slotIdx, const juce::String& base64);

private:
    struct VstSlot
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::String fileOrIdentifier;
        juce::String pluginName;
        std::atomic<bool> bypassed { false };
        std::unique_ptr<PluginEditorWindow> editorWindow;
    };
    struct InputStrip : public juce::AudioIODeviceCallback
    {
        AudioEngine* engine = nullptr;
        int index = 0;
        std::unique_ptr<juce::AudioIODevice> device;
        juce::String deviceName;
        std::atomic<double> sampleRate { 48000.0 };
        std::atomic<bool> muted { false };
        std::atomic<bool> soloed { false };
        std::array<std::atomic<bool>, NumBuses> routeToBus;
        ChannelDSP dsp;
        juce::AudioBuffer<float> workBuffer;
        juce::AudioBuffer<float> vstBuffer;
        std::array<VstSlot, NumVstSlots> vstSlots;
        juce::CriticalSection vstLock;
        juce::MidiBuffer dummyMidi;

        InputStrip();
        void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                              int numInputChannels,
                                              float* const* outputChannelData,
                                              int numOutputChannels,
                                              int numSamples,
                                              const juce::AudioIODeviceCallbackContext& context) override;
        void audioDeviceAboutToStart(juce::AudioIODevice* dev) override;
        void audioDeviceStopped() override;
    };

    struct OutputBus : public juce::AudioIODeviceCallback
    {
        AudioEngine* engine = nullptr;
        int index = 0;
        std::unique_ptr<juce::AudioIODevice> device;
        juce::String deviceName;
        std::atomic<double> sampleRate { 48000.0 };
        std::atomic<bool> muted { false };
        std::atomic<float> gainDb { 0.0f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedGain;
        std::atomic<float> peakL { 0.0f };
        std::atomic<float> peakR { 0.0f };
        juce::AudioBuffer<float> mixBuffer;

        void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                              int numInputChannels,
                                              float* const* outputChannelData,
                                              int numOutputChannels,
                                              int numSamples,
                                              const juce::AudioIODeviceCallbackContext& context) override;
        void audioDeviceAboutToStart(juce::AudioIODevice* dev) override;
        void audioDeviceStopped() override;
    };

    bool isAnySoloActive() const noexcept;

    std::unique_ptr<juce::AudioIODeviceType> deviceType;
    juce::StringArray inputDeviceNames;
    juce::StringArray outputDeviceNames;

    std::array<InputStrip, NumInputs> inputs;
    std::array<OutputBus, NumBuses> buses;
    std::array<std::array<LockFreeStereoFifo, NumBuses>, NumInputs> matrixFifos;
    VstHostManager vstHost;
};
