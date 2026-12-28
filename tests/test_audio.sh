#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)";trap 'rm -rf "$tmp"' EXIT HUP INT TERM
# Synthetic single-frequency diagnostic tones, not music.
ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=1.08' -ac 2 -b:a 128k "$tmp/stereo.mp3"
ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=997:sample_rate=32000:duration=1.08' -ac 1 -b:a 64k "$tmp/mono.mp3"
ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=1.08' -ac 2 -c:a aac -profile:a aac_low -b:a 96k -f adts "$tmp/stereo.aac"
ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=997:sample_rate=22050:duration=1.08' -ac 1 -c:a aac -profile:a aac_low -b:a 48k -f adts "$tmp/mono.aac"
ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=1.08' -ac 2 -c:a aac -profile:a aac_low -b:a 96k "$tmp/stereo.m4a"
printf 'not music' > "$tmp/corrupt.mp3"
${CC:-cc} -std=gnu11 -O2 -fwrapv -fno-strict-aliasing -DUSE_DEFAULT_STDLIB -DDM_HELIX_LC_ONLY -Ivendor/helix -Isrc -Itests/audio_mock \
    src/audio.c src/m4a_demux.c vendor/helix/mp3/*.c vendor/helix/aac/*.c vendor/helix/utils/*.c tests/audio_mock/test_audio.c -o "$tmp/test"
"$tmp/test" "$tmp/stereo.mp3" "$tmp/mono.mp3" "$tmp/stereo.aac" "$tmp/mono.aac" "$tmp/stereo.m4a" "$tmp/corrupt.mp3"

# Optional additional corruption checks under AddressSanitizer (compiler must support it).
if [ "${DM_AUDIO_CORRUPTION_TEST:-0}" = 1 ]; then
    python3 - "$tmp" <<'PY_BAD'
from pathlib import Path
import random, sys
p=Path(sys.argv[1]);r=random.Random(40)
for ext in ('mp3','aac','m4a'):
    d=(p/f'stereo.{ext}').read_bytes()
    for i in range(24):
        x=bytearray(d)
        if i<4: x=x[:len(x)//(i+2)]
        else:
            for _ in range(10):
                j=r.randrange(len(x));x[j]=r.randrange(256)
        (p/f'bad-{i}.{ext}').write_bytes(x)
PY_BAD
    ${CC:-cc} -std=gnu11 -O1 -g -fwrapv -fno-strict-aliasing -fsanitize=address \
        -DDM_CORRUPTION_TEST -DUSE_DEFAULT_STDLIB -DDM_HELIX_LC_ONLY -Ivendor/helix -Isrc -Itests/audio_mock \
        src/audio.c src/m4a_demux.c vendor/helix/mp3/*.c vendor/helix/aac/*.c vendor/helix/utils/*.c tests/audio_mock/test_audio.c -o "$tmp/corrupt"
    ASAN_OPTIONS=detect_leaks=0 "$tmp/corrupt" "$tmp"/bad-*
fi
