The Nintendo DS(i) ROM links the BlocksDS 2.1.0 SDK's libnds, FatFs,
Maxmod, ARM7/ARM9 startup code, and Wonderful Toolchain's ARM GNU runtime
libraries (including Picolibc and libgcc). SDK licenses shipped with the
official binary package are reproduced here. Full upstream sources and
licenses are maintained at the following projects:

- BlocksDS SDK: https://codeberg.org/blocksds/sdk (2.1.0)
- libnds / FatFs: https://codeberg.org/blocksds/libnds
- Maxmod: https://codeberg.org/blocksds/maxmod
- Picolibc: https://github.com/picolibc/picolibc (version in toolchain/LOCK.txt)
- GNU Compiler Collection, runtime library exception: https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html
- Wonderful package build metadata: https://github.com/WonderfulToolchain/wonderful-packages

Only the application and vendored decoder sources are distributed; the
compiler/SDK itself is not bundled. See toolchain/LOCK.txt for the exact
official package archive URLs and digests used to build the ROM.
