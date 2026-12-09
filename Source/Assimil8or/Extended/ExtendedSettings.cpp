#include "ExtendedSettings.h"
#include "../Preset/PresetProperties.h"

using namespace ExtendedFirmware;

namespace
{
    const auto kEqNumbers { 11 };    // on, hpf, then frequency gain q for each band
    const auto kFilterNumbers { 4 }; // type, cutoff, resonance, extra
    const auto kTimeLockNumbers { 5 };
    const auto kNoZone { -1 };
    const auto kFormat1GrainChannel { -2 }; // format 1 'Grain' lines have no channel number, and are read into every channel

    int limit (int value, int low, int high)
    {
        return std::clamp (value, low, high);
    }

    void limitRoutes (ExtendedCvRoute* routes, int numRoutes)
    {
        for (auto routeIndex { 0 }; routeIndex < numRoutes; ++routeIndex)
        {
            routes [routeIndex].source = limit (routes [routeIndex].source, kCvSourceOff, kCvSourceMax);
            routes [routeIndex].amount = limit (routes [routeIndex].amount, -kCvAmountMax, kCvAmountMax);
        }
    }

    // put_eq and eq_limit in the firmware
    void limitEq (ExtendedEq& eq)
    {
        eq.hpf = eq.hpf != 0 ? limit (eq.hpf, kEqHpfMin, kEqHpfMax) : 0;
        for (auto band { 0 }; band < kEqBands; ++band)
        {
            eq.frequency [static_cast<size_t> (band)] = limit (eq.frequency [static_cast<size_t> (band)], 0, kFrequencyStepMax);
            eq.q [static_cast<size_t> (band)] = limit (eq.q [static_cast<size_t> (band)], 0, kEqQMax);
            // a band with no Q of its own is a shelf (except Mid), which allows less gain
            const auto gainMax { band == kEqBandMid || eq.q [static_cast<size_t> (band)] != 0 ? kEqGainMax : kEqShelfGainMax };
            eq.gain [static_cast<size_t> (band)] = limit (eq.gain [static_cast<size_t> (band)], -gainMax, gainMax);
        }
        limitRoutes (eq.routes.data (), kEqRoutes);
    }

    void limitFilter (ExtendedFilter& filter)
    {
        filter.type = limit (filter.type, 0, kFilterTypes - 1);
        filter.cutoff = limit (filter.cutoff, 0, kFrequencyStepMax);
        filter.resonance = limit (filter.resonance, 0, kFilterResonanceMax);
        filter.extra = limit (filter.extra, 0, kFilterExtraMax);
        filter.right = limit (filter.right, -kFrequencyStepMax, kFrequencyStepMax);
        limitRoutes (filter.routes.data (), kFilterRoutes);
    }

    void limitGrain (ExtendedGrain& grain)
    {
        for (auto field { 0 }; field < kGrainFields; ++field)
            grain.values [static_cast<size_t> (field)] = limit (grain.values [static_cast<size_t> (field)], getGrainRange (field).low, getGrainRange (field).high);
        limitRoutes (grain.routes.data (), kGrainRoutes);
    }

    void limitTimeLock (ExtendedTimeLock& timeLock)
    {
        timeLock.tempo = limit (timeLock.tempo, 0, kTimeLockTempos - 1);
        timeLock.speed = limit (timeLock.speed, kTimeLockSpeedMin, kTimeLockSpeedMax);
        timeLock.clockInput = limit (timeLock.clockInput, kCvSourceOff, kCvSourceMax);
        timeLock.pulses = limit (timeLock.pulses, 0, kTimeLockPulsesMax);
    }

    bool areRoutesDefault (const ExtendedCvRoute* routes, int numRoutes)
    {
        for (auto routeIndex { 0 }; routeIndex < numRoutes; ++routeIndex)
            if (routes [routeIndex] != ExtendedCvRoute {})
                return false;
        return true;
    }

    bool isGrainDefault (const ExtendedGrain& grain)
    {
        for (auto field { 0 }; field < kGrainFields; ++field)
            if (grain.values [static_cast<size_t> (field)] != getGrainRange (field).initial)
                return false;
        return areRoutesDefault (grain.routes.data (), kGrainRoutes);
    }

    bool isTimeLockTempoSet (const ExtendedTimeLock& timeLock)
    {
        return timeLock.tempo != 0 || timeLock.speed != 0 || timeLock.clockInput != kCvSourceOff || timeLock.pulses != 0;
    }

    // an integer, as the firmware reads one: an optional minus, then digits
    std::optional<int> getInteger (const juce::String& text)
    {
        const auto digits { text.startsWithChar ('-') ? text.substring (1) : text };
        if (digits.isEmpty () || ! digits.containsOnly ("0123456789") || digits.length () > 9)
            return {};
        return text.getIntValue ();
    }

    // a frequency in hundredths of a hertz: digits, and up to two decimals (the firmware drops any more)
    std::optional<int> getCentihertz (const juce::String& text)
    {
        const auto wholeText { text.upToFirstOccurrenceOf (".", false, false) };
        const auto whole { getInteger (wholeText) };
        const auto decimals { text.fromFirstOccurrenceOf (".", false, false) };
        if (! whole.has_value () || ! decimals.containsOnly ("0123456789") || whole.value () > kFrequencyMaxCentihertz)
            return {};
        auto fraction { 0 };
        if (decimals.isNotEmpty ())
            fraction += (decimals [0] - '0') * 10;
        if (decimals.length () > 1)
            fraction += decimals [1] - '0';
        return whole.value () * 100 + (wholeText.startsWithChar ('-') ? -fraction : fraction);
    }

    juce::String makeLine (const juce::String& key, const std::vector<juce::String>& numbers)
    {
        auto line { key + " :" };
        for (const auto& number : numbers)
            line += " " + number;
        return line;
    }

    std::vector<juce::String> getRouteNumbers (const ExtendedCvRoute* routes, int numRoutes)
    {
        std::vector<juce::String> numbers;
        for (auto routeIndex { 0 }; routeIndex < numRoutes; ++routeIndex)
        {
            numbers.emplace_back (juce::String (routes [routeIndex].source));
            numbers.emplace_back (juce::String (routes [routeIndex].amount));
        }
        return numbers;
    }

    std::vector<juce::String> getEqNumbers (const ExtendedEq& eq)
    {
        std::vector<juce::String> numbers { eq.on ? "1" : "0", juce::String (eq.hpf) };
        for (auto band { 0 }; band < kEqBands; ++band)
        {
            numbers.emplace_back (formatFrequencyStep (eq.frequency [static_cast<size_t> (band)]));
            numbers.emplace_back (juce::String (eq.gain [static_cast<size_t> (band)]));
            numbers.emplace_back (juce::String (eq.q [static_cast<size_t> (band)]));
        }
        return numbers;
    }

    std::vector<juce::String> getFilterNumbers (const ExtendedFilter& filter)
    {
        return { juce::String (filter.type), formatFrequencyStep (filter.cutoff), juce::String (filter.resonance), juce::String (filter.extra) };
    }

    // write_eq in the firmware: a channel's lines when they differ from the defaults, a zone with its own EQ always has its first
    void addEqLines (juce::StringArray& lines, const ExtendedEq& eq, int channelIndex, int zoneIndex)
    {
        const auto suffix { juce::String (channelIndex + 1) + (zoneIndex == kNoZone ? juce::String () : "Z" + juce::String (zoneIndex + 1)) };
        if (zoneIndex != kNoZone || getEqNumbers (eq) != getEqNumbers (ExtendedEq {}))
            lines.add (makeLine ("EQ" + suffix, getEqNumbers (eq)));
        if (! areRoutesDefault (eq.routes.data (), kEqRoutes))
            lines.add (makeLine ("EQCV" + suffix, getRouteNumbers (eq.routes.data (), kEqRoutes)));
    }

    void addFilterLines (juce::StringArray& lines, const ExtendedFilter& filter, int channelIndex, int zoneIndex)
    {
        const auto suffix { juce::String (channelIndex + 1) + (zoneIndex == kNoZone ? juce::String () : "Z" + juce::String (zoneIndex + 1)) };
        if (zoneIndex != kNoZone || getFilterNumbers (filter) != getFilterNumbers (ExtendedFilter {}))
            lines.add (makeLine ("FILT" + suffix, getFilterNumbers (filter)));
        if (! areRoutesDefault (filter.routes.data (), kFilterRoutes))
            lines.add (makeLine ("FILTCV" + suffix, getRouteNumbers (filter.routes.data (), kFilterRoutes)));
        if (filter.right != 0)
            lines.add (makeLine ("FILTR" + suffix, { juce::String (filter.right * kFilterRightCentsPerStep) }));
    }

    juce::StringArray getMixEffectsLines (const std::array<uint8_t, kMixEffectsBytes>& mixEffects)
    {
        juce::StringArray lines;
        for (auto lineIndex { 0 }; lineIndex < kMixEffectsBytes / kMixEffectsLineBytes; ++lineIndex)
        {
            std::vector<juce::String> numbers;
            auto anySet { false };
            for (auto byteIndex { 0 }; byteIndex < kMixEffectsLineBytes; ++byteIndex)
            {
                const auto value { mixEffects [static_cast<size_t> (lineIndex * kMixEffectsLineBytes + byteIndex)] };
                anySet = anySet || value != 0;
                numbers.emplace_back (juce::String (value));
            }
            if (anySet)
                lines.add (makeLine ("MixFX" + juce::String (lineIndex + 1), numbers));
        }
        return lines;
    }

    // the channel and zone after a key's name, ie. '3Z2' in 'EQ3Z2'. a zone is only allowed when allowZone is set
    bool getChannelAndZone (const juce::String& text, bool allowZone, int& channelIndex, int& zoneIndex)
    {
        zoneIndex = kNoZone;
        if (text.length () == 1 || (allowZone && text.length () == 3 && (text [1] == 'z' || text [1] == 'Z')))
        {
            channelIndex = text [0] - '1';
            if (text.length () == 3)
                zoneIndex = text [2] - '1';
            return juce::isPositiveAndBelow (channelIndex, kChannels) && (zoneIndex == kNoZone || juce::isPositiveAndBelow (zoneIndex, kZones));
        }
        return false;
    }
}

bool ExtendedEq::hasSameSettings (const ExtendedEq& other) const
{
    return on == other.on && hpf == other.hpf && frequency == other.frequency && gain == other.gain && q == other.q && routes == other.routes;
}

bool ExtendedFilter::hasSameSettings (const ExtendedFilter& other) const
{
    return type == other.type && cutoff == other.cutoff && resonance == other.resonance && extra == other.extra && routes == other.routes && right == other.right;
}

ExtendedGrain::ExtendedGrain ()
{
    for (auto field { 0 }; field < kGrainFields; ++field)
        values [static_cast<size_t> (field)] = getGrainRange (field).initial;
}

ExtendedSettings ExtendedSettings::fromText (const juce::String& extraLines)
{
    ExtendedSettings settings;
    auto lines { juce::StringArray::fromLines (extraLines) };
    lines.trim ();
    lines.removeEmptyStrings ();
    if (lines.isEmpty ())
        return settings;

    // without an ExtrasFormat line, the lines are format 1. a newer format than this code knows is kept as it is
    settings.format = 1;
    for (const auto& line : lines)
        if (line.upToFirstOccurrenceOf (":", false, false).trim ().equalsIgnoreCase ("ExtrasFormat"))
            settings.format = line.fromFirstOccurrenceOf (":", false, false).trim ().getIntValue ();
    if (! settings.canEdit ())
    {
        settings.originalText = lines.joinIntoString ("\n");
        settings.otherLines = lines;
        settings.problems.add ("the extra lines are in format " + juce::String (settings.format) + ", which is newer than A8Manager knows. they are kept as they are");
        return settings;
    }

    for (const auto& line : lines)
        settings.readLine (line);

    // the firmware uses the mix effects bytes as they are, and only limits them when they are edited
    if (settings.mixEffects [0] == kMixFormat)
    {
        auto isInRange = [&settings] (int offset, const MixRange& range)
        {
            const auto value { settings.mixEffects [static_cast<size_t> (offset)] };
            return value >= range.low && value <= range.high;
        };
        auto inRange { true };
        for (auto channelIndex { 0 }; channelIndex <= kChannels; ++channelIndex)
            for (auto field { 0 }; field < kMixCompFields; ++field)
                inRange = inRange && isInRange (getMixCompOffset (channelIndex, field), getMixCompRange (field));
        for (auto field { 0 }; field < kMixBusFields; ++field)
            inRange = inRange && isInRange (getMixBusOffset (field), getMixBusRange (field));
        for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
            inRange = inRange && isInRange (getMixSendOffset (channelIndex, false), { 0, 100 }) && isInRange (getMixSendOffset (channelIndex, true), { 0, 100 }) &&
                      isInRange (getMixSendPointOffset (channelIndex), { 0, 1 });
        if (! inRange)
            settings.problems.add ("the mix effects have values outside the extended firmware's ranges");
    }
    return settings;
}

void ExtendedSettings::readLine (const juce::String& line)
{
    const auto key { line.upToFirstOccurrenceOf (":", false, false).trim () };
    auto valueTokens { juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false), " \t", "") };
    valueTokens.removeEmptyStrings ();

    auto keepLine = [this, &line] (const juce::String& reason)
    {
        otherLines.add (line);
        problems.add ("'" + line + "' " + reason);
    };
    auto getNumbers = [&valueTokens] (int numNumbers, uint32_t frequencyMask) -> std::optional<std::vector<int>>
    {
        if (valueTokens.size () != numNumbers)
            return {};
        std::vector<int> numbers;
        for (auto tokenIndex { 0 }; tokenIndex < valueTokens.size (); ++tokenIndex)
        {
            const auto number { (frequencyMask & (1u << tokenIndex)) != 0 ? getCentihertz (valueTokens [tokenIndex]) : getInteger (valueTokens [tokenIndex]) };
            if (! number.has_value ())
                return {};
            numbers.emplace_back (number.value ());
        }
        return numbers;
    };
    auto readRoutes = [] (ExtendedCvRoute* routes, int numRoutes, const std::vector<int>& numbers)
    {
        for (auto routeIndex { 0 }; routeIndex < numRoutes; ++routeIndex)
            routes [routeIndex] = { numbers [static_cast<size_t> (routeIndex * 2)], numbers [static_cast<size_t> (routeIndex * 2 + 1)] };
    };
    const auto wrongNumbers { juce::String ("does not have the numbers the extended firmware reads, so it ignores the line") };
    auto reportIfLimited = [this, &line] (bool wasLimited)
    {
        if (wasLimited)
            problems.add ("'" + line + "' has values outside the extended firmware's ranges, which it reads as the nearest allowed ones");
    };
    const auto keyLower { key.toLowerCase () };

    if (keyLower == "extrasformat")
        return;

    if (keyLower.startsWith ("mixfx"))
    {
        const auto lineNumber { getInteger (key.substring (5)) };
        if (! lineNumber.has_value () || lineNumber.value () < 1 || lineNumber.value () > kMixEffectsBytes / kMixEffectsLineBytes)
            return keepLine ("is not a line the extended firmware reads");
        const auto numbers { getNumbers (kMixEffectsLineBytes, 0) };
        if (! numbers.has_value ())
            return keepLine (wrongNumbers);
        for (auto byteIndex { 0 }; byteIndex < kMixEffectsLineBytes; ++byteIndex)
            mixEffects [static_cast<size_t> ((lineNumber.value () - 1) * kMixEffectsLineBytes + byteIndex)] = static_cast<uint8_t> (limit (numbers.value () [static_cast<size_t> (byteIndex)], 0, 255));
        reportIfLimited (std::any_of (numbers.value ().begin (), numbers.value ().end (), [] (int value) { return value < 0 || value > 255; }));
        return;
    }

    if (keyLower.startsWith ("timelock"))
    {
        int channelIndex {};
        int zoneIndex {};
        if (! getChannelAndZone (key.substring (8), true, channelIndex, zoneIndex))
            return keepLine ("is not a line the extended firmware reads");
        auto& channel { channels [static_cast<size_t> (channelIndex)] };
        if (zoneIndex != kNoZone)
        {
            const auto numbers { getNumbers (1, 0) };
            if (! numbers.has_value ())
                return keepLine (wrongNumbers);
            channel.zones [static_cast<size_t> (zoneIndex)].beats = limit (numbers.value () [0], 0, kTimeLockBeatsMax);
            reportIfLimited (channel.zones [static_cast<size_t> (zoneIndex)].beats != numbers.value () [0]);
            return;
        }
        // the numbers after the first are optional
        std::optional<std::vector<int>> numbers;
        for (auto numNumbers { 1 }; numNumbers <= kTimeLockNumbers && ! numbers.has_value (); ++numNumbers)
            numbers = getNumbers (numNumbers, 0);
        if (! numbers.has_value ())
            return keepLine (wrongNumbers);
        auto timeLockNumbers { numbers.value () };
        timeLockNumbers.resize (kTimeLockNumbers, 0);
        if (numbers.value ().size () < 4)
            timeLockNumbers [3] = kCvSourceOff;
        channel.timeLock = { timeLockNumbers [0] != 0, timeLockNumbers [1], timeLockNumbers [2], timeLockNumbers [3], timeLockNumbers [4] };
        limitTimeLock (channel.timeLock);
        reportIfLimited (channel.timeLock.tempo != timeLockNumbers [1] || channel.timeLock.speed != timeLockNumbers [2] ||
                         channel.timeLock.clockInput != timeLockNumbers [3] || channel.timeLock.pulses != timeLockNumbers [4]);
        return;
    }

    // EQ, EQCV, FILT, FILTCV, FILTR, Grain, GrainCV, and format 1's Grain and GrainCV
    const auto isGrain { keyLower.startsWith ("grain") };
    const auto isFilter { keyLower.startsWith ("filt") };
    if (! isGrain && ! isFilter && ! keyLower.startsWith ("eq"))
        return keepLine ("is not a line the extended firmware reads");
    auto rest { keyLower.substring (isGrain ? 5 : isFilter ? 4 : 2) };
    const auto isCv { rest.startsWith ("cv") };
    if (isCv)
        rest = rest.substring (2);
    const auto isRight { isFilter && ! isCv && rest.startsWith ("r") };
    if (isRight)
        rest = rest.substring (1);
    int channelIndex {};
    int zoneIndex {};
    if (isGrain && rest.isEmpty ())
        channelIndex = kFormat1GrainChannel;
    else if (! getChannelAndZone (rest, ! isGrain, channelIndex, zoneIndex))
        return keepLine ("is not a line the extended firmware reads");

    if (isGrain)
    {
        const auto numbers { getNumbers (isCv ? kGrainRoutes * 2 : kGrainFields, 0) };
        if (! numbers.has_value ())
            return keepLine (wrongNumbers);
        for (auto curChannelIndex { 0 }; curChannelIndex < kChannels; ++curChannelIndex)
        {
            if (channelIndex != kFormat1GrainChannel && curChannelIndex != channelIndex)
                continue;
            auto& grain { channels [static_cast<size_t> (curChannelIndex)].grain };
            if (isCv)
            {
                readRoutes (grain.routes.data (), kGrainRoutes, numbers.value ());
            }
            else
            {
                std::copy (numbers.value ().begin (), numbers.value ().end (), grain.values.begin ());
                // in format 1, the first number is the channel that plays grains (0 for none)
                if (channelIndex == kFormat1GrainChannel)
                    grain.values [grainOn] = numbers.value () [0] == curChannelIndex + 1 ? 1 : 0;
            }
            const auto unlimitedGrain { grain };
            limitGrain (grain);
            if (curChannelIndex == std::max (channelIndex, 0))
                reportIfLimited (grain.values != unlimitedGrain.values || grain.routes != unlimitedGrain.routes);
        }
        return;
    }

    auto& channel { channels [static_cast<size_t> (channelIndex)] };
    if (isFilter)
    {
        const auto numbers { getNumbers (isRight ? 1 : isCv ? kFilterRoutes * 2 : kFilterNumbers, isRight || isCv ? 0 : 1u << 1) };
        if (! numbers.has_value ())
            return keepLine (wrongNumbers);
        auto& filter { zoneIndex == kNoZone ? channel.filter : channel.zones [static_cast<size_t> (zoneIndex)].filter };
        // a zone line gives the zone a filter of its own, starting from the defaults
        if (zoneIndex != kNoZone && ! filter.own)
            filter = { true };
        const auto& values { numbers.value () };
        auto wasLimited { false };
        if (isRight)
        {
            const auto cents { limit (values [0], -kFrequencyStepMax * kFilterRightCentsPerStep, kFrequencyStepMax * kFilterRightCentsPerStep) };
            wasLimited = cents != values [0];
            filter.right = (cents + (cents < 0 ? -kFilterRightCentsPerStep / 2 : kFilterRightCentsPerStep / 2)) / kFilterRightCentsPerStep;
        }
        else if (isCv)
        {
            readRoutes (filter.routes.data (), kFilterRoutes, values);
        }
        else
        {
            filter.type = values [0];
            filter.cutoff = getFrequencyStep (limit (values [1], 0, kFrequencyMaxCentihertz));
            filter.resonance = values [2];
            filter.extra = values [3];
            wasLimited = values [1] > kFrequencyMaxCentihertz;
        }
        const auto unlimitedFilter { filter };
        limitFilter (filter);
        reportIfLimited (wasLimited || ! filter.hasSameSettings (unlimitedFilter));
        return;
    }

    const auto numbers { getNumbers (isCv ? kEqRoutes * 2 : kEqNumbers, isCv ? 0 : (1u << 2) | (1u << 5) | (1u << 8)) };
    if (! numbers.has_value ())
        return keepLine (wrongNumbers);
    auto& eq { zoneIndex == kNoZone ? channel.eq : channel.zones [static_cast<size_t> (zoneIndex)].eq };
    // a zone line gives the zone an EQ of its own, starting from the defaults
    if (zoneIndex != kNoZone && ! eq.own)
        eq = { true };
    const auto& values { numbers.value () };
    auto wasLimited { false };
    if (isCv)
    {
        readRoutes (eq.routes.data (), kEqRoutes, values);
    }
    else
    {
        eq.on = values [0] != 0;
        eq.hpf = values [1];
        for (auto band { 0 }; band < kEqBands; ++band)
        {
            eq.frequency [static_cast<size_t> (band)] = getFrequencyStep (limit (values [static_cast<size_t> (2 + band * 3)], 0, kFrequencyMaxCentihertz));
            wasLimited = wasLimited || values [static_cast<size_t> (2 + band * 3)] > kFrequencyMaxCentihertz;
            eq.gain [static_cast<size_t> (band)] = values [static_cast<size_t> (3 + band * 3)];
            eq.q [static_cast<size_t> (band)] = values [static_cast<size_t> (4 + band * 3)];
        }
    }
    const auto unlimitedEq { eq };
    limitEq (eq);
    reportIfLimited (wasLimited || ! eq.hasSameSettings (unlimitedEq));
}

ExtendedSettings ExtendedSettings::fromPreset (juce::ValueTree presetVT)
{
    return *readFromPreset (presetVT);
}

std::shared_ptr<const ExtendedSettings> ExtendedSettings::readFromPreset (juce::ValueTree presetVT)
{
    // the settings are read for every parameter of every channel and zone, often of two presets in turn (ie. to compare
    // them), so the last few are kept
    const auto kNumKept { 4 };
    thread_local std::array<std::pair<juce::String, std::shared_ptr<const ExtendedSettings>>, kNumKept> keptSettings;
    thread_local auto nextKept { 0 };
    static const auto defaultSettings { std::make_shared<const ExtendedSettings> () };

    // read directly, as this is called for every parameter
    const auto extraLines { presetVT.getProperty (PresetProperties::ExtraLinesPropertyId).toString () };
    if (extraLines.isEmpty ())
        return defaultSettings;
    for (const auto& [text, settings] : keptSettings)
        if (settings != nullptr && text == extraLines)
            return settings;
    auto& kept { keptSettings [static_cast<size_t> (nextKept)] };
    kept = { extraLines, std::make_shared<const ExtendedSettings> (fromText (extraLines)) };
    nextKept = (nextKept + 1) % kNumKept;
    return kept.second;
}

juce::String ExtendedSettings::toText () const
{
    if (! canEdit ())
        return originalText;

    // the order of append () in the firmware's src/preset_extras.c
    juce::StringArray lines;
    for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
    {
        const auto& channel { channels [static_cast<size_t> (channelIndex)] };
        addEqLines (lines, channel.eq, channelIndex, kNoZone);
        for (auto zoneIndex { 0 }; zoneIndex < kZones; ++zoneIndex)
            if (channel.zones [static_cast<size_t> (zoneIndex)].eq.own)
                addEqLines (lines, channel.zones [static_cast<size_t> (zoneIndex)].eq, channelIndex, zoneIndex);
        addFilterLines (lines, channel.filter, channelIndex, kNoZone);
        for (auto zoneIndex { 0 }; zoneIndex < kZones; ++zoneIndex)
            if (channel.zones [static_cast<size_t> (zoneIndex)].filter.own)
                addFilterLines (lines, channel.zones [static_cast<size_t> (zoneIndex)].filter, channelIndex, zoneIndex);
    }
    for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
    {
        const auto& grain { channels [static_cast<size_t> (channelIndex)].grain };
        if (grain.values != ExtendedGrain {}.values)
        {
            std::vector<juce::String> numbers;
            for (const auto value : grain.values)
                numbers.emplace_back (juce::String (value));
            lines.add (makeLine ("Grain" + juce::String (channelIndex + 1), numbers));
        }
        if (! areRoutesDefault (grain.routes.data (), kGrainRoutes))
            lines.add (makeLine ("GrainCV" + juce::String (channelIndex + 1), getRouteNumbers (grain.routes.data (), kGrainRoutes)));
    }
    for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
    {
        const auto& channel { channels [static_cast<size_t> (channelIndex)] };
        const auto& timeLock { channel.timeLock };
        if (isTimeLockTempoSet (timeLock))
            lines.add (makeLine ("TimeLock" + juce::String (channelIndex + 1), { timeLock.on ? "1" : "0", juce::String (timeLock.tempo), juce::String (timeLock.speed),
                                                                                  juce::String (timeLock.clockInput), juce::String (timeLock.pulses) }));
        else if (timeLock.on)
            lines.add (makeLine ("TimeLock" + juce::String (channelIndex + 1), { "1" }));
        for (auto zoneIndex { 0 }; zoneIndex < kZones; ++zoneIndex)
            if (const auto beats { channel.zones [static_cast<size_t> (zoneIndex)].beats }; beats != 0)
                lines.add (makeLine ("TimeLock" + juce::String (channelIndex + 1) + "Z" + juce::String (zoneIndex + 1), { juce::String (beats) }));
    }
    lines.addArray (getMixEffectsLines (mixEffects));

    if (! lines.isEmpty ())
        lines.insert (0, "ExtrasFormat : " + juce::String (kExtrasFormat));
    lines.addArray (otherLines);
    return lines.joinIntoString ("\n");
}

void ExtendedSettings::writeToPreset (juce::ValueTree presetVT) const
{
    PresetProperties (presetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no).setExtraLines (toText (), false);
}

bool ExtendedSettings::hasChannelSettings (int channelIndex) const
{
    const auto& channel { channels [static_cast<size_t> (channelIndex)] };
    if (! channel.eq.hasSameSettings (ExtendedEq {}) || ! channel.filter.hasSameSettings (ExtendedFilter {}) || ! isGrainDefault (channel.grain) ||
        channel.timeLock.on || isTimeLockTempoSet (channel.timeLock) || hasPlaybackSettings (channelIndex))
        return true;
    for (auto zoneIndex { 0 }; zoneIndex < kZones; ++zoneIndex)
        if (hasZoneSettings (channelIndex, zoneIndex))
            return true;
    return false;
}

bool ExtendedSettings::hasZoneSettings (int channelIndex, int zoneIndex) const
{
    const auto& zone { channels [static_cast<size_t> (channelIndex)].zones [static_cast<size_t> (zoneIndex)] };
    return zone.eq.own || zone.filter.own || zone.beats != 0;
}

bool ExtendedSettings::hasMixEffects () const
{
    return std::any_of (mixEffects.begin (), mixEffects.begin () + kMixSettingsBytes, [] (uint8_t value) { return value != 0; });
}

bool ExtendedSettings::isMixFormatKnown () const
{
    return mixEffects [0] == 0 || mixEffects [0] == kMixFormat;
}

int ExtendedSettings::getMixValue (int offset) const
{
    const auto& bytes { mixEffects [0] == kMixFormat ? mixEffects : getMixDefaults () };
    return bytes [static_cast<size_t> (offset)];
}

int ExtendedSettings::getMixSignedValue (int offset) const
{
    return static_cast<int8_t> (getMixValue (offset));
}

void ExtendedSettings::setMixValue (int offset, int value)
{
    if (getMixValue (offset) == (value & 0xff))
        return;
    // mix_edit in the firmware: the first edit starts from the defaults. only the mix settings: the bytes after them (from
    // version 1.3.0, Poly and playback direction) are kept
    if (mixEffects [0] != kMixFormat)
        std::copy_n (getMixDefaults ().begin (), kMixSettingsBytes, mixEffects.begin ());
    mixEffects [static_cast<size_t> (offset)] = static_cast<uint8_t> (value & 0xff);
    if (std::equal (mixEffects.begin (), mixEffects.begin () + kMixSettingsBytes, getMixDefaults ().begin ()))
        std::fill_n (mixEffects.begin (), kMixSettingsBytes, 0);
}

int ExtendedSettings::getPoly (int channelIndex) const
{
    return mixEffects [static_cast<size_t> (getPolyOffset (channelIndex))];
}

void ExtendedSettings::setPoly (int channelIndex, int mode)
{
    mixEffects [static_cast<size_t> (getPolyOffset (channelIndex))] = static_cast<uint8_t> (limit (mode, kPolyOff, kPolyKey));
}

bool ExtendedSettings::getPingPong (int channelIndex) const
{
    return (mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex))] & kDirectionPingPong) != 0;
}

void ExtendedSettings::setPingPong (int channelIndex, bool isOn)
{
    // the flags' other bits are the firmware's own
    auto& flags { mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex))] };
    flags = static_cast<uint8_t> (isOn ? flags | kDirectionPingPong : flags & ~kDirectionPingPong);
}

int ExtendedSettings::getReverseCvSource (int channelIndex) const
{
    // the input + 4, so that 0 is Off (ext/direction.c)
    return mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex) + 1)] + kCvSourceOff;
}

void ExtendedSettings::setReverseCvSource (int channelIndex, int cvSource)
{
    mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex) + 1)] = static_cast<uint8_t> (limit (cvSource, kCvSourceOff, kCvSourceMax) - kCvSourceOff);
}

bool ExtendedSettings::hasPlaybackSettings (int channelIndex) const
{
    return getPoly (channelIndex) != kPolyOff || getPingPong (channelIndex) || getReverseCvSource (channelIndex) != kCvSourceOff;
}

bool ExtendedSettings::hasSettings () const
{
    for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
        if (hasChannelSettings (channelIndex))
            return true;
    return std::any_of (mixEffects.begin (), mixEffects.end (), [] (uint8_t value) { return value != 0; });
}

juce::String ExtendedSettings::getUncoveredText () const
{
    if (! canEdit ())
        return originalText;
    // the mix settings are compared as settings, unless they are in a format the settings do not cover, and so are Poly and
    // the playback direction (from version 1.3.0), apart from the direction flags the firmware keeps for itself
    auto uncoveredBytes { mixEffects };
    if (isMixFormatKnown ())
        std::fill_n (uncoveredBytes.begin (), kMixSettingsBytes, 0);
    for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
    {
        uncoveredBytes [static_cast<size_t> (getPolyOffset (channelIndex))] = 0;
        uncoveredBytes [static_cast<size_t> (getDirectionOffset (channelIndex))] &= static_cast<uint8_t> (~kDirectionPingPong);
        uncoveredBytes [static_cast<size_t> (getDirectionOffset (channelIndex) + 1)] = 0;
    }
    auto lines { getMixEffectsLines (uncoveredBytes) };
    lines.addArray (otherLines);
    return lines.joinIntoString ("\n");
}

juce::String ExtendedSettings::getSummary () const
{
    juce::StringArray eqChannels;
    juce::StringArray filterChannels;
    juce::StringArray grainChannels;
    juce::StringArray timeLockChannels;
    juce::StringArray playbackChannels;
    for (auto channelIndex { 0 }; channelIndex < kChannels; ++channelIndex)
    {
        const auto& channel { channels [static_cast<size_t> (channelIndex)] };
        auto zoneEq { false };
        auto zoneFilter { false };
        auto zoneBeats { false };
        for (const auto& zone : channel.zones)
        {
            zoneEq = zoneEq || zone.eq.own;
            zoneFilter = zoneFilter || zone.filter.own;
            zoneBeats = zoneBeats || zone.beats != 0;
        }
        const auto channelNumber { juce::String (channelIndex + 1) };
        if (zoneEq || ! channel.eq.hasSameSettings (ExtendedEq {}))
            eqChannels.add (channelNumber);
        if (zoneFilter || ! channel.filter.hasSameSettings (ExtendedFilter {}))
            filterChannels.add (channelNumber);
        if (! isGrainDefault (channel.grain))
            grainChannels.add (channelNumber);
        if (zoneBeats || channel.timeLock.on || isTimeLockTempoSet (channel.timeLock))
            timeLockChannels.add (channelNumber);
        if (hasPlaybackSettings (channelIndex))
            playbackChannels.add (channelNumber);
    }
    juce::StringArray parts;
    auto addPart = [&parts] (const juce::String& name, const juce::StringArray& channelNumbers)
    {
        if (! channelNumbers.isEmpty ())
            parts.add (name + " ch " + channelNumbers.joinIntoString (", "));
    };
    addPart ("EQ", eqChannels);
    addPart ("Filter", filterChannels);
    addPart ("Grain", grainChannels);
    addPart ("Time Lock", timeLockChannels);
    addPart ("Playback", playbackChannels);
    if (hasMixEffects ())
        parts.add ("Mix FX");
    return parts.joinIntoString ("; ");
}

void ExtendedSettings::copyZone (int fromChannelIndex, int fromZoneIndex, int toChannelIndex, int toZoneIndex)
{
    channels [static_cast<size_t> (toChannelIndex)].zones [static_cast<size_t> (toZoneIndex)] = channels [static_cast<size_t> (fromChannelIndex)].zones [static_cast<size_t> (fromZoneIndex)];
}

void ExtendedSettings::swapZones (int channelIndex, int firstZoneIndex, int secondZoneIndex)
{
    auto& zones { channels [static_cast<size_t> (channelIndex)].zones };
    std::swap (zones [static_cast<size_t> (firstZoneIndex)], zones [static_cast<size_t> (secondZoneIndex)]);
}

void ExtendedSettings::clearZone (int channelIndex, int zoneIndex)
{
    channels [static_cast<size_t> (channelIndex)].zones [static_cast<size_t> (zoneIndex)] = {};
}

void ExtendedSettings::takeChannelEq (int channelIndex, int zoneIndex)
{
    auto& channel { channels [static_cast<size_t> (channelIndex)] };
    auto& zoneEq { channel.zones [static_cast<size_t> (zoneIndex)].eq };
    zoneEq = channel.eq;
    zoneEq.own = true;
}

void ExtendedSettings::takeChannelFilter (int channelIndex, int zoneIndex)
{
    auto& channel { channels [static_cast<size_t> (channelIndex)] };
    auto& zoneFilter { channel.zones [static_cast<size_t> (zoneIndex)].filter };
    zoneFilter = channel.filter;
    zoneFilter.own = true;
}

namespace
{
    // the channel's part of the mix effects: its compressor, sends, send routes, and send point (mix_channel_get)
    std::vector<int> getMixChannelOffsets (int channelIndex)
    {
        std::vector<int> mixOffsets;
        for (auto field { 0 }; field < kMixCompFields; ++field)
            mixOffsets.emplace_back (getMixCompOffset (channelIndex, field));
        for (const auto isDelay : { false, true })
        {
            mixOffsets.emplace_back (getMixSendOffset (channelIndex, isDelay));
            mixOffsets.emplace_back (getMixSendRouteOffset (channelIndex, isDelay));
            mixOffsets.emplace_back (getMixSendRouteOffset (channelIndex, isDelay) + 1);
        }
        mixOffsets.emplace_back (getMixSendPointOffset (channelIndex));
        return mixOffsets;
    }
}

void ExtendedSettings::copyChannelSettings (int fromChannelIndex, int toChannelIndex)
{
    setChannelSettings (toChannelIndex, getChannelSettings (fromChannelIndex), true);
}

ExtendedChannelSettings ExtendedSettings::getChannelSettings (int channelIndex) const
{
    const auto& channel { channels [static_cast<size_t> (channelIndex)] };
    ExtendedChannelSettings channelSettings { channel.eq, channel.filter, channel.grain, channel.timeLock, {} };
    for (const auto offset : getMixChannelOffsets (channelIndex))
        channelSettings.mixValues.emplace_back (getMixValue (offset));
    // records.c channel_get: the direction and Poly bytes, as they are
    channelSettings.playbackBytes = { mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex))], mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex) + 1)],
                                      mixEffects [static_cast<size_t> (getPolyOffset (channelIndex))] };
    return channelSettings;
}

void ExtendedSettings::setChannelSettings (int channelIndex, const ExtendedChannelSettings& channelSettings, bool keepGrainOn)
{
    auto& channel { channels [static_cast<size_t> (channelIndex)] };
    const auto channelGrainOn { channel.grain.values [grainOn] };
    channel.eq = channelSettings.eq;
    channel.filter = channelSettings.filter;
    channel.grain = channelSettings.grain;
    if (keepGrainOn)
        channel.grain.values [grainOn] = channelGrainOn;
    channel.timeLock = channelSettings.timeLock;
    // mix_channel_put: values that are already the same change nothing
    const auto mixOffsets { getMixChannelOffsets (channelIndex) };
    if (channelSettings.mixValues.size () == mixOffsets.size ())
        for (size_t valueIndex { 0 }; valueIndex < mixOffsets.size (); ++valueIndex)
            setMixValue (mixOffsets [valueIndex], channelSettings.mixValues [valueIndex]);
    // records.c channel_put: the direction and Poly bytes, whatever the mix settings are
    mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex))] = channelSettings.playbackBytes [0];
    mixEffects [static_cast<size_t> (getDirectionOffset (channelIndex) + 1)] = channelSettings.playbackBytes [1];
    mixEffects [static_cast<size_t> (getPolyOffset (channelIndex))] = channelSettings.playbackBytes [2];
}

void ExtendedSettings::applyLimits ()
{
    for (auto& channel : channels)
    {
        limitEq (channel.eq);
        limitFilter (channel.filter);
        limitGrain (channel.grain);
        limitTimeLock (channel.timeLock);
        for (auto& zone : channel.zones)
        {
            limitEq (zone.eq);
            limitFilter (zone.filter);
            zone.beats = limit (zone.beats, 0, kTimeLockBeatsMax);
        }
    }
}
