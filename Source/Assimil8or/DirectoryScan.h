#pragma once

#include <JuceHeader.h>

namespace DirectoryScan
{
    // the folder and everything in it, in the form DirectoryValueTree gives the application (Folder and File entries
    // named by their full paths): folders first, then files, by name. hidden (dot) folders are listed, but not entered
    juce::ValueTree buildFolderTree (juce::File folder);

    // the files and folders in folder, sorted by name. unlike juce::RangedDirectoryIterator on macOS, this includes AppleDouble ._ files
    juce::Array<juce::File> listFolder (juce::File folder, int whatToLookFor);

    // files and folders macOS writes to a card: AppleDouble ._ files, .DS_Store, .Spotlight-V100, .fseventsd, .Trashes, ...
    bool isMacMetadata (juce::File file);
    // the macOS metadata in folder and its sub folders. the contents of a metadata folder are not listed separately
    juce::Array<juce::File> findMacMetadata (juce::File folder);

    // a volume that can not store extended attributes (FAT or exFAT, as on a card). macOS keeps a file's attributes
    // there in a ._ file next to it, and gives even new files an attribute (com.apple.provenance), so every file
    // written to a card gets a ._ file unless it is removed
    bool storesAttributesInAppleDoubleFiles (juce::File file);
    // removes the ._ file of a file or folder that was just written, on such a volume
    void removeAppleDoubleFile (juce::File file);
}
