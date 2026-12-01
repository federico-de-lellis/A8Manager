#pragma once

#include <JuceHeader.h>
#include "CommandResult.h"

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

        // a volume that can not store extended attributes (FAT or exFAT, as on a card). macOS keeps a file's attributes
        // there in a ._ file next to it, and gives even new files an attribute (com.apple.provenance), so every file
        // written to a card gets a ._ file unless it is removed
        bool storesAttributesInAppleDoubleFiles (juce::File file);
        // removes the ._ file of a file or folder that was just written, on such a volume. it only holds attributes macOS
        // added, which the Assimil8or does not use. does nothing elsewhere
        void removeAppleDoubleFile (juce::File file);
        // removeAppleDoubleFile for every file a command wrote. front ends call this after each command that changed files
        void removeAppleDoubleFiles (const CommandResult& result);
    }
}
