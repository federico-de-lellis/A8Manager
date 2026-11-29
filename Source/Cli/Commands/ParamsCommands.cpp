#include "ParamsCommands.h"

namespace Cli
{
    namespace ParamsCommands
    {
        CommandResult list (const ListArgs& args)
        {
            juce::Array<juce::var> parameterList;
            for (const auto& parameterInfo : ParameterSchema::getParameters ())
            {
                if (args.scope.has_value () && parameterInfo.scope != args.scope.value ())
                    continue;
                if (args.name.isNotEmpty () && ! parameterInfo.name.containsIgnoreCase (args.name))
                    continue;
                parameterList.add (ParameterSchema::describe (parameterInfo));
            }
            return CommandResult::success ("params.list", VarObject ().set ("parameters", parameterList));
        }
    }
}
