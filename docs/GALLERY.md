# DSiMedia gallery backend

Adapted from DSiLink 0.5.1, under the project's MIT license.
The backend reuses the original bounded TJpgDec + LodePNG code while replacing
network-catalog dependencies with a standalone folder browser.

- Internal DSi SD (sd:/) and DLDI card (fat:/) image folders can be browsed.
- The DSi Camera source starts at nand2:/photo/DCIM, with subdirectories
  visible. No navigation into the main NAND filesystem or outside that root
  is permitted. The code calls nandInit(true) and nand_WriteProtect(true).
  No writes, raw NAND sector operations, title installation, or thumbnail
  cache files are used. Missing/inaccessible camera storage simply disables
  the NAND source.
- Baseline JPEG (.jpg/.jpeg) and PNG are decoded directly into packed opaque
  RGB555 frames sized to the UI's preview/thumbnail rectangle. Aspect-fit
  letterboxing is black. Unsupported image extensions are omitted.
- Progressive JPEG and corrupt images fail safely, leaving a black frame
  for the UI to replace with an error. EXIF orientation metadata is not
  applied; animated image formats and videos are not implemented.
- File size cap 64 MiB. JPEG dimension cap 8192 per side and 24 megapixels
  total, scaled IDCT and a 64 KiB workspace (no full-size JPEG framebuffer).
  PNG is limited to 2 MiB compressed, 1 megapixel, 6 MiB cumulative decoder
  allocations, and alpha compositing against black.
- Directory scans have a finite visit limit (4096 entries) and caller
  result capacity; selected paths and names are bounded and traversal
  segments rejected. Directory handles and decoder file descriptors close
  synchronously. JPEG reads and MCU callbacks poll for requested shutdown;
  PNG decoding has bounded resources but its inflate call isn't interruptible.

## Tests

python3 tests/test_gallery.py builds the host backend and vendor decoders,
using the inherited DSiLink synthetic image fixtures. It exercises actual
JPEG color quadrants, large/odd dimensions, portrait letterboxing, PNG
alpha and preview bounds, malformed/unsupported images, case-insensitive
extensions, folder lists, truncation, RO camera path confinement, cancellation,
and compares all media files byte-for-byte before and after the test run.
Also passed AddressSanitizer + UndefinedBehaviorSanitizer with leak detection
disabled (sandbox limitation). The simulated camera's filesystem is not real
DSi NAND and does not establish hardware compatibility or speed.

## Third-party code

- TJpgDec R0.03 (ChaN, 2021), inherited from DSiLink's BlocksDS photo-slide-show
  variant, with RGB555 extension and input bounds checks. License in
  docs/licenses/TJpgDec.txt and source.
- LodePNG 20230410 (Lode Vandevenne, Zlib), inherited from DSiLink's decoder-only
  version; original license retained in both vendor source and header.
- No commercial images, firmware, stock console art, or test music
  is included here.
