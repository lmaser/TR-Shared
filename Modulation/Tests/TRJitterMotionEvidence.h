#pragma once

#include <JuceHeader.h>

#include <cmath>
#include <fstream>
#include <memory>
#include <vector>

namespace TR::Modulation::Tests
{
struct JitterComparison
{
    double nativeDeviationRms = 0.0;
    double matrixDeviationRms = 0.0;
    double deviationRatio = 0.0;
    double nativeMatrixCorrelation = 0.0;
};

inline double rmsDifference(const std::vector<float>& a, const std::vector<float>& b,
                            std::size_t skip = 0)
{
    if (a.size() != b.size() || skip >= a.size()) return 0.0;
    double energy = 0.0;
    for (std::size_t index = skip; index < a.size(); ++index)
    {
        const auto difference = static_cast<double>(a[index]) - b[index];
        energy += difference * difference;
    }
    return std::sqrt(energy / static_cast<double>(a.size() - skip));
}

inline double signalRms(const std::vector<float>& values, std::size_t skip = 0)
{
    if (skip >= values.size()) return 0.0;
    double energy = 0.0;
    for (std::size_t index = skip; index < values.size(); ++index)
    {
        const auto value = static_cast<double>(values[index]);
        energy += value * value;
    }
    return std::sqrt(energy / static_cast<double>(values.size() - skip));
}

inline double rmsRatio(const std::vector<float>& native,
                       const std::vector<float>& matrix,
                       std::size_t skip = 0)
{
    const auto nativeRms = signalRms(native, skip);
    return nativeRms > 1.0e-15 ? signalRms(matrix, skip) / nativeRms : 0.0;
}

inline double maximumWindowedRmsRatioError(const std::vector<float>& native,
                                           const std::vector<float>& matrix,
                                           std::size_t skip,
                                           std::size_t window)
{
    if (native.size() != matrix.size() || window == 0 || skip >= native.size())
        return 1.0;
    double maximumError = 0.0;
    for (auto begin = skip; begin + window <= native.size(); begin += window)
    {
        double nativeEnergy = 0.0, matrixEnergy = 0.0;
        for (auto index = begin; index < begin + window; ++index)
        {
            nativeEnergy += static_cast<double>(native[index]) * native[index];
            matrixEnergy += static_cast<double>(matrix[index]) * matrix[index];
        }
        if (nativeEnergy > 1.0e-18)
            maximumError = std::max(maximumError,
                std::abs(std::sqrt(matrixEnergy / nativeEnergy) - 1.0));
    }
    return maximumError;
}

inline double correlation(const std::vector<float>& a, const std::vector<float>& b,
                          std::size_t skip = 0)
{
    if (a.size() != b.size() || skip >= a.size()) return 0.0;
    double sumA = 0.0, sumB = 0.0;
    const auto count = static_cast<double>(a.size() - skip);
    for (std::size_t index = skip; index < a.size(); ++index)
    {
        sumA += a[index];
        sumB += b[index];
    }
    const auto meanA = sumA / count;
    const auto meanB = sumB / count;
    double dot = 0.0, energyA = 0.0, energyB = 0.0;
    for (std::size_t index = skip; index < a.size(); ++index)
    {
        const auto x = static_cast<double>(a[index]) - meanA;
        const auto y = static_cast<double>(b[index]) - meanB;
        dot += x * y;
        energyA += x * x;
        energyB += y * y;
    }
    return dot / std::sqrt(energyA * energyB + 1.0e-30);
}

inline JitterComparison compareJitterRenders(const std::vector<float>& baseline,
                                             const std::vector<float>& native,
                                             const std::vector<float>& matrix,
                                             std::size_t skip)
{
    JitterComparison result;
    result.nativeDeviationRms = rmsDifference(native, baseline, skip);
    result.matrixDeviationRms = rmsDifference(matrix, baseline, skip);
    result.deviationRatio = result.nativeDeviationRms > 1.0e-15
        ? result.matrixDeviationRms / result.nativeDeviationRms : 0.0;
    result.nativeMatrixCorrelation = correlation(native, matrix, skip);
    return result;
}

inline bool writeStereoWav(const juce::File& file, const std::vector<float>& interleaved,
                           double sampleRate)
{
    if ((interleaved.size() & 1u) != 0u) return false;
    file.deleteFile();
    auto stream = std::unique_ptr<juce::FileOutputStream>(file.createOutputStream());
    if (stream == nullptr) return false;
    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(
        stream.release(), sampleRate, 2, 24, {}, 0));
    if (writer == nullptr) return false;
    const auto frames = static_cast<int>(interleaved.size() / 2);
    juce::AudioBuffer<float> buffer(2, frames);
    for (int frame = 0; frame < frames; ++frame)
        for (int channel = 0; channel < 2; ++channel)
            buffer.setSample(channel, frame,
                interleaved[static_cast<std::size_t>(frame * 2 + channel)]);
    return writer->writeFromAudioSampleBuffer(buffer, 0, frames);
}

inline std::vector<float> differenceRender(const std::vector<float>& a,
                                           const std::vector<float>& b)
{
    std::vector<float> result(juce::jmin(a.size(), b.size()));
    for (std::size_t index = 0; index < result.size(); ++index)
        result[index] = a[index] - b[index];
    return result;
}

inline bool writeFourLaneFloatTrace(const juce::File& file,
                                    const std::vector<float>& native0,
                                    const std::vector<float>& native1,
                                    const std::vector<float>& matrix0,
                                    const std::vector<float>& matrix1)
{
    if (native0.size() != native1.size() || native0.size() != matrix0.size()
        || native0.size() != matrix1.size())
        return false;
    std::ofstream stream(file.getFullPathName().toStdString(),
                         std::ios::binary | std::ios::trunc);
    for (std::size_t sample = 0; sample < native0.size(); ++sample)
    {
        const float frame[4] { native0[sample], native1[sample],
                               matrix0[sample], matrix1[sample] };
        stream.write(reinterpret_cast<const char*>(frame), sizeof(frame));
    }
    return stream.good();
}
}
