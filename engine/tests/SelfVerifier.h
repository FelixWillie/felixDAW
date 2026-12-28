#pragma once

#include <string>

namespace felix {

// Runs full automated C++ verification across DSP, 32-Ch Digital Mixer Multitrack Recording,
// Virtual Soundcheck routing, Local VST3 scanning + PlayHead sync, Session View, Automation,
// and Save/Load/WAV Export. Returns 0 on 100% pass, non-zero on failure.
int runFullSelfVerification(const std::string& reportFilePath = {});

} // namespace felix
