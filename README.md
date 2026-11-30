# xgi-volari-z11

A Linux DRM driver for the XGI Volari Z11 (PCI ID `18ca:0027`), and
everything I needed to write it.

The Z11 is a little PCIe VGA chip. It's the only video out on the HP
t5325 thin client, and some server boards have it as onboard VGA. Linux
hasn't had a driver for it since staging/xgifb was dropped back in v5.1.
I wanted my box to boot a current kernel and have video on it, so I
wrote one.

![Colour bars at 1920x1080](devlog/screens/bars-1920x1080-xr24.jpg)

## What this repo is

The driver is going upstream, and the review happens on dri-devel:
<link to the posting>

This repo is the out-of-tree side of it: the tools, the tests and the
logs, none of which fit in a patch. `driver/` has the code as posted, so
you can build it without digging through a mailing list. Once it's
merged, take it from the kernel, not from here.

## Where things are

- `driver/` is the driver.
- `tools/` is what I poked the chip with. `z11` reads and writes its
  registers from user space, and there are scripts that take the chip
  from reset to a picture with no driver loaded. The rest probes modes,
  the PLL and the video memory, or sets the box up.
- `tools/boxtests/` are the tests that run on the box: IGT, unbind while
  something still holds the device, module reload in a loop.
- `CHANGELOG.md` is what changed and when, from no driver at all to
  today.
- `devlog/` is the proof. Screens in `devlog/screens/`, serial logs in
  `devlog/uart/`, register dumps in `devlog/registers/`. HP's U-Boot has
  ASCII art, and yes, it's in there.

The tools are bench notes. I wrote them in a hurry, and my addresses and
paths are still in them.

## Where it stands

Works on my t5325 (Marvell Kirkwood, ARMv5), Kernel @ v7.4-rc2: console,
X.org and Weston, XRGB8888 and RGB565, up to 1920x1200. No cursor plane,
no acceleration.

That's one box. x86 is build-tested only.

## The box

I never wrote the t5325's flash. A script stops HP's U-Boot on the
serial port, loads the kernel into RAM over TFTP and boots it, and
Debian runs from a USB stick. Pull the plug and it's HP's Linux again.

That wasn't politeness. My unit has boot ROM 1.11, which doesn't answer
kwboot, so a bad flash write means a SPI programmer.

## Help wanted

One box is all I have, so:

- You've got a Z11 on something else, a server board maybe? Tell me if
  it lights up.
- You've got a Z7 or a Z9? xgifb drove those too. I don't have either,
  so they aren't in the ID table.
- You've got a databook for the Z11? AFAIK there's none out there. The
  register fields come from xgifb, from XGI's X.org driver and from a
  databook of the Z9M.

Open an issue here for any of that. Patches to the driver itself go to
the list, same as mine.

## License

The driver is GPL-2.0-only, like the kernel it's going into.
