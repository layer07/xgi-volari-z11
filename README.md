# xgi-volari-z11

**A Linux DRM driver for the XGI Volari Z11** (PCI ID `18ca:0027`).

The Z11 is a small PCIe VGA chip. It's the only video output on the HP
t5325 thin client, and some server boards carry it as onboard VGA.

Linux threw out its last driver for it, staging/xgifb, in v5.1.
**THAT WAS 2019.** Nobody wrote another one. I wanted a current kernel
with a picture on my thin client, so I did.

![Colour bars at 1920x1080](devlog/screens/bars-1920x1080-xr24.jpg)

## Status: IT RUNS ON MY MACHINE

Literally. One machine. Mine. An HP t5325 (Marvell Kirkwood, ARMv5) on
kernel v7.4-rc2.

| What | State | Click and check |
|---|---|---|
| Linux console | ✅ | [the console, with the chip and the driver in it](devlog/screens/console-kernel-chip-driver.jpg) |
| X.org (modesetting) | ✅ | [desktop](devlog/screens/xorg-desktop.jpg) |
| Weston (pixman) | ✅ | [desktop](devlog/screens/weston-desktop.jpg) |
| XRGB8888 and RGB565 | ✅ | [XRGB8888](devlog/screens/bars-1920x1080-xr24.jpg) · [RGB565](devlog/screens/bars-1920x1080-rg16.jpg) |
| Modes up to 1920x1200 | ✅ | [640x480](devlog/screens/bars-640x480-xr24.jpg) · [1024x768](devlog/screens/bars-1024x768-xr24.jpg) · [1280x720](devlog/screens/bars-1280x720-rg16.jpg) · [1280x1024](devlog/screens/pattern-1280x1024.jpg) · [1600x1200](devlog/screens/pattern-1600x1200.jpg) · [1920x1200](devlog/screens/pattern-1920x1200.jpg) |
| Panic screen | ✅ | [the crash, on purpose](devlog/screens/panic-screen.jpg) |
| Cursor plane | ❌ | |
| Acceleration | ❌ | |
| x86 | **IT COMPILES.** That's the whole claim. | No picture. No machine. |

The pictures come from an HDMI capture card on the box's DVI output. It
always hands out a 1920x1080 frame, so every other mode shows up scaled.

## Upstream

The driver is going upstream. The review happens on dri-devel, and the
link goes here the moment the series is posted.

`driver/` is the code as posted, plus a makefile that builds it against
your distro's kernel headers, so you can try it without applying mail to
a tree. Once it's merged, take it from the kernel and forget this
folder.

> **NO PULL REQUESTS AGAINST `driver/`.**
> A script overwrites that folder. Your patch would live until the next
> export. Send it to the list, same as mine.

## What's in here

| Where | What |
|---|---|
| [`driver/`](driver/) | The driver, and a [README](driver/README.md) on building it. |
| [`devlog/screens/`](devlog/screens/) | Photos of a screen showing things. This is the evidence. |
| [`devlog/uart/`](devlog/uart/) | Serial logs. HP's U-Boot has ASCII art, and **YES, IT'S IN THERE.** |
| [`devlog/registers/`](devlog/registers/) | Register dumps, for people who read those for fun. |
| [Changelog](#changelog) | Bottom of this page. |
| The tools | Not here yet. They still have my network in them. |

## The box

**I NEVER WROTE THE FLASH.**

A script catches HP's U-Boot on the serial port, loads a kernel into RAM
over TFTP and boots it. Debian lives on a USB stick. Pull the plug and
the box is HP's Linux 2.6.22 again, as if nothing happened.

That isn't respect for the firmware. **IT'S FEAR.** My unit has boot ROM
1.11, which doesn't answer kwboot, so one bad flash write turns the box
into a job for a SPI programmer.

## Help wanted

**TEST LAB INVENTORY: 1 (ONE) Z11.**

- **You have a Z11 on something else**, a server board maybe? Load the
  driver and tell me what the screen does. Black is also an answer.
- **You have a Z7 or a Z9?** xgifb drove those too. I have neither, so
  they're not in the ID table. I don't list chips I can't plug in.
- **You have a databook for the Z11?** As far as I know none ever got
  out. The register names come from xgifb, from XGI's X.org driver and
  from a databook for the Z9M, which is **A DIFFERENT CHIP.**

Open an issue for any of these.

## License

GPL-2.0-only, same as the kernel.

## Changelog

**EIGHTEEN VERSIONS. TWENTY-THREE DAYS. ZERO TAGS.**

The driver was one commit, amended until it worked. This list was dug
out of the bench diary afterwards. The dates are the days the code ran.
"Tested" means on my t5325, see [Status](#status-it-runs-on-my-machine).

The version numbers are this repo's. The driver itself says `xgi 1.0.0`
in the kernel log and always will.

Newest on top. Click a version to open it.

<details open>
<summary><b>0.6.5</b> · 2026-12-08 · One bug, and two things a reviewer asked another driver for.</summary>

- A bug. The driver copies only the changed part of the screen into the
  video memory, except after a change of format or pitch, when it has
  to copy everything once. The flag for "everything" was set and never
  cleared, because the DRM core copies it into every later state. So
  after the first mode or format change, every small update copied
  the whole screen. It's assigned on every check now. Measured on the
  box: after a change of format the old code rewrote 24 of 24 rows
  that nobody had touched, the new code 0.
- The mode is adjusted in the CRTC's `mode_fixup` callback now, and
  `atomic_check` only works out the PLL values. Same result, other
  place.
- The vblank timer is gone. The chip has no interrupt on this board,
  so the timer was a stand-in. The driver has no vblank support now,
  like ast. A flip gets its event when the copy is done.
- Both came from a review of another new driver on the list. Better
  to do them before being asked.
- The `T:` line is out of the MAINTAINERS entry. It named a tree I
  can't commit to.
- Tested: all 19 modes leave the same values in the chip's registers
  as before. Console, X.org, Weston, resume after a bus reset, PCI
  remove and rescan, lockdep and kmemleak silent. IGT: 174 pass, 290
  skip, 108 fail. The numbers moved because every test that waits
  for a vblank now skips or fails with "Operation not supported".
  The other 473 results are the same as before.

</details>

<details>
<summary><b>0.6.4</b> · 2026-12-07 · Comments only, again.</summary>

- Twelve comments said what the name beside them already says, like
  "the reference crystal" behind `XGI_PLL_REF_HZ`. They're gone.
- So are 19 register names in `xgi_reg.h`, where the fields under the
  register say the same: nobody needs "DDC" behind a register whose
  two bits are `DDC_CLOCK` and `DDC_DATA`. The names that are the only
  thing known about a register stay.
- `xgi_reg.h` had the same note behind seven values. One line says it
  once now.
- Eight comments said "it", "this" or "here" before saying what. They
  name the register or the function now.
- No code changed. With the comments stripped, every file is the same
  as before, word for word.

</details>

<details>
<summary><b>0.6.3</b> · 2026-12-07 · The memory delays xgifb lost.</summary>

- The bring-up sets a fine delay for the memory's strobe and data
  lines, group by group, in CR6B, CR6E and CR6F. XGI's code wrote 16
  groups in CR6B and in CR6E, and 32 per channel in CR6F. xgifb wrote 4
  of each since a cleanup in 2013 (commit `0141bb2ed95d`): it moved
  the loop into a helper and lost the counter that ran across the
  calls. This driver was written from xgifb and had the same 4. It
  writes all of them now.
- Found by comparing with the XGI driver in the 2009 kernel that HP
  shipped on the t5325. After HP's bring-up the three registers read
  `f8`, `f3` and `f8`. After ours they read `38`, `33` and `18`. Now
  they read the same.
- There was no symptom on my box before the change and there is none
  after it. It's in because it's what the vendor's code did.
- Tested: bring-up from reset, the memory test, five unload and load
  cycles. Same 64 MiB, same EDID, same picture. IGT: 259 pass, 233
  skip, 80 fail. Against the last run, two fbdev tests swapped places
  and one flip test that sits on a timing threshold failed. Run alone
  it passes ten times out of ten.

</details>

<details>
<summary><b>0.6.2</b> · 2026-12-06 · Two lines in the bring-up.</summary>

- Before it writes its own values, the bring-up zeroes the sequencer
  registers SR06 to SR1F. SR11 is in that range and holds the two DDC
  lines, so both got pulled low for a moment. xgifb did the same. The
  loop skips SR11 now.
- The memory size test writes markers into the video memory and reads
  them back. The mapping is write-combining, so there's a `wmb()`
  between the two now: the writes have left the CPU before the first
  read. On the t5325's ARM this compiles to nothing, on x86 it's one
  `sfence`.
- Tested: bring-up from reset, five unload and load cycles, resume
  after a bus reset. Same 64 MiB, same EDID, same picture.

</details>

<details>
<summary><b>0.6.1</b> · 2026-11-28 · Comments only.</summary>

- The driver had four times as many comment blocks per line as ast. All
  57 multi-line comments are gone: most shrank to one line next to the
  code they explain, the file headers and the ones that retold a
  function went away. 2620 lines became 2323.
- What stays in one line each is what nobody can look up: where a value
  comes from (XGI's driver, xgifb, the Z9M databook), and what I
  measured on the box.
- No code changed. With the comments stripped, every file is the same
  as before, word for word.

</details>

<details>
<summary><b>0.6.0</b> · 2026-11-27 · Servers: a picture with nothing on DDC.</summary>

- The connector now always reports a display. On a server board the
  picture can go to a BMC, and nothing answers on DDC there. Until now
  the driver reported what DDC said, so such a board would have lost its
  console the moment the driver took over.
- Without an EDID the driver offers the standard modes and prefers
  1024x768. When a monitor shows up or goes away, user space gets a
  hotplug event and probes again. This is how ast, mgag200 and hibmc do
  it.
- The price on a thin client: boot with no cable and the console is
  1024x768, and stays that size when a monitor is plugged in later.
- Tested without pulling the cable, with a test build that makes the DDC
  probe fail. Old driver: no console, no signal. New driver: a console
  at 1024x768. X.org got the monitor's modes 14 s after DDC answered
  again.
- On x86 without PAT the video memory gets an MTRR for write-combining.
  Never run: I have no x86 board with this chip.
- IGT 2.6: 259 pass, 233 skip, 80 fail, no kernel warning. One timing
  test failed once and passed ten times in a row when run alone. Lockdep
  and kmemleak stayed silent, also while DDC came and went.
- Not tested: the cable pulled for real, a real server board, a
  big-endian kernel (the colours would be wrong there).

</details>

<details>
<summary><b>0.5.0</b> · 2026-11-20 · Take over a chip that firmware brought up.</summary>

- Found by reading the whole driver next to its own commit message:
  `SR20` bit 7 opens the video memory BAR, and only the cold bring-up
  wrote it. On a chip that firmware had already set up, the driver
  bound, reported 64 MiB and drew into nothing. Reproduced on the t5325
  by clearing the bit by hand before the bind.
- Fixed: on such a chip the driver keeps the DRAM setup and writes
  every other register its own bring-up writes, then starts with the
  output off. Same thing at resume. xgifb never hit this, because it ran
  its whole bring-up at every probe.
- Tested, to get close to a firmware chip: the reset values put back
  into the non-memory registers of a running chip, and the values HP's
  own system leaves there. Picture both ways.
- Tested for the first time: resume after the chip lost all its state
  (a bus reset under the bound driver, then a suspend cycle), resume
  when the bring-up fails, and a host bridge with no PCI I/O window.
- IGT 2.6: 261 pass, 233 skip, 78 fail, no kernel warning. The one
  result that moved against 0.4.0 is a test that flips with the stale
  cache lines of 0.3.0.
- Not tested: a real PC BIOS. I don't have the board.
- Seven registers keep whatever firmware left in bits nobody has a name
  for. Writing all ones into them froze the box solid, so they stay
  alone.

</details>

<details>
<summary><b>0.4.0</b> · 2026-11-18 · A third review round, and boards the driver keeps its hands off.</summary>

- Doesn't bind on a board with an LVDS panel. It can't drive the panel,
  and binding took firmware's picture off the only screen. The probe
  looks before it takes the chip over.
- The probe asks the chip whether it answers on the MMIO copy of its
  ports before the firmware framebuffer goes away.
- Fixed from review: an enabled CRTC whose plane is completely off the
  screen is refused. The sync pulse has to end 4 characters before the
  line total. The memory size is read again after a resume and capped at
  64 MiB. The bring-up ends with the output off. The widest framebuffer
  is 4064 pixels, not 4096. The DDC lines are released before the bus
  registers. The PLL search can't land above 165 MHz.
- Fixed: resume takes the driver's lock around the chip init, and the
  LVDS check also works on a chip left in monochrome addressing.
- sparse ran for the first time and found one truncating cast.
- Comments and commit message rewritten in plain English. The object
  code is identical before and after.
- IGT 2.6: 260 pass, 233 skip, 79 fail, no kernel warning. Lockdep and
  kmemleak quiet.

</details>

<details>
<summary><b>0.3.0</b> · 2026-11-17 · Tests, lifetimes, and no more I/O ports.</summary>

- The registers go through the MMIO BAR now. The chip decodes VGA ports
  0x3c0 to 0x3df at BAR1 + 0xb000 as well. That's in no document. It
  showed when every register was read through both BARs and compared.
  The driver needs no PCI I/O space any more, and nothing outside
  `drivers/gpu/drm`.
- Every callback that touches the chip sits inside `drm_dev_enter()`.
  Remove stops the polling, unplugs, shuts down, and then switches the
  output off itself.
- The DDC bus goes away with the driver binding, not with the last open
  file.
- A flip to a framebuffer of another format or pitch redraws all of the
  video memory. Dumb buffers get a pitch the plane accepts.
- The DRM panic screen works in both formats
  ([`devlog/screens/panic-screen.jpg`](devlog/screens/panic-screen.jpg)).
- IGT 2.6, cross-built for ARMv5 because Debian has none for armel:
  261 pass, 233 skip, 78 fail. The failures want an ARGB framebuffer or
  a cursor plane, or a flip in every frame, which a full-screen copy at
  1920x1080 can't do on this CPU.
- A run of 2 h 45 min under lockdep and kmemleak: nothing from the
  driver.
- Found, and not the driver's: stale cache lines on the screen. This
  CPU has a VIVT data cache. The kernel reads the shadow buffer through
  its own mapping and still holds lines from the last time, while the
  client has drawn through another mapping since. 86 % of updates are
  stale when a write repeats the place, 0 of 24000 with the kernel's
  lines dropped before the copy. IGT `fbdev@eof` fails for the same
  reason with none of the driver's code in between. Not worked around
  in the driver.
- Found: a real suspend can't be had on this board with mainline.
  Nothing can wake it.
- Split off: the patch that offers a 1360-wide mode to 1366x768 panels.

</details>

<details>
<summary><b>0.2.0</b> · 2026-11-16 · Four review rounds, a real distro, two desktops.</summary>

- Review round 1, 27 findings, 8 of them bugs. Among them: the BARs are
  mapped before the DRM device is allocated, so teardown runs in the
  right order. The pitch limit is 16256 bytes, because the line-width
  register has 8 bits. A failed memory sizing no longer leaves a size
  behind. Display modes have lower bounds.
- Fixed: an out-of-bounds write. A plane that hung over the edge of the
  screen made the damage copy start below the video memory. Reproduced
  with one row of overhang, which faults at once and corrupts nothing.
- Fixed: polling is stopped before the unplug, so no hot-plug event goes
  out on a card that's already gone.
- Fixed: a gamma table of the wrong size, set while the CRTC is off, is
  refused. Resume carries on even when the chip init fails.
- Framebuffers can be larger than the mode, for panning. The mode limit
  of 1920x1200 is a separate check.
- The bring-up lost the writes that do nothing on this board. The 28
  register indexes in its tables got names.
- Debian 13 boots from a USB stick. X.org (modesetting) and Weston
  (pixman) run on the driver ([`devlog/screens/xorg-desktop.jpg`](devlog/screens/xorg-desktop.jpg),
  [`weston-desktop.jpg`](devlog/screens/weston-desktop.jpg)). Weston needed the kernel's alignment fixup:
  Debian's armel libdrm reads the flip event with an unaligned load.

</details>

<details>
<summary><b>0.1.3</b> · 2026-11-16 · Power states, the analog output, hot-plug.</summary>

- Display off means digital port off, screen off, sync off and the DAC
  in power saving. Checked on a real monitor: screen off alone leaves it
  awake on a black picture, the sync bits in `SR1F` put it to sleep.
- The analog output works next to the digital one with no extra setup.
  EDID reads through a DVI-I to VGA adapter.
- Fixed: hot-plug. A silent DDC bus now means "disconnected". It used to
  mean "unknown", and the poll ignored that. Tested by pulling the cable
  on both outputs.
- A 1366x768 panel gets no native mode: the chip counts in characters of
  8 pixels.
- Suspend and resume of the devices works.

</details>

<details>
<summary><b>0.1.2</b> · 2026-11-16 · The pixel clock and the timings, measured.</summary>

- New tool: `z11 fps` counts vsync pulses and gives the real frame rate
  to about 1 ppm. The capture card can't do that. It showed a clean
  picture from a synthesizer that was unlocked and drifting.
- The synthesizer locks with its VCO anywhere from 25 to 501 MHz. Above
  about 510 MHz it runs away, and then it stays dead with a valid
  setting too, until the x2 divider bit has been set once. The driver
  keeps the VCO between 100 and 400 MHz.
- The PLL search is never further off than XGI's own clock table.
- Adjusted mode: sync and total are rounded to characters and the pixel
  clock is scaled with them, so the frame rate holds. All 19 modes of
  the capture card's EDID land within 0.1 % of their rate.
- Panning: the plane's source position is honoured.

</details>

<details>
<summary><b>0.1.1</b> · 2026-11-16 · No magic numbers.</summary>

- Every register and field the driver touches has a name. The register
  names come from XGI's databook of the Z9M, a chip of the generation
  before. It has names and no bit fields.
- The DDR2 command registers were worked out on the chip, one address
  bit at a time. XGI's start-up sequence for the memory isn't the JEDEC
  one. It stays as XGI wrote it.
- The bring-up was rewritten around that: memory geometry as rows and
  columns, the memory clock from numerator and denominator, tables for
  the rest.
- New safety net: the driver's register code runs on the host against a
  model of the chip and prints every access. A refactor has to print the
  same trace.
- Fixed a build failure waiting to happen (`FIELD_PREP()` with a value
  that didn't fit).

</details>

<details>
<summary><b>0.1.0</b> · 2026-11-16 · The module runs. Linux console on the Z11 through DRM.</summary>

![The first console through DRM, 1024x768](devlog/history/first-drm-console-1024x768.jpg)

- Probe on a cold chip: 64 MiB, EDID, a console at 1920x1080. modetest
  in XRGB8888 and RGB565, gamma
  ([`devlog/history/gamma-inverted.jpg`](devlog/history/gamma-inverted.jpg)), blank and unblank, module
  unload and reload.
- Fixed: DDC. The register reads the level on the wire, not what was
  written, so the driver remembers what it wrote.
- Fixed: every CEA mode was rejected. Only the visible width has to be a
  multiple of 8.
- Found, and not the driver's: the Marvell PCIe host driver has mapped
  I/O ports 0x1000 too low since v5.17. The driver needed a one-line fix
  there until 0.3.0.
- A full-screen flip is a copy of the whole frame into video memory:
  15 Hz at 1920x1080 XRGB8888, 30 Hz in RGB565, 60 Hz at 640x480.

</details>

<details>
<summary><b>0.0.3</b> · 2026-11-16 · The driver's register code on the real chip.</summary>

- The Ethernet link was down that night, so no kernel could be loaded.
  A harness compiled the driver's register files, unmodified, into a
  user-space program, and it went to the box over the serial console.
- The cold bring-up works, 5 of 5.
- The board has 64 MiB of video memory. HP's system never set up more
  than 16.
- Nine modes from 640x480 to 1920x1200 show a picture.
- Fixed: line compare. Modes taller than 1024 lines started the picture
  over at line 1024 ([`devlog/history/line-compare-1600x1200-before.jpg`](devlog/history/line-compare-1600x1200-before.jpg)
  and [`-after.jpg`](devlog/history/line-compare-1600x1200-after.jpg)).
- RGB565 works. The chip widens it to 8 bits before the lookup table,
  so one table serves both formats.

</details>

<details>
<summary><b>0.0.2</b> · 2026-11-15 · The first driver, written and never run.</summary>

- Built like ast and bochs: GEM SHMEM buffers, a shadow plane with
  damage copies, vblank from a timer because the chip has no interrupt,
  a 256-entry gamma table, a scan-out buffer for the panic screen.
- No mode tables. XGI's drivers pick register sets from tables. This
  one computes them from the display mode. Checked against HP's
  register dumps: 28 of 28 registers match at 1024x768.
- The pixel clock formula, found: it reproduces 83 of the 89 entries in
  XGI's clock table.
- The DDC bus is two bits in `SR11`, not the GPIO pair. Tested with the
  capture card's EDID.
- The cold bring-up only runs when firmware hasn't done it.

</details>

<details>
<summary><b>0.0.1</b> · 2026-11-15 · First light, from user space.</summary>

- `z11`: a small ARMv5 program with no libc that pokes the VGA ports
  and the video memory through `/dev/mem`.
- Colour bars at 1024x768 under Linux 7.3.3 with no vendor code
  running. It took the PCI enable, a cold bring-up transcribed from
  xgifb's `XGIInitNew()`, the mode registers, two bits in `CRB4` that
  switch the DVI port on, and a linear palette.
- Learned on the way: the video memory holds nothing until a mode is
  set. The DVI transmitter needs no I2C.

</details>

<details>
<summary><b>0.0.0</b> · 2026-11-15 · No driver.</summary>

- The box as bought: HP ThinPro on Linux 2.6.22 with xgifb built in,
  showing 1024x768 ([`devlog/uart/01-hp-uboot-starts-thinpro.txt`](devlog/uart/01-hp-uboot-starts-thinpro.txt)).
- Mainline has had no driver for `18ca:0027` since staging/xgifb left in
  v5.1. Linux 7.3.3 boots on the box from RAM and everything works but
  the screen, which stays black.
- Done before anything else: a full backup of the flash and the SSD, a
  serial console on the board's header, and register dumps of HP's
  working state in three modes.
- The chip has no interrupt and no option ROM.

</details>
