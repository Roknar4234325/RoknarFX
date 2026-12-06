#include "VstHostManager.h"

VstHostManager::VstHostManager()
{
    formatManager.addFormat(new juce::VST3PluginFormat());
    loadCache();
}

VstHostManager::~VstHostManager()
{
    stopScan.store(true, std::memory_order_relaxed);
    if (scanThread.joinable())
        scanThread.join();
    saveCache();
}

juce::File VstHostManager::getCacheFile() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("RoknarFX");
    if (!dir.exists())
        dir.createDirectory();
    return dir.getChildFile("vst3_cache.xml");
}

void VstHostManager::loadCache()
{
    auto file = getCacheFile();
    if (file.existsAsFile())
    {
        if (auto xml = juce::XmlDocument::parse(file))
            knownPlugins.recreateFromXml(*xml);
    }
}

void VstHostManager::saveCache() const
{
    if (auto xml = knownPlugins.createXml())
        xml->writeTo(getCacheFile());
}

static void collectVst3Entries(const juce::File& dir, juce::Array<juce::File>& out)
{
    if (!dir.isDirectory())
        return;

    for (const auto& entry : dir.findChildFiles(juce::File::findFilesAndDirectories, false, "*"))
    {
        if (entry.getFileExtension().equalsIgnoreCase(".vst3"))
            out.add(entry);
        else if (entry.isDirectory())
            collectVst3Entries(entry, out);
    }
}

juce::Array<juce::File> VstHostManager::listInstalledVst3Files() const
{
    juce::Array<juce::File> results;
    if (formatManager.getNumFormats() == 0)
        return results;

    auto* format = formatManager.getFormat(0);
    const auto searchPath = format->getDefaultLocationsToSearch();
    for (int i = 0; i < searchPath.getNumPaths(); ++i)
        collectVst3Entries(searchPath[i], results);

    std::sort(results.begin(), results.end(), [](const juce::File& a, const juce::File& b)
    {
        return a.getFileNameWithoutExtension().compareIgnoreCase(b.getFileNameWithoutExtension()) < 0;
    });
    return results;
}

juce::Array<juce::PluginDescription> VstHostManager::discoverTypesInFile(const juce::File& vst3File)
{
    juce::Array<juce::PluginDescription> result;
    if (formatManager.getNumFormats() == 0)
        return result;

    const juce::String path = vst3File.getFullPathName();
    for (const auto& d : knownPlugins.getTypes())
    {
        if (d.fileOrIdentifier == path)
            result.add(d);
    }
    if (!result.isEmpty())
        return result;

    auto* format = formatManager.getFormat(0);
    juce::OwnedArray<juce::PluginDescription> foundTypes;
    format->findAllTypesForFile(foundTypes, path);
    for (auto* d : foundTypes)
    {
        knownPlugins.addType(*d);
        result.add(*d);
    }
    if (!result.isEmpty())
        saveCache();

    return result;
}

int VstHostManager::scanDefaultVst3Folders()
{
    if (formatManager.getNumFormats() == 0)
        return 0;

    auto* format = formatManager.getFormat(0);
    juce::FileSearchPath searchPath = format->getDefaultLocationsToSearch();

    juce::PluginDirectoryScanner scanner(knownPlugins, *format, searchPath, true, juce::File());
    juce::String pluginName;
    while (!stopScan.load(std::memory_order_relaxed) && scanner.scanNextFile(true, pluginName))
    {
    }

    saveCache();
    return knownPlugins.getNumTypes();
}

void VstHostManager::scanDefaultVst3FoldersAsync(std::function<void(int)> onFinished)
{
    if (scanning.exchange(true, std::memory_order_acq_rel))
        return;

    if (scanThread.joinable())
        scanThread.join();

    scanThread = std::thread([this, cb = std::move(onFinished)]() mutable
    {
        const int total = scanDefaultVst3Folders();
        scanning.store(false, std::memory_order_release);

        if (cb && !stopScan.load(std::memory_order_relaxed))
        {
            juce::MessageManager::callAsync([callback = std::move(cb), total]
            {
                callback(total);
            });
        }
    });
}

std::unique_ptr<juce::AudioPluginInstance> VstHostManager::loadPlugin(
    const juce::String& fileOrIdentifier,
    double sampleRate,
    int blockSize,
    juce::String& outError)
{
    if (fileOrIdentifier.isEmpty() || formatManager.getNumFormats() == 0)
    {
        outError = "No plugin specified";
        return nullptr;
    }

    auto* format = formatManager.getFormat(0);
    juce::PluginDescription desc;
    bool found = false;

    for (const auto& d : knownPlugins.getTypes())
    {
        if (d.createIdentifierString() == fileOrIdentifier
            || d.fileOrIdentifier == fileOrIdentifier
            || d.name == fileOrIdentifier)
        {
            desc = d;
            found = true;
            break;
        }
    }

    if (!found)
    {
        juce::OwnedArray<juce::PluginDescription> types;
        format->findAllTypesForFile(types, fileOrIdentifier);
        if (types.isEmpty())
        {
            outError = "No valid VST3 plugin found in: " + fileOrIdentifier;
            return nullptr;
        }
        desc = *types.getFirst();
        knownPlugins.addType(desc);
        saveCache();
    }

    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int bs = juce::jmax(2048, blockSize);

    auto instance = formatManager.createPluginInstance(desc, sr, bs, outError);
    if (instance != nullptr)
    {
        instance->disableNonMainBuses();

        auto tryLayout = [&](juce::AudioChannelSet inSet, juce::AudioChannelSet outSet)
        {
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add(inSet);
            layout.outputBuses.add(outSet);
            if (instance->checkBusesLayoutSupported(layout))
            {
                instance->setBusesLayout(layout);
                return true;
            }
            return false;
        };

        if (!tryLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()))
        {
            if (!tryLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()))
                tryLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono());
        }

        instance->setRateAndBufferSizeDetails(sr, bs);
        instance->prepareToPlay(sr, bs);
        instance->setNonRealtime(false);
        instance->suspendProcessing(false);
    }

    return instance;
}
