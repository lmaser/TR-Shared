#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace TR::DSP
{

struct FirstOrderAllPass
{
    float z1 = 0.0f;

    void reset() noexcept { z1 = 0.0f; }

    float process (float input, float coefficient) noexcept
    {
        const float output = (-coefficient * input) + z1;
        z1 = input + coefficient * output;
        return output;
    }
};

inline float firstOrderAllPassCoefficient (float frequency, float sampleRate) noexcept
{
    constexpr float pi = 3.14159265358979323846f;
    const float tangent = std::tan (pi * frequency / sampleRate);
    if (! std::isfinite (tangent))
        return 0.0f;
    return (1.0f - tangent) / (1.0f + tangent);
}

struct HilbertFoldedTap
{
    int offset = 0;
    float coeff = 0.0f;
};

inline void buildBlackmanHilbertFoldedTaps (int windowSamples,
                                             std::vector<HilbertFoldedTap>& destination)
{
    constexpr float pi = 3.14159265358979323846f;
    constexpr float twoPi = 2.0f * pi;
    const int firLength = windowSamples - 1;
    const int half = firLength / 2;
    destination.clear();
    destination.reserve (static_cast<size_t> ((firLength + 3) / 4));

    for (int index = 0; index < half; ++index)
    {
        const int n = index - half;
        if ((n % 2) == 0)
            continue;

        const float blackman = 0.42f
            - 0.5f * std::cos (twoPi * static_cast<float> (index) / static_cast<float> (firLength - 1))
            + 0.08f * std::cos (2.0f * twoPi * static_cast<float> (index) / static_cast<float> (firLength - 1));
        const float coefficient = (2.0f / (pi * static_cast<float> (n))) * blackman;
        if (std::abs (coefficient) >= 1.0e-12f)
            destination.push_back ({ index, coefficient });
    }
}

class AllPassQuadrature8
{
public:
    void prepare (double sampleRate, double passbandEdgeHz = 20.0) noexcept
    {
        const double safeSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        const double transition = std::clamp (2.0 * passbandEdgeHz / safeSampleRate,
                                              1.0e-6, 0.499999);
        const auto coefficients = designCoefficients (transition);
        for (size_t stage = 0; stage < 4; ++stage)
        {
            realCoefficients_[stage] = static_cast<float> (coefficients[stage * 2]);
            imaginaryCoefficients_[stage] = static_cast<float> (coefficients[stage * 2 + 1]);
        }
        reset();
    }

    void reset() noexcept
    {
        for (auto& stage : realStages_)
            stage.reset();
        for (auto& stage : imaginaryStages_)
            stage.reset();
        imaginaryDelay_ = 0.0f;
    }

    std::pair<float, float> process (float input) noexcept
    {
        float real = input;
        float imaginary = input;
        for (size_t stage = 0; stage < 4; ++stage)
        {
            real = realStages_[stage].process (real, realCoefficients_[stage]);
            imaginary = imaginaryStages_[stage].process (imaginary, imaginaryCoefficients_[stage]);
        }

        const float delayedImaginary = imaginaryDelay_;
        imaginaryDelay_ = imaginary;
        return { real, delayedImaginary };
    }

    const std::array<float, 4>& getRealCoefficients() const noexcept { return realCoefficients_; }
    const std::array<float, 4>& getImaginaryCoefficients() const noexcept { return imaginaryCoefficients_; }

private:
    struct SecondOrderAllPass
    {
        float x1 = 0.0f;
        float x2 = 0.0f;
        float y1 = 0.0f;
        float y2 = 0.0f;

        void reset() noexcept { x1 = x2 = y1 = y2 = 0.0f; }

        float process (float input, float coefficient) noexcept
        {
            const float output = coefficient * (input + y2) - x2;
            x2 = x1;
            x1 = input;
            y2 = y1;
            y1 = output;
            return output;
        }
    };

    // Minimal coefficient designer derived from Laurent de Soras' HIIR
    // PolyphaseIir2Designer (WTFPL v2): http://ldesoras.free.fr/prod.html#src_hiir
    static std::array<double, 8> designCoefficients (double transition) noexcept
    {
        constexpr double pi = 3.1415926535897932384626433832795;
        double k = std::tan ((1.0 - transition * 2.0) * pi / 4.0);
        k *= k;
        const double fourthRoot = std::pow (1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - fourthRoot) / (1.0 + fourthRoot);
        const double e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        constexpr int order = 17;

        std::array<double, 8> result {};
        for (int index = 0; index < static_cast<int> (result.size()); ++index)
        {
            const int c = index + 1;
            double numeratorAccumulator = 0.0;
            int sign = 1;
            for (int i = 0;; ++i)
            {
                const double term = std::pow (q, i * (i + 1))
                    * std::sin ((2 * i + 1) * c * pi / order) * sign;
                numeratorAccumulator += term;
                if (std::abs (term) <= 1.0e-100)
                    break;
                sign = -sign;
            }

            double denominatorAccumulator = 0.0;
            sign = -1;
            for (int i = 1;; ++i)
            {
                const double term = std::pow (q, i * i)
                    * std::cos (2 * i * c * pi / order) * sign;
                denominatorAccumulator += term;
                if (std::abs (term) <= 1.0e-100)
                    break;
                sign = -sign;
            }

            const double numerator = numeratorAccumulator * std::pow (q, 0.25);
            const double w = numerator / (denominatorAccumulator + 0.5);
            const double w2 = w * w;
            const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            result[static_cast<size_t> (index)] = (1.0 - x) / (1.0 + x);
        }
        return result;
    }

    std::array<SecondOrderAllPass, 4> realStages_ {};
    std::array<SecondOrderAllPass, 4> imaginaryStages_ {};
    std::array<float, 4> realCoefficients_ {};
    std::array<float, 4> imaginaryCoefficients_ {};
    float imaginaryDelay_ = 0.0f;
};

} // namespace TR::DSP
