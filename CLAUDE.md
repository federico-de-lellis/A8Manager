# A8Manager

A8Manager is a JUCE (C++20, CMake) application for managing presets and samples on the Rossum Electro-Music Assimil8or. This fork adds `a8cli`, a command line tool that does what the application does, without its window, for scripts and agents. It started as a fork of `cpr2323/A8Manager`. Work happens only in this fork: nothing is offered upstream, and no pull requests go to `cpr2323`.

## Building

Submodules (JUCE, oolib) use SSH URLs in `.gitmodules`. In this clone they are overridden to HTTPS in `.git/config`; never edit `.gitmodules`.

```sh
git submodule update --init --recursive

# fast local work: arm64 only, Ninja, with the tests and the command line tool
cmake -S . -B cmake_build_dev -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_OSX_ARCHITECTURES=arm64 \
      -DA8MANAGER_BUILD_TESTS=ON -DA8MANAGER_BUILD_CLI=ON
cmake --build cmake_build_dev
ctest --test-dir cmake_build_dev --output-on-failure

# the default build (universal arm64 + x86_64, no tests, no a8cli). its settings must stay as they are
cmake -S . -B cmake_build -DCMAKE_BUILD_TYPE=Release && cmake --build cmake_build --config Release
```

Built files are in `cmake_build_dev`:

| What | Where |
|---|---|
| The application | `A8Manager_artefacts/Debug/A8Manager.app` |
| The command line tool | `Source/Cli/a8cli_artefacts/Debug/a8cli` |
| The tests | `tests/A8ManagerRegressionTests_artefacts/...` and `tests/A8CliTests_artefacts/...` |

`cmake_build*` folders are git ignored.

**Real presets.** `test_data/UserCardBackup/` is a local copy of a card backup (factory content). It is excluded in `.git/info/exclude` and must never be committed. The tests only use the tracked parts of `test_data`. To check that real presets round trip:

```sh
A8_REAL_PRESETS_DIR="$PWD/test_data/UserCardBackup" ctest --test-dir cmake_build_dev -R CliRoundTripRealPresets -V
```

**FAT volume.** To check that what the application writes on a card leaves no `._` files, point `A8_FAT_DIR` at a folder on a FAT or exFAT volume (a disk image made with `hdiutil create -fs MS-DOS` will do; never the real card without the user's OK):

```sh
A8_FAT_DIR=/Volumes/A8FATTEST ctest --test-dir cmake_build_dev -R CliFatVolume -V
```

## Architecture

### 1. Core: `Source/Assimil8or/`

UI-free. Both the application and `a8cli` use it.

| Area | Files |
|---|---|
| Presets | `Assimil8orPreset` parses and writes `prstNNN.yml`. `getFileContents` gives the exact text `write` writes. Unknown lines at the end of a preset (extended firmware settings) are kept in the preset's `extraLines` property and written back after the stock lines. |
| Preset model | `Preset/{Preset,Channel,Zone}Properties` are ValueTree wrappers. `Preset/Data/{Default,Min,Max}Preset.xml` hold the defaults and ranges, read through `ParameterPresetsSingleton`. `PresetHelpers` holds the name rules. |
| Editing | `Editor/EditManager` assigns samples, holds the zone tools, the minimum voltage rules, balance, and channel cloning. `Editor/SampleManager` provides sample metadata. Both moved out of `Source/GUI`. |
| Audio | `Audio/AudioManager`: `stageSampleForPreset` copies or converts samples into a preset folder, plus split stereo, mix to mono, and readers. |
| Validation | `Assimil8orValidator` is the threaded validator used by the application. `Validator/ValidatorChecks` holds the actual checks, and runs on any thread. `Fixer/FixerHelpers` works out the automatic rename, renames a sample and updates the presets that use it, and finds those presets. |
| Other | `MidiSetup/MidiSetupFile` (`midi1.yml` to `midi9.yml`), `PresetArchive` (zip export and import), `FileTypeHelpers` (file names, valid characters), `Trash` (moves files to the trash, through a handler tests replace), `DirectoryScan` (lists folders with `std::filesystem`, because JUCE's iterator on macOS hides `._` files; finds macOS metadata; removes a written file's `._` file on FAT and exFAT). |
| Extended firmware | `Extended/ExtendedSettings` reads and writes the extended firmware's (Tallent Edition) settings from a preset's `extraLines`, in its order and with its limits. `Extended/ExtendedFirmware` holds its ranges, defaults, frequency steps, and the module's texts. `Extended/ExtendedParameterList` lists every setting as a parameter (name, range, labels, units, page, typed values), for a8cli and the editor. `Extended/ExtendedResponse` works out the EQ's and filter's response for the graphs. See `docs/ExtendedFirmware.md`. |

### 2. Command layer: `Source/Cli/Commands/`

Each command is a plain function taking an args struct and returning a `CommandResult`, which holds data, warnings, file changes, an error code, and an outcome. Commands never print, parse argv, or exit, so an MCP server can call them later.

| File | Contents |
|---|---|
| `ParameterSchema` | Every parameter: type, labels, getter and setter through the wrappers. Ranges and defaults come from the XML presets. |
| `ExtendedParameters` | The parameters of `ExtendedParameterList` as `ParameterInfo` (`isExtended`), read and written through `ExtendedSettings`. `--firmware auto\|stock\|extended` decides where they can be set. `CliExtendedGolden` keeps their output the same. |
| `PresetPath`, `ParameterValues` | Paths such as `channel.3.zone.2.Sample`, and value checking. |
| `PresetEdits` | The write pipeline: edit a copy, render with `Assimil8orPreset::getFileContents`, parse it back, diff, refuse lost values, and write only if something changed. Also `writePresetFile` and `saveEditedPreset`. |
| `EditSession` | Sets up AppProperties, the edit preset, AudioManager, EditManager, and SampleManager the way `Main.cpp` does, without a UI. |
| Commands | `*Commands.cpp`: Preset, PresetEdit, PresetFile, Sample, Zone, Build, Midi, Validate, Sync. |
| Helpers | `FileOps`: data-only copies, and the command layer's way into the core's trash and `._` removal. |

### 3. Front end: `Source/Cli/`

`CliApp` parses arguments and prints text or `--json`, and sets the exit code. `CliCommandSpecs.cpp` lists every command. `A8Cli.cpp` holds `main`.

### 4. The editor's extended settings: `Source/GUI/Assimil8or/Editor/Extended/`

Fork-only. `ExtendedChannelPanel` (a channel's EXT view) and `ExtendedMixPanel` (the MIX FX tab) build their fields from `ExtendedParameterList` with `ExtendedControl` and `ExtendedPage`, and write through `EditManager::setExtendedValue`. `ExtendedFirmwareMode` decides from the Settings' Firmware page (`GuiProperties::firmwareMode`) whether they are shown.

### Build

The `a8cli` target exists only with `-DA8MANAGER_BUILD_CLI=ON`. Its sources are listed in `Source/Cli/A8CliSources.cmake`, which the tests reuse. It must not link a `juce_gui_*` module: `JuceHeader.h` only includes linked modules, so GUI code fails to compile there.

## Conventions

- **Code style.** Match the existing code exactly:
  - JUCE style, with a space before call and declaration parentheses: `foo (a)`, `void bar ()`;
  - Allman braces, 4 spaces;
  - brace initialisation with `auto` (`const auto x { ... };`);
  - camelCase, `k` prefixed constants, `juce::` always written out;
  - lower case `//` comments that say why;
  - no file header comments.
- **Line endings.** `.gitattributes` checks files out with CRLF. Keep each file's line endings when editing.
- **Never duplicate** parsing, writing, validation, conversion, or editing logic. Reuse the core. If the logic is in GUI code, first move it into the core in its own commit, so the GUI calls the same code.
- **Commits:**
  - Refactors of existing code go in their own commits, separate from CLI-only additions, and each one leaves the application behaving exactly as before.
  - Make no unrelated reformatting.
  - Work on a feature branch.
  - Do not add AI or co-author attribution to commits or pull requests.
- **After each step,** build the application, the tests, and `a8cli`, and run `ctest`.
- **`a8cli` must keep its guarantees:**
  - never overwrite or remove a user's sample without an explicit flag;
  - removed files go to the Trash;
  - writes support `--dry-run`;
  - unedited values that would change need `--allow-data-loss`;
  - unchanged files are not rewritten.

## Using a8cli

`docs/CLI.md` describes every command, the JSON format, and the exit codes. In short:

```sh
A=cmake_build_dev/Source/Cli/a8cli_artefacts/Debug/a8cli
$A params list --json                                        # every parameter, its type, range, labels, and default
$A preset show Card/Drums/prst001.yml --json                 # a preset's settings
$A preset set Card/Drums/prst001.yml channel.1.PlayMode "One Shot" 'channel.*.Level' -3 --dry-run
$A preset apply Card/Drums/prst001.yml --patch changes.json  # many edits in one write
$A sample assign Card/Drums/prst001.yml 2 1 ~/Samples/snare.wav
$A kit build Card/Drums ~/Samples/Kit --name "Kit 1" --one-shot
$A multisample map Card/Keys/prst001.yml 1 ~/Samples/Piano --zones-cv 1A
$A midi set Card/Drums 1 mode Multi basicChannel 10
$A validate Card --fix names --locate ~/Samples
$A sync Card "/Volumes/NO NAME" --dry-run                    # then --yes, after checking the summary
```

For agents:
- Use `--json`. Read `ok`, `error.code`, `changes`, and `warnings`.
- Check with `--dry-run` before writing.
- Never pass `--allow-data-loss`, `--overwrite`, `--replace`, `--delete`, or `--yes` without the user asking for it.
- Edit a local mirror of the card, and copy it with `sync`.

## Known issues in the application

None known.

Fixed in this fork: the writer dropped the settings of channels that have no sample in zone 1, losing data in 14 of 137 factory presets. Saving also dropped the lines the extended firmware (Tallent Edition) appends to presets; they are now kept. In the preset list, Move up/down left the moved files with their old numbers, and saving the edited preset after a move overwrote the preset that took its file; Paste asked before overwriting according to the selected preset, not the one it pastes over (the pasted number was already right). A channel's Revert put back channel 1's settings, whichever channel it was; it now reverts that channel, through `EditManager::revertChannelSettings`. The validator window's Rename and Auto Rename left the presets that use a renamed sample with its old name, Auto Rename shortened folders to 47 characters (31), and Auto Rename All could rename a folder before the files in it. They now go through `FixerHelpers::renameSample` and `FixerHelpers::autoRename`, which rename in a8cli's order and update the presets. The Rename dialog also dropped the extension of a name typed without one; it now keeps the file's, through `FixerHelpers::getNameKeepingExtension`. It also took names longer than the limit once the extension was added, and characters the module does not accept; OK is now enabled only when `FixerHelpers::getNameProblem` finds nothing. For a preset's sample it could not read, the validator gave the preset file's size; it now gives the sample's. Exporting a zip over an existing file appended to it, and importing a zip replaced samples already in the folder; `PresetArchive` now replaces the zip, and imports nothing when a sample there has other contents. Deleting a folder in the file view was permanent and failed for folders that are not empty; it now moves the folder to the trash through `Trash::moveToTrash`. On macOS the validator never saw the `._` files macOS writes to a card, and the files the application wrote there got them; the validator now lists them with a fix that deletes them (and CLEAN MACOS for all), and the application removes the `._` file of what it writes, through `DirectoryScan`.
