# Regression probes

These are repository-hosted versions of the temporary parser/CV and stereo split
probes used while validating the PR. They reconstruct the same checks, with
additional diagnostic-type, recovery, sample-rate, and finite-sample assertions.
They compile the real application implementation, use the pinned JUCE/oolib
submodules, and need neither an Assimil8or nor external sample files. Application
logging is stubbed out. These are focused regression probes, not a full test suite
or GUI/threading stress tests.

From the project root:

```sh
git submodule update --init --recursive
cmake -S . -B cmake_build -DCMAKE_BUILD_TYPE=Debug -DA8MANAGER_BUILD_TESTS=ON
cmake --build cmake_build --config Debug --target A8ManagerRegressionTests
ctest --test-dir cmake_build -C Debug --output-on-failure
```

The `--config`/`-C` options also select Debug for multi-configuration generators
such as Visual Studio. Tests are disabled by default; normal application builds
are unchanged. The probes were verified on macOS and Windows (Visual Studio); Linux
has not been verified. They do not open an application window or audio device.

CTest registers six tests, each with a 60-second timeout. Use `ctest --test-dir
cmake_build -C Debug -V` for detailed output or add `-R ParserCvRegression` / `-R WriterRegression` /
`-R ExtraLinesRegression` / `-R RenumberRegression` / `-R StereoSplitRegression` /
`-R SampleStagingRegression` to select one test. Failed checks return a nonzero exit
code, including in Release builds.

- **ParserCvRegression:** unknown parameters at global, preset, channel, and zone
  scopes produce diagnostics without losing the scope of subsequent known
  parameters. The same parser is reused 100 times, including a zone-to-channel
  transition. Checks `CV A` to `0A` normalization for Zones CV, `CV B` to `0B`
  normalization in CV/amount formatting, a missing CV/amount delimiter, and error
  reset/recovery on the next parse.
- **WriterRegression:** writes a preset whose channels 7 and 8 have settings but
  no sample, as factory presets do, and reads it back. Checks that those settings
  are kept, that channels at their defaults with no sample are still left out, and
  that no zones are written for channels without samples.
- **ExtraLinesRegression:** reads the presets in `test_data/ExtendedFirmware`, which
  end with lines an extended firmware appends. Checks that those lines are kept and
  written back exactly, that a loaded and copied preset keeps them, and that an
  unknown line anywhere else is still an error and is not written.
- **RenumberRegression:** `Assimil8orPreset::renumber`, which Move up/down uses after
  renaming a preset file. Checks that the number in the file's first line becomes the
  one in its name, that the rest of the file and its line endings are kept, and that
  files without a preset line, or without a number in their name, are left alone.
- **StereoSplitRegression:** generates 16-bit and 24-bit, 48 kHz stereo WAVs with
  different left/right signals and 8,193 samples per channel, then calls
  `AudioManager::splitStereoIntoTwoMono()`. Checks both mono outputs' channel
  counts, exact lengths, bit depths, sample rates, and every sample (including the
  tails). Comparisons allow one PCM quantization step plus a 10% margin for float
  re-encoding, not arbitrary waveform differences. Generated files use unique
  temporary names and are removed on normal completion or a failed assertion.

The stereo content checks catch the original byte-count bug: copying 16-/24-bit
file-sized byte counts from a float buffer leaves part of each output channel
uncopied. Merely checking output file existence and length would miss it.

- **SampleStagingRegression:** calls `AudioManager::stageSampleForPreset()`, which
  copies or converts a sample into the preset folder when it is assigned to a zone,
  using generated WAV (16-bit and 32-bit float) and AIFF files in a unique temporary
  folder. Checks that files from outside the preset folder are never modified or
  removed, that a float WAV in the preset folder is converted in place without losing
  its audio, that a converted AIFF in the preset folder is removed only through the
  `removeOriginal` callback (the tests record it instead of using the Recycle Bin),
  that a different file of the same name is never overwritten, that assigning the
  same sample twice reuses the identical file, that unreadable files are reported
  with nothing left behind, and (Windows only) that the preset folder is recognised
  when its path is spelled with different case. These cases caught source files being
  deleted and in-place conversions being truncated in the logic that
  `EditManager::assignSamples()` used before.

# a8cli tests

When the command line tool is built too (`-DA8MANAGER_BUILD_CLI=ON`), `CliTests.cpp`
builds `A8CliTests`, and CTest registers its suites, named `Cli...`. Each suite works on
a temporary copy of the tracked parts of `test_data`, and files the commands move to the
trash go to a folder of that copy, not the real trash. Two smoke tests run the built
`a8cli` itself.

- **CliRoundTrip:** every preset in `test_data` keeps all its values when written and
  read back, writing is stable, and A8Manager-written files come back byte for byte.
  A change that changes nothing leaves the file untouched.
- **CliRoundTripRealPresets:** the same check for a folder of real presets, searched
  recursively, given in `A8_REAL_PRESETS_DIR`. Skipped when that is not set.
- **CliParams, CliPresetRead, CliPresetEdit, CliPresetFiles, CliSamples, CliZones,
  CliArchives, CliMidi, CliValidate, CliSync, CliBuild, CliFrontEnd:** the commands,
  including their refusals (samples are never overwritten, unedited values that would
  change need `--allow-data-loss`), dry runs, JSON output, and exit codes.
- **CliApplicationPaths:** the EditManager and PresetArchive code the application uses,
  as the application calls it.
