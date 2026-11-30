# Devlog

Screens, serial logs and register dumps from getting the XGI Volari Z11 to work on an
HP t5325 under mainline Linux.

The screens come from an HDMI capture card on the box's DVI output. The card always hands
out a 1920x1080 frame, so a smaller mode shows up scaled. Nothing here is edited, except
that addresses and serial numbers are taken out of the text logs.

## board/

The t5325's board out of its case, on the bench, 2026-11-19.

| File | What it shows |
|---|---|
| `BENCH_01.png` | The board running. The blue and white wires are the serial console, the thick cable on the right is DVI to the capture card. |
| `BENCH_02.png` | The board from above. Both big chips are under their heatsinks. |

## screens/

Taken on 2026-11-19 with the driver as it was that day, on Linux 7.4-rc2.

| File | What it shows |
|---|---|
| `first-light-0-no-signal.jpg` | The box is up, the driver isn't loaded. The chip is still in reset and the capture card has no signal. |
| `first-light-1-modprobe.jpg` | `modprobe xgi`, typed blind through the KVM's keyboard. The driver brings the chip up from reset and the console appears. |
| `first-light-2-modprobe-large-font.jpg` | The same screen a moment later with a 16x32 console font, so it can be read. |
| `console-kernel-chip-driver.jpg` | Kernel, board, CPU, the chip on the PCI bus, the driver bound to it and its messages. |
| `boot-1-driver-takes-over.jpg` | A normal boot. The module loads 35 seconds in and the console shows the boot so far. |
| `boot-2-login.jpg` | Debian's login prompt. |
| `bars-*.jpg` | `modetest` colour bars at 640x480, 1024x768, 1280x720 and 1920x1080. `xr24` is XRGB8888, `rg16` is RGB565. |
| `pattern-*.jpg` | A test picture at 1280x1024, 1600x1200 and 1920x1200, modes the capture card doesn't list: colour bars, ramps, one-pixel lines and a checkerboard. |
| `xorg-desktop.jpg` | X.org with the modesetting driver. |
| `weston-desktop.jpg` | Weston with the pixman renderer. |
| `panic-screen.jpg` | The DRM panic screen after a crash triggered on purpose. |
| `shutdown-on-console.jpg` | The same console session from `modprobe` to shutdown. |
| `lovelain.jpg` | A banner in block characters on the console. |

## history/

From the days the driver was written.

| File | What it shows |
|---|---|
| `first-drm-console-1024x768.jpg` | 2026-11-16. The first console through the DRM driver. |
| `line-compare-1600x1200-before.jpg` | 2026-11-16. A bug: in modes taller than 1024 lines the picture started over at line 1024. The VGA line-compare register has 10 bits. |
| `line-compare-1600x1200-after.jpg` | The same mode with line compare switched off. |
| `gamma-inverted.jpg` | 2026-11-16. The console with an inverted gamma table loaded. |

## uart/

The box's serial console, 115200 8N1.

| File | What it shows |
|---|---|
| `01-hp-uboot-starts-thinpro.txt` | The box as HP shipped it: U-Boot 1.1.4 starts HP's Linux 2.6.22. |
| `02-hp-uboot-prompt.txt` | A look around from U-Boot's prompt: commands, environment, the PCI bus, the Z11's BARs. |
| `03-catcher-boots-mainline.txt` | Mainline booting. A script stops U-Boot, loads the kernel over TFTP and starts it, up to the login prompt. |

Each log also has a `.jpg` of the same name: its first screen, drawn as a terminal page.
Unlike the captures in `screens/`, these are renders of the text logs, not photos of the box.

## registers/

The chip's registers, read from user space on 2026-11-16.

| File | What it shows |
|---|---|
| `pci-config-before-enable.txt`, `pci-config-after-enable.txt` | The Z11's PCI configuration space. |
| `01-power-on-locked.txt` | The VGA and extended registers after power-on, extended registers locked. |
| `02-power-on-unlocked.txt` | The same after the unlock. |
| `03-after-driver-probe-1920x1080.txt` | After the driver of that day brought the chip up and set 1920x1080. |
