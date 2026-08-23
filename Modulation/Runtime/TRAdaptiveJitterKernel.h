#pragma once

#include <JuceHeader.h>
#include <cmath>

namespace TR::Modulation::AdaptiveJitter
{
enum class ResponseProfile
{
	standard,
	rhythmic
};

struct ResponseConfig
{
	ResponseProfile profile = ResponseProfile::standard;
	float toneCeilSampleRateRatio = 0.22f;
	float toneWeightMaximum = 0.78f;
	bool quinticAmountMapping = false;
};

struct Response
{
	float amountMapped = 0.0f;
	float delayMs = 1.0f;
	float shortness = 0.0f;
	float longness = 0.0f;
	float driftRateHz = 0.1f;
	float flutterRateHz = 4.0f;
	float toneRateHz = 0.0f;
	float driftWeight = 0.4f;
	float flutterWeight = 0.5f;
	float toneWeight = 0.0f;
	float delayDepthOct = 0.0f;
	float feedbackDepth = 0.0f;
};

inline float smoothStep01(float value) noexcept
{
	const auto t = juce::jlimit(0.0f, 1.0f, value);
	return t * t * (3.0f - 2.0f * t);
}

inline Response evaluateResponse(float ratePeriodMilliseconds, float depthPeriodSeconds,
	float amount, float sampleRate, int laneIndex, ResponseConfig config = {}) noexcept
{
	constexpr float minimumDelaySeconds = 0.00005f;
	constexpr float shortReferenceMs = 8.0f;
	constexpr float middleReferenceMs = 500.0f;
	constexpr float longReferenceMs = 4000.0f;
	constexpr float longnessReferenceMs = 250.0f;
	constexpr float highStart = 0.55f;
	constexpr float highRange = 0.45f;
	constexpr float extremeStart = 0.82f;
	constexpr float extremeRange = 0.18f;

	Response result;
	const auto inputAmount = juce::jlimit(0.0f, 1.0f, amount);
	result.amountMapped = config.quinticAmountMapping
		? 0.52f * inputAmount + 0.48f * inputAmount * inputAmount * inputAmount
			* inputAmount * inputAmount
		: inputAmount;

	const auto safeSampleRate = juce::jmax(1.0f, sampleRate);
	result.delayMs = juce::jmax(minimumDelaySeconds * 1000.0f,
		ratePeriodMilliseconds);
	const auto rateSeconds = result.delayMs * 0.001f;
	const auto depthSeconds = juce::jmax(minimumDelaySeconds, depthPeriodSeconds);
	const auto delayHz = 1.0f / rateSeconds;
	result.shortness = juce::jlimit(0.0f, 1.0f,
		std::log2(middleReferenceMs / result.delayMs)
			/ std::log2(middleReferenceMs / shortReferenceMs));
	result.longness = juce::jlimit(0.0f, 1.0f,
		std::log2(result.delayMs / longnessReferenceMs)
			/ std::log2(longReferenceMs / longnessReferenceMs));

	const auto high = smoothStep01((result.amountMapped - highStart) / highRange);
	const auto extreme = smoothStep01((result.amountMapped - extremeStart) / extremeRange);
	const auto baseDriftRate = juce::jlimit(0.03f, 2.0f,
		(0.08f + (1.20f - 0.08f) * result.amountMapped)
			* (1.0f - 0.65f * result.longness)
			* (1.0f + 0.10f * result.shortness));
	const auto fastFlutterRate = juce::jlimit(2.0f, 7000.0f,
		(4.0f + (130.0f - 4.0f) * result.amountMapped)
			* std::pow(250.0f / result.delayMs, 0.90f));

	float tonalness = 1.0f;
	if (config.profile == ResponseProfile::rhythmic)
	{
		const auto normalizedDelay = juce::jmax(0.0f, result.delayMs) / 40.0f;
		tonalness = 1.0f / (1.0f + std::pow(normalizedDelay, 3.20f));
		const auto rhythmicness = 1.0f - tonalness;
		const auto rhythmicRate = juce::jlimit(0.01f, 24.0f,
			0.10f / juce::jmax(rateSeconds, 0.001f));
		result.driftRateHz = rhythmicRate + (baseDriftRate - rhythmicRate) * tonalness;
		const auto fastBlend = std::pow(tonalness, 1.50f);
		result.flutterRateHz = rhythmicRate
			+ (fastFlutterRate - rhythmicRate) * fastBlend;
		result.driftWeight = juce::jlimit(0.18f, 0.72f,
			0.42f + 0.30f * result.longness - 0.14f * result.shortness
				+ 0.24f * rhythmicness);
		result.flutterWeight = juce::jlimit(0.35f, 0.95f,
			0.45f + 0.38f * result.shortness + 0.12f * high)
			* std::pow(tonalness, 2.0f);
	}
	else
	{
		result.driftRateHz = baseDriftRate;
		result.flutterRateHz = fastFlutterRate;
		result.driftWeight = juce::jlimit(0.18f, 0.72f,
			0.42f + 0.30f * result.longness - 0.14f * result.shortness);
		result.flutterWeight = juce::jlimit(0.35f, 0.95f,
			0.45f + 0.38f * result.shortness + 0.12f * high);
	}

	const auto toneAmount = smoothStep01((result.amountMapped - 0.18f) / 0.82f);
	const auto toneLift = 4.0f + 190.0f * result.amountMapped
		+ 60.0f * high + 90.0f * extreme;
	const auto toneShort = std::pow(result.shortness, 0.70f);
	const auto harmonic = (laneIndex & 1) == 0 ? 1.0f : 1.618f;
	const auto toneCeil = juce::jmin(12000.0f,
		safeSampleRate * config.toneCeilSampleRateRatio);
	result.toneRateHz = juce::jlimit(0.0f, toneCeil,
		delayHz * toneLift * toneShort * harmonic);
	result.toneWeight = toneAmount * std::pow(result.shortness, 0.55f)
		* (0.35f + 0.55f * result.amountMapped);
	if (config.profile == ResponseProfile::rhythmic)
		result.toneWeight *= std::pow(tonalness, 2.50f);
	result.toneWeight = juce::jlimit(0.0f, config.toneWeightMaximum,
		result.toneWeight);

	auto depthRatio = 0.055f * std::pow(result.amountMapped, 1.05f);
	if (config.profile == ResponseProfile::rhythmic)
	{
		const auto rhythmicness = 1.0f - tonalness;
		depthRatio *= 1.0f + std::pow(rhythmicness, 0.85f);
	}
	const auto maximumDepth = depthSeconds * 0.12f;
	const auto depth = juce::jlimit(1.0e-7f, maximumDepth,
		depthSeconds * depthRatio);
	result.delayDepthOct = std::log2((depthSeconds + depth) / depthSeconds);
	result.feedbackDepth = (0.010f + 0.055f * result.amountMapped)
		* result.amountMapped * (1.0f + 0.20f * result.shortness);
	return result;
}

struct ChaosState
{
	float previous = 0.0f;
	float current = 0.0f;
	float next = 0.0f;
	float phase = 0.0f;
	float driftPhase = 0.0f;
	float driftFrequencyHz = 0.0f;
	juce::Random random;

	void resetZeroToRandom(juce::int64 seed) noexcept
	{
		previous = current = 0.0f;
		phase = driftPhase = driftFrequencyHz = 0.0f;
		random.setSeed(seed);
		next = random.nextFloat() * 2.0f - 1.0f;
	}

	void resetRandomised(juce::int64 seed) noexcept
	{
		random.setSeed(seed);
		previous = random.nextFloat() * 2.0f - 1.0f;
		current = previous;
		next = random.nextFloat() * 2.0f - 1.0f;
		phase = random.nextFloat();
		driftPhase = random.nextFloat();
		driftFrequencyHz = 0.0f;
	}
};

inline void advanceChaosEngine (
	float& prev, float& curr, float& next, float& phase,
	float& driftPhase, float& driftFreqHz, float& output,
	juce::Random& rng, float period, float amountNorm, float sampleRate,
	float driftAmplitude, float twoPi) noexcept
{
	const float safePeriod = juce::jmax (1.0f, period);
	phase += 1.0f / safePeriod;
	if (phase >= 1.0f)
	{
		phase -= std::floor (phase);
		prev = curr;
		curr = next;
		next = rng.nextFloat() * 2.0f - 1.0f;
		const float driftBase = sampleRate / safePeriod * 0.37f;
		driftFreqHz = driftBase * (0.88f + rng.nextFloat() * 0.24f);
	}
	const float t = juce::jlimit (0.0f, 1.0f, phase);
	const float t2 = t * t;
	const float t3 = t2 * t;
	const float u = t3 * (t * (t * 6.0f - 15.0f) + 10.0f);
	const float shValue = curr + (next - curr) * u;

	driftPhase += driftFreqHz / sampleRate;
	if (driftPhase > 1e6f)
		driftPhase -= 1e6f;
	const float driftValue = std::sin (driftPhase * twoPi) * driftAmplitude;

	const float shWeight = juce::jlimit (0.0f, 1.0f, amountNorm * 1.5f - 0.15f);
	output = driftValue + shValue * shWeight;
}

inline float advanceChaosEngine(ChaosState& state, float period, float amountNorm,
	float sampleRate, float driftAmplitude, float twoPi) noexcept
{
	float output = 0.0f;
	advanceChaosEngine(state.previous, state.current, state.next, state.phase,
		state.driftPhase, state.driftFrequencyHz, output, state.random,
		period, amountNorm, sampleRate, driftAmplitude, twoPi);
	return output;
}

inline float advanceTonal(float& phase, float& smoothedRateHz, float targetRateHz,
	float sampleRate, float initialSmoothingTauSeconds, bool oddLane,
	float fundamentalWeight, float secondWeight, float thirdWeight,
	float secondPhaseLeft, float secondPhaseRight,
	float thirdPhaseLeft, float thirdPhaseRight, float twoPi) noexcept
{
	if (targetRateHz <= 0.0f)
	{
		smoothedRateHz = 0.0f;
		return 0.0f;
	}
	const float smoothing = std::exp(-1.0f
		/ (sampleRate * initialSmoothingTauSeconds));
	if (smoothedRateHz <= 0.0f)
		smoothedRateHz = targetRateHz;
	else
		smoothedRateHz = smoothedRateHz * smoothing
		                 + targetRateHz * (1.0f - smoothing);
	phase += smoothedRateHz / sampleRate;
	phase -= std::floor(phase);
	const float radians = phase * twoPi;
	return std::sin(radians) * fundamentalWeight
		+ std::sin(radians * 2.0f + (oddLane ? secondPhaseRight : secondPhaseLeft))
		  * secondWeight
		+ std::sin(radians * 3.0f + (oddLane ? thirdPhaseRight : thirdPhaseLeft))
		  * thirdWeight;
}
}
