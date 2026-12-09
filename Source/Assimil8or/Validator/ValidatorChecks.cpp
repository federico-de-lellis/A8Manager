#include "ValidatorChecks.h"
#include "../Assimil8orPreset.h"
#include "../DirectoryScan.h"
#include "../Extended/ExtendedSettings.h"
#include "../FileTypeHelpers.h"
#include "oolib/Debug/DebugLog.h"
#include "oolib/Directory/DirectoryDataProperties.h"
#include "oolib/ValueTree/ValueTreeHelpers.h"

#define LOG_VALIDATION 0
#if LOG_VALIDATION
#define LogValidation(text) juce::Logger::outputDebugString (text);
#else
#define LogValidation(text) ;
#endif

const double oneK { 1024.0f };
const double oneMB { oneK * oneK };
const double oneGB { oneMB * oneK };
const auto maxMemory { static_cast<int> (422 * oneMB) };
const auto maxPresets { 199 };
const auto bytesPerSampleInAssimMemory { 4 };

static juce::String getMemorySizeString (uint64_t memoryUsage)
{
    auto formatString = [] (double usage, juce::String postFix)
    {
        return (juce::exactlyEqual (usage, 0.0) ? "0" : juce::String (usage, 2).trimCharactersAtEnd ("0.")) + postFix;
    };
    if (memoryUsage >= oneGB)
        return formatString (static_cast<float> (memoryUsage) / oneGB, "GB");
    else if (memoryUsage >= oneMB)
        return formatString (static_cast<float> (memoryUsage) / oneMB, "MB");
    else if (memoryUsage >= oneK)
        return formatString (static_cast<float> (memoryUsage) / oneK, "k");
    else
        return formatString (static_cast<float> (memoryUsage), " bytes");
}

ValidatorChecks::ValidatorChecks (AudioManager* theAudioManager, std::function<bool ()> theShouldCancel, std::function<void (juce::String entryName)> theOnProgress,
                                  std::function<void (juce::ValueTree validatorResultVT)> theOnResult)
    : audioManager (theAudioManager), shouldCancel (theShouldCancel), onProgress (theOnProgress), onResult (theOnResult)
{
    jassert (audioManager != nullptr && onProgress != nullptr && onResult != nullptr);
}

void ValidatorChecks::addResult (juce::String statusType, juce::String statusText)
{
    ValidatorResultProperties validatorResultProperties;
    validatorResultProperties.update (statusType, statusText, false);
    addResult (validatorResultProperties.getValueTree ());
}

void ValidatorChecks::addResult (juce::ValueTree validatorResultsVT)
{
    onResult (validatorResultsVT);
}

void ValidatorChecks::processFolder (juce::ValueTree folderVT)
{
    // iterate over file system
    // for directories
    //      report if name over 31 characters
    //      (TODO) report if folder is 2 or more deep in hierarchy
    // for preset files (to be done when the preset file is fully defined)
    //      report if channels * samples * 4 > Assimil8or memory
    //      (TODO) validate preset file data (really only important if it has been edited)
    // for audio files
    //      report if name over 47 characters
    //      report if it does not match supported formats
    // report any other files as unused by assimil8or
    jassert (FolderProperties::isFolderVT (folderVT));
    uint64_t totalSizeOfRamRequiredAllAudioFiles {};
    int numberOfPresets {};
    std::map<juce::String, uint64_t> allPresetsSampleList;
    for (auto childIndex { 0 }; childIndex < folderVT.getNumChildren (); ++childIndex)
    {
        auto folderEntryVT { folderVT.getChild (childIndex) };

        if (shouldCancelOperation ())
            break;

        const auto curEntry { juce::File (folderEntryVT.getProperty ("name")) };
        onProgress (curEntry.getFileName ());
        if (curEntry.isDirectory ())
        {
            ValidatorResultProperties validatorResultProperties;
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "Folder: " + curEntry.getFileName (), false);
            validateFolder (curEntry, validatorResultProperties.getValueTree ());
            addResult (validatorResultProperties.getValueTree ());
            processFolder (folderEntryVT);
        }
        else // curEntry is a file
        {
            ValidatorResultProperties validatorResultProperties;
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "File: " + curEntry.getFileName (), false);
            validatorResultProperties.getValueTree ().setProperty ("fullFileName", curEntry.getFullPathName (), nullptr);
            const auto [ramRequired, presetUpdate] { validateFile (curEntry, validatorResultProperties.getValueTree ()) };
            totalSizeOfRamRequiredAllAudioFiles += ramRequired;
            if (presetUpdate.has_value ())
                ++numberOfPresets;
            allPresetsSampleList.merge (presetUpdate.value_or (std::map<juce::String, uint64_t> ()));
            addResult (validatorResultProperties.getValueTree ());
        }
    }
    const auto folderName { juce::File (folderVT.getProperty ("name")).getFileName () };
    auto totalSizeOfRamRequiredPresets = [&allPresetsSampleList] ()
    {
        uint64_t total { 0 };
        for (const auto& pair : allPresetsSampleList)
            total += pair.second;
        return total;
    } ();
    addResult ("info", "Total RAM Usage for Presets in`" + folderName + "': " + getMemorySizeString (totalSizeOfRamRequiredPresets));
    addResult ("info", "Total RAM Usage for all audio files in `" + folderName + "': " + getMemorySizeString (totalSizeOfRamRequiredAllAudioFiles));
    if (totalSizeOfRamRequiredPresets > maxMemory)
        addResult ("error", "[Preset RAM Usage exceeds memory capacity by " + getMemorySizeString (totalSizeOfRamRequiredPresets - maxMemory) + "]");
    if (numberOfPresets > maxPresets)
        addResult ("error", "[Number of Presets (" + juce::String (numberOfPresets) + ") exceeds maximum allowed (" + juce::String (maxPresets) + ")]");
}

bool ValidatorChecks::shouldCancelOperation ()
{
    return shouldCancel != nullptr && shouldCancel ();
}

void ValidatorChecks::validateFolder (juce::File folder, juce::ValueTree validatorResultsVT)
{
    const auto kMaxFolderNameLength { 31 };
    ValidatorResultProperties validatorResultProperties (validatorResultsVT,
                                                         ValidatorResultProperties::WrapperType::client, ValidatorResultProperties::EnableCallbacks::no);

    LogValidation ("Folder: " + folder.getFileName ());
    if (folder.getFileName ().startsWithChar ('.'))
    {
        // ignore file
        LogValidation ("  Folder (ignored) : " + folder.getFileName ());
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeWarning, "(ignored)", false);
    }
    else if (folder.getFileName ().length () > kMaxFolderNameLength)
    {
        LogValidation ("  [ Warning : folder name too long ]");
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "[name too long. " +
                                          juce::String (folder.getFileName ().length ()) + "(length) vs " +
                                          juce::String (kMaxFolderNameLength) + "(max)]", false);
        validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeRenameFolder, folder.getFullPathName ());
    }
    else if (const auto invalidCharacters { folder.getFileName ().removeCharacters (FileTypeHelpers::kValidFileSystemCharacters) }; invalidCharacters.isNotEmpty ())
    {
        LogValidation ("  [ Error : invalid characters in name ]");
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "[invalid characters in name. '" + invalidCharacters + "']", false);
        validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeRenameFile, folder.getFullPathName ());
    }

}
std::tuple<uint64_t, std::optional<std::map<juce::String, uint64_t>>> ValidatorChecks::validateFile (juce::File file, juce::ValueTree validatorResultsVT)
{
    const auto kMaxFileNameLength { 47 };
    ValidatorResultProperties validatorResultProperties (validatorResultsVT,
                                                         ValidatorResultProperties::WrapperType::client, ValidatorResultProperties::EnableCallbacks::no);

    LogValidation ("File: " + file.getFileName ());
    if (DirectoryScan::isMacMetadata (file))
    {
        // macOS writes these next to the files on a card (._ files hold a file's attributes). the module does not use them
        LogValidation ("  File (macOS metadata)");
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeWarning, "[macOS metadata, not used by the Assimil8or]", false);
        validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeRemoveMacMetadata, file.getFullPathName ());
        return {};
    }
    else if (file.getFileName ().startsWithChar ('.'))
    {
        // ignore file
        LogValidation ("  File (ignored)");
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeWarning, "(ignored)", false);
        return {};
    }
    else if (FileTypeHelpers::isFolderPrefsFile (file))
    {
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "System, Folder Preferences", false);
        return {};
    }
    else if (FileTypeHelpers::isLastFolderFile (file))
    {
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "System, Last Folder", false);
        return {};
    }
    else if (FileTypeHelpers::isLastPresetFile (file))
    {
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "System, Last Preset", false);
        return {};
    }
    else if (FileTypeHelpers::isPreferencesFile (file))
    {
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "System, Preferences", false);
        return {};
    }
    else if (FileTypeHelpers::isSoftwareFile (file))
    {
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "System, Software", false);
        return {};
    }
    else if (FileTypeHelpers::isFirmwareExtensionFile (file))
    {
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "System, Firmware Extension", false);
        return {};
    }
    else if (FileTypeHelpers::isMidiSetupFile (file))
    {
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "System, Midi Setup", false);
        return {};
    }
    else if (FileTypeHelpers::isPresetFile (file))
    {
        bool isIgnored { false };
        std::optional<std::map<juce::String, uint64_t>> optionalPresetInfo;
        std::map<juce::String, uint64_t> sampleSizeList;

        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "Preset", false);

        const auto presetNumber { FileTypeHelpers::getPresetNumberFromName (file) };
        if (presetNumber < 1 || presetNumber > maxPresets)
        {
            isIgnored = true;
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "(Preset number (" + juce::String (presetNumber) + ") must be between 1 and 199. Preset will be ignored)", false);
            validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeRenameFile, file.getFullPathName ());
        }

        if (file.getFileNameWithoutExtension ().startsWith (FileTypeHelpers::kPresetFileNamePrefix) == false)
        {
            isIgnored = true;
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "(Preset file must begin with lowercase '" + FileTypeHelpers::kPresetFileNamePrefix + "'. Preset will be ignored)", false);
            validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeRenameFile, file.getFullPathName ());
        }

        juce::StringArray fileContents;
        file.readLines (fileContents);

        Assimil8orPreset assimil8orPreset;
        assimil8orPreset.parse (fileContents);

        if (auto presetErrorList { assimil8orPreset.getParseErrorsVT () }; presetErrorList.getNumChildren () > 0)
        {
            ValueTreeHelpers::forEachChildOfType (presetErrorList, "ParseError", [&validatorResultProperties] (juce::ValueTree childVT)
            {
                const auto parseErrorType { childVT.getProperty ("type").toString () };
                const auto parseErrorDescription { childVT.getProperty ("description").toString () };
                validatorResultProperties.update (ValidatorResultProperties::ResultTypeError,
                                                  "[Parse error '" + parseErrorDescription + "']", false);
                return true;
            });
        }
        PresetProperties presetProperties (assimil8orPreset.getPresetVT (), PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
        // lines at the end of the file that are not stock parameters (ie. extended firmware settings) are kept when the preset is saved
        if (const auto numExtraLines { juce::StringArray::fromLines (presetProperties.getExtraLines ()).size () }; numExtraLines > 0)
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, juce::String (numExtraLines) + " extra " + (numExtraLines == 1 ? "line" : "lines") + " (kept)", false);
        // extended firmware lines that the firmware would ignore, or read differently
        for (const auto& problem : ExtendedSettings::fromText (presetProperties.getExtraLines ()).problems)
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeWarning, "[" + problem + "]", false);
        if (presetProperties.isValid ())
        {
            presetProperties.forEachChannel ([this, &file, &validatorResultProperties, &sampleSizeList] (juce::ValueTree channelVT, int)
            {
                if (shouldCancelOperation ())
                    return false;
                ChannelProperties channelProperties (channelVT, ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
                channelProperties.forEachZone ([this, &file, &validatorResultProperties, &sampleSizeList] (juce::ValueTree zoneVT, int)
                {
                    if (shouldCancelOperation ())
                        return false;
                    ZoneProperties zoneProperties (zoneVT, ZoneProperties::WrapperType::client, ZoneProperties::EnableCallbacks::no);
                    // TODO - should we do doIfProgressTimeElapsed () here?
                    const auto sampleFileName { zoneProperties.getSample () };
                    if (sampleFileName.isEmpty ())
                        return true;
                    const auto sampleFile { file.getParentDirectory ().getChildFile (sampleFileName) };
                    if (! sampleFile.exists ())
                    {
                        // report error
                        validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "['" + sampleFileName + "' does not exist]", false);
                        validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeFileNotFound, sampleFile.getFullPathName ());
                    }
                    else
                    {
                        // open as audio file, calculate memory requirements
                        if (auto reader { audioManager->getReaderFor (sampleFile) }; reader != nullptr)
                        {
                            // stereo files are always fully loaded, even if only one channel is used
                            sampleSizeList [sampleFileName] = static_cast<uint64_t> (reader->lengthInSamples * reader->numChannels * bytesPerSampleInAssimMemory);
                        }
                        else
                        {
                            LogValidation ("    [ Warning : unknown audio format ]");
                            validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "['" + sampleFileName + "' unknown audio format. size = " + juce::String (sampleFile.getSize ()) + "]", false);
                        }
                    }
                    return true;
                });
                return true;
            });
        }
        else
        {
            validatorResultProperties.update ("error", "[missing Preset section]", false);
        }
        auto sizeRequiredForSamples = [&sampleSizeList] ()
        {
            uint64_t total { 0 };
            for (const auto& pair : sampleSizeList)
                total += pair.second;
            return total;
        } ();
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeInfo, "RAM: " + getMemorySizeString (sizeRequiredForSamples), false);
        if (! isIgnored)
            optionalPresetInfo = sampleSizeList;
        LogValidation ("  File (preset)");
        return { 0, optionalPresetInfo };
    }
    else if (audioManager->isA8ManagerSupportedAudioFile (file))
    {
        validatorResultProperties.updateType (ValidatorResultProperties::ResultTypeInfo, false);
        if (file.getFileName ().length () > kMaxFileNameLength)
        {
            LogValidation ("  [ Error : file name too long ]");
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeError,
                "[name too long. " + juce::String (file.getFileName ().length ()) + "(length) vs " +
                juce::String (kMaxFileNameLength) + "(max)]", false);
            validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeRenameFile, file.getFullPathName ());
        }

        if (const auto invalidCharacters { file.getFileName ().removeCharacters (FileTypeHelpers::kValidFileSystemCharacters) }; invalidCharacters.isNotEmpty ())
        {
            LogValidation ("  [ Error : invalid characters in name ]");
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "[invalid characters in name. '" + invalidCharacters + "']", false);
            validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeRenameFile, file.getFullPathName ());
        }

        uint64_t sizeRequiredForSamples { 0 };
        if (auto reader { audioManager->getReaderFor (file) }; reader != nullptr)
        {
//             LogValidation ("    Format: " + reader->getFormatName ());
//             LogValidation ("    Sample data: " + juce::String (reader->usesFloatingPointData == true ? "floating point" : "integer"));
//             LogValidation ("    Bit Depth: " + juce::String (reader->bitsPerSample));
//             LogValidation ("    Sample Rate: " + juce::String (reader->sampleRate));
//             LogValidation ("    Channels: " + juce::String (reader->numChannels));
//             LogValidation ("    Length/Samples: " + juce::String (reader->lengthInSamples));
//             LogValidation ("    Length/Time: " + juce::String (reader->lengthInSamples / reader->sampleRate));

            auto reportErrorIfTrue = [&validatorResultProperties, &file] (bool conditionalResult, juce::String newText)
            {
                if (conditionalResult)
                {
                    validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, newText, false);
                    // TODO - this will create multiple fixer entries for multiple format mismatches. there should only be one
                    //        I think the fix should be in addFixerEntry, as there should never be more than one type
                    validatorResultProperties.addFixerEntry (FixerEntryProperties::FixerTypeConvert, file.getFullPathName ());
                }
            };
            if (audioManager->isAssimil8orSupportedAudioFile (file))
            {
                const auto memoryUsage { reader->numChannels * reader->lengthInSamples * 4 };
                const auto sampleRateString { juce::String (reader->sampleRate / 1000.0f, 2).trimCharactersAtEnd ("0.") };
                validatorResultProperties.updateText (juce::String (" {") +
                                                      juce::String (reader->usesFloatingPointData == true ? "floating point" : "integer") + ", " +
                                                      juce::String (reader->bitsPerSample) + "bits/" + sampleRateString + "k, " +
                                                      juce::String (reader->numChannels == 1 ? "mono" : (reader->numChannels == 2 ? "stereo" : juce::String (reader->numChannels) + " channels")) + "}, " +
                                                      juce::String (reader->lengthInSamples / reader->sampleRate, 2) + " seconds, " +
                                                      "RAM: " + getMemorySizeString (static_cast<uint64_t> (memoryUsage)), false);
                sizeRequiredForSamples = static_cast<uint64_t> (reader->numChannels * reader->lengthInSamples * bytesPerSampleInAssimMemory);
                reportErrorIfTrue (reader->usesFloatingPointData == true, "[sample format must be integer]");
                reportErrorIfTrue (reader->bitsPerSample < 8 || reader->bitsPerSample > 32, "[bit depth must be between 8 and 32]");
                if (reader->numChannels == 0)
                    validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "[no channels in file]", false);
                else
                    reportErrorIfTrue (reader->numChannels > 2, "[only mono and stereo supported]");
                reportErrorIfTrue (reader->sampleRate > 192000, "[sample rate must not exceed 192k]");
            }
            else
            {
                reportErrorIfTrue (true, "[unsupported file type: '" + reader->getFormatName () + "/" + file.getFileExtension () + "']");
            }
        }
        else
        {
            LogValidation ("    [ Warning : unknown audio format ]");
            validatorResultProperties.update (ValidatorResultProperties::ResultTypeError, "[unknown audio format. size = " + juce::String (file.getSize ()) + "]", false);
        }
        return { sizeRequiredForSamples, {} };
    }
    else
    {
        LogValidation ("  File (unknown)");
        validatorResultProperties.update (ValidatorResultProperties::ResultTypeWarning, "(unknown file type)", false);
    }

    return {};
}
