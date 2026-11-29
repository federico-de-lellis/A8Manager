#include <JuceHeader.h>
#include <iostream>
#include "CliApp.h"
#include "Assimil8or/Preset/ParameterPresetsSingleton.h"

int main (int argc, char* argv [])
{
    // the message manager is created, but never run. the commands are synchronous
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    juce::StringArray args;
    for (auto argIndex { 1 }; argIndex < argc; ++argIndex)
        args.add (juce::CharPointer_UTF8 (argv [argIndex]));

    Cli::CliApp cliApp;
    const auto exitCode { cliApp.run (args, std::cout, std::cerr) };

    ParameterPresetsSingleton::deleteInstance ();
    return exitCode;
}
