include(A8CliSources.cmake)

juce_add_console_app(a8cli PRODUCT_NAME "a8cli")
juce_generate_juce_header(a8cli)

target_sources(a8cli PRIVATE
    A8Cli.cpp
    ${A8CLI_FRONTEND_SOURCES}
    ${A8CLI_COMMAND_SOURCES}
    ${A8CLI_CORE_SOURCES})

target_include_directories(a8cli PRIVATE ${A8CLI_INCLUDE_DIRS})
target_compile_definitions(a8cli PRIVATE ${A8CLI_COMPILE_DEFINITIONS})
target_link_libraries(a8cli PRIVATE ${A8CLI_LINK_LIBRARIES})
