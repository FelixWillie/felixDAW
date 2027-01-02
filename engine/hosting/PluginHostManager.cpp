#include "PluginHostManager.h"

namespace felix {

PluginHostManager::PluginHostManager() {
    juce::addDefaultFormatsToManager(formatManager_);
    loadCachedPluginList();
}

PluginHostManager::~PluginHostManager() {
    closeAllEditors();
    unloadAll();
}

void PluginHostManager::prepare(double sampleRate, int blockSize, juce::AudioPlayHead* playHead) {
    sampleRate_ = std::max(8000.0, sampleRate);
    blockSize_ = std::max(64, blockSize);
    if (playHead) playHead_ = playHead;

    const juce::SpinLock::ScopedLockType lock(instancesLock_);
    for (auto& [id, inst] : instances_) {
        if (inst) {
            if (playHead_) inst->setPlayHead(playHead_);
            inst->prepareToPlay(sampleRate_, blockSize_);
        }
    }
}

juce::File PluginHostManager::getCacheFile() const {
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("FelixDAW");
    dir.createDirectory();
    return dir.getChildFile("known_vst3_plugins.xml");
}

void PluginHostManager::loadCachedPluginList() {
    auto file = getCacheFile();
    if (file.existsAsFile()) {
        if (auto xml = juce::parseXML(file)) {
            std::lock_guard<std::mutex> lock(mutex_);
            knownPlugins_.recreateFromXml(*xml);
        }
    }
}

void PluginHostManager::saveCachedPluginList() {
    std::unique_ptr<juce::XmlElement> xml;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        xml = knownPlugins_.createXml();
    }
    if (xml) {
        xml->writeTo(getCacheFile());
    }
}

void PluginHostManager::scanLocalVst3PluginsAsync(
    std::function<void(const std::vector<AvailablePluginInfo>&)> onComplete)
{
    if (scanning_.exchange(true)) {
        if (onComplete) {
            auto list = getAvailablePlugins();
            juce::MessageManager::callAsync([cb = std::move(onComplete), list = std::move(list)]() {
                cb(list);
            });
        }
        return;
    }

    // Run VST3 directory scan asynchronously so the UI stays smooth
    std::thread([this, cb = std::move(onComplete)]() mutable {
        juce::KnownPluginList freshList;
        auto deadMansFile = getCacheFile().getSiblingFile("vst3_scan_crashguard.txt");

        for (int i = 0; i < formatManager_.getNumFormats(); ++i) {
            auto* format = formatManager_.getFormat(i);
            if (!format) continue;

            juce::FileSearchPath searchPath = format->getDefaultLocationsToSearch();
            // Ensure standard Windows VST3 paths are always included
            searchPath.addIfNotAlreadyThere(juce::File("C:\\Program Files\\Common Files\\VST3"));
            auto localVst3 = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                 .getParentDirectory()
                                 .getChildFile("Local\\Programs\\Common\\VST3");
            if (localVst3.isDirectory()) {
                searchPath.addIfNotAlreadyThere(localVst3);
            }

            juce::PluginDirectoryScanner scanner(
                freshList,
                *format,
                searchPath,
                true,
                deadMansFile,
                false);

            juce::String pluginBeingScanned;
            while (scanner.scanNextFile(true, pluginBeingScanned)) {
                // Keep scanning all discovered plugins
            }
        }

        if (deadMansFile.existsAsFile()) {
            deadMansFile.deleteFile();
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (auto xml = freshList.createXml()) {
                knownPlugins_.recreateFromXml(*xml);
            }
        }
        saveCachedPluginList();
        scanning_.store(false);

        auto result = getAvailablePlugins();
        if (cb) {
            juce::MessageManager::callAsync([cb = std::move(cb), result = std::move(result)]() {
                cb(result);
            });
        }
    }).detach();
}

std::vector<AvailablePluginInfo> PluginHostManager::getAvailablePlugins() const {
    std::vector<AvailablePluginInfo> out;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& desc : knownPlugins_.getTypes()) {
        AvailablePluginInfo info;
        info.pluginId = desc.createIdentifierString().toStdString();
        info.name = desc.name.toStdString();
        info.manufacturer = desc.manufacturerName.toStdString();
        info.category = desc.category.toStdString();
        info.format = desc.pluginFormatName.toStdString();
        info.fileOrIdentifier = desc.fileOrIdentifier.toStdString();
        info.isInstrument = desc.isInstrument;
        out.push_back(std::move(info));
    }
    return out;
}

juce::var PluginHostManager::getAvailablePluginsVar() const {
    juce::Array<juce::var> arr;
    for (const auto& info : getAvailablePlugins()) {
        auto* o = new juce::DynamicObject();
        o->setProperty("pluginId", juce::String(info.pluginId));
        o->setProperty("name", juce::String(info.name));
        o->setProperty("manufacturer", juce::String(info.manufacturer));
        o->setProperty("category", juce::String(info.category));
        o->setProperty("format", juce::String(info.format));
        o->setProperty("fileOrIdentifier", juce::String(info.fileOrIdentifier));
        o->setProperty("isInstrument", info.isInstrument);
        arr.add(juce::var(o));
    }
    return juce::var(arr);
}

std::shared_ptr<juce::AudioPluginInstance> PluginHostManager::loadPluginForSlot(
    const std::string& slotId,
    const std::string& pluginId,
    PluginSlot& outUpdatedSlot,
    std::string& outError)
{
    std::unique_ptr<juce::PluginDescription> foundDesc;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        foundDesc = knownPlugins_.getTypeForIdentifierString(juce::String(pluginId));
    }

    if (!foundDesc) {
        outError = "Plugin not found in scanned VST3 list. Click 'Scan VST3' first.";
        return nullptr;
    }

    juce::String errorMsg;
    auto rawInstance = formatManager_.createPluginInstance(
        *foundDesc, sampleRate_, blockSize_, errorMsg);

    if (!rawInstance) {
        outError = errorMsg.isNotEmpty() ? errorMsg.toStdString() : "Failed to instantiate VST3 plugin.";
        return nullptr;
    }

    rawInstance->enableAllBuses();
    if (playHead_) {
        rawInstance->setPlayHead(playHead_);
    }

    // Request standard stereo layout on main bus if supported
    juce::AudioProcessor::BusesLayout layout = rawInstance->getBusesLayout();
    if (!foundDesc->isInstrument && rawInstance->getBusCount(true) > 0) {
        layout.getMainInputChannelSet() = juce::AudioChannelSet::stereo();
    }
    if (rawInstance->getBusCount(false) > 0) {
        layout.getMainOutputChannelSet() = juce::AudioChannelSet::stereo();
    }
    if (rawInstance->checkBusesLayoutSupported(layout)) {
        rawInstance->setBusesLayout(layout);
    }

    rawInstance->prepareToPlay(sampleRate_, blockSize_);

    std::shared_ptr<juce::AudioPluginInstance> sharedInst(rawInstance.release());

    outUpdatedSlot.id = slotId;
    outUpdatedSlot.pluginId = foundDesc->createIdentifierString().toStdString();
    outUpdatedSlot.name = foundDesc->name.toStdString();
    outUpdatedSlot.manufacturer = foundDesc->manufacturerName.toStdString();
    outUpdatedSlot.format = foundDesc->pluginFormatName.toStdString();
    outUpdatedSlot.isInstrument = foundDesc->isInstrument;
    outUpdatedSlot.hasEditor = sharedInst->hasEditor();
    outUpdatedSlot.loaded = true;

    {
        const juce::SpinLock::ScopedLockType lock(instancesLock_);
        instances_[slotId] = sharedInst;
    }
    return sharedInst;
}

std::shared_ptr<juce::AudioPluginInstance> PluginHostManager::getInstance(const std::string& slotId) const {
    const juce::SpinLock::ScopedLockType lock(instancesLock_);
    auto it = instances_.find(slotId);
    if (it != instances_.end()) return it->second;
    return nullptr;
}

std::shared_ptr<juce::AudioPluginInstance> PluginHostManager::tryGetInstance(const std::string& slotId) const {
    const juce::SpinLock::ScopedTryLockType lock(instancesLock_);
    if (!lock.isLocked()) return nullptr;
    auto it = instances_.find(slotId);
    if (it != instances_.end()) return it->second;
    return nullptr;
}

void PluginHostManager::unloadPluginSlot(const std::string& slotId) {
    closePluginEditor(slotId);
    std::shared_ptr<juce::AudioPluginInstance> toRelease;
    {
        const juce::SpinLock::ScopedLockType lock(instancesLock_);
        auto it = instances_.find(slotId);
        if (it != instances_.end()) {
            toRelease = std::move(it->second);
            instances_.erase(it);
        }
    }
    if (toRelease) toRelease->releaseResources();
}

void PluginHostManager::unloadAll() {
    closeAllEditors();
    std::unordered_map<std::string, std::shared_ptr<juce::AudioPluginInstance>> old;
    {
        const juce::SpinLock::ScopedLockType lock(instancesLock_);
        old.swap(instances_);
    }
    for (auto& [id, inst] : old) {
        if (inst) inst->releaseResources();
    }
}

std::string PluginHostManager::getPluginStateBase64(const std::string& slotId) const {
    auto inst = getInstance(slotId);
    if (!inst) return {};
    juce::MemoryBlock mb;
    inst->getStateInformation(mb);
    if (mb.getSize() == 0) return {};
    return mb.toBase64Encoding().toStdString();
}

void PluginHostManager::setPluginStateBase64(const std::string& slotId, const std::string& base64) {
    if (base64.empty()) return;
    auto inst = getInstance(slotId);
    if (!inst) return;
    juce::MemoryBlock mb;
    if (mb.fromBase64Encoding(juce::String(base64)) && mb.getSize() > 0) {
        inst->setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    }
}

bool PluginHostManager::openPluginEditor(const std::string& slotId, const std::string& title) {
    auto existingIt = editorWindows_.find(slotId);
    if (existingIt != editorWindows_.end() && existingIt->second) {
        existingIt->second->toFront(true);
        return true;
    }

    auto inst = getInstance(slotId);
    if (!inst) return false;

    std::unique_ptr<juce::AudioProcessorEditor> editor;
    if (inst->hasEditor()) {
        editor.reset(inst->createEditorAndMakeActive());
    } else {
        editor = std::make_unique<juce::GenericAudioProcessorEditor>(*inst);
    }
    if (!editor) return false;

    auto win = std::make_unique<PluginEditorWindow>(
        juce::String(title),
        std::move(editor),
        [this, slotId]() {
            closePluginEditor(slotId);
        });

    editorWindows_[slotId] = std::move(win);
    return true;
}

void PluginHostManager::closePluginEditor(const std::string& slotId) {
    auto it = editorWindows_.find(slotId);
    if (it != editorWindows_.end()) {
        editorWindows_.erase(it);
    }
}

void PluginHostManager::closeAllEditors() {
    editorWindows_.clear();
}

} // namespace felix
