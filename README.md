<!-- © 2026 Danvion Michael Grant — all rights reserved -->
# Tunsicelody Double Bass

A jazz upright / double bass instrument for FL Studio (VST3, plus AU on macOS and a Standalone app).
The plugin window is the Tunsicelody artwork itself: the painted knobs, wheels, buttons and keyboard all work.

![screenshot](dmgrant-tunsicelodybass-screenshot.png)

## How it makes the sound
Each note is a modelled plucked string (not samples), shaped the way an upright behaves:
- **Short-sustain envelope** - quick bloom, fast die-away, so walking lines bounce.
- **Hollow body** - Helmholtz air bloom (~82 Hz), spruce-top wood knock (~220 Hz), boxiness scoop (~430 Hz).
- **Pitch drop** - hard plucks start a little sharp and settle, like a thick string stretching.
- **Wood click and growl** - a short click and a saw "bark" on harder notes only.
- **Warm saturation** - asymmetric, so hard notes get the "mwah" while soft notes stay round.
- **12 dB low-pass with velocity tracking** - soft notes are dark, dug-in notes open up.
- **Ghost notes** - very soft notes (velocity below about 15) become muted thumps.
- **Small dark room reverb**.

## Controls
| Section | Control | What it does |
|---|---|---|
| Performance | Expression | Growl, bark, click and pitch drop on hard notes |
| | Dynamics | How much velocity changes loudness and brightness (0 % = every note the same) |
| | Vibrato | Delayed left-hand vibrato on held notes |
| Tone Shaping | Tone | Amount of hollow wood body (0 % = piezo/DI, 100 % = full body) |
| | Filter | Low-pass cutoff (200 Hz - 6 kHz) |
| | Resonance | Low-pass resonance |
| Envelope | Attack / Decay / Sustain / Release | Amplitude shape. Defaults 8 ms / 650 ms / 25 % / 120 ms |
| Master | Volume / Pan / Reverb | Output level, stereo position, room amount |
| | PITCH wheel | Pitch bend, +/- 2 semitones (springs back) |
| | MOD wheel | Adds vibrato |
| | LEGATO / POLY / MONO | Legato: overlapping notes slide without re-plucking. Poly: up to 8 notes. Mono: one note, re-plucked |
| | Keyboard | Click to play (lower on the key = louder). Keys light up when notes play |

Hover a knob to see its value. Double-click a knob to reset it.
MIDI: pitch bend, CC1 mod wheel, CC11 expression (volume), CC64 sustain pedal, CC120/123 panic.

The painted keyboard is not a standard piano layout, so every key plays one semitone above the key to its
left (lowest key = FL Studio C1). Hover over a key to see its note name.

## Building
Built automatically by GitHub Actions (`.github/workflows/build.yml`) for Windows and macOS.
Plugin code: `Tdbs`, manufacturer code `Dmgr`.

JUCE 8 is licensed under AGPLv3 or a commercial licence (with a free tier for small developers); check juce.com
before selling this plugin. VST is a trademark of Steinberg Media Technologies GmbH.

<!-- © 2026 Danvion Michael Grant — all rights reserved -->
