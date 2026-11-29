#pragma once

#include "CommandResult.h"
#include "ParameterSchema.h"

namespace Cli
{
    namespace ParamsCommands
    {
        struct ListArgs
        {
            std::optional<ParameterScope> scope;
            juce::String name; // when not empty, only parameters whose name contains this (ignoring case)
        };
        CommandResult list (const ListArgs& args);
    }
}
