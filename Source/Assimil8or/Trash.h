#pragma once

#include <JuceHeader.h>

namespace Trash
{
    // moves a file, or a folder with what is in it, to the trash (the Recycle Bin on Windows). tests replace the handler,
    // so they do not fill the real trash
    bool moveToTrash (juce::File file);
    void setHandler (std::function<bool (juce::File)> trashHandler);
}
