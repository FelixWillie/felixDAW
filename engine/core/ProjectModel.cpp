#include "ProjectModel.h"
#include <algorithm>

namespace felix {

namespace {

std::string waveformToString(SynthWaveform wf) {
    switch (wf) {
        case SynthWaveform::Saw:      return "saw";
        case SynthWaveform::Square:   return "square";
        case SynthWaveform::Triangle: return "triangle";
        case SynthWaveform::Sine:     return "sine";
    }
    return "saw";
}

SynthWaveform waveformFromString(const std::string& s) {
    if (s == "square")   return SynthWaveform::Square;
    if (s == "triangle") return SynthWaveform::Triangle;
    if (s == "sine")     return SynthWaveform::Sine;
    return SynthWaveform::Saw;
}

std::string getStr(const juce::var& obj, const char* key, const std::string& fallback = "") {
    if (auto* d = obj.getDynamicObject()) {
        if (d->hasProperty(key)) return d->getProperty(key).toString().toStdString();
    }
    return fallback;
}

double getDbl(const juce::var& obj, const char* key, double fallback = 0.0) {
    if (auto* d = obj.getDynamicObject()) {
        if (d->hasProperty(key)) return static_cast<double>(d->getProperty(key));
    }
    return fallback;
}

float getFlt(const juce::var& obj, const char* key, float fallback = 0.0f) {
    return static_cast<float>(getDbl(obj, key, static_cast<double>(fallback)));
}

int getInt(const juce::var& obj, const char* key, int fallback = 0) {
    if (auto* d = obj.getDynamicObject()) {
        if (d->hasProperty(key)) return static_cast<int>(d->getProperty(key));
    }
    return fallback;
}

bool getBool(const juce::var& obj, const char* key, bool fallback = false) {
    if (auto* d = obj.getDynamicObject()) {
        if (d->hasProperty(key)) return static_cast<bool>(d->getProperty(key));
    }
    return fallback;
}

juce::var synthParamsToVar(const SynthParams& p) {
    auto* o = new juce::DynamicObject();
    o->setProperty("waveform", juce::String(waveformToString(p.waveform)));
    o->setProperty("cutoffHz", p.cutoffHz);
    o->setProperty("resonance", p.resonance);
    o->setProperty("attackSec", p.attackSec);
    o->setProperty("decaySec", p.decaySec);
    o->setProperty("sustain", p.sustain);
    o->setProperty("releaseSec", p.releaseSec);
    o->setProperty("detuneCents", p.detuneCents);
    o->setProperty("gainDb", p.gainDb);
    return juce::var(o);
}

SynthParams synthParamsFromVar(const juce::var& v) {
    SynthParams p;
    p.waveform = waveformFromString(getStr(v, "waveform", "saw"));
    p.cutoffHz = getFlt(v, "cutoffHz", 3200.0f);
    p.resonance = getFlt(v, "resonance", 0.25f);
    p.attackSec = getFlt(v, "attackSec", 0.012f);
    p.decaySec = getFlt(v, "decaySec", 0.18f);
    p.sustain = getFlt(v, "sustain", 0.65f);
    p.releaseSec = getFlt(v, "releaseSec", 0.25f);
    p.detuneCents = getFlt(v, "detuneCents", 6.0f);
    p.gainDb = getFlt(v, "gainDb", -4.0f);
    return p;
}

juce::var fxParamsToVar(const ChannelStripParams& fx) {
    auto* o = new juce::DynamicObject();
    {
        auto* cr = new juce::DynamicObject();
        cr->setProperty("gateEnabled", fx.creative.gateEnabled);
        cr->setProperty("gateThresholdDb", fx.creative.gateThresholdDb);
        cr->setProperty("gateReleaseMs", fx.creative.gateReleaseMs);
        cr->setProperty("deEsserEnabled", fx.creative.deEsserEnabled);
        cr->setProperty("deEsserFreqHz", fx.creative.deEsserFreqHz);
        cr->setProperty("deEsserThresholdDb", fx.creative.deEsserThresholdDb);
        cr->setProperty("deEsserAmount", fx.creative.deEsserAmount);
        cr->setProperty("satEnabled", fx.creative.satEnabled);
        cr->setProperty("satDrive", fx.creative.satDrive);
        cr->setProperty("satMix", fx.creative.satMix);
        cr->setProperty("chorusEnabled", fx.creative.chorusEnabled);
        cr->setProperty("chorusRateHz", fx.creative.chorusRateHz);
        cr->setProperty("chorusDepthMs", fx.creative.chorusDepthMs);
        cr->setProperty("chorusMix", fx.creative.chorusMix);
        o->setProperty("creative", juce::var(cr));
    }
    {
        auto* pc = new juce::DynamicObject();
        pc->setProperty("enabled", fx.pitchCorrection.enabled);
        pc->setProperty("keyRoot", fx.pitchCorrection.keyRoot);
        pc->setProperty("scale", juce::String(fx.pitchCorrection.scale));
        pc->setProperty("retuneSpeedMs", fx.pitchCorrection.retuneSpeedMs);
        pc->setProperty("amount", fx.pitchCorrection.amount);
        pc->setProperty("mix", fx.pitchCorrection.mix);
        o->setProperty("pitchCorrection", juce::var(pc));
    }
    o->setProperty("eqEnabled", fx.eqEnabled);
    o->setProperty("eqLowDb", fx.eqLowDb);
    o->setProperty("eqMidDb", fx.eqMidDb);
    o->setProperty("eqHighDb", fx.eqHighDb);
    {
        auto* peq = new juce::DynamicObject();
        peq->setProperty("enabled", fx.paramEq.enabled);
        juce::Array<juce::var> bArr;
        for (const auto& bd : fx.paramEq.bands) {
            auto* bo = new juce::DynamicObject();
            bo->setProperty("type", static_cast<int>(bd.type));
            bo->setProperty("enabled", bd.enabled);
            bo->setProperty("freqHz", bd.freqHz);
            bo->setProperty("gainDb", bd.gainDb);
            bo->setProperty("q", bd.q);
            bArr.add(juce::var(bo));
        }
        peq->setProperty("bands", bArr);
        o->setProperty("paramEq", juce::var(peq));
    }
    o->setProperty("compEnabled", fx.compEnabled);
    o->setProperty("compThresholdDb", fx.compThresholdDb);
    o->setProperty("compRatio", fx.compRatio);
    o->setProperty("compSidechainTrackId", juce::String(fx.compSidechainTrackId));
    o->setProperty("delayEnabled", fx.delayEnabled);
    o->setProperty("delayTimeBeats", fx.delayTimeBeats);
    o->setProperty("delayFeedback", fx.delayFeedback);
    o->setProperty("delayMix", fx.delayMix);
    o->setProperty("reverbEnabled", fx.reverbEnabled);
    o->setProperty("reverbRoomSize", fx.reverbRoomSize);
    o->setProperty("reverbDamping", fx.reverbDamping);
    o->setProperty("reverbMix", fx.reverbMix);
    return juce::var(o);
}

ChannelStripParams fxParamsFromVar(const juce::var& v) {
    ChannelStripParams fx;
    if (auto* d = v.getDynamicObject()) {
        auto crVar = d->getProperty("creative");
        if (crVar.isObject()) {
            fx.creative.gateEnabled = getBool(crVar, "gateEnabled", false);
            fx.creative.gateThresholdDb = std::clamp(getFlt(crVar, "gateThresholdDb", -40.0f), -70.0f, -3.0f);
            fx.creative.gateReleaseMs = std::clamp(getFlt(crVar, "gateReleaseMs", 80.0f), 10.0f, 500.0f);
            fx.creative.deEsserEnabled = getBool(crVar, "deEsserEnabled", false);
            fx.creative.deEsserFreqHz = std::clamp(getFlt(crVar, "deEsserFreqHz", 6500.0f), 3000.0f, 12000.0f);
            fx.creative.deEsserThresholdDb = std::clamp(getFlt(crVar, "deEsserThresholdDb", -18.0f), -40.0f, 0.0f);
            fx.creative.deEsserAmount = std::clamp(getFlt(crVar, "deEsserAmount", 0.65f), 0.0f, 1.0f);
            fx.creative.satEnabled = getBool(crVar, "satEnabled", false);
            fx.creative.satDrive = std::clamp(getFlt(crVar, "satDrive", 0.35f), 0.0f, 1.0f);
            fx.creative.satMix = std::clamp(getFlt(crVar, "satMix", 0.65f), 0.0f, 1.0f);
            fx.creative.chorusEnabled = getBool(crVar, "chorusEnabled", false);
            fx.creative.chorusRateHz = std::clamp(getFlt(crVar, "chorusRateHz", 0.85f), 0.05f, 8.0f);
            fx.creative.chorusDepthMs = std::clamp(getFlt(crVar, "chorusDepthMs", 4.5f), 0.3f, 15.0f);
            fx.creative.chorusMix = std::clamp(getFlt(crVar, "chorusMix", 0.40f), 0.0f, 0.90f);
        }
        auto pcVar = d->getProperty("pitchCorrection");
        if (pcVar.isObject()) {
            fx.pitchCorrection.enabled = getBool(pcVar, "enabled", false);
            fx.pitchCorrection.keyRoot = std::clamp(getInt(pcVar, "keyRoot", 0), 0, 11);
            fx.pitchCorrection.scale = getStr(pcVar, "scale", "major");
            fx.pitchCorrection.retuneSpeedMs = std::clamp(getFlt(pcVar, "retuneSpeedMs", 25.0f), 1.0f, 200.0f);
            fx.pitchCorrection.amount = std::clamp(getFlt(pcVar, "amount", 1.0f), 0.0f, 1.0f);
            fx.pitchCorrection.mix = std::clamp(getFlt(pcVar, "mix", 1.0f), 0.0f, 1.0f);
        }
    }
    fx.eqEnabled = getBool(v, "eqEnabled", true);
    fx.eqLowDb = getFlt(v, "eqLowDb", 0.0f);
    fx.eqMidDb = getFlt(v, "eqMidDb", 0.0f);
    fx.eqHighDb = getFlt(v, "eqHighDb", 0.0f);
    if (auto* d = v.getDynamicObject()) {
        auto peqVar = d->getProperty("paramEq");
        if (peqVar.isObject()) {
            fx.paramEq.enabled = getBool(peqVar, "enabled", true);
            if (auto* pd = peqVar.getDynamicObject()) {
                if (auto* bArr = pd->getProperty("bands").getArray()) {
                    for (size_t i = 0; i < 5 && i < static_cast<size_t>(bArr->size()); ++i) {
                        const auto& bv = (*bArr)[static_cast<int>(i)];
                        fx.paramEq.bands[i].type = static_cast<EqBandType>(std::clamp(getInt(bv, "type", static_cast<int>(fx.paramEq.bands[i].type)), 0, 3));
                        fx.paramEq.bands[i].enabled = getBool(bv, "enabled", fx.paramEq.bands[i].enabled);
                        fx.paramEq.bands[i].freqHz = std::clamp(getFlt(bv, "freqHz", fx.paramEq.bands[i].freqHz), 20.0f, 18000.0f);
                        fx.paramEq.bands[i].gainDb = std::clamp(getFlt(bv, "gainDb", 0.0f), -18.0f, 18.0f);
                        fx.paramEq.bands[i].q = std::clamp(getFlt(bv, "q", 1.0f), 0.3f, 10.0f);
                    }
                }
            }
        }
    }
    fx.compEnabled = getBool(v, "compEnabled", false);
    fx.compThresholdDb = getFlt(v, "compThresholdDb", -16.0f);
    fx.compRatio = getFlt(v, "compRatio", 3.5f);
    fx.compSidechainTrackId = getStr(v, "compSidechainTrackId");
    fx.delayEnabled = getBool(v, "delayEnabled", false);
    fx.delayTimeBeats = getFlt(v, "delayTimeBeats", 0.5f);
    fx.delayFeedback = getFlt(v, "delayFeedback", 0.35f);
    fx.delayMix = getFlt(v, "delayMix", 0.22f);
    fx.reverbEnabled = getBool(v, "reverbEnabled", false);
    fx.reverbRoomSize = getFlt(v, "reverbRoomSize", 0.55f);
    fx.reverbDamping = getFlt(v, "reverbDamping", 0.45f);
    fx.reverbMix = getFlt(v, "reverbMix", 0.20f);
    return fx;
}

} // namespace

bool evaluateAutomationLane(const AutomationLane& lane, double beat, float& outValue) {
    if (!lane.enabled || lane.points.empty()) return false;
    if (lane.points.size() == 1) {
        outValue = lane.points[0].value;
        return true;
    }
    if (beat <= lane.points.front().beat) {
        outValue = lane.points.front().value;
        return true;
    }
    if (beat >= lane.points.back().beat) {
        outValue = lane.points.back().value;
        return true;
    }
    for (size_t i = 0; i + 1 < lane.points.size(); ++i) {
        const auto& a = lane.points[i];
        const auto& b = lane.points[i + 1];
        if (beat >= a.beat && beat <= b.beat) {
            const double span = b.beat - a.beat;
            if (span <= 1e-9) {
                outValue = b.value;
            } else {
                const float t = static_cast<float>((beat - a.beat) / span);
                outValue = a.value + t * (b.value - a.value);
            }
            return true;
        }
    }
    outValue = lane.points.back().value;
    return true;
}

double evaluateTempoAtBeat(const ProjectState& project, double beat) {
    if (!project.tempoAutomationEnabled || project.tempoPoints.empty()) {
        return std::clamp(project.bpm, 30.0, 300.0);
    }
    if (project.tempoPoints.size() == 1 || beat <= project.tempoPoints.front().beat) {
        return std::clamp(project.tempoPoints.front().bpm, 30.0, 300.0);
    }
    if (beat >= project.tempoPoints.back().beat) {
        return std::clamp(project.tempoPoints.back().bpm, 30.0, 300.0);
    }
    for (size_t i = 0; i + 1 < project.tempoPoints.size(); ++i) {
        const auto& a = project.tempoPoints[i];
        const auto& b = project.tempoPoints[i + 1];
        if (beat >= a.beat && beat <= b.beat) {
            const double span = b.beat - a.beat;
            if (span <= 1e-9) return std::clamp(b.bpm, 30.0, 300.0);
            const double t = (beat - a.beat) / span;
            return std::clamp(a.bpm + t * (b.bpm - a.bpm), 30.0, 300.0);
        }
    }
    return std::clamp(project.tempoPoints.back().bpm, 30.0, 300.0);
}

juce::var clipToVar(const Clip& c) {
    auto* o = new juce::DynamicObject();
    o->setProperty("id", juce::String(c.id));
    o->setProperty("kind", juce::String(c.kind));
    o->setProperty("name", juce::String(c.name));
    o->setProperty("startBeat", c.startBeat);
    o->setProperty("lengthBeats", c.lengthBeats);
    if (!c.color.empty()) o->setProperty("color", juce::String(c.color));

    if (c.kind == "midi") {
        juce::Array<juce::var> notesArr;
        for (const auto& n : c.notes) {
            auto* no = new juce::DynamicObject();
            no->setProperty("id", juce::String(n.id));
            no->setProperty("pitch", n.pitch);
            no->setProperty("startBeat", n.startBeat);
            no->setProperty("lengthBeats", n.lengthBeats);
            no->setProperty("velocity", n.velocity);
            notesArr.add(juce::var(no));
        }
        o->setProperty("notes", notesArr);
    } else {
        o->setProperty("filePath", juce::String(c.filePath));
        o->setProperty("offsetBeats", c.offsetBeats);
        o->setProperty("gainDb", c.gainDb);
        o->setProperty("pitchSemitones", c.pitchSemitones);
        o->setProperty("playbackRate", c.playbackRate);
        o->setProperty("warpEnabled", c.warpEnabled);
        o->setProperty("fadeInBeats", c.fadeInBeats);
        o->setProperty("fadeOutBeats", c.fadeOutBeats);
        o->setProperty("reversed", c.reversed);
        juce::Array<juce::var> peaksArr;
        for (float pk : c.peaks) peaksArr.add(pk);
        o->setProperty("peaks", peaksArr);

        if (!c.takes.empty()) {
            juce::Array<juce::var> takesArr;
            for (const auto& tk : c.takes) {
                auto* tko = new juce::DynamicObject();
                tko->setProperty("id", juce::String(tk.id));
                tko->setProperty("name", juce::String(tk.name));
                tko->setProperty("filePath", juce::String(tk.filePath));
                tko->setProperty("lengthBeats", tk.lengthBeats);
                juce::Array<juce::var> tpks;
                for (float pk : tk.peaks) tpks.add(pk);
                tko->setProperty("peaks", tpks);
                takesArr.add(juce::var(tko));
            }
            o->setProperty("takes", takesArr);
            o->setProperty("activeTakeIndex", c.activeTakeIndex);
        }
    }
    return juce::var(o);
}

Clip clipFromVar(const juce::var& v) {
    Clip c;
    c.id = getStr(v, "id");
    c.kind = getStr(v, "kind", "midi");
    c.name = getStr(v, "name", "Clip");
    c.startBeat = std::max(0.0, getDbl(v, "startBeat", 0.0));
    c.lengthBeats = std::max(0.25, getDbl(v, "lengthBeats", 4.0));
    c.color = getStr(v, "color");

    if (auto* d = v.getDynamicObject()) {
        if (auto* notesArr = d->getProperty("notes").getArray()) {
            for (const auto& nv : *notesArr) {
                MidiNote n;
                n.id = getStr(nv, "id");
                n.pitch = std::clamp(getInt(nv, "pitch", 60), 0, 127);
                n.startBeat = std::max(0.0, getDbl(nv, "startBeat", 0.0));
                n.lengthBeats = std::max(0.0625, getDbl(nv, "lengthBeats", 0.5));
                n.velocity = std::clamp(getInt(nv, "velocity", 100), 1, 127);
                c.notes.push_back(std::move(n));
            }
        }
        c.filePath = getStr(v, "filePath");
        c.offsetBeats = std::max(0.0, getDbl(v, "offsetBeats", 0.0));
        c.gainDb = getFlt(v, "gainDb", 0.0f);
        c.pitchSemitones = std::clamp(getFlt(v, "pitchSemitones", 0.0f), -24.0f, 24.0f);
        c.playbackRate = std::clamp(getFlt(v, "playbackRate", 1.0f), 0.25f, 4.0f);
        c.warpEnabled = getBool(v, "warpEnabled", false);
        c.fadeInBeats = std::max(0.0, getDbl(v, "fadeInBeats", 0.0));
        c.fadeOutBeats = std::max(0.0, getDbl(v, "fadeOutBeats", 0.0));
        c.reversed = getBool(v, "reversed", false);
        if (auto* peaksArr = d->getProperty("peaks").getArray()) {
            c.peaks.reserve(static_cast<size_t>(peaksArr->size()));
            for (const auto& pv : *peaksArr) {
                c.peaks.push_back(static_cast<float>(pv));
            }
        }
        c.activeTakeIndex = getInt(v, "activeTakeIndex", 0);
        if (auto* takesArr = d->getProperty("takes").getArray()) {
            for (const auto& tkv : *takesArr) {
                AudioTake tk;
                tk.id = getStr(tkv, "id");
                tk.name = getStr(tkv, "name", "Take");
                tk.filePath = getStr(tkv, "filePath");
                tk.lengthBeats = std::max(0.25, getDbl(tkv, "lengthBeats", 4.0));
                if (auto* td = tkv.getDynamicObject()) {
                    if (auto* tp = td->getProperty("peaks").getArray()) {
                        for (const auto& pv : *tp) tk.peaks.push_back(static_cast<float>(pv));
                    }
                }
                c.takes.push_back(std::move(tk));
            }
        }
    }
    return c;
}

juce::var projectToVar(const ProjectState& p) {
    auto* root = new juce::DynamicObject();
    root->setProperty("name", juce::String(p.name));
    root->setProperty("bpm", p.bpm);
    root->setProperty("tempoAutomationEnabled", p.tempoAutomationEnabled);
    {
        juce::Array<juce::var> tPts;
        for (const auto& tp : p.tempoPoints) {
            auto* tpo = new juce::DynamicObject();
            tpo->setProperty("id", juce::String(tp.id));
            tpo->setProperty("beat", tp.beat);
            tpo->setProperty("bpm", tp.bpm);
            tPts.add(juce::var(tpo));
        }
        root->setProperty("tempoPoints", tPts);
    }
    root->setProperty("timeSigNum", p.timeSigNum);
    root->setProperty("timeSigDen", p.timeSigDen);
    root->setProperty("loopEnabled", p.loopEnabled);
    root->setProperty("loopStartBeat", p.loopStartBeat);
    root->setProperty("loopEndBeat", p.loopEndBeat);
    root->setProperty("metronomeEnabled", p.metronomeEnabled);
    root->setProperty("masterVolumeDb", p.masterVolumeDb);

    {
        auto* mo = new juce::DynamicObject();
        mo->setProperty("volumeDb", p.masterBus.volumeDb);
        mo->setProperty("eqEnabled", p.masterBus.eqEnabled);
        mo->setProperty("eqLowDb", p.masterBus.eqLowDb);
        mo->setProperty("eqMidDb", p.masterBus.eqMidDb);
        mo->setProperty("eqHighDb", p.masterBus.eqHighDb);
        mo->setProperty("glueCompEnabled", p.masterBus.glueCompEnabled);
        mo->setProperty("glueThresholdDb", p.masterBus.glueThresholdDb);
        mo->setProperty("glueRatio", p.masterBus.glueRatio);
        mo->setProperty("stereoWidth", p.masterBus.stereoWidth);
        mo->setProperty("limiterEnabled", p.masterBus.limiterEnabled);
        mo->setProperty("limiterCeilingDb", p.masterBus.limiterCeilingDb);
        root->setProperty("masterBus", juce::var(mo));
    }
    {
        auto* ro = new juce::DynamicObject();
        ro->setProperty("reverbRoomSize", p.returnBus.reverbRoomSize);
        ro->setProperty("reverbDamping", p.returnBus.reverbDamping);
        ro->setProperty("reverbReturnDb", p.returnBus.reverbReturnDb);
        ro->setProperty("delayTimeBeats", p.returnBus.delayTimeBeats);
        ro->setProperty("delayFeedback", p.returnBus.delayFeedback);
        ro->setProperty("delayReturnDb", p.returnBus.delayReturnDb);
        root->setProperty("returnBus", juce::var(ro));
    }

    juce::Array<juce::var> scenesArr;
    for (const auto& sn : p.sceneNames) scenesArr.add(juce::String(sn));
    root->setProperty("sceneNames", scenesArr);

    juce::Array<juce::var> markersArr;
    for (const auto& mk : p.markers) {
        auto* mko = new juce::DynamicObject();
        mko->setProperty("id", juce::String(mk.id));
        mko->setProperty("name", juce::String(mk.name));
        mko->setProperty("beat", mk.beat);
        mko->setProperty("color", juce::String(mk.color));
        markersArr.add(juce::var(mko));
    }
    root->setProperty("markers", markersArr);

    juce::Array<juce::var> tracksArr;
    for (const auto& t : p.tracks) {
        auto* to = new juce::DynamicObject();
        to->setProperty("id", juce::String(t.id));
        to->setProperty("name", juce::String(t.name));
        to->setProperty("type", juce::String(t.type));
        to->setProperty("color", juce::String(t.color));
        to->setProperty("volumeDb", t.volumeDb);
        to->setProperty("pan", t.pan);
        to->setProperty("sendReverb", t.sendReverb);
        to->setProperty("sendDelay", t.sendDelay);
        to->setProperty("routeToBusId", juce::String(t.routeToBusId));
        to->setProperty("muted", t.muted);
        to->setProperty("solo", t.solo);
        to->setProperty("armed", t.armed);
        to->setProperty("inputChannel", t.inputChannel);
        to->setProperty("inputStereo", t.inputStereo);
        to->setProperty("inputMonitor", t.inputMonitor);
        to->setProperty("outputBus", t.outputBus);
        to->setProperty("instrumentType", juce::String(t.instrumentType));
        to->setProperty("synthParams", synthParamsToVar(t.synthParams));
        {
            auto* ep = new juce::DynamicObject();
            ep->setProperty("preset", juce::String(t.epianoParams.preset));
            ep->setProperty("brightness", t.epianoParams.brightness);
            ep->setProperty("tineAmount", t.epianoParams.tineAmount);
            ep->setProperty("tremoloDepth", t.epianoParams.tremoloDepth);
            ep->setProperty("tremoloRateHz", t.epianoParams.tremoloRateHz);
            ep->setProperty("releaseSec", t.epianoParams.releaseSec);
            ep->setProperty("gainDb", t.epianoParams.gainDb);
            to->setProperty("epianoParams", juce::var(ep));
        }
        {
            auto* sm = new juce::DynamicObject();
            sm->setProperty("samplePath", juce::String(t.samplerParams.samplePath));
            sm->setProperty("sampleName", juce::String(t.samplerParams.sampleName));
            sm->setProperty("rootPitch", t.samplerParams.rootPitch);
            sm->setProperty("startNorm", t.samplerParams.startNorm);
            sm->setProperty("endNorm", t.samplerParams.endNorm);
            sm->setProperty("cutoffHz", t.samplerParams.cutoffHz);
            sm->setProperty("resonance", t.samplerParams.resonance);
            sm->setProperty("attackSec", t.samplerParams.attackSec);
            sm->setProperty("decaySec", t.samplerParams.decaySec);
            sm->setProperty("sustain", t.samplerParams.sustain);
            sm->setProperty("releaseSec", t.samplerParams.releaseSec);
            sm->setProperty("gainDb", t.samplerParams.gainDb);
            sm->setProperty("loopSample", t.samplerParams.loopSample);
            to->setProperty("samplerParams", juce::var(sm));
        }
        {
            auto* ct = new juce::DynamicObject();
            ct->setProperty("enabled", t.chordTrigger.enabled);
            ct->setProperty("preset", juce::String(t.chordTrigger.preset));
            ct->setProperty("scaleRoot", t.chordTrigger.scaleRoot);
            ct->setProperty("scaleMode", juce::String(t.chordTrigger.scaleMode));
            ct->setProperty("inversion", t.chordTrigger.inversion);
            to->setProperty("chordTrigger", juce::var(ct));
        }
        {
            auto* ao = new juce::DynamicObject();
            ao->setProperty("enabled", t.arp.enabled);
            ao->setProperty("mode", juce::String(t.arp.mode));
            ao->setProperty("rateBeats", t.arp.rateBeats);
            ao->setProperty("octaves", t.arp.octaves);
            ao->setProperty("gate", t.arp.gate);
            to->setProperty("arp", juce::var(ao));
        }
        {
            auto* md = new juce::DynamicObject();
            md->setProperty("lfoEnabled", t.modulation.lfoEnabled);
            md->setProperty("lfoWaveform", juce::String(t.modulation.lfoWaveform));
            md->setProperty("lfoRateBeats", t.modulation.lfoRateBeats);
            md->setProperty("lfoDepth", t.modulation.lfoDepth);
            md->setProperty("lfoTarget", juce::String(t.modulation.lfoTarget));
            md->setProperty("macrosEnabled", t.modulation.macrosEnabled);
            md->setProperty("macroTone", t.modulation.macroTone);
            md->setProperty("macroSpace", t.modulation.macroSpace);
            md->setProperty("macroPunch", t.modulation.macroPunch);
            md->setProperty("macroMotion", t.modulation.macroMotion);
            to->setProperty("modulation", juce::var(md));
        }
        {
            juce::Array<juce::var> padsArr;
            for (const auto& pad : t.drumPads) {
                auto* pdo = new juce::DynamicObject();
                pdo->setProperty("pitch", pad.pitch);
                pdo->setProperty("name", juce::String(pad.name));
                pdo->setProperty("samplePath", juce::String(pad.samplePath));
                pdo->setProperty("gainDb", pad.gainDb);
                pdo->setProperty("pitchSemitones", pad.pitchSemitones);
                pdo->setProperty("pan", pad.pan);
                pdo->setProperty("muted", pad.muted);
                padsArr.add(juce::var(pdo));
            }
            to->setProperty("drumPads", padsArr);
        }
        to->setProperty("fx", fxParamsToVar(t.fx));
        to->setProperty("playbackSource", juce::String(t.playbackSource));
        to->setProperty("activeSessionScene", t.activeSessionScene);

        juce::Array<juce::var> pluginsArr;
        for (const auto& pl : t.plugins) {
            auto* po = new juce::DynamicObject();
            po->setProperty("id", juce::String(pl.id));
            po->setProperty("pluginId", juce::String(pl.pluginId));
            po->setProperty("name", juce::String(pl.name));
            po->setProperty("manufacturer", juce::String(pl.manufacturer));
            po->setProperty("format", juce::String(pl.format));
            po->setProperty("isInstrument", pl.isInstrument);
            po->setProperty("bypassed", pl.bypassed);
            po->setProperty("hasEditor", pl.hasEditor);
            po->setProperty("loaded", pl.loaded);
            if (!pl.stateBase64.empty())
                po->setProperty("stateBase64", juce::String(pl.stateBase64));
            pluginsArr.add(juce::var(po));
        }
        to->setProperty("plugins", pluginsArr);

        juce::Array<juce::var> clipsArr;
        for (const auto& c : t.clips) clipsArr.add(clipToVar(c));
        to->setProperty("clips", clipsArr);

        juce::Array<juce::var> slotsArr;
        for (const auto& s : t.sessionSlots) {
            auto* so = new juce::DynamicObject();
            so->setProperty("sceneIndex", s.sceneIndex);
            so->setProperty("clip", s.hasClip ? clipToVar(s.clip) : juce::var());
            so->setProperty("state", juce::String(s.state));
            slotsArr.add(juce::var(so));
        }
        to->setProperty("sessionSlots", slotsArr);

        juce::Array<juce::var> autoArr;
        for (const auto& lane : t.automation) {
            auto* lo = new juce::DynamicObject();
            lo->setProperty("param", juce::String(lane.param));
            lo->setProperty("enabled", lane.enabled);
            juce::Array<juce::var> ptsArr;
            for (const auto& pt : lane.points) {
                auto* pto = new juce::DynamicObject();
                pto->setProperty("id", juce::String(pt.id));
                pto->setProperty("beat", pt.beat);
                pto->setProperty("value", pt.value);
                ptsArr.add(juce::var(pto));
            }
            lo->setProperty("points", ptsArr);
            autoArr.add(juce::var(lo));
        }
        to->setProperty("automation", autoArr);

        tracksArr.add(juce::var(to));
    }
    root->setProperty("tracks", tracksArr);
    return juce::var(root);
}

ProjectState projectFromVar(const juce::var& v) {
    ProjectState p;
    p.name = getStr(v, "name", "Untitled Song");
    p.bpm = std::clamp(getDbl(v, "bpm", 122.0), 30.0, 300.0);
    p.tempoAutomationEnabled = getBool(v, "tempoAutomationEnabled", false);
    if (auto* r = v.getDynamicObject()) {
        if (auto* tpArr = r->getProperty("tempoPoints").getArray()) {
            for (const auto& tpv : *tpArr) {
                TempoPoint tp;
                tp.id = getStr(tpv, "id");
                tp.beat = std::max(0.0, getDbl(tpv, "beat", 0.0));
                tp.bpm = std::clamp(getDbl(tpv, "bpm", p.bpm), 30.0, 300.0);
                p.tempoPoints.push_back(std::move(tp));
            }
            std::sort(p.tempoPoints.begin(), p.tempoPoints.end(),
                      [](const TempoPoint& a, const TempoPoint& b) { return a.beat < b.beat; });
        }
    }
    p.timeSigNum = std::clamp(getInt(v, "timeSigNum", 4), 1, 16);
    p.timeSigDen = std::clamp(getInt(v, "timeSigDen", 4), 2, 16);
    p.loopEnabled = getBool(v, "loopEnabled", true);
    p.loopStartBeat = std::max(0.0, getDbl(v, "loopStartBeat", 0.0));
    p.loopEndBeat = std::max(p.loopStartBeat + 1.0, getDbl(v, "loopEndBeat", 16.0));
    p.metronomeEnabled = getBool(v, "metronomeEnabled", false);
    p.masterVolumeDb = std::clamp(getFlt(v, "masterVolumeDb", -1.5f), -60.0f, 6.0f);
    p.masterBus.volumeDb = p.masterVolumeDb;

    if (auto* root = v.getDynamicObject()) {
        auto mbVar = root->getProperty("masterBus");
        if (mbVar.isObject()) {
            p.masterBus.volumeDb = std::clamp(getFlt(mbVar, "volumeDb", p.masterVolumeDb), -60.0f, 6.0f);
            p.masterVolumeDb = p.masterBus.volumeDb;
            p.masterBus.eqEnabled = getBool(mbVar, "eqEnabled", false);
            p.masterBus.eqLowDb = getFlt(mbVar, "eqLowDb", 0.0f);
            p.masterBus.eqMidDb = getFlt(mbVar, "eqMidDb", 0.0f);
            p.masterBus.eqHighDb = getFlt(mbVar, "eqHighDb", 0.0f);
            p.masterBus.glueCompEnabled = getBool(mbVar, "glueCompEnabled", false);
            p.masterBus.glueThresholdDb = getFlt(mbVar, "glueThresholdDb", -12.0f);
            p.masterBus.glueRatio = getFlt(mbVar, "glueRatio", 2.5f);
            p.masterBus.stereoWidth = std::clamp(getFlt(mbVar, "stereoWidth", 1.0f), 0.0f, 1.8f);
            p.masterBus.limiterEnabled = getBool(mbVar, "limiterEnabled", true);
            p.masterBus.limiterCeilingDb = std::clamp(getFlt(mbVar, "limiterCeilingDb", -0.8f), -6.0f, -0.05f);
        }
        auto rbVar = root->getProperty("returnBus");
        if (rbVar.isObject()) {
            p.returnBus.reverbRoomSize = std::clamp(getFlt(rbVar, "reverbRoomSize", 0.72f), 0.1f, 0.98f);
            p.returnBus.reverbDamping = std::clamp(getFlt(rbVar, "reverbDamping", 0.38f), 0.0f, 1.0f);
            p.returnBus.reverbReturnDb = std::clamp(getFlt(rbVar, "reverbReturnDb", -3.0f), -60.0f, 6.0f);
            p.returnBus.delayTimeBeats = std::clamp(getFlt(rbVar, "delayTimeBeats", 0.75f), 0.125f, 2.0f);
            p.returnBus.delayFeedback = std::clamp(getFlt(rbVar, "delayFeedback", 0.38f), 0.0f, 0.85f);
            p.returnBus.delayReturnDb = std::clamp(getFlt(rbVar, "delayReturnDb", -4.0f), -60.0f, 6.0f);
        }
        if (auto* scArr = root->getProperty("sceneNames").getArray()) {
            p.sceneNames.clear();
            for (const auto& s : *scArr) p.sceneNames.push_back(s.toString().toStdString());
        }
        if (p.sceneNames.empty()) {
            p.sceneNames = { "1. Intro", "2. Full Groove", "3. Breakdown", "4. Outro" };
        }

        if (auto* mkArr = root->getProperty("markers").getArray()) {
            for (const auto& mkv : *mkArr) {
                ArrangementMarker mk;
                mk.id = getStr(mkv, "id");
                mk.name = getStr(mkv, "name", "Section");
                mk.beat = std::max(0.0, getDbl(mkv, "beat", 0.0));
                mk.color = getStr(mkv, "color", "#38bdf8");
                p.markers.push_back(std::move(mk));
            }
            std::sort(p.markers.begin(), p.markers.end(),
                      [](const ArrangementMarker& a, const ArrangementMarker& b) { return a.beat < b.beat; });
        }

        if (auto* tracksArr = root->getProperty("tracks").getArray()) {
            for (const auto& tv : *tracksArr) {
                Track t;
                t.id = getStr(tv, "id");
                t.name = getStr(tv, "name", "Track");
                t.type = getStr(tv, "type", "midi");
                t.color = getStr(tv, "color", "#38bdf8");
                t.volumeDb = std::clamp(getFlt(tv, "volumeDb", 0.0f), -60.0f, 12.0f);
                t.pan = std::clamp(getFlt(tv, "pan", 0.0f), -1.0f, 1.0f);
                t.sendReverb = std::clamp(getFlt(tv, "sendReverb", 0.0f), 0.0f, 1.0f);
                t.sendDelay = std::clamp(getFlt(tv, "sendDelay", 0.0f), 0.0f, 1.0f);
                t.routeToBusId = getStr(tv, "routeToBusId");
                t.muted = getBool(tv, "muted", false);
                t.solo = getBool(tv, "solo", false);
                t.armed = getBool(tv, "armed", false);
                t.inputChannel = getInt(tv, "inputChannel", 0);
                t.inputStereo = getBool(tv, "inputStereo", false);
                t.inputMonitor = getBool(tv, "inputMonitor", false);
                t.outputBus = getInt(tv, "outputBus", 0);
                t.instrumentType = getStr(tv, "instrumentType", t.type == "drum" ? "drum_rack" : (t.type == "audio" ? "none" : "poly_synth"));
                t.playbackSource = getStr(tv, "playbackSource", "arrangement");
                t.activeSessionScene = getInt(tv, "activeSessionScene", -1);

                if (auto* td = tv.getDynamicObject()) {
                    t.synthParams = synthParamsFromVar(td->getProperty("synthParams"));
                    auto epVar = td->getProperty("epianoParams");
                    if (epVar.isObject()) {
                        t.epianoParams.preset = getStr(epVar, "preset", "rhodes");
                        t.epianoParams.brightness = std::clamp(getFlt(epVar, "brightness", 0.55f), 0.0f, 1.0f);
                        t.epianoParams.tineAmount = std::clamp(getFlt(epVar, "tineAmount", 0.45f), 0.0f, 1.0f);
                        t.epianoParams.tremoloDepth = std::clamp(getFlt(epVar, "tremoloDepth", 0.28f), 0.0f, 1.0f);
                        t.epianoParams.tremoloRateHz = std::clamp(getFlt(epVar, "tremoloRateHz", 4.2f), 0.3f, 12.0f);
                        t.epianoParams.releaseSec = std::clamp(getFlt(epVar, "releaseSec", 0.35f), 0.03f, 3.0f);
                        t.epianoParams.gainDb = std::clamp(getFlt(epVar, "gainDb", -2.0f), -24.0f, 12.0f);
                    }
                    auto smVar = td->getProperty("samplerParams");
                    if (smVar.isObject()) {
                        t.samplerParams.samplePath = getStr(smVar, "samplePath");
                        t.samplerParams.sampleName = getStr(smVar, "sampleName");
                        t.samplerParams.rootPitch = std::clamp(getInt(smVar, "rootPitch", 60), 12, 108);
                        t.samplerParams.startNorm = std::clamp(getFlt(smVar, "startNorm", 0.0f), 0.0f, 0.92f);
                        t.samplerParams.endNorm = std::clamp(getFlt(smVar, "endNorm", 1.0f), 0.05f, 1.0f);
                        t.samplerParams.cutoffHz = std::clamp(getFlt(smVar, "cutoffHz", 12000.0f), 80.0f, 18000.0f);
                        t.samplerParams.resonance = std::clamp(getFlt(smVar, "resonance", 0.12f), 0.0f, 0.9f);
                        t.samplerParams.attackSec = std::clamp(getFlt(smVar, "attackSec", 0.008f), 0.001f, 2.0f);
                        t.samplerParams.decaySec = std::clamp(getFlt(smVar, "decaySec", 0.25f), 0.01f, 4.0f);
                        t.samplerParams.sustain = std::clamp(getFlt(smVar, "sustain", 0.85f), 0.0f, 1.0f);
                        t.samplerParams.releaseSec = std::clamp(getFlt(smVar, "releaseSec", 0.30f), 0.01f, 4.0f);
                        t.samplerParams.gainDb = std::clamp(getFlt(smVar, "gainDb", 0.0f), -24.0f, 12.0f);
                        t.samplerParams.loopSample = getBool(smVar, "loopSample", false);
                    }
                    auto ctVar = td->getProperty("chordTrigger");
                    if (ctVar.isObject()) {
                        t.chordTrigger.enabled = getBool(ctVar, "enabled", false);
                        t.chordTrigger.preset = getStr(ctVar, "preset", "diatonic_triad");
                        t.chordTrigger.scaleRoot = std::clamp(getInt(ctVar, "scaleRoot", 0), 0, 11);
                        t.chordTrigger.scaleMode = getStr(ctVar, "scaleMode", "major");
                        t.chordTrigger.inversion = std::clamp(getInt(ctVar, "inversion", 0), 0, 2);
                    }
                    auto arpVar = td->getProperty("arp");
                    if (arpVar.isObject()) {
                        t.arp.enabled = getBool(arpVar, "enabled", false);
                        t.arp.mode = getStr(arpVar, "mode", "up");
                        t.arp.rateBeats = std::clamp(getDbl(arpVar, "rateBeats", 0.25), 0.0625, 2.0);
                        t.arp.octaves = std::clamp(getInt(arpVar, "octaves", 1), 1, 3);
                        t.arp.gate = std::clamp(getFlt(arpVar, "gate", 0.72f), 0.15f, 0.95f);
                    }
                    auto mdVar = td->getProperty("modulation");
                    if (mdVar.isObject()) {
                        t.modulation.lfoEnabled = getBool(mdVar, "lfoEnabled", false);
                        t.modulation.lfoWaveform = getStr(mdVar, "lfoWaveform", "sine");
                        t.modulation.lfoRateBeats = std::clamp(getDbl(mdVar, "lfoRateBeats", 1.0), 0.0625, 16.0);
                        t.modulation.lfoDepth = std::clamp(getFlt(mdVar, "lfoDepth", 0.45f), 0.0f, 1.0f);
                        t.modulation.lfoTarget = getStr(mdVar, "lfoTarget", "cutoff");
                        t.modulation.macrosEnabled = getBool(mdVar, "macrosEnabled", false);
                        t.modulation.macroTone = std::clamp(getFlt(mdVar, "macroTone", 0.5f), 0.0f, 1.0f);
                        t.modulation.macroSpace = std::clamp(getFlt(mdVar, "macroSpace", 0.0f), 0.0f, 1.0f);
                        t.modulation.macroPunch = std::clamp(getFlt(mdVar, "macroPunch", 0.0f), 0.0f, 1.0f);
                        t.modulation.macroMotion = std::clamp(getFlt(mdVar, "macroMotion", 0.0f), 0.0f, 1.0f);
                    }
                    if (auto* padsArr = td->getProperty("drumPads").getArray()) {
                        for (const auto& pdv : *padsArr) {
                            DrumPadConfig pc;
                            pc.pitch = std::clamp(getInt(pdv, "pitch", 36), 0, 127);
                            pc.name = getStr(pdv, "name");
                            pc.samplePath = getStr(pdv, "samplePath");
                            pc.gainDb = std::clamp(getFlt(pdv, "gainDb", 0.0f), -24.0f, 12.0f);
                            pc.pitchSemitones = std::clamp(getFlt(pdv, "pitchSemitones", 0.0f), -12.0f, 12.0f);
                            pc.pan = std::clamp(getFlt(pdv, "pan", 0.0f), -1.0f, 1.0f);
                            pc.muted = getBool(pdv, "muted", false);
                            t.drumPads.push_back(std::move(pc));
                        }
                    }
                    t.fx = fxParamsFromVar(td->getProperty("fx"));

                    if (auto* pluginsArr = td->getProperty("plugins").getArray()) {
                        for (const auto& pv : *pluginsArr) {
                            PluginSlot ps;
                            ps.id = getStr(pv, "id");
                            ps.pluginId = getStr(pv, "pluginId");
                            ps.name = getStr(pv, "name");
                            ps.manufacturer = getStr(pv, "manufacturer");
                            ps.format = getStr(pv, "format", "VST3");
                            ps.isInstrument = getBool(pv, "isInstrument", false);
                            ps.bypassed = getBool(pv, "bypassed", false);
                            ps.hasEditor = getBool(pv, "hasEditor", true);
                            ps.loaded = getBool(pv, "loaded", false);
                            ps.stateBase64 = getStr(pv, "stateBase64");
                            t.plugins.push_back(std::move(ps));
                        }
                    }

                    if (auto* clipsArr = td->getProperty("clips").getArray()) {
                        for (const auto& cv : *clipsArr) {
                            t.clips.push_back(clipFromVar(cv));
                        }
                    }

                    if (auto* slotsArr = td->getProperty("sessionSlots").getArray()) {
                        for (const auto& sv : *slotsArr) {
                            SessionClipSlot sl;
                            sl.sceneIndex = getInt(sv, "sceneIndex", 0);
                            sl.state = getStr(sv, "state", "empty");
                            if (auto* sd = sv.getDynamicObject()) {
                                auto clipVar = sd->getProperty("clip");
                                if (!clipVar.isVoid() && clipVar.isObject()) {
                                    sl.hasClip = true;
                                    sl.clip = clipFromVar(clipVar);
                                }
                            }
                            t.sessionSlots.push_back(std::move(sl));
                        }
                    }

                    if (auto* autoArr = td->getProperty("automation").getArray()) {
                        for (const auto& lv : *autoArr) {
                            AutomationLane lane;
                            lane.param = getStr(lv, "param", "volumeDb");
                            lane.enabled = getBool(lv, "enabled", true);
                            if (auto* ld = lv.getDynamicObject()) {
                                if (auto* ptsArr = ld->getProperty("points").getArray()) {
                                    for (const auto& ptv : *ptsArr) {
                                        AutomationPoint pt;
                                        pt.id = getStr(ptv, "id");
                                        pt.beat = std::max(0.0, getDbl(ptv, "beat", 0.0));
                                        pt.value = getFlt(ptv, "value", 0.0f);
                                        lane.points.push_back(std::move(pt));
                                    }
                                    std::sort(lane.points.begin(), lane.points.end(),
                                              [](const AutomationPoint& a, const AutomationPoint& b) {
                                                  return a.beat < b.beat;
                                              });
                                }
                            }
                            t.automation.push_back(std::move(lane));
                        }
                    }
                }
                p.tracks.push_back(std::move(t));
            }
        }
    }
    return p;
}

ProjectState createStarterProject() {
    ProjectState p;
    p.name = "Felix Starter Groove";
    p.bpm = 122.0;
    p.timeSigNum = 4;
    p.timeSigDen = 4;
    p.loopEnabled = true;
    p.loopStartBeat = 0.0;
    p.loopEndBeat = 16.0;
    p.metronomeEnabled = false;
    p.masterVolumeDb = -1.5f;
    p.sceneNames = { "1. Intro", "2. Full Groove", "3. Breakdown", "4. Outro" };
    p.markers = {
        { "mk_intro", "Intro", 0.0, "#38bdf8" },
        { "mk_verse", "Verse", 4.0, "#34d399" },
        { "mk_chorus", "Chorus", 8.0, "#fb7185" },
        { "mk_outro", "Outro", 12.0, "#fbbf24" }
    };

    auto makeEmptySessionSlots = []() {
        std::vector<SessionClipSlot> slots;
        for (int i = 0; i < 4; ++i) {
            SessionClipSlot s;
            s.sceneIndex = i;
            s.hasClip = false;
            s.state = "empty";
            slots.push_back(s);
        }
        return slots;
    };

    // Track 1: Drum Rack (Arrangement + 3 Session Clips: Intro Hat, Full Beat, Half-Time Break)
    {
        Track drums;
        drums.id = "trk_drums";
        drums.name = "808 Drum Rack";
        drums.type = "drum";
        drums.color = "#fb7185";
        drums.volumeDb = -1.5f;
        drums.instrumentType = "drum_rack";
        drums.fx.compEnabled = true;
        drums.fx.compThresholdDb = -14.0f;
        drums.fx.compRatio = 3.0f;
        drums.sessionSlots = makeEmptySessionSlots();

        Clip beatClip;
        beatClip.id = "clip_drums_1";
        beatClip.kind = "midi";
        beatClip.name = "Main Groove";
        beatClip.startBeat = 0.0;
        beatClip.lengthBeats = 16.0;

        int nid = 1;
        for (int bar = 0; bar < 4; ++bar) {
            double b = bar * 4.0;
            for (int k = 0; k < 4; ++k) {
                beatClip.notes.push_back({ "dn_" + std::to_string(nid++), 36, b + k, 0.25, 118 });
            }
            beatClip.notes.push_back({ "dn_" + std::to_string(nid++), 38, b + 1.0, 0.25, 108 });
            beatClip.notes.push_back({ "dn_" + std::to_string(nid++), 39, b + 1.0, 0.25, 92 });
            beatClip.notes.push_back({ "dn_" + std::to_string(nid++), 38, b + 3.0, 0.25, 112 });
            beatClip.notes.push_back({ "dn_" + std::to_string(nid++), 39, b + 3.0, 0.25, 95 });
            for (int step = 0; step < 8; ++step) {
                double t = b + step * 0.5;
                if (step % 2 == 1) {
                    beatClip.notes.push_back({ "dn_" + std::to_string(nid++), 46, t, 0.25, 86 });
                } else {
                    beatClip.notes.push_back({ "dn_" + std::to_string(nid++), 42, t, 0.15, 72 });
                }
            }
        }
        drums.clips.push_back(beatClip);

        // Session Scene 0: Intro Kick + Hat (4 beats)
        Clip introBeat;
        introBeat.id = "sclip_d_0";
        introBeat.kind = "midi";
        introBeat.name = "Intro Pulse";
        introBeat.startBeat = 0.0;
        introBeat.lengthBeats = 4.0;
        for (int k = 0; k < 4; ++k) {
            introBeat.notes.push_back({ "sd0_" + std::to_string(k), 36, static_cast<double>(k), 0.25, 106 });
            introBeat.notes.push_back({ "sd0h_" + std::to_string(k), 42, k + 0.5, 0.15, 75 });
        }
        drums.sessionSlots[0] = { 0, true, introBeat, "stopped" };

        // Session Scene 1: Full Groove (4 beats loop)
        Clip fullBeat = beatClip;
        fullBeat.id = "sclip_d_1";
        fullBeat.name = "Full House Beat";
        fullBeat.lengthBeats = 4.0;
        fullBeat.notes.erase(std::remove_if(fullBeat.notes.begin(), fullBeat.notes.end(),
            [](const MidiNote& n) { return n.startBeat >= 4.0; }), fullBeat.notes.end());
        drums.sessionSlots[1] = { 1, true, fullBeat, "stopped" };

        // Session Scene 2: Rim & Clap Breakdown (4 beats)
        Clip breakBeat;
        breakBeat.id = "sclip_d_2";
        breakBeat.kind = "midi";
        breakBeat.name = "Minimal Break";
        breakBeat.lengthBeats = 4.0;
        breakBeat.notes.push_back({ "sd2_1", 37, 0.5, 0.2, 85 });
        breakBeat.notes.push_back({ "sd2_2", 39, 1.0, 0.25, 92 });
        breakBeat.notes.push_back({ "sd2_3", 42, 2.5, 0.2, 74 });
        breakBeat.notes.push_back({ "sd2_4", 39, 3.0, 0.25, 95 });
        drums.sessionSlots[2] = { 2, true, breakBeat, "stopped" };

        p.tracks.push_back(std::move(drums));
    }

    // Track 2: Warm Analog Bass
    {
        Track bass;
        bass.id = "trk_bass";
        bass.name = "Analog Bass";
        bass.type = "midi";
        bass.color = "#38bdf8";
        bass.volumeDb = -2.0f;
        bass.instrumentType = "poly_synth";
        bass.synthParams.waveform = SynthWaveform::Saw;
        bass.synthParams.cutoffHz = 680.0f;
        bass.synthParams.resonance = 0.35f;
        bass.synthParams.attackSec = 0.008f;
        bass.synthParams.decaySec = 0.22f;
        bass.synthParams.sustain = 0.45f;
        bass.synthParams.releaseSec = 0.14f;
        bass.synthParams.detuneCents = 5.0f;
        bass.synthParams.gainDb = -2.0f;
        bass.sessionSlots = makeEmptySessionSlots();

        Clip bassClip;
        bassClip.id = "clip_bass_1";
        bassClip.kind = "midi";
        bassClip.name = "Bassline Am-F-C-G";
        bassClip.startBeat = 0.0;
        bassClip.lengthBeats = 16.0;

        const int roots[4] = { 45, 41, 48, 43 };
        int nid = 1;
        for (int bar = 0; bar < 4; ++bar) {
            double b = bar * 4.0;
            int r = roots[bar];
            bassClip.notes.push_back({ "bn_" + std::to_string(nid++), r, b + 0.0, 0.75, 112 });
            bassClip.notes.push_back({ "bn_" + std::to_string(nid++), r, b + 1.5, 0.5, 98 });
            bassClip.notes.push_back({ "bn_" + std::to_string(nid++), r + 12, b + 2.0, 0.5, 95 });
            bassClip.notes.push_back({ "bn_" + std::to_string(nid++), r, b + 2.75, 0.75, 108 });
            bassClip.notes.push_back({ "bn_" + std::to_string(nid++), r + 7, b + 3.5, 0.45, 92 });
        }
        bass.clips.push_back(bassClip);

        // Session Scene 1: Full 16-beat Bassline
        Clip sb1 = bassClip;
        sb1.id = "sclip_b_1";
        sb1.name = "Groove Bass";
        bass.sessionSlots[1] = { 1, true, sb1, "stopped" };

        // Session Scene 3: Long Sub Sustain
        Clip sb3;
        sb3.id = "sclip_b_3";
        sb3.kind = "midi";
        sb3.name = "Outro Sub";
        sb3.lengthBeats = 8.0;
        sb3.notes.push_back({ "sb3_1", 45, 0.0, 3.8, 95 });
        sb3.notes.push_back({ "sb3_2", 41, 4.0, 3.8, 92 });
        bass.sessionSlots[3] = { 3, true, sb3, "stopped" };

        p.tracks.push_back(std::move(bass));
    }

    // Track 3: Lush Synth Chords (with starter Filter Cutoff Sweep Automation!)
    {
        Track chords;
        chords.id = "trk_chords";
        chords.name = "Neon Pad Chords";
        chords.type = "midi";
        chords.color = "#a78bfa";
        chords.volumeDb = -4.5f;
        chords.instrumentType = "poly_synth";
        chords.synthParams.waveform = SynthWaveform::Saw;
        chords.synthParams.cutoffHz = 2100.0f;
        chords.synthParams.resonance = 0.22f;
        chords.synthParams.attackSec = 0.045f;
        chords.synthParams.decaySec = 0.35f;
        chords.synthParams.sustain = 0.72f;
        chords.synthParams.releaseSec = 0.55f;
        chords.synthParams.detuneCents = 11.0f;
        chords.synthParams.gainDb = -5.0f;
        chords.fx.delayEnabled = true;
        chords.fx.delayTimeBeats = 0.75f;
        chords.fx.delayFeedback = 0.30f;
        chords.fx.delayMix = 0.20f;
        chords.fx.reverbEnabled = true;
        chords.fx.reverbRoomSize = 0.65f;
        chords.fx.reverbDamping = 0.40f;
        chords.fx.reverbMix = 0.26f;
        chords.sessionSlots = makeEmptySessionSlots();

        Clip chordClip;
        chordClip.id = "clip_chords_1";
        chordClip.kind = "midi";
        chordClip.name = "Progression Am9-Fmaj7-Cmaj7-G6";
        chordClip.startBeat = 0.0;
        chordClip.lengthBeats = 16.0;

        const std::vector<std::vector<int>> prog = {
            { 57, 60, 64, 67, 71 }, // Am9
            { 53, 57, 60, 64 },     // Fmaj7
            { 60, 64, 67, 71 },     // Cmaj7
            { 55, 59, 62, 64 }      // G6
        };
        int nid = 1;
        for (int bar = 0; bar < 4; ++bar) {
            double b = bar * 4.0;
            for (int pitch : prog[static_cast<size_t>(bar)]) {
                chordClip.notes.push_back({ "cn_" + std::to_string(nid++), pitch, b + 0.0, 3.5, 84 });
            }
        }
        chords.clips.push_back(chordClip);

        // Starter Filter Cutoff Automation Sweep (900Hz -> 3600Hz -> 1400Hz)
        AutomationLane cutoffLane;
        cutoffLane.param = "cutoffHz";
        cutoffLane.enabled = true;
        cutoffLane.points = {
            { "ap_1", 0.0, 950.0f },
            { "ap_2", 8.0, 3400.0f },
            { "ap_3", 12.0, 2600.0f },
            { "ap_4", 16.0, 1100.0f }
        };
        chords.automation.push_back(std::move(cutoffLane));

        // Populate Session Slots for Scenes 0, 1, 2, 3
        Clip sc0 = chordClip;
        sc0.id = "sclip_c_0";
        sc0.name = "Intro Pad";
        sc0.lengthBeats = 8.0;
        sc0.notes.erase(std::remove_if(sc0.notes.begin(), sc0.notes.end(),
            [](const MidiNote& n) { return n.startBeat >= 8.0; }), sc0.notes.end());
        chords.sessionSlots[0] = { 0, true, sc0, "stopped" };

        Clip sc1 = chordClip;
        sc1.id = "sclip_c_1";
        sc1.name = "Main Chords";
        chords.sessionSlots[1] = { 1, true, sc1, "stopped" };

        Clip sc2 = chordClip;
        sc2.id = "sclip_c_2";
        sc2.name = "Dreamy Break";
        chords.sessionSlots[2] = { 2, true, sc2, "stopped" };

        chords.sessionSlots[3] = { 3, true, sc0, "stopped" };

        p.tracks.push_back(std::move(chords));
    }

    // Track 4: Audio Track
    {
        Track audioTrk;
        audioTrk.id = "trk_audio_1";
        audioTrk.name = "Audio / Vocals";
        audioTrk.type = "audio";
        audioTrk.color = "#34d399";
        audioTrk.volumeDb = 0.0f;
        audioTrk.instrumentType = "none";
        audioTrk.sessionSlots = makeEmptySessionSlots();
        p.tracks.push_back(std::move(audioTrk));
    }

    return p;
}

} // namespace felix
