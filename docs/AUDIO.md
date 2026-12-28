# Audio-player implementation and limitations

Audio backend uses the Helix fixed-point Layer III and AAC-LC decoders, linked
on ARM9, feeding a stereo PCM ring into Maxmod on ARM7. Decoder origin/commit
and license information are in `vendor/helix/UPSTREAM.md`; the decoder sources
are included with the source distribution under their original license.

Supported files:

- MP3 Layer III (MPEG1/2/2.5), mono/stereo; standard fixed or variable bitrate.
  ID3v2 tags skipped. Free-format Layer III is not supported.
- AAC-LC ADTS (`.aac`), mono/stereo, one compressed AAC block per ADTS frame.
- Normal, non-fragmented MP4/M4A/3GP files with a single compatible mono/stereo
  AAC-LC audio track. Reads sample and chunk tables lazily, with a 128-entry sample
  size cache; does not allocate memory proportional to track length. DRM,
  fragmented MP4, ALAC, AAC HE/SBR/PS, >2 channels, explicit ASC frequencies,
  and unusual MP4 sample descriptions are unsupported. An MP4 video track is
  ignored: no video decoding.
- Sample rates up to 48kHz; a mid-file sample-rate/channel change is rejected.
- HE-AAC ADTS bitstreams may offer only backwards-compatible low-frequency AAC-LC;
  full SBR and parametric stereo are disabled, not claimed supported.

Only local media is opened, in read-only mode. Audio reads happen on the foreground
ARM9 thread, not in IRQs. The 16,384-byte compressed input, 2,304 PCM-sample decode
buffer and 16,384 stereo-frame (64 KiB) ring are fixed-size; decoder state is
allocated per active track, then released on stop/EOF/open failure. The Maxmod
wave buffer is 4096 frames. During a foreground stall, audio may underflow
(silence); use regular `dm_audio_tick()` and pause around expensive blocking
gallery operations. Pause closes the stream and retains a Maxmod buffer of
PCM so normal resume starts from the played position (approximate only if prior
underflow inserted silence). EOF waits until final submitted audio has drained.

Duration displayed is approximate: MP3 Xing/Info/VBRI frame count, otherwise
byte count divided by first-frame bitrate then averaged over at most 16
initial successful frames; ADTS uses initial frame-size average; M4A uses
sample count × 1024. Encoder priming, edit lists, variable bitrate changes and
trailing tags can cause differences. No full-file scan or seeking. A corrupt
file or unsupported codec emits an error and can be skipped by the playlist.
Header resynchronization is bounded (64 KiB), and up to 12 consecutive decode
failures are tolerated before terminating the track.

Host validation (`sh tests/test_audio.sh`): uses ffmpeg-generated single-frequency
997 Hz diagnostic tones (not songs) in stereo/mono MP3, stereo/mono ADTS,
AAC-LC M4A; real decoder and application callback produce bounded nonzero PCM;
pause/resume, duration, EOF, malformed-file rejection, volume and balanced
stream open/close verified using a Maxmod API mock. Actual ARM build with the
BlocksDS toolchain confirmed all decoder modules compile. Hardware speaker,
real-time sustained decode, SD latency, power-button/lid and emulator behavior
still require Nintendo DSi testing; do not claim gapless playback or measured
performance.

Additional test: `DM_AUDIO_CORRUPTION_TEST=1 sh tests/test_audio.sh` runs 72
truncated or deterministically mutated synthetic MP3, AAC and M4A inputs through
the same playback entry point under AddressSanitizer, checking bounded
termination and balanced stream lifetime. This is a regression check, not
exhaustive fuzzing or a media-parser security assurance.
