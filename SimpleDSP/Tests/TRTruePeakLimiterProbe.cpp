#include "../TRTruePeakDetector.h"
#include "../TRTruePeakLimiter.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace
{
constexpr double pi = 3.1415926535897932384626433832795;

bool check (bool condition, const std::string& message)
{
    if (! condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

float toDb (float gain)
{
    return 20.0f * std::log10 (std::max (gain, 1.0e-20f));
}

float measureSine (double sampleRate, double normalizedFrequency,
                   float amplitude, double phaseDegrees)
{
    TR::DSP::TruePeakDetector detector;
    detector.prepare (sampleRate);
    float measuredPeak = 0.0f;
    const int sampleCount = static_cast<int> (sampleRate * 0.25);
    const double phase = phaseDegrees * pi / 180.0;
    for (int i = 0; i < sampleCount; ++i)
    {
        const float sample = amplitude * static_cast<float> (
            std::sin (2.0 * pi * normalizedFrequency * static_cast<double> (i) + phase));
        const float peak = detector.processStereo (sample, sample);
        if (i > TR::DSP::TruePeakDetector::tapCount)
            measuredPeak = std::max (measuredPeak, peak);
    }
    return measuredPeak;
}

bool ebuToneProbe()
{
    struct Case { double frequency; float amplitude; double phase; float expectedDb; };
    const Case cases[] {
        { 1.0 / 4.0, 0.50f,  0.0, -6.0206f },
        { 1.0 / 4.0, 0.50f, 45.0, -6.0206f },
        { 1.0 / 6.0, 0.50f, 60.0, -6.0206f },
        { 1.0 / 8.0, 0.50f, 67.5, -6.0206f },
        { 1.0 / 4.0, 1.41f, 45.0,  2.9844f }
    };

    bool ok = true;
    for (const auto& test : cases)
    {
        const float measuredDb = toDb (measureSine (48000.0, test.frequency,
                                                    test.amplitude, test.phase));
        const float error = measuredDb - test.expectedDb;
        std::cout << "METRIC ebu_tone_db=" << measuredDb
                  << " error_db=" << error << '\n';
        ok = check (error >= -0.4f && error <= 0.2f,
                    "EBU true-peak tone tolerance") && ok;
    }
    return ok;
}

bool latencyProbe()
{
    TR::DSP::TruePeakLimiter limiter;
    limiter.prepare (48000.0, 1.0f, 100.0f);
    const int expectedLatency = 48 + TR::DSP::TruePeakDetector::filterDelaySamples;
    bool ok = check (limiter.getLatencySamples() == expectedLatency,
                     "reported latency includes FIR delay and lookahead");

    int firstNonZero = -1;
    for (int i = 0; i < expectedLatency + 8; ++i)
    {
        float left = i == 0 ? 0.5f : 0.0f;
        float right = 0.0f;
        limiter.processStereo (left, right, 1.0f);
        if (firstNonZero < 0 && left != 0.0f)
            firstNonZero = i;
    }
    return check (firstNonZero == expectedLatency,
                  "impulse appears at reported true-peak latency") && ok;
}

bool limiterCeilingProbe()
{
    constexpr double sampleRate = 48000.0;
    constexpr float ceiling = 0.891250938f;
    TR::DSP::TruePeakLimiter limiter;
    TR::DSP::TruePeakDetector outputMeter;
    limiter.prepare (sampleRate, 1.0f, 100.0f);
    outputMeter.prepare (sampleRate);

    float measuredOutputPeak = 0.0f;
    float measuredSamplePeak = 0.0f;
    float minimumGain = 1.0f;
    float maximumSteadyGain = 0.0f;
    const int totalSamples = static_cast<int> (sampleRate * 1.0);
    for (int i = 0; i < totalSamples; ++i)
    {
        const float drive = i > 4000 ? 251.18864315f : 0.1f;
        float left = drive * static_cast<float> (
            std::sin (2.0 * pi * 0.25 * static_cast<double> (i) + pi * 0.25));
        float right = left * 0.5f;
        limiter.processStereo (left, right, ceiling);
        const float outputTruePeak = outputMeter.processStereo (left, right);
        if (i > 5000)
        {
            measuredSamplePeak = std::max (measuredSamplePeak, std::abs (left));
            minimumGain = std::min (minimumGain, limiter.getCurrentGain());
            maximumSteadyGain = std::max (maximumSteadyGain, limiter.getCurrentGain());
            measuredOutputPeak = std::max (measuredOutputPeak, outputTruePeak);
        }
    }

    std::cout << "METRIC true_limiter_output_dbtp=" << toDb (measuredOutputPeak) << '\n';
    std::cout << "METRIC true_limiter_output_sample_db=" << toDb (measuredSamplePeak) << '\n';
    std::cout << "METRIC true_limiter_gain_min=" << minimumGain
              << " gain_max=" << maximumSteadyGain << '\n';
    std::cout << "METRIC true_limiter_latency_samples=" << limiter.getLatencySamples() << '\n';
    std::cout << "METRIC true_limiter_sample_clamps=" << limiter.getSampleSafetyClampCount() << '\n';
    return check (measuredOutputPeak <= ceiling * 1.0001f,
                  "true-peak output stays below ceiling at +48 dB drive");
}
} // namespace

int main()
{
    bool ok = ebuToneProbe();
    ok = latencyProbe() && ok;
    ok = limiterCeilingProbe() && ok;
    if (! ok)
        return 1;

    std::cout << "PASS: True-peak detector, latency and limiter ceiling probes\n";
    return 0;
}
