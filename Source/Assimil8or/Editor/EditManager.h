#pragma once

#include <JuceHeader.h>
#include "SampleManager/SampleProperties.h"
#include "../../AppProperties.h"
#include "../Audio/AudioManager.h"
#include "../Extended/ExtendedParameterList.h"
#include "../Extended/ExtendedSettings.h"
#include "../Preset/PresetProperties.h"

class EditManager
{
public:
    EditManager ();

    void init (juce::ValueTree rootPropertiesVT, juce::ValueTree presetPropertiesVT);

    double getXfadeGroupValueByIndex (int xfadeGroupIndex);
    void setXfadeGroupValueByIndex (int xfadeGroupIndex, double value, bool doSelfCallback);
    juce::String getXfadeCvValueByIndex (int xfadeGroupIndex);
    void setXfadeCvValueByIndex (int xfadeGroupIndex, juce::String cvInput, bool doSelfCallback);

    void forChannels (std::vector<int> channelIndexList, std::function<void (juce::ValueTree)> channelCallback);
    void forZones (int channelIndex, std::vector<int> zoneIndexList, std::function<void (juce::ValueTree, juce::ValueTree)> zoneCallback);

    bool assignSamples (int channelIndex, int zoneIndex, const juce::StringArray& files);
    void clearAllZones (int channelIndex);
    // delete, duplicate and explode also apply to the zone in the stereo right channel, when this zone is linked to it
    void deleteZone (int channelIndex, int zoneIndex);
    void duplicateZone (int channelIndex, int zoneIndex);
    void explodeZone (int channelIndex, int zoneIndex, int explodeCount);
    void flipZones (int channelIndex, int zoneIndex, int flipCount);
    double clampMinVoltage (int channelIndex, int zoneIndex, double voltage);
    juce::ValueTree getChannelDefaults ();
    juce::ValueTree getZoneDefaults ();
    juce::int64 getMaxLoopStart (int channelIndex, int zoneIndex);
    int getNumUsedZones (int channelIndex);
    std::tuple<double, double> getVoltageBoundaries (int channelIndex, int zoneIndex, int topDepth);
    bool isMinVoltageInRange (int channelIndex, int zoneIndex, double voltage);
    void resetMinVoltage (int channelIndex, int zoneIndex);

    enum class VoltageBalanceType
    {
        distributeAcross5V,
        distributeAcross10V,
        distribute1vPerOct,
        distribute1vPerOctMajor
    };
    // spreads the minimum voltages of a channel's used zones (the zone tools' Balance menu)
    void balanceVoltages (int channelIndex, VoltageBalanceType balanceType);

    // the channel tools' Clone menu: copy a channel's settings, its zones, or its zones' minimum voltages to another channel
    void cloneChannelSettings (int sourceChannelIndex, int destinationChannelIndex);
    void cloneChannelZones (int sourceChannelIndex, int destinationChannelIndex);
    void cloneChannelMinVoltages (int sourceChannelIndex, int destinationChannelIndex);
    // the channel tools' Revert: a channel's settings, its extended ones too, as they are in the same channel of sourcePresetVT
    // (ie. as loaded). its zones are left as they are
    void revertChannelSettings (int channelIndex, juce::ValueTree sourcePresetVT);

    // the extended firmware's settings of a channel or zone, held by the editor's Copy and put by its Paste, as the module's
    // channel and zone copy does. Default and Revert put the defaults, or the settings in another preset (ie. as loaded)
    void copyExtendedChannelSettings (int channelIndex);
    void pasteExtendedChannelSettings (int channelIndex);
    void copyExtendedZoneSettings (int channelIndex, int zoneIndex);
    void pasteExtendedZoneSettings (int channelIndex, int zoneIndex);
    void resetExtendedChannelSettings (int channelIndex);
    void revertExtendedChannelSettings (int channelIndex, juce::ValueTree sourcePresetVT);
    // an editor's edit of one extended setting, with the firmware's limits. editing the EQ or filter of a zone that follows
    // its channel's gives the zone a copy of the channel's first, as the module does
    void setExtendedValue (const ExtendedParameterList::Parameter& parameter, int channelIndex, int zoneIndex, const juce::var& value);
    // a zone's EQ (isEq) or filter: its own, starting as a copy of its channel's, or its channel's again
    void setExtendedZoneOwn (int channelIndex, int zoneIndex, bool isEq, bool isOwn);
    // false when the preset's extended lines are in a newer layout than A8Manager knows, which is kept as it is
    bool canEditExtendedSettings ();

    // called with a title and message the user should see (ie. why samples could not be assigned). the application
    // shows them in an alert window
    std::function<void (juce::String title, juce::String message)> onUserMessage;

private:
    // returns channelIndex, followed by its stereo right channel if that channel's zone is linked to the zone (ie. has the same sample)
    std::vector<int> getLinkedChannels (int channelIndex, int zoneIndex);
    void removeEmptyZones (int channelIndex);
    void deleteZoneInChannel (int channelIndex, int zoneIndex);
    void duplicateZoneInChannel (int channelIndex, int zoneIndex);
    void explodeZoneInChannel (int channelIndex, int zoneIndex, int explodeCount);
    void flipZonesInChannel (int channelIndex, int zoneIndex, int flipCount);
    // the extended firmware's settings follow the zones and channels they belong to, as they do on the module. presets
    // without them are left as they are
    void updateExtendedSettings (std::function<void (ExtendedSettings& extendedSettings)> update);

    PresetProperties presetProperties;
    AppProperties appProperties;
    ChannelProperties defaultChannelProperties;
    ChannelProperties minChannelProperties;
    ChannelProperties maxChannelProperties;
    ZoneProperties defaultZoneProperties;
    ZoneProperties minZoneProperties;
    ZoneProperties maxZoneProperties;

    std::array<ChannelProperties, 8> channelPropertiesList;
    struct ZoneAndSampleProperties
    {
        ZoneProperties zoneProperties;
        SampleProperties sampleProperties;
    };
    std::array<std::array<ZoneAndSampleProperties, 8>, 8> zoneAndSamplePropertiesList;
    AudioManager* audioManager { nullptr };
    ExtendedChannelSettings heldExtendedChannelSettings { ExtendedSettings {}.getChannelSettings (0) };
    ExtendedZone heldExtendedZone;
};

