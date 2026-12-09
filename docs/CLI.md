# a8cli, the A8Manager command line tool

`a8cli` does what the A8Manager application does, without its window. It edits presets, assigns and converts samples, sets up MIDI, validates folders and cards, and copies a folder to a card. It is meant for scripts and for AI agents such as Claude Code, so every command can also answer in JSON.

It uses the application's own code. Presets are read and written by `Assimil8orPreset`, samples are assigned by the `EditManager`, files are converted by the `AudioManager`, and folders are checked by the validator's checks. A preset written by `a8cli` is the preset A8Manager would write.

- [Building](#building)
- [Conventions](#conventions)
- [Parameters](#parameters)
- [Presets](#presets)
- [Samples](#samples)
- [Zones and channels](#zones-and-channels)
- [Building presets from samples](#building-presets-from-samples)
- [MIDI setups](#midi-setups)
- [Validating and cleaning a card](#validating-and-cleaning-a-card)
- [Copying to the card](#copying-to-the-card)
- [Extended firmware](#extended-firmware)
- [Typical tasks](#typical-tasks)

## Building

`a8cli` is built only when asked for, so the normal application build is unchanged.

```sh
git submodule update --init --recursive
cmake -S . -B cmake_build_cli -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DA8MANAGER_BUILD_CLI=ON
cmake --build cmake_build_cli --target a8cli
```

The tool is `cmake_build_cli/Source/Cli/a8cli_artefacts/Release/a8cli`. A Debug build works the same, but JUCE also prints its version, and any failed assertion, to stderr.

To build and run its tests as well, add `-DA8MANAGER_BUILD_TESTS=ON`, then run `ctest --test-dir cmake_build_cli --output-on-failure`.

## Conventions

### Arguments

- Commands are a noun and a verb: `a8cli preset show prst001.yml`. Three are single words: `validate`, `clean-macos`, and `sync`.
- Paths are relative to the current folder.
- Presets are named by their file, for example `MyCard/Drums/prst003.yml`.
- Channels and zones are numbered 1 to 8, as on the module and in the preset file.
- `a8cli --help` lists the commands, and `a8cli <command> --help` shows a command's arguments.

### Global options

| Option | Effect |
|---|---|
| `--json` | Print the result as JSON on stdout. Errors are printed as JSON on stderr. |
| `--dry-run` | Do everything except change files, and report what would change, with a text diff of each preset. |
| `--verbose` | More detail: text diffs, parameter descriptions, log lines. |
| `--quiet` | Print only warnings and errors. |
| `--firmware auto\|stock\|extended` | Whether presets are for the extended firmware (Tallent Edition). `auto`, the default, treats a preset as one for it when it has its settings, or when its card has the firmware's `ext-*.bin`. See [Extended firmware](#extended-firmware). |

### Exit codes

| Code | Meaning |
|---|---|
| 0 | OK |
| 1 | Internal error |
| 2 | Usage: unknown command or option, or a missing argument |
| 3 | Not found: a file or folder does not exist |
| 4 | Invalid value: a wrong type, out of range, or an unknown parameter |
| 5 | Validation failed: `validate` found errors (the results are still reported) |
| 6 | Refused: the change needs a flag, such as `--overwrite`, `--replace`, `--allow-data-loss`, or `--yes` |
| 7 | I/O failure: a file could not be read or written |
| 8 | Parse errors: the preset has lines that can not be read, so saving it would lose them (`--allow-parse-errors`) |

### JSON output

Every result has the same shape. `data` depends on the command, and the field names are stable (`schemaVersion` changes if they ever do).

```json
{
  "schemaVersion": 1,
  "ok": true,
  "command": "preset.set",
  "dryRun": true,
  "data": { "file": "prst001.yml", "changed": true },
  "warnings": [],
  "changes": [
    {
      "file": "prst001.yml",
      "action": "modified",
      "fields": [ { "path": "channel.1.Pitch", "old": 0.0, "new": 2.5 } ],
      "textDiff": "    Channel 1 :\n      LoopMode : 1\n+     Pitch : 2.5\n..."
    }
  ]
}
```

- `changes[].action` is one of `created`, `modified`, `replaced`, `copied`, `converted`, `renamed` (with `from`), `trashed`, or `deleted`.
- A command that ran but found problems (`validate`) also has an `outcome`, such as `"VALIDATION_FAILED"`.

Errors are printed on stderr:

```json
{
  "schemaVersion": 1,
  "ok": false,
  "command": "preset.set",
  "dryRun": false,
  "error": {
    "code": "VALUE_OUT_OF_RANGE",
    "message": "channel.1.Pitch: 99 is out of range -96.0 to 60.0",
    "details": { "value": 99.0, "min": -96.0, "max": 60.0, "parameter": "Pitch", "path": "channel.1.Pitch" }
  }
}
```

The error codes are `INTERNAL`, `USAGE`, `NOT_FOUND`, `INVALID_VALUE`, `VALUE_OUT_OF_RANGE`, `UNKNOWN_PARAMETER`, `VALIDATION_FAILED`, `REFUSED`, `IO_FAILURE`, and `PARSE_ERRORS`.

### What is protected

- **Samples.** A sample is never overwritten. A different file with the same name is refused. Converting a sample already in a preset's folder needs `--replace`.
- **Removed files.** Presets and samples go to the Trash. The only exceptions are macOS metadata (`clean-macos`) and files `sync --delete` removes from the card after backing it up.
- **Values that can not be saved.** Before writing, the new file is read back. If values you did not change would change, the write is refused unless `--allow-data-loss` is given, and the values are listed. Values the writer rounds, such as Level -6.37 saved as -6.4, are reported as warnings.
- **Unchanged files.** A command that changes nothing leaves the file's bytes as they were.
- **Unreadable lines.** A preset with lines that can not be read is not rewritten unless `--allow-parse-errors` is given.
- **Extra lines.** Lines at the end of a preset that are not stock parameters, such as the settings the extended firmware (Tallent Edition) saves, are not parse errors. They are kept as they are, and written back after the stock lines. A change to them counts as a value that can not be saved.
- **Preset numbers.** The number inside a preset file always follows its file name, also after a copy, move, or swap.
- **macOS `._` files.** Every file macOS creates gets an attribute, which a FAT card can only keep in a `._` file next to it. When `a8cli` writes a file or folder on a FAT or exFAT volume, it removes that `._` file. Nowhere else is anything removed.

## Parameters

### `params list [--scope preset|channel|zone] [--name TEXT]`

Every preset, channel, and zone parameter, with:
- its type;
- `firmware`: `stock`, or `extended` for the settings of the [extended firmware](#extended-firmware);
- its default and its range, which come from the application's Default, Min, and Max presets;
- its value labels and allowed CV inputs;
- its description from the application's tool tips.

```sh
a8cli params list --scope channel --name pitch
a8cli params list --json        # everything an agent needs to choose valid values
```

The value types are:

| Type | Values |
|---|---|
| `number`, `integer` | A number in the range. |
| `enum`, `boolean` | The number, or one of the labels: `PlayMode "One Shot"`, `LoopMode Loop/Release`, `Reverse on`. |
| `choice` | One of the choices (`channel.1.XfadeGroup A`). |
| `cvInput` | `Off`, or an input from `1A` to `8C`. Channel parameters also accept `0A` to `0C`, written `CV A` to `CV C` too. |
| `cvInputAndAmount` | `"1A 0.5"`, `Off`, or just `1A` to keep the current amount. In JSON, `{ "input": "1A", "amount": 0.5 }`. |
| `sampleOffset`, `loopLength` | A number of samples, or `unset`. |
| `text` | `Name` (up to 12 characters), or `Sample` (a file name in the preset's folder, up to 47 characters). |

### Parameter paths

| Path | Meaning |
|---|---|
| `Name`, `XfadeAWidth` | A preset parameter (also `preset.Name`). |
| `channel.3.Pitch` | A channel parameter. |
| `channel.3.zone.2.Sample` | A zone parameter. |
| `channel.*.Level`, `channel.1-4.Level`, `channel.1,3,5.zone.*.LevelOffset` | All channels or zones, a range, or a list. |

Names ignore upper and lower case.

## Presets

### `preset list <folder>`

The presets in a folder, with how many channels, zones, and samples each one uses, and how many extra lines each one keeps. It warns about numbers outside 1-199, and about files whose preset number does not match their name.

### `preset show <preset-file> [--all] [--channel N]`

A preset's settings. Like the preset file, it lists only values that differ from the defaults, and only channels and zones that are used, unless `--all` is given. It warns about values A8Manager could not save as they are. The extra lines the preset keeps from the end of its file are listed as they are, in `extraLines`.

```sh
a8cli preset show Drums/prst001.yml --channel 2
a8cli preset show Drums/prst001.yml --json --all
```

### `preset set <preset-file> <path> <value> [<path> <value> ...]`

Sets parameters. Every value is checked before anything is written.

```sh
a8cli preset set prst001.yml Name "Kit 808" channel.1.PlayMode "One Shot" channel.1.PitchCV "1A 1.0"
a8cli preset set prst001.yml 'channel.*.Level' -3 --dry-run
```

Quote paths with `*` so the shell does not expand them.

### `preset reset <preset-file> <path> [<path> ...]`

Sets parameters back to their defaults: `a8cli preset reset prst001.yml channel.2.Pitch 'channel.*.Reverse'`.

### `preset apply <preset-file> --patch <file.json|->`

Applies many changes in one write: all of them, or none if any value is wrong. The patch is either an object of paths and values, or a list of entries applied in order:

```sh
echo '{ "channel.1.Pitch": -12, "channel.1.Reverse": true, "Name": "Low" }' | a8cli preset apply prst001.yml --patch -
```

```json
[
  { "path": "channel.2.Pitch", "default": true },
  { "path": "channel.2.PitchCV", "value": { "input": "2C" } }
]
```

### `preset rename <preset-file> <name>`

Sets the name. Names are up to 12 characters long, and use the characters the application's name editor allows.

### `preset create <folder> [--number N] [--name NAME] [--from PRESET] [--overwrite]`

Creates a preset with the default settings, or with the settings of `--from`. It uses the first free number unless `--number` is given. An existing preset is only replaced with `--overwrite`, and the old file goes to the Trash.

### `preset copy <preset-file> <folder|prstNNN.yml> [--number N] [--with-samples] [--overwrite]`

Copies a preset. Copied to another folder, it keeps its number when that number is free there. `--with-samples` copies the samples it uses too: identical samples already there are left as they are, and a different sample with the same name stops the copy before anything is written.

### `preset move <preset-file> <number> [--swap]`

Gives a preset a new number in its folder. `--swap` swaps it with the preset that already has that number.

### `preset delete <preset-file>`

Moves the preset file to the Trash.

### `preset diff <preset-file> <preset-file>`

Lists every parameter that differs between two presets. When their extra lines differ, the path `extraLines` is listed too.

### `preset export <preset-file> <archive.zip> [--overwrite]`

Writes the preset, and the samples it uses, into a zip file, as the application's export does.

### `preset import <archive.zip> <folder> [--number N] [--overwrite]`

Adds the preset in a zip file to a folder, with its samples. A sample that is already there must be the same file. Otherwise nothing is imported.

## Samples

### `sample info <file|folder>`

Shows the format of a file, or of every audio file in a folder: sample type, bits, rate, channels, length, and the memory it uses on the module. It also says whether the Assimil8or can play the file, and if not, why: for example floating point samples, a name that is too long, or characters the module does not accept.

### `sample assign <preset-file> <channel> <zone> <file> [<file> ...] [--replace]`

Assigns samples to zones, starting at the given zone. It does what dropping them onto the editor does:
- Samples from elsewhere are copied into the preset's folder, or converted to a WAV the module plays.
- A stereo sample makes the next channel its right side.
- The minimum voltages of the new zones are spread out.

A sample already in the preset's folder that has to be converted is only replaced with `--replace`. A Stereo/Right channel can not be assigned to: assign to the channel before it.

```sh
a8cli sample assign Drums/prst001.yml 1 1 ~/Samples/kick.wav ~/Samples/snare.aif
```

### `sample convert <file> [<file> ...] [--out-folder FOLDER] [--replace]`

Converts files to a WAV the Assimil8or plays: integer samples, 8 to 24 bits, mono or stereo.
- With `--out-folder`, the converted file goes there.
- Without it, the converted file is written next to the original: an `.aif` becomes a `.wav` of the same name.
- Converting a `.wav` in place needs `--replace`. With `--replace`, the original goes to the Trash, and presets in its folder switch to the converted file.

### `sample split-stereo <file> [--overwrite]`, `sample mix-mono <file> [--overwrite]`

Writes the two sides of a stereo file as `<name>-L.wav` and `<name>-R.wav`, or both mixed as `<name>-mono.wav`. Existing output files are only replaced with `--overwrite`, and go to the Trash first.

### `sample import <folder> <file> [<file> ...]`

Copies samples into a folder, converting those the module can not play. A file is never overwritten: a sample that is already there must be the same file.

### `sample rename <file> <new-name>`

Renames a sample, and updates the presets in its folder that use it.

### `sample unused <folder> [--trash]`

Lists the samples that no preset in the folder uses. With `--trash`, they are moved to the Trash.

## Zones and channels

These are the channel editor's zone and channel tools, with the same limits as its menus. When a channel's right side, the next channel in Stereo/Right mode, uses the same sample, it changes with it. A Stereo/Right channel is edited through the channel before it.

| Command | What it does |
|---|---|
| `zone delete <preset> <channel> <zone>` | Deletes a zone. The zones after it move up. |
| `zone duplicate <preset> <channel> <zone>` | Inserts a copy of zone 2 to 7 before it, halfway between its neighbours' voltages. With 8 zones in use this would lose zone 8, which needs `--allow-data-loss`. |
| `zone explode <preset> <channel> <zone> <count>` | Slices the zone's sample into `count` equal zones. Replacing zones that are in use needs `--allow-data-loss`. |
| `zone flip <preset> <channel> <zone> <count>` | Reverses the order of `count` zones. Each position keeps its minimum voltage. |
| `zone clear <preset> <channel>` | Deletes every zone of the channel. |
| `zone balance <preset> <channel> <5v\|10v\|kbd\|maj>` | Spreads the minimum voltages: evenly over 0 to 5V or -5 to 5V, in semitones from 0.04V (`kbd`), or on a major scale (`maj`). |
| `channel copy <preset> <channel> <to\|all> [...] [--what settings\|zones\|all\|minvoltages]` | Copies a channel's settings (the default), its zones, both, or its zones' minimum voltages to other channels. |

[Extended firmware](#extended-firmware) settings move with them, as on the module. A zone's own EQ and filter, and its Time Lock beats, move with the zone, and are removed with it. `channel copy` copies the channel's EQ, filter, grain, Time Lock, and mix effects settings (its compressor, sends, send point, and send CV routes) with its settings, except Grain On, which stays as it is, and its zones' with its zones.

## Building presets from samples

### `kit build <folder> <sample-folder|file> [...] [--layout channels|zones] [--first-channel N] [--number N] [--name NAME] [--one-shot]`

Creates a new preset in `<folder>` from samples. A sample folder means all its audio files, sorted by name.
- With `--layout channels` (the default), each sample gets its own channel, as in a drum kit. A stereo sample uses its channel and the next one.
- With `--layout zones`, the samples go into the zones of one channel.

The samples are assigned by the `EditManager`, as in `sample assign`. `--one-shot` sets the channels' PlayMode to One Shot.

```sh
a8cli kit build MyCard/Drums ~/Samples/808 --name "808 Kit" --one-shot
```

### `multisample map <preset> <channel> <sample-folder|file> [...] [--note-names a8manager|rossum] [--zero-volt-note NOTE] [--zones-cv INPUT]`

Assigns samples to a channel's zones by the note in their names: `Piano C3.wav`, `Pad F#2.wav`, `Strings Db4.wav`.
- **Note names.** A sharp is `#` and a flat `b`. `--note-names` says how octaves are numbered. With `a8manager` (the default), middle C (MIDI note 60) is C3, as in A8Manager. With `rossum`, middle C is C4, as in Rossum's manuals (Locutus MIDI reference).
- **Zone order.** The highest note goes in zone 1, as the manual's keyboard balances expect (update manual, Flip).
- **MinVoltage.** Each zone's MinVoltage is set to the note halfway (rounded up) between its note and the next lower one, less half a semitone, at 1V per octave. `--zero-volt-note` is the note at 0V, middle C when not given; the manuals do not fix one, so use the note your keyboard or sequencer sends as 0V. The lowest zone gets -5V.
- **PitchOffset.** Each zone's PitchOffset cancels its note's voltage, so the sample plays at its own pitch when the CV is at its note.
- **`--zones-cv`.** Sets the channel's ZonesCV input, and its PitchCV to the same input with amount 0.50. The manual gives 0.50 as 1V per octave, and it is the default amount (manual, Pitch CV; quick start guide).
- **Upward limit.** The Assimil8or limits how far a sample is transposed up: 6 octaves at 48 kHz, one octave less each time the sample rate doubles, counting the channel Pitch and the zone's PitchOffset. Zones past that are reported as a warning.
- Replacing a channel's existing zones needs `--allow-data-loss`.

```sh
a8cli preset create MyCard/Keys --name Piano
a8cli multisample map MyCard/Keys/prst001.yml 1 ~/Samples/Piano --zones-cv 1A
a8cli multisample map MyCard/Keys/prst001.yml 2 ~/Samples/Rhodes --note-names rossum --zero-volt-note C2 --zones-cv 2A
```

## MIDI setups

A folder's MIDI setups are `midi1.yml` to `midi9.yml`. A setup without a file has the default values, as in the MIDI configuration window.

| Command | What it does |
|---|---|
| `midi params [--verbose]` | Lists the values (`mode`, `assign`, `basicChannel`, `rcvProgramChange`, `xmtProgramChange`, `colACC`, `colBCC`, `colCCC`, `pitchWheelSemi`, `velocityDepth`, `notifications`, `indexBaseKey`), with their ranges. `--verbose` adds their labels. |
| `midi show <folder> [--setup N]` | Shows the setups. |
| `midi set <folder> <setup> <name> <value> [...]` | Sets values, as a number or one of the window's labels. |
| `midi copy <folder> <from-setup> <to-setup> [...]` | Copies one setup to others. |

```sh
a8cli midi set MyCard/Drums 1 mode Multi basicChannel 10 colACC "<= Velocity" indexBaseKey C3
```

- `basicChannel` is 1 to 16, as shown in the window.
- The assignments that can be chosen depend on the mode. Changing the mode picks the new mode's first assignment, as the window does.

## Validating and cleaning a card

### `validate <folder> [--fix names,formats|all] [--locate FOLDER]`

Checks a card, or a copy of one, with the application's validator checks:
- names that are too long, or use characters the module does not accept;
- preset numbers;
- lines that can not be read (extra lines at the end of a preset are kept, and are not errors);
- missing samples;
- sample formats;
- memory use.

It also lists macOS metadata (`._` files, `.DS_Store`, ...), as warnings with a `removeMacMetadata` fix, as A8Manager's validator does. When errors remain it exits with 5, and still reports the results.

| Option | Fix |
|---|---|
| `--fix names` | Renames files and folders with the validator window's automatic names, using 31 characters for folders and 47 for files. Presets that use a renamed sample are updated. A preset file only has its name lower cased, as in `PRST074.yml` to `prst074.yml`. |
| `--fix formats` | Converts samples the module can not play. The originals go to the Trash, and presets switch to the converted files. |
| `--locate FOLDER` | Copies missing samples, found by name, from that folder and its sub folders. |

After fixing, the folder is checked again. With `--dry-run`, the fixes are listed and nothing changes.

### `clean-macos <folder> [--no-index]`

Deletes what macOS writes to a card: `._` files, `.DS_Store`, `.Spotlight-V100`, `.fseventsd`, `.Trashes`, and similar. `--no-index` adds `.metadata_never_index`, so Spotlight leaves the card alone. Some of these files can be in use while the card is mounted. Ejecting and reinserting the card, then running the command again, deals with that.

## Copying to the card

### `sync <local-folder> <card> [--delete] [--backup-dir DIR] [--no-backup] [--clean-macos] [--no-index] [--yes] [--allow-any-dest]`

Copies a local folder, kept as a mirror of the card, to the card.

1. Compares the two by name, size, and content, and shows the summary: new, changed, unchanged, and files only on the card. Hidden files are never copied.
2. Asks for confirmation. When not run in a terminal, `--yes` is required, and without it the command is refused (exit 6). Use `--dry-run` to see the summary first.
3. Copies the card's current contents to a new dated folder, `~/A8Manager Backups/<card>-<date>-<time>`, or under `--backup-dir`. Nothing on the card changes if the backup fails.
4. Copies new and changed files through a temporary file on the card, and checks their sizes. No `._` files are left behind.
5. Leaves files that are only on the card, unless `--delete` is given. Those are in the backup. The module's `app` and `prefs.yml`, and the extended firmware's `ext-*.bin`, at the root of the card, are never removed.
6. `--clean-macos` and `--no-index` tidy the card afterwards.

The card must be under `/Volumes` unless `--allow-any-dest` is given. The two folders must not contain each other.

```sh
a8cli sync ~/Assimil8or/Card "/Volumes/NO NAME" --dry-run
a8cli sync ~/Assimil8or/Card "/Volumes/NO NAME" --yes --no-index
```

## Extended firmware

The [extended firmware](https://github.com/brandon-tallent/assimil8or-extended-firmware) (Tallent Edition) adds an EQ, a multimode filter, grain mode, Time Lock, and mix effects to the Assimil8or. It saves their settings as lines at the end of the preset file, which stock firmware ignores. [ExtendedFirmware.md](ExtendedFirmware.md) describes the lines.

A8Manager and `a8cli` keep these lines when they save a preset, for either firmware. `a8cli` also reads and edits them as parameters, in the units the module shows. `params list` lists them with `"firmware": "extended"`.

| Scope | Parameters |
|---|---|
| channel and zone | `EqOn`, `EqHpf` (Hz, 0 for off), `EqLowFreq`, `EqLowGain`, `EqLowQ`, the same for `Mid` and `High` (Hz, dB, Q 0 to 41), the CV routes `EqLowFreqCv` to `EqHpfCv`; `FilterType`, `FilterCutoff` (Hz), `FilterResonance`, `FilterExtra`, the CV routes `FilterCutoffCv` to `FilterTypeCv`, `FilterRightOffset` (cents) |
| zone | `EqOwn` and `FilterOwn`: the zone has an EQ or a filter of its own. Without it, the zone's Eq and Filter values are not saved. `TimeLockBeats` (0 for Auto) |
| channel | `GrainOn`, `GrainSize` (ms), `GrainOverlap`, `GrainSpray`, `GrainDetune`, `GrainOctave`, `GrainReverse`, `GrainPan`, `GrainShape`, `GrainScan`, `GrainSlide`, `GrainSkew`, and their CV routes `GrainSizeCv` to `GrainPanCv`; `TimeLockOn`, `TimeLockTempo`, `TimeLockSpeed` (%), `TimeLockClockInput`, `TimeLockClockPulses` |
| channel (mix effects) | the channel's compressor: `CompRatio`, `CompThreshold` (dB below full scale), `CompAttack`, `CompRelease`, `CompDrive` (%), `CompGain` (dB), `CompMix` (%), `CompSidechain`; `ReverbSend`, `DelaySend` (%), `SendPoint` (Post or Pre), and the CV routes `ReverbSendCv`, `DelaySendCv` |
| preset (mix effects) | the mix outputs' compressor, `MixCompRatio` to `MixCompSidechain`; the reverb, `MixReverbAlgo`, `MixReverbDecay` (s), `MixReverbDamp`, `MixReverbLevel`, `MixChorusRate`, `MixChorusDepth`; the delay, `MixDelayTime`, `MixDelayFeedback`, `MixDelayLowCut`, `MixDelayHighCut`, `MixDelayLevel`, `MixDelayTempo`; and their CV routes, `MixReverbDecayCv` to `MixChorusDepthCv`, which can not use `0A` to `0C` |

CV routes are `cvInputAndAmount` values, as stock ones: `"1A 0.5"`. An amount of 1.00 is the firmware's 100.

- **Steps.** Frequencies are steps of 1/120 octave, saved as the firmware saves them: `EqLowFreq 800` is saved as 798, with a warning. Gains are steps of 0.1 dB.
- **Limits.** Values the firmware would limit are limited when saved, with a warning. The Low and High bands allow 10 dB as a shelf (Q 0), 18 dB as a bell.
- **Which presets.** Extended settings can be set in a preset that already has them, or that is on a card with the firmware's `ext-*.bin`. Otherwise `--firmware extended` is needed, and `--firmware stock` refuses them.
- **Formats.** The firmware's lines have had 3 layouts. Older ones are read, and an edit writes the current one. A newer layout than A8Manager knows is kept as it is, and its settings can not be edited.
- **Mix effects.** A preset without mix effects lines uses the firmware's defaults, and `preset show` reports them. The first mix setting writes all of them, as the module does, and the lines go away when every mix setting is back at its default.
- **Kept as text.** Lines A8Manager does not know, and mix effects in a newer format, are kept as they are. `preset show` lists them under `otherExtraLines`, and `preset diff` compares them as text, under `extraLines`.

```sh
a8cli preset show Card/Drums/prst001.yml                          # stock and extended settings
a8cli preset set Card/Drums/prst001.yml channel.1.EqOn On channel.1.EqLowGain 3 channel.1.FilterType "LP 24" channel.1.FilterCutoff 2000
a8cli preset apply Card/Drums/prst001.yml --patch - <<< '{ "channel.1.zone.2.EqOwn": "On", "channel.1.zone.2.EqMidGain": -6 }'
a8cli --firmware extended preset set prst005.yml channel.3.GrainOn On  # a preset that does not use the firmware yet
```

## Typical tasks

**Look at a card.**

```sh
a8cli validate "/Volumes/NO NAME"
a8cli preset list "/Volumes/NO NAME/Drums"
```

**Make a drum kit, tune it, and check it.**

```sh
a8cli kit build ~/Assimil8or/Card/Drums ~/Samples/Kit1 --name "Kit 1" --one-shot
a8cli preset set ~/Assimil8or/Card/Drums/prst001.yml channel.1.Pitch -2 'channel.*.Release' 0.3
a8cli validate ~/Assimil8or/Card
```

**Change a lot at once, safely.**

```sh
a8cli preset apply prst004.yml --patch changes.json --dry-run --json   # check
a8cli preset apply prst004.yml --patch changes.json                     # write
```

**Put the work on the card.**

```sh
a8cli sync ~/Assimil8or/Card "/Volumes/NO NAME" --dry-run
a8cli sync ~/Assimil8or/Card "/Volumes/NO NAME" --yes --clean-macos --no-index
```
