#include "../TRFastLimiter.h"
#include "../TRLookaheadLimiter.h"
#include "../TRTruePeakLimiter.h"

#include <chrono>
#include <cmath>
#include <iostream>

namespace
{
template <typename Process>
double benchmark (Process&& process, int samples, volatile float& sink)
{
    const auto start = std::chrono::steady_clock::now();
    float phase = 0.0f;
    for (int i = 0; i < samples; ++i)
    {
        phase += 0.013047198f;
        if (phase > 6.283185307f)
            phase -= 6.283185307f;
        float left = std::sin (phase) * ((i % 4093 == 0) ? 64.0f : 1.5f);
        float right = std::cos (phase * 0.731f) * 1.25f;
        process (left, right);
        sink = sink + left * 1.0e-20f + right * 1.0e-20f;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    return std::chrono::duration<double, std::nano> (elapsed).count() / static_cast<double> (samples);
}
} // namespace

int main()
{
    constexpr int samples = 10000000;
    volatile float sink = 0.0f;
    TR::DSP::FastLimiter fast;
    TR::DSP::LookaheadLimiter clean;
    TR::DSP::TruePeakLimiter truePeak;
    fast.prepare (48000.0);
    clean.prepare (48000.0, 1.0f, 100.0f);
    truePeak.prepare (48000.0, 1.0f, 100.0f);

    const double fastNs = benchmark ([&] (float& left, float& right)
    {
        fast.processStereo (left, right, 0.891250938f);
    }, samples, sink);
    const double cleanNs = benchmark ([&] (float& left, float& right)
    {
        clean.processStereo (left, right, 0.891250938f);
    }, samples, sink);
    const double truePeakNs = benchmark ([&] (float& left, float& right)
    {
        truePeak.processStereo (left, right, 0.891250938f);
    }, samples, sink);

    std::cout << "fast_ns_per_stereo_sample=" << fastNs << '\n';
    std::cout << "clean_ns_per_stereo_sample=" << cleanNs << '\n';
    std::cout << "clean_over_fast=" << cleanNs / fastNs << "x\n";
    std::cout << "true_peak_ns_per_stereo_sample=" << truePeakNs << '\n';
    std::cout << "true_peak_over_fast=" << truePeakNs / fastNs << "x\n";
    std::cout << "true_peak_over_clean=" << truePeakNs / cleanNs << "x\n";
    std::cout << "clean_safety_clamps=" << clean.getSafetyClampCount() << '\n';
    std::cout << "clean_max_safety_overshoot=" << clean.getMaxSafetyOvershoot() << '\n';
    std::cout << "true_peak_sample_clamps=" << truePeak.getSampleSafetyClampCount() << '\n';
    std::cout << "benchmark_sink=" << sink << '\n';
    return 0;
}
