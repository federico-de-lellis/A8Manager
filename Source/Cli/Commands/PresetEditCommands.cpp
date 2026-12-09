#include "PresetCommands.h"

namespace Cli
{
    namespace PresetCommands
    {
        CommandResult set (const SetArgs& args)
        {
            std::vector<PresetEdit> edits;
            for (const auto& [path, value] : args.values)
                edits.push_back ({ path, value, false });
            return PresetEdits::applyEdits ("preset.set", args.presetFile, edits, args.writeOptions);
        }

        CommandResult reset (const ResetArgs& args)
        {
            std::vector<PresetEdit> edits;
            for (const auto& path : args.paths)
                edits.push_back ({ path, {}, true });
            return PresetEdits::applyEdits ("preset.reset", args.presetFile, edits, args.writeOptions);
        }

        CommandResult apply (const ApplyArgs& args)
        {
            const juce::String commandName { "preset.apply" };
            std::vector<PresetEdit> edits;
            if (auto patchObject { args.patch.getDynamicObject () }; patchObject != nullptr && ! args.patch.isArray ())
            {
                for (const auto& property : patchObject->getProperties ())
                    edits.push_back ({ property.name.toString (), property.value, false });
            }
            else if (args.patch.isArray ())
            {
                for (const auto& entry : *args.patch.getArray ())
                {
                    if (! entry.isObject () || ! entry ["path"].isString ())
                        return CommandResult::failure (commandName, ErrorCode::invalidValue, "every patch entry needs a \"path\", and a \"value\" or \"default\": true",
                                                       VarObject ().set ("entry", entry));
                    const auto resetToDefault { static_cast<bool> (entry.getProperty ("default", false)) };
                    if (! resetToDefault && ! entry.hasProperty ("value"))
                        return CommandResult::failure (commandName, ErrorCode::invalidValue, "patch entry '" + entry ["path"].toString () + "' has no \"value\"",
                                                       VarObject ().set ("entry", entry));
                    edits.push_back ({ entry ["path"].toString (), entry ["value"], resetToDefault });
                }
            }
            else
            {
                return CommandResult::failure (commandName, ErrorCode::invalidValue, "the patch must be a JSON object of \"path\": value pairs, or an array of { \"path\", \"value\" } entries");
            }
            return PresetEdits::applyEdits (commandName, args.presetFile, edits, args.writeOptions);
        }

        CommandResult rename (const RenameArgs& args)
        {
            return PresetEdits::applyEdits ("preset.rename", args.presetFile, { { "Name", args.name, false } }, args.writeOptions);
        }
    }
}
