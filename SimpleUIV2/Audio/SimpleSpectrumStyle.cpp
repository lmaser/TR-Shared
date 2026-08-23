#include "SimpleSpectrumStyle.h"

#include <cmath>

namespace TR::SimpleUIV2
{
namespace
{
struct Oklab { float l, a, b; };
struct PaletteStop { float position; juce::Colour colour; };
using Stops = std::array<PaletteStop, 6>;

const Stops warmStops {{
    { 0.00f, juce::Colour::fromRGB(5, 4, 11) },
    { 0.18f, juce::Colour::fromRGB(35, 12, 65) },
    { 0.42f, juce::Colour::fromRGB(112, 22, 129) },
    { 0.64f, juce::Colour::fromRGB(211, 34, 92) },
    { 0.82f, juce::Colour::fromRGB(247, 112, 30) },
    { 1.00f, juce::Colour::fromRGB(255, 228, 75) }
}};
const Stops auroraStops {{
    { 0.00f, juce::Colour::fromRGB(3, 9, 16) },
    { 0.18f, juce::Colour::fromRGB(13, 37, 70) },
    { 0.42f, juce::Colour::fromRGB(22, 104, 126) },
    { 0.64f, juce::Colour::fromRGB(40, 174, 139) },
    { 0.82f, juce::Colour::fromRGB(131, 220, 103) },
    { 1.00f, juce::Colour::fromRGB(225, 250, 118) }
}};
const Stops iceStops {{
    { 0.00f, juce::Colour::fromRGB(4, 7, 16) },
    { 0.18f, juce::Colour::fromRGB(13, 29, 66) },
    { 0.42f, juce::Colour::fromRGB(28, 82, 151) },
    { 0.64f, juce::Colour::fromRGB(43, 157, 211) },
    { 0.82f, juce::Colour::fromRGB(112, 221, 234) },
    { 1.00f, juce::Colour::fromRGB(224, 252, 250) }
}};
const Stops monoStops {{
    { 0.00f, juce::Colour::fromRGB(7, 9, 8) },
    { 0.18f, juce::Colour::fromRGB(25, 30, 27) },
    { 0.42f, juce::Colour::fromRGB(58, 68, 62) },
    { 0.64f, juce::Colour::fromRGB(105, 120, 111) },
    { 0.82f, juce::Colour::fromRGB(167, 181, 172) },
    { 1.00f, juce::Colour::fromRGB(239, 244, 240) }
}};

float srgbToLinear(float value) noexcept
{
    return value <= 0.04045f ? value / 12.92f
                             : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

float linearToSrgb(float value) noexcept
{
    value = juce::jlimit(0.0f, 1.0f, value);
    return value <= 0.0031308f ? value * 12.92f
                              : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
}

Oklab toOklab(juce::Colour colour) noexcept
{
    const auto r = srgbToLinear(colour.getFloatRed());
    const auto g = srgbToLinear(colour.getFloatGreen());
    const auto b = srgbToLinear(colour.getFloatBlue());
    const auto l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const auto m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const auto s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    return { 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s,
             1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
             0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s };
}

juce::Colour fromOklab(Oklab colour) noexcept
{
    const auto l0 = colour.l + 0.3963377774f * colour.a + 0.2158037573f * colour.b;
    const auto m0 = colour.l - 0.1055613458f * colour.a - 0.0638541728f * colour.b;
    const auto s0 = colour.l - 0.0894841775f * colour.a - 1.2914855480f * colour.b;
    const auto l = l0 * l0 * l0;
    const auto m = m0 * m0 * m0;
    const auto s = s0 * s0 * s0;
    const auto r = linearToSrgb(4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s);
    const auto g = linearToSrgb(-1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s);
    const auto b = linearToSrgb(-0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s);
    return juce::Colour::fromFloatRGBA(r, g, b, 1.0f);
}

juce::Colour interpolate(juce::Colour first, juce::Colour second, float amount) noexcept
{
    const auto a = toOklab(first);
    const auto b = toOklab(second);
    return fromOklab({ juce::jmap(amount, a.l, b.l),
                       juce::jmap(amount, a.a, b.a),
                       juce::jmap(amount, a.b, b.b) });
}

const Stops& stopsFor(SpectrumPalette palette) noexcept
{
    switch (palette)
    {
        case SpectrumPalette::aurora: return auroraStops;
        case SpectrumPalette::ice: return iceStops;
        case SpectrumPalette::mono: return monoStops;
        case SpectrumPalette::trWarm:
        case SpectrumPalette::count: break;
    }
    return warmStops;
}
}

juce::Colour spectrumPaletteColour(SpectrumPalette palette, float normalisedLevel) noexcept
{
    const auto& stops = stopsFor(palette);
    const auto level = juce::jlimit(0.0f, 1.0f, normalisedLevel);
    for (std::size_t index = 1; index < stops.size(); ++index)
    {
        if (level <= stops[index].position)
        {
            const auto span = stops[index].position - stops[index - 1].position;
            const auto amount = span > 0.0f ? (level - stops[index - 1].position) / span : 0.0f;
            return interpolate(stops[index - 1].colour, stops[index].colour, amount);
        }
    }
    return stops.back().colour;
}

juce::String spectrumPaletteName(SpectrumPalette palette)
{
    switch (palette)
    {
        case SpectrumPalette::aurora: return "AURORA";
        case SpectrumPalette::ice: return "ICE";
        case SpectrumPalette::mono: return "MONO";
        case SpectrumPalette::trWarm: return "TR WARM";
        case SpectrumPalette::count: break;
    }
    return "TR WARM";
}

juce::String spectrumViewModeName(SpectrumViewMode mode)
{
    switch (mode)
    {
        case SpectrumViewMode::line: return "LINE";
        case SpectrumViewMode::heat: return "HEAT";
        case SpectrumViewMode::both: return "BOTH";
    }
    return "BOTH";
}
}
