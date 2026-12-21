# Homework 03: The Linux kernel on the Raspberry Pi 4

Nestor Alonso, December 2026

- Board: Raspberry Pi 4
- Host: Fedora 45 (GCC 16.2.1, OpenSSL 4.0.3)
- Kernel tree: `raspberrypi/linux`, branch `rpi-6.18.y`, commit 0ee8ea687
- Kernel release: `6.18.68-v8-nestor-alonso+`
- Toolchain: Bootlin aarch64 glibc stable-2024.05-1, prefix `aarch64-linux-`


## 1. Get the right source

```bash
cd ~/src/yocto
git clone --depth 1 --branch rpi-6.18.y https://github.com/raspberrypi/linux.git linux-rpi
```

**Mainline or vendor tree?** The Raspberry Pi 4 needs the vendor tree
(`raspberrypi/linux`). It has drivers and device tree files for the board that
are not in mainline yet.

**Branch:** the task leaves the assigned branch or tag blank, and none was given.
I used `rpi-6.18.y`, the default branch of the vendor tree. The slides also show
a 6.18 kernel.

## 2. Configure it for this board

```bash
export PATH="$HOME/src/yocto/bootlin-toolchain/aarch64--glibc--stable-2024.05-1/bin:$PATH"
export CROSS_COMPILE=aarch64-linux-
export ARCH=arm64
cd ~/src/yocto/linux-rpi
make O=build bcm2711_defconfig
```

The baseline configuration is `arch/arm64/configs/bcm2711_defconfig`. Mainline
does not have it, because mainline has one generic defconfig for all ARM64
boards. `make bcm2711_defconfig` produces `build/.config`.

`.config` is much longer than the defconfig. The defconfig lists only the
options that differ from the defaults, and `make` fills in all the others,
including their dependencies.

Fedora needed extra packages for the kernel build and `menuconfig`:

```bash
sudo dnf install ncurses-devel bc perl kmod openssl-devel
```

## 3. Make it identifiably mine

The defconfig sets `CONFIG_LOCALVERSION="-v8"`. The symbol is a string that is
replaced, so I kept `-v8` and added my name in `make O=build menuconfig`
(General setup, Local version):

```text
CONFIG_LOCALVERSION="-v8-nestor-alonso"
```

**Verifying before compiling:** `make O=build -s kernelrelease` prints what
`uname -r` will show on the board. It takes a few seconds, while the build
takes about an hour.

**Problem:** after saving in `menuconfig`, `kernelrelease` still printed
`6.18.68-v8+`. `menuconfig` updates `.config`, but `kernelrelease` reads the
generated copy `include/config/auto.conf`. `make prepare` updates that copy:

```bash
make O=build prepare
make O=build -s kernelrelease
```

Result: `6.18.68-v8-nestor-alonso+`. The `+` means that the source is not
exactly a tagged release.

## 4. Cross-compile

The two variables are `ARCH=arm64` and `CROSS_COMPILE=aarch64-linux-`. The
slides use `aarch64-linux-gnu-`, the prefix of the Ubuntu toolchain.

```bash
time make O=build -j$(nproc) Image modules dtbs 2>&1 | tee build/build.log
```

The build finished without errors on Fedora 45. It took 69 minutes on 4
threads, with 239 minutes of CPU time (the task estimates 120).

Memory use (`aarch64-linux-size build/vmlinux`): text 20916951, data
8061269, bss 525936 bytes.

The three results:

| Result | Location in `build/` |
|---|---|
| Kernel image | `arch/arm64/boot/Image` (29182464 bytes) |
| Modules | `.ko` files next to their sources, 1939 in total |
| Device trees | `arch/arm64/boot/dts/broadcom/` and `arch/arm64/boot/dts/overlays/` |

`vmlinux`, at the top of `build/`, is the linked kernel with symbols, used for
debugging. It does not boot.

**Checking the architecture without booting:**

```text
$ file build/arch/arm64/boot/Image
build/arch/arm64/boot/Image: Linux kernel ARM64 boot executable Image, little-endian, 4K pages
```

## Root filesystem with BusyBox

The kernel starts one program after booting, `/sbin/init`, so the card needs a
root filesystem that contains it. I used BusyBox 1.36.1, a single executable
that provides `init`, a shell and the common Unix commands. Each command is a
link to that executable.

```bash
cd ~/src/yocto
git clone --depth 1 --branch 1_36_1 https://github.com/mirror/busybox.git busybox
cd busybox
make defconfig
```

In `.config` I made two changes:

- `CONFIG_STATIC=y`: the C library is built into the executable, so the root
  filesystem needs no shared libraries. A dynamically linked program, like my
  `hello` from homework 01, also needs `libc.so.6` and the loader
  `ld-linux-aarch64.so.1` on the target.
- `# CONFIG_TC is not set`: the `tc` command does not compile against newer
  kernel headers (`TCA_CBQ_MAX` undeclared), and this homework does not need it.

```bash
make -j$(nproc)
file busybox
aarch64-linux-size busybox
make CONFIG_PREFIX=$HOME/src/yocto/rpi4-rootfs install
```

**Problem: BusyBox was built for x86-64.** `file busybox` showed
`ELF 64-bit LSB executable, x86-64`. The terminal was new, so `PATH`,
`CROSS_COMPILE` and `ARCH` were not set, and `make` used the PC's own `gcc`.
I set the three variables again, ran `make clean` and built again:

```text
busybox: ELF 64-bit LSB executable, ARM aarch64, version 1 (GNU/Linux), statically linked
   text    data     bss     dec     hex filename
2038552   38490   28296 2105338  201ffa busybox
```

I added the directories `dev`, `proc` and `sys`, and the start-up script
`etc/init.d/rcS`, which BusyBox `init` runs first:

```sh
#!/bin/sh
mount -t proc proc /proc
mount -t sysfs sysfs /sys
```

The kernel mounts `/dev` by itself, because `CONFIG_DEVTMPFS_MOUNT=y`.

**Modules:** the target is `modules_install`, and `INSTALL_MOD_PATH` sets the
destination. The default is `/`, the PC's own root.

```bash
cd ~/src/yocto/linux-rpi
make O=build INSTALL_MOD_PATH=$HOME/src/yocto/rpi4-rootfs modules_install
```

The modules are in `lib/modules/6.18.68-v8-nestor-alonso+/`, the same name that
`uname -r` prints, and `depmod` wrote `modules.dep`. The whole root filesystem
is 32 MB.

## 5. Deploy to the card

The card has two partitions:

| Partition | Format | Contents | Read by |
|---|---|---|---|
| 1, 256 MiB | FAT32, label `BOOT` | `start4.elf`, `fixup4.dat`, `config.txt`, `u-boot.bin`, `Image`, the DTB, `overlays/` | The Pi firmware, then U-Boot |
| 2, rest of the card | ext4, label `rootfs` | BusyBox, `etc/init.d/rcS`, `lib/modules/` | The kernel |

**Why FAT for the boot partition:** the EEPROM bootloader and the GPU firmware
only read FAT. They load `config.txt` and `u-boot.bin` from it, and U-Boot then
loads `Image` from the same partition. The root filesystem is ext4 because it
needs Linux permissions and symbolic links: every BusyBox command is a link.

```bash
sudo parted /dev/sda --script mklabel msdos mkpart primary fat32 1MiB 257MiB mkpart primary ext4 257MiB 100%
sudo mkfs.vfat -F 32 -n BOOT /dev/sda1
sudo mkfs.ext4 -L rootfs /dev/sda2
```

The boot partition gets the homework 02 files, plus `Image` and the DTB from my
kernel build:

```bash
cp ~/src/yocto/linux-rpi/build/arch/arm64/boot/Image ~/src/yocto/rpi4-boot/
cp ~/src/yocto/linux-rpi/build/arch/arm64/boot/dts/broadcom/bcm2711-rpi-4-b.dtb ~/src/yocto/rpi4-boot/
sudo mount /dev/sda1 /mnt/boot
sudo cp -r ~/src/yocto/rpi4-boot/* /mnt/boot/
sudo umount /mnt/boot
```

`cp -a` keeps the BusyBox links in the root filesystem. Without it, each link
would become a full copy of BusyBox:

```bash
sudo mount /dev/sda2 /mnt/rootfs
sudo cp -a ~/src/yocto/rpi4-rootfs/. /mnt/rootfs/
sudo chown -R root:root /mnt/rootfs
sudo umount /mnt/rootfs
```

## 6. Boot it and capture the evidence

At the U-Boot prompt:

```text
setenv bootargs console=ttyAMA0,115200 root=/dev/mmcblk0p2 rootfstype=ext4 rootwait rw
fatload mmc 0:1 ${kernel_addr_r} Image
booti ${kernel_addr_r} - ${fdt_addr}
```

- **Device tree:** `${fdt_addr}` is the DTB that the firmware loaded from the
  card, with the `disable-bt` overlay already applied. Loading the file again
  with `fatload` would give a copy without the overlay, so Bluetooth would keep
  the main UART.
- **Console:** the slides recommend the alias `serial0`. It works in the device
  tree (`stdout-path = "serial0:115200n8"`), but the kernel does not resolve
  aliases in `console=`: it would look for a driver named `serial`. The Pi
  firmware replaces `serial0` in `cmdline.txt`, but with U-Boot nobody does. So
  I set the port directly: `ttyAMA0`, the main UART, which is on the header
  pins once Bluetooth is disabled.
- **Root filesystem:** `mmcblk0p2` is partition 2 of the SD card, and `rootwait`
  waits until the card is ready.

The kernel reached the BusyBox shell. `Run /sbin/init` came at 1.35 s.

```text
~ # uname -a
Linux (none) 6.18.68-v8-nestor-alonso+ #1 SMP PREEMPT Sun Dec 20 14:35:12 CET 2026 aarch64 GNU/Linux
~ # cat /proc/version
Linux version 6.18.68-v8-nestor-alonso+ (nalonso@satellite) (aarch64-linux-gcc.br_real (Buildroot 2021.11-12449-g1bef613319) 13.3.0, GNU ld (GNU Binutils) 2.41) #1 SMP PREEMPT Sun Dec 20 14:35:12 CET 2026
~ # cat /proc/cmdline
console=ttyAMA0,115200 root=/dev/mmcblk0p2 rootfstype=ext4 rootwait rw
~ # dmesg | grep -i 'command line'
[    0.000000] Kernel command line: console=ttyAMA0,115200 root=/dev/mmcblk0p2 rootfstype=ext4 rootwait rw
```

`(none)` is the host name, which nothing sets in this minimal system.

**Modules from the same build:**

```text
~ # modinfo nsh | grep vermagic; modprobe nsh; lsmod
vermagic:       6.18.68-v8-nestor-alonso+ SMP preempt mod_unload modversions aarch64
[  107.427281] Invalid ELF header magic: != ELF
nsh 12288 0 - Live 0xffffffe6cbd7b000
```

The module loaded. The `Invalid ELF header magic` message is harmless: the
modules are compressed (`.ko.xz`), and this kernel cannot decompress them
itself (`CONFIG_MODULE_DECOMPRESS` is off). BusyBox `modprobe` first passes the
compressed file to the kernel, which rejects it, then decompresses the module
itself and loads it.

**The missing "Please press Enter" message:** it never appeared on screen. The
log shows that it was printed in the middle of kernel lines stamped
`0.000000`: when `init` started, the console was still printing the start of
the kernel log.

**Image checksum:**

```text
a3185c52d8697838bd452e3b429fed474cafb8b43b0cb672a468eec5f39e36af  Image
```

## Stretch goal: console at 9600 baud

I booted with `console=ttyAMA0,9600`, switched picocom to 9600 after
`Starting kernel`, and timed with a stopwatch from `booti` until the kernel
messages stopped.

| | 115200 | 9600 |
|---|---|---|
| `Run /sbin/init` (kernel timestamp) | 1.42 s | 1.46 s |
| Stopwatch | 3.94 s | 24.64 s |

**How much slower:** 6.3 times (I expected max 12 times). The two times fit a fixed part of about
2.1 s (the kernel's own work and my reaction time) plus about 22 KB of log,
printed in 1.9 s at 115200 and 22.6 s at 9600. The logs are 21 to 22 KB, which
agrees.

**Why the console speed is important:** the kernel timestamps show when a message
was logged, and it takes time to reach the serial port. The kernel itself was almost
as fast at 9600. The printing to the slow port took the time, and the shell
waited behind it on the same port. The USB hubs were also found about 1 s
later, probably because a CPU core was busy writing to the UART.

**On a production device that must keep its logs:** print only important
messages to the console (`quiet` or `loglevel=3`) and keep the full log in the
kernel buffer (`dmesg`) or save it to storage, and use a fast baud rate, as fast as possible.

## Files

| File | Contents |
|---|---|
| `Image` | The kernel |
| `Image.sha256` | Its checksum |
| `kernel-build.log` | Kernel build |
| `busybox-build.log` | BusyBox build |
| `boot-115200.log` | Serial log from U-Boot to the shell, with the evidence |
| `boot-9600.log`, `boot-115200-timed.log` | Stretch goal boots |

## Doubts for the live session

- `task.md` says each student gets an assigned kernel branch or tag, but the
  field is blank. Is `rpi-6.18.y` correct?
- The slides recommend `console=serial0`, but from U-Boot the kernel does not
  resolve that alias. Is `ttyAMA0` the right choice when booting through U-Boot?
