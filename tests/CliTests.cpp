#include "Cli/CliApp.h"
#include "Cli/Commands/ParamsCommands.h"
#include "Cli/Commands/PresetCommands.h"
#include "Cli/Commands/FileOps.h"
#include "Cli/Commands/PresetFiles.h"
#include "Cli/Commands/SampleCommands.h"
#include "Cli/Commands/ZoneCommands.h"
#include "Assimil8or/Audio/AudioManager.h"
#include "Assimil8or/PresetArchive.h"
#include "Cli/Commands/EditSession.h"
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
        auto countScope = [&parameterList] (const juce::String& scope)
        {
            auto count { 0 };
            for (const auto& parameter : *parameterList.getArray ())
                if (parameter ["scope"].toString () == scope)
                    ++count;
            return count;
        };
        // the counts of the keys in ParameterNames.h
        require (countScope ("preset") == 11, "expected 11 preset parameters, got " + juce::String (countScope ("preset")));
        require (countScope ("channel") == 40, "expected 40 channel parameters, got " + juce::String (countScope ("channel")));
        require (countScope ("zone") == 9, "expected 9 zone parameters, got " + juce::String (countScope ("zone")));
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
            if (! entry.isDirectory () || entry.getFile ().getFileName () == "TestPreset" || entry.getFile ().getFileName () == "parse error")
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

    void testPresetArchiveAsTheEditorUsesIt ()
    {
        TestDataFixture fixture;
        const auto folder { fixture.data.getChildFile ("TestPreset") };
        const auto loaded { Cli::PresetFiles::load (folder.getChildFile ("prst001.yml")) };
        std::set<juce::File> sampleFiles;
        for (auto sampleNumber { 1 }; sampleNumber <= 8; ++sampleNumber)
            sampleFiles.insert (folder.getChildFile (juce::String (sampleNumber) + ".wav"));
        const auto archiveFile { fixture.root.getChildFile ("editor.zip") };
        PresetArchive::exportArchive (archiveFile, loaded.presetVT, sampleFiles);
        juce::ZipFile zipFile (archiveFile);
        require (zipFile.getNumEntries () == 9 && zipFile.getEntry (0)->filename == "editor.yml", "the archive should hold editor.yml and 8 samples");
        require (fixture.root.getNumberOfChildFiles (juce::File::findDirectories, "temp_*") == 0, "the temporary folder was left behind");

        // the editor imports with overwrite on, so a different sample of the same name is replaced, as before
        writeIntegerWav (fixture.other.getChildFile ("3.wav"), 2);
        auto numPresets { 0 };
        juce::ValueTree importedVT;
        PresetArchive::importArchive (archiveFile, fixture.other, true, [&numPresets, &importedVT] (juce::ValueTree presetVT) { ++numPresets; importedVT = presetVT.createCopy (); });
        require (numPresets == 1 && Cli::PresetEdits::diffPresets (loaded.presetVT, importedVT).empty (), "the editor should get the exported preset");
        require (Cli::FileOps::haveSameContents (folder.getChildFile ("3.wav"), fixture.other.getChildFile ("3.wav")), "with overwrite on, 3.wav should be replaced");
        require (fixture.other.getNumberOfChildFiles (juce::File::findDirectories, "temp_*") == 0, "the temporary folder was left behind");
    }

}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI initialise;
    auto result { 0 };
    try
    {
        require (argc == 2, "Usage: A8CliTests --params | --preset-read | --front-end | --round-trip | --round-trip-real | --preset-edit | --preset-files | --samples | --zones | --archives | --application-paths");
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
        else if (selection == "--preset-edit")
            runTests ("preset edit", { { "set writes through the application writer", testSetWritesThroughTheApplicationWriter },
                                       { "set --dry-run changes nothing", testSetDryRunChangesNothing },
                                       { "set wildcards and lists", testSetWildcardsAndRanges },
                                       { "bad values are rejected and change nothing", testSetRejectsBadValuesAndChangesNothing },
                                       { "set reports how values are saved", testSetReportsHowValuesAreSaved },
                                       { "reset and apply", testResetAndApply },
                                       { "files with parse errors are protected", testParseErrorsAreProtected },
                                       { "values that can not be saved are protected", testValuesThatCanNotBeSavedAreProtected },
                                       { "front end editing", testFrontEndEditing } });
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
                                             { "PresetArchive as the editor uses it", testPresetArchiveAsTheEditorUsesIt } });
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
