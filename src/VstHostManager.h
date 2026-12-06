#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <thread>

class PluginEditorWindow : public juce::DocumentWindow
{
public:
    PluginEditorWindow(const juce::String& title,
                       juce::AudioProcessorEditor* editor,
                       std::function<void()> onClose)
        : DocumentWindow(title, juce::Colour(0xff111216), DocumentWindow::closeButton),
          closeCallback(std::move(onClose))
    {
        setUsingNativeTitleBar(true);
        setContentOwned(editor, true);
        setResizable(editor->isResizable(), false);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
        toFront(true);
    }

    void closeButtonPressed() override
    {
        if (closeCallback)
            closeCallback();
    }

private:
    std::function<void()> closeCallback;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditorWindow)
};

class VstHostManager
{
public:
    VstHostManager();
    ~VstHostManager();

    juce::File getCacheFile() const;
    void loadCache();
    void saveCache() const;

    const juce::Array<juce::PluginDescription>& getKnownPlugins() const noexcept
    {
        return knownPlugins.getTypes();
    }

    juce::Array<juce::File> listInstalledVst3Files() const;
    juce::Array<juce::PluginDescription> discoverTypesInFile(const juce::File& vst3File);

    int scanDefaultVst3Folders();
    void scanDefaultVst3FoldersAsync(std::function<void(int)> onFinished);
    bool isScanning() const noexcept { return scanning.load(std::memory_order_relaxed); }

    std::unique_ptr<juce::AudioPluginInstance> loadPlugin(const juce::String& fileOrIdentifier,
                                                          double sampleRate,
                                                          int blockSize,
                                                          juce::String& outError);

private:
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    std::atomic<bool> scanning { false };
    std::atomic<bool> stopScan { false };
    std::thread scanThread;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VstHostManager)
};
