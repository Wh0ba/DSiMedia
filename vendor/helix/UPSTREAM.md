# Helix decoder sources
Vendored from https://github.com/pschatzmann/arduino-libhelix at commit
`1c98fa0739f846d08918a292d959003196ff400e` (src/libhelix-mp3 and src/libhelix-aac).
Helix DNA decoder copyrights and license headers retained; distributed under
the RealNetworks Public Source License 1.0 (RPSL.txt). Source is supplied
with the DSiMedia release. RCSL.txt is supplied for reference. No audio content
from upstream is included.

Local changes: enable portable C multiply/shift implementation when building
for ARMv5TE, disable optional SBR using DM_HELIX_LC_ONLY, provide plain-C heap
bridge in utils/helix_memory.c, rename conflicting AAC C source basenames, and
retain optional uncompiled SBR units in aac/sbr-unused. MP3 layer 3 and AAC-LC
only; no HE-AAC playback claim.

Local modifications were made 2026-12-28. Per-file change notices appear in
ConfigHelix.h, aac/assembly.h, mp3/assembly.h, and renamed AAC C sources
(aac_bitstream.c, aac_buffers.c, aac_dequant.c, aac_huffman.c, aac_hufftabs.c,
aac_imdct.c, aac_stproc.c and aac_trigtabs.c). The optional SBR C sources were
moved without altering their contents. The plain-C allocator bridge
utils/helix_memory.c is new DSiMedia glue, not an upstream source modification.
