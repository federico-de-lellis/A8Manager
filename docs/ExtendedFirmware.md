# The extended firmware's preset lines

The extended firmware for the Assimil8or, Tallent Edition, by Brandon Tallent (<https://github.com/brandon-tallent/assimil8or-extended-firmware>), adds settings that stock firmware does not have. It saves them as lines appended to `prstNNN.yml`. Stock firmware ignores these lines, and drops them when it saves the preset.

A8Manager keeps the lines at the end of a preset (`PresetProperties::getExtraLines`), and writes them back after the stock lines. `Source/Assimil8or/Extended` reads and writes them; `a8cli` edits them as parameters (see [CLI.md](CLI.md#extended-firmware)).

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
| `MixFX<n>` | 16 bytes of the mix effects settings (compressors, sends, reverb, delay) |

- **Zones.** A zone line gives the zone an EQ or a filter of its own. A zone that has one always has its `EQ` or `FILT` line.
- **Frequencies** are steps of 1/120 octave, from 20 Hz to 20 kHz. They are written in whole hertz when that reads back as the same step, otherwise with two decimals. A8Manager uses the firmware's own formulas, so it writes the same digits.
- **CV sources** are -4 for off, -3 to -1 for the channel's own CV A to C, and 0 to 23 for inputs 1A to 8C. Amounts are -100 to 100.
- **Filter types** are 0 Off, 1 LP 24, 2 LP 12, 3 BP 24, 4 BP 12, 5 HP 24, 6 HP 12, 7 Notch 24, 8 Notch 12, 9 Band Stop, 10 Dual L/BP.
- **Time Lock tempo sources** are 0 channel 1's (Own on channel 1), 1 Own, 2 Speed, 3 MIDI clock, 4 CV clock.
- **Lines the firmware ignores**, such as a line with the wrong number of values, are kept by A8Manager as they are, and the validator warns about them. The firmware limits values outside its ranges. A8Manager does the same when it saves an edit, and the validator warns about them too.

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
