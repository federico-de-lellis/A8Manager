#pragma once

#include "CommandResult.h"

// copies a local folder (a mirror of the card) to the card. the card is backed up first, files are copied by their data
// only (so macOS has no metadata to write as ._ files), and nothing on the card is removed unless asked for
namespace Cli
{
    namespace SyncCommands
    {
        struct SyncArgs
        {
            juce::File source;              // the local folder
            juce::File destination;         // the card (or a folder on it)
            juce::File backupFolder;        // where backups go, ~/A8Manager Backups when not set
            bool backup { true };           // copy the card's current contents to a new, dated folder in backupFolder first
            bool deleteExtra { false };     // remove files on the card that are not in the local folder (they are in the backup)
            bool cleanMacMetadata { false }; // afterwards, delete ._ files, .DS_Store, and the like from the card
            bool preventIndexing { false }; // add .metadata_never_index to the card, so Spotlight leaves it alone
            bool allowAnyDestination { false }; // the destination does not have to be under /Volumes
            bool dryRun { false };
            std::function<void (juce::String)> onProgress; // called before each file is copied, optional
        };

        // what a sync would do: the new, changed, unchanged, and extra files. nothing is changed
        CommandResult plan (const SyncArgs& args);
        // does the sync. with dryRun it is the same as plan
        CommandResult sync (const SyncArgs& args);

        juce::File getDefaultBackupFolder ();
    }
}
