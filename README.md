# Stjerna-FM

Stjerna-FM is firmware for the **M-VAVE FM-1** pocket synthesizer. The goal: easy to use for beginners with no experience of synthesizers or making music.

**Where it stands: version 0.1, a plain base.** It plays and works exactly like [Felucca](https://github.com/hugelton/Felucca) 1.8.4, the open-source firmware it is built on, and only carries its own name, version and identity number. None of Stjerna-FM's own features are in it yet.

- **Install it:** [INSTALL-TEST-BUILD.md](INSTALL-TEST-BUILD.md). One file works on every FM-1, with the old or the new flash chip.
- **Build it:** GitHub builds every push (`.github/workflows/build.yml`). To build it yourself: [BUILDING.md](BUILDING.md).
- **Version:** `STJERNA_VERSION` in `firmware/src/stjerna.h`.
- **Identity:** the FM-1 answers installers with `FM-1_97853762` (`FM-1_9`, then STJERNA on a phone keypad) and the version's digits: version 0.1 is `FM-1_9785376201`.

## Your saved work when you switch firmware

Back up first, with the firmware you are on now. Firmwares built on Felucca (Polka-FM too) share the same storage places on the FM-1: saving a project or a preset in Stjerna-FM can overwrite what another firmware kept there.

## Separate from Polka-FM

Stjerna-FM and [Polka-FM](https://github.com/thsim42/Polka-FM) are two projects. Nothing done in this repository changes Polka-FM. The build and installer setup here was adapted from it.

## Credits and licence

Stjerna-FM is a modified version of Felucca 1.8.4 (changed from December 2026 on). Felucca is by Leo Kuroshita ([@kurogedelic](https://github.com/kurogedelic)), Hügelton Instruments, Copyright (C) 2026. Stjerna-FM is free software under the same licence, [GPL-3.0-only](LICENSE), with no warranty: whoever gets the firmware must also be able to get its source.

It uses [Felucca-Engines](https://github.com/hugelton/Felucca-Engines) (MIT) for its sound engines and [felucca-bsp](https://github.com/hugelton/felucca-bsp) (MPL-2.0) for the FM-1's hardware. These and the other parts keep their own licences: see [CREDITS.md](CREDITS.md), [LICENSING.md](LICENSING.md) and [LICENSES/](LICENSES/).

Stjerna-FM is independent. It is not affiliated with or supported by Hügelton Instruments or M-VAVE; please don't report its problems to them. M-VAVE and FM-1 are trademarks of their respective owners.
