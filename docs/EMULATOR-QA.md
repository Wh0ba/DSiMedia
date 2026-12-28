# DSiMedia emulator QA (DS compatibility test only)

The emulator was the official melonDS DS 1.4.0 x86_64 libretro core (SHA-256 3a2533677b458e1f2199748a001465a95c7a2e5f8b725ba054e1db93ebe39b77) from
<https://buildbot.libretro.com/nightly/linux/x86_64/latest/melondsds_libretro.so.zip>,
using its built-in FreeBIOS and generated firmware, software graphics, no JIT,
disabled network, and a disposable DLDI virtual SD card. No Nintendo BIOS,
NAND, commercial ROM, copyrighted song, or real user photo was used.
The core is not bundled. See its
[documentation](https://docs.libretro.com/library/melonds_ds/).

A separate DSiMedia-Test.nds, compiled with -DDSI_MEDIA_TEST_DS_MODE, bypasses
only the production DSi-mode gate and NAND camera mount. It tests actual ARM9/ARM7
code in DS compatibility mode (nominal 67 MHz ARM9), not actual DSi mode (133 MHz);
do not replace the release with the test ROM. The emulator core need not enforce
precise DSi or DS CPU/audio/filesystem timing, so the following does not claim
a hardware performance result. Real NAND reads, real SD throughput, ARM7 power
button behavior, physical console touch calibration and deployment remain unverified.

## Tested ROMs

* Production: SHA-256
  51817d424f80437cc10d63b50830ae1b8328d7e48b3a932ab4aacb82e3363c86.
  Independent structural checks confirmed ARM9 and ARM7 ROM ranges, entry/load
  addresses, non-overlap, header and banner CRC16, TWL-enhanced unit code 2,
  English banner “DSiMedia / Photos & Music / Abdulwahab Fanar”.
  Actual direct boot in DS compatibility mode displayed the intended
  “DSi mode and SD card required” guard, 180 rendered frames.
* DS-only diagnostic: SHA-256
  576fec830f33367d752eb30937a9d78c82d763fed123a9a6734e2322d062b134.
  Both functional test suites passed: 1,207 and 1,049 rendered frames respectively.

## Test coverage and results

| Scenario | Actual observable result |
|---|---|
| Touch navigation into Music/Album | Directory and four sorted audio entries rendered |
| Save current SD folder | Actual FAT config persisted fat:/Music/Album |
| Play all with a synthetic MP3 440 Hz | Captured emulator PCM, FFT near 440 Hz |
| Natural end -> corrupt MP3 -> AAC 880 Hz | Skipped corrupt file, queue position 3 of 4, expected tone |
| Pause/resume | Paused PCM RMS near zero, resumed expected tone |
| Next to AAC-LC M4A 660 Hz | Expected PCM tone, track progress shown |
| Stop | PCM RMS near zero |
| JPEG and PNG gallery | Actual decoded previews and thumbnails; expected red/blue colors verified at screen pixels |
| Camera NAND in DS mode | Graceful unavailable path; no real NAND tested |
| Repeat all, corrupt-only folder | Bounded skip, “No more readable tracks”, stopped PCM silent |
| Select saved folder | Expected MP3 tone |
| Fresh emulator process, same SD image | Saved Album restored, playable |
| Repeat one | MP3 repeats past EOF |
| Manual Next despite repeat one | Skips corrupt MP3, advances to AAC |
| Toggle shuffle while AAC plays | Current track retained |
| Queue selection, Previous | Selected M4A; Previous AAC |
| Repeat all wrap | End of last track wraps to first MP3 |
| Stop and exit | Stop silent; START input handled through emulated key path |
| Original media bytes | Synthetic media/invalid-file SHA-256 hashes unchanged across second run |

See docs/evidence/emulator-assertions.txt for measured frequencies, pixel values,
audio RMS and frame counters. FFT frequency tolerance was 5% or 10 Hz, whichever
is larger. Pixel assertions allow RGB555 quantization and JPEG lossy compression.
Captured output comprises synthetic single-frequency tones only.

The emulator emitted warnings including “DLDI driver ain't gonna fit” and
“incomplete SD write command?? len=0”, but nevertheless the test ROM successfully
listed/read the synchronized image and wrote the verified config. These are
recorded as emulator warnings, not proof of physical SD write reliability.

## Reproduce

Use Python 3, Pillow, NumPy and ffmpeg with MP3 and AAC encoders installed, and a
legitimate melonDS DS libretro core binary. Use clean disposable work directories.

    make NAME=DSiMedia-Test EXTRA_DEFINES=-DDSI_MEDIA_TEST_DS_MODE
    python tests/verify_nds.py DSiMedia.nds --require-dsi
    python tests/retro_smoke.py DSiMedia-Test.nds --core /path/melondsds_libretro.so \
        --work /tmp/dsimedia-emutest --fixtures --actions tests/retro_actions.json
    python tests/retro_smoke.py DSiMedia-Test.nds --core /path/melondsds_libretro.so \
        --work /tmp/dsimedia-emutest --actions tests/retro_persist_actions.json

The same work directory is intentionally retained for persistence. The first
test generates its own simple colored test images and pure-tone audio tracks.

Only copy the production DSiMedia.nds to the DSi.
