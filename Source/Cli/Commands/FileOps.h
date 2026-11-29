#pragma once

#include <JuceHeader.h>

namespace Cli
{
    namespace FileOps
    {
        // copies only the file's data, through streams. unlike copying with the Finder or juce::File::copyFileTo, this
        // copies no extended attributes, so macOS has nothing to write as an AppleDouble ._ file on a FAT formatted card.
        // destination must not exist. returns an error message, empty on success
        juce::String copyFileData (juce::File source, juce::File destination);
        bool haveSameContents (juce::File first, juce::File second);

        // every file the commands remove goes through here, to the trash (the Recycle Bin on Windows). tests replace the
        // handler so they do not fill the real trash
        bool moveToTrash (juce::File file);
        void setTrashHandler (std::function<bool (juce::File)> trashHandler);
    }
}
