# DSiMedia 0.1.0 verification

## Production build

- BlocksDS 2.1.0 + pinned Wonderful Toolchain, clean ARM9 and ARM7 builds: **PASS**.
- DSi-enhanced homebrew header, standard and TWL ARM code sections, banner and CRC checks: **PASS**.
- Production build does not contain the DS-compatibility test define.
- Production ROM: 399,360 bytes. SHA-256: `51817d424f80437cc10d63b50830ae1b8328d7e48b3a932ab4aacb82e3363c86`.
- Exact SDK dependencies and build commands: BUILD.md and toolchain/LOCK.txt.
- A second fresh SDK bootstrap and independent ARM9 rebuild (same ARM7) produced a byte-identical pre-final ROM; the final independent ARM9 rebuild (same ARM7) was byte-identical too: **PASS**.

## Host regression tests

- Folder playlist: supported suffix filtering, natural sorting, 512-track/32-folder
  bounds, saved folder deduplication, previous/next, repeat/shuffle, cancellation,
  failure leaves existing queue intact, backup recovery: **PASS**.
- Real fixed-point decoder (Maxmod API mock): synthetic MP3 mono/stereo, AAC-LC
  ADTS mono/stereo and M4A stereo produce nonzero PCM, duration estimates, volume,
  pause/resume, EOF and malformed MP3 rejection; stream opens/closes balanced: **PASS**. Additional 72 mutated/truncated MP3, AAC and M4A inputs terminated within bounds under AddressSanitizer: **PASS**.
- Gallery: real baseline JPEG and PNG decode, including RGB555 preview/thumbnail,
  bounds, corrupt input rejection, read-only simulated NAND camera paths and
  cancellation: **PASS**.
- UI host integration: touch-driven browsing, save/restore, play/pause/volume,
  EOF/repeat, bounded corrupt-track skipping, queue selection, SD and simulated
  NAND images, thumbnail preview and removal of playlist shortcut without
  changing source media: **PASS**.

## Actual ARM7/ARM9 emulator regressions

- Final separate DS compatibility test ROM SHA-256:
  `576fec830f33367d752eb30937a9d78c82d763fed123a9a6734e2322d062b134`.
- Two passes (1,207 + 1,049 frames) executed actual touchscreen UI, FAT-backed
  SD folder selection and saved-folder cold restart, MP3/AAC/M4A playback with
  measured PCM tones, natural EOF, skip corrupt tracks, pause/resume/stop,
  repeat-one/repeat-all, shuffle without interrupting the current track,
  queue and previous/next controls, JPEG/PNG pixel-verified previews with thumbnails: **PASS**.
- Corrupt-only repeat-all folder stopped and became silent; saved list restored
  after cold boot; original synthetic media hashes unchanged: **PASS**.
- Production ROM boot in DS-only emulator displayed intended DSi-mode guard: **PASS**.
- Details, commands and screenshots: docs/EMULATOR-QA.md and docs/evidence.

## Emulator and hardware boundaries

A separate DS compatibility test build (not released as the production ROM) is
used for HLE/direct-boot emulator testing without Nintendo firmware. It can
exercise the actual ARM9/ARM7 audio and UI code with a DLDI-backed virtual SD
card, but does not execute DSi native SD/NAND or 133 MHz TWL-specific setup.
No physical Nintendo DSi, NAND, speaker, or power-button test has been carried out.

The release is an experimental SD-launched homebrew application, not a NAND
installable title. The highest sustainable audio bitrates and DSi shutdown/timing
must be verified on physical hardware.
