#include <JuceHeader.h>
#include <iostream>
#include "CliApp.h"
#include "oolib/Debug/DebugLog.h"

// the command line tool does not use the application's log file. log lines from the shared code go to stderr with --verbose
void DebugLog (juce::String moduleName, juce::String logLine)
{
    if (Cli::verboseLogging)
        std::cerr << ("[" + moduleName + "] " + logLine).toStdString () << "\n";
}

void FlushDebugLog ()
{
    std::cerr.flush ();
}
