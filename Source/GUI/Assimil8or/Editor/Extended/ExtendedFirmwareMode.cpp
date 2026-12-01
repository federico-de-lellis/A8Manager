#include "ExtendedFirmwareMode.h"
#include "../../../../Assimil8or/Extended/ExtendedFirmware.h"

namespace ExtendedFirmwareMode
{
    bool showsExtendedEditors (const juce::String& mode, const juce::String& loadedExtraLines, juce::File presetFolder)
    {
        if (mode == kExtended)
            return true;
        if (mode == kStock)
            return false;
        return loadedExtraLines.isNotEmpty () || (presetFolder != juce::File () && ExtendedFirmware::isExtensionInstalled (presetFolder));
    }
}
