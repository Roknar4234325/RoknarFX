#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <rnnoise.h>
#include <array>
#include <atomic>

struct DSPParams
{
    std::atomic<bool>  gateEnabled     { false };
    std::atomic<float> gateThresholdDb { -42.0f };

    std::atomic<bool>  eqEnabled       { false };
    std::atomic<float> eqLowGainDb     { 0.0f };
    std::atomic<float> eqMidGainDb     { 0.0f };
    std::atomic<float> eqHighGainDb    { 0.0f };

    std::atomic<bool>  compEnabled     { false };
    std::atomic<float> compThresholdDb { -18.0f };
    std::atomic<float> compRatio       { 4.0f };
    std::atomic<float> compMakeupDb    { 0.0f };

    std::atomic<bool>  echoEnabled     { false };
    std::atomic<float> echoTimeMs      { 240.0f };
    std::atomic<float> echoFeedback    { 0.35f };
    std::atomic<float> echoMix         { 0.25f };

    std::atomic<bool>  reverbEnabled   { false };
    std::atomic<float> reverbSize      { 0.55f };
    std::atomic<float> reverbMix       { 0.28f };

    std::atomic<float> gainDb          { 0.0f };
};

class ChannelDSP
{
public:
    ChannelDSP() = default;
    ~ChannelDSP();

    void prepare(double sampleRate, int maxBlockSize, int numChannels = 2);
    void reset();
    void process(juce::AudioBuffer<float>& buffer, bool isMuted);

    DSPParams params;

    float consumePeakL() noexcept { return peakL.exchange(0.0f, std::memory_order_relaxed); }
    float consumePeakR() noexcept { return peakR.exchange(0.0f, std::memory_order_relaxed); }

private:
    using StereoIIR = juce::dsp::ProcessorDuplicator<
        juce::dsp::IIR::Filter<float>,
        juce::dsp::IIR::Coefficients<float>>;

    void updateEQCoefficients();
    void updateCompressor();
    void processEcho(juce::AudioBuffer<float>& buffer);
    void updateReverb();

    double currentSampleRate = 48000.0;
    int currentNumChannels = 2;

    // Gate state
    float gateEnvelope = 0.0f;
    float gateGain = 0.0f;
    float gateAttackCoeff = 0.0f;
    float gateReleaseCoeff = 0.0f;
    float gateDetectAttackCoeff = 0.0f;
    float gateDetectReleaseCoeff = 0.0f;
    int   gateHoldSamples = 0;
    int   gateHoldCounter = 0;
    bool  gateIsOpen = false;
    // Sidechain 1-pole HPF (~90 Hz) for gate detector to ignore fan/desk rumble
    float gateHpfPrevIn = 0.0f;
    float gateHpfPrevOut = 0.0f;
    float gateHpfCoeff = 0.988f;

    // 3-band EQ
    StereoIIR lowShelf;
    StereoIIR midPeak;
    StereoIIR highShelf;
    float lastLowDb  = 0.0f;
    float lastMidDb  = 0.0f;
    float lastHighDb = 0.0f;

    // Compressor
    juce::dsp::Compressor<float> compressor;
    float lastCompThresh = -18.0f;
    float lastCompRatio  = 4.0f;

    // Stereo Echo (Delay)
    std::vector<float> echoBufL;
    std::vector<float> echoBufR;
    int echoWritePos = 0;
    float echoLpL = 0.0f;
    float echoLpR = 0.0f;
    float echoLpCoeff = 0.55f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedEchoSamples;

    // Reverb
    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;
    float lastReverbSize = -1.0f;
    float lastReverbMix  = -1.0f;

    // RNNoise Neural Noise Suppression (480-sample frames @ 48 kHz)
    static constexpr int rnnFrameSize = 480;
    std::array<DenoiseState*, 2> rnnState { nullptr, nullptr };
    std::array<std::array<float, rnnFrameSize>, 2> rnnInBuf {};
    std::array<std::array<float, rnnFrameSize>, 2> rnnOutBuf {};
    int rnnPos = 0;

    void processRNNoise(juce::AudioBuffer<float>& buffer);

    // Output gain smoothing
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedGain;

    // Peak meters
    std::atomic<float> peakL { 0.0f };
    std::atomic<float> peakR { 0.0f };
};
