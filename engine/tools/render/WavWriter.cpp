/**
 * @file WavWriter.cpp
 * @brief RIFF/WAVE writer implementation.
 */
#include "WavWriter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>

namespace hk::tools {
namespace {
void put16(std::ofstream& f, uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); }
void put32(std::ofstream& f, uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); }
}  // namespace

bool writeWav(const std::string& path, const std::vector<float>& left, const std::vector<float>& right,
              int sampleRate, WavFormat format) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const uint32_t frames = static_cast<uint32_t>(std::min(left.size(), right.size()));
    const uint16_t channels = 2;
    const uint16_t bytesPerSample = format == WavFormat::Float32 ? 4 : 3;
    const uint32_t dataBytes = frames * channels * bytesPerSample;

    f.write("RIFF", 4);
    put32(f, 36 + dataBytes);
    f.write("WAVE", 4);
    f.write("fmt ", 4);
    put32(f, 16);
    put16(f, format == WavFormat::Float32 ? 3 : 1);  // 3 = IEEE float, 1 = PCM
    put16(f, channels);
    put32(f, static_cast<uint32_t>(sampleRate));
    put32(f, static_cast<uint32_t>(sampleRate) * channels * bytesPerSample);
    put16(f, channels * bytesPerSample);
    put16(f, bytesPerSample * 8);
    f.write("data", 4);
    put32(f, dataBytes);

    for (uint32_t i = 0; i < frames; ++i) {
        for (float s : {left[i], right[i]}) {
            if (format == WavFormat::Float32) {
                f.write(reinterpret_cast<const char*>(&s), 4);
            } else {
                const auto v = static_cast<int32_t>(std::lround(std::clamp(s, -1.0f, 1.0f) * 8388607.0f));
                const char b[3] = {static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF),
                                   static_cast<char>((v >> 16) & 0xFF)};
                f.write(b, 3);
            }
        }
    }
    return static_cast<bool>(f);
}

}  // namespace hk::tools
