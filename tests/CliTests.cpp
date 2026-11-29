#include "Cli/CliApp.h"
#include "Cli/Commands/ParamsCommands.h"
#include "Cli/Commands/PresetCommands.h"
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
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI initialise;
    auto result { 0 };
    try
    {
        require (argc == 2, "Usage: A8CliTests --params | --preset-read | --front-end");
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
