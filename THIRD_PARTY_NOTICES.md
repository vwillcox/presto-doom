# Third-party notices

The DOOM-derived firmware uses GPL v2. Keep the copyright notices, license texts and any later-version permissions that accompany each source file. The release source archive includes the project patches, build scripts and pinned dependency sources. The commit pins live in [fetch_sources.sh](tools/fetch_sources.sh).

| Component | Attribution and terms |
| --- | --- |
| DOOM engine and Chocolate Doom | id Software, Simon Howard and contributors. The engine is GPL-covered. Preserve each file’s grant, including GPL v2 or later where specified. [DOOM license](https://github.com/id-Software/DOOM/blob/master/LICENSE.TXT) |
| rp2040-doom and WHD converter | Graham Sanderson and contributors. Engine-derived code keeps its original terms. Independent RP-specific portions use BSD-3-Clause. [Upstream license breakdown](https://github.com/kilograham/rp2040-doom/tree/29a453c980918a03e40fc8b69b024e7a3bdb5dc2#rp2040-doom-licenses) |
| emu8950 OPL emulation | Mitsutaka Okazaki and Graham Sanderson, MIT. [Source notice](https://github.com/kilograham/rp2040-doom/blob/29a453c980918a03e40fc8b69b024e7a3bdb5dc2/opl/emu8950.c) |
| ADPCM-XQ | David Bryant, BSD-3-Clause. [Full notice](licenses/adpcm-xq.txt) |
| Presto display driver and Pimoroni Pico libraries | Pimoroni Ltd. Retain the upstream MIT notices and component-specific notices. [Presto](licenses/presto-MIT.txt) · [Pimoroni Pico](licenses/pimoroni-pico.txt) |
| FatFs (SD card builds) | ChaN, FatFs R0.14b as bundled with Pimoroni Pico, BSD-style terms. Linked only into `PRESTO_SD=1` firmware. [Full notice](licenses/fatfs.txt) |
| Pico SDK, pico-extras and picotool | Raspberry Pi and contributors. BSD-3-Clause at the project level, with additional terms on individual components. Picotool is a host build tool. [SDK notice](licenses/pico-sdk.txt) · [pico-extras](https://github.com/raspberrypi/pico-extras/blob/f05d4f7371802440cadd36744789a26944d950ac/LICENSE.TXT) · [picotool](https://github.com/raspberrypi/picotool/blob/de8ae5ac334e1126993f72a5c67949712fd1e1a4/LICENSE.TXT) |
| DOOM shareware data | id Software. Separate shareware agreement and redistribution correspondence. [Full record](LICENSE-DOOM1.txt) |
| Games loaded from an SD card | Supplied by each player from their own copy. SD card firmware contains no game data, and `.whd` files converted from retail WADs must not be redistributed. |

The shareware build uses the DBIGFONT artwork from a separately supplied font WAD for Cheats and Mute/Unmute. Document permission for redistribution of that artwork before supplying its HTTPS download URL through the release secret `PRESTO_MENU_FONT_URL`.

To publish the shareware firmware, record the basis for redistribution of the embedded WHX, then set the GitHub repository variable `DOOM1_WHX_DISTRIBUTION_CLEARED` to `true`. Run **Release shareware** on the intended version tag (starting with `v`). The workflow attaches the verified Episode 1 UF2 and matching source archive.
