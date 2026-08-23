#include "SimpleVisualSignature.h"

#include "../Runtime/SimpleSignatureGeometry.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace TR::SimpleUIV2
{
namespace
{
struct SignaturePaintState
{
    const EffectiveAppearance& appearance;
    const std::array<float, 12>& values;
    const SignatureAudioSnapshot* audio = nullptr;
    const std::array<float, 64>* spectrum = nullptr;
    const std::array<float, 64>* previousSpectrum = nullptr;
    const std::array<float, 64>* olderSpectrum = nullptr;
    float responseEnvelope = 0.0f;
    const juce::Component* colourSource = nullptr;
};

void paintAfterimageSignature(juce::Graphics&, juce::Rectangle<float>, const SignaturePaintState&);
void paintDelayTimelineSignature(juce::Graphics&, juce::Rectangle<float>, const SignaturePaintState&);
void paintGrainRibbonSignature(juce::Graphics&, juce::Rectangle<float>, const SignaturePaintState&);
void paintPhaseContourSignature(juce::Graphics&, juce::Rectangle<float>, const SignaturePaintState&);
void paintCarrierTopologySignature(juce::Graphics&, juce::Rectangle<float>, const SignaturePaintState&);
void paintTemporalMaterialSignature(juce::Graphics&, juce::Rectangle<float>, const SignaturePaintState&);
void paintProcessedSignalTrace(juce::Graphics&, juce::Rectangle<float>,
                               const SignatureAudioSnapshot&, const juce::Component*);
}

SimpleVisualSignature::SimpleVisualSignature(const SimplePluginDefinition& source, SimpleJuceBackend& adapter)
    : definition(source), backend(adapter)
{
    setInterceptsMouseClicks(true, false);
    setComponentID("visual-signature");
    setTooltip("INPUT and OUTPUT activity. Click an edge meter to reset its peak.");
}

void SimpleVisualSignature::setAppearance(const EffectiveAppearance& next)
{
    appearance = next;
    repaint();
}

void SimpleVisualSignature::refresh(const ParameterSnapshot& snapshot)
{
    updateMeters();
    if (const auto* source = backend.signatureAudioSnapshot())
    {
        audioSnapshot = *source;
        hasAudioSnapshot = true;
    }
    else
    {
        hasAudioSnapshot = false;
    }
    updateTemporalSpectrum();

    std::array<float, 12> targets {};
    if (definition.signatureModel == SignatureModel::delayTimeline)
    {
        targets[0] = semanticValue("eventSpacing", snapshot);
        targets[1] = semanticValue("recurrence", snapshot);
        targets[2] = semanticValue("satelliteDensity", snapshot);
        targets[3] = semanticValue("feedbackPolarity", snapshot);
    }
    else if (definition.signatureModel == SignatureModel::grainRibbon)
    {
        const std::array<const char*, 9> roles { "grainLifetime", "sourceSpan", "phaseA", "phaseB",
                                                 "phaseC", "voiceCount", "taper", "direction", "pitch" };
        for (std::size_t index = 0; index < roles.size(); ++index)
            targets[index] = semanticValue(roles[index], snapshot);
    }
    else if (definition.signatureModel == SignatureModel::phaseContour)
    {
        const std::array<const char*, 9> roles { "phaseCentre", "stageDepth", "seriesDepth", "phaseShape",
                                                 "feedbackMagnitude", "feedbackPolarity", "alternatePolarity",
                                                 "stereoTopology", "activity" };
        for (std::size_t index = 0; index < roles.size(); ++index)
            targets[index] = semanticValue(roles[index], snapshot);
    }
    else if (definition.signatureModel == SignatureModel::carrierTopology)
    {
        const std::array<const char*, 10> roles { "carrierFrequency", "enginePosition", "harmonicAmount",
                                                  "harmonicCapacity", "feedbackMagnitude", "feedbackPolarity",
                                                  "feedbackSpacing", "engineBias", "engineRectify", "stereoTopology" };
        for (std::size_t index = 0; index < roles.size(); ++index)
            targets[index] = semanticValue(roles[index], snapshot);
    }
    else if (definition.signatureModel == SignatureModel::temporalMaterial)
    {
        // Audio-only model: geometry comes from the measured wet snapshot.
    }
    else
    {
        targets[0] = semanticValue("afterimageDistance", snapshot);
        targets[1] = semanticValue("afterimageDensity", snapshot);
        targets[2] = semanticValue("asymmetry", snapshot);
        targets[3] = semanticValue("stereoTopology", snapshot);
    }
    if (!valuesInitialised || appearance.motion == MotionIntensity::off)
    {
        semanticValues = targets;
        valuesInitialised = true;
    }
    else if (definition.signatureModel == SignatureModel::grainRibbon)
    {
        std::array<float, 9> current {};
        std::array<float, 9> target {};
        std::copy_n(semanticValues.begin(), current.size(), current.begin());
        std::copy_n(targets.begin(), target.size(), target.begin());
        const auto updated = updateGrainRibbonDisplayValues(current, target, true);
        std::copy(updated.begin(), updated.end(), semanticValues.begin());
    }
    else
    {
        const auto smoothing = appearance.motion == MotionIntensity::full ? 0.34f : 0.20f;
        for (std::size_t index = 0; index < semanticValues.size(); ++index)
            semanticValues[index] += (targets[index] - semanticValues[index]) * smoothing;
    }

    if (appearance.visualResponse && appearance.motion != MotionIntensity::off)
        responseEnvelope = juce::jlimit(0.0f, 1.0f,
                                        juce::jmax(backend.outputMeterPeak(),
                                                   responseEnvelope * 0.78f));
    else
        responseEnvelope = 0.0f;

    repaint();
}

void SimpleVisualSignature::updateMeters()
{
    const auto update = [] (float target, float& level, float& peak, int& hold, bool& clipped)
    {
        target = juce::jlimit(0.0f, 2.0f, target);
        level = juce::jmax(target, level * 0.82f);
        if (target >= peak)
        {
            peak = target;
            hold = 45;
        }
        else if (hold > 0)
            --hold;
        else
            peak *= 0.965f;
        clipped = clipped || target >= 1.0f;
    };
    update(backend.inputMeterPeak(), inputLevel, inputMeterPeak, inputHoldFrames, inputClipped);
    update(backend.outputMeterPeak(), outputLevel, outputMeterPeak, outputHoldFrames, outputClipped);
}

bool SimpleVisualSignature::hitTest(int x, int)
{
    return SignatureMeterGeometry::hitTest(x, getWidth());
}

void SimpleVisualSignature::mouseDown(const juce::MouseEvent& event)
{
    if (event.x < getWidth() / 2)
    {
        inputMeterPeak = inputLevel;
        inputHoldFrames = 0;
        inputClipped = false;
    }
    else
    {
        outputMeterPeak = outputLevel;
        outputHoldFrames = 0;
        outputClipped = false;
    }
    repaint();
}

void SimpleVisualSignature::updateTemporalSpectrum()
{
    if (!hasAudioSnapshot || audioSnapshot.engine < 2 || !audioSnapshot.triggerActive
        || audioSnapshot.sampleCount < spectrumFftSize)
    {
        spectrum.fill(0.0f);
        previousSpectrum.fill(0.0f);
        olderSpectrum.fill(0.0f);
        previousSpectrumValid = false;
        olderSpectrumValid = false;
        lastSpectrumEngine = -1;
        return;
    }
    if (audioSnapshot.sequence == lastSpectrumSequence)
        return;

    if (audioSnapshot.engine != lastSpectrumEngine)
    {
        spectrum.fill(0.0f);
        previousSpectrum.fill(0.0f);
        olderSpectrum.fill(0.0f);
        spectrumValid = false;
        previousSpectrumValid = false;
        olderSpectrumValid = false;
        lastSpectrumEngine = audioSnapshot.engine;
    }

    spectrumFftData.fill(0.0f);
    const auto offset = audioSnapshot.sampleCount - spectrumFftSize;
    float inputPeak = 0.0f;
    for (int index = 0; index < spectrumFftSize; ++index)
    {
        const auto sample = audioSnapshot.samples[offset + static_cast<std::size_t>(index)];
        inputPeak = juce::jmax(inputPeak, std::abs(sample));
        const auto window = 0.5f - 0.5f * std::cos(
            juce::MathConstants<float>::twoPi * static_cast<float>(index)
            / static_cast<float>(spectrumFftSize - 1));
        spectrumFftData[static_cast<std::size_t>(index)] = sample * window;
    }
    if (inputPeak < 1.0e-4f)
    {
        spectrum.fill(0.0f);
        previousSpectrum.fill(0.0f);
        olderSpectrum.fill(0.0f);
        spectrumValid = false;
        previousSpectrumValid = false;
        olderSpectrumValid = false;
        lastSpectrumSequence = audioSnapshot.sequence;
        return;
    }

    spectrumFft.performFrequencyOnlyForwardTransform(spectrumFftData.data());
    const auto hadCurrentSpectrum = spectrumValid;
    olderSpectrum = previousSpectrum;
    olderSpectrumValid = previousSpectrumValid;
    previousSpectrum = spectrum;
    previousSpectrumValid = hadCurrentSpectrum;

    float spectralPeak = 0.0f;
    for (int bin = 1; bin <= spectrumFftSize / 2; ++bin)
        spectralPeak = juce::jmax(spectralPeak, spectrumFftData[static_cast<std::size_t>(bin)]);
    const auto normaliser = juce::jmax(spectralPeak, 1.0e-9f);
    std::array<float, spectrumBandCount> rawSpectrum {};
    const auto logNyquist = std::log(static_cast<float>(spectrumFftSize / 2));
    for (std::size_t band = 0; band < rawSpectrum.size(); ++band)
    {
        const auto proportion = static_cast<float>(band)
                              / static_cast<float>(rawSpectrum.size() - 1);
        const auto binPosition = std::exp(proportion * logNyquist);
        const auto lowerBin = juce::jlimit(1, spectrumFftSize / 2,
                                           static_cast<int>(binPosition));
        const auto upperBin = juce::jmin(spectrumFftSize / 2, lowerBin + 1);
        const auto fraction = binPosition - static_cast<float>(lowerBin);
        const auto lower = spectrumFftData[static_cast<std::size_t>(lowerBin)];
        const auto upper = spectrumFftData[static_cast<std::size_t>(upperBin)];
        const auto magnitude = (lower + (upper - lower) * fraction) / normaliser;
        const auto relativeDb = juce::Decibels::gainToDecibels(magnitude, -60.0f);
        rawSpectrum[band] = juce::jlimit(0.0f, 1.0f, (relativeDb + 60.0f) / 60.0f);
    }
    for (std::size_t band = 0; band < spectrum.size(); ++band)
    {
        const auto before = rawSpectrum[band == 0 ? 0 : band - 1];
        const auto current = rawSpectrum[band];
        const auto after = rawSpectrum[juce::jmin(band + 1, rawSpectrum.size() - 1)];
        spectrum[band] = before * 0.22f + current * 0.56f + after * 0.22f;
    }
    lastSpectrumSequence = audioSnapshot.sequence;
    spectrumValid = true;
}

float SimpleVisualSignature::semanticValue(const std::string& role,
                                           const ParameterSnapshot& values) const
{
    if (const auto effective = backend.signatureSemanticValue(role))
        return juce::jlimit(0.0f, 1.0f, *effective);
    const auto mapping = std::find_if(definition.signature.begin(), definition.signature.end(),
                                      [&](const auto& item) { return item.semanticRole == role; });
    if (mapping == definition.signature.end()) return 0.0f;
    const auto value = values.find(mapping->parameterId);
    if (value == values.end()) return 0.0f;
    if (auto* parameter = backend.parameters().getParameter(juce::String(mapping->parameterId)))
        return juce::jlimit(0.0f, 1.0f, parameter->convertTo0to1(static_cast<float>(value->second)));
    return 0.0f;
}

void SimpleVisualSignature::paint(juce::Graphics& g)
{
    const auto meterBounds = SignatureMeterGeometry::meterBounds(getLocalBounds());
    const auto hasHeaderActions = std::any_of(
        definition.pages.begin(), definition.pages.end(), [](const auto& page)
        {
            return ! page.signatureActions.empty();
        });
    const auto bounds = plotBounds(getLocalBounds(), hasHeaderActions);
    const SignaturePaintState state { appearance, semanticValues,
                                      hasAudioSnapshot ? &audioSnapshot : nullptr,
                                      spectrumValid ? &spectrum : nullptr,
                                      previousSpectrumValid ? &previousSpectrum : nullptr,
                                      olderSpectrumValid ? &olderSpectrum : nullptr,
                                      responseEnvelope, this };
    if (definition.processedSignalOverlay && hasAudioSnapshot)
        paintProcessedSignalTrace(g, bounds, audioSnapshot, this);
    if (definition.signature.empty()
        && definition.signatureModel != SignatureModel::temporalMaterial)
    {
    }
    else if (definition.signatureModel == SignatureModel::delayTimeline)
        paintDelayTimelineSignature(g, bounds, state);
    else if (definition.signatureModel == SignatureModel::grainRibbon)
        paintGrainRibbonSignature(g, bounds, state);
    else if (definition.signatureModel == SignatureModel::phaseContour)
        paintPhaseContourSignature(g, bounds, state);
    else if (definition.signatureModel == SignatureModel::carrierTopology)
        paintCarrierTopologySignature(g, bounds, state);
    else if (definition.signatureModel == SignatureModel::temporalMaterial)
        paintTemporalMaterialSignature(g, bounds, state);
    else
        paintAfterimageSignature(g, bounds, state);
    paintSignatureEdgeMeter(g, meterBounds, true, inputLevel, inputMeterPeak, inputClipped, this);
    paintSignatureEdgeMeter(g, meterBounds, false, outputLevel, outputMeterPeak, outputClipped, this);
}

juce::Rectangle<float> SimpleVisualSignature::plotBounds(
    juce::Rectangle<int> componentBounds, bool hasHeaderActions) noexcept
{
    auto bounds = componentBounds.toFloat().reduced(9.0f, 1.0f);
    if (hasHeaderActions)
        bounds = bounds.withTrimmedTop(20.0f);
    return bounds;
}

namespace
{
void paintProcessedSignalTrace(juce::Graphics& g, juce::Rectangle<float> bounds,
                               const SignatureAudioSnapshot& audio,
                               const juce::Component* colourSource)
{
    if (!audio.triggerActive || audio.sampleCount < 64) return;

    std::size_t start = 0;
    const auto searchEnd = juce::jmin(audio.sampleCount / 3, audio.sampleCount - 2);
    for (std::size_t index = 1; index < searchEnd; ++index)
        if (audio.samples[index - 1] <= 0.0f && audio.samples[index] > 0.0f)
        {
            start = index;
            break;
        }

    const auto available = audio.sampleCount - start;
    if (available < 32) return;
    float peak = 0.0f;
    for (std::size_t index = start; index < audio.sampleCount; ++index)
        peak = juce::jmax(peak, std::abs(audio.samples[index]));
    if (peak < 1.0e-4f) return;

    bounds = bounds.reduced(3.0f, 7.0f);
    const auto centreY = bounds.getCentreY();
    const auto amplitude = bounds.getHeight() * 0.34f;
    const auto gain = juce::jmin(2.5f, 0.80f / juce::jmax(0.25f, peak));
    const int points = juce::jmax(48, juce::roundToInt(bounds.getWidth()));
    juce::Path path;
    for (int point = 0; point < points; ++point)
    {
        const auto proportion = static_cast<float>(point) / static_cast<float>(points - 1);
        const auto position = proportion * static_cast<float>(available - 1);
        const auto lower = static_cast<std::size_t>(position);
        const auto upper = juce::jmin(lower + 1, available - 1);
        const auto fraction = position - static_cast<float>(lower);
        const auto sample = audio.samples[start + lower]
                          + (audio.samples[start + upper] - audio.samples[start + lower]) * fraction;
        const auto x = bounds.getX() + proportion * bounds.getWidth();
        const auto y = centreY - juce::jlimit(-1.0f, 1.0f, sample * gain) * amplitude;
        if (point == 0) path.startNewSubPath(x, y);
        else path.lineTo(x, y);
    }
    g.setColour(simpleColour(SimpleColourRole::processedSignal, colourSource));
    g.strokePath(path, juce::PathStrokeType(1.15f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
}

void paintTemporalMaterialSignature(juce::Graphics& g, juce::Rectangle<float> bounds,
                                    const SignaturePaintState& state)
{
    const auto left = bounds.getX() + 2.0f;
    const auto right = bounds.getRight() - 2.0f;
    const auto centreY = bounds.getCentreY();
    const auto ink = simpleColour(SimpleColourRole::text, state.colourSource);
    const auto divider = simpleColour(SimpleColourRole::divider, state.colourSource);
    g.setColour(divider.withAlpha(0.58f));
    g.drawLine(left, centreY, right, centreY, 1.0f);

    const auto* audio = state.audio;
    if (audio == nullptr || !audio->triggerActive)
        return;

    if (audio->engine >= 2)
    {
        if (state.spectrum == nullptr) return;
        const auto accent = simpleColour(SimpleColourRole::accent, state.colourSource);
        const auto bottom = bounds.getBottom() - 5.0f;
        const auto height = bounds.getHeight() - 10.0f;
        const auto makeSpectrumPath = [&](const std::array<float, 64>& values)
        {
            juce::Path path;
            for (std::size_t index = 0; index < values.size(); ++index)
            {
                const auto proportion = static_cast<float>(index)
                                      / static_cast<float>(values.size() - 1);
                const auto x = left + proportion * (right - left);
                const auto y = bottom - values[index] * height;
                if (index == 0) path.startNewSubPath(x, y);
                else path.lineTo(x, y);
            }
            return path;
        };
        if (audio->engine == 3 && state.olderSpectrum != nullptr
            && state.previousSpectrum != nullptr)
        {
            g.setColour(accent.withAlpha(0.14f));
            g.strokePath(makeSpectrumPath(*state.olderSpectrum),
                         juce::PathStrokeType(1.0f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
            g.setColour(accent.withAlpha(0.28f));
            g.strokePath(makeSpectrumPath(*state.previousSpectrum),
                         juce::PathStrokeType(1.15f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
        }
        g.setColour(ink);
        g.strokePath(makeSpectrumPath(*state.spectrum),
                     juce::PathStrokeType(1.8f, juce::PathStrokeType::curved,
                                          juce::PathStrokeType::rounded));
        return;
    }

    if (audio->sampleCount < 8) return;

    float peak = 0.0f;
    for (std::size_t index = 0; index < audio->sampleCount; ++index)
        peak = juce::jmax(peak, std::abs(audio->samples[index]));
    if (peak < 1.0e-4f) return;

    const auto displayGain = 0.82f / peak;
    const auto halfHeight = bounds.getHeight() * 0.46f;
    const auto pixelCount = juce::jmax(2, juce::roundToInt(right - left));
    juce::Path waveform;
    for (int pixel = 0; pixel <= pixelCount; ++pixel)
    {
        const auto proportion = static_cast<float>(pixel) / static_cast<float>(pixelCount);
        const auto source = proportion * static_cast<float>(audio->sampleCount - 1);
        const auto first = static_cast<std::size_t>(source);
        const auto second = juce::jmin(first + 1, audio->sampleCount - 1);
        const auto fraction = source - static_cast<float>(first);
        const auto sample = audio->samples[first]
                          + (audio->samples[second] - audio->samples[first]) * fraction;
        const auto x = left + proportion * (right - left);
        const auto y = centreY - juce::jlimit(-1.0f, 1.0f, sample * displayGain) * halfHeight;
        if (pixel == 0) waveform.startNewSubPath(x, y);
        else waveform.lineTo(x, y);
    }
    g.setColour(ink);
    g.strokePath(waveform, juce::PathStrokeType(
        1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void paintPhaseContourSignature(juce::Graphics& g, juce::Rectangle<float> bounds,
                                const SignaturePaintState& state)
{
    std::array<float, 9> values {};
    std::copy_n(state.values.begin(), values.size(), values.begin());
    const auto geometry = computePhaseContourGeometry(values);
    const auto ink = simpleColour(SimpleColourRole::text, state.colourSource);
    const auto accent = simpleColour(SimpleColourRole::accent, state.colourSource);
    const auto centreY = bounds.getY() + bounds.getHeight() * geometry.baseline;
    const auto left = bounds.getX();
    const auto width = bounds.getWidth();
    const auto amplitude = bounds.getHeight() * geometry.amplitude;
    const auto feedback = juce::jlimit(0.0f, 1.0f, state.values[4]);
    const auto feedbackPhase = state.values[5] < 0.5f ? juce::MathConstants<float>::pi : 0.0f;
    const bool alternate = state.values[6] >= 0.5f;
    const auto topology = juce::jlimit(0.0f, 1.0f, state.values[7]);
    const auto activity = juce::jlimit(0.0f, 1.0f, state.values[8]);

    const auto makePath = [&](int contour, float extraOffset)
    {
        juce::Path path;
        const auto factor = 1.0f - 0.105f * static_cast<float>(contour);
        const auto fibreOffset = static_cast<float>(contour) * 2.4f * geometry.stagePresence;
        const auto cycles = 1.0f + 3.0f * feedback;
        for (std::size_t index = 0; index < geometry.profile.size(); ++index)
        {
            const auto& point = geometry.profile[index];
            const auto x = left + width * point.x;
            const auto t = (point.x - 0.05f) / 0.90f;
            const auto tension = std::sin((t - values[0]) * cycles * 30.0f + feedbackPhase)
                               * point.density * feedback * bounds.getHeight() * 0.038f
                               * geometry.stagePresence;
            const auto y = centreY - amplitude * factor * point.morph
                         + fibreOffset + tension + extraOffset;
            if (index == 0) path.startNewSubPath(x, y); else path.lineTo(x, y);
        }
        return path;
    };

    for (int contour = geometry.contourCount - 1; contour >= 1; --contour)
    {
        const auto alpha = (0.24f + 0.09f * static_cast<float>(contour))
                         * std::pow(geometry.stagePresence, 0.35f);
        g.setColour(accent.withAlpha(alpha));
        g.strokePath(makePath(contour, 0.0f), juce::PathStrokeType(
            1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const auto master = makePath(0, 0.0f);
    g.setColour(ink);
    g.strokePath(master, juce::PathStrokeType(
        2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (geometry.contourCount > 0 && topology > 0.05f)
    {
        g.setColour(accent.withAlpha((0.12f + 0.15f * activity) * topology));
        g.strokePath(makePath(0, 1.5f * geometry.stagePresence * topology),
                     juce::PathStrokeType(1.2f, juce::PathStrokeType::curved,
                                          juce::PathStrokeType::rounded));
    }

    if (alternate && geometry.contourCount > 0)
    {
        g.setColour(accent);
        for (int mark = 0; mark < 7; ++mark)
        {
            const auto t = juce::jlimit(0.03f, 0.97f,
                values[0] + static_cast<float>(mark - 3) * (0.022f + (1.0f - values[3]) * 0.018f));
            const auto profilePosition = juce::jlimit(0.0f, 1.0f, (t - 0.05f) / 0.90f);
            const auto index = static_cast<std::size_t>(juce::jlimit(
                0, static_cast<int>(geometry.profile.size()) - 1,
                static_cast<int>(std::lround(profilePosition
                    * static_cast<float>(geometry.profile.size() - 1)))));
            const auto& point = geometry.profile[index];
            const auto x = left + width * point.x;
            const auto y = centreY - amplitude * point.morph;
            const auto upper = (mark % 2) != 0 ? 3.0f : 0.0f;
            const auto lower = (mark % 2) != 0 ? 0.0f : 3.0f;
            g.drawLine(x, y - upper, x, y + lower, 1.2f);
        }
    }
}

void paintCarrierTopologySignature(juce::Graphics& g, juce::Rectangle<float> bounds,
                                   const SignaturePaintState& state)
{
    const auto frequency = (state.values[0] - 0.5f) * 2.0f;
    const auto magnitude = std::abs(frequency);
    const auto engine = state.values[1];
    const auto harmonicAmount = state.values[2];
    const auto harmonicCapacity = state.values[3];
    const auto feedback = state.values[4];
    const auto feedbackPositive = state.values[5] >= 0.5f;
    const auto feedbackSpacing = state.values[6];
    const auto bias = (state.values[7] - 0.5f) * 2.0f;
    const auto rectify = (state.values[8] - 0.5f) * 2.0f;
    const auto topology = state.values[9];
    const auto centreY = bounds.getCentreY();
    const auto ink = simpleColour(SimpleColourRole::text, state.colourSource);
    const auto accent = simpleColour(SimpleColourRole::accent, state.colourSource);

    const auto fsBlend = juce::jlimit(0.0f, 1.0f, (engine - 0.5f) * 2.0f);
    const auto rmPresence = 1.0f - juce::jlimit(0.0f, 1.0f, std::abs(engine - 0.5f) * 2.0f);
    g.setColour(ink.withAlpha(0.24f));
    g.drawLine(bounds.getX(), centreY, bounds.getRight(), centreY, 1.0f);

    const auto identityFade = juce::jlimit(0.0f, 1.0f, magnitude / 0.05f);
    if (identityFade < 0.999f)
    {
        g.setColour(ink.withAlpha(0.94f * (1.0f - identityFade)));
        g.drawLine(bounds.getX(), centreY, bounds.getRight(), centreY, 2.7f);
    }
    if (identityFade <= 0.001f) return;
    const auto density = juce::jlimit(0.0f, 1.0f, (magnitude - 0.05f) / 0.95f);
    const auto cycles = 1.0f + 6.0f * std::sqrt(density);
    const auto amplitude = bounds.getHeight() * (0.27f + 0.03f * topology) * identityFade;
    const auto biasAmount = std::abs(bias);
    const auto shapedBias = biasAmount * biasAmount * (3.0f - 2.0f * biasAmount);
    const auto drive = 1.0f + 2.55f * shapedBias;
    const auto driveDenominator = std::tanh(drive * (1.0f + 0.84f * shapedBias));
    const auto partialCount = juce::jlimit(1, 16,
        1 + juce::roundToInt(15.0f * harmonicCapacity));
    const auto direction = frequency < 0.0f ? -1.0f : 1.0f;

    const auto sampleCarrier = [&](float t, float phaseOffset)
    {
        const auto angle = juce::MathConstants<float>::twoPi
                         * (direction * cycles * t + phaseOffset + 0.08f);
        auto value = std::sin(angle);
        auto normalisation = 1.0f;
        for (int partial = 2; partial <= partialCount; ++partial)
        {
            const auto request = juce::jlimit(0.0f, 1.0f,
                harmonicAmount * 1.35f - static_cast<float>(partial - 2) / 12.0f);
            const auto partialGain = request / std::pow(static_cast<float>(partial),
                1.75f + 0.75f * (1.0f - harmonicAmount));
            value += partialGain * std::sin(angle * static_cast<float>(partial)
                + ((partial % 2) == 0 ? 0.18f : 0.0f));
            normalisation += partialGain;
        }
        const auto raw = value / normalisation;
        auto shaped = biasAmount <= 0.0001f ? raw
            : std::tanh((raw + 0.84f * bias) * drive)
                / juce::jmax(0.001f, driveDenominator);
        if (rmPresence > 0.0001f)
        {
            const auto rectifyTarget = std::copysign(std::abs(raw), rectify);
            const auto rmCarrier = raw + std::abs(rectify) * (rectifyTarget - raw) + bias;
            shaped += rmPresence * (rmCarrier - shaped);
        }
        return shaped;
    };

    const auto makeWave = [&](float phaseOffset, float verticalOffset, float gain,
                              int polarityRegion)
    {
        juce::Path path;
        constexpr int segments = 192;
        bool active = false;
        for (int index = 0; index <= segments; ++index)
        {
            const auto t = static_cast<float>(index) / static_cast<float>(segments);
            const auto shaped = sampleCarrier(t, phaseOffset);
            const auto keep = polarityRegion == 0
                           || (polarityRegion > 0 ? shaped >= 0.0f : shaped < 0.0f);
            const auto x = bounds.getX() + bounds.getWidth() * t;
            const auto y = centreY + verticalOffset - amplitude * gain * shaped;
            if (keep)
            {
                if (! active) path.startNewSubPath(x, y); else path.lineTo(x, y);
                active = true;
            }
            else
            {
                active = false;
            }
        }
        return path;
    };

    const auto aftertraceCount = feedback > 0.08f ? juce::jlimit(1, 3, 1 + juce::roundToInt(feedback * 2.0f)) : 0;
    for (int trace = aftertraceCount; trace >= 1; --trace)
    {
        const auto traceGain = std::pow(feedback, static_cast<float>(trace)) * 0.58f;
        const auto offset = (5.0f + feedbackSpacing * 8.0f) * static_cast<float>(trace)
                          * (feedbackPositive ? 1.0f : -1.0f);
        g.setColour(accent.withAlpha(0.12f + traceGain * 0.30f));
        g.strokePath(makeWave(0.035f * static_cast<float>(trace), offset, traceGain, 0),
                     juce::PathStrokeType(1.9f));
    }

    const auto primaryStroke = juce::PathStrokeType(2.7f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded);
    g.setColour(ink.withAlpha(0.94f));
    g.strokePath(makeWave(0.0f, 0.0f, 1.0f, 1), primaryStroke);

    if (rmPresence < 0.999f)
    {
        g.setColour(ink.withAlpha(0.94f * (1.0f - rmPresence)));
        g.strokePath(makeWave(0.0f, 0.0f, 1.0f, -1), primaryStroke);
    }
    if (rmPresence > 0.001f)
    {
        g.setColour(ink.withAlpha(0.24f + 0.24f * rmPresence));
        constexpr int segments = 192;
        float previousX = 0.0f;
        float previousY = 0.0f;
        float previousValue = 0.0f;
        for (int index = 0; index <= segments; ++index)
        {
            const auto t = static_cast<float>(index) / static_cast<float>(segments);
            const auto value = sampleCarrier(t, 0.0f);
            const auto x = bounds.getX() + bounds.getWidth() * t;
            const auto y = centreY - amplitude * value;
            const bool sameNegativeRegion = index > 0 && previousValue < 0.0f && value < 0.0f;
            const bool insideDash = std::fmod(x - bounds.getX(), 11.0f) < 6.0f;
            if (sameNegativeRegion && insideDash)
                g.drawLine(previousX, previousY, x, y, 1.9f);
            previousX = x;
            previousY = y;
            previousValue = value;
        }
    }

    if (fsBlend > 0.001f)
    {
        g.setColour(accent.withAlpha(0.30f + fsBlend * 0.62f));
        const auto quadrature = makeWave(direction * 0.25f, 0.0f,
                                         0.72f + fsBlend * 0.20f, 0);
        g.strokePath(quadrature, juce::PathStrokeType(1.9f));

        if (biasAmount > 0.001f)
        {
            g.setColour(accent.withAlpha(0.08f * fsBlend));
            g.strokePath(makeWave(-direction * 0.25f, 0.0f,
                                  0.52f, 0),
                         juce::PathStrokeType(1.5f));
        }
    }
}

void paintAfterimageSignature(juce::Graphics& g, juce::Rectangle<float> bounds,
                              const SignaturePaintState& state)
{
    const auto distance = state.values[0];
    const auto density = state.values[1];
    const auto asymmetry = state.values[2];
    const auto topology = state.values[3];
    const auto centreY = bounds.getCentreY();
    const auto accent = simpleColour(SimpleColourRole::accent, state.colourSource);
    const auto ink = simpleColour(SimpleColourRole::text, state.colourSource);
    const auto pulse = state.appearance.visualResponse ? state.responseEnvelope : 0.0f;
    const auto baseAlpha = 0.20f + pulse * 0.22f;
    const int lanes = topology < 0.12f ? 1 : 2;
    const auto laneGap = 8.0f + topology * 18.0f;
    const auto markerPosition = juce::jlimit(
        0.08f, 0.92f, 0.18f + distance * 0.64f + (asymmetry - 0.5f) * 0.20f);
    const auto markerX = bounds.getX() + bounds.getWidth() * markerPosition;

    if (state.appearance.style == VisualStyle::light)
    {
        const int cuts = 2 + static_cast<int>(std::lround(density * 4.0f));
        const auto spacing = 10.0f + distance * 30.0f;
        for (int lane = 0; lane < lanes; ++lane)
        {
            const auto y = centreY + (lane == 0 ? -laneGap * 0.5f : laneGap * 0.5f);
            g.setColour(ink.withAlpha(baseAlpha));
            const auto skew = (asymmetry - 0.5f) * 18.0f;
            g.drawLine(bounds.getX() + juce::jmax(0.0f, skew), y,
                       bounds.getRight() + juce::jmin(0.0f, skew), y,
                       1.0f + pulse * 0.5f);
            g.setColour(simpleColour(SimpleColourRole::background, state.colourSource));
            for (int cut = 0; cut < cuts; ++cut)
            {
                const auto offset = (static_cast<float>(cut) - (cuts - 1) * 0.5f) * spacing;
                g.fillRect(markerX + offset - 1.5f, y - 3.0f, 3.0f, 6.0f);
            }
        }
        g.setColour(accent.withAlpha(0.66f + pulse * 0.28f));
        g.fillRect(markerX - 1.0f, bounds.getY(), 2.0f, bounds.getHeight());
        return;
    }

    if (state.appearance.style == VisualStyle::light)
    {
        const int ticks = 2 + static_cast<int>(std::lround(density * 5.0f));
        for (int lane = 0; lane < lanes; ++lane)
        {
            const auto y = centreY + (lane == 0 ? -laneGap * 0.5f : laneGap * 0.5f);
            g.setColour(ink.withAlpha(baseAlpha + 0.10f));
            g.drawLine(bounds.getX(), y, bounds.getRight(), y, 1.0f + pulse * 0.4f);
            g.setColour(accent.withAlpha(0.50f + pulse * 0.30f));
            for (int tick = 0; tick < ticks; ++tick)
            {
                const auto progress = ticks == 1 ? 0.5f
                                                 : static_cast<float>(tick) / static_cast<float>(ticks - 1);
                const auto x = markerX + (progress - 0.5f) * (20.0f + distance * 76.0f);
                g.fillRect(x, y - 2.5f, 1.0f, 5.0f);
            }
        }
        return;
    }

    const int repeats = 2 + static_cast<int>(std::lround(density * 4.0f));
    const auto trail = 28.0f + distance * 96.0f;
    for (int lane = 0; lane < lanes; ++lane)
    {
        const auto y = centreY + (lane == 0 ? -laneGap * 0.5f : laneGap * 0.5f);
        for (int index = 0; index < repeats; ++index)
        {
            const auto progress = static_cast<float>(index + 1) / static_cast<float>(repeats + 1);
            const auto shift = (progress - 0.5f) * trail;
            const auto afterimageY = y + (static_cast<float>(index) - (repeats - 1) * 0.5f) * 2.2f;
            const auto halfGap = 5.0f + density * 5.0f;
            g.setColour(ink.withAlpha(0.05f + progress * baseAlpha));
            g.drawLine(bounds.getX() + 20.0f + shift, afterimageY,
                       markerX - halfGap + shift * 0.18f, afterimageY, 1.0f);
            g.drawLine(markerX + halfGap + shift * 0.18f, afterimageY,
                       bounds.getRight() - 20.0f + shift, afterimageY, 1.0f);
        }
    }
    g.setColour(accent.withAlpha(0.62f + pulse * 0.30f));
    g.fillRect(markerX - 1.0f, bounds.getY(), 2.0f, bounds.getHeight());
}

void paintDelayTimelineSignature(juce::Graphics& g, juce::Rectangle<float> bounds,
                                 const SignaturePaintState& state)
{
    struct TimelineEvent
    {
        float x = 0.0f;
        float gain = 0.0f;
        int generation = 1;
        bool main = false;
        int contributors = 1;
    };

    const auto eventSpacing = state.values[0];
    const auto recurrence = state.values[1];
    const auto satellites = state.values[2];
    const bool negativeFeedback = state.values[3] < 0.5f;
    const auto pulse = state.appearance.visualResponse ? state.responseEnvelope : 0.0f;
    const auto accent = simpleColour(SimpleColourRole::accent, state.colourSource);
    const auto ink = simpleColour(SimpleColourRole::text, state.colourSource);
    const auto background = simpleColour(SimpleColourRole::background, state.colourSource);
    const auto centreY = bounds.getCentreY();

    const auto smooth01 = [](float value)
    {
        value = juce::jlimit(0.0f, 1.0f, value);
        return value * value * (3.0f - 2.0f * value);
    };

    const auto nearIntro = smooth01(satellites / 0.33333334f);
    const auto convergence = smooth01((satellites - 0.33333334f) / 0.33333334f);
    const auto farIntro = smooth01((satellites - 0.6666667f) / 0.3333333f);
    const auto nearSpread = 0.06f + 0.19f * (1.0f - convergence);
    const auto nearGain = (0.50f * nearIntro) * (1.0f - 0.72f * convergence);
    constexpr float farSpread = 0.50f;
    const auto farGain = 0.28f * farIntro;

    constexpr float audibilityThreshold = 0.015848932f; // -36 dB
    constexpr int maximumGenerations = 28;
    int audibleGenerations = 1;
    float finalAudibleGain = 1.0f;
    while (audibleGenerations < maximumGenerations
           && finalAudibleGain * recurrence >= audibilityThreshold)
    {
        finalAudibleGain *= recurrence;
        ++audibleGenerations;
    }
    const auto spacing = 14.0f + std::pow(eventSpacing, 0.78f) * 62.0f;
    const auto origin = bounds.getX() + 4.0f;
    const auto viewportCapacity = juce::jlimit(
        1, maximumGenerations,
        static_cast<int>(std::floor((bounds.getWidth() - 18.0f) / spacing)));
    const auto generations = juce::jmin(audibleGenerations, viewportCapacity);
    std::vector<TimelineEvent> events;
    events.reserve(static_cast<std::size_t>(generations * 5));
    for (int generation = 1; generation <= generations; ++generation)
    {
        const auto gain = generation == 1 ? 1.0f
                                          : std::pow(recurrence, static_cast<float>(generation - 1));
        const auto centreX = origin + spacing * static_cast<float>(generation);
        events.push_back({ centreX, gain, generation, true });
        if (nearGain > 0.008f)
        {
            events.push_back({ centreX - spacing * nearSpread, gain * nearGain, generation, false });
            events.push_back({ centreX + spacing * nearSpread, gain * nearGain, generation, false });
        }
        if (farGain > 0.008f)
        {
            events.push_back({ centreX - spacing * farSpread, gain * farGain, generation, false });
            events.push_back({ centreX + spacing * farSpread, gain * farGain, generation, false });
        }
    }

    std::sort(events.begin(), events.end(),
              [](const auto& left, const auto& right) { return left.x < right.x; });
    std::vector<TimelineEvent> merged;
    merged.reserve(events.size());
    for (const auto& event : events)
    {
        if (!merged.empty() && std::abs(merged.back().x - event.x) < 2.0f)
        {
            auto& target = merged.back();
            if (event.main && !target.main)
                target.x = event.x;
            target.gain = juce::jmin(1.35f, target.gain + event.gain * 0.72f);
            target.main = target.main || event.main;
            target.generation = juce::jmin(target.generation, event.generation);
            target.contributors += event.contributors;
        }
        else
        {
            merged.push_back(event);
        }
    }

    const auto baselineAlpha = 0.23f + pulse * 0.12f;
    g.setColour(ink.withAlpha(baselineAlpha));
    if (state.appearance.style == VisualStyle::dark)
    {
        constexpr float segment = 19.0f;
        for (float x = bounds.getX(); x < bounds.getRight(); x += segment + 5.0f)
            g.drawLine(x, centreY, juce::jmin(x + segment, bounds.getRight()), centreY, 1.0f);
    }
    else
    {
        g.drawLine(bounds.getX(), centreY, bounds.getRight(), centreY,
                   state.appearance.style == VisualStyle::light ? 1.5f : 1.0f);
    }

    for (const auto& event : merged)
    {
        if (event.x < bounds.getX() + 1.0f || event.x > bounds.getRight() - 13.0f)
            continue;

        const auto energy = juce::jlimit(0.08f, 1.0f, event.gain);
        const auto height = (event.main ? 14.0f : 8.0f)
                            + energy * (event.main ? 24.0f : 20.0f);
        const auto alpha = juce::jlimit(0.0f, 1.0f, 0.20f + energy * 0.72f + pulse * 0.08f);
        const auto mergedPresence = static_cast<float>(juce::jmin(2, event.contributors - 1));
        const auto width = event.main ? 2.0f + mergedPresence : 1.0f;
        const auto inverted = negativeFeedback && event.generation % 2 == 0;
        const juce::Rectangle<float> mark(event.x - width * 0.5f, centreY - height * 0.5f,
                                          width, height);
        g.setColour(accent.withAlpha(alpha));

        if (inverted)
        {
            g.drawRect(mark.expanded(0.5f, 0.0f), 1.0f);
        }
        else if (state.appearance.style == VisualStyle::dark)
        {
            const auto gap = 3.0f;
            g.fillRect(mark.withBottom(centreY - gap * 0.5f));
            g.fillRect(mark.withTop(centreY + gap * 0.5f));
        }
        else if (state.appearance.style == VisualStyle::light)
        {
            g.setColour(background);
            g.fillRect(event.x - 1.5f, centreY - 2.5f, 3.0f, 5.0f);
            g.setColour(accent.withAlpha(alpha));
            g.fillRect(mark);
            g.fillRect(event.x - (event.main ? 3.0f : 2.0f), centreY - 0.5f,
                       event.main ? 6.0f : 4.0f, 1.0f);
        }
        else
        {
            g.fillRect(mark);
        }
    }

}

void paintGrainRibbonSignature(juce::Graphics& g, juce::Rectangle<float> bounds,
                               const SignaturePaintState& state)
{
    std::array<float, 9> values {};
    std::copy_n(state.values.begin(), values.size(), values.begin());
    const auto geometry = computeGrainRibbonGeometry(values);
    const auto ink = simpleColour(SimpleColourRole::text, state.colourSource);
    const auto accent = simpleColour(SimpleColourRole::accent, state.colourSource);
    const auto pulse = state.appearance.visualResponse && !geometry.readHeads.empty()
                           ? state.responseEnvelope : 0.0f;
    const auto baselineY = bounds.getY() + bounds.getHeight() * geometry.baseline;
    g.setColour(ink.withAlpha(0.22f + pulse * 0.10f));
    g.drawLine(bounds.getX(), baselineY, bounds.getRight(), baselineY,
               state.appearance.style == VisualStyle::light ? 1.4f : 1.0f);
    if (geometry.readHeads.empty()) return;

    const auto xFor = [&](float normalized) { return bounds.getX() + bounds.getWidth() * normalized; };
    const auto startX = xFor(geometry.start);
    const auto endX = xFor(geometry.end);
    const auto width = endX - startX;
    const auto amplitude = juce::jmin(18.0f, bounds.getHeight() * 0.27f);
    const auto taper = 0.08f + geometry.taper * 0.30f;
    const auto envelopeAt = [&](float phase)
    {
        if (phase < taper)
            return 0.5f - 0.5f * std::cos(juce::MathConstants<float>::pi * phase / taper);
        if (phase > 1.0f - taper)
            return 0.5f - 0.5f * std::cos(juce::MathConstants<float>::pi * (1.0f - phase) / taper);
        return 1.0f;
    };

    const auto sourceStartX = xFor(geometry.sourceStart);
    const auto sourceEndX = xFor(geometry.sourceEnd);
    g.setColour(accent.withAlpha(0.88f + pulse * 0.10f));
    g.drawLine(sourceStartX, baselineY, sourceEndX, baselineY, 2.6f);
    g.drawLine(sourceStartX, baselineY - 10.0f, sourceStartX, baselineY + 10.0f, 2.2f);
    g.drawLine(sourceEndX, baselineY - 10.0f, sourceEndX, baselineY + 10.0f, 2.2f);
    g.fillEllipse(sourceStartX - 2.8f, baselineY - 2.8f, 5.6f, 5.6f);
    g.fillEllipse(sourceEndX - 2.8f, baselineY - 2.8f, 5.6f, 5.6f);

    juce::Path envelope;
    constexpr int segments = 48;
    for (int segment = 0; segment <= segments; ++segment)
    {
        const auto phase = static_cast<float>(segment) / static_cast<float>(segments);
        const auto x = startX + width * phase;
        const auto y = baselineY - amplitude * envelopeAt(phase);
        if (segment == 0) envelope.startNewSubPath(x, y); else envelope.lineTo(x, y);
    }
    for (int segment = segments; segment >= 0; --segment)
    {
        const auto phase = static_cast<float>(segment) / static_cast<float>(segments);
        envelope.lineTo(startX + width * phase, baselineY + amplitude * envelopeAt(phase));
    }
    envelope.closeSubPath();
    g.setColour(ink.withAlpha(0.78f + pulse * 0.14f));
    g.strokePath(envelope, juce::PathStrokeType(1.7f));

    if (geometry.direction == GrainDirection::backAndForth)
    {
        juce::Path folded;
        folded.startNewSubPath(startX + width * 0.18f, baselineY);
        folded.lineTo(startX + width * 0.42f, baselineY - 7.0f);
        folded.lineTo(startX + width * 0.58f, baselineY + 7.0f);
        folded.lineTo(startX + width * 0.82f, baselineY);
        g.setColour(ink.withAlpha(0.42f));
        g.strokePath(folded, juce::PathStrokeType(1.2f));
    }

    const auto headHalfHeight = juce::jmin(28.0f, bounds.getHeight() * 0.40f);
    const auto halfTilt = geometry.pitchTilt * 10.0f;
    for (int index = static_cast<int>(geometry.readHeads.size()) - 1; index >= 0; --index)
    {
        const auto& head = geometry.readHeads[static_cast<std::size_t>(index)];
        const auto primary = index == 0;
        const auto cursorX = xFor(head.cursor);
        g.setColour((primary ? accent : ink).withAlpha(
            juce::jlimit(0.20f, 1.0f, head.opacity + (primary ? pulse * 0.12f : 0.0f))));
        g.drawLine(cursorX - halfTilt, baselineY - headHalfHeight,
                   cursorX + halfTilt, baselineY + headHalfHeight,
                   primary ? 3.2f : 2.0f);
    }
}
}
}
