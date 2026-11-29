#include "PresetPath.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace
    {
        // parses '3', '*', '1-4', or '1,3,5' into 0 based indices. returns nothing if the text is not valid
        std::optional<std::vector<int>> parseIndexList (const juce::String& text, int count)
        {
            std::vector<int> indexList;
            if (text == "*")
            {
                for (auto index { 0 }; index < count; ++index)
                    indexList.emplace_back (index);
                return indexList;
            }
            for (const auto& item : juce::StringArray::fromTokens (text, ",", ""))
            {
                const auto first { item.upToFirstOccurrenceOf ("-", false, false).trim () };
                const auto last { item.containsChar ('-') ? item.fromFirstOccurrenceOf ("-", false, false).trim () : first };
                if (first.isEmpty () || last.isEmpty () || ! first.containsOnly ("0123456789") || ! last.containsOnly ("0123456789"))
                    return {};
                const auto firstNumber { first.getIntValue () };
                const auto lastNumber { last.getIntValue () };
                if (firstNumber < 1 || lastNumber > count || firstNumber > lastNumber)
                    return {};
                for (auto number { firstNumber }; number <= lastNumber; ++number)
                    if (std::find (indexList.begin (), indexList.end (), number - 1) == indexList.end ())
                        indexList.emplace_back (number - 1);
            }
            if (indexList.empty ())
                return {};
            return indexList;
        }

        ResolvedPath makeError (ErrorCode errorCode, const juce::String& message)
        {
            ResolvedPath resolvedPath;
            resolvedPath.errorCode = errorCode;
            resolvedPath.errorMessage = message;
            return resolvedPath;
        }

        juce::String getKnownNames (ParameterScope scope)
        {
            juce::StringArray names;
            for (const auto& parameterInfo : ParameterSchema::getParameters ())
                if (parameterInfo.scope == scope)
                    names.add (parameterInfo.name);
            return names.joinIntoString (", ");
        }
    }

    juce::String ParameterTarget::getPath () const
    {
        jassert (parameterInfo != nullptr);
        return PresetPath::makePath (*parameterInfo, channelIndex, zoneIndex);
    }

    juce::ValueTree ParameterTarget::getSection (juce::ValueTree presetVT) const
    {
        PresetProperties presetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
        if (channelIndex < 0)
            return presetVT;
        ChannelProperties channelProperties (presetProperties.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
        if (zoneIndex < 0)
            return channelProperties.getValueTree ();
        return channelProperties.getZoneVT (zoneIndex);
    }

    namespace PresetPath
    {
        juce::String makePath (const ParameterInfo& parameterInfo, int channelIndex, int zoneIndex)
        {
            juce::String path;
            if (channelIndex >= 0)
                path += "channel." + juce::String (channelIndex + 1) + ".";
            if (zoneIndex >= 0)
                path += "zone." + juce::String (zoneIndex + 1) + ".";
            return path + parameterInfo.name;
        }

        ResolvedPath resolve (const juce::String& path)
        {
            auto parts { juce::StringArray::fromTokens (path.trim (), ".", "") };
            if (parts.size () > 0 && parts [0].equalsIgnoreCase ("preset"))
                parts.remove (0);

            auto scope { ParameterScope::preset };
            std::vector<int> channelIndexList { -1 };
            std::vector<int> zoneIndexList { -1 };
            if (parts.size () == 3 && parts [0].equalsIgnoreCase ("channel"))
            {
                scope = ParameterScope::channel;
                const auto channelList { parseIndexList (parts [1], kNumChannels) };
                if (! channelList.has_value ())
                    return makeError (ErrorCode::valueOutOfRange, "'" + path + "': channel must be 1-" + juce::String (kNumChannels) + ", '*', a range such as 1-4, or a list such as 1,3,5");
                channelIndexList = channelList.value ();
            }
            else if (parts.size () == 5 && parts [0].equalsIgnoreCase ("channel") && parts [2].equalsIgnoreCase ("zone"))
            {
                scope = ParameterScope::zone;
                const auto channelList { parseIndexList (parts [1], kNumChannels) };
                const auto zoneList { parseIndexList (parts [3], kNumZones) };
                if (! channelList.has_value ())
                    return makeError (ErrorCode::valueOutOfRange, "'" + path + "': channel must be 1-" + juce::String (kNumChannels) + ", '*', a range such as 1-4, or a list such as 1,3,5");
                if (! zoneList.has_value ())
                    return makeError (ErrorCode::valueOutOfRange, "'" + path + "': zone must be 1-" + juce::String (kNumZones) + ", '*', a range such as 1-4, or a list such as 1,3,5");
                channelIndexList = channelList.value ();
                zoneIndexList = zoneList.value ();
            }
            else if (parts.size () != 1)
            {
                return makeError (ErrorCode::usage, "'" + path + "' is not a parameter path. use Name, channel.N.Parameter, or channel.N.zone.N.Parameter");
            }

            const auto parameterInfo { ParameterSchema::findParameter (scope, parts [parts.size () - 1]) };
            if (parameterInfo == nullptr)
                return makeError (ErrorCode::unknownParameter, "'" + path + "': unknown " + ParameterSchema::getScopeName (scope) + " parameter '" +
                                  parts [parts.size () - 1] + "'. " + ParameterSchema::getScopeName (scope) + " parameters are: " + getKnownNames (scope));

            ResolvedPath resolvedPath;
            for (const auto channelIndex : channelIndexList)
                for (const auto zoneIndex : zoneIndexList)
                    resolvedPath.targets.push_back ({ parameterInfo, channelIndex, zoneIndex });
            return resolvedPath;
        }
    }
}
