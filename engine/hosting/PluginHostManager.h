#pragma once

#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "core/ProjectModel.h"

namespace felix {

struct AvailablePluginInfo {
    std::string pluginId;
    std::string name;
    std::string manufacturer;
    std::string category;
    std::string format;
    std::string fileOrIdentifier;
    bool isInstrument = false;
};

class PluginHostManager {
public:
    PluginHostManager();
    ~PluginHostManager();

    void prepare(double sampleRate, int blockSize, juce::AudioPlayHead* playHead = nullptr);

    // Scan local VST3 directories (e.g. C:\Program Files\Common Files\VST3)
    // Runs on a worker thread and invokes onComplete on the message thread.
    void scanLocalVst3PluginsAsync(std::function<void(const std::vector<AvailablePluginInfo>&)> onComplete);

    std::vector<AvailablePluginInfo> getAvailablePlugins() const;
    juce::var getAvailablePluginsVar() const;

    // Instantiate or retrieve an active VST3 plugin instance for a slot
    std::shared_ptr<juce::AudioPluginInstance> loadPluginForSlot(
        const std::string& slotId,
        const std::string& pluginId,
        PluginSlot& outUpdatedSlot,
        std::string& outError);

    std::shared_ptr<juce::AudioPluginInstance> getInstance(const std::string& slotId) const;
    std::shared_ptr<juce::AudioPluginInstance> tryGetInstance(const std::string& slotId) const;
    void unloadPluginSlot(const std::string& slotId);
    void unloadAll();

    // Save/restore VST3 internal preset/state as Base64
    std::string getPluginStateBase64(const std::string& slotId) const;
    void setPluginStateBase64(const std::string& slotId, const std::string& base64);

    // Open or focus native floating VST3 editor window
    bool openPluginEditor(const std::string& slotId, const std::string& title);
    void closePluginEditor(const std::string& slotId);
    void closeAllEditors();

private:
    class PluginEditorWindow : public juce::DocumentWindow {
    public:
        PluginEditorWindow(const juce::String& title,
                           std::unique_ptr<juce::AudioProcessorEditor> editor,
                           std::function<void()> onClose)
            : juce::DocumentWindow(title,
                                   juce::Colour(0xff181b22),
                                   juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton),
              onClose_(std::move(onClose))
        {
            setUsingNativeTitleBar(true);
            const bool canResize = editor && editor->isResizable();
            setContentOwned(editor.release(), true);
            setResizable(canResize, canResize);
            centreWithSize(getWidth(), getHeight());
            setAlwaysOnTop(true);
            setVisible(true);
        }

        void closeButtonPressed() override {
            auto cb = onClose_;
            if (cb) {
                juce::MessageManager::callAsync([cb]() { cb(); });
            }
        }

    private:
        std::function<void()> onClose_;
    };

    juce::File getCacheFile() const;
    void loadCachedPluginList();
    void saveCachedPluginList();

    juce::AudioPluginFormatManager formatManager_;
    mutable std::mutex mutex_;
    mutable juce::SpinLock instancesLock_;
    juce::KnownPluginList knownPlugins_;
    std::unordered_map<std::string, std::shared_ptr<juce::AudioPluginInstance>> instances_;
    std::unordered_map<std::string, std::unique_ptr<PluginEditorWindow>> editorWindows_;

    double sampleRate_ = 48000.0;
    int blockSize_ = 512;
    juce::AudioPlayHead* playHead_ = nullptr;
    std::atomic<bool> scanning_{false};
};

} // namespace felix
