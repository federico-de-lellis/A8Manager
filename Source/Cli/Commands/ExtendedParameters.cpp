#include "ExtendedParameters.h"
#include "Assimil8or/Extended/ExtendedParameterList.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace ExtendedParameters
    {
        namespace
        {
            struct Location
            {
                juce::ValueTree presetVT;
                int channelIndex { 0 };
                int zoneIndex { 0 };
            };

            // a parameter's section is a channel or a zone, and the settings are in the preset above it. channels are the
            // preset's children, and zones the channel's, in order (as PresetProperties::copyTreeProperties expects)
            Location locate (juce::ValueTree sectionVT, ParameterScope scope)
            {
                if (scope == ParameterScope::preset)
                    return { sectionVT, 0, 0 };
                if (scope == ParameterScope::zone)
                {
                    const auto channelVT { sectionVT.getParent () };
                    const auto presetVT { channelVT.getParent () };
                    return { presetVT, std::max (0, presetVT.indexOf (channelVT)), std::max (0, channelVT.indexOf (sectionVT)) };
                }
                const auto presetVT { sectionVT.getParent () };
                return { presetVT, std::max (0, presetVT.indexOf (sectionVT)), 0 };
            }

            ParameterScope getScope (ExtendedParameterList::Scope scope)
            {
                switch (scope)
                {
                    case ExtendedParameterList::Scope::preset: return ParameterScope::preset;
                    case ExtendedParameterList::Scope::channel: return ParameterScope::channel;
                    case ExtendedParameterList::Scope::zone: return ParameterScope::zone;
                }
                jassertfalse;
                return ParameterScope::preset;
            }

            ParameterType getType (ExtendedParameterList::Kind kind)
            {
                switch (kind)
                {
                    case ExtendedParameterList::Kind::integer: return ParameterType::integer;
                    case ExtendedParameterList::Kind::real: return ParameterType::real;
                    case ExtendedParameterList::Kind::boolean: return ParameterType::boolean;
                    case ExtendedParameterList::Kind::enumeration: return ParameterType::enumeration;
                    case ExtendedParameterList::Kind::cvInput: return ParameterType::cvInput;
                    case ExtendedParameterList::Kind::cvRoute: return ParameterType::cvInputAndAmount;
                }
                jassertfalse;
                return ParameterType::integer;
            }
        }

        void addParameters (std::vector<ParameterInfo>& parameterList)
        {
            for (const auto& extendedParameter : ExtendedParameterList::getParameters ())
            {
                ParameterInfo parameterInfo;
                const auto scope { getScope (extendedParameter.scope) };
                parameterInfo.name = extendedParameter.name;
                parameterInfo.propertyId = PresetProperties::ExtraLinesPropertyId;
                parameterInfo.scope = scope;
                parameterInfo.type = getType (extendedParameter.kind);
                parameterInfo.labels = extendedParameter.labels;
                parameterInfo.allowsRelativeCvInputs = extendedParameter.allowsRelativeCvInputs;
                parameterInfo.isExtended = true;
                parameterInfo.minimum = extendedParameter.minimum;
                parameterInfo.maximum = extendedParameter.maximum;
                parameterInfo.description = extendedParameter.description + " (extended firmware)";
                // the list lives as long as the program, so its parameters can be held by reference
                const auto& getter { extendedParameter.getValue };
                const auto& setter { extendedParameter.setValue };
                const auto& setStockValues { extendedParameter.setStockValues };
                parameterInfo.changesStockParameters = extendedParameter.stockParameterNames;
                parameterInfo.getValue = [scope, &getter] (juce::ValueTree sectionVT)
                {
                    const auto location { locate (sectionVT, scope) };
                    if (! location.presetVT.isValid ())
                        return getter (ExtendedSettings {}, location.channelIndex, location.zoneIndex);
                    return getter (*ExtendedSettings::readFromPreset (location.presetVT), location.channelIndex, location.zoneIndex);
                };
                parameterInfo.setValue = [scope, &setter, &setStockValues] (juce::ValueTree sectionVT, const juce::var& value)
                {
                    const auto location { locate (sectionVT, scope) };
                    if (! location.presetVT.isValid ())
                        return;
                    auto settings { ExtendedSettings::fromPreset (location.presetVT) };
                    // a newer layout of the lines is kept as it is (PresetEdits refuses to edit it)
                    if (! settings.canEdit ())
                        return;
                    setter (settings, location.channelIndex, location.zoneIndex, value);
                    settings.applyLimits ();
                    settings.writeToPreset (location.presetVT);
                    if (setStockValues != nullptr)
                        setStockValues (PresetProperties (location.presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no).getChannelVT (location.channelIndex),
                                        value);
                };
                parameterList.emplace_back (parameterInfo);
            }
        }

        bool isExtendedFirmware (Firmware firmware, juce::File presetFile, juce::ValueTree presetVT)
        {
            if (firmware != Firmware::automatic)
                return firmware == Firmware::extended;
            const auto hasExtraLines { PresetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no).getExtraLines ().isNotEmpty () };
            return hasExtraLines || ExtendedFirmware::isExtensionInstalled (presetFile.getParentDirectory ());
        }

        juce::String getFirmwareName (Firmware firmware)
        {
            switch (firmware)
            {
                case Firmware::automatic: return "auto";
                case Firmware::stock: return "stock";
                case Firmware::extended: return "extended";
            }
            jassertfalse;
            return {};
        }

        std::optional<Firmware> getFirmwareFromName (juce::String firmwareName)
        {
            for (const auto firmware : { Firmware::automatic, Firmware::stock, Firmware::extended })
                if (getFirmwareName (firmware).equalsIgnoreCase (firmwareName.trim ()))
                    return firmware;
            return {};
        }
    }
}
