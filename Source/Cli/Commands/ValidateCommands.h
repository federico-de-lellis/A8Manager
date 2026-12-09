#pragma once

#include "CommandResult.h"
#include "PresetEdits.h"

namespace Cli
{
    namespace ValidateCommands
    {
        // checks a folder (a card, or a copy of one) with the application's validator checks. the result lists every
        // finding, and the macOS metadata in the folder. when errors remain, the outcome is VALIDATION_FAILED
        struct ValidateArgs
        {
            juce::File folder;
            bool fixNames { false };          // rename files and folders the Assimil8or can not use, and update presets that use renamed samples
            bool fixFormats { false };        // convert samples the Assimil8or can not play (the originals go to the trash)
            juce::File locateFolder;          // where to look for missing samples, by name. found ones are copied in
            WriteOptions writeOptions;
        };
        CommandResult validate (const ValidateArgs& args);

        // removes the files and folders macOS writes to a card (._ files, .DS_Store, .Spotlight-V100, .fseventsd, .Trashes, ...)
        struct CleanArgs
        {
            juce::File folder;
            bool preventIndexing { false }; // also add .metadata_never_index, so Spotlight leaves the card alone
            bool dryRun { false };
        };
        CommandResult cleanMacMetadata (const CleanArgs& args);
    }
}
