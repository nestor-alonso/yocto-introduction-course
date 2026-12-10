# Homework 01-toolchain
# Notes

## Toolchain
Bootlin `aarch64--glibc--stable-2024.05-1` (GCC 13.3.0, glibc), prefix `aarch64-linux-`.
Host: Fedora, x86_64.

## Build
    export CROSS_COMPILE=aarch64-linux-
    make

`commands.txt` lists the full sequence, including verification.
`build.log` holds the clean build, and `verify.log` holds the `file` and `readelf` output.

## Runtime library lookup
`hello` is linked with `-Wl,-rpath,'$ORIGIN'`, so the dynamic loader looks for
`libmessage.so` in the directory that contains `hello`. The path is relative to
the executable, so both files work together from any directory on the target.

The library carries the SONAME `libmessage.so`, which the linker copies into
`hello` as its `NEEDED` entry.

## Questions
**Why -fPIC for shared-library objects?**
A shared library loads at a different address in each process. `-fPIC` generates
code that works at any address, so the loader maps the code unchanged and all
processes share one copy of it in memory.

**Why does compiling on the PC not mean the program runs on the PC?**
The cross-compiler produces AArch64 machine code, which only an AArch64 CPU
executes. The program also needs the AArch64 loader and C library, which live on
the target.

**Linkage (from verify.log)**
- `hello` has `NEEDED libmessage.so`.
- `print_message` is undefined (`UND`) in `hello` and defined in `libmessage.so`.
- `puts` is undefined in `libmessage.so` and comes from `libc.so.6`, its `NEEDED` entry.
- `hello` has `RPATH $ORIGIN`, so the loader finds the library next to the executable.

## Problems solved
Running `./hello` on the Fedora host printed
`qemu-aarch64-static: Could not open '/lib/ld-linux-aarch64.so.1'`, where Ubuntu
reports `Exec format error`. Fedora registers QEMU user emulation for AArch64
binaries, so the kernel starts the binary under QEMU, which then looks for the
AArch64 loader on the host. The binary itself is correct and shows the AArch64
architecture.

## References
- makefiletutorial.com
