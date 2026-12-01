#pragma once

#include "CommandResult.h"
#include "PresetEdits.h"
#include "Assimil8or/Editor/EditManager.h"

// the zone tools of the channel editor, done by the EditManager. when a channel's right side (the next channel, in
// Stereo/Right mode) uses the same sample, it changes with it
namespace Cli
{
    namespace ZoneCommands
    {
        enum class Operation
        {
            remove,    // delete a zone. the zones after it move up
            duplicate, // insert a copy of a zone before it, halfway between its neighbours' minimum voltages
            explode,   // split a zone's sample into count equal slices, one per zone, starting at the zone
            flip,      // reverse the order of count zones, starting at the zone. each position keeps its minimum voltage
            clear,     // delete every zone of the channel
            balance    // spread the used zones' minimum voltages (the Balance menu)
        };

        struct ZoneArgs
        {
            juce::File presetFile;
            Operation operation { Operation::remove };
            int channel { 0 }; // 1-8
            int zone { 0 };    // 1-8, not used by clear
            int count { 0 };   // explode and flip
            EditManager::VoltageBalanceType balanceType { EditManager::VoltageBalanceType::distributeAcross10V }; // balance
            WriteOptions writeOptions;
        };
        CommandResult run (const ZoneArgs& args);

        juce::String getCommandName (Operation operation);
    }
}
