#pragma once

#include <memory>
#include <juce_gui_extra/juce_gui_extra.h>
#include "core/AudioEngine.h"

namespace felix {

class WebViewBridge : public juce::Component,
                      private juce::Timer {
public:
    explicit WebViewBridge(AudioEngine& engine);
    ~WebViewBridge() override;

    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    class FelixBrowser : public juce::WebBrowserComponent {
    public:
        FelixBrowser(const Options& opts, std::function<void()> onLoaded)
            : juce::WebBrowserComponent(opts), onLoaded_(std::move(onLoaded)) {}

        void pageFinishedLoading(const juce::String&) override {
            if (onLoaded_) onLoaded_();
        }

    private:
        std::function<void()> onLoaded_;
    };

    void timerCallback() override;
    std::optional<juce::WebBrowserComponent::Resource> serveResource(const juce::String& urlPath) const;
    juce::File resolveDistDirectory() const;

    AudioEngine& engine_;
    juce::File distDir_;
    std::unique_ptr<FelixBrowser> webView_;
    std::unique_ptr<juce::FileChooser> activeChooser_;
    bool pageLoaded_ = false;
    bool autoBackupDirty_ = false;
    int autoBackupTickCounter_ = 0;
};

} // namespace felix
