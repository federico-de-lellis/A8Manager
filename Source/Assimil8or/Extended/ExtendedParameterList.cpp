#include "ExtendedParameterList.h"
#include "../Preset/ChannelProperties.h"

namespace ExtendedParameterList
{
    namespace
    {
        using Getter = std::function<juce::var (const ExtendedSettings&, int channelIndex, int zoneIndex)>;
        using Setter = std::function<void (ExtendedSettings&, int channelIndex, int zoneIndex, const juce::var&)>;

        template <typename Settings>
        auto& getEq (Settings& settings, Scope scope, int channelIndex, int zoneIndex)
        {
            auto& channel { settings.channels [static_cast<size_t> (channelIndex)] };
            return scope == Scope::zone ? channel.zones [static_cast<size_t> (zoneIndex)].eq : channel.eq;
        }

        template <typename Settings>
        auto& getFilter (Settings& settings, Scope scope, int channelIndex, int zoneIndex)
        {
            auto& channel { settings.channels [static_cast<size_t> (channelIndex)] };
            return scope == Scope::zone ? channel.zones [static_cast<size_t> (zoneIndex)].filter : channel.filter;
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

        const juce::StringArray kOffOnLabels { "Off", "On" };
        // the stock Loop Mode Loop (No Loop, Loop, Loop/Release)
        const auto kLoopModeLoop { 1 };
        const juce::StringArray kBandNames { "Low", "Mid", "High" };

        Page getPage (const juce::String& name)
        {
            if (name.startsWith ("Eq"))
                return Page::eq;
            if (name.startsWith ("Filter"))
                return Page::filter;
            if (name.startsWith ("Grain"))
                return Page::grain;
            if (name.startsWith ("TimeLock"))
                return Page::timeLock;
            if (name.startsWith ("Comp"))
                return Page::comp;
            if (name.startsWith ("MixComp"))
                return Page::mixComp;
            if (name == "Poly" || name == "PingPong" || name == "ReverseCv")
                return Page::playback;
            if (name.startsWith ("MixDelay"))
                return Page::delay;
            if (name.startsWith ("MixReverb") || name.startsWith ("MixChorus"))
                return Page::reverb;
            jassert (name.startsWith ("ReverbSend") || name.startsWith ("DelaySend") || name == "SendPoint");
            return Page::sends;
        }

        juce::String getSignedText (double value, int decimalPlaces)
        {
            return (value < 0.0 ? "-" : "+") + juce::String (std::abs (value), decimalPlaces);
        }

        // the number a text starts with, ignoring a unit after it
        std::optional<double> getNumber (const juce::String& text)
        {
            const auto trimmedText { text.trim () };
            if (! trimmedText.containsAnyOf ("0123456789"))
                return {};
            return trimmedText.getDoubleValue ();
        }

        bool isWord (const juce::String& text, const juce::String& word)
        {
            return text.trim ().equalsIgnoreCase (word);
        }

        // what an editor needs besides the value: its page, its steps, and the text the module shows for it
        void describeForEditors (Parameter& parameter)
        {
            const auto& name { parameter.name };
            parameter.page = getPage (name);
            if (parameter.kind == Kind::cvRoute)
                parameter.step = 0.01;

            if (name.endsWith ("Freq") || name == "FilterCutoff")
            {
                parameter.isFrequency = true;
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings&)
                {
                    return ExtendedFirmware::getFrequencyText (getFrequencyStep (value));
                };
                // kHz, as the module shows the higher frequencies: "1.2k", "1.2 kHz"
                parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings&) -> std::optional<juce::var>
                {
                    const auto number { getNumber (text) };
                    if (! number.has_value ())
                        return {};
                    return text.containsIgnoreCase ("k") ? number.value () * 1000.0 : number.value ();
                };
            }
            else if (name.endsWith ("Gain") && name.startsWith ("Eq"))
            {
                parameter.step = 0.1;
                parameter.unit = " dB";
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings&) { return getSignedText (static_cast<double> (value), 1) + " dB"; };
            }
            else if (name.endsWith ("Q") && name.startsWith ("Eq"))
            {
                const auto band { kBandNames.indexOf (name.substring (2).dropLastCharacters (1)) };
                parameter.getValueText = [band] (const juce::var& value, const ExtendedSettings&) { return ExtendedFirmware::getQText (band, static_cast<int> (value)); };
                // a Q is typed as the module shows it, 0.50 to 16.0, and is the nearest of its steps. 0, Shelf, or Auto is the band's own shape
                parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings&) -> std::optional<juce::var>
                {
                    if (isWord (text, "Shelf") || isWord (text, "Auto"))
                        return 0;
                    const auto number { getNumber (text) };
                    if (! number.has_value ())
                        return {};
                    if (number.value () <= 0.0)
                        return 0;
                    auto nearestQ { 1 };
                    for (auto q { 2 }; q <= ExtendedFirmware::kEqQMax; ++q)
                        if (std::abs (ExtendedFirmware::getQHundredths (q) - number.value () * 100.0) < std::abs (ExtendedFirmware::getQHundredths (nearestQ) - number.value () * 100.0))
                            nearestQ = q;
                    return nearestQ;
                };
            }
            else if (name == "EqHpf")
            {
                parameter.unit = " Hz";
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings&) { return static_cast<int> (value) == 0 ? juce::String ("Off") : juce::String (static_cast<int> (value)) + " Hz"; };
                parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings&) -> std::optional<juce::var>
                {
                    if (isWord (text, "Off"))
                        return 0;
                    if (const auto number { getNumber (text) }; number.has_value ())
                        return juce::roundToInt (number.value ());
                    return {};
                };
            }
            else if (name == "FilterRightOffset")
            {
                parameter.step = ExtendedFirmware::kFilterRightCentsPerStep;
                parameter.unit = " cents";
            }
            else if (parameter.page == Page::grain && parameter.kind != Kind::cvRoute && name != "GrainOn")
            {
                // in the order of ExtendedFirmware::GrainField
                const juce::StringArray grainParameterNames { "GrainOn", "GrainSize", "GrainOverlap", "GrainSpray", "GrainDetune", "GrainOctave", "GrainReverse", "GrainPan",
                                                              "GrainShape", "GrainScan", "GrainSlide", "GrainSkew" };
                const auto field { grainParameterNames.indexOf (name) };
                jassert (field > 0);
                const auto scale { field == ExtendedFirmware::grainSize || field == ExtendedFirmware::grainSlide ? 10.0 : 1.0 };
                parameter.step = 1.0 / scale;
                parameter.getValueText = [field, scale] (const juce::var& value, const ExtendedSettings&)
                {
                    return ExtendedFirmware::getGrainText (field, juce::roundToInt (static_cast<double> (value) * scale));
                };
                // the module shows the overlap in grains, ie. 4.00 for 400 %
                if (field == ExtendedFirmware::grainOverlap)
                    parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings&) -> std::optional<juce::var>
                    {
                        if (const auto number { getNumber (text) }; number.has_value ())
                            return juce::roundToInt (number.value () * 100.0);
                        return {};
                    };
            }
            else if (name == "TimeLockSpeed")
            {
                parameter.step = 0.1;
                parameter.unit = "%";
            }
            else if (name == "TimeLockClockPulses")
            {
                for (const auto pulses : ExtendedFirmware::kTimeLockPulseSteps)
                    parameter.valueSteps.add (pulses);
                // a typed number is the nearest of the module's steps
                parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings&) -> std::optional<juce::var>
                {
                    const auto number { getNumber (text) };
                    if (! number.has_value ())
                        return {};
                    auto nearestPulses { ExtendedFirmware::kTimeLockPulseSteps.front () };
                    for (const auto pulses : ExtendedFirmware::kTimeLockPulseSteps)
                        if (std::abs (pulses - number.value ()) < std::abs (nearestPulses - number.value ()))
                            nearestPulses = pulses;
                    return nearestPulses;
                };
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings&)
                {
                    const auto pulses { static_cast<int> (value) };
                    return juce::String (pulses == 0 ? ExtendedFirmware::kTimeLockPulsesDefault : pulses) + " PPQN";
                };
            }
            else if (name == "TimeLockBeats")
            {
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings&) { return static_cast<int> (value) == 0 ? juce::String ("Auto") : juce::String (static_cast<int> (value)); };
                parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings&) -> std::optional<juce::var>
                {
                    if (isWord (text, "Auto"))
                        return 0;
                    if (const auto number { getNumber (text) }; number.has_value ())
                        return juce::roundToInt (number.value ());
                    return {};
                };
            }
            else if (name.endsWith ("CompThreshold"))
            {
                parameter.unit = " dB";
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings&) { return static_cast<int> (value) == 0 ? juce::String ("0 dB") : "-" + juce::String (static_cast<int> (value)) + " dB"; };
                // shown below full scale, so -20 and 20 are the same threshold
                parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings&) -> std::optional<juce::var>
                {
                    if (const auto number { getNumber (text) }; number.has_value ())
                        return juce::roundToInt (std::abs (number.value ()));
                    return {};
                };
            }
            else if (name.endsWith ("CompGain"))
            {
                parameter.unit = " dB";
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings&) { return "+" + juce::String (static_cast<int> (value)) + " dB"; };
            }
            else if (name == "MixReverbDecay")
            {
                parameter.step = 0.1;
                parameter.getValueText = [] (const juce::var& value, const ExtendedSettings& settings)
                {
                    return ExtendedFirmware::getReverbDecayText (juce::roundToInt (static_cast<double> (value) * 10.0), settings.getMixValue (ExtendedFirmware::getMixBusOffset (ExtendedFirmware::reverbAlgo)));
                };
                // on the gated algorithms, the gate's length in ms
                parameter.getValueFromText = [] (const juce::String& text, const ExtendedSettings& settings) -> std::optional<juce::var>
                {
                    const auto number { getNumber (text) };
                    if (! number.has_value ())
                        return {};
                    if (ExtendedFirmware::isMixAlgoGated (settings.getMixValue (ExtendedFirmware::getMixBusOffset (ExtendedFirmware::reverbAlgo))))
                        return juce::roundToInt (number.value () / 5.0) / 10.0;
                    return number.value ();
                };
            }
            else if (parameter.kind == Kind::integer && (name.endsWith ("Send") || name.endsWith ("Drive") || name.endsWith ("Mix") || name.endsWith ("Damp") || name.endsWith ("Level") ||
                                                       name.endsWith ("Rate") || name.endsWith ("Depth") || name.endsWith ("Feedback")))
            {
                parameter.unit = "%";
            }
        }

        std::vector<Parameter> makeParameters ()
        {
            std::vector<Parameter> parameterList;
            auto add = [&parameterList] (juce::String name, Scope scope, Kind kind, juce::var minimum, juce::var maximum, juce::StringArray labels,
                                         juce::String description, Getter getter, Setter setter)
            {
                Parameter parameter;
                parameter.name = name;
                parameter.scope = scope;
                parameter.kind = kind;
                parameter.minimum = minimum;
                parameter.maximum = maximum;
                parameter.labels = labels;
                // the mix effects' own routes have no channel, so they can not use the channel's CV A to C
                parameter.allowsRelativeCvInputs = scope != Scope::preset;
                parameter.description = description;
                parameter.getValue = getter;
                parameter.setValue = setter;
                parameterList.emplace_back (parameter);
            };
            const auto boolean { Kind::boolean };
            const auto integer { Kind::integer };
            const auto real { Kind::real };
            const auto cvRoute { Kind::cvRoute };

            // EQ and filter, for a channel, and for a zone that has its own
            for (const auto scope : { Scope::channel, Scope::zone })
            {
                const auto isZone { scope == Scope::zone };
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
                    add (eqRouteNames [route], scope, cvRoute, -1.0, 1.0, {},
                         "the CV input that moves " + eqRouteNames [route].dropLastCharacters (2).substring (2) + ", and how much (at 1.00 a volt moves a frequency an octave, a gain 2 dB)" + zoneNote,
                         [scope, routeIndex] (const ExtendedSettings& settings, int channel, int zone) { return makeCvRouteValue (getEq (settings, scope, channel, zone).routes [routeIndex]); },
                         [scope, routeIndex] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getEq (settings, scope, channel, zone).routes [routeIndex] = getCvRoute (value); });
                }

                if (isZone)
                    add ("FilterOwn", scope, boolean, {}, {}, kOffOnLabels, "the zone has a filter of its own, set by the zone's Filter parameters, instead of the channel's",
                         [scope] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getFilter (settings, scope, channel, zone).own); },
                         [scope] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).own = static_cast<bool> (value); });
                const auto filterZoneNote { isZone ? juce::String (". only used when FilterOwn is On") : juce::String () };
                add ("FilterType", scope, Kind::enumeration, {}, {},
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
                    add (filterRouteNames [route], scope, cvRoute, -1.0, 1.0, {},
                         "the CV input that moves the filter's " + filterRouteNames [route].dropLastCharacters (2).substring (6).toLowerCase () + ", and how much" + filterZoneNote,
                         [scope, routeIndex] (const ExtendedSettings& settings, int channel, int zone) { return makeCvRouteValue (getFilter (settings, scope, channel, zone).routes [routeIndex]); },
                         [scope, routeIndex] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getFilter (settings, scope, channel, zone).routes [routeIndex] = getCvRoute (value); });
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
            const auto channelScope { Scope::channel };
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
                add (grainRouteNames [route], channelScope, cvRoute, -1.0, 1.0, {},
                     "the CV input that moves the grain " + grainRouteNames [route].dropLastCharacters (2).substring (5).toLowerCase () + ", and how much",
                     [routeIndex] (const ExtendedSettings& settings, int channel, int) { return makeCvRouteValue (getChannel (settings, channel).grain.routes [routeIndex]); },
                     [routeIndex] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).grain.routes [routeIndex] = getCvRoute (value); });
            }

            // Time Lock
            add ("TimeLockOn", channelScope, boolean, {}, {}, kOffOnLabels, "Time Lock: the channel's pitch changes without changing its loop's timing",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (getChannel (settings, channel).timeLock.on); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.on = static_cast<bool> (value); });
            add ("TimeLockTempo", channelScope, Kind::enumeration, {}, {}, { "Channel 1", "Own", "Speed", "MIDI Clock", "CV Clock" },
                 "where Time Lock's tempo comes from. Channel 1 follows channel 1's (on channel 1, it is Own)",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (getChannel (settings, channel).timeLock.tempo); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.tempo = static_cast<int> (value); });
            add ("TimeLockSpeed", channelScope, real, 25.0, 400.0, {}, "with TimeLockTempo Speed, the tempo in % of the loop's own, in steps of 0.1",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (100.0 + getChannel (settings, channel).timeLock.speed / 10.0); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.speed = juce::roundToInt ((static_cast<double> (value) - 100.0) * 10.0); });
            add ("TimeLockClockInput", channelScope, Kind::cvInput, {}, {}, {}, "with TimeLockTempo CV Clock, the CV input of the clock",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (ExtendedFirmware::getCvSourceName (getChannel (settings, channel).timeLock.clockInput)); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value)
                 {
                     getChannel (settings, channel).timeLock.clockInput = ExtendedFirmware::getCvSource (value.toString ()).value_or (ExtendedFirmware::kCvSourceOff);
                 });
            add ("TimeLockClockPulses", channelScope, integer, 0, ExtendedFirmware::kTimeLockPulsesMax, {}, "with TimeLockTempo CV Clock, the clock's pulses a beat, 1 to 96, or 0 for 4",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (getChannel (settings, channel).timeLock.pulses); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { getChannel (settings, channel).timeLock.pulses = static_cast<int> (value); });
            // playback, from version 1.3.0: Poly, and the direction (ext/voices.c, ext/direction.c)
            add ("Poly", channelScope, Kind::enumeration, {}, {}, { "Off", "On", "Key" },
                 "from firmware 1.3.0: Off plays one zone at a time, On lets the zones overlap, Key is for MIDI notes on the channel + 8 (a firmware built "
                 "without key notes plays it as Off). a Stereo/Right channel plays as its master's",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (settings.getPoly (channel)); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { settings.setPoly (channel, static_cast<int> (value)); });
            add ("PingPong", channelScope, boolean, {}, {}, kOffOnLabels,
                 "from firmware 1.3.0: the loop plays forwards, then backwards. it needs the Loop Mode Loop, which turning it on sets",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (settings.getPingPong (channel)); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value) { settings.setPingPong (channel, static_cast<bool> (value)); });
            parameterList.back ().setStockValues = [] (juce::ValueTree channelVT, const juce::var& value)
            {
                // ext/direction.c: Ping-Pong is kept only while the Loop Mode is Loop
                if (static_cast<bool> (value))
                    ChannelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no).setLoopMode (kLoopModeLoop, false);
            };
            parameterList.back ().stockParameterNames = { "LoopMode" };
            add ("ReverseCv", channelScope, Kind::cvInput, {}, {}, {},
                 "from firmware 1.3.0: the CV input that plays the channel in reverse while it is high (over 1.5 V). choosing one turns the stock Reverse off",
                 [] (const ExtendedSettings& settings, int channel, int) { return juce::var (ExtendedFirmware::getCvSourceName (settings.getReverseCvSource (channel))); },
                 [] (ExtendedSettings& settings, int channel, int, const juce::var& value)
                 {
                     settings.setReverseCvSource (channel, ExtendedFirmware::getCvSource (value.toString ()).value_or (ExtendedFirmware::kCvSourceOff));
                 });
            parameterList.back ().setStockValues = [] (juce::ValueTree channelVT, const juce::var& value)
            {
                // ext/direction.c: an input sets Reverse off, and Reverse on ends the input
                if (ExtendedFirmware::getCvSource (value.toString ()).value_or (ExtendedFirmware::kCvSourceOff) != ExtendedFirmware::kCvSourceOff)
                    ChannelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no).setReverse (false, false);
            };
            parameterList.back ().stockParameterNames = { "Reverse" };

            // the mix effects: a compressor on every channel and on the mix, reverb and delay sends, the reverb, and the delay
            using OffsetFunction = std::function<int (int channelIndex)>;
            auto addMixValue = [&add] (juce::String name, Scope scope, Kind kind, ExtendedFirmware::MixRange range, double scale, juce::StringArray labels,
                                       juce::String description, OffsetFunction getOffset)
            {
                const auto isReal { kind == Kind::real };
                add (name, scope, kind, labels.isEmpty () ? (isReal ? juce::var (range.low / scale) : juce::var (range.low)) : juce::var (),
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
            auto addMixRoute = [&add] (juce::String name, Scope scope, juce::String description, OffsetFunction getOffset)
            {
                add (name, scope, Kind::cvRoute, -1.0, 1.0, {}, description,
                     [getOffset] (const ExtendedSettings& settings, int channel, int)
                     {
                         return makeCvRouteValue ({ settings.getMixSignedValue (getOffset (channel)), settings.getMixSignedValue (getOffset (channel) + 1) });
                     },
                     [getOffset] (ExtendedSettings& settings, int channel, int, const juce::var& value)
                     {
                         const auto route { getCvRoute (value) };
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
                Kind kind;
                juce::StringArray labels;
                juce::String description;
            };
            const std::vector<CompParameter> compParameters {
                { "Ratio", Kind::enumeration, { "Off", "1.5:1", "2:1", "3:1", "4:1", "6:1", "10:1", "20:1", "Limit" }, "the compressor's ratio" },
                { "Threshold", integer, {}, "the compressor's threshold, in dB below full scale, 0 to 40" },
                { "Attack", Kind::enumeration, { "0.05 ms", "0.1 ms", "0.2 ms", "0.5 ms", "1 ms", "2 ms", "5 ms", "10 ms", "20 ms", "50 ms", "100 ms" }, "the compressor's attack" },
                { "Release", Kind::enumeration, { "20 ms", "50 ms", "100 ms", "200 ms", "500 ms", "1000 ms", "2000 ms" }, "the compressor's release" },
                { "Drive", integer, {}, "a soft clipping gain before the compressor, in %" },
                { "Gain", integer, {}, "the compressor's makeup gain, in dB, 0 to 24" },
                { "Mix", integer, {}, "the compressed part of the output, in %, for parallel compression" },
                { "Sidechain", Kind::enumeration, sidechainLabels, "what the compressor listens to: its own signal, a channel, or the Sample input" } };
            for (auto field { 0 }; field < ExtendedFirmware::kMixCompFields; ++field)
            {
                const auto& compParameter { compParameters [static_cast<size_t> (field)] };
                const auto& range { ExtendedFirmware::getMixCompRange (field) };
                addMixValue ("Comp" + compParameter.name, channelScope, compParameter.kind, range, 1.0, compParameter.labels, compParameter.description.replace ("the compressor", "the channel's compressor"),
                             [field] (int channel) { return ExtendedFirmware::getMixCompOffset (channel, field); });
                addMixValue ("MixComp" + compParameter.name, Scope::preset, compParameter.kind, range, 1.0, compParameter.labels, compParameter.description.replace ("the compressor", "the mix outputs' compressor"),
                             [field] (int) { return ExtendedFirmware::getMixCompOffset (ExtendedFirmware::kChannels, field); });
            }
            addMixValue ("ReverbSend", channelScope, integer, { 0, 100 }, 1.0, {}, "the channel's send to the reverb, in %", [] (int channel) { return ExtendedFirmware::getMixSendOffset (channel, false); });
            addMixValue ("DelaySend", channelScope, integer, { 0, 100 }, 1.0, {}, "the channel's send to the delay, in %", [] (int channel) { return ExtendedFirmware::getMixSendOffset (channel, true); });
            addMixValue ("SendPoint", channelScope, Kind::enumeration, { 0, 1 }, 1.0, { "Post", "Pre" }, "whether the sends are taken after (Post) or before (Pre) the channel's level and mute",
                         [] (int channel) { return ExtendedFirmware::getMixSendPointOffset (channel); });
            addMixRoute ("ReverbSendCv", channelScope, "the CV input that moves the channel's reverb send, and how much", [] (int channel) { return ExtendedFirmware::getMixSendRouteOffset (channel, false); });
            addMixRoute ("DelaySendCv", channelScope, "the CV input that moves the channel's delay send, and how much", [] (int channel) { return ExtendedFirmware::getMixSendRouteOffset (channel, true); });

            struct BusParameter
            {
                juce::String name;
                Kind kind;
                double scale;
                juce::StringArray labels;
                juce::String description;
            };
            const std::vector<BusParameter> busParameters {
                { "MixReverbAlgo", Kind::enumeration, 1.0, { "1 Chorus", "2 Reverb", "3 Rev Mod", "4 Cho Rev", "5 Rev+Cho", "6 Ser/Par", "7 NonLin", "8 NL Mod", "9 NL Chorus", "11 LD NL Mod" },
                  "the reverb's algorithm, modeled on the Roland DEP-5's" },
                { "MixReverbDecay", real, 10.0, {}, "the reverb's decay in seconds, 0.2 to 10, in steps of 0.1 (for the gated algorithms, the gate's length)" },
                { "MixReverbDamp", integer, 1.0, {}, "the reverb's damping, in %" },
                { "MixReverbLevel", integer, 1.0, {}, "the reverb's level, in %" },
                { "MixChorusRate", integer, 1.0, {}, "the chorus's rate, in %" },
                { "MixChorusDepth", integer, 1.0, {}, "the chorus's depth, in %" },
                { "MixDelayTime", Kind::enumeration, 1.0, { "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1" }, "the delay's time, in beats of its tempo" },
                { "MixDelayFeedback", integer, 1.0, {}, "the delay's feedback, in %, 0 to 120" },
                { "MixDelayLowCut", Kind::enumeration, 1.0, { "Off", "20 Hz", "50 Hz", "100 Hz", "200 Hz", "400 Hz", "800 Hz" }, "the low cut on every repeat of the delay" },
                { "MixDelayHighCut", Kind::enumeration, 1.0, { "1 kHz", "2 kHz", "3 kHz", "5 kHz", "8 kHz", "12 kHz", "Off" }, "the high cut on every repeat of the delay" },
                { "MixDelayLevel", integer, 1.0, {}, "the delay's level, in %" },
                { "MixDelayTempo", Kind::enumeration, 1.0, tempoLabels, "the delay's tempo: MIDI clock, a channel's Time Lock tempo, or 40 to 240 BPM" } };
            for (auto field { 0 }; field < ExtendedFirmware::kMixBusFields; ++field)
            {
                const auto& busParameter { busParameters [static_cast<size_t> (field)] };
                addMixValue (busParameter.name, Scope::preset, busParameter.kind, ExtendedFirmware::getMixBusRange (field), busParameter.scale, busParameter.labels, busParameter.description,
                             [field] (int) { return ExtendedFirmware::getMixBusOffset (field); });
            }
            const juce::StringArray busRouteNames { "MixReverbDecayCv", "MixReverbDampCv", "MixReverbLevelCv", "MixDelayTimeCv", "MixDelayFeedbackCv", "MixDelayLowCutCv",
                                                    "MixDelayHighCutCv", "MixDelayLevelCv", "MixChorusRateCv", "MixChorusDepthCv" };
            for (auto route { 0 }; route < ExtendedFirmware::kMixBusRoutes; ++route)
                addMixRoute (busRouteNames [route], Scope::preset, "the CV input that moves the " + busRouteNames [route].dropLastCharacters (2).substring (3) + " setting, and how much (at 1.00, 5 V moves it across its range)",
                             [route] (int) { return ExtendedFirmware::getMixBusRouteOffset (route); });

            add ("TimeLockBeats", Scope::zone, integer, 0, ExtendedFirmware::kTimeLockBeatsMax, {}, "the zone's loop length in beats for Time Lock, 1 to 128, or 0 for Auto",
                 [] (const ExtendedSettings& settings, int channel, int zone) { return juce::var (getChannel (settings, channel).zones [static_cast<size_t> (zone)].beats); },
                 [] (ExtendedSettings& settings, int channel, int zone, const juce::var& value) { getChannel (settings, channel).zones [static_cast<size_t> (zone)].beats = static_cast<int> (value); });
            for (auto& parameter : parameterList)
                describeForEditors (parameter);
            return parameterList;
        }
    }

    const std::vector<Parameter>& getParameters ()
    {
        static const std::vector<Parameter> parameterList { makeParameters () };
        return parameterList;
    }

    const Parameter* findParameter (Scope scope, juce::String name)
    {
        for (const auto& parameter : getParameters ())
            if (parameter.scope == scope && parameter.name.equalsIgnoreCase (name))
                return &parameter;
        return nullptr;
    }

    juce::String getText (const Parameter& parameter, const ExtendedSettings& settings, int channelIndex, int zoneIndex)
    {
        return getText (parameter, parameter.getValue (settings, channelIndex, zoneIndex), settings);
    }

    juce::String getText (const Parameter& parameter, const juce::var& value, const ExtendedSettings& settings)
    {
        if (parameter.getValueText != nullptr)
            return parameter.getValueText (value, settings);
        switch (parameter.kind)
        {
            case Kind::boolean: return parameter.labels [static_cast<bool> (value) ? 1 : 0];
            case Kind::enumeration: return parameter.labels [static_cast<int> (value)];
            case Kind::cvInput: return value.toString ();
            case Kind::cvRoute: return value ["input"].toString () + " " + getSignedText (static_cast<double> (value ["amount"]), 2);
            case Kind::integer: return juce::String (static_cast<int> (value)) + parameter.unit;
            case Kind::real: return juce::String (static_cast<double> (value), parameter.step < 0.1 ? 2 : (parameter.step < 1.0 ? 1 : 0)) + parameter.unit;
        }
        jassertfalse;
        return {};
    }

    std::optional<juce::var> getValueFromText (const Parameter& parameter, const juce::String& text, const ExtendedSettings& settings)
    {
        if (parameter.kind != Kind::integer && parameter.kind != Kind::real)
            return {};
        if (parameter.getValueFromText != nullptr)
            return parameter.getValueFromText (text, settings);
        const auto number { getNumber (text) };
        if (! number.has_value ())
            return {};
        if (parameter.kind == Kind::integer)
            return juce::roundToInt (number.value ());
        return number.value ();
    }

    juce::var makeCvRouteValue (const ExtendedCvRoute& cvRoute)
    {
        auto routeObject { new juce::DynamicObject () };
        routeObject->setProperty ("input", ExtendedFirmware::getCvSourceName (cvRoute.source));
        routeObject->setProperty ("amount", cvRoute.amount / 100.0);
        return juce::var (routeObject);
    }

    ExtendedCvRoute getCvRoute (const juce::var& value)
    {
        return { ExtendedFirmware::getCvSource (value ["input"].toString ()).value_or (ExtendedFirmware::kCvSourceOff), juce::roundToInt (static_cast<double> (value ["amount"]) * 100.0) };
    }
}
