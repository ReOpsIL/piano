/**
 * @file WavWriter.h
 * @brief Minimal RIFF/WAVE writer (stereo, 32-bit float or 24-bit PCM).
 */
#pragma once

#include <string>
#include <vector>

namespace hk::tools {

enum class WavFormat { Float32, Pcm24 };

/** Writes interleaving `left`/`right` to `path`. Returns false on I/O error. */
bool writeWav(const std::string& path, const std::vector<float>& left, const std::vector<float>& right,
              int sampleRate, WavFormat format);

}  // namespace hk::tools
