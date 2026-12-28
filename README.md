# DSiMedia 0.1.0

Photos and music on the Nintendo DSi, by Abdulwahab Fanar (https://github.com/Wh0ba).
This is a standalone homebrew app built from the image-reading components of DSiLink
0.5.1, with an independent audio player and folder-based playlists. It is not a
replacement for the original DSi Camera or DSi Sound and does not install to NAND.

## Install and try

1. Copy the provided `DSiMedia-0.1.0.nds` to the SD card (for example `/apps/DSiMedia.nds`).
2. Put your own music and photos into folders on the SD card, e.g.
   `/Music/Album 1/` and `/Photos/`.
3. Launch the NDS from TWiLight Menu++ in DSi mode. A physical DSi is recommended;
   camera NAND support requires DSi mode and an accessible photo partition.
4. In the Folders tab, tap Music and navigate to a folder. Tap **Save folder** to
   keep it in the **Saved** tab. Tap **Play all**, or tap an individual track to
   start there and continue through the folder. Saved folders are rescanned on playback.
5. In Saved, tap a folder to play it. Remove deletes only the saved shortcut.
   Queue shows the active ordered tracks; tap any track to start there. Use
   Prev / Play-Pause / Next / Stop, Repeat, Shuffle, and volume.
6. Photos opens the gallery (music is stopped to make room for image decoding).
   Tap Camera NAND or SD photos to change source, open directories, and tap a photo
   for its preview above. Use Up or B to return to the parent.

No media file is modified. Saved folder names are stored in a DSiMedia-owned
configuration file on SD only. Camera photos are read-only. Never install this
experimental NDS to actual SysNAND. Back up the SD card first.

## Physical controls

- D-pad up/down select a row; left/right page; A opens or plays the selection.
- SELECT switches tabs; B goes up a folder; START exits cleanly.
- X toggles play/pause or changes photo source.
- Y saves the current music folder, removes a saved shortcut, toggles shuffle in
  Queue, or opens the selected photo.
- L/R move to previous/next track or page in the gallery.

## Supported codecs and images

- MP3 Layer III (mono/stereo, DSi-friendly sample rates).
- AAC-LC in ADTS `.aac` and supported non-fragmented MP4/M4A/3GP containers
  with a mono/stereo AAC-LC audio track. HE-AAC, DRM, fragmented MP4, other
  codecs and video playback are not supported.
- Baseline JPEG (`.jpg` / `.jpeg`) and PNG with bounded decode sizes.
  Progressive JPEG and EXIF rotation are not currently supported.
- Actual playback timing, maximum practical bitrate, and camera NAND access
  require physical DSi testing; use 44.1 kHz MP3 at 128 kbps to start.

## Playlist behavior

- Saved playlists refer to folders, not copied tracks. Files added later appear
  when the folder is rescanned. The default order is natural filename order
  (track2 before track10); only directly contained supported audio files are queued.
- Up to 32 saved folders; 512 tracks per folder. The app may truncate very large
  directory listings; split large collections into smaller folders.
- Repeat off stops at the end; repeat all wraps; repeat one repeats on natural EOF
  while manually skipping advances. Shuffle changes queue order without interrupting
  the currently selected track. Existing files are never deleted or renamed.
- Malformed/unsupported files should give an error or be skipped rather than hang.

See BUILD.md and the release test results for decoder and hardware coverage.
Third-party notices and license texts are shipped with source. DSiLink code is
used under its MIT license (LICENSE-DSiLink).

Helix DNA Client technology included. Copyright (c) RealNetworks, Inc., 1995-2002. All rights reserved.
See THIRD_PARTY.md and the accompanying full source package before redistributing.
