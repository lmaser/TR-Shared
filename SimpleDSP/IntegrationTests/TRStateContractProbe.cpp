#include <JuceHeader.h>

#include <iostream>
#include <memory>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 256;

juce::String parameterId (juce::AudioProcessorParameter* parameter)
{
    if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (parameter))
        return hosted->getParameterID();
    if (auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
        return identified->paramID;
    return {};
}

juce::AudioProcessorParameter* findParameterByName (juce::AudioProcessor& processor,
                                                     const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
        if (parameter != nullptr && parameter->getName (256).equalsIgnoreCase (name))
            return parameter;
    return nullptr;
}

juce::ValueTree findParameterNode (const juce::ValueTree& state, const juce::String& id)
{
    for (int index = 0; index < state.getNumChildren(); ++index)
    {
        const auto child = state.getChild (index);
        if (child.getProperty ("id").toString() == id)
            return child;
    }
    return {};
}

std::unique_ptr<juce::AudioPluginInstance> loadPlugin (
    juce::AudioPluginFormatManager& manager, const juce::String& path,
    juce::PluginDescription& description)
{
    juce::VST3PluginFormat scanner;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    scanner.findAllTypesForFile (descriptions, path);
    if (descriptions.isEmpty())
    {
        std::cerr << "NO_PLUGIN_DESCRIPTION path=" << path << '\n';
        return {};
    }

    description = *descriptions[0];
    juce::String error;
    auto plugin = manager.createPluginInstance (description, kSampleRate, kBlockSize, error);
    if (plugin == nullptr)
        std::cerr << "LOAD_ERROR path=" << path << " error=" << error << '\n';
    return plugin;
}

juce::var createParameterManifest (juce::AudioProcessor& processor,
                                   const juce::PluginDescription& description)
{
    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty ("plugin", description.name);
    root->setProperty ("manufacturer", description.manufacturerName);
    root->setProperty ("version", description.version);
    root->setProperty ("format", description.pluginFormatName);
    root->setProperty ("uid", description.uniqueId);
    root->setProperty ("parameter_count", processor.getParameters().size());

    juce::Array<juce::var> parameters;
    int index = 0;
    for (auto* parameter : processor.getParameters())
    {
        auto item = std::make_unique<juce::DynamicObject>();
        item->setProperty ("index", index++);
        item->setProperty ("id", parameterId (parameter));
        item->setProperty ("name", parameter != nullptr ? parameter->getName (256) : juce::String());
        item->setProperty ("label", parameter != nullptr ? parameter->getLabel() : juce::String());
        if (parameter != nullptr)
        {
            item->setProperty ("default_normalized", parameter->getDefaultValue());
            item->setProperty ("steps", parameter->getNumSteps());
            item->setProperty ("discrete", parameter->isDiscrete());
            item->setProperty ("boolean", parameter->isBoolean());
            item->setProperty ("automatable", parameter->isAutomatable());
            item->setProperty ("meta", parameter->isMetaParameter());
            item->setProperty ("category", static_cast<int> (parameter->getCategory()));
            item->setProperty ("text_at_0", parameter->getText (0.0f, 128));
            item->setProperty ("text_at_default", parameter->getText (parameter->getDefaultValue(), 128));
            item->setProperty ("text_at_half", parameter->getText (0.5f, 128));
            item->setProperty ("text_at_1", parameter->getText (1.0f, 128));
        }
        parameters.add (juce::var (item.release()));
    }
    root->setProperty ("parameters", juce::var (parameters));
    return juce::var (root.release());
}

bool writeMemoryBlock (const juce::File& file, const juce::MemoryBlock& data)
{
    file.getParentDirectory().createDirectory();
    return file.replaceWithData (data.getData(), data.getSize());
}

std::unique_ptr<juce::XmlElement> stateXml (const juce::MemoryBlock& state)
{
    return juce::AudioProcessor::getXmlFromBinary (state.getData(),
                                                    static_cast<int> (state.getSize()));
}

juce::MemoryBlock componentState (const juce::MemoryBlock& wrappedState)
{
    juce::MemoryBlock component;
    if (auto wrapper = stateXml (wrappedState))
        if (auto* element = wrapper->getChildByName ("IComponent"))
            component.fromBase64Encoding (element->getAllSubText());
    return component;
}

juce::MemoryBlock replaceComponentState (const juce::MemoryBlock& wrappedState,
                                         const juce::MemoryBlock& component)
{
    juce::MemoryBlock result;
    if (auto wrapper = stateXml (wrappedState))
    {
        if (auto* element = wrapper->getChildByName ("IComponent"))
        {
            element->deleteAllChildElements();
            element->addTextElement (component.toBase64Encoding());
            juce::AudioProcessor::copyXmlToBinary (*wrapper, result);
        }
    }
    return result;
}

juce::MemoryBlock stabiliseFreshState (juce::AudioProcessor& processor,
                                       const juce::PluginDescription& description,
                                       const juce::MemoryBlock& state)
{
    if (description.name != "CAB-TR")
        return state;

    auto xml = stateXml (componentState (state));
    if (xml == nullptr)
        return state;

    auto tree = juce::ValueTree::fromXml (*xml);
    tree.setProperty ("variationInstanceSeed", static_cast<juce::int64> (20260804), nullptr);
    juce::MemoryBlock component;
    if (auto stableXml = tree.createXml())
        juce::AudioProcessor::copyXmlToBinary (*stableXml, component);
    const auto wrapped = replaceComponentState (state, component);
    processor.setStateInformation (wrapped.getData(), static_cast<int> (wrapped.getSize()));

    juce::MemoryBlock stableState;
    processor.getStateInformation (stableState);
    return stableState;
}

bool writeState (const juce::File& directory, const juce::String& stem,
                 const juce::MemoryBlock& state)
{
    bool ok = writeMemoryBlock (directory.getChildFile (stem + ".bin"), state);
    if (auto xml = stateXml (state))
        ok = directory.getChildFile (stem + ".xml").replaceWithText (xml->toString()) && ok;
    else
        std::cerr << "STATE_NOT_XML stem=" << stem << '\n';

    const auto component = componentState (state);
    if (! component.isEmpty())
    {
        ok = writeMemoryBlock (directory.getChildFile (stem + ".component.bin"), component) && ok;
        if (auto xml = stateXml (component))
            ok = directory.getChildFile (stem + ".component.xml").replaceWithText (xml->toString()) && ok;
        else
            std::cerr << "COMPONENT_STATE_NOT_XML stem=" << stem << '\n';
    }
    return ok;
}

juce::ValueTree roundTripComponentTree (juce::AudioProcessor& processor,
                                        const juce::MemoryBlock& freshState,
                                        const juce::ValueTree& injectedTree,
                                        const juce::File& outputDirectory,
                                        const juce::String& stem)
{
    juce::MemoryBlock injectedComponent;
    if (auto xml = injectedTree.createXml())
        juce::AudioProcessor::copyXmlToBinary (*xml, injectedComponent);
    const auto wrappedInjected = replaceComponentState (freshState, injectedComponent);
    writeState (outputDirectory, stem + "_injected", wrappedInjected);

    processor.setStateInformation (wrappedInjected.getData(), static_cast<int> (wrappedInjected.getSize()));
    juce::MemoryBlock roundTrip;
    processor.getStateInformation (roundTrip);
    writeState (outputDirectory, stem + "_roundtrip", roundTrip);

    if (auto xml = stateXml (componentState (roundTrip)))
        return juce::ValueTree::fromXml (*xml);
    return {};
}

juce::var testUnknownStateRoundTrip (juce::AudioProcessor& processor,
                                     const juce::MemoryBlock& freshState,
                                     const juce::File& outputDirectory,
                                     bool& contractOk)
{
    auto result = std::make_unique<juce::DynamicObject>();
    const auto freshComponent = componentState (freshState);
    auto xml = stateXml (freshComponent);
    if (xml == nullptr)
    {
        result->setProperty ("supported", false);
        return juce::var (result.release());
    }

    auto tree = juce::ValueTree::fromXml (*xml);
    tree.setProperty ("trAuditUnknownProperty", 731, nullptr);
    juce::ValueTree unknownChild ("TR_AUDIT_UNKNOWN");
    unknownChild.setProperty ("value", "sentinel", nullptr);
    tree.addChild (unknownChild, -1, nullptr);

    juce::MemoryBlock injected;
    if (auto injectedXml = tree.createXml())
        juce::AudioProcessor::copyXmlToBinary (*injectedXml, injected);
    const auto wrappedInjected = replaceComponentState (freshState, injected);
    writeState (outputDirectory, "state_unknown_injected", wrappedInjected);

    processor.setStateInformation (wrappedInjected.getData(), static_cast<int> (wrappedInjected.getSize()));
    juce::MemoryBlock roundTrip;
    processor.getStateInformation (roundTrip);
    writeState (outputDirectory, "state_unknown_roundtrip", roundTrip);

    auto roundTripXml = stateXml (componentState (roundTrip));
    const auto roundTripTree = roundTripXml != nullptr
        ? juce::ValueTree::fromXml (*roundTripXml) : juce::ValueTree();
    result->setProperty ("supported", true);
    result->setProperty ("root_property_preserved",
                         roundTripTree.hasProperty ("trAuditUnknownProperty"));
    result->setProperty ("child_preserved",
                         roundTripTree.getChildWithName ("TR_AUDIT_UNKNOWN").isValid());
    contractOk = roundTripTree.hasProperty ("trAuditUnknownProperty")
        && roundTripTree.getChildWithName ("TR_AUDIT_UNKNOWN").isValid() && contractOk;

    processor.setStateInformation (freshState.getData(), static_cast<int> (freshState.getSize()));
    return juce::var (result.release());
}

juce::var testKnownStateContracts (juce::AudioProcessor& processor,
                                   const juce::PluginDescription& description,
                                   const juce::MemoryBlock& freshState,
                                   const juce::File& outputDirectory,
                                   bool& contractOk)
{
    auto result = std::make_unique<juce::DynamicObject>();
    auto freshXml = stateXml (componentState (freshState));
    if (freshXml == nullptr)
        return juce::var (result.release());

    const auto freshTree = juce::ValueTree::fromXml (*freshXml);
    const juce::StringArray legacyUiIds {
        "ui_width", "ui_height", "ui_palette", "ui_fx_tail", "ui_io_fx",
        "ui_color0", "ui_color1", "ui_color2", "ui_color3"
    };
    int legacyUiNodes = 0;
    for (const auto& id : legacyUiIds)
        if (findParameterNode (freshTree, id).isValid())
            ++legacyUiNodes;
    result->setProperty ("legacy_ui_parameter_nodes", legacyUiNodes);
    contractOk = (legacyUiNodes == 0) && contractOk;

    auto visualLegacy = freshTree.createCopy();
    const juce::StringArray legacyUiProperties {
        "uiEditorWidth", "uiEditorHeight", "uiUseCustomPalette", "uiFxTailEnabled",
        "uiIoFxEnabled", "uiCustomPalette0", "uiCustomPalette1", "uiCustomPalette2",
        "uiCustomPalette3", "uiIoExpanded", "uiIoExpandedA", "uiIoExpandedB",
        "uiIoExpandedC", "uiFirstVisibleLoader", "uiPalette"
    };
    for (const auto& property : legacyUiProperties)
        visualLegacy.setProperty (property, 1, nullptr);
    for (const auto& id : legacyUiIds)
    {
        juce::ValueTree parameter ("PARAM");
        parameter.setProperty ("id", id, nullptr);
        parameter.setProperty ("value", 1.0, nullptr);
        visualLegacy.addChild (parameter, -1, nullptr);
    }
    const auto visualMigrated = roundTripComponentTree (
        processor, freshState, visualLegacy, outputDirectory, "state_retired_visual");
    bool retiredVisualStateRemoved = true;
    for (const auto& property : legacyUiProperties)
        retiredVisualStateRemoved = ! visualMigrated.hasProperty (property)
            && retiredVisualStateRemoved;
    for (const auto& id : legacyUiIds)
        retiredVisualStateRemoved = ! findParameterNode (visualMigrated, id).isValid()
            && retiredVisualStateRemoved;
    result->setProperty ("retired_visual_state_removed", retiredVisualStateRemoved);
    contractOk = retiredVisualStateRemoved && contractOk;

    if (description.name == "FREQ-TR")
    {
        auto legacy = freshTree.createCopy();
        legacy.setProperty ("freqShiftHilbertMode", 1, nullptr);
        auto currentNode = findParameterNode (legacy, "hilbert_mode");
        if (currentNode.isValid())
            currentNode.setProperty ("value", 0.0, nullptr);

        const auto migrated = roundTripComponentTree (
            processor, freshState, legacy, outputDirectory, "state_legacy_hilbert");
        const auto migratedNode = findParameterNode (migrated, "hilbert_mode");
        const bool valueMigrated = migratedNode.isValid()
            && std::abs ((double) migratedNode.getProperty ("value") - 1.0) < 1.0e-6;
        result->setProperty ("hilbert_value_migrated", valueMigrated);
        result->setProperty ("hilbert_legacy_property_removed",
                             ! migrated.hasProperty ("freqShiftHilbertMode"));
        contractOk = valueMigrated && ! migrated.hasProperty ("freqShiftHilbertMode") && contractOk;
    }
    else if (description.name == "STRE-TR")
    {
        auto legacy = freshTree.createCopy();
        legacy.removeProperty ("fft1Window", nullptr);
        legacy.removeProperty ("fft2Window", nullptr);
        legacy.setProperty ("fftWindow", 1536, nullptr);

        const auto migrated = roundTripComponentTree (
            processor, freshState, legacy, outputDirectory, "state_legacy_fft_window");
        result->setProperty ("fft1_value_migrated",
                             (int) migrated.getProperty ("fft1Window", 0) == 2048);
        result->setProperty ("fft2_value_migrated",
                             (int) migrated.getProperty ("fft2Window", 0) == 2048);
        result->setProperty ("legacy_fft_window_still_written",
                             migrated.hasProperty ("fftWindow"));
        contractOk = (int) migrated.getProperty ("fft1Window", 0) == 2048
            && (int) migrated.getProperty ("fft2Window", 0) == 2048
            && ! migrated.hasProperty ("fftWindow") && contractOk;
    }
    else if (description.name == "SAT-TR")
    {
        auto legacy = freshTree.createCopy();
        legacy.removeProperty ("uiSafeClipMode", nullptr);
        legacy.setProperty ("uiTruePeakMode", true, nullptr);
        legacy.removeProperty ("namPathA", nullptr);
        auto namState = legacy.getOrCreateChildWithName ("NAM_STATE", nullptr);
        namState.setProperty ("namPathA", "C:/TR-Audit/legacy-model.nam", nullptr);

        const auto migrated = roundTripComponentTree (
            processor, freshState, legacy, outputDirectory, "state_legacy_true_peak");
        result->setProperty ("safe_clip_value_migrated",
                             (bool) migrated.getProperty ("uiSafeClipMode", false));
        result->setProperty ("legacy_true_peak_property_removed",
                             ! migrated.hasProperty ("uiTruePeakMode"));

        const auto migratedNamState = migrated.getChildWithName ("NAM_STATE");
        const bool rootNamPaths = migrated.getProperty ("namPathA").toString()
            == "C:/TR-Audit/legacy-model.nam"
            && migrated.hasProperty ("namPathB") && migrated.hasProperty ("namPathC");
        const bool childNamPaths = migratedNamState.isValid();
        result->setProperty ("nam_paths_on_root", rootNamPaths);
        result->setProperty ("nam_paths_in_child", childNamPaths);
        contractOk = (bool) migrated.getProperty ("uiSafeClipMode", false)
            && ! migrated.hasProperty ("uiTruePeakMode")
            && rootNamPaths && ! childNamPaths && contractOk;
    }

    processor.setStateInformation (freshState.getData(), static_cast<int> (freshState.getSize()));
    return juce::var (result.release());
}

bool inspectPlugin (juce::AudioPluginFormatManager& manager, const juce::String& path,
                    const juce::File& rootOutput)
{
    juce::PluginDescription description;
    auto plugin = loadPlugin (manager, path, description);
    if (plugin == nullptr)
        return false;

    const auto productDirectory = rootOutput.getChildFile (description.name);
    productDirectory.createDirectory();

    const auto manifest = createParameterManifest (*plugin, description);
    const auto manifestText = juce::JSON::toString (manifest, true);
    bool ok = productDirectory.getChildFile ("parameters.json").replaceWithText (manifestText);

    juce::MemoryBlock initialState;
    plugin->getStateInformation (initialState);
    const auto freshState = stabiliseFreshState (*plugin, description, initialState);
    ok = writeState (productDirectory, "state_fresh", freshState) && ok;

    auto report = std::make_unique<juce::DynamicObject>();
    bool contractOk = true;
    report->setProperty ("plugin", description.name);
    report->setProperty ("state_size", static_cast<juce::int64> (freshState.getSize()));
    report->setProperty ("state_sha256", juce::SHA256 (freshState).toHexString());
    const auto freshComponent = componentState (freshState);
    report->setProperty ("component_state_size",
                         static_cast<juce::int64> (freshComponent.getSize()));
    report->setProperty ("component_state_sha256", juce::SHA256 (freshComponent).toHexString());
    report->setProperty ("xml_state", stateXml (freshComponent) != nullptr);
    report->setProperty ("unknown_roundtrip",
                         testUnknownStateRoundTrip (*plugin, freshState, productDirectory, contractOk));
    report->setProperty ("known_contracts",
                         testKnownStateContracts (*plugin, description, freshState, productDirectory, contractOk));
    report->setProperty ("contract_pass", contractOk);
    ok = productDirectory.getChildFile ("state_report.json")
             .replaceWithText (juce::JSON::toString (juce::var (report.release()), true)) && ok;

    std::cout << "plugin=" << description.name
              << " parameters=" << plugin->getParameters().size()
              << " state_bytes=" << freshState.getSize() << '\n';
    if (! contractOk)
        std::cerr << "STATE_CONTRACT_FAIL plugin=" << description.name << '\n';
    return ok && contractOk;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    if (argc < 3)
    {
        std::cerr << "Usage: TRStateContractProbe <output-dir> <plugin.vst3> [plugin.vst3 ...]\n";
        return 2;
    }

    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    const juce::File outputDirectory (juce::String::fromUTF8 (argv[1]));
    outputDirectory.createDirectory();

    bool ok = true;
    for (int index = 2; index < argc; ++index)
        ok = inspectPlugin (manager, juce::String::fromUTF8 (argv[index]), outputDirectory) && ok;

    std::cout << (ok ? "PASS" : "FAIL") << ": state and parameter contract capture\n";
    return ok ? 0 : 1;
}
