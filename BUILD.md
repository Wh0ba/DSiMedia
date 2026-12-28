# Building DSiMedia

The release targets Nintendo DSi/DSi XL **DSi mode** (TWL). Launch the
`DSiMedia.nds` file from SD through TWiLight Menu++ with DSi mode enabled.
The project does not build an installable DSiWare title, and must not be installed
to real NAND. The ROM uses the standard dual-mode homebrew header and the
production ARM9 entrypoint rejects DS mode, which lacks the required RAM and
native NAND/SD access.

## Exact SDK used

- BlocksDS SDK **2.1.0**, official `blocksds-toolchain-2.1.0-1-x86_64.pkg.tar.xz`.
- Wonderful GCC ARM None EABI **16.2.0**, binutils **2.47** and Picolibc
  **1.8.13.r26368.d3a1cbb95**, official package builds.
- `ndstool` 2.1.0, official BlocksDS packaging tool.
- GNU Make and Python 3.12 on Linux x86-64 for the release cross-build.

The exact package filenames, download URLs, and SHA-256 hashes (from the
official package indexes) are in `toolchain/LOCK.txt`.
Source: [BlocksDS official Linux setup](https://blocksds.skylyrac.net/docs/setup/linux/),
[BlocksDS package index](https://blocksds.skylyrac.net/packages/rolling/linux/x86_64/),
[Wonderful package index](https://wonderful.asie.pl/packages/rolling/linux/x86_64/).

The release SDK was installed into the repository, not into the system.
The compiler and SDK archives are deliberately not included in the source ZIP.

## 1. SDK already installed

Follow the official BlocksDS installation instructions for your OS. Then, in
the project's root directory, from the Wonderful Toolchain shell:

```sh
# The defaults match standard Wonderful installation. Override if needed.
export WONDERFUL_TOOLCHAIN=/opt/wonderful
export BLOCKSDS="$WONDERFUL_TOOLCHAIN/thirdparty/blocksds/core"
export BLOCKSDSEXT="$WONDERFUL_TOOLCHAIN/thirdparty/blocksds/external"
make -j4
```

This produces `DSiMedia.nds`, and `build/DSiMedia.elf` plus its linker map.
The ARM7 executable is built separately in `arm7/build/arm7.elf`; it starts
normal SDK sound, clock, input, FIFO and DSi services, plus Maxmod, and defers
the physical power event to ARM9 until the app closes the decoder and files.

## 2. Local pinned SDK (Linux x86-64, no sudo)

The bootstrap uses Python 3.12+, network access for official package archives,
and patchelf. From the project root, if patchelf is not already installed:

```sh
python3 -m pip install --target toolchain/patch-bin patchelf==0.19.3
```

Then:

```sh
python3 toolchain/bootstrap.py
make -j4
```

Native host executables in the extracted SDK are relocated to the local musl
loader and library directory, without modifying any system files. Bootstrap
checks the exact expected package SHA-256 before extraction. If an official
rolling repository has dropped an archive, use the installed-SDK instructions
instead, or place the exact pinned archive in the toolchain directory.
If the extracted SDK is moved to another directory, repair its loader paths
with `python3 toolchain/bootstrap.py --relocate-only`.

The SDK build is independent of Python/Pillow, because the original launcher
icon is checked into `assets/icon.gif`. The source icon can optionally be
regenerated with Pillow via `python3 assets/make_icon.py`.

## 3. Build verification

```sh
make clean
make -j4
python3 tests/verify_nds.py DSiMedia.nds --require-dsi
python3 tests/verify_dsi_sections.py DSiMedia.nds
```

The NDS header should be DSi-capable (unit code 2) with both ARM7/ARM9
executables and both nonempty TWL executable segments. The icon/banner must
contain **DSiMedia / Photos & Music / Abdulwahab Fanar**. `ndstool -i` also
prints the valid header and logo CRCs.

The SDK smoke test compiled and linked a tiny ARM9 app using Maxmod and FatFs
together with the DSiMedia ARM7 service. This validates the cross-compiler and
ROM packaging path, but a successful build alone does not prove timely
decoding or sound output on physical DSi hardware.

For host tests, see the scripts under `tests/`.

### Emulator-specific test build

The host-emulator validation can use a DS HLE environment with a DLDI virtual
SD and no internal camera NAND fixture. To build only the test variant, use:

```sh
make NAME=DSiMedia-Test EXTRA_DEFINES=-DDSI_MEDIA_TEST_DS_MODE -j4
```

The test-only guard skips the production DSi gate/NAND mount. It writes the
ARM9 objects into **build/DSiMedia-Test/** rather than the production directory.
The makefile rejects the test define for any other ROM name. Do not distribute
this test variant as the production DSiMedia ROM.

## Source tree and notices

- `src/`: application, folder playlists, UI, AAC/MP3 audio and gallery code.
- `arm7/`: custom minimal Maxmod + deferred-power ARM7 service.
- `vendor/`: Helix fixed-point decoders and JPEG/PNG decoding sources with their
  original license notices; Helix compiles as ARM instructions for the ARM946E-S
  and excludes the optional AAC SBR implementation.
- `licenses/blocksds/`: relevant linked SDK notices.
- `toolchain/LOCK.txt`: pinned SDK package record; SDK itself not distributed.
- `assets/`: original launcher icon and regeneration script.

Audio decoding includes AAC-LC only, not HE-AAC/SBR. Real-time decoder speed and
actual shutdown behavior on physical DSi must still be verified independently.
