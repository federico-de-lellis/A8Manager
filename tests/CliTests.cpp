#include "Cli/CliApp.h"
#include "Cli/Commands/ParamsCommands.h"
#include "Cli/Commands/PresetCommands.h"
#include "Cli/Commands/FileOps.h"
#include "Cli/Commands/PresetFiles.h"
#include "Cli/Commands/SampleCommands.h"
#include "Cli/Commands/ZoneCommands.h"
#include "Assimil8or/Audio/AudioManager.h"
#include "Assimil8or/Assimil8orPreset.h"
#include "Assimil8or/DirectoryScan.h"
#include "Assimil8or/MidiSetup/MidiSetupFile.h"
#include "Assimil8or/PresetArchive.h"
#include "Assimil8or/Fixer/FixerEntryProperties.h"
#include "Assimil8or/Fixer/FixerHelpers.h"
#include "Assimil8or/Trash.h"
#include "Cli/Commands/EditSession.h"
#include "Cli/Commands/BuildCommands.h"
#include "Cli/Commands/MidiCommands.h"
#include "Cli/Commands/SyncCommands.h"
#include "Cli/Commands/ValidateCommands.h"
#include "Assimil8or/Preset/ParameterPresetsSingleton.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

// tests for a8cli. the command layer is called directly, and the front end is run with captured output, so both the
// results and what a user or agent sees (text, JSON, exit codes) are checked
namespace
{
    void require (bool condition, const juce::String& message)
    {
        // unlike jassert, these checks also run in Release builds
        if (! condition)
            throw std::runtime_error (message.toStdString ());
    }

    juce::File getTestDataFolder ()
    {
        return juce::File (A8_TEST_DATA_DIR);
    }

    // runs a list of tests, so that one run shows every failure
    void runTests (const char* suiteName, const std::vector<std::pair<const char*, std::function<void ()>>>& tests)
    {
        auto failures { 0 };
        for (const auto& [name, test] : tests)
        {
            try
            {
                test ();
                std::cout << "PASS: " << name << '\n';
            }
            catch (const std::exception& error)
            {
                std::cout << "FAIL (" << name << "): " << error.what () << '\n';
                ++failures;
            }
        }
        require (failures == 0, juce::String (failures) + " " + suiteName + " test(s) failed");
    }

    struct CliRun
    {
        int exitCode { 0 };
        juce::String out;
        juce::String err;
    };

    CliRun runCli (const juce::StringArray& args)
    {
        std::ostringstream out;
        std::ostringstream err;
        Cli::CliApp cliApp;
        CliRun cliRun;
        cliRun.exitCode = cliApp.run (args, out, err);
        cliRun.out = out.str ();
        cliRun.err = err.str ();
        return cliRun;
    }

    const juce::var* findParameter (const juce::var& parameterList, const juce::String& scope, const juce::String& name)
    {
        for (const auto& parameter : *parameterList.getArray ())
            if (parameter ["scope"].toString () == scope && parameter ["name"].toString () == name)
                return &parameter;
        return nullptr;
    }

    ////////////////////////////////////////////////////////////////////
    // params
    ////////////////////////////////////////////////////////////////////
    void testParamsListCoversEveryParameter ()
    {
        const auto result { Cli::ParamsCommands::list ({}) };
        require (result.isOk (), "params list failed");
        const auto parameterList { result.data ["parameters"] };
        auto countScope = [&parameterList] (const juce::String& scope, const juce::String& firmware)
        {
            auto count { 0 };
            for (const auto& parameter : *parameterList.getArray ())
                if (parameter ["scope"].toString () == scope && parameter ["firmware"].toString () == firmware)
                    ++count;
            return count;
        };
        // the counts of the keys in ParameterNames.h
        require (countScope ("preset", "stock") == 11, "expected 11 preset parameters, got " + juce::String (countScope ("preset", "stock")));
        require (countScope ("channel", "stock") == 40, "expected 40 channel parameters, got " + juce::String (countScope ("channel", "stock")));
        require (countScope ("zone", "stock") == 9, "expected 9 zone parameters, got " + juce::String (countScope ("zone", "stock")));
        // and the extended firmware's settings: EQ, filter, grain, Time Lock, the mix effects, and playback
        require (countScope ("preset", "extended") == 30 && countScope ("channel", "extended") == 68 && countScope ("zone", "extended") == 30,
                 "expected 30 extended preset, 68 channel, and 30 zone parameters, got " + juce::String (countScope ("preset", "extended")) + ", " +
                 juce::String (countScope ("channel", "extended")) + " and " + juce::String (countScope ("zone", "extended")));
    }

    void testParamsListRangesComeFromParameterPresets ()
    {
        const auto parameterList { Cli::ParamsCommands::list ({}).data ["parameters"] };

        const auto pitch { findParameter (parameterList, "channel", "Pitch") };
        require (pitch != nullptr, "Pitch missing");
        require (juce::exactlyEqual (static_cast<double> ((*pitch) ["min"]), -96.0) && juce::exactlyEqual (static_cast<double> ((*pitch) ["max"]), 60.0), "Pitch range is not -96 to 60");
        require (juce::exactlyEqual (static_cast<double> ((*pitch) ["default"]), 0.0), "Pitch default is not 0");

        const auto playMode { findParameter (parameterList, "channel", "PlayMode") };
        require (playMode != nullptr && (*playMode) ["labels"].size () == 2 && (*playMode) ["labels"][1].toString () == "One Shot", "PlayMode labels are wrong");

        const auto zonesRT { findParameter (parameterList, "channel", "ZonesRT") };
        require (zonesRT != nullptr && (*zonesRT) ["labels"][2].toString () == "Random" && (*zonesRT) ["labels"][3].toString () == "Advance", "ZonesRT labels are not in file value order");

        const auto pitchCV { findParameter (parameterList, "channel", "PitchCV") };
        require (pitchCV != nullptr && (*pitchCV) ["default"]["input"].toString () == "Off", "PitchCV default input is not Off");
        require (juce::exactlyEqual (static_cast<double> ((*pitchCV) ["default"]["amount"]), 0.5), "PitchCV default amount is not 0.5");
        require ((*pitchCV) ["cvInputs"].size () == 28 && (*pitchCV) ["cvInputs"][1].toString () == "0A", "channel CV inputs should be Off, 0A to 8C");

        // global CV assignments can not use the relative inputs (0A, 0B, 0C)
        const auto xfadeACV { findParameter (parameterList, "preset", "XfadeACV") };
        require (xfadeACV != nullptr && (*xfadeACV) ["cvInputs"].size () == 25 && (*xfadeACV) ["cvInputs"][1].toString () == "1A", "preset CV inputs should be Off, 1A to 8C");

        const auto minVoltage { findParameter (parameterList, "zone", "MinVoltage") };
        require (minVoltage != nullptr && juce::exactlyEqual (static_cast<double> ((*minVoltage) ["max"]), 4.99), "MinVoltage max is not 4.99");

        // sample positions depend on the sample, so they have no fixed range
        const auto sampleEnd { findParameter (parameterList, "zone", "SampleEnd") };
        require (sampleEnd != nullptr && (*sampleEnd) ["min"].isVoid () && (*sampleEnd) ["default"].isVoid (), "SampleEnd should have no range and default to not set");
    }

    void testParamsListFilters ()
    {
        Cli::ParamsCommands::ListArgs listArgs;
        listArgs.scope = Cli::ParameterScope::zone;
        listArgs.name = "sample";
        const auto parameterList { Cli::ParamsCommands::list (listArgs).data ["parameters"] };
        require (parameterList.size () == 3, "expected Sample, SampleStart, and SampleEnd, got " + juce::String (parameterList.size ()));
    }

    ////////////////////////////////////////////////////////////////////
    // preset list / show
    ////////////////////////////////////////////////////////////////////
    void testPresetList ()
    {
        const auto result { Cli::PresetCommands::list ({ getTestDataFolder ().getChildFile ("TestPreset") }) };
        require (result.isOk (), "preset list failed");
        const auto presets { result.data ["presets"] };
        require (presets.size () == 7, "expected 7 presets, got " + juce::String (presets.size ()));
        const std::vector<int> expectedNumbers { 1, 2, 3, 4, 5, 6, 69 };
        for (auto presetIndex { 0 }; presetIndex < presets.size (); ++presetIndex)
            require (static_cast<int> (presets [presetIndex]["number"]) == expectedNumbers [static_cast<size_t> (presetIndex)], "presets are not in number order");
        require (presets [3]["name"].toString () == "ChoirSounds" && static_cast<int> (presets [3]["channels"]) == 8, "preset 4 should be ChoirSounds with 8 channels");
    }

    void testPresetListMissingFolder ()
    {
        const auto result { Cli::PresetCommands::list ({ getTestDataFolder ().getChildFile ("does not exist") }) };
        require (result.errorCode == Cli::ErrorCode::notFound, "a missing folder should be NOT_FOUND");
    }

    void testPresetShow ()
    {
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = getTestDataFolder ().getChildFile ("prst001.yml");
        const auto result { Cli::PresetCommands::show (showArgs) };
        require (result.isOk (), "preset show failed");
        require (static_cast<int> (result.data ["number"]) == 1, "wrong preset number");
        require (result.data ["parameters"]["Data2asCV"].toString () == "1A", "Data2asCV should be 1A");
        // values at their default are left out, like in the preset file
        require (! result.data ["parameters"].hasProperty ("MidiSetup"), "default values should not be shown without --all");
        const auto channels { result.data ["channels"] };
        require (channels.size () == 8, "expected 8 channels, got " + juce::String (channels.size ()));
        require (static_cast<int> (channels [1]["parameters"]["ChannelMode"]) == 2, "channel 2 should be Stereo/Right (2)");
        require (static_cast<int> (channels [1]["zones"][0]["parameters"]["Side"]) == 1, "channel 2 zone 1 should be the right side");
        require (channels [4]["parameters"]["PitchCV"]["input"].toString () == "0A", "channel 5 PitchCV should be 0A");
        require (result.warnings.isEmpty (), "unexpected warnings: " + result.warnings.joinIntoString ("; "));
    }

    void testPresetShowAllAndChannel ()
    {
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = getTestDataFolder ().getChildFile ("prst001.yml");
        showArgs.includeDefaults = true;
        showArgs.channel = 3;
        const auto result { Cli::PresetCommands::show (showArgs) };
        require (result.isOk (), "preset show --all --channel 3 failed");
        require (result.data ["channels"].size () == 1 && static_cast<int> (result.data ["channels"][0]["channel"]) == 3, "only channel 3 should be shown");
        require (result.data ["channels"][0]["zones"].size () == 8, "--all should show every zone");
        require (result.data ["parameters"].hasProperty ("MidiSetup"), "--all should include default values");
    }

    void testPresetShowErrors ()
    {
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = getTestDataFolder ().getChildFile ("prst999.yml");
        require (Cli::PresetCommands::show (showArgs).errorCode == Cli::ErrorCode::notFound, "a missing preset should be NOT_FOUND");

        showArgs.presetFile = getTestDataFolder ().getChildFile ("prst001.yml");
        showArgs.channel = 9;
        require (Cli::PresetCommands::show (showArgs).errorCode == Cli::ErrorCode::valueOutOfRange, "channel 9 should be VALUE_OUT_OF_RANGE");
    }

    ////////////////////////////////////////////////////////////////////
    // front end
    ////////////////////////////////////////////////////////////////////
    void testFrontEndJson ()
    {
        const auto cliRun { runCli ({ "preset", "list", getTestDataFolder ().getChildFile ("TestPreset").getFullPathName (), "--json" }) };
        require (cliRun.exitCode == 0, "exit code should be 0");
        const auto json { juce::JSON::parse (cliRun.out) };
        require (json.isObject (), "stdout is not a JSON object");
        require (static_cast<int> (json ["schemaVersion"]) == Cli::kSchemaVersion && static_cast<bool> (json ["ok"]), "schemaVersion/ok are wrong");
        require (json ["command"].toString () == "preset.list", "command name is wrong");
        require (json ["data"]["presets"].size () == 7, "JSON does not contain the presets");
    }

    void testFrontEndJsonErrorGoesToStderr ()
    {
        const auto cliRun { runCli ({ "--json", "preset", "show", getTestDataFolder ().getChildFile ("prst999.yml").getFullPathName () }) };
        require (cliRun.exitCode == 3, "a missing file should exit with 3, got " + juce::String (cliRun.exitCode));
        require (cliRun.out.isEmpty (), "nothing should be written to stdout on an error");
        const auto json { juce::JSON::parse (cliRun.err) };
        require (json ["error"]["code"].toString () == "NOT_FOUND", "stderr does not contain the JSON error");
    }

    void testFrontEndUsageErrors ()
    {
        require (runCli ({}).exitCode == 2, "no arguments should exit with 2");
        require (runCli ({ "preset", "frobnicate" }).exitCode == 2, "an unknown command should exit with 2");
        require (runCli ({ "preset", "show" }).exitCode == 2, "a missing argument should exit with 2");
        require (runCli ({ "preset", "show", "a.yml", "--bogus" }).exitCode == 2, "an unknown option should exit with 2");
        require (runCli ({ "params", "list", "--scope", "voice" }).exitCode == 2, "a bad --scope should exit with 2");
        const auto helpRun { runCli ({ "preset", "show", "--help" }) };
        require (helpRun.exitCode == 0 && helpRun.out.contains ("usage: a8cli preset show"), "--help should print the command's usage");
    }

    void testFrontEndText ()
    {
        const auto cliRun { runCli ({ "preset", "show", getTestDataFolder ().getChildFile ("prst001.yml").getFullPathName (), "--channel", "2" }) };
        require (cliRun.exitCode == 0, "preset show should succeed");
        require (cliRun.out.contains ("ChannelMode: Stereo/Right"), "enumerations should be shown with their labels");
        require (cliRun.out.contains ("Side: Right"), "zone side should be shown with its label");
    }
    ////////////////////////////////////////////////////////////////////
    // fixtures
    ////////////////////////////////////////////////////////////////////
    // the parts of test_data that are in the repository. other folders there (ie. a local copy of a card backup) are
    // only checked through A8_REAL_PRESETS_DIR
    juce::Array<juce::File> getTrackedTestDataItems ()
    {
        juce::Array<juce::File> items;
        for (const auto& entry : juce::RangedDirectoryIterator (getTestDataFolder (), false, "*", juce::File::findFilesAndDirectories))
            if (! entry.isDirectory () || entry.getFile ().getFileName () == "TestPreset" || entry.getFile ().getFileName () == "parse error" ||
                entry.getFile ().getFileName () == "ExtendedFirmware")
                items.add (entry.getFile ());
        return items;
    }

    // a temporary copy of test_data, removed afterwards. files the commands move to the trash go to a folder of the
    // fixture instead of the real trash
    struct TestDataFixture
    {
        juce::File root { juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("A8CliTests", "") };
        juce::File data { root.getChildFile ("test_data") };
        juce::File trash { root.getChildFile ("trash") };
        juce::File other { root.getChildFile ("other") };

        TestDataFixture ()
        {
            require (data.createDirectory (), "could not create the fixture folder");
            for (const auto& item : getTrackedTestDataItems ())
                require (item.isDirectory () ? item.copyDirectoryTo (data.getChildFile (item.getFileName ())) : item.copyFileTo (data.getChildFile (item.getFileName ())),
                         "could not copy " + item.getFullPathName ());
            require (trash.createDirectory () && other.createDirectory (), "could not create the fixture folders");
            Cli::FileOps::setTrashHandler ([this] (juce::File file)
            {
                return file.moveFileTo (trash.getNonexistentChildFile (file.getFileNameWithoutExtension (), file.getFileExtension ()));
            });
        }
        ~TestDataFixture ()
        {
            Cli::FileOps::setTrashHandler ([] (juce::File) { return false; });
            root.deleteRecursively ();
        }
        int getNumTrashed () const { return trash.getNumberOfChildFiles (juce::File::findFiles); }
    };

    juce::String readFile (juce::File file)
    {
        return file.loadFileAsString ();
    }

    Cli::WriteOptions writeOptions (bool dryRun = false, bool allowParseErrors = false)
    {
        Cli::WriteOptions options;
        options.dryRun = dryRun;
        options.allowParseErrors = allowParseErrors;
        return options;
    }

    juce::var getField (const Cli::CommandResult& result, const juce::String& path)
    {
        for (const auto& fileChange : result.changes)
            for (const auto& fieldChange : fileChange.fields)
                if (fieldChange.path == path)
                    return fieldChange.newValue;
        return juce::var ("(no change)");
    }

    ////////////////////////////////////////////////////////////////////
    // round trip
    ////////////////////////////////////////////////////////////////////
    // the preset files in folder and its sub folders: any file that begins with a 'Preset' section
    juce::Array<juce::File> findPresetLikeFiles (juce::Array<juce::File> filesAndFolders)
    {
        juce::Array<juce::File> files;
        for (const auto& item : filesAndFolders)
        {
            if (! item.isDirectory ())
                files.add (item);
            else
                for (const auto& entry : juce::RangedDirectoryIterator (item, true, "*", juce::File::findFiles))
                    files.add (entry.getFile ());
        }

        juce::Array<juce::File> presetFiles;
        for (const auto& file : files)
        {
            if (file.getFileName ().startsWithChar ('.') || file.getSize () > 1024 * 1024)
                continue;
            if (juce::StringArray::fromLines (readFile (file)) [0].trimStart ().startsWithIgnoreCase ("Preset"))
                presetFiles.add (file);
        }
        return presetFiles;
    }

    struct RoundTripReport
    {
        int numFiles { 0 };
        int numByteIdentical { 0 };
        juce::StringArray failures;
        juce::StringArray filesWithParseErrors;
    };

    // the tiered round trip guarantee:
    //   - reading a file, writing it, and reading that back gives the same preset (nothing is lost)
    //   - writing is stable: the written text, read and written again, is byte for byte the same
    //   - so a file A8Manager wrote is reproduced byte for byte
    RoundTripReport checkRoundTrip (juce::Array<juce::File> filesAndFolders)
    {
        RoundTripReport report;
        for (const auto& presetFile : findPresetLikeFiles (filesAndFolders))
        {
            ++report.numFiles;
            const auto loadedPreset { Cli::PresetFiles::load (presetFile) };
            if (loadedPreset.hasParseErrors ())
                report.filesWithParseErrors.add (presetFile.getFullPathName () + " (" + juce::String (loadedPreset.parseErrorsVT.getNumChildren ()) + ")");

            const auto writtenText { Cli::PresetEdits::render (presetFile, loadedPreset.presetVT) };
            const auto readBackVT { Cli::PresetEdits::reparse (writtenText) };
            if (const auto lostValues { Cli::PresetEdits::diffPresets (loadedPreset.presetVT, readBackVT) }; ! lostValues.empty ())
            {
                juce::StringArray paths;
                for (const auto& fieldChange : lostValues)
                    paths.add (fieldChange.path + " " + fieldChange.oldValue.toString () + " -> " + fieldChange.newValue.toString ());
                report.failures.add (presetFile.getFullPathName () + ": values change when written and read back: " + paths.joinIntoString ("; "));
                continue;
            }
            if (Cli::PresetEdits::render (presetFile, readBackVT) != writtenText)
                report.failures.add (presetFile.getFullPathName () + ": writing is not stable (the written file is not written the same way again)");
            if (readFile (presetFile) == writtenText)
                ++report.numByteIdentical;
        }
        return report;
    }

    void testRoundTripTestData ()
    {
        const auto report { checkRoundTrip (getTrackedTestDataItems ()) };
        require (report.numFiles >= 16, "expected at least 16 preset files in test_data, found " + juce::String (report.numFiles));
        require (report.failures.isEmpty (), report.failures.joinIntoString ("\n"));
        std::cout << "  " << report.numFiles << " presets round trip, " << report.numByteIdentical << " were already byte for byte as A8Manager writes them\n";
    }

    void testRoundTripCanonicalFilesAreByteIdentical ()
    {
        // write every test preset the way A8Manager does, then check that reading and writing those files changes nothing
        TestDataFixture fixture;
        for (const auto& presetFile : findPresetLikeFiles ({ fixture.data }))
            require (presetFile.replaceWithText (Cli::PresetEdits::render (presetFile, Cli::PresetFiles::load (presetFile).presetVT)), "could not write " + presetFile.getFullPathName ());
        const auto report { checkRoundTrip ({ fixture.data }) };
        require (report.failures.isEmpty (), report.failures.joinIntoString ("\n"));
        require (report.numByteIdentical == report.numFiles, juce::String (report.numFiles - report.numByteIdentical) + " A8Manager-written files changed when written again");
    }

    void testNoOpEditLeavesFileUntouched ()
    {
        TestDataFixture fixture;
        // prst001.yml is not in the exact format A8Manager writes ('ExpAM : 1A 1'), so rewriting it would change its bytes
        const auto presetFile { fixture.data.getChildFile ("prst001.yml") };
        const auto originalText { readFile (presetFile) };
        require (originalText != Cli::PresetEdits::render (presetFile, Cli::PresetFiles::load (presetFile).presetVT), "this test needs a file that is not in A8Manager's format");

        const auto result { Cli::PresetCommands::set ({ presetFile, { { "Name", "New" }, { "channel.1.zone.1.Sample", "14156-7833-19970.wav" }, { "channel.1.ExpAM", "1A 1" } }, writeOptions () }) };
        require (result.isOk () && result.changes.empty () && ! static_cast<bool> (result.data ["changed"]), "setting the current values should change nothing");
        require (readFile (presetFile) == originalText, "the file was rewritten although nothing changed");
    }

    // set A8_REAL_PRESETS_DIR to a folder of presets (searched recursively) to check them too
    void testRoundTripRealPresets ()
    {
        const auto folderPath { juce::SystemStats::getEnvironmentVariable ("A8_REAL_PRESETS_DIR", {}) };
        if (folderPath.isEmpty ())
        {
            std::cout << "  SKIP: A8_REAL_PRESETS_DIR is not set\n";
            return;
        }
        const juce::File folder { folderPath };
        require (folder.isDirectory (), "A8_REAL_PRESETS_DIR is not a folder: " + folderPath);
        const auto report { checkRoundTrip ({ folder }) };
        std::cout << "  " << report.numFiles << " presets, " << report.numByteIdentical << " byte for byte as A8Manager writes them, "
                  << report.filesWithParseErrors.size () << " with lines that can not be read\n";
        for (const auto& file : report.filesWithParseErrors)
            std::cout << "    parse errors: " << file << '\n';
        require (report.failures.isEmpty (), report.failures.joinIntoString ("\n"));
    }

    ////////////////////////////////////////////////////////////////////
    // preset editing
    ////////////////////////////////////////////////////////////////////
    void testSetWritesThroughTheApplicationWriter ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst001.yml") };
        const auto result { Cli::PresetCommands::set ({ presetFile, { { "channel.1.Pitch", "2.5" }, { "channel.1.PlayMode", "one shot" }, { "channel.1.PitchCV", "CV B 0.25" } }, writeOptions () }) };
        require (result.isOk (), "set failed: " + result.errorMessage);
        require (juce::exactlyEqual (static_cast<double> (getField (result, "channel.1.Pitch")), 2.5), "Pitch change not reported");
        require (static_cast<int> (getField (result, "channel.1.PlayMode")) == 1, "PlayMode label was not turned into 1");
        require (getField (result, "channel.1.PitchCV")["input"].toString () == "0B", "'CV B' should be stored as 0B");

        const auto readBack { Cli::PresetFiles::load (presetFile) };
        const auto expectedText { Cli::PresetEdits::render (presetFile, readBack.presetVT) };
        require (readFile (presetFile) == expectedText, "the file is not what the application's writer produces");
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = presetFile;
        showArgs.channel = 1;
        const auto shown { Cli::PresetCommands::show (showArgs) };
        require (juce::exactlyEqual (static_cast<double> (shown.data ["channels"][0]["parameters"]["Pitch"]), 2.5), "the new Pitch was not saved");
    }

    void testSetDryRunChangesNothing ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst001.yml") };
        const auto originalText { readFile (presetFile) };
        const auto result { Cli::PresetCommands::set ({ presetFile, { { "channel.1.Pitch", "2.5" } }, writeOptions (true) }) };
        require (result.isOk () && result.changes.size () == 1, "dry run should report the change");
        require (result.changes [0].textDiff.contains ("+     Pitch : 2.5"), "dry run should include the text diff");
        require (readFile (presetFile) == originalText, "dry run changed the file");
    }

    void testSetWildcardsAndRanges ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst001.yml") };
        const auto result { Cli::PresetCommands::set ({ presetFile, { { "channel.*.Level", "-3" }, { "channel.1,3.zone.1.LevelOffset", "-1.5" } }, writeOptions () }) };
        require (result.isOk (), "set failed: " + result.errorMessage);
        for (auto channel { 1 }; channel <= 8; ++channel)
            require (juce::exactlyEqual (static_cast<double> (getField (result, "channel." + juce::String (channel) + ".Level")), -3.0), "channel " + juce::String (channel) + " Level not set");
        require (! getField (result, "channel.1.zone.1.LevelOffset").isString () && getField (result, "channel.2.zone.1.LevelOffset").isString (), "the channel list 1,3 was not applied correctly");
    }

    void testSetRejectsBadValuesAndChangesNothing ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst001.yml") };
        const auto originalText { readFile (presetFile) };
        auto setOne = [&presetFile] (const juce::String& path, const juce::String& value)
        {
            return Cli::PresetCommands::set ({ presetFile, { { "channel.1.Pitch", "3" }, { path, value } }, writeOptions () }).errorCode;
        };
        require (setOne ("channel.1.Pitch", "99") == Cli::ErrorCode::valueOutOfRange, "Pitch 99 should be out of range");
        require (setOne ("channel.1.Pitch", "high") == Cli::ErrorCode::invalidValue, "Pitch 'high' should be invalid");
        require (setOne ("channel.1.PlayMode", "Sometimes") == Cli::ErrorCode::invalidValue, "an unknown PlayMode label should be invalid");
        require (setOne ("channel.1.PitchCV", "0A 2") == Cli::ErrorCode::valueOutOfRange, "a CV amount of 2 should be out of range");
        require (setOne ("XfadeACV", "0A") == Cli::ErrorCode::invalidValue, "preset CV assignments can not use 0A");
        require (setOne ("channel.9.Pitch", "1") == Cli::ErrorCode::valueOutOfRange, "channel 9 should be out of range");
        require (setOne ("channel.1.Pich", "1") == Cli::ErrorCode::unknownParameter, "Pich should be an unknown parameter");
        require (setOne ("Name", "ThisNameIsTooLong") == Cli::ErrorCode::invalidValue, "a 17 character name should be invalid");
        require (setOne ("Name", "Bad*Name") == Cli::ErrorCode::invalidValue, "'*' is not allowed in names");
        require (setOne ("channel.1.zone.1.Sample", "folder/x.wav") == Cli::ErrorCode::invalidValue, "a sample path should be invalid");
        require (setOne ("channel.1.zone.1.SampleStart", "-5") == Cli::ErrorCode::invalidValue, "a negative SampleStart should be invalid");
        require (readFile (presetFile) == originalText, "a rejected change modified the file");
    }

    void testSetReportsHowValuesAreSaved ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst001.yml") };
        const auto result { Cli::PresetCommands::set ({ presetFile, { { "channel.1.Level", "-6.37" } }, writeOptions () }) };
        require (result.isOk () && juce::exactlyEqual (static_cast<double> (getField (result, "channel.1.Level")), -6.4), "Level should be reported as saved, -6.4");
        require (result.warnings.joinIntoString (";").contains ("-6.37 is saved as -6.4"), "the rounding should be reported");

        // TestPreset/prst069.yml uses only channel 1. channel 8 has no sample, but its settings are still saved, as the
        // Assimil8or does. back at the defaults, the channel is left out again
        const auto singleChannelFile { fixture.data.getChildFile ("TestPreset/prst069.yml") };
        const auto emptyChannel { Cli::PresetCommands::set ({ singleChannelFile, { { "channel.8.Pitch", "5" } }, writeOptions () }) };
        require (emptyChannel.isOk () && emptyChannel.changes.size () == 1 && readFile (singleChannelFile).contains ("Channel 8 :"), "settings of a channel without a sample should be saved");
        const auto resetChannel { Cli::PresetCommands::reset ({ singleChannelFile, { "channel.8.Pitch" }, writeOptions () }) };
        require (resetChannel.isOk () && ! readFile (singleChannelFile).contains ("Channel 8 :"), "a channel back at its defaults, with no sample, should not be saved");
    }

    void testResetAndApply ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst001.yml") };
        const auto reset { Cli::PresetCommands::reset ({ presetFile, { "Data2asCV", "channel.5.Level" }, writeOptions () }) };
        require (reset.isOk () && getField (reset, "Data2asCV").toString () == "Off" && juce::exactlyEqual (static_cast<double> (getField (reset, "channel.5.Level")), 0.0), "reset did not restore the defaults");

        const auto applyObject { Cli::PresetCommands::apply ({ presetFile, juce::JSON::parse (R"({ "channel.2.Pitch": -12, "channel.2.Reverse": true, "Name": "Applied" })"), writeOptions () }) };
        require (applyObject.isOk () && static_cast<bool> (getField (applyObject, "channel.2.Reverse")) && getField (applyObject, "Name").toString () == "Applied", "object patch was not applied");

        const auto applyArray { Cli::PresetCommands::apply ({ presetFile, juce::JSON::parse (R"([ { "path": "channel.2.Pitch", "default": true }, { "path": "channel.2.PitchCV", "value": { "input": "2C" } } ])"), writeOptions () }) };
        require (applyArray.isOk () && juce::exactlyEqual (static_cast<double> (getField (applyArray, "channel.2.Pitch")), 0.0), "array patch default was not applied");
        require (getField (applyArray, "channel.2.PitchCV")["input"].toString () == "2C" && juce::exactlyEqual (static_cast<double> (getField (applyArray, "channel.2.PitchCV")["amount"]), 0.5),
                 "a CV input without an amount should keep the current amount");

        // a patch is applied completely or not at all
        const auto textBefore { readFile (presetFile) };
        const auto badPatch { Cli::PresetCommands::apply ({ presetFile, juce::JSON::parse (R"({ "channel.3.Pitch": 1, "channel.3.Level": 100 })"), writeOptions () }) };
        require (badPatch.errorCode == Cli::ErrorCode::valueOutOfRange && readFile (presetFile) == textBefore, "a patch with a bad value should change nothing");
    }

    void testValuesThatCanNotBeSavedAreProtected ()
    {
        // a sample in zone 2 of a channel whose zone 1 is empty, and whose settings are the defaults, can not be saved
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst010.yml") };
        require (presetFile.replaceWithText ("Preset 10 :\r\n  Name : Gap\r\n  Channel 2 :\r\n    Zone 2 :\r\n      Sample : b.wav"), "could not write the test preset");
        const auto originalText { readFile (presetFile) };

        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = presetFile;
        require (Cli::PresetCommands::show (showArgs).warnings.joinIntoString (";").contains ("channel.2.zone.2.Sample would not be kept"), "show should warn about the value that can not be saved");

        const auto refused { Cli::PresetCommands::rename ({ presetFile, "Renamed", writeOptions () }) };
        require (refused.errorCode == Cli::ErrorCode::refused && refused.errorMessage.contains ("channel.2.zone.2.Sample"), "an edit that would lose other values should be refused");
        require (readFile (presetFile) == originalText, "the refused edit changed the file");

        auto allowDataLoss { writeOptions () };
        allowDataLoss.allowDataLoss = true;
        const auto allowed { Cli::PresetCommands::rename ({ presetFile, "Renamed", allowDataLoss }) };
        require (allowed.isOk () && ! readFile (presetFile).contains ("b.wav"), "--allow-data-loss should save anyway");

        Cli::PresetCommands::CopyArgs copyArgs;
        copyArgs.sourceFile = presetFile;
        require (presetFile.replaceWithText (originalText), "could not restore the test preset");
        copyArgs.destination = fixture.other;
        require (Cli::PresetCommands::copy (copyArgs).errorCode == Cli::ErrorCode::refused && ! fixture.other.getChildFile ("prst010.yml").exists (), "a copy that would lose values should be refused");
    }

    void testParseErrorsAreProtected ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("PRST074.yml") };
        const auto originalText { readFile (presetFile) };
        require (Cli::PresetCommands::rename ({ presetFile, "Renamed", writeOptions () }).errorCode == Cli::ErrorCode::parseErrors, "a file with parse errors should not be rewritten");
        require (readFile (presetFile) == originalText, "the file with parse errors was changed");
        require (Cli::PresetCommands::rename ({ presetFile, "Renamed", writeOptions (false, true) }).isOk (), "--allow-parse-errors should allow the change");
    }

    void testExtraLinesAreKept ()
    {
        // an extended firmware appends its settings to the preset file. they are not parse errors, an edit keeps them, and
        // they are shown and compared as lines of text
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("ExtendedFirmware/prst001.yml") };
        const auto originalText { readFile (presetFile) };
        const auto extraLinesText { originalText.fromFirstOccurrenceOf ("  ExtrasFormat : 3", true, false).trimEnd () };
        const auto numExtraLines { juce::StringArray::fromLines (extraLinesText).size () };

        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = presetFile;
        const auto shown { Cli::PresetCommands::show (showArgs) };
        require (shown.isOk () && shown.data ["parseErrors"].getArray ()->isEmpty (), "extra lines should not be parse errors");
        require (shown.data ["extraLines"].getArray ()->size () == numExtraLines && shown.data ["extraLines"][0].toString () == "ExtrasFormat : 3",
                 "preset show should list the extra lines");
        const auto listed { Cli::PresetCommands::list ({ presetFile.getParentDirectory () }) };
        require (listed.isOk () && static_cast<int> (listed.data ["presets"][0]["extraLines"]) == numExtraLines, "preset list should count the extra lines");

        const auto dryRun { Cli::PresetCommands::set ({ presetFile, { { "Name", "Renamed" } }, writeOptions (true) }) };
        require (dryRun.isOk () && dryRun.changes.size () == 1 && dryRun.changes [0].fields.size () == 1 && readFile (presetFile) == originalText,
                 "a dry run should report only the name, and change nothing");
        const auto renamed { Cli::PresetCommands::set ({ presetFile, { { "Name", "Renamed" } }, writeOptions () }) };
        require (renamed.isOk (), "a preset with extra lines should be edited without --allow-parse-errors: " + renamed.errorMessage);
        require (readFile (presetFile) == originalText.replace ("Name : Ext Full", "Name : Renamed").trimEnd (), "the edit should change the name and keep every extra line");

        // settings are compared as parameters, lines A8Manager does not know as text
        const auto compared { Cli::PresetCommands::diff ({ presetFile, fixture.data.getChildFile ("ExtendedFirmware/prst004.yml") }) };
        juce::StringArray differentPaths;
        for (const auto& difference : *compared.data ["differences"].getArray ())
            differentPaths.add (difference ["path"].toString ());
        require (compared.isOk () && differentPaths.contains (Cli::PresetEdits::kExtraLinesPath) && differentPaths.contains ("channel.1.CompRatio") && differentPaths.contains ("channel.1.EqHpf"),
                 "preset diff should compare the extended settings, and the other extra lines: " + differentPaths.joinIntoString (", "));
    }

    ////////////////////////////////////////////////////////////////////
    // extended firmware settings
    ////////////////////////////////////////////////////////////////////
    Cli::WriteOptions firmwareWriteOptions (Cli::Firmware firmware)
    {
        auto options { writeOptions () };
        options.firmware = firmware;
        return options;
    }

    juce::StringArray readExtraLines (juce::File presetFile)
    {
        juce::StringArray lines;
        presetFile.readLines (lines);
        lines.removeEmptyStrings ();
        const auto firstExtraLine { lines.indexOf ("  ExtrasFormat : 3") };
        juce::StringArray extraLines;
        for (auto lineIndex { std::max (0, firstExtraLine) }; firstExtraLine >= 0 && lineIndex < lines.size (); ++lineIndex)
            extraLines.add (lines [lineIndex].trim ());
        return extraLines;
    }

    void testExtendedParams ()
    {
        const auto parameterList { Cli::ParamsCommands::list ({}).data ["parameters"] };
        const auto eqLowGain { findParameter (parameterList, "channel", "EqLowGain") };
        require (eqLowGain != nullptr && (*eqLowGain) ["firmware"] == "extended" && juce::exactlyEqual (static_cast<double> ((*eqLowGain) ["min"]), -18.0) &&
                 juce::exactlyEqual (static_cast<double> ((*eqLowGain) ["max"]), 18.0) && juce::exactlyEqual (static_cast<double> ((*eqLowGain) ["default"]), 0.0) &&
                 (*eqLowGain) ["description"].toString ().contains ("extended firmware"), "EqLowGain is not described as an extended firmware parameter");
        const auto filterType { findParameter (parameterList, "zone", "FilterType") };
        require (filterType != nullptr && (*filterType) ["labels"].size () == 11 && (*filterType) ["labels"][1] == "LP 24", "FilterType should have the 11 filter types");
        const auto pitch { findParameter (parameterList, "channel", "Pitch") };
        require (pitch != nullptr && (*pitch) ["firmware"] == "stock", "stock parameters should say so");
    }

    void testExtendedShow ()
    {
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = getTestDataFolder ().getChildFile ("ExtendedFirmware/prst001.yml");
        const auto shown { Cli::PresetCommands::show (showArgs) };
        require (shown.isOk () && static_cast<bool> (shown.data ["extendedFirmware"]), "preset show failed, or did not see the extended firmware settings");
        const auto& firstChannel { shown.data ["channels"][0] };
        require (static_cast<bool> (firstChannel ["parameters"]["EqOn"]) && juce::exactlyEqual (static_cast<double> (firstChannel ["parameters"]["EqMidGain"]), -4.5) &&
                 juce::exactlyEqual (static_cast<double> (firstChannel ["parameters"]["FilterCutoff"]), 798.0) && firstChannel ["parameters"]["EqMidFreqCv"]["input"] == "1A" &&
                 ! firstChannel ["parameters"].hasProperty ("EqLowFreq"), "channel 1's extended settings are not shown as they are in the file: " + juce::JSON::toString (firstChannel ["parameters"]));
        require (static_cast<bool> (firstChannel ["zones"][1]["parameters"]["EqOwn"]) && juce::exactlyEqual (static_cast<double> (firstChannel ["zones"][1]["parameters"]["EqMidGain"]), 6.0),
                 "zone 2's own EQ is not shown");
        require (shown.data ["otherExtraLines"].size () == 0 && static_cast<int> (firstChannel ["parameters"]["CompRatio"]) == 3 && static_cast<int> (firstChannel ["parameters"]["ReverbSend"]) == 30 &&
                 firstChannel ["parameters"]["ReverbSendCv"]["input"] == "1A" && ! shown.data ["parameters"].hasProperty ("MixReverbDecay"),
                 "the mix effects should be shown as parameters: " + juce::JSON::toString (firstChannel ["parameters"]));

        // with --all, a stock preset does not list extended settings at their defaults
        showArgs.presetFile = getTestDataFolder ().getChildFile ("TestPreset/prst002.yml");
        showArgs.includeDefaults = true;
        const auto stockShown { Cli::PresetCommands::show (showArgs) };
        require (stockShown.isOk () && ! static_cast<bool> (stockShown.data ["extendedFirmware"]) && ! stockShown.data ["channels"][0]["parameters"].hasProperty ("EqOn"),
                 "a stock preset should not list extended settings");
        showArgs.firmware = Cli::Firmware::extended;
        require (Cli::PresetCommands::show (showArgs).data ["channels"][0]["parameters"].hasProperty ("EqOn"), "with --firmware extended, --all lists the extended settings too");
    }

    void testExtendedEdits ()
    {
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("ExtendedFirmware") };

        // an edit writes the lines the firmware writes, in format 3
        const auto formatTwo { folder.getChildFile ("prst002.yml") };
        const auto edited { Cli::PresetCommands::set ({ formatTwo, { { "channel.1.EqLowGain", "-4.5" } }, writeOptions () }) };
        require (edited.isOk () && edited.changes.size () == 1 && edited.changes [0].fields.size () == 1, "setting EqLowGain failed: " + edited.errorMessage);
        require (readExtraLines (formatTwo) == juce::StringArray { "ExtrasFormat : 3", "EQ1 : 1 0 150 -45 0 1000 0 0 10021 0 0", "FILT1 : 2 2505 20 50", "Grain1 : 1 600 400 20 0 0 0 50 100 100 0 0" },
                 "unexpected lines: " + readExtraLines (formatTwo).joinIntoString (" | "));

        // frequencies are steps, values outside a zone's own EQ are not saved
        const auto full { folder.getChildFile ("prst001.yml") };
        const auto originalText { readFile (full) };
        const auto snapped { Cli::PresetCommands::set ({ full, { { "channel.1.EqLowFreq", "800" }, { "channel.1.zone.3.EqMidGain", "3" } }, writeOptions () }) };
        require (snapped.isOk () && snapped.warnings.size () == 2 && snapped.warnings [0].contains ("800.0 is saved as 798.0") && snapped.warnings [1].contains ("set EqOwn On too"),
                 "expected warnings about the frequency step and the zone's EQ: " + snapped.warnings.joinIntoString ("; "));
        require (readExtraLines (full).contains ("EQ1 : 1 80 798 30 0 1000 -45 12 10021 0 0") && ! readFile (full).contains ("EQ1Z3"), "the edit was not written as expected");

        // a patch can give a zone its own EQ, and reset puts a value back
        const auto applied { Cli::PresetCommands::apply ({ full, juce::JSON::parse (R"({ "channel.1.zone.3.EqOwn": "On", "channel.1.zone.3.EqMidGain": 3, "channel.2.GrainOn": true })"), writeOptions () }) };
        require (applied.isOk (), "apply failed: " + applied.errorMessage);
        const auto lines { readExtraLines (full) };
        require (lines.indexOf ("EQ1Z3 : 0 0 150 0 0 1000 30 0 10021 0 0") == lines.indexOf ("EQ1Z2 : 1 0 150 0 0 1000 60 0 10021 0 0") + 1 && lines.contains ("Grain2 : 1 600 400 20 0 0 0 50 100 100 0 0"),
                 "the zone's own EQ is not written after zone 2's: " + lines.joinIntoString (" | "));
        // (A8Manager does not end the file with a new line)
        require (Cli::PresetCommands::reset ({ full, { "channel.1.EqLowFreq", "channel.1.zone.3.EqOwn", "channel.2.GrainOn" }, writeOptions () }).isOk () && readFile (full) == originalText.trimEnd (),
                 "resetting the edits should give the original file back");

        // setting a value it already has changes nothing
        const auto unchanged { Cli::PresetCommands::set ({ full, { { "channel.1.EqHpf", "80" } }, writeOptions () }) };
        require (unchanged.isOk () && unchanged.changes.empty () && readFile (full) == originalText.trimEnd (), "setting the current value should change nothing");

        // a stock preset, on a card without the extension, needs --firmware extended
        const auto stockPreset { fixture.data.getChildFile ("TestPreset/prst002.yml") };
        const auto stockText { readFile (stockPreset) };
        const auto refused { Cli::PresetCommands::set ({ stockPreset, { { "channel.1.EqOn", "On" } }, writeOptions () }) };
        require (refused.errorCode == Cli::ErrorCode::refused && refused.errorMessage.contains ("--firmware extended") && readFile (stockPreset) == stockText, "an extended setting in a stock preset should be refused");
        require (Cli::PresetCommands::set ({ stockPreset, { { "channel.1.EqOn", "On" } }, firmwareWriteOptions (Cli::Firmware::stock) }).errorCode == Cli::ErrorCode::refused, "--firmware stock should refuse extended settings");
        require (fixture.data.getChildFile ("ext-0123456789abcdef.bin").replaceWithText ("x"), "could not write the extension");
        require (Cli::PresetCommands::set ({ stockPreset, { { "channel.1.EqOn", "On" } }, writeOptions () }).isOk () && readFile (stockPreset).contains ("  EQ1 : 1 0 150 0 0 1000 0 0 10021 0 0"),
                 "on a card with the extension, an extended setting should be allowed");
        require (Cli::PresetCommands::set ({ full, { { "channel.1.EqOn", "Off" } }, firmwareWriteOptions (Cli::Firmware::stock) }).errorCode == Cli::ErrorCode::refused, "--firmware stock should refuse extended settings");

        // lines in a newer layout are kept, but can not be edited
        const auto newer { folder.getChildFile ("prst005.yml") };
        require (newer.replaceWithText ("Preset 5 :\r\n  Name : Newer\r\n  ExtrasFormat : 4\r\n  EQ1 : 1 2 3\r\n"), "could not write the newer preset");
        const auto newerText { readFile (newer) };
        require (Cli::PresetCommands::set ({ newer, { { "channel.1.EqOn", "On" } }, writeOptions () }).errorCode == Cli::ErrorCode::refused, "a newer layout should not be edited");
        require (Cli::PresetCommands::set ({ newer, { { "Name", "Renamed" } }, writeOptions () }).isOk () && readFile (newer) == newerText.replace ("Newer", "Renamed").trimEnd (),
                 "stock edits of a preset with a newer layout should keep its lines");
    }

    void testExtendedMixEffects ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("ExtendedFirmware/prst002.yml") };
        const auto originalText { readFile (presetFile) };

        // the first mix setting writes the firmware's defaults with it
        const auto decay { Cli::PresetCommands::set ({ presetFile, { { "MixReverbDecay", "5" }, { "channel.2.CompSidechain", "Sample Input" } }, writeOptions () }) };
        require (decay.isOk () && decay.changes [0].fields.size () == 2, "setting the mix effects failed: " + decay.errorMessage);
        const auto lines { readExtraLines (presetFile) };
        require (lines.contains ("MixFX6 : 0 0 0 0 0 0 0 0 0 1 50 20 80 40 50 5") && lines.contains ("MixFX1 : 1 0 20 4 3 0 0 100 0 0 20 4 3 0 0 100") &&
                 lines.contains ("MixFX2 : 9 0 20 4 3 0 0 100 0 0 20 4 3 0 0 100"), "the mix effects lines are not as the firmware writes them: " + lines.joinIntoString (" | "));

        // values outside the ranges, and bus routes with the channel's own inputs, are refused
        require (Cli::PresetCommands::set ({ presetFile, { { "MixDelayFeedback", "130" } }, writeOptions () }).errorCode == Cli::ErrorCode::valueOutOfRange, "feedback 130 should be out of range");
        require (Cli::PresetCommands::set ({ presetFile, { { "MixReverbLevelCv", "0A 0.5" } }, writeOptions () }).errorCode == Cli::ErrorCode::invalidValue, "a bus route can not use 0A");
        require (Cli::PresetCommands::set ({ presetFile, { { "MixDelayTempo", "120 BPM" }, { "MixReverbLevelCv", "3B -0.25" } }, writeOptions () }).isOk (), "setting the tempo and a route failed");
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = presetFile;
        const auto shown { Cli::PresetCommands::show (showArgs) };
        require (static_cast<int> (shown.data ["parameters"]["MixDelayTempo"]) == 89 && juce::exactlyEqual (static_cast<double> (shown.data ["parameters"]["MixReverbDecay"]), 5.0) &&
                 shown.data ["parameters"]["MixReverbLevelCv"]["input"] == "3B" && juce::exactlyEqual (static_cast<double> (shown.data ["parameters"]["MixReverbLevelCv"]["amount"]), -0.25),
                 "the mix settings are not shown as set: " + juce::JSON::toString (shown.data ["parameters"]));

        // back at the defaults, the mix effects lines go away
        require (Cli::PresetCommands::reset ({ presetFile, { "MixReverbDecay", "channel.2.CompSidechain", "MixDelayTempo", "MixReverbLevelCv" }, writeOptions () }).isOk () &&
                 ! readFile (presetFile).contains ("MixFX"), "resetting the mix settings should remove the lines");
        require (readExtraLines (presetFile).joinIntoString ("\n") == juce::StringArray { "ExtrasFormat : 3", "EQ1 : 1 0 150 0 0 1000 0 0 10021 0 0", "FILT1 : 2 2505 20 50",
                 "Grain1 : 1 600 400 20 0 0 0 50 100 100 0 0" }.joinIntoString ("\n") && originalText.contains ("ExtrasFormat : 2"), "the other lines should be as they were, in format 3");
    }

    void testExtendedPolyAndDirection ()
    {
        // firmware 1.3.0 keeps each channel's Poly and playback direction after the mix settings (MixFX15 and MixFX16). a mix
        // edit keeps them, without --allow-data-loss, and a channel copy moves them
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("ExtendedFirmware/prst002.yml") };
        require (presetFile.replaceWithText (readFile (presetFile).trimEnd () + "\r\n  MixFX15 : 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0\r\n  MixFX16 : 2 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0"),
                 "could not write the preset");
        const auto edited { Cli::PresetCommands::set ({ presetFile, { { "MixReverbDecay", "5" } }, writeOptions () }) };
        require (edited.isOk (), "a mix edit should keep Poly and direction, and not be refused: " + edited.errorMessage);
        const auto lines { readExtraLines (presetFile) };
        require (lines.contains ("MixFX15 : 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0") && lines.contains ("MixFX16 : 2 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0") &&
                 lines.contains ("MixFX6 : 0 0 0 0 0 0 0 0 0 1 50 20 80 40 50 5"), "Poly and direction should be kept: " + lines.joinIntoString (" | "));
        const auto copied { runCli ({ "channel", "copy", presetFile.getFullPathName (), "1", "3" }) };
        require (copied.exitCode == 0 && readExtraLines (presetFile).contains ("MixFX15 : 0 0 0 0 0 0 0 0 1 0 1 0 0 0 0 0") &&
                 readExtraLines (presetFile).contains ("MixFX16 : 2 4 0 0 2 4 0 0 0 0 0 0 0 0 0 0"), "a channel copy should move Poly and direction: " + copied.out + copied.err);
    }

    void testExtendedFrontEnd ()
    {
        const auto presetPath { getTestDataFolder ().getChildFile ("TestPreset/prst002.yml").getFullPathName () };
        require (runCli ({ "preset", "set", presetPath, "channel.1.EqOn", "On", "--dry-run" }).exitCode == 6, "an extended setting in a stock preset should be refused (exit 6)");
        const auto dryRun { runCli ({ "--firmware", "extended", "preset", "set", presetPath, "channel.1.EqOn", "On", "--dry-run" }) };
        require (dryRun.exitCode == 0 && dryRun.out.contains ("+   EQ1 : 1 0 150 0 0 1000 0 0 10021 0 0"), "--firmware extended should allow it: " + dryRun.out + dryRun.err);
        require (runCli ({ "--firmware=bogus", "preset", "list", presetPath }).exitCode == 2, "--firmware should only take auto, stock, or extended");
        const auto shown { runCli ({ "preset", "show", getTestDataFolder ().getChildFile ("ExtendedFirmware/prst001.yml").getFullPathName () }) };
        require (shown.out.contains ("EqMidGain: -4.5") && shown.out.contains ("FilterType: LP 24") && shown.out.contains ("CompRatio: 3:1") && ! shown.out.contains ("MixFX1"),
                 "preset show should list the extended settings: " + shown.out);
    }

    // what a8cli says about, and writes for, every extended setting, compared with test_data/Golden/cli-extended.txt. it
    // keeps a8cli's output the same when the parameters' code moves. set A8_WRITE_GOLDEN=1 to write the file instead
    void testExtendedGolden ()
    {
        TestDataFixture fixture;
        juce::StringArray report;

        const auto parameterList { Cli::ParamsCommands::list ({}).data ["parameters"] };
        for (const auto& parameter : *parameterList.getArray ())
            if (parameter ["firmware"] == "extended")
                report.add ("param " + juce::JSON::toString (parameter, true));

        // preset show --all, for each fixture, with the folder's path taken out
        const auto folder { fixture.data.getChildFile ("ExtendedFirmware") };
        for (auto presetNumber { 1 }; presetNumber <= 4; ++presetNumber)
        {
            Cli::PresetCommands::ShowArgs showArgs;
            showArgs.presetFile = folder.getChildFile ("prst00" + juce::String (presetNumber) + ".yml");
            showArgs.includeDefaults = true;
            showArgs.firmware = Cli::Firmware::extended;
            report.add ("show " + juce::String (presetNumber) + " " + juce::JSON::toString (Cli::PresetCommands::show (showArgs).data, true).replace (folder.getFullPathName (), "<folder>"));
        }

        // each setting set to its ends and the middle, or to labels, in a copy of a format 2 preset
        const auto presetFile { folder.getChildFile ("prst002.yml") };
        const auto originalText { readFile (presetFile) };
        for (const auto& parameter : *parameterList.getArray ())
        {
            if (parameter ["firmware"] != "extended")
                continue;
            const auto name { parameter ["name"].toString () };
            const auto scope { parameter ["scope"].toString () };
            const auto type { parameter ["type"].toString () };
            const auto path { scope == "preset" ? name : (scope == "channel" ? "channel.2." + name : "channel.2.zone.3." + name) };
            juce::StringArray values;
            if (parameter ["labels"].size () > 0)
            {
                const auto& labels { *parameter ["labels"].getArray () };
                for (const auto index : { 0, labels.size () / 2, labels.size () - 1 })
                    values.addIfNotAlreadyThere (labels [index].toString ());
            }
            else if (parameter.hasProperty ("min") && ! parameter ["min"].isVoid ())
            {
                const auto minimum { static_cast<double> (parameter ["min"]) };
                const auto maximum { static_cast<double> (parameter ["max"]) };
                const auto middle { type == "integer" ? juce::String (juce::roundToInt ((minimum + maximum) / 2.0)) : juce::String ((minimum + maximum) / 2.0) };
                if (type == "cvInputAndAmount")
                    values.add ("1A -0.5"), values.add ("0C 1"), values.add ("8C 0.37");
                else
                    values.add (juce::String (minimum)), values.add (middle), values.add (juce::String (maximum));
            }
            else
                values.add ("2B");
            for (const auto& value : values)
            {
                require (presetFile.replaceWithText (originalText), "could not restore the preset");
                std::vector<std::pair<juce::String, juce::var>> pathValues;
                // a zone's EQ and filter values are saved only when the zone has its own
                if (scope == "zone" && name.startsWith ("Eq") && name != "EqOwn")
                    pathValues.push_back ({ "channel.2.zone.3.EqOwn", "On" });
                if (scope == "zone" && name.startsWith ("Filter") && name != "FilterOwn")
                    pathValues.push_back ({ "channel.2.zone.3.FilterOwn", "On" });
                pathValues.push_back ({ path, value });
                const auto result { Cli::PresetCommands::set ({ presetFile, pathValues, writeOptions () }) };
                report.add ("set " + path + " = " + value + " -> " + (result.isOk () ? juce::String ("ok") : Cli::getErrorCodeString (result.errorCode)) +
                            (result.warnings.isEmpty () ? juce::String () : " [" + result.warnings.joinIntoString ("; ") + "]"));
                if (result.isOk ())
                    report.add ("  " + readExtraLines (presetFile).joinIntoString (" | "));
            }
        }

        const auto goldenFile { getTestDataFolder ().getChildFile ("Golden/cli-extended.txt") };
        const auto reportText { report.joinIntoString ("\n") + "\n" };
        if (juce::SystemStats::getEnvironmentVariable ("A8_WRITE_GOLDEN", {}) == "1")
        {
            require (goldenFile.getParentDirectory ().createDirectory () && goldenFile.replaceWithText (reportText), "could not write " + goldenFile.getFullPathName ());
            return;
        }
        const auto goldenLines { juce::StringArray::fromLines (goldenFile.loadFileAsString ()) };
        const auto reportLines { juce::StringArray::fromLines (reportText) };
        for (auto lineIndex { 0 }; lineIndex < std::max (goldenLines.size (), reportLines.size ()); ++lineIndex)
            require (goldenLines [lineIndex] == reportLines [lineIndex], "line " + juce::String (lineIndex + 1) + " differs from " + goldenFile.getFileName () + "\n  expected: " +
                     goldenLines [lineIndex] + "\n  got:      " + reportLines [lineIndex]);
    }

    ////////////////////////////////////////////////////////////////////
    // preset files
    ////////////////////////////////////////////////////////////////////
    void testCreate ()
    {
        TestDataFixture fixture;
        Cli::PresetCommands::CreateArgs createArgs;
        createArgs.folder = fixture.data;
        createArgs.name = "Kit One";
        const auto created { Cli::PresetCommands::create (createArgs) };
        require (created.isOk () && static_cast<int> (created.data ["number"]) == 3, "the first free number in test_data is 3");
        const auto createdFile { fixture.data.getChildFile ("prst003.yml") };
        require (readFile (createdFile).startsWith ("Preset 3 :") && readFile (createdFile).contains ("Name : Kit One"), "created preset has the wrong number or name");

        createArgs.number = 1;
        require (Cli::PresetCommands::create (createArgs).errorCode == Cli::ErrorCode::refused, "creating over an existing preset should be refused");
        createArgs.overwrite = true;
        createArgs.fromPresetFile = fixture.data.getChildFile ("TestPreset/prst004.yml");
        createArgs.name.reset ();
        const auto replaced { Cli::PresetCommands::create (createArgs) };
        require (replaced.isOk () && replaced.changes [0].action == "replaced" && fixture.getNumTrashed () == 1, "--overwrite should replace the file and trash the old one");
        require (readFile (fixture.data.getChildFile ("prst001.yml")).contains ("Name : ChoirSounds"), "--from was not copied");

        createArgs.number = 200;
        require (Cli::PresetCommands::create (createArgs).errorCode == Cli::ErrorCode::valueOutOfRange, "preset 200 should be out of range");
    }

    void testCopyToAnotherFolderWithSamples ()
    {
        TestDataFixture fixture;
        Cli::PresetCommands::CopyArgs copyArgs;
        copyArgs.sourceFile = fixture.data.getChildFile ("TestPreset/prst001.yml");
        copyArgs.destination = fixture.other;
        const auto withoutSamples { Cli::PresetCommands::copy (copyArgs) };
        require (withoutSamples.isOk () && withoutSamples.warnings.size () == 8, "copying without samples should warn about the 8 samples");
        require (fixture.other.getChildFile ("prst001.yml").existsAsFile (), "the preset should keep its number in an empty folder");

        copyArgs.withSamples = true;
        copyArgs.number = 2;
        const auto withSamples { Cli::PresetCommands::copy (copyArgs) };
        require (withSamples.isOk () && static_cast<int> (withSamples.data ["samplesCopied"]) == 8, "8 samples should be copied");
        for (auto sampleNumber { 1 }; sampleNumber <= 8; ++sampleNumber)
            require (Cli::FileOps::haveSameContents (fixture.data.getChildFile ("TestPreset/" + juce::String (sampleNumber) + ".wav"), fixture.other.getChildFile (juce::String (sampleNumber) + ".wav")),
                     "sample " + juce::String (sampleNumber) + " was not copied exactly");

        // copying again finds the identical samples already there
        copyArgs.number = 3;
        const auto again { Cli::PresetCommands::copy (copyArgs) };
        require (again.isOk () && static_cast<int> (again.data ["samplesCopied"]) == 0 && again.data ["samplesAlreadyThere"].size () == 8, "identical samples should not be copied again");

        // a different file with a sample's name is never overwritten, and nothing is written
        require (fixture.other.getChildFile ("5.wav").replaceWithText ("not the same"), "could not change 5.wav");
        copyArgs.number = 4;
        require (Cli::PresetCommands::copy (copyArgs).errorCode == Cli::ErrorCode::refused, "a different sample with the same name should be refused");
        require (! fixture.other.getChildFile ("prst004.yml").exists () && readFile (fixture.other.getChildFile ("5.wav")) == "not the same", "a refused copy changed files");
    }

    void testCopyInSameFolderUsesNextNumber ()
    {
        TestDataFixture fixture;
        Cli::PresetCommands::CopyArgs copyArgs;
        copyArgs.sourceFile = fixture.data.getChildFile ("prst001.yml");
        copyArgs.destination = fixture.data;
        const auto copied { Cli::PresetCommands::copy (copyArgs) };
        require (copied.isOk () && static_cast<int> (copied.data ["number"]) == 3, "a copy in the same folder should get the first free number");
        require (readFile (fixture.data.getChildFile ("prst003.yml")).startsWith ("Preset 3 :"), "the copy's preset number does not match its file name");
        require (Cli::PresetCommands::diff ({ fixture.data.getChildFile ("prst001.yml"), fixture.data.getChildFile ("prst003.yml") }).data ["identical"], "the copy differs from the original");

        copyArgs.destination = fixture.data.getChildFile ("prst002.yml");
        require (Cli::PresetCommands::copy (copyArgs).errorCode == Cli::ErrorCode::refused, "copying onto an existing preset without --overwrite should be refused");
    }

    void testMoveAndSwap ()
    {
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("TestPreset") };
        const auto moved { Cli::PresetCommands::move ({ folder.getChildFile ("prst069.yml"), 70, false, writeOptions () }) };
        require (moved.isOk () && ! folder.getChildFile ("prst069.yml").exists () && readFile (folder.getChildFile ("prst070.yml")).startsWith ("Preset 70 :"), "move did not renumber the preset");
        require (fixture.getNumTrashed () == 1, "the old file should be in the trash");

        require (Cli::PresetCommands::move ({ folder.getChildFile ("prst070.yml"), 1, false, writeOptions () }).errorCode == Cli::ErrorCode::refused, "moving onto a used number needs --swap");
        const auto swapped { Cli::PresetCommands::move ({ folder.getChildFile ("prst070.yml"), 1, true, writeOptions () }) };
        require (swapped.isOk (), "swap failed: " + swapped.errorMessage);
        require (readFile (folder.getChildFile ("prst001.yml")).startsWith ("Preset 1 :") && readFile (folder.getChildFile ("prst001.yml")).contains ("Name : New"), "preset 1 should now be the old preset 69");
        require (readFile (folder.getChildFile ("prst070.yml")).startsWith ("Preset 70 :") && readFile (folder.getChildFile ("prst070.yml")).contains ("Name : MinV Test 5v"), "preset 70 should now be the old preset 1");
    }

    void testDeleteAndDiff ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("prst002.yml") };
        require (Cli::PresetCommands::deletePreset ({ presetFile, true }).isOk () && presetFile.exists (), "a dry run delete removed the file");
        require (Cli::PresetCommands::deletePreset ({ presetFile, false }).isOk () && ! presetFile.exists () && fixture.getNumTrashed () == 1, "delete should move the file to the trash");
        require (Cli::PresetCommands::deletePreset ({ fixture.data.getChildFile ("test.yml"), false }).errorCode == Cli::ErrorCode::refused, "only preset files can be deleted");

        const auto diff { Cli::PresetCommands::diff ({ fixture.data.getChildFile ("prst001.yml"), fixture.data.getChildFile ("TestPreset/prst001.yml") }) };
        require (diff.isOk () && ! static_cast<bool> (diff.data ["identical"]) && diff.data ["differences"][0]["path"].toString () == "Name", "diff should list Name first");
    }

    void testFrontEndEditing ()
    {
        TestDataFixture fixture;
        const auto presetPath { fixture.data.getChildFile ("prst001.yml").getFullPathName () };
        require (runCli ({ "preset", "set", presetPath, "channel.1.Pitch" }).exitCode == 2, "a path without a value is a usage error");
        require (runCli ({ "preset", "set", presetPath, "channel.1.Pitch", "200" }).exitCode == 4, "an out of range value exits with 4");

        std::istringstream patchInput (R"({ "channel.1.Pitch": 7 })");
        std::ostringstream out, err;
        Cli::CliApp cliApp;
        require (cliApp.run ({ "preset", "apply", presetPath, "--patch", "-", "--json" }, out, err, patchInput) == 0, "apply from stdin failed: " + juce::String (err.str ()));
        const auto json { juce::JSON::parse (juce::String (out.str ())) };
        require (json ["changes"][0]["fields"][0]["path"].toString () == "channel.1.Pitch" && static_cast<int> (json ["changes"][0]["fields"][0]["new"]) == 7, "the JSON change report is wrong");

        std::istringstream badInput ("{ not json");
        std::ostringstream badOut, badErr;
        require (cliApp.run ({ "preset", "apply", presetPath, "--patch", "-" }, badOut, badErr, badInput) == 4, "invalid JSON should exit with 4");
    }

    ////////////////////////////////////////////////////////////////////
    // samples
    ////////////////////////////////////////////////////////////////////
    // a short test signal in any format JUCE writes
    void writeAudio (juce::File file, juce::AudioFormat& format, int bitsPerSample, int numChannels, int numSamples = 4800)
    {
        juce::AudioBuffer<float> buffer (numChannels, numSamples);
        for (auto channel { 0 }; channel < numChannels; ++channel)
            for (auto sampleIndex { 0 }; sampleIndex < numSamples; ++sampleIndex)
                buffer.setSample (channel, sampleIndex, 0.5f * std::sin (0.05f * static_cast<float> (sampleIndex) * static_cast<float> (channel + 1)));
        file.deleteFile ();
        std::unique_ptr<juce::OutputStream> stream { file.createOutputStream () };
        require (stream != nullptr, "could not create " + file.getFullPathName ());
        auto writer { format.createWriterFor (stream, juce::AudioFormatWriterOptions {}.withSampleRate (48000.0).withNumChannels (numChannels).withBitsPerSample (bitsPerSample)) };
        require (writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, numSamples), "could not write " + file.getFullPathName ());
    }

    void writeFloatWav (juce::File file, int numChannels = 2)
    {
        juce::WavAudioFormat format;
        writeAudio (file, format, 32, numChannels);
    }

    void writeIntegerWav (juce::File file, int numChannels)
    {
        juce::WavAudioFormat format;
        writeAudio (file, format, 16, numChannels);
    }

    void writeAiff (juce::File file)
    {
        juce::AiffAudioFormat format;
        writeAudio (file, format, 16, 1);
    }

    juce::var showZone (juce::File presetFile, int channel, int zone, const juce::String& parameter)
    {
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = presetFile;
        showArgs.includeDefaults = true;
        showArgs.channel = channel;
        return Cli::PresetCommands::show (showArgs).data ["channels"][0]["zones"][zone - 1]["parameters"][juce::Identifier (parameter)];
    }

    juce::var showChannel (juce::File presetFile, int channel, const juce::String& parameter)
    {
        Cli::PresetCommands::ShowArgs showArgs;
        showArgs.presetFile = presetFile;
        showArgs.includeDefaults = true;
        showArgs.channel = channel;
        return Cli::PresetCommands::show (showArgs).data ["channels"][0]["parameters"][juce::Identifier (parameter)];
    }

    void testSampleInfo ()
    {
        TestDataFixture fixture;
        const auto info { Cli::SampleCommands::info ({ fixture.data.getChildFile ("TestPreset/1.wav") }) };
        const auto sample { info.data ["samples"][0] };
        require (info.isOk () && static_cast<bool> (sample ["assimil8orReady"]) && static_cast<int> (sample ["channels"]) == 1 && static_cast<int> (sample ["bitsPerSample"]) == 24, "1.wav should be a ready 24-bit mono sample");

        writeFloatWav (fixture.other.getChildFile ("float.wav"));
        const auto floatSample { Cli::SampleCommands::info ({ fixture.other.getChildFile ("float.wav") }).data ["samples"][0] };
        require (! static_cast<bool> (floatSample ["assimil8orReady"]) && floatSample ["problems"][0].toString ().contains ("floating point"), "a float WAV should not be ready");

        const auto folder { Cli::SampleCommands::info ({ fixture.data.getChildFile ("TestPreset") }) };
        require (folder.isOk () && folder.data ["samples"].size () == 14, "TestPreset has 14 samples, found " + juce::String (folder.data ["samples"].size ()));
    }

    void testSampleAssign ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst069.yml") };
        writeIntegerWav (fixture.other.getChildFile ("kick.wav"), 1);
        writeIntegerWav (fixture.other.getChildFile ("pad.wav"), 2);
        Cli::SampleCommands::AssignArgs assignArgs;
        assignArgs.presetFile = presetFile;
        assignArgs.channel = 3;
        assignArgs.zone = 1;
        assignArgs.files = { fixture.other.getChildFile ("kick.wav"), fixture.other.getChildFile ("pad.wav") };

        // a dry run copies nothing and leaves the preset alone
        const auto originalText { readFile (presetFile) };
        assignArgs.writeOptions = writeOptions (true);
        const auto dryRun { Cli::SampleCommands::assign (assignArgs) };
        require (dryRun.isOk () && dryRun.changes.size () == 3, "dry run should report two copies and the preset: " + dryRun.errorMessage);
        require (readFile (presetFile) == originalText && ! fixture.data.getChildFile ("TestPreset/kick.wav").exists (), "dry run changed files");

        assignArgs.writeOptions = writeOptions ();
        const auto assigned { Cli::SampleCommands::assign (assignArgs) };
        require (assigned.isOk (), "assign failed: " + assigned.errorMessage);
        require (Cli::FileOps::haveSameContents (fixture.other.getChildFile ("pad.wav"), fixture.data.getChildFile ("TestPreset/pad.wav")), "pad.wav was not copied exactly");
        require (showZone (presetFile, 3, 1, "Sample").toString () == "kick.wav" && showZone (presetFile, 3, 2, "Sample").toString () == "pad.wav", "the samples were not assigned in order");
        require (juce::exactlyEqual (static_cast<double> (showZone (presetFile, 3, 2, "MinVoltage")), -5.0), "the last zone's minimum voltage should be -5");
        // a stereo sample makes the next channel its right side, as the editor does
        require (static_cast<int> (showChannel (presetFile, 4, "ChannelMode")) == 2 && showZone (presetFile, 4, 2, "Sample").toString () == "pad.wav" &&
                 static_cast<int> (showZone (presetFile, 4, 2, "Side")) == 1, "channel 4 should be the right side of pad.wav");

        assignArgs.channel = 4;
        require (Cli::SampleCommands::assign (assignArgs).errorCode == Cli::ErrorCode::refused, "the right side of a stereo pair can not be assigned to");
        assignArgs.channel = 5;
        assignArgs.zone = 8;
        require (Cli::SampleCommands::assign (assignArgs).errorCode == Cli::ErrorCode::valueOutOfRange, "two samples do not fit from zone 8");
    }

    void testSampleAssignNeverOverwrites ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst069.yml") };
        const auto originalText { readFile (presetFile) };
        // a different file called 1.wav is not copied over the preset folder's 1.wav
        writeIntegerWav (fixture.other.getChildFile ("1.wav"), 1);
        Cli::SampleCommands::AssignArgs assignArgs;
        assignArgs.presetFile = presetFile;
        assignArgs.channel = 2;
        assignArgs.zone = 1;
        assignArgs.files = { fixture.other.getChildFile ("1.wav") };
        require (Cli::SampleCommands::assign (assignArgs).errorCode == Cli::ErrorCode::refused, "a different sample with the same name should be refused");
        require (readFile (presetFile) == originalText, "the refused assignment changed the preset");

        // a sample in the preset folder that has to be converted is only replaced with --replace
        writeFloatWav (fixture.data.getChildFile ("TestPreset/float.wav"));
        assignArgs.files = { fixture.data.getChildFile ("TestPreset/float.wav") };
        require (Cli::SampleCommands::assign (assignArgs).errorCode == Cli::ErrorCode::refused, "converting a sample in the preset folder needs --replace");
    }

    void testSampleConvert ()
    {
        TestDataFixture fixture;
        AudioManager audioManager;
        const auto floatFile { fixture.data.getChildFile ("TestPreset/float.wav") };
        writeFloatWav (floatFile);
        Cli::SampleCommands::ConvertArgs convertArgs;
        convertArgs.files = { floatFile };
        require (Cli::SampleCommands::convert (convertArgs).errorCode == Cli::ErrorCode::refused, "converting in place needs --replace");
        convertArgs.outputFolder = fixture.other;
        require (Cli::SampleCommands::convert (convertArgs).isOk () && audioManager.isAssimil8orSupportedAudioFile (fixture.other.getChildFile ("float.wav")), "--out-folder did not convert");
        require (! audioManager.isAssimil8orSupportedAudioFile (floatFile), "the original should not change");

        // an .aif in the preset folder: --replace trashes it, and presets that used it now use the .wav
        const auto aiffFile { fixture.data.getChildFile ("TestPreset/tone.aif") };
        writeAiff (aiffFile);
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst069.yml") };
        require (Cli::PresetCommands::set ({ presetFile, { { "channel.2.zone.1.Sample", "tone.aif" } }, writeOptions () }).isOk (), "could not set up the preset");
        Cli::SampleCommands::ConvertArgs replaceArgs;
        replaceArgs.files = { aiffFile };
        replaceArgs.replace = true;
        const auto replaced { Cli::SampleCommands::convert (replaceArgs) };
        require (replaced.isOk (), "convert --replace failed: " + replaced.errorMessage);
        require (! aiffFile.exists () && fixture.getNumTrashed () == 1 && audioManager.isAssimil8orSupportedAudioFile (fixture.data.getChildFile ("TestPreset/tone.wav")), "the .aif should be trashed and a .wav made");
        require (showZone (presetFile, 2, 1, "Sample").toString () == "tone.wav", "the preset should now use tone.wav");
    }

    void testSplitAndMix ()
    {
        TestDataFixture fixture;
        const auto stereoFile { fixture.other.getChildFile ("pad.wav") };
        writeIntegerWav (stereoFile, 2);
        require (Cli::SampleCommands::splitStereo ({ stereoFile, false, false }).isOk (), "split failed");
        AudioManager audioManager;
        for (const auto suffix : { "-L", "-R" })
        {
            auto reader { audioManager.getReaderFor (fixture.other.getChildFile (juce::String ("pad") + suffix + ".wav")) };
            require (reader != nullptr && reader->numChannels == 1 && reader->lengthInSamples == 4800, juce::String ("pad") + suffix + ".wav is not a mono copy");
        }
        require (Cli::SampleCommands::splitStereo ({ stereoFile, false, false }).errorCode == Cli::ErrorCode::refused, "existing outputs need --overwrite");
        require (Cli::SampleCommands::splitStereo ({ stereoFile, true, false }).isOk () && fixture.getNumTrashed () == 2, "--overwrite should trash the old outputs");
        require (Cli::SampleCommands::mixToMono ({ stereoFile, false, false }).isOk () && fixture.other.getChildFile ("pad-mono.wav").existsAsFile (), "mix to mono failed");
        writeIntegerWav (fixture.other.getChildFile ("mono.wav"), 1);
        require (Cli::SampleCommands::splitStereo ({ fixture.other.getChildFile ("mono.wav"), false, false }).errorCode == Cli::ErrorCode::invalidValue, "a mono file can not be split");
    }

    void testImportAndUnused ()
    {
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("TestPreset") };
        writeIntegerWav (fixture.other.getChildFile ("new.wav"), 1);
        writeAiff (fixture.other.getChildFile ("old.aif"));
        const auto imported { Cli::SampleCommands::importSamples ({ folder, { fixture.other.getChildFile ("new.wav"), fixture.other.getChildFile ("old.aif") }, false }) };
        require (imported.isOk () && folder.getChildFile ("new.wav").existsAsFile () && folder.getChildFile ("old.wav").existsAsFile (), "import should copy new.wav and convert old.aif");
        require (fixture.other.getChildFile ("old.aif").existsAsFile (), "the imported source should be left alone");
        writeIntegerWav (fixture.other.getChildFile ("new.wav"), 2);
        require (Cli::SampleCommands::importSamples ({ folder, { fixture.other.getChildFile ("new.wav") }, false }).errorCode == Cli::ErrorCode::refused, "a different file with the same name should be refused");

        const auto unused { Cli::SampleCommands::unused ({ folder, false, false }) };
        juce::StringArray unusedNames;
        for (const auto& file : *unused.data ["unused"].getArray ())
            unusedNames.add (juce::File (file.toString ()).getFileName ());
        require (unusedNames.contains ("new.wav") && unusedNames.contains ("808 Claps.wav") && ! unusedNames.contains ("1.wav"), "unused samples are wrong: " + unusedNames.joinIntoString (", "));
        require (Cli::SampleCommands::unused ({ folder, true, false }).isOk () && fixture.getNumTrashed () == unusedNames.size () && ! folder.getChildFile ("new.wav").exists (), "--trash should trash every unused sample");
        require (folder.getChildFile ("1.wav").existsAsFile (), "a used sample was removed");
    }

    ////////////////////////////////////////////////////////////////////
    // zones
    ////////////////////////////////////////////////////////////////////
    Cli::CommandResult runZone (juce::File presetFile, Cli::ZoneCommands::Operation operation, int channel, int zone, int count = 0, bool allowDataLoss = false)
    {
        Cli::ZoneCommands::ZoneArgs zoneArgs;
        zoneArgs.presetFile = presetFile;
        zoneArgs.operation = operation;
        zoneArgs.channel = channel;
        zoneArgs.zone = zone;
        zoneArgs.count = count;
        zoneArgs.writeOptions = writeOptions ();
        zoneArgs.writeOptions.allowDataLoss = allowDataLoss;
        return Cli::ZoneCommands::run (zoneArgs);
    }

    void testExtendedSettingsFollowZonesAndChannels ()
    {
        // as on the module, a zone's extended settings move with the zone, and a channel's with the channel
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("ExtendedFirmware") };
        const auto presetFile { folder.getChildFile ("prst001.yml") };
        const auto originalText { readFile (presetFile) };
        auto restore = [&presetFile, &originalText] { require (presetFile.replaceWithText (originalText), "could not restore the preset"); };
        using Operation = Cli::ZoneCommands::Operation;
        using CopyWhat = Cli::BuildCommands::CopyWhat;

        // zone 1 has its own filter, zone 2 its own EQ
        require (runZone (presetFile, Operation::remove, 1, 1).isOk (), "zone delete failed");
        auto lines { readExtraLines (presetFile) };
        require (lines.contains ("EQ1Z1 : 1 0 150 0 0 1000 60 0 10021 0 0") && ! lines.joinIntoString ("\n").contains ("FILT1Z") && ! lines.joinIntoString ("\n").contains ("EQ1Z2"),
                 "deleting zone 1 should remove its filter, and move zone 2's EQ to zone 1: " + lines.joinIntoString (" | "));
        restore ();

        require (runZone (presetFile, Operation::flip, 1, 1, 2).isOk (), "zone flip failed");
        lines = readExtraLines (presetFile);
        require (lines.contains ("EQ1Z1 : 1 0 150 0 0 1000 60 0 10021 0 0") && lines.contains ("FILT1Z2 : 6 2997 55 50"), "flipping should swap the zones' settings: " + lines.joinIntoString (" | "));
        restore ();

        require (runZone (presetFile, Operation::duplicate, 1, 2).isOk (), "zone duplicate failed");
        lines = readExtraLines (presetFile);
        require (lines.contains ("EQ1Z2 : 1 0 150 0 0 1000 60 0 10021 0 0") && lines.contains ("EQ1Z3 : 1 0 150 0 0 1000 60 0 10021 0 0") && lines.contains ("FILT1Z1 : 6 2997 55 50"),
                 "duplicating zone 2 should give the copy its EQ: " + lines.joinIntoString (" | "));
        restore ();

        require (Cli::BuildCommands::copyChannel ({ presetFile, 1, { 3 }, CopyWhat::settings, writeOptions () }).isOk (), "channel copy failed");
        lines = readExtraLines (presetFile);
        require (lines.contains ("EQ3 : 1 80 150 30 0 1000 -45 12 10021 0 0") && lines.contains ("FILTR3 : -120") && lines.contains ("Grain3 : 0 800 400 20 0 0 25 50 100 0 0 -60") &&
                 lines.contains ("TimeLock3 : 1 3 0 -4 0") && ! lines.joinIntoString ("\n").contains ("EQ3Z"),
                 "copying channel 1's settings should copy its extended settings, but not Grain On or its zones': " + lines.joinIntoString (" | "));
        require (Cli::BuildCommands::copyChannel ({ presetFile, 1, { 3 }, CopyWhat::zones, writeOptions () }).isOk (), "channel copy of zones failed");
        lines = readExtraLines (presetFile);
        require (lines.contains ("EQ3Z2 : 1 0 150 0 0 1000 60 0 10021 0 0") && lines.contains ("FILT3Z1 : 6 2997 55 50"), "copying channel 1's zones should copy their settings: " + lines.joinIntoString (" | "));
        restore ();

        require (runZone (presetFile, Operation::clear, 1, 0).isOk (), "zone clear failed");
        require (! readExtraLines (presetFile).joinIntoString ("\n").contains ("1Z"), "clearing the zones should clear their settings: " + readExtraLines (presetFile).joinIntoString (" | "));
    }

    void testExtendedCopyPasteDefaultRevert ()
    {
        // the editor's channel and zone Copy, Paste, Default, and Revert carry the extended settings through the EditManager
        const auto presetFile { getTestDataFolder ().getChildFile ("ExtendedFirmware/prst001.yml") };
        const auto loadedPreset { Cli::PresetFiles::load (presetFile) };
        Cli::EditSession editSession (presetFile.getParentDirectory ());
        editSession.load (loadedPreset.presetVT);
        auto& editManager { editSession.getEditManager () };
        auto lines = [&editSession] { return juce::StringArray::fromLines (PresetProperties (editSession.getPresetVT (), PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no).getExtraLines ()); };

        editManager.copyExtendedChannelSettings (0);
        editManager.pasteExtendedChannelSettings (5);
        editManager.copyExtendedZoneSettings (0, 1);
        editManager.pasteExtendedZoneSettings (5, 3);
        require (lines ().contains ("EQ6 : 1 80 150 30 0 1000 -45 12 10021 0 0") && lines ().contains ("Grain6 : 0 800 400 20 0 0 25 50 100 0 0 -60") &&
                 lines ().contains ("EQ6Z4 : 1 0 150 0 0 1000 60 0 10021 0 0") && ! lines ().joinIntoString ("\n").contains ("FILT6Z"),
                 "paste should put the held channel and zone settings, without Grain On: " + lines ().joinIntoString (" | "));

        editManager.resetExtendedChannelSettings (0);
        require (! lines ().joinIntoString ("\n").contains ("EQ1 :") && ! lines ().joinIntoString ("\n").contains ("Grain1 ") && lines ().contains ("EQ1Z2 : 1 0 150 0 0 1000 60 0 10021 0 0"),
                 "Default should reset the channel's own settings, and keep its zones': " + lines ().joinIntoString (" | "));
        editManager.revertExtendedChannelSettings (0, loadedPreset.presetVT);
        require (lines ().contains ("EQ1 : 1 80 150 30 0 1000 -45 12 10021 0 0") && lines ().contains ("Grain1 : 1 800 400 20 0 0 25 50 100 0 0 -60") && lines ().contains ("TimeLock1 : 1 3 0 -4 0"),
                 "Revert should bring back the channel's settings as loaded, Grain On too: " + lines ().joinIntoString (" | "));
    }

    void testExtendedPlaybackEdits ()
    {
        // firmware 1.3.0's Poly, Ping-Pong, and Reverse CV can be read and edited. Ping-Pong sets the stock Loop Mode to Loop, and
        // a Reverse CV input the stock Reverse off, as the module does, through a8cli and through the application's EditManager
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("ExtendedFirmware/prst002.yml") };
        require (presetFile.replaceWithText (readFile (presetFile).trimEnd () + "\r\n  MixFX15 : 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0\r\n  MixFX16 : 2 4 0 0 0 0 0 0 0 0 0 0 0 0 0 0"),
                 "could not write the preset");
        require (static_cast<int> (showChannel (presetFile, 1, "Poly")) == 1 && static_cast<bool> (showChannel (presetFile, 1, "PingPong")) &&
                 showChannel (presetFile, 1, "ReverseCv").toString () == "1A", "channel 1's Poly, Ping-Pong, and Reverse CV should be read");

        require (Cli::PresetCommands::set ({ presetFile, { { "channel.2.Reverse", "1" }, { "channel.2.LoopMode", "No Loop" } }, writeOptions () }).isOk (), "could not set up channel 2");
        const auto edited { Cli::PresetCommands::set ({ presetFile, { { "channel.2.Poly", "On" }, { "channel.2.PingPong", "On" }, { "channel.2.ReverseCv", "2B" } }, writeOptions () }) };
        require (edited.isOk (), "the edits should not need --allow-data-loss: " + edited.errorMessage);
        require (static_cast<int> (showChannel (presetFile, 2, "LoopMode")) == 1 && ! static_cast<bool> (showChannel (presetFile, 2, "Reverse")),
                 "Ping-Pong should set Loop Mode to Loop, and Reverse CV turn Reverse off");
        const auto lines { readExtraLines (presetFile) };
        require (lines.contains ("MixFX15 : 0 0 0 0 0 0 0 0 1 1 0 0 0 0 0 0") && lines.contains ("MixFX16 : 2 4 2 8 0 0 0 0 0 0 0 0 0 0 0 0") &&
                 ! lines.joinIntoString ("\n").contains ("MixFX1 :"), "the bytes should be set, and the mix settings left at their defaults: " + lines.joinIntoString (" | "));

        // the application's editor
        const auto loadedPreset { Cli::PresetFiles::load (presetFile) };
        Cli::EditSession editSession (presetFile.getParentDirectory ());
        editSession.load (loadedPreset.presetVT);
        PresetProperties presetProperties (editSession.getPresetVT (), PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
        ChannelProperties channel3 (presetProperties.getChannelVT (2), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no);
        channel3.setReverse (true, false);
        editSession.getEditManager ().setExtendedValue (*ExtendedParameterList::findParameter (ExtendedParameterList::Scope::channel, "PingPong"), 2, 0, true);
        editSession.getEditManager ().setExtendedValue (*ExtendedParameterList::findParameter (ExtendedParameterList::Scope::channel, "ReverseCv"), 2, 0, "3C");
        const auto settings { ExtendedSettings::fromPreset (editSession.getPresetVT ()) };
        require (settings.getPingPong (2) && settings.getReverseCvSource (2) == 8 && channel3.getLoopMode () == 1 && ! channel3.getReverse (),
                 "the editor should set Ping-Pong and Reverse CV with the stock settings they need");
    }

    void testExtendedValuesThroughEditManager ()
    {
        // the application's editor sets one extended setting at a time through the EditManager
        const auto presetFile { getTestDataFolder ().getChildFile ("ExtendedFirmware/prst001.yml") };
        const auto loadedPreset { Cli::PresetFiles::load (presetFile) };
        Cli::EditSession editSession (presetFile.getParentDirectory ());
        editSession.load (loadedPreset.presetVT);
        auto& editManager { editSession.getEditManager () };
        PresetProperties presetProperties (editSession.getPresetVT (), PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
        auto lines = [&presetProperties] { return juce::StringArray::fromLines (presetProperties.getExtraLines ()); };
        using ExtendedParameterList::Scope;
        auto parameter = [] (Scope scope, const char* name) -> const ExtendedParameterList::Parameter& { return *ExtendedParameterList::findParameter (scope, name); };

        // the firmware's limits: a shelf goes to 10 dB
        editManager.setExtendedValue (parameter (Scope::channel, "EqHighGain"), 0, 0, 15.0);
        require (lines ().contains ("EQ1 : 1 80 150 30 0 1000 -45 12 10021 100 0"), "a shelf's gain should be limited to 10 dB: " + lines ().joinIntoString (" | "));

        // a zone that follows its channel takes a copy of the channel's EQ, then the edit
        editManager.setExtendedValue (parameter (Scope::zone, "EqMidGain"), 0, 3, -3.0);
        require (lines ().contains ("EQ1Z4 : 1 80 150 30 0 1000 -30 12 10021 100 0"), "the zone should have a copy of the channel's EQ, edited: " + lines ().joinIntoString (" | "));
        editManager.setExtendedZoneOwn (0, 3, true, false);
        require (! lines ().joinIntoString ("\n").contains ("EQ1Z4"), "a zone that follows its channel again has no EQ line");
        editManager.setExtendedZoneOwn (0, 3, false, true);
        require (lines ().contains ("FILT1Z4 : 1 798 55 50") && lines ().contains ("FILTR1Z4 : -120"), "a zone given its own filter starts as a copy of the channel's: " + lines ().joinIntoString (" | "));
        editManager.setExtendedZoneOwn (0, 3, false, false);

        // the same value again leaves the lines alone
        struct ChangeCounter : public juce::ValueTree::Listener
        {
            int changes { 0 };
            void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { ++changes; }
        };
        ChangeCounter changeCounter;
        auto presetVT { editSession.getPresetVT () };
        presetVT.addListener (&changeCounter);
        editManager.setExtendedValue (parameter (Scope::channel, "EqHighGain"), 0, 0, 10.0);
        editManager.setExtendedValue (parameter (Scope::channel, "EqHpf"), 0, 0, 80);
        require (changeCounter.changes == 0, "setting the values the preset has should not rewrite its lines");

        // a newer layout is kept as it is
        presetProperties.setExtraLines ("ExtrasFormat : 4\nEQ1 : 1 2 3", false);
        require (! editManager.canEditExtendedSettings (), "a newer layout can not be edited");
        editManager.setExtendedValue (parameter (Scope::channel, "EqOn"), 0, 0, false);
        presetVT.removeListener (&changeCounter);
        require (presetProperties.getExtraLines () == "ExtrasFormat : 4\nEQ1 : 1 2 3" && changeCounter.changes == 1, "a newer layout should be left as it is");
    }

    void testZoneDeleteAndDuplicate ()
    {
        TestDataFixture fixture;
        // TestPreset/prst001.yml uses 1.wav to 8.wav in channel 1's eight zones
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst001.yml") };
        using Operation = Cli::ZoneCommands::Operation;
        require (runZone (presetFile, Operation::duplicate, 1, 3).errorCode == Cli::ErrorCode::refused, "duplicating in a full channel should be refused");
        const auto deleted { runZone (presetFile, Operation::remove, 1, 3) };
        require (deleted.isOk () && showZone (presetFile, 1, 3, "Sample").toString () == "4.wav" && showZone (presetFile, 1, 8, "Sample").toString ().isEmpty (), "zone 3 was not deleted");
        const auto duplicated { runZone (presetFile, Operation::duplicate, 1, 2) };
        require (duplicated.isOk () && showZone (presetFile, 1, 2, "Sample").toString () == "2.wav" && showZone (presetFile, 1, 3, "Sample").toString () == "2.wav", "zone 2 was not duplicated");
        const auto top { static_cast<double> (showZone (presetFile, 1, 1, "MinVoltage")) };
        const auto bottom { static_cast<double> (showZone (presetFile, 1, 3, "MinVoltage")) };
        const auto middle { static_cast<double> (showZone (presetFile, 1, 2, "MinVoltage")) };
        require (middle < top && middle > bottom, "the duplicate's voltage should be between its neighbours");
        require (runZone (presetFile, Operation::duplicate, 1, 1).errorCode == Cli::ErrorCode::refused, "zone 1 can not be duplicated");
    }

    void testZoneFlipExplodeClear ()
    {
        TestDataFixture fixture;
        using Operation = Cli::ZoneCommands::Operation;
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst001.yml") };
        const auto firstVoltage { showZone (presetFile, 1, 1, "MinVoltage") };
        require (runZone (presetFile, Operation::flip, 1, 1, 3).isOk (), "flip failed");
        require (showZone (presetFile, 1, 1, "Sample").toString () == "3.wav" && showZone (presetFile, 1, 3, "Sample").toString () == "1.wav", "flip did not reverse the zones");
        require (showZone (presetFile, 1, 1, "MinVoltage") == firstVoltage, "flipping should keep each position's voltage");
        require (runZone (presetFile, Operation::flip, 1, 7, 3).errorCode == Cli::ErrorCode::valueOutOfRange, "only 2 zones can be flipped from zone 7");

        // TestPreset/prst069.yml has one zone, using 67.wav
        const auto singleFile { fixture.data.getChildFile ("TestPreset/prst069.yml") };
        require (runZone (singleFile, Operation::explode, 1, 1, 4).isOk (), "explode failed");
        AudioManager audioManager;
        const auto length { audioManager.getReaderFor (fixture.data.getChildFile ("TestPreset/67.wav"))->lengthInSamples };
        require (showZone (singleFile, 1, 4, "Sample").toString () == "67.wav" && static_cast<juce::int64> (showZone (singleFile, 1, 4, "SampleStart")) == 3 * (length / 4), "explode did not slice the sample");
        require (juce::exactlyEqual (static_cast<double> (showZone (singleFile, 1, 4, "MinVoltage")), -5.0), "the last slice should be at -5V");
        require (runZone (singleFile, Operation::explode, 1, 2, 2).errorCode == Cli::ErrorCode::refused, "exploding over used zones needs --allow-data-loss");

        require (runZone (singleFile, Operation::clear, 1, 0).isOk () && showZone (singleFile, 1, 1, "Sample").toString ().isEmpty (), "clear did not delete the zones");
        require (runZone (singleFile, Operation::remove, 1, 1).errorCode == Cli::ErrorCode::refused, "an empty zone can not be deleted");
    }

    ////////////////////////////////////////////////////////////////////
    // archives
    ////////////////////////////////////////////////////////////////////
    void testExportAndImport ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst001.yml") };
        const auto archiveFile { fixture.root.getChildFile ("kit.zip") };
        const auto exported { Cli::PresetCommands::exportArchive ({ presetFile, archiveFile, false, writeOptions () }) };
        require (exported.isOk () && juce::ZipFile (archiveFile).getNumEntries () == 9, "the archive should hold the preset and 8 samples");
        require (Cli::PresetCommands::exportArchive ({ presetFile, archiveFile, false, writeOptions () }).errorCode == Cli::ErrorCode::refused, "an existing archive needs --overwrite");

        Cli::PresetCommands::ImportArgs importArgs;
        importArgs.archiveFile = archiveFile;
        importArgs.folder = fixture.other;
        importArgs.writeOptions = writeOptions (true);
        require (Cli::PresetCommands::importArchive (importArgs).isOk () && fixture.other.getNumberOfChildFiles (juce::File::findFiles) == 0, "a dry run import wrote files");
        importArgs.writeOptions = writeOptions ();
        const auto imported { Cli::PresetCommands::importArchive (importArgs) };
        require (imported.isOk (), "import failed: " + imported.errorMessage);
        const auto importedFile { fixture.other.getChildFile ("prst001.yml") };
        require (Cli::PresetCommands::diff ({ presetFile, importedFile }).data ["identical"], "the imported preset differs");
        for (auto sampleNumber { 1 }; sampleNumber <= 8; ++sampleNumber)
            require (Cli::FileOps::haveSameContents (fixture.data.getChildFile ("TestPreset/" + juce::String (sampleNumber) + ".wav"), fixture.other.getChildFile (juce::String (sampleNumber) + ".wav")),
                     juce::String (sampleNumber) + ".wav was not extracted exactly");

        const auto again { Cli::PresetCommands::importArchive (importArgs) };
        require (again.isOk () && static_cast<int> (again.data ["number"]) == 2 && again.data ["samplesAlreadyThere"].size () == 8, "a second import should use the next number and the samples already there");

        writeIntegerWav (fixture.other.getChildFile ("5.wav"), 2);
        require (Cli::PresetCommands::importArchive (importArgs).errorCode == Cli::ErrorCode::refused && ! fixture.other.getChildFile ("prst003.yml").exists (),
                 "an import that would overwrite a different sample should be refused");
    }

    ////////////////////////////////////////////////////////////////////
    // the code the application runs, through the refactored paths
    ////////////////////////////////////////////////////////////////////
    void testEditManagerReportsAssignFailures ()
    {
        // the editor shows these messages in an alert window. here they are collected
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("TestPreset") };
        writeIntegerWav (fixture.other.getChildFile ("1.wav"), 1); // a different file with the name of a sample in the folder
        Cli::EditSession editSession (folder);
        editSession.load (Cli::PresetFiles::load (folder.getChildFile ("prst069.yml")).presetVT);
        const auto before { editSession.getPresetVT ().createCopy () };
        const auto assigned { editSession.getEditManager ().assignSamples (1, 0, { fixture.other.getChildFile ("1.wav").getFullPathName () }) };
        const auto messages { editSession.takeUserMessages () };
        require (! assigned, "assigning over a different sample should fail");
        require (messages.size () == 1 && messages [0].startsWith ("Assign Samples Failed: ") && messages [0].contains ("No zones were changed."), "the failure message is wrong: " + messages.joinIntoString ("|"));
        require (Cli::PresetEdits::diffPresets (before, editSession.getPresetVT ()).empty (), "a failed assignment changed zones");

        // without a callback (as before the application sets one) a failure is still handled
        EditManager& editManager { editSession.getEditManager () };
        editManager.onUserMessage = nullptr;
        require (! editManager.assignSamples (1, 0, { fixture.other.getChildFile ("1.wav").getFullPathName () }), "the failure should not depend on the callback");
    }

    void testChannelRevert ()
    {
        // the channel tools' Revert puts back that channel's settings as loaded, and leaves the other channels' edits alone
        const auto loadedPresetVT { Cli::PresetFiles::load (getTestDataFolder ().getChildFile ("TestPreset/prst001.yml")).presetVT.createCopy () };
        PresetProperties loadedPreset (loadedPresetVT, PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
        for (auto channelIndex { 0 }; channelIndex < 8; ++channelIndex)
            ChannelProperties (loadedPreset.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no).setPitch (channelIndex - 3.5, false);

        Cli::EditSession editSession (getTestDataFolder ().getChildFile ("TestPreset"));
        editSession.load (loadedPresetVT);
        PresetProperties editedPreset (editSession.getPresetVT (), PresetProperties::WrapperType::client, PresetProperties::EnableCallbacks::no);
        auto editedPitch = [&editedPreset] (int channelIndex)
        {
            return ChannelProperties (editedPreset.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no).getPitch ();
        };
        for (auto channelIndex { 0 }; channelIndex < 8; ++channelIndex)
            ChannelProperties (editedPreset.getChannelVT (channelIndex), ChannelProperties::WrapperType::client, ChannelProperties::EnableCallbacks::no).setPitch (4.0, false);

        editSession.getEditManager ().revertChannelSettings (2, loadedPresetVT);
        require (juce::exactlyEqual (editedPitch (2), -1.5), "Revert should put back channel 3's own settings, not channel 1's. its pitch is " + juce::String (editedPitch (2)));
        require (juce::exactlyEqual (editedPitch (0), 4.0) && juce::exactlyEqual (editedPitch (3), 4.0), "Revert should leave the other channels as they are");
    }

    void testValidatorAutoRename ()
    {
        // the validator window's automatic rename: the presets that use a renamed sample get its new name, a folder's name
        // is shortened to 31 characters, and a folder is renamed after the files in it
        TestDataFixture fixture;
        const auto folder { fixture.root.getChildFile ("A folder with a name longer than thirty one characters") };
        require (fixture.data.getChildFile ("TestPreset").copyDirectoryTo (folder), "could not copy TestPreset");
        const juce::String longSampleName { "a sample with a name longer than forty seven characters.wav" };
        const auto longSample { folder.getChildFile (longSampleName) };
        require (folder.getChildFile ("3.wav").moveFileTo (longSample), "could not rename 3.wav");
        std::map<juce::String, juce::ValueTree> presetsBefore;
        for (const auto& presetFile : Cli::PresetFiles::findPresetFiles (folder))
        {
            require (presetFile.replaceWithText (readFile (presetFile).replace ("Sample : 3.wav", "Sample : " + longSampleName)), "could not edit " + presetFile.getFileName ());
            presetsBefore [presetFile.getFileName ()] = Cli::PresetFiles::load (presetFile).presetVT;
        }
        const auto numUsing { FixerHelpers::findSampleReferences (folder, longSampleName).size () };
        require (numUsing == 4, "4 presets should use the long sample, not " + juce::String (numUsing));

        // the folder first, as the validator lists it
        const auto errors { FixerHelpers::autoRename (std::vector<juce::File> { folder, longSample }) };
        require (errors.isEmpty (), "the renames should work: " + errors.joinIntoString ("; "));
        require (! folder.exists (), "the folder should be renamed");
        juce::File newFolder;
        for (const auto& entry : juce::RangedDirectoryIterator (fixture.root, false, "A*", juce::File::findDirectories))
            newFolder = entry.getFile ();
        require (newFolder.isDirectory () && newFolder.getFileName ().length () <= 31, "a folder's name should be at most 31 characters, not '" + newFolder.getFileName () + "'");
        juce::File newSample;
        for (const auto& entry : juce::RangedDirectoryIterator (newFolder, false, "a*.wav", juce::File::findFiles))
            newSample = entry.getFile ();
        require (newSample.existsAsFile () && newSample.getFileName ().length () <= 47, "the sample should be renamed, in the renamed folder");

        require (FixerHelpers::findSampleReferences (newFolder, longSampleName).empty (), "no preset should use the old name");
        require (FixerHelpers::findSampleReferences (newFolder, newSample.getFileName ()).size () == numUsing, "the presets should use the new name");
        for (const auto& presetFile : Cli::PresetFiles::findPresetFiles (newFolder))
        {
            const auto loaded { Cli::PresetFiles::load (presetFile) };
            require (! loaded.hasParseErrors (), presetFile.getFileName () + " should be read without errors");
            for (const auto& change : Cli::PresetEdits::diffPresets (presetsBefore [presetFile.getFileName ()], loaded.presetVT))
                require (change.path.endsWith (".Sample") && change.newValue.toString () == newSample.getFileName (), presetFile.getFileName () + " should only get the new sample name, not " + change.path);
        }

        // a preset with lines that can not be read is not saved, so the sample is not renamed
        const auto badPreset { newFolder.getChildFile ("prst001.yml") };
        require (badPreset.replaceWithText (readFile (badPreset).replace ("  Channel 1 :", "  Channel 1 :\n    NotAParameter : 1")), "could not edit prst001.yml");
        const auto badPresetText { readFile (badPreset) };
        require (FixerHelpers::renameSample (newSample, newFolder.getChildFile ("short.wav")).isNotEmpty (), "a rename should be refused when a preset using the sample has parse errors");
        require (newSample.existsAsFile () && readFile (badPreset) == badPresetText, "nothing should change when the rename is refused");
    }

    void testDeleteFolderAsTheFileViewDoesIt ()
    {
        // the file view's Delete moves a folder to the trash with what is in it. it used to remove only an empty folder, for good
        TestDataFixture fixture;
        const auto folder { fixture.root.getChildFile ("Drums") };
        require (fixture.data.getChildFile ("TestPreset").copyDirectoryTo (folder), "could not copy TestPreset");
        const auto numFiles { folder.getNumberOfChildFiles (juce::File::findFiles) };
        require (Trash::moveToTrash (folder), "a folder that is not empty should be moved to the trash");
        require (! folder.exists (), "the folder should be gone from the card");
        const auto trashedFolder { fixture.trash.getChildFile ("Drums") };
        require (trashedFolder.isDirectory () && trashedFolder.getNumberOfChildFiles (juce::File::findFiles) == numFiles, "the folder should be in the trash, with its files");

        const auto emptyFolder { fixture.root.getChildFile ("Empty") };
        require (emptyFolder.createDirectory () && Trash::moveToTrash (emptyFolder) && fixture.trash.getChildFile ("Empty").isDirectory (), "an empty folder should be moved to the trash too");
    }

    void testRenameDialogKeepsTheExtension ()
    {
        // the validator's Rename dialog: a name typed without an extension keeps the file's, a folder's name is as typed
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("TestPreset") };
        const auto sample { folder.getChildFile ("3.wav") };
        require (FixerHelpers::getNameKeepingExtension (sample, "three") == "three.wav", "'three' should become three.wav, not " + FixerHelpers::getNameKeepingExtension (sample, "three"));
        require (FixerHelpers::getNameKeepingExtension (sample, "three.aif") == "three.aif", "a typed extension should be kept");
        require (FixerHelpers::getNameKeepingExtension (folder, "Kit") == "Kit", "a folder should get the name as typed");

        // the dialog renames through renameSample, so the presets get the name with its extension
        const auto newName { FixerHelpers::getNameKeepingExtension (sample, "three") };
        require (FixerHelpers::renameSample (sample, folder.getChildFile (newName)).isEmpty (), "the rename should work");
        require (FixerHelpers::findSampleReferences (folder, "three.wav").size () == 4, "the presets should use three.wav");
    }

    void testRenameDialogNameLimits ()
    {
        // the validator's Rename dialog only renames to a name the module accepts, counting the extension it adds
        const auto sample { getTestDataFolder ().getChildFile ("TestPreset/3.wav") };
        const auto typedName { juce::String::repeatedString ("a", 47) };
        const auto newName { FixerHelpers::getNameKeepingExtension (sample, typedName) };
        require (FixerHelpers::getNameProblem (newName, 47).contains ("longer than 47"), "47 typed characters and .wav should be too long for a sample");
        require (FixerHelpers::getNameProblem (FixerHelpers::getNameKeepingExtension (sample, juce::String::repeatedString ("a", 43)), 47).isEmpty (), "43 characters and .wav should fit");
        require (FixerHelpers::getNameProblem ("kick*.wav", 47).contains ("'*'"), "a character the module does not accept should be named");
        require (FixerHelpers::getNameProblem (juce::String::repeatedString ("f", 32), 31).isNotEmpty () && FixerHelpers::getNameProblem ("Kit", 31).isEmpty (), "a folder's name has at most 31 characters");
    }

    void testValidatorFindsMacMetadata ()
    {
        // the validator lists ._ files and .DS_Store, with a fix that deletes them. the application's validator now checks
        // the folder as DirectoryScan lists it, as a8cli does, since the directory tree it had hides ._ files on macOS
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("TestPreset") };
        require (folder.getChildFile ("._1.wav").replaceWithText ("attributes") && folder.getChildFile (".DS_Store").replaceWithText ("finder"), "could not write the metadata");
        Cli::ValidateCommands::ValidateArgs validateArgs;
        validateArgs.folder = folder;
        const auto result { Cli::ValidateCommands::validate (validateArgs) };
        std::vector<juce::File> metadataFiles;
        for (const auto& resultEntry : *result.data ["results"].getArray ())
            for (const auto& fix : *resultEntry ["fixes"].getArray ())
                if (fix ["type"].toString () == FixerEntryProperties::FixerTypeRemoveMacMetadata)
                {
                    require (resultEntry ["type"].toString () == "warning" && resultEntry ["text"].toString ().contains ("macOS metadata"), "metadata should be a warning");
                    metadataFiles.emplace_back (fix ["file"].toString ());
                }
        require (metadataFiles.size () == 2, "._1.wav and .DS_Store should each have a fix, found " + juce::String (static_cast<int> (metadataFiles.size ())));

        // only metadata is deleted, even when other files are passed
        metadataFiles.emplace_back (folder.getChildFile ("1.wav"));
        require (FixerHelpers::removeMacMetadata (metadataFiles).isEmpty (), "the metadata should be deleted");
        require (! folder.getChildFile ("._1.wav").exists () && ! folder.getChildFile (".DS_Store").exists (), "the metadata should be gone");
        require (folder.getChildFile ("1.wav").existsAsFile () && fixture.getNumTrashed () == 0, "1.wav should be kept, and nothing trashed");
    }

    // set A8_FAT_DIR to a folder on a FAT or exFAT volume (a card, or a disk image) to check that the application's writes
    // there leave no ._ files, otherwise this test is skipped
    void testFatVolumeWrites ()
    {
        const auto folderPath { juce::SystemStats::getEnvironmentVariable ("A8_FAT_DIR", {}) };
        if (folderPath.isEmpty ())
        {
            std::cout << "  SKIP: A8_FAT_DIR is not set\n";
            return;
        }
        const juce::File fatFolder { folderPath };
        require (fatFolder.isDirectory () && DirectoryScan::storesAttributesInAppleDoubleFiles (fatFolder), "A8_FAT_DIR is not a folder on a FAT or exFAT volume: " + folderPath);
        TestDataFixture fixture;
        const auto folder { fatFolder.getNonexistentChildFile ("A8CliTests", "") };
        struct RemoveFolder { juce::File folder; ~RemoveFolder () { folder.deleteRecursively (); folder.getSiblingFile ("._" + folder.getFileName ()).deleteFile (); } } removeFolder { folder };

        // set up with plain copies, which do get ._ files, then remove those
        const auto testPreset { fixture.data.getChildFile ("TestPreset") };
        const auto longFolder { folder.getChildFile ("A folder with a name longer than thirty one characters") };
        require (folder.createDirectory () && longFolder.createDirectory () && folder.getChildFile ("Imported").createDirectory (), "could not create the folders");
        for (const auto& name : { "prst001.yml", "1.wav", "2.wav", "3.wav", "67_stereo.wav" })
            require (testPreset.getChildFile (name).copyFileTo (folder.getChildFile (name)), juce::String ("could not copy ") + name);
        for (const auto& metadata : DirectoryScan::findMacMetadata (folder))
            metadata.deleteFile ();
        require (DirectoryScan::findMacMetadata (folder).isEmpty (), "the set up should leave no ._ files");

        // what the application writes
        const auto loaded { Cli::PresetFiles::load (folder.getChildFile ("prst001.yml")) };
        Assimil8orPreset assimil8orPreset;
        assimil8orPreset.write (folder.getChildFile ("prst010.yml"), loaded.presetVT);
        require (folder.getChildFile ("prst010.yml").moveFileTo (folder.getChildFile ("prst011.yml")) && Assimil8orPreset::renumber (folder.getChildFile ("prst011.yml")), "could not move prst010.yml");
        DirectoryScan::removeAppleDoubleFile (folder.getChildFile ("prst011.yml"));
        juce::StringArray midiLines;
        fixture.data.getChildFile ("midi1.yml").readLines (midiLines);
        MidiSetupFile midiSetupFile;
        midiSetupFile.write (folder.getChildFile ("midi1.yml"), midiSetupFile.parse (midiLines));
        AudioManager audioManager;
        writeIntegerWav (fixture.other.getChildFile ("kick.wav"), 1);
        writeAiff (fixture.other.getChildFile ("tone.aif"));
        for (const auto& source : { fixture.other.getChildFile ("kick.wav"), fixture.other.getChildFile ("tone.aif") })
            require (audioManager.stageSampleForPreset (source, folder, [] (juce::File) { return false; }).errorMessage.isEmpty (), "could not stage " + source.getFileName ());
        audioManager.mixStereoToMono (folder.getChildFile ("67_stereo.wav"));
        audioManager.splitStereoIntoTwoMono (folder.getChildFile ("67_stereo.wav"));
        require (PresetArchive::exportArchive (folder.getChildFile ("kit.zip"), loaded.presetVT, { folder.getChildFile ("1.wav"), folder.getChildFile ("2.wav") }), "could not export");
        require (PresetArchive::importArchive (folder.getChildFile ("kit.zip"), folder.getChildFile ("Imported"), [] (juce::ValueTree) {}).isEmpty (), "could not import");
        require (FixerHelpers::renameSample (folder.getChildFile ("3.wav"), folder.getChildFile ("three.wav")).isEmpty (), "could not rename 3.wav");
        require (FixerHelpers::autoRename (longFolder).isEmpty (), "could not rename the long folder");

        juce::StringArray left;
        for (const auto& metadata : DirectoryScan::findMacMetadata (folder))
            left.add (metadata.getFileName ());
        require (left.isEmpty (), "the application's writes left ._ files: " + left.joinIntoString (", "));
    }

    void testPresetArchiveAsTheEditorUsesIt ()
    {
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("TestPreset") };
        const auto loaded { Cli::PresetFiles::load (folder.getChildFile ("prst001.yml")) };
        std::set<juce::File> sampleFiles;
        for (auto sampleNumber { 1 }; sampleNumber <= 8; ++sampleNumber)
            sampleFiles.insert (folder.getChildFile (juce::String (sampleNumber) + ".wav"));
        const auto archiveFile { fixture.root.getChildFile ("editor.zip") };
        require (PresetArchive::exportArchive (archiveFile, loaded.presetVT, sampleFiles), "the archive should be written");
        const auto archiveSize { archiveFile.getSize () };
        {
            juce::ZipFile zipFile (archiveFile);
            require (zipFile.getNumEntries () == 9 && zipFile.getEntry (0)->filename == "editor.yml", "the archive should hold editor.yml and 8 samples");
        }
        require (fixture.root.getNumberOfChildFiles (juce::File::findDirectories, "temp_*") == 0, "the temporary folder was left behind");

        // the editor's file chooser asks before an existing file is replaced. it is replaced, not appended to
        require (archiveFile.replaceWithText (juce::String::repeatedString ("x", 4096)), "could not write over editor.zip");
        require (PresetArchive::exportArchive (archiveFile, loaded.presetVT, sampleFiles), "the archive should be written over the old file");
        require (archiveFile.getSize () == archiveSize && ! archiveFile.loadFileAsString ().startsWith ("xxxx"),
                 "the old file should be replaced, not appended to. it has " + juce::String (archiveFile.getSize ()) + " bytes instead of " + juce::String (archiveSize));
        require (fixture.root.getNumberOfChildFiles (juce::File::findFiles, "editor*") == 1, "the temporary archive was left behind");

        // a different sample of the same name is already there. it may be used by other presets, so nothing is imported
        writeIntegerWav (fixture.other.getChildFile ("3.wav"), 2);
        const auto otherSampleSize { fixture.other.getChildFile ("3.wav").getSize () };
        auto numPresets { 0 };
        juce::ValueTree importedVT;
        auto onPreset = [&numPresets, &importedVT] (juce::ValueTree presetVT) { ++numPresets; importedVT = presetVT.createCopy (); };
        const auto refusal { PresetArchive::importArchive (archiveFile, fixture.other, onPreset) };
        require (refusal.contains ("3.wav") && numPresets == 0, "the import should be refused, naming 3.wav");
        require (fixture.other.getChildFile ("3.wav").getSize () == otherSampleSize && ! fixture.other.getChildFile ("1.wav").exists (), "nothing should be extracted or replaced");

        // the same sample already there is kept as it is
        require (folder.getChildFile ("3.wav").copyFileTo (fixture.other.getChildFile ("3.wav")), "could not copy 3.wav");
        require (PresetArchive::importArchive (archiveFile, fixture.other, onPreset).isEmpty (), "the import should work");
        require (numPresets == 1 && Cli::PresetEdits::diffPresets (loaded.presetVT, importedVT).empty (), "the editor should get the exported preset");
        require (Cli::FileOps::haveSameContents (folder.getChildFile ("1.wav"), fixture.other.getChildFile ("1.wav")), "the samples should be extracted");
        require (fixture.other.getNumberOfChildFiles (juce::File::findDirectories, "temp_*") == 0, "the temporary folder was left behind");
    }

    ////////////////////////////////////////////////////////////////////
    // MIDI setups
    ////////////////////////////////////////////////////////////////////
    void testMidiShowAndSet ()
    {
        TestDataFixture fixture;
        const auto shown { Cli::MidiCommands::show ({ fixture.data, 1 }) };
        require (shown.isOk () && static_cast<bool> (shown.data ["setups"][0]["exists"]) && shown.data ["setups"][0]["labels"]["mode"].toString () == "Uni", "midi1.yml should be read, in Uni mode");
        require (static_cast<int> (shown.data ["setups"][0]["values"]["basicChannel"]) == 1, "the basic channel is shown as 1-16");
        const auto missing { Cli::MidiCommands::show ({ fixture.data, 2 }) };
        require (! static_cast<bool> (missing.data ["setups"][0]["exists"]) && static_cast<int> (missing.data ["setups"][0]["values"]["velocityDepth"]) == 32, "a missing setup has the defaults");

        // the mode comes first, and picks the first Multi assignment
        const auto set { Cli::MidiCommands::set ({ fixture.data, 1, { { "basicChannel", "10" }, { "mode", "multi" }, { "indexBaseKey", "C3" } }, false }) };
        require (set.isOk () && set.warnings.size () == 1, "set failed: " + set.errorMessage);
        const auto text { readFile (fixture.data.getChildFile ("midi1.yml")) };
        require (text.contains ("mode : 2") && text.contains ("assign : 10") && text.contains ("basicchannel : 9") && text.contains ("indexbasekey : 60"), "midi1.yml was not written as expected:\n" + text);

        require (Cli::MidiCommands::set ({ fixture.data, 1, { { "assign", "3" } }, false }).errorCode == Cli::ErrorCode::valueOutOfRange, "assignment 3 is not available in Multi mode");
        require (Cli::MidiCommands::set ({ fixture.data, 1, { { "velocityDepth", "200" } }, false }).errorCode == Cli::ErrorCode::valueOutOfRange, "velocity depth 200 is out of range");
        require (Cli::MidiCommands::set ({ fixture.data, 1, { { "volume", "3" } }, false }).errorCode == Cli::ErrorCode::unknownParameter, "volume is not a MIDI setup value");
        require (Cli::MidiCommands::set ({ fixture.data, 10, { { "mode", "1" } }, false }).errorCode == Cli::ErrorCode::valueOutOfRange, "there is no setup 10");

        const auto unchanged { Cli::MidiCommands::set ({ fixture.data, 1, { { "mode", "Multi" } }, false }) };
        require (unchanged.isOk () && unchanged.changes.empty () && readFile (fixture.data.getChildFile ("midi1.yml")) == text, "setting the same value should not write the file");

        const auto copied { Cli::MidiCommands::copy ({ fixture.data, 1, { 3, 4 }, false }) };
        require (copied.isOk () && copied.changes.size () == 2 && readFile (fixture.data.getChildFile ("midi4.yml")) == text, "copy should write midi3.yml and midi4.yml like midi1.yml");
    }

    ////////////////////////////////////////////////////////////////////
    // validate
    ////////////////////////////////////////////////////////////////////
    // a folder with one preset that uses three samples, and nothing wrong
    juce::File makeCleanFolder (TestDataFixture& fixture)
    {
        const auto folder { fixture.root.getChildFile ("card/Kit") };
        require (folder.createDirectory ().wasOk (), "could not create the folder");
        for (auto sampleNumber { 1 }; sampleNumber <= 3; ++sampleNumber)
            require (fixture.data.getChildFile ("TestPreset/" + juce::String (sampleNumber) + ".wav").copyFileTo (folder.getChildFile (juce::String (sampleNumber) + ".wav")), "could not copy a sample");
        Cli::PresetCommands::CreateArgs createArgs;
        createArgs.folder = folder;
        createArgs.name = "Clean";
        require (Cli::PresetCommands::create (createArgs).isOk (), "could not create the preset");
        require (Cli::PresetCommands::set ({ folder.getChildFile ("prst001.yml"), { { "channel.1.zone.1.Sample", "1.wav" }, { "channel.2.zone.1.Sample", "2.wav" }, { "channel.3.zone.1.Sample", "3.wav" } },
                                             writeOptions () }).isOk (), "could not assign the samples");
        return folder;
    }

    void testValidateCleanAndProblems ()
    {
        TestDataFixture fixture;
        const auto folder { makeCleanFolder (fixture) };
        Cli::ValidateCommands::ValidateArgs validateArgs;
        validateArgs.folder = folder.getParentDirectory ();
        const auto clean { Cli::ValidateCommands::validate (validateArgs) };
        require (clean.isOk () && ! clean.outcome.has_value () && static_cast<int> (clean.data ["summary"]["errors"]) == 0, "a clean card should have no errors");

        // the checks are the application's: a missing sample, a float WAV, a long name
        require (folder.getChildFile ("3.wav").deleteFile (), "could not remove 3.wav");
        writeFloatWav (folder.getChildFile ("float.wav"));
        require (folder.getChildFile ("1.wav").copyFileTo (folder.getChildFile ("a sample name that is much longer than forty seven characters.wav")), "could not copy");
        require (folder.getChildFile ("._1.wav").replaceWithText ("x") && folder.getParentDirectory ().getChildFile (".DS_Store").replaceWithText ("x"), "could not write the metadata");
        const auto problems { Cli::ValidateCommands::validate (validateArgs) };
        require (problems.isOk () && problems.outcome == Cli::ErrorCode::validationFailed && problems.getExitCode () == 5, "errors should give the VALIDATION_FAILED outcome");
        require (static_cast<int> (problems.data ["summary"]["errors"]) == 3, "expected 3 errors, got " + problems.data ["summary"]["errors"].toString ());
        require (static_cast<int> (problems.data ["summary"]["macosMetadata"]) == 2, "the ._ file and .DS_Store should be found");
    }

    void testValidateUnreadableSampleSize ()
    {
        // a preset's sample that can not be read as audio is reported with the sample's size, not the preset file's
        TestDataFixture fixture;
        const auto folder { makeCleanFolder (fixture) };
        const juce::String notAudio { "these bytes are not audio" };
        require (folder.getChildFile ("3.wav").replaceWithText (notAudio), "could not write 3.wav");
        Cli::ValidateCommands::ValidateArgs validateArgs;
        validateArgs.folder = folder.getParentDirectory ();
        const auto result { Cli::ValidateCommands::validate (validateArgs) };
        const auto expectedText { "'3.wav' unknown audio format. size = " + juce::String (notAudio.length ()) + "]" };
        auto numPresetsReporting { 0 };
        for (const auto& resultEntry : *result.data ["results"].getArray ())
        {
            if (! resultEntry ["file"].toString ().endsWith (".yml") || ! resultEntry ["text"].toString ().contains ("'3.wav' unknown audio format"))
                continue;
            require (resultEntry ["text"].toString ().contains (expectedText), "expected '" + expectedText + "', got '" + resultEntry ["text"].toString () + "'");
            ++numPresetsReporting;
        }
        require (numPresetsReporting > 0, "a preset using 3.wav should report it: " + juce::JSON::toString (result.data ["results"]));
    }

    void testValidateExtendedFirmware ()
    {
        // lines an extended firmware appends to presets are not errors: they are kept when the preset is saved
        TestDataFixture fixture;
        const auto folder { fixture.root.getChildFile ("card/Ext") };
        require (fixture.data.getChildFile ("ExtendedFirmware").copyDirectoryTo (folder), "could not copy the extended firmware presets");
        Cli::ValidateCommands::ValidateArgs validateArgs;
        validateArgs.folder = folder.getParentDirectory ();
        const auto result { Cli::ValidateCommands::validate (validateArgs) };
        require (result.isOk () && static_cast<int> (result.data ["summary"]["errors"]) == 0, "extended firmware presets should have no errors: " + juce::JSON::toString (result.data ["results"]));
        auto numWithExtraLines { 0 };
        for (const auto& resultEntry : *result.data ["results"].getArray ())
            if (resultEntry ["file"].toString ().endsWith (".yml") && resultEntry ["text"].toString ().contains ("extra lines (kept)"))
                ++numWithExtraLines;
        require (numWithExtraLines == 4, "each preset should report its kept lines, found " + juce::String (numWithExtraLines));
        // lines the extended firmware would ignore are warnings
        for (const auto& resultEntry : *result.data ["results"].getArray ())
        {
            const auto isOddPreset { resultEntry ["file"].toString ().endsWith ("prst004.yml") };
            require (isOddPreset == (resultEntry ["type"].toString () == "warning" && resultEntry ["file"].toString ().endsWith (".yml")) &&
                     (! isOddPreset || (resultEntry ["text"].toString ().contains ("'FILT9 : 1 1000 0 50' is not a line the extended firmware reads") &&
                                        resultEntry ["text"].toString ().contains ("'EQ2 : 1 0 150 30 0 1000 0 0 10021 0' does not have the numbers"))),
                     "only prst004.yml should have warnings, about its lines: " + juce::JSON::toString (resultEntry));
        }

        // the card's own files, which the module and the extended firmware put at its root, are known
        const auto card { folder.getParentDirectory () };
        const auto numWarningsBefore { static_cast<int> (result.data ["summary"]["warnings"]) };
        require (card.getChildFile ("app").replaceWithText ("x") && card.getChildFile ("prefs.yml").replaceWithText ("HighContrast : 1") &&
                 card.getChildFile ("ext-0123456789abcdef.bin").replaceWithText ("x"), "could not write the card's files");
        const auto withCardFiles { Cli::ValidateCommands::validate (validateArgs) };
        require (withCardFiles.isOk () && static_cast<int> (withCardFiles.data ["summary"]["warnings"]) == numWarningsBefore &&
                 static_cast<int> (withCardFiles.data ["summary"]["errors"]) == 0, "the card's files should not be warnings: " + juce::JSON::toString (withCardFiles.data ["results"]));
        juce::StringArray systemTexts;
        for (const auto& resultEntry : *withCardFiles.data ["results"].getArray ())
            if (resultEntry ["text"].toString ().contains ("System, "))
                systemTexts.add (resultEntry ["text"].toString ());
        require (systemTexts.contains ("File: app, System, Software") && systemTexts.contains ("File: prefs.yml, System, Preferences") &&
                 systemTexts.contains ("File: ext-0123456789abcdef.bin, System, Firmware Extension"),
                 "the card's files should be recognised, found: " + systemTexts.joinIntoString (", "));
    }

    void testValidateFixes ()
    {
        TestDataFixture fixture;
        const auto folder { makeCleanFolder (fixture) };
        const auto presetFile { folder.getChildFile ("prst001.yml") };
        // a long sample name, an .aif, and a missing sample that is in another folder
        const auto longName { juce::String ("a sample name that is much longer than forty seven characters.wav") };
        require (folder.getChildFile ("1.wav").moveFileTo (folder.getChildFile (longName)), "could not rename 1.wav");
        writeAiff (folder.getChildFile ("tone.aif"));
        require (folder.getChildFile ("3.wav").moveFileTo (fixture.other.getChildFile ("3.wav")), "could not move 3.wav");
        require (Cli::PresetCommands::set ({ presetFile, { { "channel.1.zone.1.Sample", "short.wav" }, { "channel.4.zone.1.Sample", "tone.aif" } }, writeOptions () }).isOk (), "could not set up");
        require (presetFile.replaceWithText (readFile (presetFile).replace ("short.wav", longName)), "could not use the long name");

        Cli::ValidateCommands::ValidateArgs validateArgs;
        validateArgs.folder = folder.getParentDirectory ();
        validateArgs.fixNames = true;
        validateArgs.fixFormats = true;
        validateArgs.locateFolder = fixture.other;
        validateArgs.writeOptions = writeOptions (true);
        const auto textBefore { readFile (presetFile) };
        const auto dryRun { Cli::ValidateCommands::validate (validateArgs) };
        require (dryRun.isOk () && ! dryRun.changes.empty () && readFile (presetFile) == textBefore && folder.getChildFile (longName).exists (), "a dry run should change nothing");

        validateArgs.writeOptions = writeOptions ();
        const auto fixed { Cli::ValidateCommands::validate (validateArgs) };
        require (fixed.isOk () && ! fixed.outcome.has_value (), "the fixes should leave no errors: " + juce::JSON::toString (fixed.data ["results"]));
        const auto newName { showZone (presetFile, 1, 1, "Sample").toString () };
        require (newName.length () <= 47 && folder.getChildFile (newName).existsAsFile () && ! folder.getChildFile (longName).exists (), "the long sample was not renamed, with the preset updated");
        require (showZone (presetFile, 4, 1, "Sample").toString () == "tone.wav" && ! folder.getChildFile ("tone.aif").exists () && fixture.getNumTrashed () == 1, "tone.aif should be converted, and trashed");
        require (Cli::FileOps::haveSameContents (fixture.other.getChildFile ("3.wav"), folder.getChildFile ("3.wav")), "the missing sample should be copied in");
    }

    void testCleanMacMetadata ()
    {
        TestDataFixture fixture;
        const auto folder { makeCleanFolder (fixture) };
        const auto card { folder.getParentDirectory () };
        require (folder.getChildFile ("._1.wav").replaceWithText ("x") && card.getChildFile (".DS_Store").replaceWithText ("x") && card.getChildFile (".fseventsd/a").create ().wasOk (),
                 "could not write the metadata");
        require (Cli::ValidateCommands::cleanMacMetadata ({ card, true, true }).changes.size () == 4 && folder.getChildFile ("._1.wav").exists (), "a dry run should list 3 removals and the never index file, and change nothing");
        const auto cleaned { Cli::ValidateCommands::cleanMacMetadata ({ card, true, false }) };
        require (cleaned.isOk () && ! folder.getChildFile ("._1.wav").exists () && ! card.getChildFile (".fseventsd").exists () && card.getChildFile (".metadata_never_index").exists (),
                 "the metadata should be gone, and .metadata_never_index added");
        require (folder.getChildFile ("1.wav").existsAsFile (), "a sample was removed");
        require (! Cli::FileOps::storesAttributesInAppleDoubleFiles (card), "the temporary folder is not on a FAT volume");
    }

    ////////////////////////////////////////////////////////////////////
    // sync
    ////////////////////////////////////////////////////////////////////
    void testSync ()
    {
        TestDataFixture fixture;
        const auto local { makeCleanFolder (fixture).getParentDirectory () };
        const auto card { fixture.root.getChildFile ("fake card") };
        const auto backups { fixture.root.getChildFile ("backups") };
        require (card.getChildFile ("Old/old.wav").create ().wasOk () && card.getChildFile ("Kit").createDirectory ().wasOk () &&
                 card.getChildFile ("Kit/2.wav").replaceWithText ("an old version"), "could not set up the card");
        // the module's own files, and the extended firmware's extension, which the local folder does not have
        const juce::StringArray cardSystemFiles { "app", "prefs.yml", "ext-0123456789abcdef.bin" };
        for (const auto& cardSystemFile : cardSystemFiles)
            require (card.getChildFile (cardSystemFile).replaceWithText ("x"), "could not write " + cardSystemFile);

        Cli::SyncCommands::SyncArgs syncArgs;
        syncArgs.source = local;
        syncArgs.destination = card;
        syncArgs.backupFolder = backups;
        require (Cli::SyncCommands::sync (syncArgs).errorCode == Cli::ErrorCode::refused, "a destination outside /Volumes needs allowAnyDestination");
        syncArgs.allowAnyDestination = true;

        const auto plan { Cli::SyncCommands::plan (syncArgs) };
        const auto& summary { plan.data ["summary"] };
        require (static_cast<int> (summary ["new"]) == 3 && static_cast<int> (summary ["changed"]) == 1 && static_cast<int> (summary ["extraOnCard"]) == 1, "the plan is wrong: " + juce::JSON::toString (summary));
        syncArgs.dryRun = true;
        require (Cli::SyncCommands::sync (syncArgs).isOk () && readFile (card.getChildFile ("Kit/2.wav")) == "an old version" && ! backups.exists (), "a dry run changed something");

        syncArgs.dryRun = false;
        const auto synced { Cli::SyncCommands::sync (syncArgs) };
        require (synced.isOk (), "sync failed: " + synced.errorMessage);
        for (const auto name : { "Kit/1.wav", "Kit/2.wav", "Kit/3.wav", "Kit/prst001.yml" })
            require (Cli::FileOps::haveSameContents (local.getChildFile (name), card.getChildFile (name)), juce::String (name) + " was not copied exactly");
        require (card.getChildFile ("Old/old.wav").exists (), "files only on the card are kept without deleteExtra");
        const auto backup { juce::File (synced.data ["backup"].toString ()) };
        require (backup.isAChildOf (backups) && readFile (backup.getChildFile ("Kit/2.wav")) == "an old version" && backup.getChildFile ("Old/old.wav").exists (), "the backup should hold the card as it was");

        const auto again { Cli::SyncCommands::sync (syncArgs) };
        require (again.isOk () && again.changes.empty () && again.data ["backup"].isVoid () && static_cast<int> (again.data ["summary"]["unchanged"]) == 4, "a second sync should change nothing, and make no backup");

        syncArgs.deleteExtra = true;
        const auto deleted { Cli::SyncCommands::sync (syncArgs) };
        require (deleted.isOk () && ! card.getChildFile ("Old").exists (), "deleteExtra should remove the extra file and its folder");
        for (const auto& cardSystemFile : cardSystemFiles)
            require (card.getChildFile (cardSystemFile).existsAsFile (), "deleteExtra should never remove the card's " + cardSystemFile);

        syncArgs.destination = local.getChildFile ("Kit");
        require (Cli::SyncCommands::sync (syncArgs).errorCode == Cli::ErrorCode::refused, "a destination inside the source should be refused");
    }

    void testFrontEndSyncNeedsConfirmation ()
    {
        TestDataFixture fixture;
        const auto local { makeCleanFolder (fixture).getParentDirectory () };
        const auto card { fixture.root.getChildFile ("fake card") };
        require (card.createDirectory ().wasOk (), "could not create the card");
        std::istringstream noInput;
        std::ostringstream out, err;
        Cli::CliApp cliApp;
        require (cliApp.run ({ "sync", local.getFullPathName (), card.getFullPathName (), "--allow-any-dest", "--backup-dir", fixture.root.getChildFile ("backups").getFullPathName () }, out, err, noInput) == 6,
                 "sync without --yes, and not interactive, should be refused");
        require (card.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0, "the refused sync changed the card");
    }

    ////////////////////////////////////////////////////////////////////
    // building presets
    ////////////////////////////////////////////////////////////////////
    void testZoneBalance ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst001.yml") };
        Cli::ZoneCommands::ZoneArgs zoneArgs;
        zoneArgs.presetFile = presetFile;
        zoneArgs.operation = Cli::ZoneCommands::Operation::balance;
        zoneArgs.channel = 1;
        zoneArgs.balanceType = EditManager::VoltageBalanceType::distributeAcross10V;
        zoneArgs.writeOptions = writeOptions ();
        require (Cli::ZoneCommands::run (zoneArgs).isOk (), "balance failed");
        // eight zones over 10V: 3.75, 2.5, ... -3.75, and the last stays at -5
        require (std::abs (static_cast<double> (showZone (presetFile, 1, 1, "MinVoltage")) - 3.75) < 1e-6 && std::abs (static_cast<double> (showZone (presetFile, 1, 7, "MinVoltage")) + 3.75) < 1e-6,
                 "10V balance gave the wrong voltages");
        zoneArgs.balanceType = EditManager::VoltageBalanceType::distribute1vPerOct;
        require (Cli::ZoneCommands::run (zoneArgs).isOk () && std::abs (static_cast<double> (showZone (presetFile, 1, 7, "MinVoltage")) - 0.04) < 1e-6 &&
                 std::abs (static_cast<double> (showZone (presetFile, 1, 6, "MinVoltage")) - 0.1233) < 1e-6, "kbd balance should step 0.0833V up from 0.04V");
        zoneArgs.channel = 2;
        require (Cli::ZoneCommands::run (zoneArgs).errorCode == Cli::ErrorCode::refused, "a channel with no zones can not be balanced");
    }

    void testChannelCopy ()
    {
        TestDataFixture fixture;
        const auto presetFile { fixture.data.getChildFile ("TestPreset/prst001.yml") };
        require (Cli::PresetCommands::set ({ presetFile, { { "channel.1.Pitch", "7" }, { "channel.1.PlayMode", "One Shot" } }, writeOptions () }).isOk (), "could not set up channel 1");
        Cli::BuildCommands::ChannelCopyArgs copyArgs;
        copyArgs.presetFile = presetFile;
        copyArgs.sourceChannel = 1;
        copyArgs.destinationChannels = { 2, 3 };
        copyArgs.writeOptions = writeOptions ();
        require (Cli::BuildCommands::copyChannel (copyArgs).isOk (), "copying settings failed");
        require (juce::exactlyEqual (static_cast<double> (showChannel (presetFile, 3, "Pitch")), 7.0) && static_cast<int> (showChannel (presetFile, 2, "PlayMode")) == 1, "the settings were not copied");
        require (showZone (presetFile, 2, 1, "Sample").toString ().isEmpty (), "copying settings should not copy zones");

        copyArgs.what = Cli::BuildCommands::CopyWhat::zones;
        copyArgs.destinationChannels = { 2 };
        require (Cli::BuildCommands::copyChannel (copyArgs).isOk () && showZone (presetFile, 2, 8, "Sample").toString () == "8.wav", "the zones were not copied");
        copyArgs.destinationChannels = { 9 };
        require (Cli::BuildCommands::copyChannel (copyArgs).errorCode == Cli::ErrorCode::valueOutOfRange, "channel 9 does not exist");
    }

    void testNoteNames ()
    {
        using Cli::BuildCommands::findNoteInName;
        require (findNoteInName ("Piano C3") == 60 && findNoteInName ("Pad_F#2") == 54 && findNoteInName ("Strings Db4 soft") == 73 && findNoteInName ("bass-A-1") == 21,
                 "note names were not read");
        require (! findNoteInName ("Bass2").has_value () && ! findNoteInName ("Kick 808").has_value () && ! findNoteInName ("Cello").has_value (), "words that are not notes were read as notes");
        require (findNoteInName ("C2 to C4 Piano C3") == 60, "the last note in a name should be used");
        require (findNoteInName ("Piano C4", Cli::BuildCommands::NoteNaming::rossum) == 60 && Cli::BuildCommands::getNoteName (60, Cli::BuildCommands::NoteNaming::rossum) == "C4",
                 "with Rossum's names middle C is C4");
        require (std::abs (Cli::BuildCommands::getMaximumUpwardTransposition (48000.0) - 72.0) < 1e-9 && std::abs (Cli::BuildCommands::getMaximumUpwardTransposition (192000.0) - 48.0) < 1e-9,
                 "the upward limit should be 6 octaves at 48 kHz and 4 at 192 kHz");
    }

    void testKitBuild ()
    {
        TestDataFixture fixture;
        const auto samples { fixture.other.getChildFile ("samples") };
        require (samples.createDirectory ().wasOk (), "could not create the samples folder");
        writeIntegerWav (samples.getChildFile ("1 kick.wav"), 1);
        writeIntegerWav (samples.getChildFile ("2 snare.wav"), 2);
        writeIntegerWav (samples.getChildFile ("3 hat.wav"), 1);
        writeAiff (samples.getChildFile ("4 clap.aif"));
        const auto kitFolder { fixture.other.getChildFile ("kit") };
        require (kitFolder.createDirectory ().wasOk (), "could not create the kit folder");

        Cli::BuildCommands::KitArgs kitArgs;
        kitArgs.folder = kitFolder;
        kitArgs.samples = { samples.getChildFile ("1 kick.wav"), samples.getChildFile ("2 snare.wav"), samples.getChildFile ("3 hat.wav"), samples.getChildFile ("4 clap.aif") };
        kitArgs.name = "Drums";
        kitArgs.oneShot = true;
        kitArgs.writeOptions = writeOptions (true);
        require (Cli::BuildCommands::buildKit (kitArgs).isOk () && kitFolder.getNumberOfChildFiles (juce::File::findFiles) == 0, "a dry run made files");

        kitArgs.writeOptions = writeOptions ();
        const auto built { Cli::BuildCommands::buildKit (kitArgs) };
        require (built.isOk (), "kit build failed: " + built.errorMessage);
        const auto presetFile { kitFolder.getChildFile ("prst001.yml") };
        // the stereo snare uses channels 2 and 3, so the hat is on 4 and the clap (converted to .wav) on 5
        require (showZone (presetFile, 1, 1, "Sample").toString () == "1 kick.wav" && showZone (presetFile, 2, 1, "Sample").toString () == "2 snare.wav" &&
                 static_cast<int> (showChannel (presetFile, 3, "ChannelMode")) == 2 && showZone (presetFile, 4, 1, "Sample").toString () == "3 hat.wav" &&
                 showZone (presetFile, 5, 1, "Sample").toString () == "4 clap.wav", "the kit layout is wrong");
        require (static_cast<int> (showChannel (presetFile, 1, "PlayMode")) == 1 && static_cast<int> (showChannel (presetFile, 5, "PlayMode")) == 1, "--one-shot was not applied");
        require (kitFolder.getChildFile ("4 clap.wav").existsAsFile () && samples.getChildFile ("4 clap.aif").existsAsFile (), "the clap should be converted into the kit, and the original kept");

        kitArgs.layout = Cli::BuildCommands::KitLayout::zones;
        kitArgs.oneShot = false;
        const auto zones { Cli::BuildCommands::buildKit (kitArgs) };
        require (zones.isOk () && static_cast<int> (zones.data ["number"]) == 2, "the zones kit should be preset 2");
        const auto zonesFile { kitFolder.getChildFile ("prst002.yml") };
        require (showZone (zonesFile, 1, 4, "Sample").toString () == "4 clap.wav" && juce::exactlyEqual (static_cast<double> (showZone (zonesFile, 1, 4, "MinVoltage")), -5.0), "the zones kit layout is wrong");

        kitArgs.layout = Cli::BuildCommands::KitLayout::channels;
        kitArgs.firstChannel = 6;
        require (Cli::BuildCommands::buildKit (kitArgs).errorCode == Cli::ErrorCode::valueOutOfRange, "five channels' worth of samples do not fit from channel 6");
    }

    void testMultisampleMap ()
    {
        TestDataFixture fixture;
        const auto samples { fixture.other.getChildFile ("piano") };
        require (samples.createDirectory ().wasOk (), "could not create the samples folder");
        juce::Array<juce::File> files;
        for (const auto note : { "C2", "F#2", "C3", "G3", "C4" })
        {
            files.add (samples.getChildFile (juce::String ("Piano ") + note + ".wav"));
            writeIntegerWav (files.getLast (), 1);
        }
        Cli::PresetCommands::CreateArgs createArgs;
        createArgs.folder = fixture.other;
        require (Cli::PresetCommands::create (createArgs).isOk (), "could not create the preset");
        const auto presetFile { fixture.other.getChildFile ("prst001.yml") };

        Cli::BuildCommands::MultisampleArgs mapArgs;
        mapArgs.presetFile = presetFile;
        mapArgs.channel = 1;
        mapArgs.samples = files;
        mapArgs.zonesCv = "1A";
        mapArgs.writeOptions = writeOptions ();
        const auto mapped { Cli::BuildCommands::mapMultisample (mapArgs) };
        require (mapped.isOk (), "mapping failed: " + mapped.errorMessage);
        // highest note first. C4's zone starts at A#3 (halfway to G3), so its minimum is A3 + 0.5 semitone above C3 at 0V
        require (showZone (presetFile, 1, 1, "Sample").toString () == "Piano C4.wav" && showZone (presetFile, 1, 5, "Sample").toString () == "Piano C2.wav", "the zones are not in note order");
        require (std::abs (static_cast<double> (showZone (presetFile, 1, 1, "MinVoltage")) - 9.5 / 12.0) < 1e-5, "C4's minimum voltage is wrong");
        require (juce::exactlyEqual (static_cast<double> (showZone (presetFile, 1, 1, "PitchOffset")), -12.0) && juce::exactlyEqual (static_cast<double> (showZone (presetFile, 1, 4, "PitchOffset")), 6.0),
                 "the pitch offsets should cancel each note's voltage");
        require (juce::exactlyEqual (static_cast<double> (showZone (presetFile, 1, 5, "MinVoltage")), -5.0), "the lowest zone should be at -5V");
        require (showChannel (presetFile, 1, "ZonesCV").toString () == "1A", "--zones-cv was not set");
        require (showChannel (presetFile, 1, "PitchCV")["input"].toString () == "1A" && juce::exactlyEqual (static_cast<double> (showChannel (presetFile, 1, "PitchCV")["amount"]), 0.5),
                 "--zones-cv should also set PitchCV to the same input at 0.50 (1V per octave)");

        require (Cli::BuildCommands::mapMultisample (mapArgs).errorCode == Cli::ErrorCode::refused, "a channel with zones needs --allow-data-loss");
        writeIntegerWav (samples.getChildFile ("Piano soft.wav"), 1);
        mapArgs.channel = 2;
        mapArgs.samples.add (samples.getChildFile ("Piano soft.wav"));
        require (Cli::BuildCommands::mapMultisample (mapArgs).errorCode == Cli::ErrorCode::invalidValue, "a sample with no note in its name should be rejected");
        mapArgs.samples = files;
        mapArgs.zeroVoltNote = "C8";
        require (Cli::BuildCommands::mapMultisample (mapArgs).errorCode == Cli::ErrorCode::valueOutOfRange, "notes far below the 0V note do not fit in -5V");

        // with Rossum's names, the same files are an octave lower, and the 0V note is still middle C
        mapArgs.zeroVoltNote.reset ();
        mapArgs.noteNaming = Cli::BuildCommands::NoteNaming::rossum;
        const auto rossum { Cli::BuildCommands::mapMultisample (mapArgs) };
        require (rossum.isOk () && rossum.data ["zones"][0]["note"].toString () == "C4" && juce::exactlyEqual (static_cast<double> (showZone (presetFile, 2, 1, "PitchOffset")), 0.0),
                 "with Rossum's names 'Piano C4' is middle C, and plays at its own pitch at 0V");

        // the channel's Pitch counts toward the upward limit, 6 octaves at 48 kHz: C1 (24 semitones up) at Pitch 60 is 84
        mapArgs.channel = 3;
        mapArgs.noteNaming = Cli::BuildCommands::NoteNaming::a8manager;
        writeIntegerWav (samples.getChildFile ("Piano C1.wav"), 1);
        mapArgs.samples = { samples.getChildFile ("Piano C1.wav"), samples.getChildFile ("Piano C3.wav") };
        require (Cli::PresetCommands::set ({ presetFile, { { "channel.3.Pitch", "60" } }, writeOptions () }).isOk (), "could not set the channel pitch");
        const auto transposed { Cli::BuildCommands::mapMultisample (mapArgs) };
        require (transposed.isOk () && transposed.warnings.joinIntoString (";").contains ("transposed up further"), "a zone transposed up past 6 octaves at 48 kHz should be reported");
    }

}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI initialise;
    auto result { 0 };
    try
    {
        require (argc == 2, "Usage: A8CliTests --params | --preset-read | --front-end | --round-trip | --round-trip-real | --preset-edit | --preset-files | --samples | --zones | --archives | --application-paths | --midi | --validate | --sync | --build");
        const juce::String selection { argv [1] };
        if (selection == "--params")
            runTests ("params", { { "params list covers every parameter", testParamsListCoversEveryParameter },
                                  { "params list ranges come from the parameter presets", testParamsListRangesComeFromParameterPresets },
                                  { "params list filters", testParamsListFilters } });
        else if (selection == "--preset-read")
            runTests ("preset read", { { "preset list", testPresetList },
                                       { "preset list missing folder", testPresetListMissingFolder },
                                       { "preset show", testPresetShow },
                                       { "preset show --all --channel", testPresetShowAllAndChannel },
                                       { "preset show errors", testPresetShowErrors } });
        else if (selection == "--front-end")
            runTests ("front end", { { "JSON output", testFrontEndJson },
                                     { "JSON errors go to stderr", testFrontEndJsonErrorGoesToStderr },
                                     { "usage errors", testFrontEndUsageErrors },
                                     { "text output", testFrontEndText } });
        else if (selection == "--round-trip")
            runTests ("round trip", { { "test_data round trips", testRoundTripTestData },
                                      { "A8Manager-written files are reproduced byte for byte", testRoundTripCanonicalFilesAreByteIdentical },
                                      { "a change that changes nothing leaves the file untouched", testNoOpEditLeavesFileUntouched } });
        else if (selection == "--round-trip-real")
            runTests ("real preset round trip", { { "real presets round trip", testRoundTripRealPresets } });
        else if (selection == "--fat-volume")
            runTests ("FAT volume", { { "the application's writes leave no ._ files", testFatVolumeWrites } });
        else if (selection == "--preset-edit")
            runTests ("preset edit", { { "set writes through the application writer", testSetWritesThroughTheApplicationWriter },
                                       { "set --dry-run changes nothing", testSetDryRunChangesNothing },
                                       { "set wildcards and lists", testSetWildcardsAndRanges },
                                       { "bad values are rejected and change nothing", testSetRejectsBadValuesAndChangesNothing },
                                       { "set reports how values are saved", testSetReportsHowValuesAreSaved },
                                       { "reset and apply", testResetAndApply },
                                       { "files with parse errors are protected", testParseErrorsAreProtected },
                                       { "extra lines are kept", testExtraLinesAreKept },
                                       { "values that can not be saved are protected", testValuesThatCanNotBeSavedAreProtected },
                                       { "front end editing", testFrontEndEditing } });
        else if (selection == "--extended")
            runTests ("extended firmware", { { "extended params", testExtendedParams },
                                             { "extended show", testExtendedShow },
                                             { "extended edits", testExtendedEdits },
                                             { "extended mix effects", testExtendedMixEffects },
                                             { "extended settings follow zones and channels", testExtendedSettingsFollowZonesAndChannels },
                                             { "extended copy, paste, default, and revert", testExtendedCopyPasteDefaultRevert },
                                             { "extended values through the EditManager", testExtendedValuesThroughEditManager },
                                             { "extended Poly and direction (firmware 1.3.0)", testExtendedPolyAndDirection },
                                             { "extended Poly and direction edits", testExtendedPlaybackEdits },
                                             { "extended front end", testExtendedFrontEnd } });
        else if (selection == "--extended-golden")
            runTests ("extended firmware golden", { { "a8cli's extended output is as recorded", testExtendedGolden } });
        else if (selection == "--preset-files")
            runTests ("preset files", { { "create", testCreate },
                                        { "copy to another folder with samples", testCopyToAnotherFolderWithSamples },
                                        { "copy in the same folder", testCopyInSameFolderUsesNextNumber },
                                        { "move and swap", testMoveAndSwap },
                                        { "delete and diff", testDeleteAndDiff } });
        else if (selection == "--samples")
            runTests ("samples", { { "sample info", testSampleInfo },
                                   { "sample assign", testSampleAssign },
                                   { "sample assign never overwrites", testSampleAssignNeverOverwrites },
                                   { "sample convert", testSampleConvert },
                                   { "split stereo and mix to mono", testSplitAndMix },
                                   { "sample import and unused", testImportAndUnused } });
        else if (selection == "--zones")
            runTests ("zones", { { "zone delete and duplicate", testZoneDeleteAndDuplicate },
                                 { "zone flip, explode, and clear", testZoneFlipExplodeClear } });
        else if (selection == "--archives")
            runTests ("archives", { { "export and import", testExportAndImport } });
        else if (selection == "--application-paths")
            runTests ("application paths", { { "EditManager reports assignment failures", testEditManagerReportsAssignFailures },
                                             { "channel Revert as the editor uses it", testChannelRevert },
                                             { "validator automatic rename as the application uses it", testValidatorAutoRename },
                                             { "Delete folder as the file view does it", testDeleteFolderAsTheFileViewDoesIt },
                                             { "Rename dialog keeps the extension", testRenameDialogKeepsTheExtension },
                                             { "Rename dialog name limits", testRenameDialogNameLimits },
                                             { "validator finds macOS metadata", testValidatorFindsMacMetadata },
                                             { "PresetArchive as the editor uses it", testPresetArchiveAsTheEditorUsesIt } });
        else if (selection == "--midi")
            runTests ("midi", { { "midi show, set, and copy", testMidiShowAndSet } });
        else if (selection == "--validate")
            runTests ("validate", { { "validate a clean folder and one with problems", testValidateCleanAndProblems },
                                    { "validate an unreadable sample's size", testValidateUnreadableSampleSize },
                                    { "validate extended firmware presets", testValidateExtendedFirmware },
                                    { "validate fixes", testValidateFixes },
                                    { "clean macOS metadata", testCleanMacMetadata } });
        else if (selection == "--sync")
            runTests ("sync", { { "sync", testSync },
                                { "sync needs confirmation", testFrontEndSyncNeedsConfirmation } });
        else if (selection == "--build")
            runTests ("build", { { "zone balance", testZoneBalance },
                                 { "channel copy", testChannelCopy },
                                 { "note names", testNoteNames },
                                 { "kit build", testKitBuild },
                                 { "multisample map", testMultisampleMap } });
        else
            require (false, "Unknown test selection: " + selection);
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what () << '\n';
        result = 1;
    }
    ParameterPresetsSingleton::deleteInstance ();
    return result;
}
