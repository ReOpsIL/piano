/**
 * @file TestDsp.cpp
 * @brief Tests for FFT, partitioned convolution, filters and the modal kernel.
 */
#include <complex>
#include <vector>

#include "TestFramework.h"
#include "dsp/Fft.h"
#include "dsp/PartitionedConvolver.h"
#include "dsp/Random.h"
#include "fx/Reverb.h"
#include "voice/ModalKernel.h"

TEST_CASE("fft matches naive DFT and round-trips") {
    const size_t n = 64;
    hk::RealFft fft(n);
    hk::Random rng(7);
    std::vector<float> x(n), re(n / 2 + 1), im(n / 2 + 1), back(n);
    for (auto& v : x) v = rng.bipolar();
    fft.forward(x.data(), re.data(), im.data());
    for (size_t k = 0; k <= n / 2; ++k) {
        std::complex<double> acc = 0.0;
        for (size_t t = 0; t < n; ++t) acc += static_cast<double>(x[t]) * std::polar(1.0, -2.0 * 3.141592653589793 * k * t / n);
        CHECK_NEAR(re[k], acc.real(), 1e-3);
        CHECK_NEAR(im[k], acc.imag(), 1e-3);
    }
    fft.inverse(re.data(), im.data(), back.data());
    for (size_t t = 0; t < n; ++t) CHECK_NEAR(back[t], x[t], 1e-5);
}

TEST_CASE("partitioned convolution equals direct convolution") {
    const size_t B = 64, irLen = 300, sigLen = 640;
    hk::Random rng(11);
    std::vector<float> ir(irLen), sig(sigLen), out(sigLen);
    for (auto& v : ir) v = rng.bipolar();
    for (auto& v : sig) v = rng.bipolar();
    hk::ConvolutionKernel kernel(ir.data(), irLen, B);
    hk::PartitionedConvolver conv;
    conv.prepare(B, kernel.numPartitions());
    conv.setKernel(&kernel);
    for (size_t pos = 0; pos < sigLen; pos += B) conv.process(sig.data() + pos, out.data() + pos);
    double maxErr = 0.0;
    for (size_t n = 0; n < sigLen; ++n) {
        double ref = 0.0;
        for (size_t k = 0; k < irLen && k <= n; ++k) ref += static_cast<double>(ir[k]) * sig[n - k];
        maxErr = std::max(maxErr, std::abs(ref - out[n]));
    }
    CHECK(maxErr < 1e-3);
}

TEST_CASE("modal kernel reproduces a damped sinusoid") {
    // One mode: a = r e^{i w}; impulse via input c = 1 at n = 0.
    const double r = 0.999, w = 0.05;
    alignas(16) float zr[4] = {}, zi[4] = {};
    alignas(16) float ar[4] = {static_cast<float>(r * std::cos(w))}, ai[4] = {static_cast<float>(r * std::sin(w))};
    alignas(16) float cr[4] = {1.0f}, ci[4] = {};
    hk::ModeBankView bank{zr, zi, ar, ai, cr, ci, 4};
    float input[64] = {1.0f};
    float out[64] = {};
    hk::renderModes(bank, input, out, 64);
    for (int n = 0; n < 64; ++n) {
        // y[n] = Re(c a^n) with the input applied before the first output sample.
        const double expect = std::pow(r, n) * std::cos(w * n);
        CHECK_NEAR(out[n], expect, 1e-4);
    }
}

TEST_CASE("reverb output is finite and decays") {
    hk::Reverb rev;
    rev.prepare(48000.0);
    hk::ReverbSettings s;
    s.decaySec = 1.0f;
    rev.setSettings(s);
    std::vector<float> inL(64, 0.0f), inR(64, 0.0f), oL(64), oR(64);
    inL[0] = inR[0] = 1.0f;
    double early = 0.0, late = 0.0;
    for (int b = 0; b < 2250; ++b) {  // 3 s
        rev.process(inL.data(), inR.data(), oL.data(), oR.data(), 64);
        inL[0] = inR[0] = 0.0f;
        for (int n = 0; n < 64; ++n) {
            CHECK(std::isfinite(oL[n]) && std::isfinite(oR[n]));
            const double e = oL[n] * oL[n] + oR[n] * oR[n];
            if (b < 750) early += e; else if (b >= 1500) late += e;
        }
    }
    CHECK(early > 0.0);
    CHECK(late < early * 1e-3);
}
