# The extended firmware's preset lines

The extended firmware for the Assimil8or, Tallent Edition, by Brandon Tallent (<https://github.com/brandon-tallent/assimil8or-extended-firmware>), adds settings that stock firmware does not have. It saves them as lines appended to `prstNNN.yml`. Stock firmware ignores these lines, and drops them when it saves the preset.

A8Manager keeps the lines at the end of a preset (`PresetProperties::getExtraLines`), and writes them back after the stock lines. `Source/Assimil8or/Extended` reads and writes them. A8Manager's editor (see [In A8Manager](#in-a8manager)) and `a8cli` (see [CLI.md](CLI.md#extended-firmware)) edit them, from the same list of parameters.

This page summarises the firmware's `PRESET_FORMAT.md` and `src/preset_extras.c`, as of its version 1.2.2. Those are the reference.

## Lines

Each line is `Key : numbers`, at the preset's indent. `<c>` is a channel and `<z>` a zone, 1 to 8. Only lines that differ from the defaults are written, and a preset with no extended settings is a stock file.

| Line | Numbers |
|---|---|
| `ExtrasFormat` | The layout, always the first line: 3. Without it, the lines are format 1. Format 2 has no Time Lock lines. |
| `EQ<c>`, `EQ<c>Z<z>` | on, HPF (Hz, 0 off, 20 to 350), then frequency (Hz), gain (0.1 dB), Q (0 to 41) for Low, Mid, High |
| `EQCV<c>`, `EQCV<c>Z<z>` | source and amount for Low freq, Low gain, Mid freq, Mid gain, High freq, High gain, HPF |
| `FILT<c>`, `FILT<c>Z<z>` | type, cutoff (Hz), resonance, extra |
| `FILTCV<c>`, `FILTCV<c>Z<z>` | source and amount for cutoff, resonance, extra, type |
| `FILTR<c>`, `FILTR<c>Z<z>` | the right side's cutoff offset on a stereo pair, in cents |
| `Grain<c>` | on, size (0.1 ms), overlap, spray (ms), detune (cents), octave, reverse, pan, shape, scan, slide (0.1 %), skew |
| `GrainCV<c>` | source and amount for size, overlap, spray, detune, slide, scan, shape, pan |
| `TimeLock<c>` | on, then optionally tempo source, speed (0.1 % from 100 %), clock input, clock pulses |
| `TimeLock<c>Z<z>` | the zone's loop length in beats, 1 to 128 |
| `MixFX<n>` | 16 bytes of the mix effects settings, from byte 16(n-1), written when any is not 0 |

- **Zones.** A zone line gives the zone an EQ or a filter of its own. A zone that has one always has its `EQ` or `FILT` line.
- **Frequencies** are steps of 1/120 octave, from 20 Hz to 20 kHz. They are written in whole hertz when that reads back as the same step, otherwise with two decimals. A8Manager uses the firmware's own formulas, so it writes the same digits.
- **CV sources** are -4 for off, -3 to -1 for the channel's own CV A to C, and 0 to 23 for inputs 1A to 8C. Amounts are -100 to 100.
- **Filter types** are 0 Off, 1 LP 24, 2 LP 12, 3 BP 24, 4 BP 12, 5 HP 24, 6 HP 12, 7 Notch 24, 8 Notch 12, 9 Band Stop, 10 Dual L/BP.
- **Time Lock tempo sources** are 0 channel 1's (Own on channel 1), 1 Own, 2 Speed, 3 MIDI clock, 4 CV clock.
- **Lines the firmware ignores**, such as a line with the wrong number of values, are kept by A8Manager as they are, and the validator warns about them. The firmware limits values outside its ranges. A8Manager does the same when it saves an edit, and the validator warns about them too.

## Mix effects

The `MixFX` bytes are the firmware's `struct mix_settings` (`ext/mix_fx.h`). Byte 0 is the layout, 1. When it is not 1 (ie. no `MixFX` lines), the firmware uses its defaults. CV route sources and amounts are signed bytes (252 is -4, off).

| Bytes | Settings |
|---|---|
| 0 | the layout: 1 |
| 1 to 64 | channel 1 to 8 compressors, 8 bytes each: ratio (0 Off, 1.5:1, 2:1, 3:1, 4:1, 6:1, 10:1, 20:1, 8 Limit), threshold (dB below full scale, 0 to 40), attack (0.05 to 100 ms as 0 to 10), release (20 to 2000 ms as 0 to 6), drive (%), gain (dB, 0 to 24), mix (%), sidechain (0 itself, 1 to 8 a channel, 9 the Sample input) |
| 65 to 72 | the mix outputs' compressor, as a channel's |
| 73 to 80, 81 to 88 | channel 1 to 8 reverb sends, then delay sends (%) |
| 89 to 94 | reverb algorithm (0 to 9), decay (0.1 s, 2 to 100), damp, level, chorus rate, chorus depth |
| 95 to 100 | delay time (1/16 to 1/1 as 0 to 10), feedback (0 to 120 %), low cut, high cut (0 to 6), level, tempo (0 MIDI clock, 1 to 8 a channel's Time Lock tempo, 9 to 209 for 40 to 240 BPM) |
| 101 to 132 | channel 1 to 8 send CV routes: source and amount for the reverb send, then the delay send |
| 133 to 152 | CV routes for decay, damp, reverb level, delay time, feedback, low cut, high cut, delay level, chorus rate, chorus depth |
| 153 to 160 | channel 1 to 8 send points: 0 Post (after the channel's level and mute), 1 Pre |
| 232 to 239 | from version 1.3.0: channel 1 to 8 Poly: 0 Off, 1 On, 2 Key (`MixFX15`) |
| 240 to 255 | from version 1.3.0: channel 1 to 8 playback direction, 2 bytes each: flags (2 Ping-Pong), and the Reverse CV source + 4, 0 Off (`MixFX16`) |

Poly and the playback direction are not mix settings. They are kept whatever byte 0 is: a mix edit that starts from the defaults keeps them, as the firmware does, and they move with a channel when it is copied. A8Manager and `a8cli` edit them as the channel parameters `Poly` (Off, On, Key), `PingPong`, and `ReverseCv` (a CV input). An edit leaves byte 0 as it is, so a preset without mix settings keeps the mix defaults. As on the module, turning `PingPong` on sets the stock Loop Mode to Loop, and choosing a `ReverseCv` input turns the stock Reverse off. The module itself drops Ping-Pong when the Loop Mode is changed, and the Reverse CV input when Reverse is turned on. Key is played only by a firmware built with key notes; others play it as Off. A Stereo/Right channel plays with its master's Poly.

The defaults are a ratio of Off, a threshold of 20, attack 4, release 3, mix 100 %; reverb algorithm 1, decay 25, damp 20, level 80, chorus rate 40, depth 50; delay time 5, feedback 45, low cut 3, high cut 2, level 80, tempo MIDI clock; every route off, with an amount of 0.

## In A8Manager

- **Which presets.** Settings has a Firmware page: Auto, Stock, or Extended. Auto shows the extended settings for a preset that was loaded with them, or that is on a card with the firmware's `ext-*.bin`. Stock hides them, and still keeps them when a preset is saved. The EXTENDED label in the preset header shows whenever a preset has the lines.
- **A channel's settings.** STOCK and EXT, next to CHANNEL TOOLS, switch every channel between its stock columns and its extended pages: EQ, FILTER, GRAIN, TIME LOCK, COMP / SENDS, and PLAYBACK, as the module's pages behind Mutate, Envelope, Phase Mod, Pitch, and Pan/Mix, and its Poly page and direction fields. PLAYBACK greys out Poly on a Stereo/Right channel, Ping-Pong when the Loop Mode is not Loop, and the Reverse CV while Reverse is on, as the module does not use them then. Each value has its CV route under it. The EQ and filter pages draw their response, as the module's graphs do.
- **A zone's EQ and filter.** EDIT CHAN or ZONE n picks the channel's, or the selected zone's. A zone that uses its channel's shows the channel's values in grey; editing one gives the zone a copy of the channel's, and FOLLOW CHANNEL lets it use the channel's again. A zone with its own has a dot on its tab.
- **Mix effects.** A MIX FX tab after CH 8 has the reverb, the delay, the mix outputs' compressor, and every channel's sends.
- **Values** are typed and shown as the module shows them (1.2k, a Q of Shelf or 0.50 to 16.0, -20 dB), move in its steps when dragged with Command held, and have Default and Revert on the right-click menu. Values the firmware would limit are limited as they are set, ie. a shelf's gain to 10 dB. Settings in a newer format than A8Manager knows are shown, but can not be edited.

## Cards

The firmware loads its extension from `ext-<build id>.bin` at the root of the card. `prefs.yml` gets a `HighContrast` line. Resample writes ordinary WAV files, named `<preset>-<channel>-<NN>.wav`, in the preset's folder. A8Manager's validator knows these files, and `a8cli sync --delete` never removes `app`, `prefs.yml`, or `ext-*.bin` from the card.

## License

The firmware's format documentation and source, which the values and rules above come from, are under this license:

```
MIT License

Copyright (c) 2026 Brandon Tallent

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

The extended firmware is unofficial, and not affiliated with or endorsed by Rossum Electro-Music.
