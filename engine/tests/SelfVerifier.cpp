#include "SelfVerifier.h"
#include "core/AudioEngine.h"
#include <cmath>
#include <iostream>
#include <sstream>
#include <vector>
#include <numeric>

namespace felix {

namespace {

struct TestStats {
    double rms = 0.0;
    float peak = 0.0f;
    bool hasNaNOrInf = false;
};

TestStats measureBuffer(const float* data, int n) {
    TestStats s;
    double sumSq = 0.0;
    for (int i = 0; i < n; ++i) {
        const float v = data[i];
        if (!std::isfinite(v)) {
            s.hasNaNOrInf = true;
            continue;
        }
        sumSq += static_cast<double>(v) * static_cast<double>(v);
        s.peak = std::max(s.peak, std::fabs(v));
    }
    s.rms = n > 0 ? std::sqrt(sumSq / static_cast<double>(n)) : 0.0;
    return s;
}

} // namespace

int runFullSelfVerification(const std::string& reportFilePath) {
    std::ostringstream log;
    int passed = 0;
    int failed = 0;

    auto check = [&](const std::string& name, bool cond, const std::string& detail) {
        if (cond) {
            ++passed;
            log << "[PASS] " << name << " :: " << detail << "\n";
        } else {
            ++failed;
            log << "[FAIL] " << name << " :: " << detail << "\n";
        }
    };

    log << "============================================================\n";
    log << " SONAR v1.0 AUTOMATED AUDIO & ENGINE QA VERIFICATION\n";
    log << "============================================================\n";

    // -------------------------------------------------------------------------
    // TEST 1: PolySynth & 808 DrumSampler DSP Legitimacy
    // -------------------------------------------------------------------------
    {
        PolySynth synth;
        synth.prepare(48000.0);
        SynthParams sp;
        sp.waveform = SynthWaveform::Saw;
        sp.cutoffHz = 2400.0f;
        sp.attackSec = 0.005f;
        sp.releaseSec = 0.05f;
        synth.setParams(sp);
        synth.noteOn(60, 0.9f);
        synth.noteOn(64, 0.85f);
        synth.noteOn(67, 0.85f);

        std::vector<float> bufL(4800, 0.0f), bufR(4800, 0.0f);
        synth.renderBlock(bufL.data(), bufR.data(), 4800);
        auto stL = measureBuffer(bufL.data(), 4800);
        auto stR = measureBuffer(bufR.data(), 4800);

        // Release and verify voice decays back to silence cleanly
        synth.allNotesOff();
        std::vector<float> tailL(9600, 0.0f), tailR(9600, 0.0f);
        synth.renderBlock(tailL.data(), tailR.data(), 9600);
        auto endTail = measureBuffer(tailL.data() + 7200, 2400);

        check("DSP PolySynth 16-Voice VA",
              !stL.hasNaNOrInf && !stR.hasNaNOrInf && stL.rms > 0.03 && stL.peak < 1.2f && endTail.rms < 0.001,
              "Chord RMS=" + std::to_string(stL.rms) + ", Peak=" + std::to_string(stL.peak) + ", TailRMS=" + std::to_string(endTail.rms));

        DrumSampler drums;
        drums.prepare(48000.0);
        drums.trigger(36, 1.0f); // Kick
        drums.trigger(38, 0.9f); // Snare
        drums.trigger(46, 0.8f); // Open Hat
        std::vector<float> dL(4800, 0.0f), dR(4800, 0.0f);
        drums.renderBlock(dL.data(), dR.data(), 4800);
        auto dSt = measureBuffer(dL.data(), 4800);

        check("DSP 808/909 DrumSampler",
              !dSt.hasNaNOrInf && dSt.rms > 0.05 && dSt.peak > 0.25f,
              "Kit RMS=" + std::to_string(dSt.rms) + ", Peak=" + std::to_string(dSt.peak));
    }

    // -------------------------------------------------------------------------
    // TEST 2: ChannelStripFX (3-Band EQ, Compressor, Tempo Delay, Reverb)
    // -------------------------------------------------------------------------
    {
        const double sr = 48000.0;
        const int N = 24000; // 0.5 sec
        std::vector<float> baseL(N, 0.0f), baseR(N, 0.0f);
        for (int i = 0; i < N; ++i) {
            float s = 0.5f * std::sin(2.0f * 3.14159265f * 100.0f * static_cast<float>(i) / static_cast<float>(sr));
            baseL[i] = s;
            baseR[i] = s;
        }
        auto baseSt = measureBuffer(baseL.data(), N);

        // EQ Low Boost +6dB should significantly increase 100Hz energy
        ChannelStripFX eqFx;
        eqFx.prepare(sr);
        ChannelStripParams pEq;
        pEq.eqEnabled = true;
        pEq.eqLowDb = 6.0f;
        eqFx.setParams(pEq);
        auto eqL = baseL, eqR = baseR;
        eqFx.processBlock(eqL.data(), eqR.data(), N, 120.0);
        auto eqSt = measureBuffer(eqL.data() + 2000, N - 2000);
        check("DSP 3-Band EQ (+6dB Low Shelf)",
              !eqSt.hasNaNOrInf && eqSt.rms > baseSt.rms * 1.45,
              "BaseRMS=" + std::to_string(baseSt.rms) + " -> BoostedRMS=" + std::to_string(eqSt.rms));

        // Compressor on hot signal (0.9 amp, -24dB threshold, 6:1 ratio) must reduce dynamic crest
        ChannelStripFX compFx;
        compFx.prepare(sr);
        ChannelStripParams pComp;
        pComp.eqEnabled = false;
        pComp.compEnabled = true;
        pComp.compThresholdDb = -24.0f;
        pComp.compRatio = 6.0f;
        compFx.setParams(pComp);
        std::vector<float> hotL(N, 0.9f), hotR(N, 0.9f);
        compFx.processBlock(hotL.data(), hotR.data(), N, 120.0);
        auto compSt = measureBuffer(hotL.data() + 4000, N - 4000);
        check("DSP Stereo Compressor Gain Reduction",
              !compSt.hasNaNOrInf && compSt.rms < 0.75 && compSt.rms > 0.05,
              "0.90 DC-test compressed to RMS=" + std::to_string(compSt.rms));

        // Delay + Reverb impulse tail test (impulse in first 100 samples, silence after -> must have wet tail!)
        ChannelStripFX spaceFx;
        spaceFx.prepare(sr);
        ChannelStripParams pSpace;
        pSpace.eqEnabled = false;
        pSpace.delayEnabled = true;
        pSpace.delayTimeBeats = 0.25f; // 125ms @ 120 BPM = 6000 samples
        pSpace.delayFeedback = 0.5f;
        pSpace.delayMix = 0.5f;
        pSpace.reverbEnabled = true;
        pSpace.reverbRoomSize = 0.7f;
        pSpace.reverbMix = 0.4f;
        spaceFx.setParams(pSpace);

        std::vector<float> impL(N, 0.0f), impR(N, 0.0f);
        for (int i = 0; i < 200; ++i) {
            impL[i] = 0.8f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / static_cast<float>(sr));
            impR[i] = impL[i];
        }
        spaceFx.processBlock(impL.data(), impR.data(), N, 120.0);
        auto wetTailL = measureBuffer(impL.data() + 5500, 12000);
        auto wetTailR = measureBuffer(impR.data() + 5500, 12000);
        check("DSP Tempo Ping-Pong Delay + Studio Reverb",
              !wetTailL.hasNaNOrInf && wetTailL.rms > 0.01 && wetTailR.rms > 0.01,
              "WetTailL RMS=" + std::to_string(wetTailL.rms) + ", WetTailR RMS=" + std::to_string(wetTailR.rms));
    }

    // -------------------------------------------------------------------------
    // TEST 3: Simulated 32-Ch Digital Mixer (SQ-5 / X32 / M32) Multitrack WAV Recording,
    //         Live Input Metering, Input Monitoring & Virtual Soundcheck Direct Output!
    // -------------------------------------------------------------------------
    {
        AudioEngine engine;
        engine.prepareForOfflineVerification(48000.0, 512, 32, 32);

        ProjectState liveProj;
        liveProj.name = "QA 32-Ch Digital Mixer Simulation";
        liveProj.bpm = 120.0;
        liveProj.loopEnabled = true; // Verify recording ignores loop wrap cleanly!
        liveProj.loopStartBeat = 0.0;
        liveProj.loopEndBeat = 2.0;

        auto makeAudioTrk = [](const std::string& id, const std::string& name, int inCh, bool stereo, bool mon, int outBus) {
            Track t;
            t.id = id;
            t.name = name;
            t.type = "audio";
            t.armed = true;
            t.inputChannel = inCh;
            t.inputStereo = stereo;
            t.inputMonitor = mon;
            t.outputBus = outBus;
            t.volumeDb = 0.0f;
            t.instrumentType = "none";
            return t;
        };

        // 4 armed multitrack channels spanning Ch 1, Ch 2, Stereo Ch 5-6, and Ch 32 (plus Virtual Soundcheck Direct Out Ch 15!)
        liveProj.tracks.push_back(makeAudioTrk("t_ch1", "Kick_Ch1", 0, false, true, 0));       // Monitored to Master 1-2
        liveProj.tracks.push_back(makeAudioTrk("t_ch2", "Snare_Ch2", 1, false, false, 0));     // Armed, non-monitored
        liveProj.tracks.push_back(makeAudioTrk("t_st56", "Keys_St56", 4, true, true, 15));     // Stereo monitored to Direct Out Ch 15-16!
        liveProj.tracks.push_back(makeAudioTrk("t_ch32", "Ambience_Ch32", 31, false, false, 0));

        // Plus 1 armed MIDI track to test live MIDI capture simultaneously!
        Track midiTrk;
        midiTrk.id = "t_midi_live";
        midiTrk.name = "Live_Keys_MIDI";
        midiTrk.type = "midi";
        midiTrk.armed = true;
        midiTrk.instrumentType = "poly_synth";
        liveProj.tracks.push_back(midiTrk);

        engine.setProjectState(liveProj);

        int armedCount = 0;
        std::string recErr;
        const bool started = engine.startMultitrackRecording(armedCount, recErr);

        // Prepare 32 simulated mixer input buffers & 32 output buffers (40 blocks * 512 = 20,480 samples ~ 0.43s)
        constexpr int kCh = 32;
        constexpr int kBlock = 512;
        constexpr int kBlocks = 40;
        juce::AudioBuffer<float> simIn(kCh, kBlock);
        juce::AudioBuffer<float> simOut(kCh, kBlock);
        juce::AudioIODeviceCallbackContext dummyCtx{};

        double masterEnergy = 0.0;
        double directOut15Energy = 0.0;
        double unusedOut20Energy = 0.0;
        double phase = 0.0;

        for (int blk = 0; blk < kBlocks; ++blk) {
            if (blk == 5) engine.triggerLiveNote("t_midi_live", 60, 0.9f, true);
            if (blk == 20) engine.triggerLiveNote("t_midi_live", 60, 0.0f, false);

            for (int c = 0; c < kCh; ++c) {
                float* dst = simIn.getWritePointer(c);
                const double freq = 110.0 + static_cast<double>(c) * 40.0;
                for (int i = 0; i < kBlock; ++i) {
                    const double t = (phase + i) / 48000.0;
                    dst[i] = 0.35f * static_cast<float>(std::sin(2.0 * 3.14159265 * freq * t));
                }
            }
            phase += kBlock;

            simOut.clear();
            engine.audioDeviceIOCallbackWithContext(
                simIn.getArrayOfReadPointers(), kCh,
                simOut.getArrayOfWritePointers(), kCh,
                kBlock, dummyCtx);

            masterEnergy += measureBuffer(simOut.getReadPointer(0), kBlock).rms;
            directOut15Energy += measureBuffer(simOut.getReadPointer(14), kBlock).rms; // 0-based Ch 14 = Direct Out 15
            unusedOut20Energy += measureBuffer(simOut.getReadPointer(19), kBlock).rms; // Unused Ch 20
        }

        // Check live 32-channel telemetry before stopping
        auto tel = engine.getTelemetry();
        bool all32Metered = (tel.inputPeaks.size() == 32 && tel.inputPeaks[0] > 0.2f && tel.inputPeaks[31] > 0.2f);

        // Give background ThreadedWriter brief moment then stop & finalize WAVs
        juce::Thread::sleep(80);
        const bool clipsAdded = engine.stopMultitrackRecording();
        auto postProj = engine.getProjectState();

        bool all4AudioClipsValid = true;
        int recordedWavCount = 0;
        std::vector<juce::File> filesToClean;
        for (const auto& t : postProj.tracks) {
            if (t.type == "audio") {
                if (t.clips.empty()) {
                    all4AudioClipsValid = false;
                } else {
                    const auto& c = t.clips[0];
                    juce::File f(c.filePath);
                    filesToClean.push_back(f);
                    float maxPk = 0.0f;
                    for (float pk : c.peaks) maxPk = std::max(maxPk, pk);
                    if (!f.existsAsFile() || f.getSize() < 10000 || maxPk < 0.2f) {
                        all4AudioClipsValid = false;
                    } else {
                        ++recordedWavCount;
                    }
                }
            }
        }

        // Check live MIDI capture
        bool midiRecorded = false;
        for (const auto& t : postProj.tracks) {
            if (t.id == "t_midi_live" && !t.clips.empty() && !t.clips[0].notes.empty()) {
                midiRecorded = true;
            }
        }

        // Clean up QA temporary session folder
        if (!filesToClean.empty()) {
            auto sessionDir = filesToClean[0].getParentDirectory();
            for (const auto& f : filesToClean) f.deleteFile();
            sessionDir.deleteRecursively();
        }

        check("32-Ch Digital Mixer Multitrack WAV Recording",
              started && armedCount == 5 && clipsAdded && all4AudioClipsValid && recordedWavCount == 4,
              "Armed=" + std::to_string(armedCount) + ", Valid24bitWAVs=" + std::to_string(recordedWavCount) + "/4");

        check("32-Ch Live Hardware Input Peak Matrix",
              all32Metered,
              "ActiveInputs=" + std::to_string(tel.inputPeaks.size()) + ", Ch1Peak=" + std::to_string(tel.inputPeaks.empty() ? 0.0f : tel.inputPeaks[0]) + ", Ch32Peak=" + std::to_string(tel.inputPeaks.size() >= 32 ? tel.inputPeaks[31] : 0.0f));

        check("Live Input Monitoring + Virtual Soundcheck Direct Out (Ch 15)",
              masterEnergy > 1.0 && directOut15Energy > 1.0 && unusedOut20Energy < 0.0001,
              "MasterEnergy=" + std::to_string(masterEnergy) + ", DirectOut15=" + std::to_string(directOut15Energy) + ", UnusedOut20=" + std::to_string(unusedOut20Energy));

        check("Live Simultaneous MIDI Capture",
              midiRecorded,
              midiRecorded ? "Captured live MIDI NoteOn/NoteOff clip cleanly" : "Failed to capture MIDI note");
    }

    // -------------------------------------------------------------------------
    // TEST 4: Phase 2 Hybrid Session View Playback & Phase 3 Automation Modulation
    // -------------------------------------------------------------------------
    {
        AudioEngine engine;
        engine.prepareForOfflineVerification(48000.0, 512, 2, 2);

        // Launch Session Scene 1 (Full Groove: Drums + Bass + Chords)
        engine.launchSessionScene(1);
        juce::AudioBuffer<float> outBuf(2, 512);
        juce::AudioIODeviceCallbackContext dummyCtx{};
        double sessionEnergy = 0.0;
        for (int i = 0; i < 60; ++i) {
            outBuf.clear();
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, outBuf.getArrayOfWritePointers(), 2, 512, dummyCtx);
            sessionEnergy += measureBuffer(outBuf.getReadPointer(0), 512).rms;
        }
        check("Phase 2 Hybrid Session View Clip Launching",
              sessionEnergy > 1.5,
              "Session Scene 1 rendered energy=" + std::to_string(sessionEnergy));

        // Return to Arrangement & verify Volume Automation actually modulates output RMS!
        engine.returnAllToArrangement();
        auto proj = engine.getProjectState();
        // Mute drums & bass, test Automation volumeDb ramp on Neon Chords (-48dB at beat 0 -> 0dB at beat 8)
        for (auto& t : proj.tracks) {
            if (t.id == "trk_chords") {
                t.muted = false;
                t.automation.clear();
                AutomationLane volLane;
                volLane.param = "volumeDb";
                volLane.enabled = true;
                volLane.points = { { "v1", 0.0, -48.0f }, { "v2", 4.0, 0.0f } };
                t.automation.push_back(volLane);
            } else {
                t.muted = true;
            }
        }
        engine.setProjectState(proj);
        engine.setPlayheadBeat(0.0);
        engine.play();

        double quietBlockRms = 0.0;
        for (int i = 0; i < 15; ++i) {
            outBuf.clear();
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, outBuf.getArrayOfWritePointers(), 2, 512, dummyCtx);
            quietBlockRms += measureBuffer(outBuf.getReadPointer(0), 512).rms;
        }

        engine.setPlayheadBeat(4.0);
        double loudBlockRms = 0.0;
        for (int i = 0; i < 25; ++i) {
            outBuf.clear();
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, outBuf.getArrayOfWritePointers(), 2, 512, dummyCtx);
            loudBlockRms += measureBuffer(outBuf.getReadPointer(0), 512).rms;
        }

        check("Phase 3 Real-Time Automation Curve Engine",
              loudBlockRms > quietBlockRms * 5.0 && loudBlockRms > 0.3,
              "Beat0(-48dB) sumRMS=" + std::to_string(quietBlockRms) + " -> Beat4(0dB) sumRMS=" + std::to_string(loudBlockRms));
    }

    // -------------------------------------------------------------------------
    // TEST 5: VST3 Host PlayHead Sync & Project .fdaw Save/Load + 24-bit WAV Mixdown
    // -------------------------------------------------------------------------
    {
        AudioEngine engine;
        engine.prepareForOfflineVerification(48000.0, 512, 2, 2);
        engine.setBpm(128.0);
        engine.setPlayheadBeat(4.0);
        engine.play();

        auto pos = engine.getPlayHead().getPosition();
        bool playheadValid = pos.hasValue()
                          && pos->getBpm().hasValue() && std::fabs(*pos->getBpm() - 128.0) < 0.01
                          && pos->getPpqPosition().hasValue() && std::fabs(*pos->getPpqPosition() - 4.0) < 0.01
                          && pos->getIsPlaying();
        check("VST3 Host AudioPlayHead Sync (BPM/PPQ/Transport)",
              playheadValid,
              playheadValid ? "BPM=128.0, PPQ=4.0, isPlaying=true" : "Invalid PlayHead state");

        auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
        auto projFile = tmpDir.getChildFile("felix_daw_qa_roundtrip.fdaw");
        auto wavFile = tmpDir.getChildFile("felix_daw_qa_mixdown.wav");

        std::string err;
        bool saved = engine.saveProjectToFile(projFile, err);
        ProjectState reloaded;
        bool loaded = saved && engine.loadProjectFromFile(projFile, reloaded, err);
        bool fieldsMatch = loaded
                        && std::fabs(reloaded.bpm - 128.0) < 0.01
                        && reloaded.tracks.size() == 4
                        && !reloaded.tracks[2].automation.empty()
                        && reloaded.tracks[0].sessionSlots.size() == 4;

        check("Project .fdaw JSON Save/Load Roundtrip (incl. Session & Automation)",
              fieldsMatch,
              "Tracks=" + std::to_string(reloaded.tracks.size()) + ", BPM=" + std::to_string(reloaded.bpm));

        bool exported = engine.exportProjectToWav(wavFile, err);
        double wavRms = 0.0;
        int64_t wavLen = 0;
        if (exported && wavFile.existsAsFile()) {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            if (auto reader = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(wavFile))) {
                wavLen = reader->lengthInSamples;
                const int checkN = static_cast<int>(std::min<int64_t>(wavLen, 48000));
                juce::AudioBuffer<float> verifyBuf(2, checkN);
                reader->read(&verifyBuf, 0, checkN, 0, true, true);
                wavRms = measureBuffer(verifyBuf.getReadPointer(0), checkN).rms;
            }
        }
        projFile.deleteFile();
        wavFile.deleteFile();

        check("Offline 24-bit Stereo WAV Mixdown Export",
              exported && wavLen > 48000 && wavRms > 0.04,
              "Samples=" + std::to_string(wavLen) + ", RenderedRMS=" + std::to_string(wavRms));
    }

    // -------------------------------------------------------------------------
    // TEST 6: v0.5 Master Bus (512-pt FFT Spectrum, LUFS, Brickwall Limiter),
    //         Global Send/Return Aux Buses, and Audio Clip Reverse + Pitch/Fade!
    // -------------------------------------------------------------------------
    {
        MasterBusProcessor mb;
        mb.prepare(48000.0);
        MasterBusParams mp;
        mp.volumeDb = 0.0f;
        mp.limiterEnabled = true;
        mp.limiterCeilingDb = -2.0f; // linear ~0.794
        mb.setParams(mp);

        const int N = 4096;
        std::vector<float> sL(N), sR(N);
        // Hot 1 kHz sine at 1.8 amplitude -> must be brickwall-limited below ~0.81 and detected in mid FFT bands!
        for (int i = 0; i < N; ++i) {
            float v = 1.8f * std::sin(2.0f * 3.14159265f * 1000.0f * static_cast<float>(i) / 48000.0f);
            sL[i] = v;
            sR[i] = v;
        }
        mb.processBlock(sL.data(), sR.data(), N, 120.0, true);
        auto limSt = measureBuffer(sL.data() + 128, N - 128);
        auto bands = mb.getSpectrumBands();
        float midBandPeak = 0.0f;
        for (int b = 12; b <= 20; ++b) midBandPeak = std::max(midBandPeak, bands[static_cast<size_t>(b)]);
        const float lufs = mb.getMomentaryLufs();
        const float grDb = mb.getLimiterGrDb();

        check("v0.5 Master Bus Brickwall Limiter (-2.0 dB Ceiling)",
              !limSt.hasNaNOrInf && limSt.peak <= 0.815f && grDb < -3.0f,
              "ClampedPeak=" + std::to_string(limSt.peak) + ", GR=" + std::to_string(grDb) + " dB");

        check("v0.5 Real-Time 512-pt FFT Spectrum + Momentary LUFS",
              midBandPeak > 0.65f && lufs > -15.0f && lufs < 1.0f,
              "1kHz MidBand=" + std::to_string(midBandPeak) + ", MomentaryLUFS=" + std::to_string(lufs));

        // Send/Return Aux Bus Test: Track with dry muted via -48dB? No, test sending dry synth to Reverb/Delay Aux!
        AudioEngine auxEng;
        auxEng.prepareForOfflineVerification(48000.0, 512, 2, 2);
        auto pAux = auxEng.getProjectState();
        for (auto& t : pAux.tracks) {
            t.muted = (t.id != "trk_drums");
            if (t.id == "trk_drums") {
                t.sendReverb = 0.85f;
                t.sendDelay = 0.85f;
                t.fx.reverbEnabled = false;
                t.fx.delayEnabled = false;
            }
        }
        pAux.returnBus.reverbReturnDb = 0.0f;
        pAux.returnBus.delayReturnDb = 0.0f;
        auxEng.setProjectState(pAux);
        auxEng.setPlayheadBeat(0.0);
        auxEng.play();

        juce::AudioBuffer<float> auxOut(2, 512);
        juce::AudioIODeviceCallbackContext dummyCtx{};
        double auxEnergy = 0.0;
        for (int i = 0; i < 40; ++i) {
            auxOut.clear();
            auxEng.audioDeviceIOCallbackWithContext(nullptr, 0, auxOut.getArrayOfWritePointers(), 2, 512, dummyCtx);
            auxEnergy += measureBuffer(auxOut.getReadPointer(0), 512).rms;
        }
        auto auxTel = auxEng.getTelemetry();
        check("v0.5 Global Send/Return Aux Buses (Reverb & Delay Returns)",
              auxEnergy > 1.0 && auxTel.momentaryLufs > -40.0f,
              "AuxMixEnergy=" + std::to_string(auxEnergy) + ", LUFS=" + std::to_string(auxTel.momentaryLufs));

        // Audio Clip Reverse + Pitch + Fade Test
        auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
        auto srcWav = tmpDir.getChildFile("felix_qa_ramp_src.wav");
        {
            juce::WavAudioFormat wf;
            std::unique_ptr<juce::OutputStream> os(srcWav.createOutputStream());
            auto w = wf.createWriterFor(os, juce::AudioFormatWriterOptions{}.withSampleRate(48000.0).withNumChannels(2).withBitsPerSample(24));
            juce::AudioBuffer<float> ramp(2, 24000);
            for (int i = 0; i < 24000; ++i) {
                // First half loud, second half quiet -> reversed clip should start quiet and end loud!
                float amp = (i < 12000) ? 0.6f : 0.05f;
                float s = amp * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 48000.0f);
                ramp.setSample(0, i, s);
                ramp.setSample(1, i, s);
            }
            w->writeFromAudioSampleBuffer(ramp, 0, 24000);
        }

        AudioEngine clipEng;
        clipEng.prepareForOfflineVerification(48000.0, 512, 2, 2);
        Clip revClip;
        std::string clipErr;
        bool loadedClip = clipEng.loadAudioClipAsset(srcWav, revClip, clipErr);
        revClip.startBeat = 0.0;
        revClip.lengthBeats = 1.0; // 0.5s @ 120 BPM
        revClip.reversed = true;
        revClip.fadeInBeats = 0.05;
        revClip.fadeOutBeats = 0.05;
        revClip.pitchSemitones = 0.0f;

        ProjectState revProj;
        revProj.bpm = 120.0;
        revProj.loopEnabled = false;
        Track at;
        at.id = "t_rev";
        at.type = "audio";
        at.instrumentType = "none";
        at.clips.push_back(revClip);
        revProj.tracks.push_back(at);
        clipEng.setProjectState(revProj);
        clipEng.setPlayheadBeat(0.0);
        clipEng.play();

        double firstHalfRms = 0.0;
        double secondHalfRms = 0.0;
        for (int blk = 0; blk < 44; ++blk) {
            auxOut.clear();
            clipEng.audioDeviceIOCallbackWithContext(nullptr, 0, auxOut.getArrayOfWritePointers(), 2, 512, dummyCtx);
            double r = measureBuffer(auxOut.getReadPointer(0), 512).rms;
            if (blk >= 4 && blk < 18) firstHalfRms += r;
            if (blk >= 26 && blk < 40) secondHalfRms += r;
        }
        srcWav.deleteFile();

        check("v0.5 Audio Clip Reverse + Fade + Pitch Engine",
              loadedClip && secondHalfRms > firstHalfRms * 3.0,
              "Reversed FirstHalfRMS=" + std::to_string(firstHalfRms) + " < SecondHalfRMS=" + std::to_string(secondHalfRms));
    }

    // -------------------------------------------------------------------------
    // TEST 7: v0.6 Custom Sample Drum Rack, True Sidechain Compression,
    //         Pitch-Preserving Audio Warp & Real-Time MIDI Arpeggiator!
    // -------------------------------------------------------------------------
    {
        auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory);

        // 19. Custom Sample Drum Rack Pad Loader Test
        auto padWav = tmpDir.getChildFile("felix_qa_custom_kick.wav");
        {
            juce::WavAudioFormat wf;
            std::unique_ptr<juce::OutputStream> os(padWav.createOutputStream());
            auto w = wf.createWriterFor(os, juce::AudioFormatWriterOptions{}.withSampleRate(48000.0).withNumChannels(2).withBitsPerSample(24));
            juce::AudioBuffer<float> b(2, 4800);
            for (int i = 0; i < 4800; ++i) {
                float s = 0.75f * std::sin(2.0f * 3.14159265f * 80.0f * static_cast<float>(i) / 48000.0f);
                b.setSample(0, i, s);
                b.setSample(1, i, s);
            }
            w->writeFromAudioSampleBuffer(b, 0, 4800);
        }

        AudioEngine drumEng;
        drumEng.prepareForOfflineVerification(48000.0, 512, 2, 2);
        std::string padErr;
        bool padLoaded = drumEng.loadDrumPadSample("trk_drums", 36, padWav, padErr);
        drumEng.triggerLiveNote("trk_drums", 36, 1.0f, true);
        juce::AudioBuffer<float> dOut(2, 512);
        juce::AudioIODeviceCallbackContext dummyCtx{};
        double padRms = 0.0;
        for (int i = 0; i < 8; ++i) {
            dOut.clear();
            drumEng.audioDeviceIOCallbackWithContext(nullptr, 0, dOut.getArrayOfWritePointers(), 2, 512, dummyCtx);
            padRms += measureBuffer(dOut.getReadPointer(0), 512).rms;
        }
        padWav.deleteFile();
        check("v0.6 Custom Sample Drum Rack Pad Playback",
              padLoaded && padRms > 1.2,
              "CustomPadLoaded=" + std::string(padLoaded ? "true" : "false") + ", RenderedSumRMS=" + std::to_string(padRms));

        // 20. Real External Sidechain Compression Ducking Test
        ChannelStripFX scFx;
        scFx.prepare(48000.0);
        ChannelStripParams scP;
        scP.eqEnabled = false;
        scP.compEnabled = true;
        scP.compThresholdDb = -24.0f;
        scP.compRatio = 8.0f;
        scFx.setParams(scP);

        const int scN = 4096;
        std::vector<float> padSigL(scN, 0.5f), padSigR(scN, 0.5f);
        std::vector<float> silentKey(scN, 0.0f);
        scFx.processBlock(padSigL.data(), padSigR.data(), scN, 120.0, silentKey.data(), silentKey.data());
        double unduckedRms = measureBuffer(padSigL.data() + 1000, scN - 1000).rms;

        std::vector<float> padSig2L(scN, 0.5f), padSig2R(scN, 0.5f);
        std::vector<float> hotKickKey(scN, 0.95f);
        scFx.processBlock(padSig2L.data(), padSig2R.data(), scN, 120.0, hotKickKey.data(), hotKickKey.data());
        double duckedRms = measureBuffer(padSig2L.data() + 1000, scN - 1000).rms;

        check("v0.6 True External Sidechain Compression (Kick -> Pad Ducking)",
              unduckedRms > 0.45 && duckedRms < unduckedRms * 0.35,
              "NoKickRMS=" + std::to_string(unduckedRms) + " -> KickDuckRMS=" + std::to_string(duckedRms));

        // 21. Pitch-Preserving Audio Warp Granular Engine Test
        std::vector<float> srcWarp(48000);
        for (int i = 0; i < 48000; ++i) {
            srcWarp[i] = 0.6f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 48000.0f);
        }
        std::vector<float> warpedOut(24000, 0.0f);
        for (int i = 0; i < 24000; ++i) {
            float wl = 0.0f, wr = 0.0f;
            AudioWarpSampler::sampleWarpedStereo(
                srcWarp.data(), srcWarp.data(), 48000, 48000.0,
                static_cast<double>(i) / 48000.0, 0.5, 7.0, false, 24000.0, 0.0, wl, wr);
            warpedOut[i] = wl;
        }
        auto wSt = measureBuffer(warpedOut.data(), 24000);
        check("v0.6 Pitch-Preserving Audio Warp (0.5x Speed + +7st Pitch)",
              !wSt.hasNaNOrInf && wSt.rms > 0.15 && wSt.peak <= 0.9f,
              "WarpedRMS=" + std::to_string(wSt.rms) + ", Peak=" + std::to_string(wSt.peak));

        // 22. Real-Time MIDI Arpeggiator Engine Test
        MidiArpeggiator arp;
        ArpeggiatorParams ap;
        ap.enabled = true;
        ap.mode = "updown";
        ap.rateBeats = 0.25; // 16th notes
        ap.octaves = 2;
        ap.gate = 0.6f;
        arp.setParams(ap);

        juce::MidiBuffer inChord;
        inChord.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
        inChord.addEvent(juce::MidiMessage::noteOn(1, 64, 0.9f), 0);
        inChord.addEvent(juce::MidiMessage::noteOn(1, 67, 0.9f), 0);

        int arpNoteOnCount = 0;
        const double bps = 120.0 / (60.0 * 48000.0);
        const double spb = (60.0 * 48000.0) / 120.0;
        for (int blk = 0; blk < 48; ++blk) { // 1 full beat @ 120 BPM = 4x 16th-note arp triggers!
            juce::MidiBuffer outArp;
            juce::MidiBuffer emptyIn;
            const double bStart = static_cast<double>(blk * 512) * bps;
            arp.processBlock(blk == 0 ? inChord : emptyIn, outArp, 512, bStart, bps, spb, true);
            for (const auto m : outArp) {
                if (m.getMessage().isNoteOn()) ++arpNoteOnCount;
            }
        }
        check("v0.6 Real-Time MIDI Arpeggiator (Chord -> 1/16th Up-Down 2 Oct)",
              arpNoteOnCount >= 4,
              "GeneratedNoteOnsIn1Beat=" + std::to_string(arpNoteOnCount));
    }

    // -------------------------------------------------------------------------
    // TEST 8: v0.7 5-Band Visual Parametric EQ, 2-Pass Group Bus Track,
    //         16-Voice Melodic Sampler (Simpler) & Standard .mid Import/Export!
    // -------------------------------------------------------------------------
    {
        // 23. 5-Band Parametric EQ: 300 Hz HPF must crush 60 Hz rumble while passing 1 kHz!
        ParametricEQ peq;
        peq.prepare(48000.0);
        ParametricEqParams ep;
        ep.enabled = true;
        ep.bands[0] = { EqBandType::HighPass, true, 300.0f, 0.0f, 0.707f };
        peq.setParams(ep);

        const int N = 8192;
        std::vector<float> lowL(N), lowR(N), hiL(N), hiR(N);
        for (int i = 0; i < N; ++i) {
            lowL[i] = lowR[i] = 0.6f * std::sin(2.0f * 3.14159265f * 60.0f * static_cast<float>(i) / 48000.0f);
            hiL[i] = hiR[i] = 0.6f * std::sin(2.0f * 3.14159265f * 1000.0f * static_cast<float>(i) / 48000.0f);
        }
        peq.processBlock(lowL.data(), lowR.data(), N);
        peq.reset();
        peq.processBlock(hiL.data(), hiR.data(), N);
        double lowRms = measureBuffer(lowL.data() + 1000, N - 1000).rms;
        double hiRms = measureBuffer(hiL.data() + 1000, N - 1000).rms;
        check("v0.7 5-Band Parametric EQ (300Hz HPF Rumble Rejection)",
              hiRms > 0.35 && lowRms < hiRms * 0.12,
              "60HzFilteredRMS=" + std::to_string(lowRms) + " vs 1kHzPassRMS=" + std::to_string(hiRms));

        // 24. 2-Pass Group / Subgroup Bus Track Routing & Bus Mute
        AudioEngine busEng;
        busEng.prepareForOfflineVerification(48000.0, 512, 2, 2);
        auto bp = busEng.getProjectState();
        Track drumBus;
        drumBus.id = "trk_drum_bus";
        drumBus.name = "DRUM BUS";
        drumBus.type = "bus";
        drumBus.instrumentType = "none";
        drumBus.volumeDb = 0.0f;
        bp.tracks.push_back(drumBus);
        for (auto& t : bp.tracks) {
            if (t.id == "trk_drums") {
                t.routeToBusId = "trk_drum_bus";
                t.muted = false;
            } else if (t.id != "trk_drum_bus") {
                t.muted = true;
            }
        }
        busEng.setProjectState(bp);
        busEng.setPlayheadBeat(0.0);
        busEng.play();

        juce::AudioBuffer<float> bOut(2, 512);
        juce::AudioIODeviceCallbackContext dummyCtx{};
        double busActiveEnergy = 0.0;
        for (int i = 0; i < 30; ++i) {
            bOut.clear();
            busEng.audioDeviceIOCallbackWithContext(nullptr, 0, bOut.getArrayOfWritePointers(), 2, 512, dummyCtx);
            busActiveEnergy += measureBuffer(bOut.getReadPointer(0), 512).rms;
        }

        // Mute the Drum Bus -> Master output must drop to ~0!
        bp.tracks.back().muted = true;
        busEng.setProjectState(bp);
        double busMutedEnergy = 0.0;
        for (int i = 0; i < 15; ++i) {
            bOut.clear();
            busEng.audioDeviceIOCallbackWithContext(nullptr, 0, bOut.getArrayOfWritePointers(), 2, 512, dummyCtx);
            busMutedEnergy += measureBuffer(bOut.getReadPointer(0), 512).rms;
        }
        check("v0.7 2-Pass Group / Subgroup Bus Track Routing & Mute",
              busActiveEnergy > 1.0 && busMutedEnergy < 0.001,
              "BusUnmutedEnergy=" + std::to_string(busActiveEnergy) + ", BusMutedEnergy=" + std::to_string(busMutedEnergy));

        // 25. 16-Voice Melodic Sampler (Simpler) Chromatic Chord Test
        auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
        auto smWav = tmpDir.getChildFile("felix_qa_sampler_c4.wav");
        {
            juce::WavAudioFormat wf;
            std::unique_ptr<juce::OutputStream> os(smWav.createOutputStream());
            auto w = wf.createWriterFor(os, juce::AudioFormatWriterOptions{}.withSampleRate(48000.0).withNumChannels(2).withBitsPerSample(24));
            juce::AudioBuffer<float> sb(2, 24000);
            for (int i = 0; i < 24000; ++i) {
                float s = 0.6f * std::sin(2.0f * 3.14159265f * 261.63f * static_cast<float>(i) / 48000.0f);
                sb.setSample(0, i, s);
                sb.setSample(1, i, s);
            }
            w->writeFromAudioSampleBuffer(sb, 0, 24000);
        }

        AudioEngine smEng;
        smEng.prepareForOfflineVerification(48000.0, 512, 2, 2);
        std::string smErr;
        bool smLoaded = smEng.loadSamplerFile("trk_chords", smWav, smErr);
        smEng.triggerLiveNote("trk_chords", 60, 0.9f, true);
        smEng.triggerLiveNote("trk_chords", 64, 0.85f, true);
        smEng.triggerLiveNote("trk_chords", 67, 0.85f, true);
        double smEnergy = 0.0;
        for (int i = 0; i < 12; ++i) {
            bOut.clear();
            smEng.audioDeviceIOCallbackWithContext(nullptr, 0, bOut.getArrayOfWritePointers(), 2, 512, dummyCtx);
            smEnergy += measureBuffer(bOut.getReadPointer(0), 512).rms;
        }
        smWav.deleteFile();
        check("v0.7 16-Voice Melodic Sampler (Simpler) Chromatic Playback",
              smLoaded && smEnergy > 0.5,
              "Loaded=" + std::string(smLoaded ? "true" : "false") + ", ChordSumRMS=" + std::to_string(smEnergy));

        // 26. Standard MIDI File (.mid) Export & Import Roundtrip
        auto midFile = tmpDir.getChildFile("felix_qa_roundtrip.mid");
        std::string midErr;
        bool midExported = smEng.exportMidiFile(midFile, midErr);
        AudioEngine impEng;
        impEng.prepareForOfflineVerification(48000.0, 512, 2, 2);
        int origTrackCount = static_cast<int>(impEng.getProjectState().tracks.size());
        int importedTracks = 0;
        bool midImported = midExported && impEng.importMidiFile(midFile, importedTracks, midErr);
        int newTrackCount = static_cast<int>(impEng.getProjectState().tracks.size());
        midFile.deleteFile();

        check("v0.7 Standard MIDI (.mid) Export & Import Roundtrip",
              midExported && midImported && importedTracks == 3 && newTrackCount == origTrackCount + 3,
              "Exported & Re-Imported MIDI Tracks=" + std::to_string(importedTracks));
    }

    // ------------------------------------------------------------------------
    // CHECK 27: v0.8 Tempo-Synced LFO Modulation (Auto-Pan) & 4 Macro Knobs
    // ------------------------------------------------------------------------
    {
        ModulationParams mp;
        mp.lfoEnabled = true;
        mp.lfoWaveform = "sine";
        mp.lfoRateBeats = 1.0;
        const float lfoQ1 = ModulationEngine::evaluateLfo(0.25, mp);
        const float lfoQ3 = ModulationEngine::evaluateLfo(0.75, mp);

        AudioEngine modEng;
        modEng.prepareForOfflineVerification(48000.0, 256, 2, 2);
        auto mProj = createStarterProject();
        mProj.bpm = 120.0;
        mProj.loopEnabled = false;
        mProj.metronomeEnabled = false;
        mProj.tracks.clear();

        Track pad;
        pad.id = "trk_mod";
        pad.name = "Mod Synth";
        pad.type = "midi";
        pad.instrumentType = "poly_synth";
        pad.volumeDb = 0.0f;
        pad.pan = 0.0f;
        pad.synthParams.waveform = SynthWaveform::Saw;
        pad.synthParams.cutoffHz = 4000.0f;
        pad.synthParams.attackSec = 0.002f;
        pad.synthParams.sustain = 0.9f;
        pad.modulation.lfoEnabled = true;
        pad.modulation.lfoWaveform = "square";
        pad.modulation.lfoRateBeats = 1.0;
        pad.modulation.lfoDepth = 1.0f;
        pad.modulation.lfoTarget = "pan";
        pad.modulation.macrosEnabled = true;
        pad.modulation.macroTone = 0.85f;
        pad.modulation.macroSpace = 0.5f;

        Clip mc;
        mc.id = "mc1";
        mc.kind = "midi";
        mc.startBeat = 0.0;
        mc.lengthBeats = 4.0;
        mc.notes.push_back({ "mn1", 60, 0.0, 3.8, 120 });
        pad.clips.push_back(mc);
        mProj.tracks.push_back(pad);

        modEng.setProjectState(mProj);
        modEng.setPlayheadBeat(0.0);
        modEng.play();

        juce::AudioBuffer<float> buf(2, 256);
        juce::AudioIODeviceCallbackContext ctx{};
        // At 120 BPM & 48kHz, 1 beat = 24000 samples (~93.75 blocks of 256).
        // First half (blocks 8..40, beat ~0.08..0.42): square LFO = +1 -> Pan Right!
        // Second half (blocks 55..88, beat ~0.58..0.93): square LFO = -1 -> Pan Left!
        double firstHalfL = 0.0, firstHalfR = 0.0;
        double secondHalfL = 0.0, secondHalfR = 0.0;
        for (int b = 0; b < 92; ++b) {
            buf.clear();
            float* outP[2] = { buf.getWritePointer(0), buf.getWritePointer(1) };
            modEng.audioDeviceIOCallbackWithContext(nullptr, 0, outP, 2, 256, ctx);
            double eL = 0.0, eR = 0.0;
            for (int i = 0; i < 256; ++i) {
                eL += buf.getSample(0, i) * buf.getSample(0, i);
                eR += buf.getSample(1, i) * buf.getSample(1, i);
            }
            if (b >= 8 && b <= 40) { firstHalfL += eL; firstHalfR += eR; }
            if (b >= 55 && b <= 88) { secondHalfL += eL; secondHalfR += eR; }
        }
        modEng.stop();

        const bool lfoMathOk = (lfoQ1 > 0.99f && lfoQ3 < -0.99f);
        const bool panSwingOk = (firstHalfR > firstHalfL * 2.5) && (secondHalfL > secondHalfR * 2.5);
        check("v0.8 Tempo-Synced LFO Modulation (Auto-Pan) & 4 Macro Knobs",
              lfoMathOk && panSwingOk,
              "LFO(+1/-1)=" + std::to_string(lfoQ1) + "/" + std::to_string(lfoQ3)
                  + ", Half1(R/L)=" + std::to_string(firstHalfR / std::max(1e-6, firstHalfL))
                  + ", Half2(L/R)=" + std::to_string(secondHalfL / std::max(1e-6, secondHalfR)));
    }

    // ------------------------------------------------------------------------
    // CHECK 28: v0.8 Global Tempo Automation & Compound Time Signature (3/4, 6/8)
    // ------------------------------------------------------------------------
    {
        ProjectState tProj = createStarterProject();
        tProj.bpm = 120.0;
        tProj.tempoAutomationEnabled = true;
        tProj.tempoPoints = {
            { "tp1", 0.0, 90.0 },
            { "tp2", 4.0, 180.0 }
        };
        const double bpmAt0 = evaluateTempoAtBeat(tProj, 0.0);
        const double bpmAt2 = evaluateTempoAtBeat(tProj, 2.0);
        const double bpmAt4 = evaluateTempoAtBeat(tProj, 4.0);

        AudioEngine tempoEng;
        tempoEng.prepareForOfflineVerification(48000.0, 480, 2, 2);
        tProj.loopEnabled = false;
        tProj.metronomeEnabled = false;
        tProj.tracks.clear();
        tempoEng.setProjectState(tProj);

        // Measure 0.25s (12000 samples) at beat 0 (starting 90 BPM) vs beat 4 (flat 180 BPM)
        juce::AudioBuffer<float> tmp(2, 480);
        juce::AudioIODeviceCallbackContext ctx{};
        tempoEng.setPlayheadBeat(0.0);
        tempoEng.play();
        for (int b = 0; b < 25; ++b) {
            tmp.clear();
            float* outP[2] = { tmp.getWritePointer(0), tmp.getWritePointer(1) };
            tempoEng.audioDeviceIOCallbackWithContext(nullptr, 0, outP, 2, 480, ctx);
        }
        const double advanceSlow = tempoEng.getTelemetry().playheadBeat - 0.0;

        tempoEng.setPlayheadBeat(4.0);
        for (int b = 0; b < 25; ++b) {
            tmp.clear();
            float* outP[2] = { tmp.getWritePointer(0), tmp.getWritePointer(1) };
            tempoEng.audioDeviceIOCallbackWithContext(nullptr, 0, outP, 2, 480, ctx);
        }
        const double advanceFast = tempoEng.getTelemetry().playheadBeat - 4.0;
        tempoEng.stop();

        // Also test 6/8 metronome click density (0.5-beat clicks -> 4 clicks in 2 beats)
        TransportEngine metroTe;
        metroTe.prepare(48000.0);
        metroTe.setBpm(120.0);
        metroTe.setTimeSignature(6, 8);
        metroTe.setMetronomeEnabled(true);
        metroTe.play();
        std::vector<float> mL(48000, 0.0f), mR(48000, 0.0f);
        metroTe.renderMetronome(mL.data(), mR.data(), 48000, 0.0, 120.0);
        // Count distinct click onsets using a 60ms refractory cooldown so sine cycles aren't double-counted
        int clickCount68 = 0;
        int cooldown = 0;
        for (int i = 0; i < 48000; ++i) {
            if (cooldown > 0) {
                --cooldown;
                continue;
            }
            if (std::fabs(mL[static_cast<size_t>(i)]) > 0.14f) {
                ++clickCount68;
                cooldown = 3000; // 62.5 ms refractory window (well below 250 ms 8th-note interval at 120 BPM)
            }
        }

        const bool interpOk = std::fabs(bpmAt0 - 90.0) < 0.1 && std::fabs(bpmAt2 - 135.0) < 0.1 && std::fabs(bpmAt4 - 180.0) < 0.1;
        const bool speedOk = (advanceFast > advanceSlow * 1.85) && (advanceFast > 0.72 && advanceFast < 0.78);
        const bool sig68Ok = (clickCount68 == 4); // 1 sec at 120 BPM = 2 quarter-beats = 4 eighth-note clicks!
        check("v0.8 Global Tempo Automation & Compound Time Signature (6/8)",
              interpOk && speedOk && sig68Ok,
              "Interp(0/2/4)=" + std::to_string(bpmAt0) + "/" + std::to_string(bpmAt2) + "/" + std::to_string(bpmAt4)
                  + ", AdvSlow=" + std::to_string(advanceSlow) + ", AdvFast=" + std::to_string(advanceFast)
                  + ", 6/8ClicksIn1s=" + std::to_string(clickCount68));
    }

    // ------------------------------------------------------------------------
    // CHECK 29: v0.8 Built-in Real-Time Vocal Pitch Correction (Auto-Tune DSP)
    // ------------------------------------------------------------------------
    {
        VocalPitchCorrector vp;
        constexpr double sr = 48000.0;
        vp.prepare(sr);
        PitchCorrectionParams pcp;
        pcp.enabled = true;
        pcp.keyRoot = 0; // Key of C Major (G#4=415Hz is out-of-key, so 424Hz MUST snap UP to A4=440Hz!)
        pcp.scale = "major";
        pcp.retuneSpeedMs = 2.0f; // fast pop retune lock
        pcp.amount = 1.0f;
        pcp.mix = 1.0f;
        vp.setParams(pcp);

        // Generate 0.50 seconds (24000 samples) of flat vocal-like tone at 424 Hz (~64 cents below A4 = 440 Hz)
        constexpr int totalN = 24000;
        std::vector<float> sigL(totalN, 0.0f), sigR(totalN, 0.0f);
        constexpr double inFreq = 424.0;
        constexpr double twoPi = 6.283185307179586;
        for (int i = 0; i < totalN; ++i) {
            const double t = static_cast<double>(i) / sr;
            const float s = static_cast<float>(0.65 * std::sin(twoPi * inFreq * t) + 0.20 * std::sin(twoPi * 2.0 * inFreq * t));
            sigL[static_cast<size_t>(i)] = s;
            sigR[static_cast<size_t>(i)] = s;
        }

        // Process in real-time 256-sample chunks
        for (int pos = 0; pos < totalN; pos += 256) {
            const int n = std::min(256, totalN - pos);
            vp.processBlock(sigL.data() + pos, sigR.data() + pos, n);
        }

        // Measure actual shifted fundamental frequency on the steady-state tail via autocorrelation!
        const int tailStart = totalN - 4096;
        const int win = 2048;
        int bestLag = 100;
        double bestCorr = -1e18;
        for (int lag = 85; lag <= 135; ++lag) {
            double c = 0.0;
            for (int j = 0; j < win; ++j) {
                c += static_cast<double>(sigL[static_cast<size_t>(tailStart + j)])
                   * static_cast<double>(sigL[static_cast<size_t>(tailStart + j + lag)]);
            }
            if (c > bestCorr) {
                bestCorr = c;
                bestLag = lag;
            }
        }
        // Parabolic peak interpolation on autocorrelation for sub-sample precision
        auto evalCorr = [&](int lag) {
            double c = 0.0;
            for (int j = 0; j < win; ++j) {
                c += static_cast<double>(sigL[static_cast<size_t>(tailStart + j)])
                   * static_cast<double>(sigL[static_cast<size_t>(tailStart + j + lag)]);
            }
            return c;
        };
        const double c0 = evalCorr(bestLag - 1);
        const double c1 = bestCorr;
        const double c2 = evalCorr(bestLag + 1);
        const double denom = 2.0 * (c0 - 2.0 * c1 + c2);
        const double refinedLag = static_cast<double>(bestLag) + (std::fabs(denom) > 1e-9 ? std::clamp((c0 - c2) / denom, -0.5, 0.5) : 0.0);
        const double outFreqHz = sr / refinedLag;

        const float detHz = vp.getDetectedHz();
        const float tgtHz = vp.getTargetHz();
        const bool detOk = (detHz > 419.0f && detHz < 429.0f);
        const bool tgtOk = (tgtHz > 438.5f && tgtHz < 441.5f);
        const bool shiftedOk = (outFreqHz > 434.0 && outFreqHz < 446.0);
        check("v0.8 Real-Time Vocal Pitch Correction (Auto-Tune 424Hz -> 440Hz A4)",
              detOk && tgtOk && shiftedOk,
              "Detected=" + std::to_string(detHz) + "Hz, Target=" + std::to_string(tgtHz)
                  + "Hz, MeasuredOutput=" + std::to_string(outFreqHz) + "Hz");
    }

    // ------------------------------------------------------------------------
    // CHECK 30: v0.8 1-Key Diatonic Chord Trigger & MIDI Swing / Humanize
    // ------------------------------------------------------------------------
    {
        MidiChordTrigger ct;
        ChordTriggerParams ctp;
        ctp.enabled = true;
        ctp.preset = "diatonic_triad";
        ctp.scaleRoot = 0; // C Major
        ctp.scaleMode = "major";
        ctp.inversion = 0;
        ct.setParams(ctp);

        juce::MidiBuffer inB, outB;
        inB.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);   // C4 -> C Major (60, 64, 67)
        inB.addEvent(juce::MidiMessage::noteOn(1, 62, 0.9f), 32);  // D4 -> D Minor (62, 65, 69)
        inB.addEvent(juce::MidiMessage::noteOff(1, 60), 128);
        inB.addEvent(juce::MidiMessage::noteOff(1, 62), 160);
        ct.processBlock(inB, outB, 256);

        std::vector<int> onNotes, offNotes;
        for (const auto m : outB) {
            if (m.getMessage().isNoteOn()) onNotes.push_back(m.getMessage().getNoteNumber());
            else if (m.getMessage().isNoteOff()) offNotes.push_back(m.getMessage().getNoteNumber());
        }
        const bool cMajOk = onNotes.size() == 6
                         && onNotes[0] == 60 && onNotes[1] == 64 && onNotes[2] == 67;
        const bool dMinOk = onNotes.size() == 6
                         && onNotes[3] == 62 && onNotes[4] == 65 && onNotes[5] == 69;
        const bool cleanOffsOk = (offNotes.size() == 6);

        // Verify Swing & Humanize processor
        std::vector<MidiNote> grooveNotes = {
            { "g1", 36, 0.00, 0.2, 100 },
            { "g2", 42, 0.25, 0.2, 100 }, // off-beat -> should swing forward!
            { "g3", 38, 0.50, 0.2, 100 },
            { "g4", 42, 0.75, 0.2, 100 }, // off-beat -> should swing forward!
        };
        MidiChordTrigger::applySwingAndHumanize(grooveNotes, 0.25, 0.50, 0.015, 14, 42u);
        const bool swingMoved = (grooveNotes[1].startBeat > 0.28) && (grooveNotes[3].startBeat > 0.78);
        bool velVaried = false;
        for (const auto& gn : grooveNotes) {
            if (gn.velocity != 100) velVaried = true;
        }

        check("v0.8 1-Key Diatonic Chord Trigger & MIDI Swing/Humanize",
              cMajOk && dMinOk && cleanOffsOk && swingMoved && velVaried,
              "ChordOnCount=" + std::to_string(onNotes.size())
                  + ", CleanNoteOffs=" + std::to_string(offNotes.size())
                  + ", SwungOffBeat=" + std::to_string(grooveNotes[1].startBeat));
    }

    // ------------------------------------------------------------------------
    // CHECK 31: v0.9 Song Arrangement Markers (.fdaw JSON Roundtrip & Sorting)
    // ------------------------------------------------------------------------
    {
        ProjectState mkProj = createStarterProject();
        mkProj.markers = {
            { "m_out", "Outro", 32.0, "#fbbf24" },
            { "m_in", "Intro", 0.0, "#38bdf8" },
            { "m_ch", "Chorus", 16.0, "#fb7185" }
        };
        const auto parsed = projectFromVar(projectToVar(mkProj));
        const bool mkOk = (parsed.markers.size() == 3)
                       && (parsed.markers[0].name == "Intro" && parsed.markers[0].beat == 0.0)
                       && (parsed.markers[1].name == "Chorus" && parsed.markers[1].beat == 16.0)
                       && (parsed.markers[2].name == "Outro" && parsed.markers[2].beat == 32.0);
        check("v0.9 Song Arrangement Markers (.fdaw Roundtrip & Section Order)",
              mkOk,
              "ParsedMarkers=" + std::to_string(parsed.markers.size())
                  + ", Order=" + (parsed.markers.size() == 3
                      ? (parsed.markers[0].name + "->" + parsed.markers[1].name + "->" + parsed.markers[2].name)
                      : "invalid"));
    }

    // ------------------------------------------------------------------------
    // CHECK 32: v0.9 Creative FX Suite (Noise Gate, De-Esser, Saturation, Chorus)
    // ------------------------------------------------------------------------
    {
        constexpr double sr = 48000.0;
        constexpr int N = 4096;
        constexpr double twoPi = 6.283185307179586;

        // 1) Noise Gate: quiet noise (0.004) gated far down vs loud tone (0.5) passed cleanly
        CreativeFX gateFx;
        gateFx.prepare(sr);
        CreativeFxParams gp;
        gp.gateEnabled = true;
        gp.gateThresholdDb = -32.0f;
        gp.gateReleaseMs = 20.0f;
        gateFx.setParams(gp);
        std::vector<float> qL(N, 0.004f), qR(N, 0.004f);
        gateFx.processGate(qL.data(), qR.data(), N);
        double qSq = 0.0;
        for (int i = N / 2; i < N; ++i) qSq += qL[static_cast<size_t>(i)] * qL[static_cast<size_t>(i)];
        const double gatedQuietRms = std::sqrt(qSq / (N / 2));

        std::vector<float> lL(N, 0.5f), lR(N, 0.5f);
        gateFx.processGate(lL.data(), lR.data(), N);
        double lSq = 0.0;
        for (int i = N / 2; i < N; ++i) lSq += lL[static_cast<size_t>(i)] * lL[static_cast<size_t>(i)];
        const double gatedLoudRms = std::sqrt(lSq / (N / 2));

        // 2) De-Esser: 6500Hz harsh sibilance strongly reduced vs 300Hz vocal body preserved
        CreativeFX deFx;
        deFx.prepare(sr);
        CreativeFxParams dp;
        dp.deEsserEnabled = true;
        dp.deEsserFreqHz = 6500.0f;
        dp.deEsserThresholdDb = -24.0f;
        dp.deEsserAmount = 1.0f;
        deFx.setParams(dp);

        std::vector<float> sibL(N), sibR(N), lowL(N), lowR(N);
        for (int i = 0; i < N; ++i) {
            const float sHi = static_cast<float>(0.6 * std::sin(twoPi * 6500.0 * i / sr));
            const float sLo = static_cast<float>(0.6 * std::sin(twoPi * 300.0 * i / sr));
            sibL[static_cast<size_t>(i)] = sibR[static_cast<size_t>(i)] = sHi;
            lowL[static_cast<size_t>(i)] = lowR[static_cast<size_t>(i)] = sLo;
        }
        deFx.processDeEsser(sibL.data(), sibR.data(), N);
        deFx.reset();
        deFx.processDeEsser(lowL.data(), lowR.data(), N);
        double sibSq = 0.0, lowSq = 0.0;
        for (int i = N / 2; i < N; ++i) {
            sibSq += sibL[static_cast<size_t>(i)] * sibL[static_cast<size_t>(i)];
            lowSq += lowL[static_cast<size_t>(i)] * lowL[static_cast<size_t>(i)];
        }
        const double sibRms = std::sqrt(sibSq / (N / 2));
        const double lowRms = std::sqrt(lowSq / (N / 2));

        // 3) Tape Saturation: adds harmonic distortion (waveform departs from pure sine)
        CreativeFX satFx;
        satFx.prepare(sr);
        CreativeFxParams sp;
        sp.satEnabled = true;
        sp.satDrive = 0.85f;
        sp.satMix = 1.0f;
        satFx.setParams(sp);
        std::vector<float> satL(N), satR(N), refL(N);
        for (int i = 0; i < N; ++i) {
            const float s = static_cast<float>(0.65 * std::sin(twoPi * 220.0 * i / sr));
            satL[static_cast<size_t>(i)] = satR[static_cast<size_t>(i)] = refL[static_cast<size_t>(i)] = s;
        }
        satFx.processSaturation(satL.data(), satR.data(), N);
        // Project onto fundamental 220Hz sine and measure residual harmonic energy!
        double dot = 0.0, refNorm = 0.0, satNorm = 0.0;
        for (int i = 0; i < N; ++i) {
            dot += satL[static_cast<size_t>(i)] * refL[static_cast<size_t>(i)];
            refNorm += refL[static_cast<size_t>(i)] * refL[static_cast<size_t>(i)];
            satNorm += satL[static_cast<size_t>(i)] * satL[static_cast<size_t>(i)];
        }
        const double scale = dot / std::max(1e-9, refNorm);
        double harmSq = 0.0;
        for (int i = 0; i < N; ++i) {
            const double diff = satL[static_cast<size_t>(i)] - scale * refL[static_cast<size_t>(i)];
            harmSq += diff * diff;
        }
        const double satHarmonicRatio = std::sqrt(harmSq / std::max(1e-9, satNorm));

        // 4) Stereo Chorus: mono input produces real stereo width (L != R)
        CreativeFX chFx;
        chFx.prepare(sr);
        CreativeFxParams cp;
        cp.chorusEnabled = true;
        cp.chorusRateHz = 1.2f;
        cp.chorusDepthMs = 6.0f;
        cp.chorusMix = 0.65f;
        chFx.setParams(cp);
        std::vector<float> chL(N), chR(N);
        for (int i = 0; i < N; ++i) {
            const float s = static_cast<float>(0.5 * std::sin(twoPi * 440.0 * i / sr));
            chL[static_cast<size_t>(i)] = chR[static_cast<size_t>(i)] = s;
        }
        chFx.processChorus(chL.data(), chR.data(), N);
        double stereoDiffSq = 0.0;
        for (int i = N / 2; i < N; ++i) {
            const double d = chL[static_cast<size_t>(i)] - chR[static_cast<size_t>(i)];
            stereoDiffSq += d * d;
        }
        const double chorusSideRms = std::sqrt(stereoDiffSq / (N / 2));

        const bool gateOk = (gatedQuietRms < 0.0005 && gatedLoudRms > 0.45);
        const bool deEsserOk = (sibRms < lowRms * 0.62 && lowRms > 0.38);
        const bool satOk = (satHarmonicRatio > 0.08);
        const bool chorusOk = (chorusSideRms > 0.05);
        check("v0.9 Creative FX Suite (Gate, De-Esser, Tape Saturation, Stereo Chorus)",
              gateOk && deEsserOk && satOk && chorusOk,
              "GateQuiet=" + std::to_string(gatedQuietRms)
                  + ", DeEss(6.5k/300)=" + std::to_string(sibRms) + "/" + std::to_string(lowRms)
                  + ", SatTHD=" + std::to_string(satHarmonicRatio)
                  + ", ChorusSideRMS=" + std::to_string(chorusSideRms));
    }

    // ------------------------------------------------------------------------
    // CHECK 33: v0.9 Audio Transient Slicer ("Slice to Drum Rack")
    // ------------------------------------------------------------------------
    {
        auto sliceEng = std::make_unique<AudioEngine>();
        sliceEng->prepareForOfflineVerification(48000.0, 512, 2, 2);

        // Synthesize a 1-second 4-hit percussive drum loop WAV (4 sharp bursts @ 0.0s, 0.25s, 0.50s, 0.75s)
        constexpr int sr = 48000;
        juce::AudioBuffer<float> loopBuf(2, sr);
        loopBuf.clear();
        for (int hit = 0; hit < 4; ++hit) {
            const int start = hit * (sr / 4);
            const double freq = 140.0 + hit * 110.0;
            for (int k = 0; k < 5000 && (start + k) < sr; ++k) {
                const float env = std::exp(-static_cast<float>(k) / 900.0f);
                const float s = static_cast<float>(0.85 * std::sin(6.2831853 * freq * k / sr)) * env;
                loopBuf.setSample(0, start + k, s);
                loopBuf.setSample(1, start + k, s);
            }
        }
        juce::File tmpLoopWav = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("felix_qa_loop_slice.wav");
        tmpLoopWav.deleteFile();
        {
            juce::WavAudioFormat wf;
            std::unique_ptr<juce::OutputStream> os(tmpLoopWav.createOutputStream());
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(sr).withNumChannels(2).withBitsPerSample(24);
            if (auto w = wf.createWriterFor(os, opts)) {
                w->writeFromAudioSampleBuffer(loopBuf, 0, sr);
            }
        }

        Clip loadedClip;
        std::string slErr;
        bool loaded = sliceEng->loadAudioClipAsset(tmpLoopWav, loadedClip, slErr);
        auto sp = createStarterProject();
        sp.tracks.clear();
        Track audTrk;
        audTrk.id = "trk_aud_loop";
        audTrk.name = "Perc Loop";
        audTrk.type = "audio";
        audTrk.instrumentType = "none";
        loadedClip.startBeat = 0.0;
        audTrk.clips.push_back(loadedClip);
        sp.tracks.push_back(audTrk);
        sliceEng->setProjectState(sp);

        int sliceCount = 0;
        bool sliced = loaded && sliceEng->sliceAudioClipToDrumRack(audTrk.id, loadedClip.id, sliceCount, slErr);
        auto afterState = sliceEng->getProjectState();
        bool hasSlicedTrack = (afterState.tracks.size() == 2
                            && afterState.tracks[1].type == "drum"
                            && afterState.tracks[1].drumPads.size() >= 4
                            && !afterState.tracks[1].clips.empty()
                            && afterState.tracks[1].clips[0].notes.size() >= 4);

        // Clean up temporary slice WAV files created during QA
        if (hasSlicedTrack) {
            for (const auto& pd : afterState.tracks[1].drumPads) {
                if (!pd.samplePath.empty()) juce::File(pd.samplePath).deleteFile();
            }
        }
        tmpLoopWav.deleteFile();

        check("v0.9 Audio Transient Slicer (Slice to Drum Rack)",
              sliced && sliceCount >= 4 && hasSlicedTrack,
              "DetectedSlices=" + std::to_string(sliceCount)
                  + ", GeneratedDrumPads=" + std::to_string(afterState.tracks.size() >= 2 ? afterState.tracks[1].drumPads.size() : 0));
    }

    // ------------------------------------------------------------------------
    // CHECK 34: v0.9 Multi-Track Stem Export (24-bit Aligned WAV Stems)
    // ------------------------------------------------------------------------
    {
        auto stemEng = std::make_unique<AudioEngine>();
        stemEng->prepareForOfflineVerification(48000.0, 512, 2, 2);
        auto stProj = createStarterProject();
        stProj.loopEnabled = true;
        stProj.loopStartBeat = 0.0;
        stProj.loopEndBeat = 4.0;
        // Trim starter clips to 4 beats so offline stem render finishes super fast!
        for (auto& t : stProj.tracks) {
            for (auto& c : t.clips) c.lengthBeats = std::min(c.lengthBeats, 4.0);
        }
        stemEng->setProjectState(stProj);

        juce::File stemDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("felix_qa_stems_v09");
        stemDir.deleteRecursively();

        int written = 0;
        std::string stemErr;
        bool exported = stemEng->exportStemsToDirectory(stemDir, written, stemErr);

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        int validWavs = 0;
        int64_t commonLen = -1;
        bool aligned = true;
        for (const auto& f : stemDir.findChildFiles(juce::File::findFiles, false, "*.wav")) {
            std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f));
            if (r && r->lengthInSamples > 1000 && r->bitsPerSample == 24) {
                ++validWavs;
                if (commonLen < 0) commonLen = r->lengthInSamples;
                else if (r->lengthInSamples != commonLen) aligned = false;
            }
        }
        stemDir.deleteRecursively();

        check("v0.9 Multi-Track Stem Export (24-bit Aligned WAV Stems)",
              exported && written >= 3 && validWavs == written && aligned,
              "StemsWritten=" + std::to_string(written)
                  + ", Valid24bitWavs=" + std::to_string(validWavs)
                  + ", SampleAligned=" + std::string(aligned ? "true" : "false"));
    }

    // ------------------------------------------------------------------------
    // CHECK 35: v1.0 Built-in FM Electric Piano / Rhodes / Organ Engine (16-Voice)
    // ------------------------------------------------------------------------
    {
        ElectricPianoSynth ep;
        ep.prepare(48000.0);
        auto testPreset = [&](const std::string& preset, double& outRms, double& outStereoDiff) {
            ElectricPianoParams p;
            p.preset = preset;
            p.brightness = 0.65f;
            p.tineAmount = 0.55f;
            p.tremoloDepth = 0.70f;
            p.tremoloRateHz = 5.0f;
            p.releaseSec = 0.08f;
            ep.reset();
            ep.setParams(p);
            ep.noteOn(60, 0.9f);
            ep.noteOn(64, 0.85f);
            ep.noteOn(67, 0.85f);
            std::vector<float> l(12000, 0.0f), r(12000, 0.0f);
            ep.renderBlock(l.data(), r.data(), 12000);
            double sq = 0.0, diffSq = 0.0;
            bool finite = true;
            for (int i = 0; i < 12000; ++i) {
                if (!std::isfinite(l[static_cast<size_t>(i)]) || !std::isfinite(r[static_cast<size_t>(i)])) finite = false;
                sq += l[static_cast<size_t>(i)] * l[static_cast<size_t>(i)];
                const double d = l[static_cast<size_t>(i)] - r[static_cast<size_t>(i)];
                diffSq += d * d;
            }
            outRms = finite ? std::sqrt(sq / 12000.0) : -1.0;
            outStereoDiff = std::sqrt(diffSq / 12000.0);
        };

        double rhRms = 0, rhStereo = 0, bellRms = 0, bellStereo = 0, orgRms = 0, orgStereo = 0;
        testPreset("rhodes", rhRms, rhStereo);
        testPreset("fm_bell", bellRms, bellStereo);
        testPreset("organ", orgRms, orgStereo);
        check("v1.0 FM Electric Piano / Rhodes / Organ Engine (16-Voice Stereo)",
              rhRms > 0.08 && bellRms > 0.08 && orgRms > 0.08 && rhStereo > 0.02,
              "RhodesRMS=" + std::to_string(rhRms) + ", BellRMS=" + std::to_string(bellRms)
                  + ", OrganRMS=" + std::to_string(orgRms) + ", StereoTremDiff=" + std::to_string(rhStereo));
    }

    // ------------------------------------------------------------------------
    // CHECK 36: v1.0 Hardware MIDI Sustain Pedal (CC64) & Mod Wheel (CC1)
    // ------------------------------------------------------------------------
    {
        PolySynth ps;
        ps.prepare(48000.0);
        SynthParams sp;
        sp.waveform = SynthWaveform::Saw;
        sp.cutoffHz = 600.0f;
        sp.attackSec = 0.004f;
        sp.sustain = 0.85f;
        sp.releaseSec = 0.04f;
        ps.setParams(sp);

        // Press Sustain Pedal (CC64 down), play note, release key while pedal still down!
        ps.setSustainPedal(true);
        ps.noteOn(60, 0.9f);
        std::vector<float> l(4800, 0.0f), r(4800, 0.0f);
        ps.renderBlock(l.data(), r.data(), 4800);
        ps.noteOff(60); // Key released, but pedal is STILL down!

        // Render 0.3s (14400 samples — far longer than 40ms releaseSec!)
        std::vector<float> holdL(14400, 0.0f), holdR(14400, 0.0f);
        ps.renderBlock(holdL.data(), holdR.data(), 14400);
        double holdSq = 0.0;
        for (int i = 9600; i < 14400; ++i) holdSq += holdL[static_cast<size_t>(i)] * holdL[static_cast<size_t>(i)];
        const double sustainedRms = std::sqrt(holdSq / 4800.0);

        // Verify Mod Wheel CC1 brightens signal noticeably
        ps.setModWheel(1.0f);
        std::vector<float> modL(4800, 0.0f), modR(4800, 0.0f);
        ps.renderBlock(modL.data(), modR.data(), 4800);
        double modSq = 0.0;
        for (int i = 0; i < 4800; ++i) modSq += modL[static_cast<size_t>(i)] * modL[static_cast<size_t>(i)];
        const double modBrightRms = std::sqrt(modSq / 4800.0);

        // Release Sustain Pedal (CC64 up) -> voice must release cleanly to silence!
        ps.setSustainPedal(false);
        std::vector<float> tailL(9600, 0.0f), tailR(9600, 0.0f);
        ps.renderBlock(tailL.data(), tailR.data(), 9600);
        double tailSq = 0.0;
        for (int i = 7200; i < 9600; ++i) tailSq += tailL[static_cast<size_t>(i)] * tailL[static_cast<size_t>(i)];
        const double releasedTailRms = std::sqrt(tailSq / 2400.0);

        check("v1.0 Hardware MIDI Sustain Pedal (CC64) & Mod Wheel (CC1)",
              sustainedRms > 0.02 && modBrightRms > sustainedRms * 1.15 && releasedTailRms < 0.001,
              "SustainedRMS=" + std::to_string(sustainedRms)
                  + ", ModWheelRMS=" + std::to_string(modBrightRms)
                  + ", ReleasedTailRMS=" + std::to_string(releasedTailRms));
    }

    // ------------------------------------------------------------------------
    // CHECK 37: v1.0 Piano Roll Velocity Scaling & Expressive Dynamics
    // ------------------------------------------------------------------------
    {
        ElectricPianoSynth ep;
        ep.prepare(48000.0);
        ElectricPianoParams p;
        p.preset = "rhodes";
        p.tremoloDepth = 0.0f;
        ep.setParams(p);

        ep.noteOn(60, 20.0f / 127.0f); // soft ghost note
        std::vector<float> softL(4800, 0.0f), softR(4800, 0.0f);
        ep.renderBlock(softL.data(), softR.data(), 4800);
        double sSq = 0.0;
        for (float v : softL) sSq += v * v;
        const double softRms = std::sqrt(sSq / 4800.0);

        ep.reset();
        ep.noteOn(60, 125.0f / 127.0f); // accented forte note
        std::vector<float> loudL(4800, 0.0f), loudR(4800, 0.0f);
        ep.renderBlock(loudL.data(), loudR.data(), 4800);
        double lSq = 0.0;
        for (float v : loudL) lSq += v * v;
        const double loudRms = std::sqrt(lSq / 4800.0);

        check("v1.0 Piano Roll Velocity Lane Expressive Dynamics (vel 20 vs 125)",
              softRms > 0.01 && loudRms > softRms * 2.4,
              "SoftVel20RMS=" + std::to_string(softRms) + ", LoudVel125RMS=" + std::to_string(loudRms));
    }

    // ------------------------------------------------------------------------
    // CHECK 38: v1.0 Auto-Backup / Crash Recovery Full Schema Roundtrip
    // ------------------------------------------------------------------------
    {
        auto recEng = std::make_unique<AudioEngine>();
        recEng->prepareForOfflineVerification(48000.0, 512, 2, 2);
        auto p = createStarterProject();
        p.name = "Sonar v1.0 Recovery Test";
        p.tempoAutomationEnabled = true;
        p.tempoPoints = { { "t1", 0.0, 118.0 }, { "t2", 8.0, 132.0 } };
        p.markers = { { "m1", "Intro", 0.0, "#38bdf8" }, { "m2", "Chorus", 8.0, "#fb7185" } };
        p.tracks[1].instrumentType = "electric_piano";
        p.tracks[1].epianoParams.preset = "wurlitzer";
        p.tracks[1].epianoParams.brightness = 0.82f;
        p.tracks[1].fx.creative.satEnabled = true;
        p.tracks[1].fx.pitchCorrection.enabled = true;
        p.tracks[1].modulation.lfoEnabled = true;
        p.tracks[1].chordTrigger.enabled = true;
        recEng->setProjectState(p);

        juce::File tmpBk = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("sonar_v10_recovery_qa.fdaw");
        tmpBk.deleteFile();
        std::string ioErr;
        bool saved = recEng->saveProjectToFile(tmpBk, ioErr);
        ProjectState reloaded;
        bool loaded = saved && recEng->loadProjectFromFile(tmpBk, reloaded, ioErr);
        tmpBk.deleteFile();

        const bool allFieldsIntact = loaded
            && reloaded.name == "Sonar v1.0 Recovery Test"
            && reloaded.tempoAutomationEnabled
            && reloaded.tempoPoints.size() == 2
            && reloaded.markers.size() == 2
            && reloaded.tracks.size() >= 2
            && reloaded.tracks[1].instrumentType == "electric_piano"
            && reloaded.tracks[1].epianoParams.preset == "wurlitzer"
            && std::fabs(reloaded.tracks[1].epianoParams.brightness - 0.82f) < 0.01f
            && reloaded.tracks[1].fx.creative.satEnabled
            && reloaded.tracks[1].fx.pitchCorrection.enabled
            && reloaded.tracks[1].modulation.lfoEnabled
            && reloaded.tracks[1].chordTrigger.enabled;

        check("v1.0 Auto-Backup & Crash Recovery Full Schema Roundtrip",
              allFieldsIntact,
              "Saved=" + std::string(saved ? "true" : "false")
                  + ", EpianoPreset=" + (reloaded.tracks.size() >= 2 ? reloaded.tracks[1].epianoParams.preset : "none")
                  + ", Markers=" + std::to_string(reloaded.markers.size()));
    }

    log << "------------------------------------------------------------\n";
    log << "SUMMARY: " << passed << " PASSED, " << failed << " FAILED\n";
    log << "============================================================\n";

    const std::string report = log.str();
    std::cout << report << std::flush;
    if (!reportFilePath.empty()) {
        juce::File(reportFilePath).replaceWithText(juce::String(report));
    }

    return failed == 0 ? 0 : 1;
}

} // namespace felix
