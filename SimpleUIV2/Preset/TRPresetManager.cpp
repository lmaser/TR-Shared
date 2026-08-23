#include "TRPresetManager.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace TR::SimpleUIV2
{
namespace
{
constexpr int schemaVersion = 1;
constexpr const char* extension = ".trpreset";

bool mapEqual(const std::unordered_map<std::string, double>& left,
              const std::unordered_map<std::string, double>& right)
{
    if (left.size() != right.size()) return false;
    for (const auto& [id, value] : left)
    {
        const auto found = right.find(id);
        if (found == right.end()) return false;
        const auto tolerance = juce::jmax(1.0e-6, std::abs(value) * 1.0e-5);
        if (std::abs(value - found->second) > tolerance) return false;
    }
    return true;
}

bool mapEqual(const std::unordered_map<std::string, std::string>& left,
              const std::unordered_map<std::string, std::string>& right)
{
    return left == right;
}

bool valueEqual(double left, double right)
{
    const auto tolerance = juce::jmax(1.0e-6, std::abs(left) * 1.0e-5);
    return std::abs(left - right) <= tolerance;
}
}

TRPresetManager::TRPresetManager(const SimplePluginDefinition& source, SimpleJuceBackend& adapter,
                                 juce::File testRoot)
    : TRPresetManager(source.product, source.preset, adapter, std::move(testRoot))
{
}

TRPresetManager::TRPresetManager(ProductSpec sourceProduct, PresetSpec sourcePreset,
                                 SimpleJuceBackend& adapter, juce::File testRoot)
    : product(std::move(sourceProduct)), preset(std::move(sourcePreset)), backend(adapter)
{
    auto productFolder = juce::File::createLegalFileName(juce::String(product.productId));
    const auto root = testRoot == juce::File()
                          ? juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                .getChildFile("TR").getChildFile("Presets")
                          : testRoot;
    folder = root.getChildFile(productFolder);
    folder.createDirectory();
    selectedPayload = defaultPayload();
    refresh();
}

const std::vector<TRPresetEntry>& TRPresetManager::presets() const noexcept { return entries; }
juce::String TRPresetManager::currentName() const { return selectedName; }
bool TRPresetManager::isModified() const { return !equal(currentPayload(), selectedPayload); }
bool TRPresetManager::isModified(const ParameterSnapshot& parameters,
                                 const MusicalState& musicalState) const
{
    for (const auto& id : preset.parameterWhitelist)
    {
        const auto current = parameters.find(id);
        const auto selected = selectedPayload.parameters.find(id);
        if (current == parameters.end() || selected == selectedPayload.parameters.end()
            || !valueEqual(current->second, selected->second))
            return true;
    }
    for (const auto& id : preset.musicalStateWhitelist)
    {
        const auto current = musicalState.values.find(id);
        const auto selected = selectedPayload.musicalState.find(id);
        if (current != musicalState.values.end() || selected != selectedPayload.musicalState.end())
        {
            if (current == musicalState.values.end() || selected == selectedPayload.musicalState.end()
                || !valueEqual(current->second, selected->second))
                return true;
            continue;
        }
        const auto currentText = musicalState.textValues.find(id);
        const auto selectedText = selectedPayload.musicalTextState.find(id);
        if (currentText == musicalState.textValues.end()
            || selectedText == selectedPayload.musicalTextState.end()
            || currentText->second != selectedText->second)
            return true;
    }
    return false;
}
juce::File TRPresetManager::libraryFolder() const { return folder; }
bool TRPresetManager::currentIsUserPreset() const { return !selectedName.equalsIgnoreCase("Default"); }

bool TRPresetManager::canNavigate(int direction) const
{
    if (entries.size() < 2) return false;
    const auto current = std::find_if(entries.begin(), entries.end(),
                                      [&](const auto& item) { return item.name == selectedName; });
    if (current == entries.end()) return direction > 0;
    const auto index = std::distance(entries.begin(), current);
    return direction < 0 ? index > 0 : index + 1 < static_cast<std::ptrdiff_t>(entries.size());
}

void TRPresetManager::refresh()
{
    entries.clear();
    entries.push_back({ "Default", true, {} });
    std::vector<TRPresetEntry> user;
    for (const auto& item : juce::RangedDirectoryIterator(
             folder, false, "*" + juce::String(extension), juce::File::findFiles))
    {
        PresetPayload payload;
        juce::String name;
        const auto file = item.getFile();
        if (read(file, payload, name).wasOk())
            user.push_back({ name, false, file });
    }
    std::sort(user.begin(), user.end(), [](const auto& left, const auto& right)
    {
        return left.name.compareNatural(right.name) < 0;
    });
    entries.insert(entries.end(), user.begin(), user.end());
}

juce::Result TRPresetManager::load(const juce::String& name)
{
    if (name.equalsIgnoreCase("Default"))
    {
        auto payload = defaultPayload();
        if (auto result = apply(payload); result.failed()) return result;
        selectedName = "Default";
        selectedPayload = std::move(payload);
        return juce::Result::ok();
    }

    const auto entry = std::find_if(entries.begin(), entries.end(),
                                    [&](const auto& item) { return item.name == name && !item.factory; });
    if (entry == entries.end()) return juce::Result::fail("Preset not found.");
    PresetPayload payload;
    juce::String parsedName;
    if (auto result = read(entry->file, payload, parsedName); result.failed()) return result;
    if (auto result = apply(payload); result.failed()) return result;
    selectedName = parsedName;
    selectedPayload = std::move(payload);
    return juce::Result::ok();
}

juce::Result TRPresetManager::navigate(int direction)
{
    if (!canNavigate(direction)) return juce::Result::fail("No preset in that direction.");
    const auto current = std::find_if(entries.begin(), entries.end(),
                                      [&](const auto& item) { return item.name == selectedName; });
    auto index = current == entries.end() ? 0 : static_cast<int>(std::distance(entries.begin(), current));
    index += direction < 0 ? -1 : 1;
    return load(entries[static_cast<std::size_t>(index)].name);
}

juce::Result TRPresetManager::saveAs(const juce::String& requestedName, bool replaceExisting)
{
    const auto name = legalName(requestedName);
    if (name.isEmpty()) return juce::Result::fail("Enter a valid preset name.");
    if (name.equalsIgnoreCase("Default")) return juce::Result::fail("Default is immutable.");
    const auto target = fileForName(name);
    if (target.existsAsFile() && !replaceExisting)
        return juce::Result::fail("A preset with that name already exists.");
    const auto payload = currentPayload();
    if (auto result = write(target, name, payload); result.failed()) return result;
    selectedName = name;
    selectedPayload = payload;
    refresh();
    return juce::Result::ok();
}

juce::Result TRPresetManager::renameCurrent(const juce::String& requestedName)
{
    if (!currentIsUserPreset()) return juce::Result::fail("Default cannot be renamed.");
    const auto name = legalName(requestedName);
    if (name.isEmpty() || name.equalsIgnoreCase("Default"))
        return juce::Result::fail("Enter a valid user preset name.");
    const auto oldEntry = std::find_if(entries.begin(), entries.end(),
                                       [&](const auto& item) { return item.name == selectedName; });
    if (oldEntry == entries.end()) return juce::Result::fail("Current preset file is missing.");
    const auto target = fileForName(name);
    if (target.existsAsFile()) return juce::Result::fail("A preset with that name already exists.");
    if (auto result = write(target, name, selectedPayload); result.failed()) return result;
    if (!oldEntry->file.deleteFile())
    {
        target.deleteFile();
        return juce::Result::fail("The original preset could not be removed.");
    }
    selectedName = name;
    refresh();
    return juce::Result::ok();
}

juce::Result TRPresetManager::deleteCurrent()
{
    if (!currentIsUserPreset()) return juce::Result::fail("Default cannot be deleted.");
    const auto entry = std::find_if(entries.begin(), entries.end(),
                                    [&](const auto& item) { return item.name == selectedName; });
    if (entry == entries.end() || !entry->file.deleteFile())
        return juce::Result::fail("Preset could not be deleted.");
    refresh();
    return load("Default");
}

juce::Result TRPresetManager::importPreset(const juce::File& source, bool replaceExisting)
{
    PresetPayload payload;
    juce::String name;
    if (auto result = read(source, payload, name); result.failed()) return result;
    name = legalName(name);
    if (name.isEmpty() || name.equalsIgnoreCase("Default"))
        return juce::Result::fail("Imported preset has an invalid name.");
    const auto target = fileForName(name);
    if (target.existsAsFile() && !replaceExisting)
        return juce::Result::fail("A preset with that name already exists.");
    if (auto result = write(target, name, payload); result.failed()) return result;
    refresh();
    return load(name);
}

juce::Result TRPresetManager::exportCurrent(const juce::File& target) const
{
    auto output = target;
    if (!output.hasFileExtension(extension)) output = output.withFileExtension(extension);
    return write(output, selectedName, selectedPayload);
}

PresetPayload TRPresetManager::currentPayload() const
{
    return makePresetPayload(preset, backend.parameterSnapshot(), backend.readMusicalState());
}

PresetPayload TRPresetManager::defaultPayload() const
{
    ParameterSnapshot parameters;
    for (const auto& id : preset.parameterWhitelist)
        if (auto* parameter = backend.parameters().getParameter(juce::String(id)))
            parameters.emplace(id, static_cast<double>(parameter->convertFrom0to1(parameter->getDefaultValue())));
    return makePresetPayload(preset, parameters, backend.defaultMusicalState());
}

juce::Result TRPresetManager::apply(const PresetPayload& payload)
{
    MusicalState musical;
    musical.values = payload.musicalState;
    musical.textValues = payload.musicalTextState;
    if (!backend.validateMusicalState(musical))
        return juce::Result::fail("Preset musical state is invalid.");
    for (const auto& id : preset.parameterWhitelist)
    {
        const auto value = payload.parameters.find(id);
        auto* parameter = backend.parameters().getParameter(juce::String(id));
        if (value == payload.parameters.end() || parameter == nullptr)
            return juce::Result::fail("Preset parameter contract is incomplete.");
    }

    for (const auto& [id, plainValue] : payload.parameters)
    {
        auto* parameter = backend.parameters().getParameter(juce::String(id));
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(plainValue)));
        parameter->endChangeGesture();
    }
    backend.writeMusicalState(musical);
    return juce::Result::ok();
}

juce::Result TRPresetManager::read(const juce::File& file, PresetPayload& payload, juce::String& name) const
{
    auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("TRPreset"))
        return juce::Result::fail("The file is not a TR preset.");
    if (xml->getIntAttribute("schemaVersion", 0) != schemaVersion)
        return juce::Result::fail("Unsupported preset schema.");
    if (xml->getStringAttribute("productId") != juce::String(product.productId))
        return juce::Result::fail("Preset belongs to a different product.");
    name = xml->getStringAttribute("name").trim();

    const auto* parameters = xml->getChildByName("Parameters");
    const auto* musical = xml->getChildByName("MusicalState");
    if (parameters == nullptr || musical == nullptr)
        return juce::Result::fail("Preset payload is incomplete.");

    std::set<std::string> allowedParameters(preset.parameterWhitelist.begin(),
                                            preset.parameterWhitelist.end());
    std::set<std::string> allowedState(preset.musicalStateWhitelist.begin(),
                                       preset.musicalStateWhitelist.end());
    for (auto* child = parameters->getFirstChildElement(); child != nullptr; child = child->getNextElement())
    {
        if (!child->hasTagName("PARAM"))
            return juce::Result::fail("Preset parameters contain an invalid element.");
        const auto id = child->getStringAttribute("id").toStdString();
        const auto value = child->getDoubleAttribute("value");
        if (allowedParameters.erase(id) != 1 || !std::isfinite(value))
            return juce::Result::fail("Preset contains an unknown, duplicate or invalid parameter.");
        auto* parameter = backend.parameters().getParameter(juce::String(id));
        if (parameter == nullptr)
            return juce::Result::fail("Preset references a missing parameter.");
        const auto normalized = parameter->convertTo0to1(static_cast<float>(value));
        const auto restored = parameter->convertFrom0to1(normalized);
        const auto tolerance = juce::jmax(1.0e-5, std::abs(value) * 1.0e-4);
        if (std::abs(static_cast<double>(restored) - value) > tolerance)
            return juce::Result::fail("Preset parameter is outside its valid range.");
        payload.parameters.emplace(id, value);
    }
    for (const auto& migration : preset.missingParameterDefaults)
    {
        if (allowedParameters.erase(migration.parameterId) == 0)
            continue;
        auto* parameter = backend.parameters().getParameter(juce::String(migration.parameterId));
        if (parameter == nullptr || ! std::isfinite(migration.value))
            return juce::Result::fail("Preset migration references an invalid parameter.");
        const auto normalized = parameter->convertTo0to1(static_cast<float>(migration.value));
        const auto restored = parameter->convertFrom0to1(normalized);
        const auto tolerance = juce::jmax(1.0e-5, std::abs(migration.value) * 1.0e-4);
        if (std::abs(static_cast<double>(restored) - migration.value) > tolerance)
            return juce::Result::fail("Preset migration default is outside its valid range.");
        payload.parameters.emplace(migration.parameterId, migration.value);
    }
    for (auto* child = musical->getFirstChildElement(); child != nullptr; child = child->getNextElement())
    {
        if (!child->hasTagName("STATE") && !child->hasTagName("TEXT_STATE"))
            return juce::Result::fail("Preset musical state contains an invalid element.");
        const auto id = child->getStringAttribute("id").toStdString();
        if (allowedState.erase(id) != 1)
            return juce::Result::fail("Preset contains unknown, duplicate or invalid musical state.");
        if (child->hasTagName("STATE"))
        {
            const auto value = child->getDoubleAttribute("value");
            if (!std::isfinite(value))
                return juce::Result::fail("Preset contains invalid numeric musical state.");
            payload.musicalState.emplace(id, value);
        }
        else
        {
            payload.musicalTextState.emplace(id, child->getStringAttribute("value").toStdString());
        }
    }
    for (const auto& migration : preset.missingMusicalStateDefaults)
    {
        if (allowedState.erase(migration.parameterId) == 0)
            continue;
        if (!std::isfinite(migration.value))
            return juce::Result::fail("Preset musical-state migration has an invalid default.");
        payload.musicalState.emplace(migration.parameterId, migration.value);
    }
    if (!allowedParameters.empty() || !allowedState.empty())
        return juce::Result::fail("Preset does not contain the complete musical payload.");
    MusicalState state;
    state.values = payload.musicalState;
    state.textValues = payload.musicalTextState;
    if (!backend.validateMusicalState(state))
        return juce::Result::fail("Preset musical state is outside its valid range.");
    return juce::Result::ok();
}

juce::Result TRPresetManager::write(const juce::File& target, const juce::String& name,
                                    const PresetPayload& payload) const
{
    target.getParentDirectory().createDirectory();
    juce::XmlElement xml("TRPreset");
    xml.setAttribute("schemaVersion", schemaVersion);
    xml.setAttribute("productId", juce::String(product.productId));
    xml.setAttribute("productVersion", juce::String(product.version));
    xml.setAttribute("name", name);
    xml.setAttribute("createdUtc", juce::Time::getCurrentTime().toISO8601(true));
    auto* parameters = xml.createNewChildElement("Parameters");
    for (const auto& id : preset.parameterWhitelist)
    {
        const auto value = payload.parameters.find(id);
        if (value == payload.parameters.end()) return juce::Result::fail("Cannot write incomplete preset.");
        auto* child = parameters->createNewChildElement("PARAM");
        child->setAttribute("id", juce::String(id));
        child->setAttribute("value", value->second);
    }
    auto* musical = xml.createNewChildElement("MusicalState");
    for (const auto& id : preset.musicalStateWhitelist)
    {
        const auto value = payload.musicalState.find(id);
        if (value != payload.musicalState.end())
        {
            auto* child = musical->createNewChildElement("STATE");
            child->setAttribute("id", juce::String(id));
            child->setAttribute("value", value->second);
            continue;
        }
        const auto text = payload.musicalTextState.find(id);
        if (text == payload.musicalTextState.end())
            return juce::Result::fail("Cannot write incomplete musical state.");
        auto* child = musical->createNewChildElement("TEXT_STATE");
        child->setAttribute("id", juce::String(id));
        child->setAttribute("value", juce::String(text->second));
    }

    juce::TemporaryFile temporary(target);
    if (!xml.writeTo(temporary.getFile()) || !temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Preset could not be written atomically.");
    return juce::Result::ok();
}

juce::File TRPresetManager::fileForName(const juce::String& name) const
{
    return folder.getChildFile(legalName(name) + extension);
}

juce::String TRPresetManager::legalName(const juce::String& source)
{
    auto name = source.trim().substring(0, 64);
    if (name.isEmpty()) return {};
    const auto legal = juce::File::createLegalFileName(name).trim();
    return legal == "." || legal == ".." ? juce::String() : legal;
}

bool TRPresetManager::equal(const PresetPayload& left, const PresetPayload& right)
{
    return mapEqual(left.parameters, right.parameters)
           && mapEqual(left.musicalState, right.musicalState)
           && mapEqual(left.musicalTextState, right.musicalTextState);
}
}
