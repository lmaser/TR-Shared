#include "../TRPhaseQuadrature.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <vector>

namespace
{
constexpr double pi = 3.1415926535897932384626433832795;

bool check (bool condition, const char* message)
{
    if (! condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

std::complex<double> secondOrderResponse (double coefficient, double omega)
{
    const auto z2 = std::polar (1.0, -2.0 * omega);
    return (coefficient - z2) / (1.0 - coefficient * z2);
}

double phaseErrorDegrees (const TR::DSP::AllPassQuadrature8& quadrature,
                          double sampleRate, double frequency)
{
    const double omega = 2.0 * pi * frequency / sampleRate;
    std::complex<double> real (1.0, 0.0);
    std::complex<double> imaginary = std::polar (1.0, -omega);
    for (const auto coefficient : quadrature.getRealCoefficients())
        real *= secondOrderResponse (coefficient, omega);
    for (const auto coefficient : quadrature.getImaginaryCoefficients())
        imaginary *= secondOrderResponse (coefficient, omega);

    const double phase = std::arg (imaginary / real) * 180.0 / pi;
    const auto wrappedDistance = [] (double value, double target)
    {
        return std::abs (std::remainder (value - target, 360.0));
    };
    return std::min (wrappedDistance (phase, 90.0), wrappedDistance (phase, -90.0));
}

double imageRejectionDb (const TR::DSP::AllPassQuadrature8& quadrature,
                         double sampleRate, double frequency)
{
    const double omega = 2.0 * pi * frequency / sampleRate;
    std::complex<double> real (1.0, 0.0);
    std::complex<double> imaginary = std::polar (1.0, -omega);
    for (const auto coefficient : quadrature.getRealCoefficients())
        real *= secondOrderResponse (coefficient, omega);
    for (const auto coefficient : quadrature.getImaginaryCoefficients())
        imaginary *= secondOrderResponse (coefficient, omega);

    const double sum = std::abs (real + std::complex<double> (0.0, 1.0) * imaginary);
    const double difference = std::abs (real - std::complex<double> (0.0, 1.0) * imaginary);
    const double wanted = std::max (sum, difference);
    const double image = std::max (1.0e-15, std::min (sum, difference));
    return 20.0 * std::log10 (wanted / image);
}

double firImageRejectionDb (int windowSamples, double sampleRate,
                            double lowFrequency, double highFrequency)
{
    std::vector<TR::DSP::HilbertFoldedTap> taps;
    TR::DSP::buildBlackmanHilbertFoldedTaps (windowSamples, taps);
    const int firLength = windowSamples - 1;
    double minimumRejection = 300.0;

    for (int point = 0; point < 256; ++point)
    {
        const double unit = static_cast<double> (point) / 255.0;
        const double frequency = lowFrequency * std::pow (highFrequency / lowFrequency, unit);
        const double omega = 2.0 * pi * frequency / sampleRate;
        std::complex<double> response (0.0, 0.0);
        for (const auto& tap : taps)
        {
            const int mirror = firLength - 1 - tap.offset;
            response += static_cast<double> (tap.coeff)
                * (std::polar (1.0, -omega * tap.offset)
                   - std::polar (1.0, -omega * mirror));
        }
        const double magnitude = std::abs (response);
        const double rejection = 20.0 * std::log10 ((1.0 + magnitude)
            / std::max (1.0e-15, std::abs (1.0 - magnitude)));
        minimumRejection = std::min (minimumRejection, rejection);
    }
    return minimumRejection;
}
} // namespace

int main()
{
    bool ok = true;

    for (const int windowSamples : { 128, 256, 512, 1024, 2048 })
    {
        const int firLength = windowSamples - 1;
        const int half = firLength / 2;
        std::vector<float> legacyCoefficients (static_cast<size_t> (firLength), 0.0f);
        for (int index = 0; index < firLength; ++index)
        {
            const int n = index - half;
            if (n != 0 && (n % 2) != 0)
                legacyCoefficients[static_cast<size_t> (index)] = 2.0f
                    / (static_cast<float> (pi) * static_cast<float> (n));
            const float blackman = 0.42f
                - 0.5f * std::cos (2.0f * static_cast<float> (pi) * static_cast<float> (index)
                                   / static_cast<float> (firLength - 1))
                + 0.08f * std::cos (4.0f * static_cast<float> (pi) * static_cast<float> (index)
                                    / static_cast<float> (firLength - 1));
            legacyCoefficients[static_cast<size_t> (index)] *= blackman;
        }

        std::vector<TR::DSP::HilbertFoldedTap> actualTaps;
        TR::DSP::buildBlackmanHilbertFoldedTaps (windowSamples, actualTaps);
        size_t actualIndex = 0;
        for (int index = 0; index < half; ++index)
        {
            const float coefficient = legacyCoefficients[static_cast<size_t> (index)];
            if (std::abs (coefficient) < 1.0e-12f)
                continue;
            ok = check (actualIndex < actualTaps.size()
                        && actualTaps[actualIndex].offset == index
                        && actualTaps[actualIndex].coeff == coefficient,
                        "FREQ folded FIR taps are bit-identical") && ok;
            ++actualIndex;
        }
        ok = check (actualIndex == actualTaps.size(),
                    "FREQ folded FIR tap count is unchanged") && ok;
    }

    TR::DSP::FirstOrderAllPass shared;
    float referenceState = 0.0f;
    for (int sample = 0; sample < 4096; ++sample)
    {
        const float input = std::sin (0.013f * static_cast<float> (sample))
            + (sample % 127 == 0 ? 2.0f : 0.0f);
        const float coefficient = sample < 2048 ? 0.73f : -0.41f;
        const float reference = (-coefficient * input) + referenceState;
        referenceState = input + coefficient * reference;
        const float actual = shared.process (input, coefficient);
        ok = check (actual == reference, "DISP first-order all-pass is bit-identical") && ok;
    }

    const float dispTargetCoefficient = TR::DSP::firstOrderAllPassCoefficient (1000.0f, 48000.0f);
    double maximumFractionalMagnitudeError = 0.0;
    for (int fractionIndex = 0; fractionIndex <= 10; ++fractionIndex)
    {
        const double fraction = static_cast<double> (fractionIndex) / 10.0;
        const double coefficient = -1.0 + fraction * (dispTargetCoefficient + 1.0);
        for (int point = 1; point < 512; ++point)
        {
            const double omega = pi * static_cast<double> (point) / 512.0;
            const auto z1 = std::polar (1.0, -omega);
            const auto response = (z1 - coefficient) / (1.0 - coefficient * z1);
            maximumFractionalMagnitudeError = std::max (maximumFractionalMagnitudeError,
                std::abs (std::abs (response) - 1.0));
        }
    }
    ok = check (maximumFractionalMagnitudeError < 1.0e-12,
                "DISP fractional-stage coefficient morph preserves unit magnitude") && ok;

    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        TR::DSP::AllPassQuadrature8 quadrature;
        quadrature.prepare (sampleRate);
        double maximumPhaseError = 0.0;
        double minimumImageRejection = 300.0;
        for (int point = 0; point < 512; ++point)
        {
            const double unit = static_cast<double> (point) / 511.0;
            const double highFrequency = std::min (20000.0, sampleRate * 0.5 - 20.0);
            const double frequency = 20.0 * std::pow (highFrequency / 20.0, unit);
            maximumPhaseError = std::max (maximumPhaseError,
                phaseErrorDegrees (quadrature, sampleRate, frequency));
            minimumImageRejection = std::min (minimumImageRejection,
                imageRejectionDb (quadrature, sampleRate, frequency));
        }

        const double allowedPhaseError = sampleRate <= 48000.0 ? 0.8
            : (sampleRate <= 96000.0 ? 1.3 : 2.0);
        const double requiredImageRejection = sampleRate <= 48000.0 ? 43.0
            : (sampleRate <= 96000.0 ? 39.0 : 35.0);
        ok = check (maximumPhaseError <= allowedPhaseError,
                    "FREQ all-pass phase error stays within the multi-rate contract") && ok;
        ok = check (minimumImageRejection >= requiredImageRejection,
                    "FREQ all-pass image rejection stays within the multi-rate contract") && ok;

        for (int sample = 0; sample < 8192; ++sample)
        {
            const auto output = quadrature.process (sample == 0 ? 1.0f : 0.0f);
            ok = check (std::isfinite (output.first) && std::isfinite (output.second),
                        "FREQ all-pass impulse remains finite") && ok;
        }

        std::cout << "allpass_sr=" << sampleRate
                  << " max_phase_error_deg=" << maximumPhaseError
                  << " min_image_rejection_db=" << minimumImageRejection << '\n';
    }

    const double fir512Rejection = firImageRejectionDb (512, 48000.0, 100.0, 16000.0);
    const double fir1024Rejection = firImageRejectionDb (1024, 48000.0, 100.0, 16000.0);
    const double fir2048Rejection = firImageRejectionDb (2048, 48000.0, 100.0, 16000.0);
    ok = check (fir512Rejection >= 16.0, "512-sample FIR baseline is characterised") && ok;
    ok = check (fir1024Rejection >= 43.0, "1024-sample FIR reaches production image rejection") && ok;
    ok = check (fir2048Rejection >= 75.0, "2048-sample FIR reaches high-quality image rejection") && ok;
    std::cout << "fir_48k_100_16k_irr_db window512=" << fir512Rejection
              << " window1024=" << fir1024Rejection
              << " window2048=" << fir2048Rejection << '\n';

    if (! ok)
        return 1;
    std::cout << "PASS: phase, quadrature, image-rejection and stability contracts\n";
    return 0;
}
