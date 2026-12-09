juce_add_console_app(A8ManagerRegressionTests PRODUCT_NAME "A8Manager Regression Tests")
juce_generate_juce_header(A8ManagerRegressionTests)

# Compile the actual implementation under test, not copies of its algorithms.
target_sources(A8ManagerRegressionTests PRIVATE
    RegressionTests.cpp
    ../Source/Assimil8or/Assimil8orPreset.cpp
    ../Source/Assimil8or/FileTypeHelpers.cpp
    ../Source/Assimil8or/Audio/AudioManager.cpp
    ../Source/Assimil8or/DirectoryScan.cpp
    ../Source/Assimil8or/Preset/ChannelProperties.cpp
    ../Source/Assimil8or/Preset/ParameterPresetListProperties.cpp
    ../Source/Assimil8or/Preset/ParameterPresetsSingleton.cpp
    ../Source/Assimil8or/Preset/PresetHelpers.cpp
    ../Source/Assimil8or/Preset/PresetProperties.cpp
    ../Source/Assimil8or/Preset/ZoneProperties.cpp
    ../submodules/oolib/oolib/ValueTree/ValueTreeHelpers.cpp)

target_include_directories(A8ManagerRegressionTests PRIVATE
    ../Source
    ${OOLIB_INCLUDE_DIR})
target_compile_features(A8ManagerRegressionTests PRIVATE cxx_std_17)
target_compile_definitions(A8ManagerRegressionTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    DONT_SET_USING_JUCE_NAMESPACE=1
    A8_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../test_data")
target_link_libraries(A8ManagerRegressionTests PRIVATE
    A8ManagerBinaryData
    juce::juce_audio_formats
    juce::juce_data_structures
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

add_test(NAME ParserCvRegression COMMAND A8ManagerRegressionTests --parser-cv)
add_test(NAME WriterRegression COMMAND A8ManagerRegressionTests --writer)
add_test(NAME ExtraLinesRegression COMMAND A8ManagerRegressionTests --extra-lines)
add_test(NAME RenumberRegression COMMAND A8ManagerRegressionTests --renumber)
add_test(NAME StereoSplitRegression COMMAND A8ManagerRegressionTests --stereo-split)
add_test(NAME SampleStagingRegression COMMAND A8ManagerRegressionTests --sample-staging)
set_tests_properties(ParserCvRegression WriterRegression ExtraLinesRegression RenumberRegression StereoSplitRegression SampleStagingRegression PROPERTIES TIMEOUT 60)

# the extended firmware's preset settings (Source/Assimil8or/Extended)
juce_add_console_app(A8ManagerExtendedTests PRODUCT_NAME "A8Manager Extended Tests")
juce_generate_juce_header(A8ManagerExtendedTests)
target_sources(A8ManagerExtendedTests PRIVATE
    ExtendedTests.cpp
    ../Source/Assimil8or/Extended/ExtendedFirmware.cpp
    ../Source/Assimil8or/Extended/ExtendedParameterList.cpp
    ../Source/Assimil8or/Extended/ExtendedResponse.cpp
    ../Source/Assimil8or/Extended/ExtendedSettings.cpp
    ../Source/Assimil8or/FileTypeHelpers.cpp
    ../Source/Assimil8or/Preset/ChannelProperties.cpp
    ../Source/Assimil8or/Preset/ParameterPresetListProperties.cpp
    ../Source/Assimil8or/Preset/ParameterPresetsSingleton.cpp
    ../Source/Assimil8or/Preset/PresetHelpers.cpp
    ../Source/Assimil8or/Preset/PresetProperties.cpp
    ../Source/Assimil8or/Preset/ZoneProperties.cpp
    ../submodules/oolib/oolib/ValueTree/ValueTreeHelpers.cpp)
target_include_directories(A8ManagerExtendedTests PRIVATE
    ../Source
    ${OOLIB_INCLUDE_DIR})
target_compile_features(A8ManagerExtendedTests PRIVATE cxx_std_17)
target_compile_definitions(A8ManagerExtendedTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    DONT_SET_USING_JUCE_NAMESPACE=1
    A8_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../test_data")
target_link_libraries(A8ManagerExtendedTests PRIVATE
    A8ManagerBinaryData
    juce::juce_data_structures
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

add_test(NAME ExtendedFrequencies COMMAND A8ManagerExtendedTests --frequencies)
add_test(NAME ExtendedRead COMMAND A8ManagerExtendedTests --read)
add_test(NAME ExtendedFormats COMMAND A8ManagerExtendedTests --formats)
add_test(NAME ExtendedEdits COMMAND A8ManagerExtendedTests --edits)
add_test(NAME ExtendedMoves COMMAND A8ManagerExtendedTests --moves)
add_test(NAME ExtendedMix COMMAND A8ManagerExtendedTests --mix)
add_test(NAME ExtendedDetect COMMAND A8ManagerExtendedTests --detect)
add_test(NAME ExtendedParameters COMMAND A8ManagerExtendedTests --parameters)
add_test(NAME ExtendedResponse COMMAND A8ManagerExtendedTests --response)
set_tests_properties(ExtendedFrequencies ExtendedRead ExtendedFormats ExtendedEdits ExtendedMoves ExtendedMix ExtendedDetect ExtendedParameters ExtendedResponse PROPERTIES TIMEOUT 60)

# a8cli tests, when the command line tool is being built too
if(A8MANAGER_BUILD_CLI)
    include(../Source/Cli/A8CliSources.cmake)

    juce_add_console_app(A8CliTests PRODUCT_NAME "A8Cli Tests")
    juce_generate_juce_header(A8CliTests)
    target_sources(A8CliTests PRIVATE
        CliTests.cpp
        ${A8CLI_FRONTEND_SOURCES}
        ${A8CLI_COMMAND_SOURCES}
        ${A8CLI_CORE_SOURCES})
    target_include_directories(A8CliTests PRIVATE ${A8CLI_INCLUDE_DIRS})
    target_compile_definitions(A8CliTests PRIVATE
        ${A8CLI_COMPILE_DEFINITIONS}
        A8_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../test_data")
    target_link_libraries(A8CliTests PRIVATE ${A8CLI_LINK_LIBRARIES})

    add_test(NAME CliParams COMMAND A8CliTests --params)
    add_test(NAME CliPresetRead COMMAND A8CliTests --preset-read)
    add_test(NAME CliFrontEnd COMMAND A8CliTests --front-end)
    add_test(NAME CliRoundTrip COMMAND A8CliTests --round-trip)
    # set A8_REAL_PRESETS_DIR to also check a folder of real presets, otherwise this test is skipped
    add_test(NAME CliRoundTripRealPresets COMMAND A8CliTests --round-trip-real)
    # set A8_FAT_DIR to a folder on a FAT or exFAT volume to check that writes there leave no ._ files, otherwise this test is skipped
    add_test(NAME CliFatVolume COMMAND A8CliTests --fat-volume)
    add_test(NAME CliPresetEdit COMMAND A8CliTests --preset-edit)
    add_test(NAME CliPresetFiles COMMAND A8CliTests --preset-files)
    add_test(NAME CliExtended COMMAND A8CliTests --extended)
    add_test(NAME CliExtendedGolden COMMAND A8CliTests --extended-golden)
    add_test(NAME CliSamples COMMAND A8CliTests --samples)
    add_test(NAME CliZones COMMAND A8CliTests --zones)
    add_test(NAME CliArchives COMMAND A8CliTests --archives)
    add_test(NAME CliApplicationPaths COMMAND A8CliTests --application-paths)
    add_test(NAME CliMidi COMMAND A8CliTests --midi)
    add_test(NAME CliValidate COMMAND A8CliTests --validate)
    add_test(NAME CliSync COMMAND A8CliTests --sync)
    add_test(NAME CliBuild COMMAND A8CliTests --build)
    # the built tool itself: the exit code and JSON shape an agent relies on
    add_test(NAME CliSmokeJson COMMAND a8cli preset list "${CMAKE_CURRENT_SOURCE_DIR}/../test_data/TestPreset" --json)
    set_tests_properties(CliSmokeJson PROPERTIES PASS_REGULAR_EXPRESSION "\"schemaVersion\": 1")
    add_test(NAME CliSmokeNotFound COMMAND a8cli preset show "${CMAKE_CURRENT_SOURCE_DIR}/../test_data/prst999.yml")
    set_tests_properties(CliSmokeNotFound PROPERTIES WILL_FAIL TRUE)
    set_tests_properties(CliParams CliPresetRead CliFrontEnd CliRoundTrip CliRoundTripRealPresets CliFatVolume CliPresetEdit CliPresetFiles CliExtended CliExtendedGolden CliSamples CliZones CliArchives CliApplicationPaths CliMidi CliValidate CliSync CliBuild CliSmokeJson CliSmokeNotFound PROPERTIES TIMEOUT 60)
endif()
