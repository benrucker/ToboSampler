// Reading media files with FFmpeg: the libraries are found next to this module, and the sampler's loader (the JSFX's
// file_open / file_riff / file_mem) reads the sound of any audio or video file through them.
#pragma once

#include "ysfx.h"
#include <string>

namespace tobo {

// Loads the FFmpeg libraries from the folder of this module (the plugin's binary, or the test program). Returns whether
// they are there; nothing of FFmpeg may be called when they are not. Cheap after the first call.
bool ffmpegAvailable();

// The folder this module (DLL or program) is in, UTF-8, no trailing slash.
std::string moduleDirectory();

// The audio format for ysfx: decodes the first audio stream of any file FFmpeg can read, at its own rate and channels.
ysfx_audio_format_t ffmpegAudioFormat();

// The longest sound the sampler holds (the JSFX's MAXN, frames): decoding stops there.
constexpr uint64_t kMaxSampleFrames = 3500000;

} // namespace tobo
