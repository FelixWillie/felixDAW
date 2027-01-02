#include "WebViewBridge.h"
#include <cstring>

namespace felix {

namespace {

juce::String getMimeTypeForExtension(const juce::String& ext) {
    const auto lower = ext.toLowerCase();
    if (lower == ".html" || lower == ".htm") return "text/html; charset=utf-8";
    if (lower == ".js" || lower == ".mjs")   return "application/javascript; charset=utf-8";
    if (lower == ".css")                     return "text/css; charset=utf-8";
    if (lower == ".json")                    return "application/json; charset=utf-8";
    if (lower == ".svg")                     return "image/svg+xml";
    if (lower == ".png")                     return "image/png";
    if (lower == ".jpg" || lower == ".jpeg") return "image/jpeg";
    if (lower == ".ico")                     return "image/x-icon";
    if (lower == ".woff2")                   return "font/woff2";
    if (lower == ".woff")                    return "font/woff";
    return "application/octet-stream";
}

juce::var makeResultObj(bool ok, const juce::String& error = {}) {
    auto* o = new juce::DynamicObject();
    o->setProperty("ok", ok);
    if (error.isNotEmpty()) o->setProperty("error", error);
    return juce::var(o);
}

} // namespace

WebViewBridge::WebViewBridge(AudioEngine& engine)
    : engine_(engine),
      distDir_(resolveDistDirectory())
{
    auto userDataDir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                           .getChildFile("FelixDAW")
                           .getChildFile("WebView2Cache");
    userDataDir.createDirectory();

    auto wv2Opts = juce::WebBrowserComponent::Options::WinWebView2{}
        .withUserDataFolder(userDataDir)
        .withStatusBarDisabled()
        .withBuiltInErrorPageDisabled()
        .withBackgroundColour(juce::Colour(0xff090d14));

    auto options = juce::WebBrowserComponent::Options{}
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(wv2Opts)
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withNativeIntegrationEnabled(true)
        .withResourceProvider(
            [this](const juce::String& url) { return serveResource(url); },
            juce::String("http://localhost:5173"))
        .withNativeFunction("getInitialState", [this](const juce::Array<juce::var>&, auto complete) {
            auto* res = new juce::DynamicObject();
            res->setProperty("project", projectToVar(engine_.getProjectState()));
            res->setProperty("plugins", engine_.getPluginHost().getAvailablePluginsVar());
            res->setProperty("audioDevice", engine_.getAudioDeviceInfoVar());
            res->setProperty("hasAutoBackup", engine_.hasAutoBackup());
            complete(juce::var(res));
        })
        .withNativeFunction("syncProjectState", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() >= 1 && args[0].isObject()) {
                auto parsed = projectFromVar(args[0]);
                engine_.setProjectState(parsed);
                autoBackupDirty_ = true;
                complete(makeResultObj(true));
                return;
            }
            complete(makeResultObj(false, "Missing project payload"));
        })
        .withNativeFunction("recoverAutoBackup", [this](const juce::Array<juce::var>&, auto complete) {
            ProjectState recovered;
            std::string err;
            if (engine_.loadAutoBackup(recovered, err)) {
                auto* o = new juce::DynamicObject();
                o->setProperty("ok", true);
                o->setProperty("project", projectToVar(recovered));
                complete(juce::var(o));
            } else {
                complete(makeResultObj(false, juce::String(err)));
            }
        })
        .withNativeFunction("transportCommand", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() >= 1 && args[0].isObject()) {
                auto* obj = args[0].getDynamicObject();
                const auto action = obj->getProperty("action").toString();
                if (action == "play") {
                    engine_.play();
                } else if (action == "stop") {
                    engine_.stop();
                } else if (action == "record") {
                    const bool wantRec = static_cast<bool>(obj->getProperty("enabled"));
                    if (wantRec) {
                        int armedCount = 0;
                        std::string err;
                        if (engine_.startMultitrackRecording(armedCount, err)) {
                            auto* o = new juce::DynamicObject();
                            o->setProperty("ok", true);
                            o->setProperty("recording", true);
                            o->setProperty("armedCount", armedCount);
                            complete(juce::var(o));
                            return;
                        } else {
                            complete(makeResultObj(false, juce::String(err)));
                            return;
                        }
                    } else {
                        const bool added = engine_.stopMultitrackRecording();
                        auto* o = new juce::DynamicObject();
                        o->setProperty("ok", true);
                        o->setProperty("recording", false);
                        o->setProperty("clipsAdded", added);
                        o->setProperty("project", projectToVar(engine_.getProjectState()));
                        complete(juce::var(o));
                        return;
                    }
                } else if (action == "seek") {
                    engine_.setPlayheadBeat(static_cast<double>(obj->getProperty("beat")));
                } else if (action == "bpm") {
                    engine_.setBpm(static_cast<double>(obj->getProperty("bpm")));
                } else if (action == "timeSignature") {
                    engine_.setTimeSignature(
                        static_cast<int>(obj->getProperty("num")),
                        static_cast<int>(obj->getProperty("den")));
                } else if (action == "loop") {
                    engine_.setLoop(
                        static_cast<bool>(obj->getProperty("enabled")),
                        static_cast<double>(obj->getProperty("startBeat")),
                        static_cast<double>(obj->getProperty("endBeat")));
                } else if (action == "metronome") {
                    engine_.setMetronome(static_cast<bool>(obj->getProperty("enabled")));
                }
                complete(makeResultObj(true));
                return;
            }
            complete(makeResultObj(false, "Invalid transport command"));
        })
        .withNativeFunction("auditionNote", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() >= 4) {
                const auto trackId = args[0].toString().toStdString();
                const int pitch = static_cast<int>(args[1]);
                const float vel = static_cast<float>(args[2]);
                const bool isOn = static_cast<bool>(args[3]);
                engine_.triggerLiveNote(trackId, pitch, vel, isOn);
            }
            complete(makeResultObj(true));
        })
        .withNativeFunction("auditionCC", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() >= 3) {
                engine_.triggerLiveCC(
                    args[0].toString().toStdString(),
                    static_cast<int>(args[1]),
                    static_cast<int>(args[2]));
            }
            complete(makeResultObj(true));
        })
        .withNativeFunction("scanVst3Plugins", [this](const juce::Array<juce::var>&, auto complete) {
            engine_.getPluginHost().scanLocalVst3PluginsAsync(
                [this, complete = std::move(complete)](const std::vector<AvailablePluginInfo>&) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("plugins", engine_.getPluginHost().getAvailablePluginsVar());
                    complete(juce::var(o));
                });
        })
        .withNativeFunction("loadVst3Plugin", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 2) {
                complete(makeResultObj(false, "Expected trackId and pluginId"));
                return;
            }
            const auto trackId = args[0].toString().toStdString();
            const auto pluginId = args[1].toString().toStdString();
            const bool autoOpenUi = args.size() >= 3 ? static_cast<bool>(args[2]) : true;
            PluginSlot slot;
            std::string err;
            if (engine_.attachVst3PluginToTrack(trackId, pluginId, slot, err)) {
                bool uiOpened = false;
                if (autoOpenUi) {
                    uiOpened = engine_.getPluginHost().openPluginEditor(slot.id, slot.name + " (VST3)");
                }
                auto* o = new juce::DynamicObject();
                o->setProperty("ok", true);
                o->setProperty("slotId", juce::String(slot.id));
                o->setProperty("pluginName", juce::String(slot.name));
                o->setProperty("isInstrument", slot.isInstrument);
                o->setProperty("uiOpened", uiOpened);
                o->setProperty("project", projectToVar(engine_.getProjectState()));
                complete(juce::var(o));
            } else {
                complete(makeResultObj(false, juce::String(err)));
            }
        })
        .withNativeFunction("removeVst3Plugin", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 2) {
                complete(makeResultObj(false, "Expected trackId and slotId"));
                return;
            }
            const auto trackId = args[0].toString().toStdString();
            const auto slotId = args[1].toString().toStdString();
            engine_.removeVst3PluginFromTrack(trackId, slotId);
            auto* o = new juce::DynamicObject();
            o->setProperty("ok", true);
            o->setProperty("project", projectToVar(engine_.getProjectState()));
            complete(juce::var(o));
        })
        .withNativeFunction("openVst3Editor", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 2) {
                complete(makeResultObj(false, "Expected slotId and title"));
                return;
            }
            const bool opened = engine_.getPluginHost().openPluginEditor(
                args[0].toString().toStdString(),
                args[1].toString().toStdString());
            complete(makeResultObj(opened, opened ? juce::String() : juce::String("Plugin editor could not be opened.")));
        })
        .withNativeFunction("getAudioDeviceInfo", [this](const juce::Array<juce::var>&, auto complete) {
            auto* o = new juce::DynamicObject();
            o->setProperty("ok", true);
            o->setProperty("audioDevice", engine_.getAudioDeviceInfoVar());
            complete(juce::var(o));
        })
        .withNativeFunction("rescanAudioDevices", [this](const juce::Array<juce::var>&, auto complete) {
            engine_.rescanAudioDevices();
            auto* o = new juce::DynamicObject();
            o->setProperty("ok", true);
            o->setProperty("audioDevice", engine_.getAudioDeviceInfoVar());
            complete(juce::var(o));
        })
        .withNativeFunction("configureAudioDevice", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 1 || !args[0].isObject()) {
                complete(makeResultObj(false, "Missing audio config object"));
                return;
            }
            auto* cfg = args[0].getDynamicObject();
            const auto type = cfg->getProperty("deviceType").toString().toStdString();
            const auto inDev = cfg->getProperty("inputDevice").toString().toStdString();
            const auto outDev = cfg->getProperty("outputDevice").toString().toStdString();
            const double sr = static_cast<double>(cfg->getProperty("sampleRate"));
            const int bs = static_cast<int>(cfg->getProperty("bufferSize"));

            std::string err;
            const bool ok = engine_.configureAudioDevice(type, inDev, outDev, sr, bs, err);
            auto* o = new juce::DynamicObject();
            o->setProperty("ok", ok);
            if (!ok) o->setProperty("error", juce::String(err));
            o->setProperty("audioDevice", engine_.getAudioDeviceInfoVar());
            complete(juce::var(o));
        })
        .withNativeFunction("openAsioControlPanel", [this](const juce::Array<juce::var>&, auto complete) {
            const bool ok = engine_.openAsioControlPanel();
            complete(makeResultObj(ok, ok ? juce::String() : juce::String("Driver aktif tidak memiliki ASIO Control Panel.")));
        })
        .withNativeFunction("sessionCommand", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 1 || !args[0].isObject()) {
                complete(makeResultObj(false, "Missing session command"));
                return;
            }
            auto* obj = args[0].getDynamicObject();
            const auto action = obj->getProperty("action").toString();
            ProjectState next;
            if (action == "launchClip") {
                next = engine_.launchSessionClip(
                    obj->getProperty("trackId").toString().toStdString(),
                    static_cast<int>(obj->getProperty("sceneIndex")));
            } else if (action == "stopTrack") {
                next = engine_.stopSessionTrack(obj->getProperty("trackId").toString().toStdString());
            } else if (action == "launchScene") {
                next = engine_.launchSessionScene(static_cast<int>(obj->getProperty("sceneIndex")));
            } else if (action == "backToArrangement") {
                next = engine_.returnAllToArrangement();
            } else {
                complete(makeResultObj(false, "Unknown session action"));
                return;
            }
            auto* o = new juce::DynamicObject();
            o->setProperty("ok", true);
            o->setProperty("project", projectToVar(next));
            complete(juce::var(o));
        })
        .withNativeFunction("loadDrumPadSampleDialog", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 2) {
                complete(makeResultObj(false, "Expected trackId and pitch"));
                return;
            }
            const auto trackId = args[0].toString().toStdString();
            const int pitch = static_cast<int>(args[1]);
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Load Custom Drum Pad Sample (WAV, MP3, FLAC, AIFF, OGG)",
                juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                "*.wav;*.mp3;*.flac;*.aiff;*.aif;*.ogg");
            auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
            activeChooser_->launchAsync(flags, [this, trackId, pitch, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (!file.existsAsFile()) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                std::string err;
                if (engine_.loadDrumPadSample(trackId, pitch, file, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("project", projectToVar(engine_.getProjectState()));
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        })
        .withNativeFunction("clearDrumPadSample", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 2) {
                complete(makeResultObj(false, "Expected trackId and pitch"));
                return;
            }
            engine_.clearDrumPadSample(args[0].toString().toStdString(), static_cast<int>(args[1]));
            auto* o = new juce::DynamicObject();
            o->setProperty("ok", true);
            o->setProperty("project", projectToVar(engine_.getProjectState()));
            complete(juce::var(o));
        })
        .withNativeFunction("setInspectedTrack", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() >= 1) {
                engine_.setInspectedTrackId(args[0].toString().toStdString());
            }
            complete(makeResultObj(true));
        })
        .withNativeFunction("loadSamplerFileDialog", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 1) {
                complete(makeResultObj(false, "Expected trackId"));
                return;
            }
            const auto trackId = args[0].toString().toStdString();
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Load Melodic Sampler Audio File (WAV, MP3, FLAC, AIFF, OGG)",
                juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                "*.wav;*.mp3;*.flac;*.aiff;*.aif;*.ogg");
            auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
            activeChooser_->launchAsync(flags, [this, trackId, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (!file.existsAsFile()) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                std::string err;
                if (engine_.loadSamplerFile(trackId, file, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("project", projectToVar(engine_.getProjectState()));
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        })
        .withNativeFunction("importMidiDialog", [this](const juce::Array<juce::var>&, auto complete) {
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Import Standard MIDI File (.mid)",
                juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                "*.mid;*.midi");
            auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
            activeChooser_->launchAsync(flags, [this, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (!file.existsAsFile()) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                int count = 0;
                std::string err;
                if (engine_.importMidiFile(file, count, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("tracksImported", count);
                    o->setProperty("project", projectToVar(engine_.getProjectState()));
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        })
        .withNativeFunction("exportMidiDialog", [this](const juce::Array<juce::var>&, auto complete) {
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Export Project as Standard MIDI (.mid)",
                juce::File("D:\\Felix_DAW").getChildFile("FelixSong.mid"),
                "*.mid");
            auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                       | juce::FileBrowserComponent::warnAboutOverwriting;
            activeChooser_->launchAsync(flags, [this, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (file == juce::File{}) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                if (!file.hasFileExtension(".mid")) file = file.withFileExtension(".mid");
                std::string err;
                if (engine_.exportMidiFile(file, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("path", file.getFullPathName());
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        })
        .withNativeFunction("bounceTrackToAudio", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 1) {
                complete(makeResultObj(false, "Expected trackId"));
                return;
            }
            std::string err;
            if (engine_.bounceTrackToAudio(args[0].toString().toStdString(), err)) {
                auto* o = new juce::DynamicObject();
                o->setProperty("ok", true);
                o->setProperty("project", projectToVar(engine_.getProjectState()));
                complete(juce::var(o));
            } else {
                complete(makeResultObj(false, juce::String(err)));
            }
        })
        .withNativeFunction("sliceAudioClipToDrumRack", [this](const juce::Array<juce::var>& args, auto complete) {
            if (args.size() < 2) {
                complete(makeResultObj(false, "Expected trackId and clipId"));
                return;
            }
            int sliceCount = 0;
            std::string err;
            if (engine_.sliceAudioClipToDrumRack(
                    args[0].toString().toStdString(),
                    args[1].toString().toStdString(),
                    sliceCount,
                    err)) {
                auto* o = new juce::DynamicObject();
                o->setProperty("ok", true);
                o->setProperty("sliceCount", sliceCount);
                o->setProperty("project", projectToVar(engine_.getProjectState()));
                complete(juce::var(o));
            } else {
                complete(makeResultObj(false, juce::String(err)));
            }
        })
        .withNativeFunction("exportStemsDialog", [this](const juce::Array<juce::var>&, auto complete) {
            juce::File defaultDir = juce::File("D:\\Felix_DAW\\recordings\\Stems");
            defaultDir.createDirectory();
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Pilih Folder Tujuan Export Stems (Multi-Track 24-bit WAV)",
                defaultDir);
            auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
            activeChooser_->launchAsync(flags, [this, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto dir = fc.getResult();
                if (dir == juce::File{}) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                int filesWritten = 0;
                std::string err;
                if (engine_.exportStemsToDirectory(dir, filesWritten, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("filesWritten", filesWritten);
                    o->setProperty("path", dir.getFullPathName());
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        })
        .withNativeFunction("importAudioDialog", [this](const juce::Array<juce::var>& args, auto complete) {
            const auto trackId = args.size() >= 1 ? args[0].toString().toStdString() : std::string();
            const double startBeat = args.size() >= 2 ? static_cast<double>(args[1]) : 0.0;

            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Import Audio File (WAV, MP3, FLAC, AIFF, OGG)",
                juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                "*.wav;*.mp3;*.flac;*.aiff;*.aif;*.ogg");

            auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
            activeChooser_->launchAsync(flags, [this, trackId, startBeat, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (!file.existsAsFile()) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                Clip newClip;
                std::string err;
                if (!engine_.loadAudioClipAsset(file, newClip, err)) {
                    complete(makeResultObj(false, juce::String(err)));
                    return;
                }
                newClip.startBeat = std::max(0.0, startBeat);

                auto proj = engine_.getProjectState();
                bool added = false;
                for (auto& t : proj.tracks) {
                    if (t.id == trackId) {
                        t.clips.push_back(newClip);
                        added = true;
                        break;
                    }
                }
                if (!added) {
                    Track nt;
                    nt.id = "trk_audio_" + std::to_string(proj.tracks.size() + 1);
                    nt.name = newClip.name;
                    nt.type = "audio";
                    nt.color = "#34d399";
                    nt.instrumentType = "none";
                    nt.clips.push_back(newClip);
                    proj.tracks.push_back(std::move(nt));
                }
                engine_.setProjectState(proj);

                auto* o = new juce::DynamicObject();
                o->setProperty("ok", true);
                o->setProperty("project", projectToVar(proj));
                complete(juce::var(o));
            });
        })
        .withNativeFunction("saveProjectDialog", [this](const juce::Array<juce::var>&, auto complete) {
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Save Felix DAW Project",
                juce::File("D:\\Felix_DAW").getChildFile("MySong.fdaw"),
                "*.fdaw");
            auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                       | juce::FileBrowserComponent::warnAboutOverwriting;
            activeChooser_->launchAsync(flags, [this, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (file == juce::File{}) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                if (!file.hasFileExtension(".fdaw")) {
                    file = file.withFileExtension(".fdaw");
                }
                std::string err;
                if (engine_.saveProjectToFile(file, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("path", file.getFullPathName());
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        })
        .withNativeFunction("loadProjectDialog", [this](const juce::Array<juce::var>&, auto complete) {
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Open Felix DAW Project",
                juce::File("D:\\Felix_DAW"),
                "*.fdaw");
            auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
            activeChooser_->launchAsync(flags, [this, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (!file.existsAsFile()) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                ProjectState loaded;
                std::string err;
                if (engine_.loadProjectFromFile(file, loaded, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("project", projectToVar(loaded));
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        })
        .withNativeFunction("exportWavDialog", [this](const juce::Array<juce::var>&, auto complete) {
            activeChooser_ = std::make_unique<juce::FileChooser>(
                "Export Mixdown as 24-bit WAV",
                juce::File("D:\\Felix_DAW").getChildFile("Mixdown.wav"),
                "*.wav");
            auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                       | juce::FileBrowserComponent::warnAboutOverwriting;
            activeChooser_->launchAsync(flags, [this, complete = std::move(complete)](const juce::FileChooser& fc) {
                auto file = fc.getResult();
                if (file == juce::File{}) {
                    complete(makeResultObj(false, "Cancelled"));
                    return;
                }
                if (!file.hasFileExtension(".wav")) {
                    file = file.withFileExtension(".wav");
                }
                std::string err;
                if (engine_.exportProjectToWav(file, err)) {
                    auto* o = new juce::DynamicObject();
                    o->setProperty("ok", true);
                    o->setProperty("path", file.getFullPathName());
                    complete(juce::var(o));
                } else {
                    complete(makeResultObj(false, juce::String(err)));
                }
            });
        });

    webView_ = std::make_unique<FelixBrowser>(options, [this]() {
        pageLoaded_ = true;
    });
    addAndMakeVisible(*webView_);

    // Push updated project to UI whenever multitrack recording finishes on Stop
    engine_.setOnProjectUpdated([this](const ProjectState& updated) {
        if (pageLoaded_ && webView_) {
            webView_->emitEventIfBrowserIsVisible("projectUpdated", projectToVar(updated));
        }
    });

    const auto devUrl = juce::SystemStats::getEnvironmentVariable("FELIX_DEV_URL", "");
    if (devUrl.isNotEmpty()) {
        webView_->goToURL(devUrl);
    } else {
        webView_->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
    }

    startTimerHz(30);
}

WebViewBridge::~WebViewBridge() {
    if (autoBackupDirty_) {
        engine_.saveAutoBackup();
    }
    engine_.setOnProjectUpdated(nullptr);
    stopTimer();
    activeChooser_.reset();
    webView_.reset();
}

void WebViewBridge::resized() {
    if (webView_) {
        webView_->setBounds(getLocalBounds());
    }
}

void WebViewBridge::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff090d14));
}

juce::File WebViewBridge::resolveDistDirectory() const {
    auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    auto besideExe = exeDir.getChildFile("ui").getChildFile("dist");
    if (besideExe.getChildFile("index.html").existsAsFile()) {
        return besideExe;
    }
    auto sourceDist = juce::File(FELIX_UI_DIST_DIR);
    if (sourceDist.getChildFile("index.html").existsAsFile()) {
        return sourceDist;
    }
    return sourceDist;
}

std::optional<juce::WebBrowserComponent::Resource> WebViewBridge::serveResource(const juce::String& urlPath) const {
    juce::String cleanPath = urlPath.upToFirstOccurrenceOf("?", false, false);
    if (cleanPath.isEmpty() || cleanPath == "/") {
        cleanPath = "/index.html";
    }
    if (cleanPath.startsWithChar('/')) {
        cleanPath = cleanPath.substring(1);
    }

    auto target = distDir_.getChildFile(cleanPath);
    if (!target.existsAsFile()) {
        target = distDir_.getChildFile("index.html");
        if (!target.existsAsFile()) {
            return std::nullopt;
        }
    }

    juce::MemoryBlock mb;
    if (!target.loadFileAsData(mb)) {
        return std::nullopt;
    }

    juce::WebBrowserComponent::Resource res;
    res.data.resize(mb.getSize());
    if (mb.getSize() > 0) {
        std::memcpy(res.data.data(), mb.getData(), mb.getSize());
    }
    res.mimeType = getMimeTypeForExtension(target.getFileExtension());
    return res;
}

void WebViewBridge::timerCallback() {
    if (!pageLoaded_ || !webView_) return;

    // Periodic non-blocking Auto-Backup (~every 15 seconds when edited)
    if (autoBackupDirty_ && ++autoBackupTickCounter_ >= 450) {
        autoBackupTickCounter_ = 0;
        autoBackupDirty_ = false;
        engine_.saveAutoBackup();
    }

    auto snap = engine_.getTelemetry();
    auto* payload = new juce::DynamicObject();
    payload->setProperty("isPlaying", snap.isPlaying);
    payload->setProperty("isRecording", snap.isRecording);
    payload->setProperty("playheadBeat", snap.playheadBeat);
    payload->setProperty("currentBpm", snap.currentBpm);
    payload->setProperty("recordStartBeat", snap.recordStartBeat);
    payload->setProperty("cpuLoad", snap.cpuLoad);
    payload->setProperty("sampleRate", snap.sampleRate);
    payload->setProperty("bufferSize", snap.bufferSize);
    payload->setProperty("deviceName", juce::String(snap.deviceName));
    payload->setProperty("deviceType", juce::String(snap.deviceType));
    payload->setProperty("numActiveInputs", snap.numActiveInputs);
    payload->setProperty("numActiveOutputs", snap.numActiveOutputs);
    payload->setProperty("activeRecorderCount", snap.activeRecorderCount);
    payload->setProperty("connectedMidiInputs", snap.connectedMidiInputs);
    payload->setProperty("masterPeakL", snap.masterPeakL);
    payload->setProperty("masterPeakR", snap.masterPeakR);
    payload->setProperty("momentaryLufs", snap.momentaryLufs);
    payload->setProperty("limiterGrDb", snap.limiterGrDb);

    juce::Array<juce::var> specArr;
    for (float b : snap.spectrumBands) specArr.add(b);
    payload->setProperty("spectrumBands", specArr);

    juce::Array<juce::var> trkSpecArr;
    for (float b : snap.trackSpectrumBands) trkSpecArr.add(b);
    payload->setProperty("trackSpectrumBands", trkSpecArr);

    juce::Array<juce::var> inPeaksArr;
    for (float p : snap.inputPeaks) inPeaksArr.add(p);
    payload->setProperty("inputPeaks", inPeaksArr);

    auto* peaksObj = new juce::DynamicObject();
    for (const auto& [tid, lr] : snap.trackPeaks) {
        auto* pairObj = new juce::DynamicObject();
        pairObj->setProperty("l", lr.first);
        pairObj->setProperty("r", lr.second);
        peaksObj->setProperty(juce::Identifier(tid), juce::var(pairObj));
    }
    payload->setProperty("trackPeaks", juce::var(peaksObj));

    webView_->emitEventIfBrowserIsVisible("telemetry", juce::var(payload));
}

} // namespace felix
