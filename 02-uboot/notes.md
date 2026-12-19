# Homework 02: U-Boot on the Raspberry Pi 4

Nestor Alonso Torres, December 2026

- Board: Raspberry Pi 4
- Host: Fedora 45 (GCC 16.2.1, OpenSSL 4.0.3)
- U-Boot: v2024.10, commit f919c3a
- Toolchain: Bootlin aarch64 glibc stable-2024.05-1, prefix `aarch64-linux-`


## Part 1: Build the binaries

### 1.1 Clone the source

```bash
cd ~/src/yocto
git clone --depth 1 --branch v2024.10 https://git.u-boot-project.org/u-boot/u-boot.git u-boot-202410
```

The U-Boot project is moving from `source.denx.de` to `git.u-boot-project.org`,
so I used the new address.

**Full clone or shallow clone?** A shallow clone avoids downloading the entire
git history, and it is enough to build one release. Without the history,
`git log`, `git blame` and `git bisect` cannot help to find why or when a line
changed. A full clone matters when developing or debugging U-Boot.

### 1.2 Identify the board

- Architecture: 64-bit (ARM64)
- Candidates: `rpi_4_defconfig` and `rpi_arm64_defconfig`
- Chosen: `rpi_arm64_defconfig`

My first choice was `rpi_4_defconfig`, because it is specific to my hardware.
I changed it for these reasons:

- It uses the device tree provided by the firmware, so the same binary can boot
  several 64-bit boards. In v2024.10, `rpi_4_defconfig` also uses the device
  tree from the firmware, but it only supports the Pi 4.
- It is position independent, so it runs from any load address.
  `rpi_4_defconfig` is fixed at `0x80000`.

### 1.3 Toolchain

A 64-bit board needs the ARM64 cross-compiler. I reused the Bootlin toolchain
from homework 01. The document `doc/build/gcc.rst` has no Fedora instructions.

U-Boot also builds tools that run on the PC. These need the PC's own `gcc`,
`make`, `bison` and `flex`, which were already installed.

### 1.4 Configure

```bash
cd ~/src/yocto/u-boot-202410
make O=build rpi_arm64_defconfig
```

`O=build` writes all generated files to `build/` and keeps the source clean.
Every later `make` command needs `O=build` too.

**Problem: OpenSSL 4 on Fedora 45.** U-Boot v2024.10 uses the OpenSSL engine
functions (`openssl/engine.h`) in its PC tools. OpenSSL 4 removed them. I
disabled the three options for PC tools that this homework does not use: image
signing, Marvell boot images and EFI update files.

```bash
./scripts/config --file build/.config -d TOOLS_KWBIMAGE -d TOOLS_LIBCRYPTO -d TOOLS_MKEFICAPSULE
make O=build olddefconfig
```

### 1.5 Cross-compiler variables

```bash
export PATH="$HOME/src/yocto/bootlin-toolchain/aarch64--glibc--stable-2024.05-1/bin:$PATH"
export CROSS_COMPILE=aarch64-linux-
export ARCH=arm64
```

These variables are lost when the terminal is closed.

### 1.6 Build and collect the outputs

```bash
cd ~/src/yocto/u-boot-202410
make O=build -j$(nproc)
aarch64-linux-size build/u-boot
mkdir -p ~/src/yocto/rpi4-boot
cp build/u-boot.bin build/arch/arm/dts/bcm2711-rpi-4-b.dtb ~/src/yocto/rpi4-boot/
```

The build finished without errors. `u-boot.bin` is 633192 bytes
(text 600895, data 32104, bss 41752).

**DTB filename pattern:** `<chip>-rpi-<generation>-<model>.dtb`. For the Pi 4
Model B, the chip is `bcm2711`, the generation is `4` and the model is `b`.
For a Raspberry Pi 2 Model B the file is `bcm2836-rpi-2-b.dtb`.

## Part 2: Prepare the binaries and flash the SD card

### 2.1 Fetch the firmware

```bash
cd ~/src/yocto
git clone --depth 1 --single-branch --branch master https://github.com/raspberrypi/firmware.git
```

Firmware version used: commit 65b6a5a.

On a Raspberry Pi the GPU starts first. Its firmware initialises the RAM, reads
`config.txt` and loads U-Boot. U-Boot cannot replace these files, so they come
from a separate repository.

### 2.2 Copy the firmware files

```bash
mkdir -p ~/src/yocto/rpi4-boot/overlays
cd ~/src/yocto/firmware/boot
cp start4.elf fixup4.dat ~/src/yocto/rpi4-boot/
cp overlays/disable-bt.dtbo ~/src/yocto/rpi4-boot/overlays/
```

- The Pi 4 needs `start4.elf` and `fixup4.dat`. The Pi 1, 2 and 3 use
  `start.elf` and `fixup.dat`.
- The Pi 4 does not need `bootcode.bin`, because that stage is stored in an
  EEPROM on the board. The Pi 1, 2 and 3 load it from the SD card.
- The `start*.elf` file is a program for the GPU. The Pi 4 has a newer GPU, so
  it needs a different build with a different name.

### 2.3 config.txt

```ini
enable_uart=1
kernel=u-boot.bin
arm_64bit=1
dtoverlay=disable-bt
```

- `enable_uart=1` enables the serial port on the GPIO header.
- `kernel=u-boot.bin` loads U-Boot in place of the Linux kernel.
- `arm_64bit=1` starts the CPU in 64-bit mode.
- `dtoverlay=disable-bt` turns off Bluetooth to free the main UART.

### 2.4 Find and format the SD card

I compared the output of `lsblk` without and with the card. The card is
`/dev/sda` on my PC.

```bash
sudo umount /dev/sda1
sudo parted /dev/sda --script mklabel msdos mkpart primary fat32 1MiB 100%
sudo mkfs.vfat -F 32 /dev/sda1
```

### 2.5 Copy the boot files

```bash
sudo mkdir -p /mnt/boot
sudo mount /dev/sda1 /mnt/boot
sudo cp -r ~/src/yocto/rpi4-boot/* /mnt/boot/
sync
sudo umount /mnt/boot
```

### 2.6 Boot the board

I first tested the serial connection with a card that already had Raspbian. I
enabled its serial console with `raspi-config` and logged in over the serial
port. This confirmed the wiring before testing U-Boot.

```bash
picocom -b 115200 --logfile ~/src/yocto/uboot-serial.log /dev/ttyUSB0
```

Result: the board reaches the `U-Boot>` prompt.

```text
U-Boot 2024.10 (Dec 18 2026 - 17:52:25 +0100)

DRAM:  948 MiB (effective 3.9 GiB)
RPI 4 Model B (0xc03115)
Core:  178 devices, 17 uclasses, devicetree: board
MMC:   mmc@7e300000: 0, mmc@7e340000: 1
Loading Environment from FAT... Card did not respond to voltage select! : -110
** Bad device specification mmc 0 **
In:    serial,usbkbd
Out:   serial,vidconsole
Err:   serial,vidconsole
Net:   eth0: ethernet@7d580000

PCIe BRCM: link up, 5.0 Gbps x1 (SSC)
starting USB...
Bus usb@7e980000: USB DWC2
Bus xhci_pci: Register 5000420 NbrPorts 5
Starting the controller
USB XHCI 1.00
scanning bus usb@7e980000 for devices... 1 USB Device(s) found
scanning bus xhci_pci for devices... 3 USB Device(s) found
       scanning usb for storage devices... 0 Storage Device(s) found
Hit any key to stop autoboot:  0
Card did not respond to voltage select! : -110
No EFI system partition
No EFI system partition
Failed to persist EFI variables
No EFI system partition
Failed to persist EFI variables
No EFI system partition
Failed to persist EFI variables
** Booting bootflow '<NULL>' with efi_mgr
Loading Boot0000 'mmc 1' failed
EFI boot manager: Cannot load any image
Boot failed (err=-14)
Card did not respond to voltage select! : -110
ethernet@7d580000 Waiting for PHY auto negotiation to complete......... TIMEOUT !
bcmgenet: PHY startup failed: -110
ethernet@7d580000 Waiting for PHY auto negotiation to complete......... TIMEOUT !
bcmgenet: PHY startup failed: -110
U-Boot> version
U-Boot 2024.10 (Dec 18 2026 - 17:52:25 +0100)
```

The errors are expected: the SD card is on `mmc 1` and `mmc 0` is empty, there
is no operating system on the card, and no network cable is connected.

### Problem: the disable-bt overlay had no effect

After the first boot I checked the device tree at the U-Boot prompt. The overlay
should disable the mini UART and Bluetooth, but the mini UART was still enabled:

```text
U-Boot> fdt addr ${fdtcontroladdr}
U-Boot> fdt print /soc/serial@7e215040
	status = "okay";
```

**Cause:** the overlay finds the nodes to change by their labels `bt`, `bt_pins`
and `uart0_pins`. The DTB built by U-Boot does not have these labels, so the
firmware cannot apply the overlay and continues without it.

**Solution:** use the DTB from the Raspberry Pi firmware repository. It has the
same filename, and `rpi_arm64_defconfig` accepts the device tree provided by the
firmware, so U-Boot does not need to be rebuilt.

```bash
cp ~/src/yocto/firmware/boot/bcm2711-rpi-4-b.dtb ~/src/yocto/rpi4-boot/
```

Then I copied the file to the SD card and booted again. The console works on the
main UART, and the mini UART and Bluetooth are disabled:

```text
U-Boot 2024.10 (Dec 18 2026 - 17:52:25 +0100)

DRAM:  948 MiB (effective 3.9 GiB)
RPI 4 Model B (0xc03115)
Core:  213 devices, 16 uclasses, devicetree: board
MMC:   mmcnr@7e300000: 1, mmc@7e340000: 0

U-Boot> fdt addr ${fdtcontroladdr}
Working FDT set to 3af38b60
U-Boot> fdt print /soc/serial@7e215040 status
status = "disabled"
U-Boot> fdt print /soc/serial@7e201000/bluetooth status
status = "disabled"
```

With this DTB the SD card is `mmc 0`. With the DTB built by U-Boot it was
`mmc 1`.

## Doubts for the live session

- The answer key configures with `make O=build rpi_arm64_defconfig` but builds
  with `make -j$(nproc)`. Should the build command also have `O=build`?
- The task says to use the DTB built by U-Boot, but the `disable-bt` overlay
  cannot be applied to it. Should the task use the DTB from the firmware
  repository, or is there another way to disable Bluetooth?
