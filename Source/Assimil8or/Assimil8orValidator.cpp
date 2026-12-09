#include "Assimil8orValidator.h"
#include "Assimil8orPreset.h"
#include "DirectoryScan.h"
#include "FileTypeHelpers.h"
#include "Validator/ValidatorChecks.h"
#include "Validator/ValidatorResultProperties.h"
#include "../SystemServices.h"
#include "oolib/Debug/DebugLog.h"
#include "oolib/Properties/RuntimeRootProperties.h"
#include "oolib/ValueTree/ValueTreeHelpers.h"
#include "oolib/Debug/WatchDogTimer.h"

#define LOG_VALIDATION 0
#if LOG_VALIDATION
#define LogValidation(text) juce::Logger::outputDebugString (text);
#else
#define LogValidation(text) ;
#endif

Assimil8orValidator::Assimil8orValidator () : Thread ("Assimil8orValidator")
{
    validateThread.onThreadLoop = [this] ()
    {
        WatchdogTimer timer;
        timer.start (100000);
        validateRootFolder ();
        //juce::Logger::outputDebugString ("Assimil8orValidator::thread - elapsed time: " + juce::String (timer.getElapsedTime ()));
        valdatationState = Assimil8orValidator::ValdatationState::idle;
        return false;
    };
    startThread ();
}

Assimil8orValidator::~Assimil8orValidator ()
{
    stopThread (500);
}

void Assimil8orValidator::init (juce::ValueTree rootPropertiesVT)
{
    RuntimeRootProperties runtimeRootProperties (rootPropertiesVT, RuntimeRootProperties::WrapperType::client, RuntimeRootProperties::EnableCallbacks::no);
    validatorProperties.wrap (runtimeRootProperties.getValueTree (), ValidatorProperties::WrapperType::owner, ValidatorProperties::EnableCallbacks::yes);
    // the validation threads report progress/status/results, so writes from those threads are forwarded to the message thread
    validatorProperties.setForwardOffMessageThreadWrites (true);

    SystemServices systemServices { runtimeRootProperties.getValueTree (), SystemServices::WrapperType::client, SystemServices::EnableCallbacks::yes };
    audioManager = systemServices.getAudioManager ();

    directoryDataProperties.wrap (runtimeRootProperties.getValueTree (), DirectoryDataProperties::WrapperType::client, DirectoryDataProperties::EnableCallbacks::yes);
    directoryDataProperties.onStatusChange = [this] (DirectoryDataProperties::ScanStatus status)
    {
        switch (status)
        {
            case DirectoryDataProperties::ScanStatus::empty:
            {
            }
            break;
            case DirectoryDataProperties::ScanStatus::scanning:
            {
            }
            break;
            case DirectoryDataProperties::ScanStatus::canceled:
            {
            }
            break;
            case DirectoryDataProperties::ScanStatus::done:
            {
                startValidation ();
            }
            break;
        }
    };

    validatorResultListProperties.wrap (validatorProperties.getValueTree (),
                                        ValidatorResultListProperties::WrapperType::client, ValidatorResultListProperties::EnableCallbacks::no);
    validatorResultListProperties.setForwardOffMessageThreadWrites (true);
    startValidation ();
}

void Assimil8orValidator::addResult (juce::String statusType, juce::String statusText)
{
    ValidatorResultProperties validatorResultProperties;
    validatorResultProperties.update (statusType, statusText, false);
    addResult (validatorResultProperties.getValueTree ());
}

void Assimil8orValidator::addResult (juce::ValueTree validatorResultsVT)
{
    ValidatorResultProperties validatorResultProperties (validatorResultsVT,
                                                         ValidatorResultProperties::WrapperType::client, ValidatorResultProperties::EnableCallbacks::no);
    jassert (validatorResultProperties.getType () != ValidatorResultProperties::ResultTypeNone);
    if (validatorResultProperties.getType () != ValidatorResultProperties::ResultTypeNone)
        validatorResultListProperties.addResult (validatorResultsVT);
}

void Assimil8orValidator::doIfProgressTimeElapsed (std::function<void ()> functionToDo)
{
    jassert (functionToDo != nullptr);
    if (juce::Time::currentTimeMillis () - lastScanInProgressUpdate > 250)
    {
        lastScanInProgressUpdate = juce::Time::currentTimeMillis ();
        functionToDo ();
    }
}

void Assimil8orValidator::startValidation ()
{
    LogValidation ("Assimil8orValidator::startValidation - enter");
    jassert (juce::MessageManager::existsAndIsCurrentThread ());
    ++validationGeneration;
    if (validateThread.isThreadRunning ())
    {
        valdatationState = ValdatationState::restarting;
        cancelCurrentValidation = true;
        LogValidation ("cancelCurrentValidation = true");
        LogValidation ("Assimil8orValidator::startValidation: wait for restart");
    }
    else
    {
        LogValidation ("Assimil8orValidator::startValidation: "/* + queuedFolderToScan.getFullPathName ()*/);
        valdatationState = ValdatationState::validating;
        validatorProperties.setScanStatus ("scanning", false);
    }
    LogValidation ("Assimil8orValidator::startValidation - notify");
    notify ();
    LogValidation ("Assimil8orValidator::startValidation - exit");
}

void Assimil8orValidator::reportValidationComplete (int generationOfThisRun)
{
    // this runs on the validate thread, and the scan status is what the display uses to know that a set of results is
    // final, so the check has to happen on the message thread, after any newer startValidation () has been seen.
    // without it, a superseded run reports 'idle' over the newer run's 'scanning', and because the status is then
    // already 'idle' when the newer run finishes, the display never hears about the results it produced
    ValueTreeHelpers::callOnMessageThread ([this, generationOfThisRun] ()
    {
        if (generationOfThisRun != validationGeneration)
        {
            LogValidation ("Assimil8orValidator::reportValidationComplete - superseded, not reporting");
            return;
        }
        validatorProperties.setProgressUpdate ("", false);
        validatorProperties.setScanStatus ("idle", false);
    });
}

void Assimil8orValidator::run ()
{
    while (wait (-1) && ! threadShouldExit ())
    {
        LogValidation ("Assimil8orValidator::run: state " + juce::String (static_cast<int> (valdatationState)));
        switch (valdatationState)
        {
            case Assimil8orValidator::ValdatationState::idle:
            break;
            case Assimil8orValidator::ValdatationState::validating:
            {
                LogValidation ("Assimil8orValidator::run: validating");
                cancelCurrentValidation = false;
                validateThread.startThread ();
            }
            break;
            case ValdatationState::restarting:
            {
                LogValidation ("Assimil8orValidator::run - ValdatationState::restarting");
                // TODO - probably want to do something else to not get deadlocked, ie. track time and try and catch deadlock
                //        maybe request an exit again here
                while (validateThread.isThreadRunning ());
                cancelCurrentValidation = true;
                LogValidation ("cancelCurrentValidation = true");
                valdatationState = ValdatationState::validating;
                validatorProperties.setScanStatus ("scanning", false);
                LogValidation ("Assimil8orValidator::run - ValdatationState::restarting - notify");
                notify ();
            }
            break;
            default: jassertfalse; break;
        }
    }
}

void Assimil8orValidator::validateRootFolder ()
{
    LogValidation ("Assimil8orValidator::validateRootFolder - enter");
    // the generation this run belongs to. if another validation is asked for while we are running, this run's
    // results are stale, and it must not report itself as the completed one
    const auto generationOfThisRun { validationGeneration.load () };
    validatorResultListProperties.clear ();
    lastScanInProgressUpdate = juce::Time::currentTimeMillis ();

    // this runs on the validate thread, so we work from a detached snapshot of the live tree
    const auto rootFolderSnapshotVT { ValueTreeHelpers::getMessageThreadSnapshot (directoryDataProperties.getRootFolderVT ()) };
    if (! rootFolderSnapshotVT.isValid ())
    {
        // the message thread did not service the snapshot request in time. report completion anyway, so that the
        // display does not stay stuck showing this run as still scanning
        reportValidationComplete (generationOfThisRun);
        return;
    }
    FolderProperties rootFolderProperties (rootFolderSnapshotVT, FolderProperties::WrapperType::client, FolderProperties::EnableCallbacks::no);
    auto rootFolder { juce::File (rootFolderProperties.getName ()) };
    addResult (ValidatorResultProperties::ResultTypeInfo, "Root Folder: " + rootFolder.getFileName ());

    // do one initial progress update to fill in the first one
    validatorProperties.setProgressUpdate ("Validating: " + rootFolder.getFileName (), false);
    ValidatorChecks validatorChecks (audioManager,
                                     [this] () { return shouldCancelOperation (); },
                                     [this] (juce::String entryName)
                                     {
                                         doIfProgressTimeElapsed ([this, entryName] ()
                                         {
                                             validatorProperties.setProgressUpdate ("Validating: " + entryName, false);
                                         });
                                     },
                                     [this] (juce::ValueTree validatorResultVT) { addResult (validatorResultVT); });
    // the folder is listed again here, rather than taken from the directory tree: on macOS that tree comes from
    // NSFileManager, which hides the ._ files macOS writes to a card
    validatorChecks.processFolder (DirectoryScan::buildFolderTree (rootFolder));
    reportValidationComplete (generationOfThisRun);
    LogValidation ("Assimil8orValidator::validateRootFolder - exit");
}

bool Assimil8orValidator::shouldCancelOperation ()
{
    return threadShouldExit () || cancelCurrentValidation;
}
