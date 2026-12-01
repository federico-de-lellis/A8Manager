#pragma once

#include <JuceHeader.h>

// which firmware the editor is for, as chosen on the Settings' Firmware page. the extended firmware's (Tallent Edition)
// editors are shown for Extended, and for Auto when the preset has extended settings, or is on a card with the firmware's
// extension (ext-*.bin). with Stock they are hidden, and the settings are still kept when the preset is saved
namespace ExtendedFirmwareMode
{
    // as stored in GuiProperties, and as a8cli's --firmware names them
    const juce::String kAuto { "auto" };
    const juce::String kStock { "stock" };
    const juce::String kExtended { "extended" };
    const juce::StringArray kModes { kAuto, kStock, kExtended };
    const juce::StringArray kModeLabels { "Auto", "Stock", "Extended" };

    // loadedExtraLines are the preset's lines as it was loaded, so that an edit that removes them does not hide the editors
    bool showsExtendedEditors (const juce::String& mode, const juce::String& loadedExtraLines, juce::File presetFolder);
}
