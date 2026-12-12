# PIKOVIBE for the M-VAVE FM-1

A break machine you play with a ghost, after the Pikocore XL. Nine kits with grooves A to D and fills, 38 punch-in
effects for any key with three settings each, a ghost that cuts and punches in time by dice you can keep, and a
tape that grabs the last bars.

![PIKOVIBE on the FM-1](docs/card.png)

**The manual is [fm1/README.md](fm1/README.md)**.

## Install

- On [The Firmware Hub](https://thefirmwarehub.com/): PIKOVIBE's card, **Install**, in Chrome or Edge with the FM-1
  on USB. Or take the `.fwsc` from this repository's newest release.
- To leave it: install any other firmware the same way (the package carries the update loader), or the hub's
  **Back to the official firmware**.
- PIKOVIBE's app slot is the biggest: installing it erases a song another firmware saved in that flash.

## On the VIBE FM

PIKOVIBE for the VIBE FM is in [ewlusky/pikovibe](https://github.com/ewlusky/pikovibe).

## This repository

The FM-1 edition's complete source and its kit bank, the same files as in ewlusky/pikovibe at each release (`fm1/`),
so that the FM-1 card and the VIBE FM entry can each have a repository of their own on the hub.

    sh fm1/build.sh check                              # the bench tests, no FM-1
    sh release.sh 4.1.1                                # the .fwsc in fm1/out/, as a release builds it

`release.sh` fetches fm1-base, felucca-bsp, JieLi's toolchain and Python at pinned versions, each checked by hash. A
version tag (`v4.1.1`) has the hub's shared workflow run it and sign the package (`.github/workflows/release.yml`);
`ci.yml` runs the checks and the same build on every push.

Built with [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal (MPL-2.0). Parts of the engine are
a port of [pikocore](https://github.com/schollz/pikocore) by Zack Scholl (MIT).

## Licence

MIT, see [LICENSE](LICENSE). The pikocore port's notice and the SDK's are in [NOTICE](NOTICE). fm1-base keeps its own
licence.
