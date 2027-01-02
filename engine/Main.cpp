#include <juce_gui_extra/juce_gui_extra.h>
#include "core/AudioEngine.h"
#include "bridge/WebViewBridge.h"
#include "tests/SelfVerifier.h"

namespace felix {

class MainWindow : public juce::DocumentWindow {
public:
    MainWindow(const juce::String& name, AudioEngine& engine)
        : juce::DocumentWindow(name,
                               juce::Colour(0xff090d14),
                               juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new WebViewBridge(engine), true);
        setResizable(true, true);
        setResizeLimits(1060, 660, 4096, 2160);

        // Fit restore-down bounds inside primary display, then launch cleanly maximized!
        if (const auto* disp = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const auto area = disp->userBounds.toNearestInt();
            const int w = std::min(1400, std::max(1060, area.getWidth() - 48));
            const int h = std::min(880, std::max(660, area.getHeight() - 48));
            centreWithSize(w, h);
        } else {
            centreWithSize(1360, 840);
        }
        setVisible(true);
        setFullScreen(true); // Calls SW_SHOWMAXIMIZED on Windows (full workspace with native titlebar & taskbar)
    }

    void closeButtonPressed() override {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
};

class FelixDAWApplication : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override    { return "Sonar"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise(const juce::String& commandLine) override {
        // Full automated QA verification suite (--verify-all [optional report path])
        if (commandLine.containsIgnoreCase("--verify-all")) {
            std::string reportPath;
            const auto marker = juce::String("--report=");
            if (commandLine.containsIgnoreCase(marker)) {
                auto after = commandLine.fromFirstOccurrenceOf(marker, false, true).trim();
                reportPath = after.unquoted().upToFirstOccurrenceOf(" ", false, false).toStdString();
            }
            const int rc = runFullSelfVerification(reportPath);
            setApplicationReturnValue(rc);
            quit();
            return;
        }

        // Support headless self-test flag for automated build verification
        if (commandLine.containsIgnoreCase("--smoke-test")) {
            engine_ = std::make_unique<AudioEngine>();
            engine_->initialiseAudio();
            std::string err;
            auto testWav = juce::File::getSpecialLocation(juce::File::tempDirectory)
                               .getChildFile("felix_daw_smoke_test.wav");
            const bool ok = engine_->exportProjectToWav(testWav, err);
            if (ok && testWav.existsAsFile() && testWav.getSize() > 1000) {
                testWav.deleteFile();
                setApplicationReturnValue(0);
            } else {
                setApplicationReturnValue(1);
            }
            engine_->shutdownAudio();
            quit();
            return;
        }

        engine_ = std::make_unique<AudioEngine>();
        engine_->initialiseAudio();
        mainWindow_ = std::make_unique<MainWindow>(getApplicationName(), *engine_);
    }

    void shutdown() override {
        mainWindow_.reset();
        if (engine_) {
            engine_->shutdownAudio();
            engine_.reset();
        }
    }

    void systemRequestedQuit() override {
        quit();
    }

private:
    std::unique_ptr<AudioEngine> engine_;
    std::unique_ptr<MainWindow> mainWindow_;
};

} // namespace felix

START_JUCE_APPLICATION(felix::FelixDAWApplication)
