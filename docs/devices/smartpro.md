# The TrimUI Smart Pro

The Smart Pro (TG5040) runs the Brick's system with a few lines of its own
(`plastron/buildroot/board/smartpro`, checked by `make check-smartpro-board`).
Most of this page is about the one part where the two differ most: the boot
loader's setup of the memory, LPDDR4 at 792 MHz on the Allwinner A133P.

## In releases

From 1.1.1 the Smart Pro is in `config/devices`: `tools/release.sh` builds,
signs and checks its image and System Update's packs, ZyperOS Installer
offers it from the start, and the release candidates carry it from rc.10.
Its oldest system for a System Update is `res/update/min-system-smartpro`.
A release is published only with a `Tested on smartpro:` line in its notes
([releases/README.md](../releases/README.md)).

## What the Smart Pro has

Each line is a feature on the Smart Pro as 1.1.1 has it; the work that adds
more updates this list.

- Wi-Fi of its own, and Bluetooth headphones for game sound.
- Its 1280x720 panel, mounted turned, filled in 16:9; both sticks reach games.
  The kernel turns each page of fb0 onto the panel with the G2D, which probes
  before the display driver (`linux/patches/0005-The-G2D-probes-before-the-display-driver.patch`
  and the `g2d@06480000` node); without it the kernel hangs at fb_init.
- Both halves' pads on uart3 and uart4 (the nodes and their serial3 and
  serial4 aliases), which sppad reads as one gamepad.
- The GPU systems (Dreamcast, NAOMI, Atomiswave, Nintendo 64, PSP, Saturn),
  the old-screen shaders, Screen Colors and Night Mode, as on the Brick.
- The Brick's closed files (graphics and Wi-Fi), from ZyperOS Installer.
- Each unit's memory timing found at every start (below).
- PortMaster's ports, OpenBOR and your PICO-8 with its Shader and Border, with
  the ports' part of the Brick's system (`zyperos/ports.config`) and
  portkeys, zyhome and the ports' files in its payload; PortMaster gets
  1280x720, 16:9 and two sticks (`sd/smartpro/portmaster.txt`). No port
  needs turning: the kernel turns fb0, so `HAS_PORT_TURN` stays 0.
- The in-game menu over a port and over your PICO-8 (MENU), and Home on
  MENU+START held.
- PortMaster for use without Wi-Fi, from ZyperOS Installer.
- Left Stick as D-pad (MENU > System, under Hotkeys, On): the left stick moves
  the d-pad in games of systems with no stick, and in your PICO-8 (its
  mapping line names sppad's ABS_X and ABS_Y as `leftx:a0,lefty:a1`).
- Rumble (PH3, GPIO 227, the Brick's motor path), the side lights and L2+R2's
  battery level on its 23 LEDs (`board/smartpro/rootfs-overlay/etc/default/gauge`:
  LED 0, the bottom centre light, then both stick rings in three runs), and
  the low-battery cutoff at 3400 mV.
- NES Player 2 and the Link Cable over Wi-Fi (no USB host, so no Link Cable
  over a cable).
- The charging screen when a charger goes in while it is off
  (`CONFIG_TRIMUI_CHARGER_STARTS` in its U-Boot).
- A computer sees "TrimUI Smart Pro" on the USB cable, and Developer Mode
  reads `.userdata/smartpro/developer`.
- The release checks its image has dropbear and dropbearkey (`IMAGE_NEEDS`
  in `smartpro.flavor`), which USB File Transfer and Developer Mode run.
- Not yet seen on a unit: where each group of LEDs starts in the stick rings
  and which way it runs (one line in the gauge file), its own hotspot for
  File Transfer and Player 2 (AP mode), the Charge Limit and the charging
  screen.

## The DX delays

Each byte lane of the memory bus has two delays in the DRAM PHY: TPR11 (the
write side, mainline's `DX_BIT_DELAY1`) and TPR12 (the read side,
`DX_BIT_DELAY0`), one 6-bit value per lane. The right values differ from unit
to unit: they depend on the board's traces and on the chips. TrimUI's boot0
does not trust fixed ones. At every start it scans them and writes them again
(its log line: `after escan,dram_tpr11 = %x,dram_tpr12 = %x`).

Mainline U-Boot's A133 driver only writes the values it is given. Until 0002,
our SPL wrote the values boot0 left on one running unit (`0x211b151e`,
`0x14141312`, PR #498). That unit boots; another unit's window can sit a few
steps away, and there the same values are on the edge.

## What SPL does now

`board/smartpro/u-boot/patches/0002-a133-dram-dx-scan.patch`
(`DRAM_SUNXI_A133_DX_SCAN`, the Smart Pro's defconfig only):

1. It finds the ranks and the bus width as before, with the configured values.
2. It sweeps TPR12 from 0 to 63 in all four lanes at once, TPR11 held. Each
   step is the driver's own full setup (`mctl_core_init()`, the sequence size
   detection already runs several times) and a 2 KiB test through the CPU:
   every DQ toggling, neighbours opposite, a walking one and a walking zero in
   each lane, each word's address, and a pseudo-random run. SPL runs with the
   data cache off, so every access reaches the memory. A wrong byte marks its
   lane as failed at that step.
3. Each lane gets the middle of its longest run of passing steps. A lane with
   fewer than 4 passing steps keeps its configured value.
4. The same for TPR11 with the TPR12 just found, then TPR12 again with the new
   TPR11.
5. Size detection and the full setup with those values, then a 64 KiB test at
   each end of the memory. If it fails, the same with the configured values.
   If those fail too, SPL sets up the configured values as before the scan
   and says so on the serial log. The clock always stays 792 MHz: boot0
   lowers its clock when its test fails, but which clock it takes is not
   known, and a clock lowered by guess is a workaround. A stock boot0 serial
   log with its `[AUTO DEBUG]` lines can show it later.

The PHY's own read and write training (TPR10 bits 22 and 23 in the H616
driver) is not used: no open source shows its registers on the A133, and no
Allwinner LPDDR4 parameter set in mainline (H616, A133, A523) turns it on.

## Where the values show

The serial log (the UART pads, 1500000 baud):

```
DRAM:
DX scan read (dram_tpr12): lane0 0b-1f lane1 ...
DX scan write (dram_tpr11): lane0 ...
DX scan read (dram_tpr12): lane0 ...
DRAM: 792 MHz, dram_tpr11 = 0x........, dram_tpr12 = 0x........, scanned (... ms)
DRAM: 1024 MiB
```

The `xx-yy` pairs are each lane's passing window. `partly scanned` means a lane
kept its configured value; `configured` means the scanned values failed the
check and the configured ones passed; `no values passed the check` means
neither did and the configured values are used anyway.

U-Boot proper reads the values back from the PHY and puts them in the kernel's
device tree, `/dram`, with boot0's names: `dram_clk`, `dram_tpr11`,
`dram_tpr12`. It reads all nine registers of each lane in both ranks; if they
do not agree, it sets nothing and says so on the serial log. The start script
(`/etc/init.d/brick`) writes them to `/tmp/boot-times`, which the log pack
carries:

```
dram: 792 MHz, dram_tpr11 0x211b151e, dram_tpr12 0x14141312
```

## What two units showed

The dram.1 and dram.2 test cards (2026-11-30 to 2026-12-01), each start from
fully off, with a memory test after it (memtester, 7 to 8 passes of 128 MiB):

| Unit | Starts | `dram_tpr11` | `dram_tpr12` | Memory test |
|---|---|---|---|---|
| Ben-Igel's | 4 | `0x1b141117`, then `0x1b141118` three times | `0x13141313` | all passed |
| moroboshi69's | 4 | `0x1a141118` | `0x15141312` | all passed |

So the delays read back in U-Boot, the clock stays 792 MHz, and each unit's
values stay within a step from start to start. The two units differ from each
other, and both are several steps from the fixed values one unit's boot0 left
(`0x211b151e`, `0x14141312`, lane 0 in the lowest byte): lane 0's write delay
`0x17` or `0x18` against `0x1e`, lane 3's `0x1a` or `0x1b` against `0x21`.

Still not known: how wide each window is and how long the scan takes. SPL
prints both on the serial log only (the `DX scan` lines and `scanned (... ms)`),
and no tester had a serial cable. From the code, about 200 full setups of the
controller (3 sweeps of 64 steps), each about 1.2 ms of fixed waits plus its
calibration and a 2 KiB test with the data cache off: an estimate of 0.5 to 1 s
more before the kernel, not a measurement. A filmed start of a card without
the scan and one with it, on the same unit, measures it.

## Testing a build

On each unit, from a cold start (battery out or fully off, not a restart):

1. The serial log, if you can: the `DX scan` lines and the `DRAM:` line.
2. The log pack: the `dram:` line.
3. Five cold starts. The values should stay within a step or two.
4. A memory test at the end (the memtest card), long enough to warm the unit.

Several units, not one: the point of the scan is that units differ.
