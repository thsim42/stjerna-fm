# Stjerna FM

**A simple music machine for beginners. Blow off some steam. Cause a little havoc. No skills needed.**

Stjerna FM is firmware for the **M-VAVE FM-1** pocket synthesizer. Press PLAY and a band plays. Turn a knob and it plays something else. Everything is made to fit together, whatever you choose.

## How to play (version 0.4)

Switch it on and it has already picked a mood and a band for you, a different one each time. Press PLAY.

| Control | What it does |
| --- | --- |
| **PLAY** | starts the band. Press it again and the band stops with a big ending. When the music has stopped, hold it for 2 seconds to open a saved song |
| **PRESETS** | the mood: Big Rock, Dark, Fast, Weird, Heavy, Blues, Night, Party, Garage, Surf, Funk, Space. A mood sets everything at once |
| **KNOB 1, 2, 3, 4** | Beat, Bass, Chords, Lead. The first click opens a menu, the next ones move through it. Stop turning, and what is marked is chosen after a moment, in time with the music. In the Beat menu, the beats that suit the mood come first. A new instrument starts with its sound in the middle |
| **ALGORITHM** | the volume of the part you touched last |
| **HOME held + KNOB 1, 2, 3, 4** | the sound of each part, dark to bright. The middle is friendly, the ends are wild |
| **HOME held + SELECT** | Room to Space: where the whole band plays, from a small dry room to outer space |
| **HOME held + ALGORITHM** | the same, only for the part you touched last |
| **SELECT** | slower, faster |
| **FX** | Fill: the drummer shows off |
| **SCL** | Stutter: the band gets stuck for a bar |
| **ENV** | Tape: the band sinks to a stop like a tape somebody holds, then winds up again and goes on |
| **LFO** | Lift: the band moves up for four bars, from the next time the chords start over. Press it two or three times to go higher, four times to change your mind. While it waits, its light blinks as many times as you pressed |
| **ARP** | when Chords or Lead plays **Stairs ARP** (the last choice in their menus): the first press shows how the notes go up and down, the next ones change it: Up, Down, Wave, Skip, Random. Hold it to go faster: x1, x2, x4, and back |
| **EDIT** | make the beat your own. The white keys are the 16 steps of the kick: press a dark key for a hit, a lit one to take it away. EDIT again: the snare, then the hi-hat. Turn any knob to leave, and the beat stays |
| **GLO** | autoplay: the band plays by itself, changes something every few bars and tells you what. Touch anything and you play on from there |
| **SAVE** | keeps your song, with a name made for you. SELECT picks one of 20 places, SAVE keeps it there |
| **REC held** | help: what you can do on the screen you are on. Let go and you are back |
| **HOME** | "Clear effects?" Press HOME again and everything you changed goes back to how the mood was made. Always sounds good |
| **The keys** | show the notes of the part whose knob you turned last (Bass, Chords or Lead). Press a dark key and its note joins in; press a lit one and it drops out. The rhythm stays |
| **OCT+** | training wheels on: every note you add fits the music |
| **OCT-** | training wheels off: exactly the key you press |
| **MASTER** | volume |

HOME and PLAY are always lit. SAVE, EDIT, GLO and REC glow softly. The effect buttons pulse with the beat when they can do something, and blink fast while they do it.

A keyboard or wind instrument on MIDI IN plays the lead sound too. SEQ is resting: it does nothing yet. Saved songs are written when the music stops, so stop it with PLAY before you switch off (SAVE blinks until it is done). Leave it alone for a minute and the star comes up, with the version and the credits.

## Install and build

- **Install it:** <https://thsim42.github.io/stjerna-fm/>, in Chrome or Edge. Help: [INSTALL-TEST-BUILD.md](INSTALL-TEST-BUILD.md). One file works on every FM-1, with the old or the new flash chip.
- **Build it:** GitHub builds every push (`.github/workflows/build.yml`). To build it yourself: [BUILDING.md](BUILDING.md).
- **Version:** `STJERNA_VERSION` in `firmware/src/stjerna.h`.
- **Identity:** the FM-1 answers installers with `FM-1_97853762` (`FM-1_9`, then STJERNA on a phone keypad) and the version's digits: version 0.4 is `FM-1_9785376204`.

## Your saved work when you switch firmware

Back up first, with the firmware you are on now. Stjerna FM keeps its 20 songs in a place of their own, which neither Felucca nor Polka-FM uses, and touches none of the projects and presets they saved.

## Separate from Polka-FM

Stjerna FM and [Polka-FM](https://github.com/thsim42/Polka-FM) are two projects. Nothing done in this repository changes Polka-FM. The build and installer setup here was adapted from it.

## Credits and licence

Stjerna FM is a modified version of Felucca 1.8.4 (changed from December 2026 on). Felucca is by Leo Kuroshita ([@kurogedelic](https://github.com/kurogedelic)), Hügelton Instruments, Copyright (C) 2026. Stjerna FM is free software under the same licence, [GPL-3.0-only](LICENSE), with no warranty: whoever gets the firmware must also be able to get its source.

It uses [Felucca-Engines](https://github.com/hugelton/Felucca-Engines) (MIT) for its sound engines and [felucca-bsp](https://github.com/hugelton/felucca-bsp) (MPL-2.0) for the FM-1's hardware. These and the other parts keep their own licences: see [CREDITS.md](CREDITS.md), [LICENSING.md](LICENSING.md) and [LICENSES/](LICENSES/).

Stjerna FM is independent. It is not affiliated with or supported by Hügelton Instruments or M-VAVE; please don't report its problems to them. M-VAVE and FM-1 are trademarks of their respective owners.
