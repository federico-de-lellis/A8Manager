#pragma once

#include <JuceHeader.h>
#include "ExtendedFirmware.h"

// the extended firmware's settings of a preset (see ExtendedFirmware.h), read from the lines a preset keeps from the end of
// its file (PresetProperties::getExtraLines). values are the numbers the firmware writes, except frequencies, which are steps
struct ExtendedCvRoute
{
    int source { ExtendedFirmware::kCvSourceOff };
    int amount { ExtendedFirmware::kCvAmountMax };

    bool operator== (const ExtendedCvRoute& other) const { return source == other.source && amount == other.amount; }
    bool operator!= (const ExtendedCvRoute& other) const { return ! (*this == other); }
};

struct ExtendedEq
{
    bool own { false }; // for a zone: it has an EQ of its own, instead of the channel's
    bool on { false };
    int hpf { 0 };      // hertz, 0 is off
    std::array<int, ExtendedFirmware::kEqBands> frequency { ExtendedFirmware::kFrequencyStep150Hz, ExtendedFirmware::kFrequencyStep1kHz, ExtendedFirmware::kFrequencyStep10kHz };
    std::array<int, ExtendedFirmware::kEqBands> gain {};
    std::array<int, ExtendedFirmware::kEqBands> q {};
    std::array<ExtendedCvRoute, ExtendedFirmware::kEqRoutes> routes {};

    bool hasSameSettings (const ExtendedEq& other) const;
};

struct ExtendedFilter
{
    bool own { false }; // for a zone: it has a filter of its own, instead of the channel's
    int type { 0 };
    int cutoff { ExtendedFirmware::kFrequencyStep1kHz };
    int resonance { 0 };
    int extra { ExtendedFirmware::kFilterExtraDefault };
    std::array<ExtendedCvRoute, ExtendedFirmware::kFilterRoutes> routes {};
    int right { 0 }; // the right side's cutoff, as steps from this one's

    bool hasSameSettings (const ExtendedFilter& other) const;
};

struct ExtendedGrain
{
    ExtendedGrain ();
    std::array<int, ExtendedFirmware::kGrainFields> values {};
    std::array<ExtendedCvRoute, ExtendedFirmware::kGrainRoutes> routes {};
};

struct ExtendedTimeLock
{
    bool on { false };
    int tempo { 0 };
    int speed { 0 };
    int clockInput { ExtendedFirmware::kCvSourceOff };
    int pulses { 0 };
};

struct ExtendedZone
{
    ExtendedEq eq;
    ExtendedFilter filter;
    int beats { 0 };
};

struct ExtendedChannel
{
    ExtendedEq eq;
    ExtendedFilter filter;
    ExtendedGrain grain;
    ExtendedTimeLock timeLock;
    std::array<ExtendedZone, ExtendedFirmware::kZones> zones;
};

// a channel's own settings, without its zones': what the module copies with a channel, the mix effects part included
struct ExtendedChannelSettings
{
    ExtendedEq eq;
    ExtendedFilter filter;
    ExtendedGrain grain;
    ExtendedTimeLock timeLock;
    std::vector<int> mixValues; // the channel's compressor, sends, send routes, and send point, in a fixed order
    std::array<uint8_t, ExtendedFirmware::kChannelPlaybackBytes> playbackBytes {}; // the channel's playback direction and Poly
};

class ExtendedSettings
{
public:
    // reads every layout the firmware has written. lines it can not read are kept in otherLines, and problems lists why
    static ExtendedSettings fromText (const juce::String& extraLines);
    static ExtendedSettings fromPreset (juce::ValueTree presetVT);
    // for reading many values in a row: the settings of the last few presets read are kept, and shared
    static std::shared_ptr<const ExtendedSettings> readFromPreset (juce::ValueTree presetVT);

    // the lines the firmware would write for these settings, in its order, followed by otherLines. a layout newer than this
    // code knows is returned as it was read
    juce::String toText () const;
    void writeToPreset (juce::ValueTree presetVT) const;

    // the layout that was read: 1, 2, 3, or a newer one, which is kept as it is and can not be edited
    int getFormat () const { return format; }
    bool canEdit () const { return format <= ExtendedFirmware::kExtrasFormat; }
    // true when any setting differs from the firmware's defaults (other lines do not count)
    bool hasSettings () const;
    bool hasChannelSettings (int channelIndex) const;
    bool hasZoneSettings (int channelIndex, int zoneIndex) const;
    // the mix settings, not the bytes after them (from version 1.3.0, Poly and playback direction)
    bool hasMixEffects () const;
    // the mix effects as the firmware uses them: its defaults when the preset has none. a format other than kMixFormat (ie. a
    // newer one) is used as the defaults too, and is kept as text
    bool isMixFormatKnown () const;
    int getMixValue (int offset) const;       // 0 to 255
    int getMixSignedValue (int offset) const; // -128 to 127, for CV routes
    // sets a byte, starting from the defaults when the preset has none. when every setting is then a default, there are none again
    void setMixValue (int offset, int value);
    // from version 1.3.0, a channel's Poly (kPolyOff to kPolyKey), Ping-Pong, and the CV input that plays it in reverse (a CV
    // source, kCvSourceOff for none). they are in the bytes after the mix settings, which do not change with them
    int getPoly (int channelIndex) const;
    void setPoly (int channelIndex, int mode);
    bool getPingPong (int channelIndex) const;
    void setPingPong (int channelIndex, bool isOn);
    int getReverseCvSource (int channelIndex) const;
    void setReverseCvSource (int channelIndex, int cvSource);
    bool hasPlaybackSettings (int channelIndex) const;
    // the text of what the settings above do not cover, to compare: the mix effects lines and the other lines, or all of
    // the text for a layout that can not be edited
    juce::String getUncoveredText () const;
    // a short description, ie. "EQ ch 1, 3; Filter ch 2; Grain ch 5; Mix FX"
    juce::String getSummary () const;
    // applies the limits the firmware applies when it reads a preset
    void applyLimits ();

    // on the module, a zone's settings move with the zone, and a channel's with the channel (the firmware's ext/records.c)
    void copyZone (int fromChannelIndex, int fromZoneIndex, int toChannelIndex, int toZoneIndex);
    void swapZones (int channelIndex, int firstZoneIndex, int secondZoneIndex);
    void clearZone (int channelIndex, int zoneIndex);
    // on the module, editing the EQ or filter of a zone that follows its channel's gives the zone a copy of the channel's,
    // which is then edited (src/eq_panel.c, ext/filter_page.c). a zone follows its channel again when own is false
    void takeChannelEq (int channelIndex, int zoneIndex);
    void takeChannelFilter (int channelIndex, int zoneIndex);
    // the channel's EQ, filter, grain, Time Lock, and mix effects settings, but not its zones'. Grain On stays as it is, as one
    // channel plays grains
    void copyChannelSettings (int fromChannelIndex, int toChannelIndex);
    ExtendedChannelSettings getChannelSettings (int channelIndex) const;
    // keepGrainOn leaves the channel's Grain On as it is, as a channel copy on the module does
    void setChannelSettings (int channelIndex, const ExtendedChannelSettings& channelSettings, bool keepGrainOn);

    std::array<ExtendedChannel, ExtendedFirmware::kChannels> channels;
    std::array<uint8_t, ExtendedFirmware::kMixEffectsBytes> mixEffects {};
    juce::StringArray otherLines;
    juce::StringArray problems;

private:
    int format { ExtendedFirmware::kExtrasFormat };
    juce::String originalText;

    void readLine (const juce::String& line);
};
