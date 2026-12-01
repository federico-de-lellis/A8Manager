#include "ParameterSchema.h"
#include "CommandResult.h"
#include "ExtendedParameters.h"
#include "Assimil8or/Preset/ParameterPresetsSingleton.h"
#include "Assimil8or/Preset/PresetProperties.h"
#include "GUI/Assimil8or/Editor/ParameterToolTipData.h"

namespace Cli
{
    namespace
    {
        juce::var toVar (int value) { return value; }
        juce::var toVar (double value) { return value; }
        juce::var toVar (bool value) { return value; }
        juce::var toVar (juce::String value) { return value; }
        juce::var toVar (CvInputAndAmount cvInputAndAmount)
        {
            const auto& [cvInput, amount] { cvInputAndAmount };
            return VarObject ().set ("input", cvInput).set ("amount", amount);
        }
        juce::var toVar (std::optional<juce::int64> value) { return value.has_value () ? juce::var (value.value ()) : juce::var (); }
        juce::var toVar (std::optional<double> value) { return value.has_value () ? juce::var (value.value ()) : juce::var (); }

        template <typename Wrapper, typename ReturnType>
        std::function<juce::var (juce::ValueTree)> makeGetter (ReturnType (Wrapper::*getterFunction) ())
        {
            return [getterFunction] (juce::ValueTree vt)
            {
                Wrapper wrapper (vt, Wrapper::WrapperType::client, Wrapper::EnableCallbacks::no);
                return toVar ((wrapper.*getterFunction) ());
            };
        }

        template <typename Wrapper>
        std::function<void (juce::ValueTree, const juce::var&)> makeSetter (void (Wrapper::*setterFunction) (int, bool))
        {
            return [setterFunction] (juce::ValueTree vt, const juce::var& value)
            {
                Wrapper wrapper (vt, Wrapper::WrapperType::client, Wrapper::EnableCallbacks::no);
                (wrapper.*setterFunction) (static_cast<int> (value), false);
            };
        }

        template <typename Wrapper>
        std::function<void (juce::ValueTree, const juce::var&)> makeSetter (void (Wrapper::*setterFunction) (double, bool))
        {
            return [setterFunction] (juce::ValueTree vt, const juce::var& value)
            {
                Wrapper wrapper (vt, Wrapper::WrapperType::client, Wrapper::EnableCallbacks::no);
                // null means 'not set', which the wrappers store as -1 (only used by LoopLength)
                (wrapper.*setterFunction) (value.isVoid () ? -1.0 : static_cast<double> (value), false);
            };
        }

        template <typename Wrapper>
        std::function<void (juce::ValueTree, const juce::var&)> makeSetter (void (Wrapper::*setterFunction) (bool, bool))
        {
            return [setterFunction] (juce::ValueTree vt, const juce::var& value)
            {
                Wrapper wrapper (vt, Wrapper::WrapperType::client, Wrapper::EnableCallbacks::no);
                (wrapper.*setterFunction) (static_cast<bool> (value), false);
            };
        }

        template <typename Wrapper>
        std::function<void (juce::ValueTree, const juce::var&)> makeSetter (void (Wrapper::*setterFunction) (juce::String, bool))
        {
            return [setterFunction] (juce::ValueTree vt, const juce::var& value)
            {
                Wrapper wrapper (vt, Wrapper::WrapperType::client, Wrapper::EnableCallbacks::no);
                (wrapper.*setterFunction) (value.toString (), false);
            };
        }

        template <typename Wrapper>
        std::function<void (juce::ValueTree, const juce::var&)> makeSetter (void (Wrapper::*setterFunction) (juce::int64, bool))
        {
            return [setterFunction] (juce::ValueTree vt, const juce::var& value)
            {
                Wrapper wrapper (vt, Wrapper::WrapperType::client, Wrapper::EnableCallbacks::no);
                // null means 'not set', which the wrappers store as -1
                (wrapper.*setterFunction) (value.isVoid () ? juce::int64 { -1 } : static_cast<juce::int64> (value), false);
            };
        }

        template <typename Wrapper>
        std::function<void (juce::ValueTree, const juce::var&)> makeSetter (void (Wrapper::*setterFunction) (juce::String, double, bool))
        {
            return [setterFunction] (juce::ValueTree vt, const juce::var& value)
            {
                Wrapper wrapper (vt, Wrapper::WrapperType::client, Wrapper::EnableCallbacks::no);
                (wrapper.*setterFunction) (value ["input"].toString (), static_cast<double> (value ["amount"]), false);
            };
        }

        const juce::StringArray kOffOnLabels { "Off", "On" };

        std::vector<ParameterInfo> buildParameterList ()
        {
            std::vector<ParameterInfo> parameterList;
            auto add = [&parameterList] (juce::String name, juce::Identifier propertyId, ParameterScope scope, ParameterType type,
                                         std::function<juce::var (juce::ValueTree)> getter, std::function<void (juce::ValueTree, const juce::var&)> setter,
                                         juce::StringArray labels = {})
            {
                ParameterInfo parameterInfo;
                parameterInfo.name = name;
                parameterInfo.propertyId = propertyId;
                parameterInfo.scope = scope;
                parameterInfo.type = type;
                parameterInfo.labels = labels;
                // relative CV inputs (0A, 0B, 0C) are only meaningful for channel parameters
                parameterInfo.allowsRelativeCvInputs = scope != ParameterScope::preset;
                parameterInfo.getValue = getter;
                parameterInfo.setValue = setter;
                parameterList.emplace_back (parameterInfo);
            };

            using PP = PresetProperties;
            const auto presetScope { ParameterScope::preset };
            add ("Name", PP::NamePropertyId, presetScope, ParameterType::text, makeGetter (&PP::getName), makeSetter (&PP::setName));
            add ("MidiSetup", PP::MidiSetpPropertyId, presetScope, ParameterType::integer, makeGetter (&PP::getMidiSetup), makeSetter (&PP::setMidiSetup));
            add ("Data2asCV", PP::Data2asCVPropertyId, presetScope, ParameterType::cvInput, makeGetter (&PP::getData2AsCV), makeSetter (&PP::setData2AsCV));
            add ("XfadeACV", PP::XfadeACVPropertyId, presetScope, ParameterType::cvInput, makeGetter (&PP::getXfadeACV), makeSetter (&PP::setXfadeACV));
            add ("XfadeAWidth", PP::XfadeAWidthPropertyId, presetScope, ParameterType::real, makeGetter (&PP::getXfadeAWidth), makeSetter (&PP::setXfadeAWidth));
            add ("XfadeBCV", PP::XfadeBCVPropertyId, presetScope, ParameterType::cvInput, makeGetter (&PP::getXfadeBCV), makeSetter (&PP::setXfadeBCV));
            add ("XfadeBWidth", PP::XfadeBWidthPropertyId, presetScope, ParameterType::real, makeGetter (&PP::getXfadeBWidth), makeSetter (&PP::setXfadeBWidth));
            add ("XfadeCCV", PP::XfadeCCVPropertyId, presetScope, ParameterType::cvInput, makeGetter (&PP::getXfadeCCV), makeSetter (&PP::setXfadeCCV));
            add ("XfadeCWidth", PP::XfadeCWidthPropertyId, presetScope, ParameterType::real, makeGetter (&PP::getXfadeCWidth), makeSetter (&PP::setXfadeCWidth));
            add ("XfadeDCV", PP::XfadeDCVPropertyId, presetScope, ParameterType::cvInput, makeGetter (&PP::getXfadeDCV), makeSetter (&PP::setXfadeDCV));
            add ("XfadeDWidth", PP::XfadeDWidthPropertyId, presetScope, ParameterType::real, makeGetter (&PP::getXfadeDWidth), makeSetter (&PP::setXfadeDWidth));

            using CP = ChannelProperties;
            const auto channelScope { ParameterScope::channel };
            const auto cvAmount { ParameterType::cvInputAndAmount };
            add ("Aliasing", CP::AliasingPropertyId, channelScope, ParameterType::integer, makeGetter (&CP::getAliasing), makeSetter (&CP::setAliasing));
            add ("AliasingMod", CP::AliasingModPropertyId, channelScope, cvAmount, makeGetter (&CP::getAliasingMod), makeSetter (&CP::setAliasingMod));
            add ("Attack", CP::AttackPropertyId, channelScope, ParameterType::real, makeGetter (&CP::getAttack), makeSetter (&CP::setAttack));
            add ("AttackFromCurrent", CP::AttackFromCurrentPropertyId, channelScope, ParameterType::boolean, makeGetter (&CP::getAttackFromCurrent), makeSetter (&CP::setAttackFromCurrent), { "Zero", "Current" });
            add ("AttackMod", CP::AttackModPropertyId, channelScope, cvAmount, makeGetter (&CP::getAttackMod), makeSetter (&CP::setAttackMod));
            add ("AutoTrigger", CP::AutoTriggerPropertyId, channelScope, ParameterType::boolean, makeGetter (&CP::getAutoTrigger), makeSetter (&CP::setAutoTrigger), { "Normal", "Auto" });
            add ("Bits", CP::BitsPropertyId, channelScope, ParameterType::real, makeGetter (&CP::getBits), makeSetter (&CP::setBits));
            add ("BitsMod", CP::BitsModPropertyId, channelScope, cvAmount, makeGetter (&CP::getBitsMod), makeSetter (&CP::setBitsMod));
            add ("ChannelMode", CP::ChannelModePropertyId, channelScope, ParameterType::enumeration, makeGetter (&CP::getChannelMode), makeSetter (&CP::setChannelMode), { "Master", "Link", "Stereo/Right", "Cycle" });
            add ("ExpAM", CP::ExpAMPropertyId, channelScope, cvAmount, makeGetter (&CP::getExpAM), makeSetter (&CP::setExpAM));
            add ("ExpFM", CP::ExpFMPropertyId, channelScope, cvAmount, makeGetter (&CP::getExpFM), makeSetter (&CP::setExpFM));
            add ("Level", CP::LevelPropertyId, channelScope, ParameterType::real, makeGetter (&CP::getLevel), makeSetter (&CP::setLevel));
            add ("LinAM", CP::LinAMPropertyId, channelScope, cvAmount, makeGetter (&CP::getLinAM), makeSetter (&CP::setLinAM));
            add ("LinAMisExtEnv", CP::LinAMisExtEnvPropertyId, channelScope, ParameterType::boolean, makeGetter (&CP::getLinAMisExtEnv), makeSetter (&CP::setLinAMisExtEnv), { "Normal", "External" });
            add ("LinFM", CP::LinFMPropertyId, channelScope, cvAmount, makeGetter (&CP::getLinFM), makeSetter (&CP::setLinFM));
            add ("LoopLengthIsEnd", CP::LoopLengthIsEndPropertyId, channelScope, ParameterType::boolean, makeGetter (&CP::getLoopLengthIsEnd), makeSetter (&CP::setLoopLengthIsEnd), { "Length", "End" });
            add ("LoopLengthMod", CP::LoopLengthModPropertyId, channelScope, cvAmount, makeGetter (&CP::getLoopLengthMod), makeSetter (&CP::setLoopLengthMod));
            add ("LoopMode", CP::LoopModePropertyId, channelScope, ParameterType::enumeration, makeGetter (&CP::getLoopMode), makeSetter (&CP::setLoopMode), { "No Loop", "Loop", "Loop/Release" });
            add ("LoopStartMod", CP::LoopStartModPropertyId, channelScope, cvAmount, makeGetter (&CP::getLoopStartMod), makeSetter (&CP::setLoopStartMod));
            add ("MixLevel", CP::MixLevelPropertyId, channelScope, ParameterType::real, makeGetter (&CP::getMixLevel), makeSetter (&CP::setMixLevel));
            add ("MixMod", CP::MixModPropertyId, channelScope, cvAmount, makeGetter (&CP::getMixMod), makeSetter (&CP::setMixMod));
            add ("MixModIsFader", CP::MixModIsFaderPropertyId, channelScope, ParameterType::boolean, makeGetter (&CP::getMixModIsFader), makeSetter (&CP::setMixModIsFader), { "Normal", "Fader" });
            add ("Pan", CP::PanPropertyId, channelScope, ParameterType::real, makeGetter (&CP::getPan), makeSetter (&CP::setPan));
            add ("PanMod", CP::PanModPropertyId, channelScope, cvAmount, makeGetter (&CP::getPanMod), makeSetter (&CP::setPanMod));
            add ("PhaseCV", CP::PhaseCVPropertyId, channelScope, cvAmount, makeGetter (&CP::getPhaseCV), makeSetter (&CP::setPhaseCV));
            add ("Pitch", CP::PitchPropertyId, channelScope, ParameterType::real, makeGetter (&CP::getPitch), makeSetter (&CP::setPitch));
            add ("PitchCV", CP::PitchCVPropertyId, channelScope, cvAmount, makeGetter (&CP::getPitchCV), makeSetter (&CP::setPitchCV));
            add ("PlayMode", CP::PlayModePropertyId, channelScope, ParameterType::enumeration, makeGetter (&CP::getPlayMode), makeSetter (&CP::setPlayMode), { "Gated", "One Shot" });
            add ("PMIndex", CP::PMIndexPropertyId, channelScope, ParameterType::real, makeGetter (&CP::getPMIndex), makeSetter (&CP::setPMIndex));
            add ("PMIndexMod", CP::PMIndexModPropertyId, channelScope, cvAmount, makeGetter (&CP::getPMIndexMod), makeSetter (&CP::setPMIndexMod));
            add ("PMSource", CP::PMSourcePropertyId, channelScope, ParameterType::enumeration, makeGetter (&CP::getPMSource), makeSetter (&CP::setPMSource),
                 { "Channel 1", "Channel 2", "Channel 3", "Channel 4", "Channel 5", "Channel 6", "Channel 7", "Channel 8", "Left Input", "Right Input", "Phase CV" });
            add ("Release", CP::ReleasePropertyId, channelScope, ParameterType::real, makeGetter (&CP::getRelease), makeSetter (&CP::setRelease));
            add ("ReleaseMod", CP::ReleaseModPropertyId, channelScope, cvAmount, makeGetter (&CP::getReleaseMod), makeSetter (&CP::setReleaseMod));
            add ("Reverse", CP::ReversePropertyId, channelScope, ParameterType::boolean, makeGetter (&CP::getReverse), makeSetter (&CP::setReverse), kOffOnLabels);
            add ("SampleStartMod", CP::SampleStartModPropertyId, channelScope, cvAmount, makeGetter (&CP::getSampleStartMod), makeSetter (&CP::setSampleStartMod));
            add ("SampleEndMod", CP::SampleEndModPropertyId, channelScope, cvAmount, makeGetter (&CP::getSampleEndMod), makeSetter (&CP::setSampleEndMod));
            add ("SpliceSmoothing", CP::SpliceSmoothingPropertyId, channelScope, ParameterType::boolean, makeGetter (&CP::getSpliceSmoothing), makeSetter (&CP::setSpliceSmoothing), kOffOnLabels);
            add ("XfadeGroup", CP::XfadeGroupPropertyId, channelScope, ParameterType::choice, makeGetter (&CP::getXfadeGroup), makeSetter (&CP::setXfadeGroup), { "None", "A", "B", "C", "D" });
            add ("ZonesCV", CP::ZonesCVPropertyId, channelScope, ParameterType::cvInput, makeGetter (&CP::getZonesCV), makeSetter (&CP::setZonesCV));
            add ("ZonesRT", CP::ZonesRTPropertyId, channelScope, ParameterType::enumeration, makeGetter (&CP::getZonesRT), makeSetter (&CP::setZonesRT), { "Gate Rise", "Continuous", "Random", "Advance" });

            using ZP = ZoneProperties;
            const auto zoneScope { ParameterScope::zone };
            add ("LevelOffset", ZP::LevelOffsetPropertyId, zoneScope, ParameterType::real, makeGetter (&ZP::getLevelOffset), makeSetter (&ZP::setLevelOffset));
            add ("LoopLength", ZP::LoopLengthPropertyId, zoneScope, ParameterType::loopLength, makeGetter (&ZP::getLoopLength), makeSetter (&ZP::setLoopLength));
            add ("LoopStart", ZP::LoopStartPropertyId, zoneScope, ParameterType::sampleOffset, makeGetter (&ZP::getLoopStart), makeSetter (&ZP::setLoopStart));
            add ("MinVoltage", ZP::MinVoltagePropertyId, zoneScope, ParameterType::real, makeGetter (&ZP::getMinVoltage), makeSetter (&ZP::setMinVoltage));
            add ("PitchOffset", ZP::PitchOffsetPropertyId, zoneScope, ParameterType::real, makeGetter (&ZP::getPitchOffset), makeSetter (&ZP::setPitchOffset));
            add ("Sample", ZP::SamplePropertyId, zoneScope, ParameterType::text, makeGetter (&ZP::getSample), makeSetter (&ZP::setSample));
            add ("SampleStart", ZP::SampleStartPropertyId, zoneScope, ParameterType::sampleOffset, makeGetter (&ZP::getSampleStart), makeSetter (&ZP::setSampleStart));
            add ("SampleEnd", ZP::SampleEndPropertyId, zoneScope, ParameterType::sampleOffset, makeGetter (&ZP::getSampleEnd), makeSetter (&ZP::setSampleEnd));
            add ("Side", ZP::SidePropertyId, zoneScope, ParameterType::enumeration, makeGetter (&ZP::getSide), makeSetter (&ZP::setSide), { "Left", "Right" });

            ExtendedParameters::addParameters (parameterList);
            return parameterList;
        }

        juce::var loadToolTips ()
        {
            juce::XmlDocument xmlDoc { BinaryData::Assimil8orToolTips_xml };
            auto xmlElement { xmlDoc.getDocumentElement (false) };
            if (xmlElement == nullptr)
                return {};
            // the wrapper processes the escape characters in the tooltip text
            ParameterToolTipData parameterToolTipData (juce::ValueTree::fromXml (*xmlElement), ParameterToolTipData::WrapperType::owner, ParameterToolTipData::EnableCallbacks::no);
            juce::var toolTips { new juce::DynamicObject () };
            for (const auto& parameterInfo : ParameterSchema::getParameters ())
            {
                const auto section { ParameterSchema::getScopeName (parameterInfo.scope).substring (0, 1).toUpperCase () + ParameterSchema::getScopeName (parameterInfo.scope).substring (1) };
                // not every parameter has a description (ie. MidiSetup), and getToolTip asserts when one is missing
                if (! parameterToolTipData.getValueTree ().getChildWithName (section).getChildWithProperty ("name", parameterInfo.name).isValid ())
                    continue;
                const auto toolTip { parameterToolTipData.getToolTip (section, parameterInfo.name) };
                toolTips.getDynamicObject ()->setProperty (section + "." + parameterInfo.name, toolTip.replace ("\r", "; ").trim ());
            }
            return toolTips;
        }

        bool hasFixedRange (const ParameterInfo& parameterInfo)
        {
            switch (parameterInfo.type)
            {
                case ParameterType::integer:
                case ParameterType::real:
                case ParameterType::enumeration:
                case ParameterType::cvInputAndAmount:
                    return true;
                case ParameterType::boolean:
                case ParameterType::choice:
                case ParameterType::text:
                case ParameterType::cvInput:
                case ParameterType::sampleOffset:
                case ParameterType::loopLength:
                    return false;
            }
            jassertfalse;
            return false;
        }

        juce::var getRangeValue (const ParameterInfo& parameterInfo, juce::String parameterPresetType)
        {
            if (! hasFixedRange (parameterInfo))
                return {};
            const auto value { parameterInfo.getValue (ParameterSchema::getParameterPresetSection (parameterPresetType, parameterInfo.scope)) };
            // for CV assignments, the range applies to the amount
            if (parameterInfo.type == ParameterType::cvInputAndAmount)
                return value ["amount"];
            return value;
        }
    }

    namespace ParameterSchema
    {
        const std::vector<ParameterInfo>& getParameters ()
        {
            static const std::vector<ParameterInfo> parameterList { buildParameterList () };
            return parameterList;
        }

        const ParameterInfo* findParameter (ParameterScope scope, juce::String name)
        {
            for (const auto& parameterInfo : getParameters ())
                if (parameterInfo.scope == scope && parameterInfo.name.equalsIgnoreCase (name))
                    return &parameterInfo;
            return nullptr;
        }

        juce::String getScopeName (ParameterScope scope)
        {
            switch (scope)
            {
                case ParameterScope::preset: return "preset";
                case ParameterScope::channel: return "channel";
                case ParameterScope::zone: return "zone";
            }
            jassertfalse;
            return {};
        }

        std::optional<ParameterScope> getScopeFromName (juce::String scopeName)
        {
            for (const auto scope : { ParameterScope::preset, ParameterScope::channel, ParameterScope::zone })
                if (getScopeName (scope).equalsIgnoreCase (scopeName))
                    return scope;
            return {};
        }

        juce::String getTypeName (ParameterType type)
        {
            switch (type)
            {
                case ParameterType::integer: return "integer";
                case ParameterType::real: return "number";
                case ParameterType::boolean: return "boolean";
                case ParameterType::enumeration: return "enum";
                case ParameterType::choice: return "choice";
                case ParameterType::text: return "text";
                case ParameterType::cvInput: return "cvInput";
                case ParameterType::cvInputAndAmount: return "cvInputAndAmount";
                case ParameterType::sampleOffset: return "sampleOffset";
                case ParameterType::loopLength: return "loopLength";
            }
            jassertfalse;
            return {};
        }

        juce::ValueTree getParameterPresetSection (juce::String parameterPresetType, ParameterScope scope)
        {
            PresetProperties parameterPresetProperties (ParameterPresetsSingleton::getInstance ()->getParameterPresetListProperties ().getParameterPreset (parameterPresetType),
                                                        PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
            if (scope == ParameterScope::preset)
                return parameterPresetProperties.getValueTree ();
            ChannelProperties channelProperties (parameterPresetProperties.getChannelVT (0), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
            if (scope == ParameterScope::channel)
                return channelProperties.getValueTree ();
            return channelProperties.getZoneVT (0);
        }

        juce::var getDefaultValue (const ParameterInfo& parameterInfo)
        {
            return parameterInfo.getValue (getParameterPresetSection (ParameterPresetListProperties::DefaultParameterPresetType, parameterInfo.scope));
        }

        juce::var getMinimum (const ParameterInfo& parameterInfo)
        {
            if (parameterInfo.isExtended)
                return parameterInfo.minimum;
            return getRangeValue (parameterInfo, ParameterPresetListProperties::MinParameterPresetType);
        }

        juce::var getMaximum (const ParameterInfo& parameterInfo)
        {
            if (parameterInfo.isExtended)
                return parameterInfo.maximum;
            return getRangeValue (parameterInfo, ParameterPresetListProperties::MaxParameterPresetType);
        }

        juce::StringArray getAllowedCvInputs (const ParameterInfo& parameterInfo)
        {
            if (parameterInfo.type != ParameterType::cvInput && parameterInfo.type != ParameterType::cvInputAndAmount)
                return {};
            juce::StringArray cvInputs { "Off" };
            for (auto bank { parameterInfo.allowsRelativeCvInputs ? 0 : 1 }; bank <= 8; ++bank)
                for (auto input { 'A' }; input <= 'C'; ++input)
                    cvInputs.add (juce::String (bank) + juce::String::charToString (input));
            return cvInputs;
        }

        juce::String getDescription (const ParameterInfo& parameterInfo)
        {
            if (parameterInfo.isExtended)
                return parameterInfo.description;
            static const juce::var toolTips { loadToolTips () };
            const auto section { getScopeName (parameterInfo.scope).substring (0, 1).toUpperCase () + getScopeName (parameterInfo.scope).substring (1) };
            return toolTips [juce::Identifier (section + "." + parameterInfo.name)].toString ();
        }

        bool isDefaultValue (const ParameterInfo& parameterInfo, const juce::var& value)
        {
            const auto defaultValue { getDefaultValue (parameterInfo) };
            if (parameterInfo.type == ParameterType::cvInputAndAmount)
                return value ["input"] == defaultValue ["input"] && juce::exactlyEqual (static_cast<double> (value ["amount"]), static_cast<double> (defaultValue ["amount"]));
            return value == defaultValue;
        }

        juce::String formatValue (const ParameterInfo& parameterInfo, const juce::var& value)
        {
            switch (parameterInfo.type)
            {
                case ParameterType::boolean:
                case ParameterType::enumeration:
                {
                    const auto index { static_cast<int> (value) };
                    if (juce::isPositiveAndBelow (index, parameterInfo.labels.size ()))
                        return parameterInfo.labels [index];
                    return value.toString ();
                }
                case ParameterType::cvInputAndAmount:
                    return value ["input"].toString () + " " + juce::String (static_cast<double> (value ["amount"]), 2);
                case ParameterType::sampleOffset:
                case ParameterType::loopLength:
                    return value.isVoid () ? juce::String ("(not set)") : value.toString ();
                case ParameterType::integer:
                case ParameterType::real:
                case ParameterType::choice:
                case ParameterType::text:
                case ParameterType::cvInput:
                    return value.toString ();
            }
            jassertfalse;
            return value.toString ();
        }

        juce::var describe (const ParameterInfo& parameterInfo)
        {
            VarObject description;
            description.set ("name", parameterInfo.name)
                       .set ("scope", getScopeName (parameterInfo.scope))
                       .set ("type", getTypeName (parameterInfo.type))
                       .set ("firmware", parameterInfo.isExtended ? "extended" : "stock")
                       .set ("default", getDefaultValue (parameterInfo))
                       .set ("min", getMinimum (parameterInfo))
                       .set ("max", getMaximum (parameterInfo));
            if (parameterInfo.labels.size () > 0)
            {
                juce::Array<juce::var> labelList;
                for (const auto& label : parameterInfo.labels)
                    labelList.add (label);
                description.set (parameterInfo.type == ParameterType::choice ? "choices" : "labels", labelList);
            }
            if (const auto cvInputs { getAllowedCvInputs (parameterInfo) }; cvInputs.size () > 0)
            {
                juce::Array<juce::var> cvInputList;
                for (const auto& cvInput : cvInputs)
                    cvInputList.add (cvInput);
                description.set ("cvInputs", cvInputList);
            }
            description.set ("description", getDescription (parameterInfo));
            return description;
        }
    }
}
