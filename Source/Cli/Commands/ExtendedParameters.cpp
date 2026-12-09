#include "ExtendedParameters.h"
#include "CommandResult.h"
#include "Assimil8or/Extended/ExtendedSettings.h"
#include "Assimil8or/Preset/PresetProperties.h"

namespace Cli
{
    namespace ExtendedParameters
    {
        namespace
        {
            using Getter = std::function<juce::var (const ExtendedSettings&, int channelIndex, int zoneIndex)>;
            using Setter = std::function<void (ExtendedSettings&, int channelIndex, int zoneIndex, const juce::var&)>;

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

            template <typename Settings>
            auto& getEq (Settings& settings, ParameterScope scope, int channelIndex, int zoneIndex)
            {
                auto& channel { settings.channels [static_cast<size_t> (channelIndex)] };
                return scope == ParameterScope::zone ? channel.zones [static_cast<size_t> (zoneIndex)].eq : channel.eq;
            }

            template <typename Settings>
            auto& getFilter (Settings& settings, ParameterScope scope, int channelIndex, int zoneIndex)
            {
                auto& channel { settings.channels [static_cast<size_t> (channelIndex)] };
                return scope == ParameterScope::zone ? channel.zones [static_cast<size_t> (zoneIndex)].filter : channel.filter;
            }

            template <typename Settings>
            auto& getChannel (Settings& settings, int channelIndex)
            {
                return settings.channels [static_cast<size_t> (channelIndex)];
            }

            // frequencies are shown as the firmware writes them, ie. 150 for the step at 150.35 Hz
            juce::var getFrequency (int step)
            {
                return ExtendedFirmware::formatFrequencyStep (step).getDoubleValue ();
            }

            int getFrequencyStep (const juce::var& hz)
            {
                return ExtendedFirmware::getFrequencyStep (juce::roundToInt (static_cast<double> (hz) * 100.0));
            }

            juce::var getRoute (const ExtendedCvRoute& route)
            {
                return VarObject ().set ("input", ExtendedFirmware::getCvSourceName (route.source)).set ("amount", route.amount / 100.0);
            }

            ExtendedCvRoute makeRoute (const juce::var& value)
            {
                return { ExtendedFirmware::getCvSource (value ["input"].toString ()).value_or (ExtendedFirmware::kCvSourceOff), juce::roundToInt (static_cast<double> (value ["amount"]) * 100.0) };
            }

            const juce::StringArray kOffOnLabels { "Off", "On" };
            const juce::StringArray kBandNames { "Low", "Mid", "High" };
        }

        void addParameters (std::vector<ParameterInfo>& parameterList)
        {
            auto add = [&parameterList] (juce::String name, ParameterScope scope, ParameterType type, juce::var minimum, juce::var maximum, juce::StringArray labels,
                                         juce::String description, Getter getter, Setter setter)
            {
                ParameterInfo parameterInfo;
                parameterInfo.name = name;
                parameterInfo.propertyId = PresetProperties::ExtraLinesPropertyId;
                parameterInfo.scope = scope;
                parameterInfo.type = type;
                parameterInfo.labels = labels;
                // the mix effects' own routes have no channel, so they can not use the channel's CV A to C
                parameterInfo.allowsRelativeCvInputs = scope != ParameterScope::preset;
                parameterInfo.isExtended = true;
                parameterInfo.minimum = minimum;
                parameterInfo.maximum = maximum;
                parameterInfo.description = description + " (extended firmware)";
                parameterInfo.getValue = [scope, getter] (juce::ValueTree sectionVT)
                {
                    const auto location { locate (sectionVT, scope) };
                    if (! location.presetVT.isValid ())
                        return getter (ExtendedSettings {}, location.channelIndex, location.zoneIndex);
                    return getter (*ExtendedSettings::readFromPreset (location.presetVT), location.channelIndex, location.zoneIndex);
                };
                parameterInfo.setValue = [scope, setter] (juce::ValueTree sectionVT, const juce::var& value)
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
                };
                parameterList.emplace_back (parameterInfo);
            };
            const auto boolean { ParameterType::boolean };
            const auto integer { ParameterType::integer };
            const auto real { ParameterType::real };
            const auto cvAmount { ParameterType::cvInputAndAmount };

            // EQ and filter, for a channel, and for a zone that has its own
            for (const auto scope : { ParameterScope::channel, ParameterScope::zone })
            {
                const auto isZone { scope == ParameterScope::zone };
                if (isZone)
                    add ("EqOwn", scope, boolean, {}, {}, kOffOnLabels, "the zone has an EQ of its own, set by the zone's Eq parameters, instead of the channel's",
                         [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getEq (settings, scope, channel, zone).own); },
                         [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).own = static_cast<bool> (value); });
                const auto zoneNote { isZone ? juce::String (". only used when EqOwn is On") : juce::String () };
                add ("EqOn", scope, boolean, {}, {}, kOffOnLabels, "the three band EQ and high pass filter" + zoneNote,
                     [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getEq (settings, scope, channel, zone).on); },
                     [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).on = static_cast<bool> (value); });
                add ("EqHpf", scope, integer, 0, ExtendedFirmware::kEqHpfMax, {}, "the high pass filter's frequency in Hz, 20 to 350, or 0 for off" + zoneNote,
                     [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getEq (settings, scope, channel, zone).hpf); },
                     [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).hpf = static_cast<int> (value); });
                for (auto band { 0 }; band < ExtendedFirmware::kEqBands; ++band)
                {
                    const auto bandName { kBandNames [band] };
                    const auto bandIndex { static_cast<size_t> (band) };
                    add ("Eq" + bandName + "Freq", scope, real, 20, 20000, {}, "the " + bandName + " band's frequency in Hz, in steps of 1/120 octave" + zoneNote,
                         [scope, bandIndex] (const ExtendedSettings& settings, int channel, int zone) { return getFrequency (getEq (settings, scope, channel, zone).frequency [bandIndex]); },
                         [scope, bandIndex] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).frequency [bandIndex] = getFrequencyStep (value); });
                    add ("Eq" + bandName + "Gain", scope, real, -18.0, 18.0, {},
                         "the " + bandName + " band's gain in dB, in steps of 0.1" + (band == ExtendedFirmware::kEqBandMid ? juce::String () : juce::String (". -10 to 10 as a shelf (Q 0)")) + zoneNote,
                         [scope, bandIndex] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getEq (settings, scope, channel, zone).gain [bandIndex] / 10.0); },
                         [scope, bandIndex] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).gain [bandIndex] = juce::roundToInt (static_cast<double> (value) * 10.0); });
                    add ("Eq" + bandName + "Q", scope, integer, 0, ExtendedFirmware::kEqQMax, {},
                         "the " + bandName + " band's Q, 1 to 41, or 0 for the band's own shape" + (band == ExtendedFirmware::kEqBandMid ? juce::String () : juce::String (" (a shelf)")) + zoneNote,
                         [scope, bandIndex] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getEq (settings, scope, channel, zone).q [bandIndex]); },
                         [scope, bandIndex] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).q [bandIndex] = static_cast<int> (value); });
                }
                const juce::StringArray eqRouteNames { "EqLowFreqCv", "EqLowGainCv", "EqMidFreqCv", "EqMidGainCv", "EqHighFreqCv", "EqHighGainCv", "EqHpfCv" };
                for (auto route { 0 }; route < ExtendedFirmware::kEqRoutes; ++route)
                {
                    const auto routeIndex { static_cast<size_t> (route) };
                    add (eqRouteNames [route], scope, cvAmount, -1.0, 1.0, {},
                         "the CV input that moves " + eqRouteNames [route].dropLastCharacters (2).substring (2) + ", and how much (at 1.00 a volt moves a frequency an octave, a gain 2 dB)" + zoneNote,
                         [scope, routeIndex] (const ExtendedSettings& settings, int channel, int zone) { return getRoute (getEq (settings, scope, channel, zone).routes [routeIndex]); },
                         [scope, routeIndex] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).routes [routeIndex] = makeRoute (value); });
                }

                if (isZone)
                    add ("FilterOwn", scope, boolean, {}, {}, kOffOnLabels, "the zone has a filter of its own, set by the zone's Filter parameters, instead of the channel's",
                         [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getFilter (settings, scope, channel, zone).own); },
                         [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).own = static_cast<bool> (value); });
                const auto filterZoneNote { isZone ? juce::String (". only used when FilterOwn is On") : juce::String () };
                add ("FilterType", scope, ParameterType::enumeration, {}, {},
                     { "Off", "LP 24", "LP 12", "BP 24", "BP 12", "HP 24", "HP 12", "Notch 24", "Notch 12", "Band Stop", "Dual L/BP" }, "the multimode filter's type" + filterZoneNote,
                     [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getFilter (settings, scope, channel, zone).type); },
                     [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).type = static_cast<int> (value); });
                add ("FilterCutoff", scope, real, 20, 20000, {}, "the filter's cutoff in Hz, in steps of 1/120 octave" + filterZoneNote,
                     [scope] (const ExtendedSettings& settings, int channel, int zone) { return getFrequency (getFilter (settings, scope, channel, zone).cutoff); },
                     [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).cutoff = getFrequencyStep (value); });
                add ("FilterResonance", scope, integer, 0, ExtendedFirmware::kFilterResonanceMax, {}, "the filter's resonance, 0 to 100" + filterZoneNote,
                     [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getFilter (settings, scope, channel, zone).resonance); },
                     [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).resonance = static_cast<int> (value); });
                add ("FilterExtra", scope, integer, 0, ExtendedFirmware::kFilterExtraMax, {}, "the filter type's extra setting, 0 to 100" + filterZoneNote,
                     [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getFilter (settings, scope, channel, zone).extra); },
                     [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).extra = static_cast<int> (value); });
                const juce::StringArray filterRouteNames { "FilterCutoffCv", "FilterResonanceCv", "FilterExtraCv", "FilterTypeCv" };
                for (auto route { 0 }; route < ExtendedFirmware::kFilterRoutes; ++route)
                {
                    const auto routeIndex { static_cast<size_t> (route) };
                    add (filterRouteNames [route], scope, cvAmount, -1.0, 1.0, {},
                         "the CV input that moves the filter's " + filterRouteNames [route].dropLastCharacters (2).substring (6).toLowerCase () + ", and how much" + filterZoneNote,
                         [scope, routeIndex] (const ExtendedSettings& settings, int channel, int zone) { return getRoute (getFilter (settings, scope, channel, zone).routes [routeIndex]); },
                         [scope, routeIndex] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).routes [routeIndex] = makeRoute (value); });
                }
                const auto rightCentsMax { ExtendedFirmware::kFrequencyStepMax * ExtendedFirmware::kFilterRightCentsPerStep };
                add ("FilterRightOffset", scope, integer, -rightCentsMax, rightCentsMax, {}, "on a stereo pair, the right side's cutoff in cents from the left's, in steps of 10" + filterZoneNote,
                     [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getFilter (settings, scope, channel, zone).right * ExtendedFirmware::kFilterRightCentsPerStep); },
                     [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value)
                     {
                         const auto cents { static_cast<int> (value) };
                         getFilter (settings, scope, channel, zone).right = (cents + (cents < 0 ? -5 : 5)) / ExtendedFirmware::kFilterRightCentsPerStep;
                     });
            }

            // grain mode
            const auto channelScope { ParameterScope::channel };
            struct GrainParameter
            {
                juce::String name;
                ExtendedFirmware::GrainField field;
                double scale; // the stored number for one unit, ie. 10 for tenths
                juce::String description;
            };
            const std::vector<GrainParameter> grainParameters {
                { "GrainSize", ExtendedFirmware::grainSize, 10.0, "the grains' length in ms, 0.5 to 2000, in steps of 0.1" },
                { "GrainOverlap", ExtendedFirmware::grainOverlap, 1.0, "how many grains sound at once, in %, 25 to 800" },
                { "GrainSpray", ExtendedFirmware::grainSpray, 1.0, "the random part of each grain's position, in ms, 0 to 2000" },
                { "GrainDetune", ExtendedFirmware::grainDetune, 1.0, "random detuning of each grain, in cents either way, 0 to 1200" },
                { "GrainOctave", ExtendedFirmware::grainOctave, 1.0, "the grains played an octave up, in %" },
                { "GrainReverse", ExtendedFirmware::grainReverse, 1.0, "the grains played backwards, in %" },
                { "GrainPan", ExtendedFirmware::grainPan, 1.0, "the pan spread of a stereo pair's grains, in %" },
                { "GrainShape", ExtendedFirmware::grainShape, 1.0, "the part of each grain spent fading, in %, 1 to 100" },
                { "GrainScan", ExtendedFirmware::grainScan, 1.0, "how fast the grains move through the sample, in % of the voice's speed, -400 to 400" },
                { "GrainSlide", ExtendedFirmware::grainSlide, 10.0, "an offset added to the grains' start, in % of the zone, -100 to 100, in steps of 0.1" },
                { "GrainSkew", ExtendedFirmware::grainSkew, 1.0, "the grains' envelope, -100 all release to 100 all attack" } };
            add ("GrainOn", channelScope, boolean, {}, {}, kOffOnLabels, "the channel plays its sample as grains",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (getChannel (settings, channel).grain.values [ExtendedFirmware::grainOn] != 0); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).grain.values [ExtendedFirmware::grainOn] = static_cast<bool> (value) ? 1 : 0; });
            for (const auto& grainParameter : grainParameters)
            {
                const auto field { static_cast<size_t> (grainParameter.field) };
                const auto scale { grainParameter.scale };
                const auto& range { ExtendedFirmware::getGrainRange (grainParameter.field) };
                const auto isReal { scale != 1.0 };
                add (grainParameter.name, channelScope, isReal ? real : integer, isReal ? juce::var (range.low / scale) : juce::var (range.low),
                     isReal ? juce::var (range.high / scale) : juce::var (range.high), {}, grainParameter.description,
                     [field, scale, isReal] (const ExtendedSettings& settings, int channel, int)
                     {
                         const auto value { getChannel (settings, channel).grain.values [field] };
                         return isReal ? juce::var (value / scale) : juce::var (value);
                     },
                     [field, scale] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).grain.values [field] = juce::roundToInt (static_cast<double> (value) * scale); });
            }
            const juce::StringArray grainRouteNames { "GrainSizeCv", "GrainOverlapCv", "GrainSprayCv", "GrainDetuneCv", "GrainSlideCv", "GrainScanCv", "GrainShapeCv", "GrainPanCv" };
            for (auto route { 0 }; route < ExtendedFirmware::kGrainRoutes; ++route)
            {
                const auto routeIndex { static_cast<size_t> (route) };
                add (grainRouteNames [route], channelScope, cvAmount, -1.0, 1.0, {},
                     "the CV input that moves the grain " + grainRouteNames [route].dropLastCharacters (2).substring (5).toLowerCase () + ", and how much",
                     [routeIndex] (const ExtendedSettings& settings, int channel, int) { return getRoute (getChannel (settings, channel).grain.routes [routeIndex]); },
                     [routeIndex] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).grain.routes [routeIndex] = makeRoute (value); });
            }

            // Time Lock
            add ("TimeLockOn", channelScope, boolean, {}, {}, kOffOnLabels, "Time Lock: the channel's pitch changes without changing its loop's timing",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (getChannel (settings, channel).timeLock.on); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.on = static_cast<bool> (value); });
            add ("TimeLockTempo", channelScope, ParameterType::enumeration, {}, {}, { "Channel 1", "Own", "Speed", "MIDI Clock", "CV Clock" },
                 "where Time Lock's tempo comes from. Channel 1 follows channel 1's (on channel 1, it is Own)",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (getChannel (settings, channel).timeLock.tempo); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.tempo = static_cast<int> (value); });
            add ("TimeLockSpeed", channelScope, real, 25.0, 400.0, {}, "with TimeLockTempo Speed, the tempo in % of the loop's own, in steps of 0.1",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (100.0 + getChannel (settings, channel).timeLock.speed / 10.0); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.speed = juce::roundToInt ((static_cast<double> (value) - 100.0) * 10.0); });
            add ("TimeLockClockInput", channelScope, ParameterType::cvInput, {}, {}, {}, "with TimeLockTempo CV Clock, the CV input of the clock",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (ExtendedFirmware::getCvSourceName (getChannel (settings, channel).timeLock.clockInput)); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value)
                 {
                     getChannel (settings, channel).timeLock.clockInput = ExtendedFirmware::getCvSource (value.toString ()).value_or (ExtendedFirmware::kCvSourceOff);
                 });
            add ("TimeLockClockPulses", channelScope, integer, 0, ExtendedFirmware::kTimeLockPulsesMax, {}, "with TimeLockTempo CV Clock, the clock's pulses a beat, 1 to 96, or 0 for 4",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (getChannel (settings, channel).timeLock.pulses); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.pulses = static_cast<int> (value); });
            // the mix effects: a compressor on every channel and on the mix, reverb and delay sends, the reverb, and the delay
            using OffsetFunction = std::function<int (int channelIndex)>;
            auto addMixValue = [&add] (juce::String name, ParameterScope scope, ParameterType type, ExtendedFirmware::MixRange range, double scale, juce::StringArray labels,
                                       juce::String description, OffsetFunction getOffset)
            {
                const auto isReal { type == ParameterType::real };
                add (name, scope, type, labels.isEmpty () ? (isReal ? juce::var (range.low / scale) : juce::var (range.low)) : juce::var (),
                     labels.isEmpty () ? (isReal ? juce::var (range.high / scale) : juce::var (range.high)) : juce::var (), labels, description,
                     [getOffset, isReal, scale] (const ExtendedSettings& settings, int channel, int)
                     {
                         const auto value { settings.getMixValue (getOffset (channel)) };
                         return isReal ? juce::var (value / scale) : juce::var (value);
                     },
                     [getOffset, range, scale] (ExtendedSettings& settings, int channel, int, const juce::var& value)
                     {
                         settings.setMixValue (getOffset (channel), std::clamp (juce::roundToInt (static_cast<double> (value) * scale), range.low, range.high));
                     });
            };
            auto addMixRoute = [&add] (juce::String name, ParameterScope scope, juce::String description, OffsetFunction getOffset)
            {
                add (name, scope, ParameterType::cvInputAndAmount, -1.0, 1.0, {}, description,
                     [getOffset] (const ExtendedSettings& settings, int channel, int)
                     {
                         return getRoute ({ settings.getMixSignedValue (getOffset (channel)), settings.getMixSignedValue (getOffset (channel) + 1) });
                     },
                     [getOffset] (ExtendedSettings& settings, int channel, int, const juce::var& value)
                     {
                         const auto route { makeRoute (value) };
                         settings.setMixValue (getOffset (channel), route.source);
                         settings.setMixValue (getOffset (channel) + 1, route.amount);
                     });
            };
            juce::StringArray sidechainLabels { "Self" };
            juce::StringArray tempoLabels { "MIDI Clock" };
            for (auto channel { 1 }; channel <= ExtendedFirmware::kChannels; ++channel)
            {
                sidechainLabels.add ("Channel " + juce::String (channel));
                tempoLabels.add ("Channel " + juce::String (channel));
            }
            sidechainLabels.add ("Sample Input");
            for (auto bpm { 40 }; bpm <= 240; ++bpm)
                tempoLabels.add (juce::String (bpm) + " BPM");

            struct CompParameter
            {
                juce::String name;
                ParameterType type;
                juce::StringArray labels;
                juce::String description;
            };
            const std::vector<CompParameter> compParameters {
                { "Ratio", ParameterType::enumeration, { "Off", "1.5:1", "2:1", "3:1", "4:1", "6:1", "10:1", "20:1", "Limit" }, "the compressor's ratio" },
                { "Threshold", integer, {}, "the compressor's threshold, in dB below full scale, 0 to 40" },
                { "Attack", ParameterType::enumeration, { "0.05 ms", "0.1 ms", "0.2 ms", "0.5 ms", "1 ms", "2 ms", "5 ms", "10 ms", "20 ms", "50 ms", "100 ms" }, "the compressor's attack" },
                { "Release", ParameterType::enumeration, { "20 ms", "50 ms", "100 ms", "200 ms", "500 ms", "1000 ms", "2000 ms" }, "the compressor's release" },
                { "Drive", integer, {}, "a soft clipping gain before the compressor, in %" },
                { "Gain", integer, {}, "the compressor's makeup gain, in dB, 0 to 24" },
                { "Mix", integer, {}, "the compressed part of the output, in %, for parallel compression" },
                { "Sidechain", ParameterType::enumeration, sidechainLabels, "what the compressor listens to: its own signal, a channel, or the Sample input" } };
            for (auto field { 0 }; field < ExtendedFirmware::kMixCompFields; ++field)
            {
                const auto& compParameter { compParameters [static_cast<size_t> (field)] };
                const auto& range { ExtendedFirmware::getMixCompRange (field) };
                addMixValue ("Comp" + compParameter.name, channelScope, compParameter.type, range, 1.0, compParameter.labels, compParameter.description.replace ("the compressor", "the channel's compressor"),
                             [field] (int channel) { return ExtendedFirmware::getMixCompOffset (channel, field); });
                addMixValue ("MixComp" + compParameter.name, ParameterScope::preset, compParameter.type, range, 1.0, compParameter.labels, compParameter.description.replace ("the compressor", "the mix outputs' compressor"),
                             [field] (int) { return ExtendedFirmware::getMixCompOffset (ExtendedFirmware::kChannels, field); });
            }
            addMixValue ("ReverbSend", channelScope, integer, { 0, 100 }, 1.0, {}, "the channel's send to the reverb, in %", [] (int channel) { return ExtendedFirmware::getMixSendOffset (channel, false); });
            addMixValue ("DelaySend", channelScope, integer, { 0, 100 }, 1.0, {}, "the channel's send to the delay, in %", [] (int channel) { return ExtendedFirmware::getMixSendOffset (channel, true); });
            addMixValue ("SendPoint", channelScope, ParameterType::enumeration, { 0, 1 }, 1.0, { "Post", "Pre" }, "whether the sends are taken after (Post) or before (Pre) the channel's level and mute",
                         [] (int channel) { return ExtendedFirmware::getMixSendPointOffset (channel); });
            addMixRoute ("ReverbSendCv", channelScope, "the CV input that moves the channel's reverb send, and how much", [] (int channel) { return ExtendedFirmware::getMixSendRouteOffset (channel, false); });
            addMixRoute ("DelaySendCv", channelScope, "the CV input that moves the channel's delay send, and how much", [] (int channel) { return ExtendedFirmware::getMixSendRouteOffset (channel, true); });

            struct BusParameter
            {
                juce::String name;
                ParameterType type;
                double scale;
                juce::StringArray labels;
                juce::String description;
            };
            const std::vector<BusParameter> busParameters {
                { "MixReverbAlgo", ParameterType::enumeration, 1.0, { "1 Chorus", "2 Reverb", "3 Rev Mod", "4 Cho Rev", "5 Rev+Cho", "6 Ser/Par", "7 NonLin", "8 NL Mod", "9 NL Chorus", "11 LD NL Mod" },
                  "the reverb's algorithm, modeled on the Roland DEP-5's" },
                { "MixReverbDecay", real, 10.0, {}, "the reverb's decay in seconds, 0.2 to 10, in steps of 0.1 (for the gated algorithms, the gate's length)" },
                { "MixReverbDamp", integer, 1.0, {}, "the reverb's damping, in %" },
                { "MixReverbLevel", integer, 1.0, {}, "the reverb's level, in %" },
                { "MixChorusRate", integer, 1.0, {}, "the chorus's rate, in %" },
                { "MixChorusDepth", integer, 1.0, {}, "the chorus's depth, in %" },
                { "MixDelayTime", ParameterType::enumeration, 1.0, { "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1" }, "the delay's time, in beats of its tempo" },
                { "MixDelayFeedback", integer, 1.0, {}, "the delay's feedback, in %, 0 to 120" },
                { "MixDelayLowCut", ParameterType::enumeration, 1.0, { "Off", "20 Hz", "50 Hz", "100 Hz", "200 Hz", "400 Hz", "800 Hz" }, "the low cut on every repeat of the delay" },
                { "MixDelayHighCut", ParameterType::enumeration, 1.0, { "1 kHz", "2 kHz", "3 kHz", "5 kHz", "8 kHz", "12 kHz", "Off" }, "the high cut on every repeat of the delay" },
                { "MixDelayLevel", integer, 1.0, {}, "the delay's level, in %" },
                { "MixDelayTempo", ParameterType::enumeration, 1.0, tempoLabels, "the delay's tempo: MIDI clock, a channel's Time Lock tempo, or 40 to 240 BPM" } };
            for (auto field { 0 }; field < ExtendedFirmware::kMixBusFields; ++field)
            {
                const auto& busParameter { busParameters [static_cast<size_t> (field)] };
                addMixValue (busParameter.name, ParameterScope::preset, busParameter.type, ExtendedFirmware::getMixBusRange (field), busParameter.scale, busParameter.labels, busParameter.description,
                             [field] (int) { return ExtendedFirmware::getMixBusOffset (field); });
            }
            const juce::StringArray busRouteNames { "MixReverbDecayCv", "MixReverbDampCv", "MixReverbLevelCv", "MixDelayTimeCv", "MixDelayFeedbackCv", "MixDelayLowCutCv",
                                                    "MixDelayHighCutCv", "MixDelayLevelCv", "MixChorusRateCv", "MixChorusDepthCv" };
            for (auto route { 0 }; route < ExtendedFirmware::kMixBusRoutes; ++route)
                addMixRoute (busRouteNames [route], ParameterScope::preset, "the CV input that moves the " + busRouteNames [route].dropLastCharacters (2).substring (3) + " setting, and how much (at 1.00, 5 V moves it across its range)",
                             [route] (int) { return ExtendedFirmware::getMixBusRouteOffset (route); });

            add ("TimeLockBeats", ParameterScope::zone, integer, 0, ExtendedFirmware::kTimeLockBeatsMax, {}, "the zone's loop length in beats for Time Lock, 1 to 128, or 0 for Auto",
                 [] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getChannel (settings, channel).zones [static_cast<size_t> (zone)].beats); },
                 [] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getChannel (settings, channel).zones [static_cast<size_t> (zone)].beats = static_cast<int> (value); });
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
