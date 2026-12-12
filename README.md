# Dude Tested firmware for the NanoVNA-H4

Turn a NanoVNA-H4 into an easy, handheld antenna analyzer: hold it with the
ports on top, pick a band, read the SWR. Calibration walks you through it with
an arrow pointing at the right connector.

Built on [NanoVNA-D](https://github.com/DiSlord/NanoVNA-D) by DiSlord, which is
based on the original [NanoVNA](https://github.com/ttrftech/NanoVNA) by edy555.

**Bug reports and feature requests: please use
[GitHub Issues](https://github.com/HamRadioDude/NanoVNA-DipStick/issues)**,
not YouTube comments or email. Everything stays in one place, nothing gets
forgotten, and others can see what's already reported or planned.
From DT-1.0 every screen is DipStick's own; for the full stock NanoVNA-D
screens, flash stock NanoVNA-D.

**Current version: DT-1.13** (tested on a real H4, hardware 4.3_MS). What's new in each version is in
[CHANGELOG-DT.md](CHANGELOG-DT.md).

**User manual:** [DipStick User Manual (PDF)](doc/DipStick-User-Manual.pdf),
with annotated pictures of every screen.

**Quick answers:** the [FAQ](FAQ.md) covers which unit takes which file, going
back to stock, calibrations, and the questions asked most often.

| Main menu | Calibrate | Antenna Check | Multi-band scan |
|---|---|---|---|
| ![Main menu](doc/dt/main-menu.png) | ![Calibrate](doc/dt/calibrate-open.png) | ![Antenna Check](doc/dt/antenna-check.png) | ![Multi-band scan](doc/dt/multi-band-scan.png) |

| SWR chart | Smith chart | Cable Check | Coax Test |
|---|---|---|---|
| ![SWR chart](doc/dt/chart-swr.png) | ![Smith chart](doc/dt/chart-smith.png) | ![Cable Check](doc/dt/cable-check.png) | ![Coax Test](doc/dt/coax-test.png) |

## DipStick Lite for the 2.8" NanoVNA-H

Got the smaller **2.8" NanoVNA-H** instead of the H4? **DipStick Lite** puts
DipStick's antenna tools on it: Antenna Check, Tune Mode, SWR Chart, Cable
Check, Coax Test and the calibration wizard, in portrait with the ports on top,
in DipStick's smooth fonts.

**Current version: Lite 0.12** (experimental, pre-release on the Releases page; tested on a real 2.8" H through the Smith file below).
New in 0.12: the wrong-part check during calibration now holds on every range, and a flat reading says "NO DIP: broadband antenna, dummy load or lossy coax."

**Want a Smith chart on the H?** There is a second, experimental file, `NanoVNA-H_DipStick-Lite-0.12-smith-experimental.bin`. It adds Menu → Smith Chart and leaves out SD card support (the SD console commands and `config.ini` at power-on) to make room. Lite's screens never used the card. Please report how it goes in [Issues](../../issues).

<img src="doc/dt-lite/smith-chart.png" width="240" alt="Smith Chart on DipStick Lite">

**User manual:** [DipStick Lite User Manual (PDF)](doc/DipStick-Lite-User-Manual.pdf).

| Menu | Antenna Check | Tune Mode | SWR Chart | Cable Check | Coax Test | Calibrate |
|---|---|---|---|---|---|---|
| ![Menu](doc/dt-lite/menu.png) | ![Antenna Check](doc/dt-lite/antenna-check.png) | ![Tune Mode](doc/dt-lite/tune.png) | ![SWR Chart](doc/dt-lite/swr-chart.png) | ![Cable Check](doc/dt-lite/cable-check.png) | ![Coax Test](doc/dt-lite/coax-test.png) | ![Calibrate](doc/dt-lite/calibrate.png) |

**Coax Test** (Lite 0.6+ and DT-1.06+): measure a cable with its far
end open, then shorted, and it works out the cable's impedance (Z0), with no
length or VF needed. Enter the real length first and it also works out the
velocity factor. Handy for odd or home-made transmission lines.

- **Install** the same way as on the H4 (below), with `NanoVNA-H_DipStick-Lite-x.y.bin`.
  From the stock firmware, update (DFU) mode is under CONFIG → EXPERT SETTINGS → DFU.
  The H's chip (STM32F072) is always 128 KB, so the H4's 128 KB caveat doesn't
  apply. Back up 128 KB instead of 256 KB: in dfu-util `0x08000000:131072`
  instead of `0x08000000:262144`, in STM32CubeProgrammer size `0x20000` instead
  of `0x40000`. Never flash
  the H4 file onto an H, or the Lite file onto an H4.
- **Update mode**: Menu → Firmware (press twice), or hold the jog
  button in while switching on.
- **Calibrations** already saved on your H aren't erased. DipStick Lite uses
  calibration slots 0 (HF ALL, 1.5 to 31 MHz), 1 (VHF/UHF) and 2 (LoRa/33cm);
  calibrate each range you use before trusting a reading.
- **Screen** and **Jog** in the menu turn the picture the other way up or
  reverse the jog, if your H is built differently.
- **Sweep points:** 101 per sweep (Antenna Check, SWR Chart, Cable Check, Coax
  Test, calibration), the same as stock firmware on the H; the H4 version uses
  201. Tune Mode measures one frequency over and over.
- **Features:** DipStick Lite is essentially feature-complete. The H's chip is
  nearly full (about 3 KB of its 96 KB left), so from here Lite gets bug fixes
  and small tweaks. New features go to the H4 version first and come to Lite
  only if they fit. The H4 still has room to grow.

## Other hardware: NanoVNA-F V2 (experimental)

Have a SYSJOINT **NanoVNA-F V2** (4.3" screen, up to 3 GHz)? A port is under way
in [`NANOVNA_F_V2/`](NANOVNA_F_V2/): DipStick as its own firmware for that board,
installed through the unit's own update drive. The current experimental build,
**V0.15**, is a pre-release on the Releases page. There are two files: Rev.D
boards take `NanoVNA-FV2_DipStick-V0.15.bin`, Rev.C boards take
`NanoVNA-FV2-RevC_DipStick-V0.15.bin` (the stock firmware's About screen shows
which you have on its Hardware line). Rename the file to `update.bin` and copy it to the
update drive. F V2 units are built with several different LCD panels: check the
screen ID note in its README before you install. Its README has the full install steps, how to go back to the stock
firmware, and what is known about the hardware.

**User manual:** [DipStick for NanoVNA-F V2 User Manual (PDF)](doc/DipStick-FV2-User-Manual.pdf).

**NanoVNA-F V3:** there is an experimental build for it,
`NanoVNA-FV3_DipStick-V0.2.bin`, as a pre-release. Nobody on the project has a
V3: it was written from what the V3's stock firmware sends to its chips and
checked against that firmware in an emulator. The first build, V0.1, has run on
one real V3 (a Rev.B board with MAX-type synthesizers, screen ID 008000, tested
by anribeson): the screen and touch work, it calibrates, it read known antennas
and a 50 ohm load correctly, and going back to the stock firmware worked.
Boards with LMX-type synthesizers have not been tried yet. If you own a V3 and
are willing to test, read [the V3 section of the port's README](NANOVNA_F_V2/README.md#nanovna-f-v3-experimental-build) first.

The F V2 ships with closed firmware. It most likely should have been open source
from the start: the NanoVNA-F before it ran a FreeRTOS version of edy555's GPL
NanoVNA firmware, and that source [was published](https://github.com/flyoob/NanoVNA-F).
Anyway, now it has open firmware: this port, along with everything we learned
about the board.

## Other hardware: LiteVNA 64 (experimental)

Have a Zeenko **LiteVNA 64** (4" screen, up to 6.3 GHz)? A port is in
[`LITEVNA_64/`](LITEVNA_64/): DipStick as its own firmware for that unit,
installed through Zeenko's own bootloader, which it never writes, so the stock
firmware can always go back on. It stands on
[AetherVNA](https://github.com/aethersdr/AetherVNA), the AetherSDR project's
open firmware for the LiteVNA 64, which worked out the board and wrote the
signal and receiver code this port uses.

The current build, **V0.5**, has run on one LiteVNA so far, with no problems
found; USB is not yet tried on a unit. The jog's push can't
be read by the firmware, so on this unit you **hold the jog right** to open
and **hold it left** to go back. It measures the unit's whole range, 50 kHz to
6.3 GHz, with a Microwave group of bands (13cm, 6cm, Wi-Fi, FPV 5.8), on both
ports. It also has six tools the other models don't: an L-network
matching helper, stub cutting, a choke test, a dip meter, a coil / capacitor
meter, and Filter / Loss, which measures through a part from port 1 to port 2.
Over USB, NanoVNA-Saver and NanoVNA-App can read its sweeps (S11 and S21).
Read [its README](LITEVNA_64/README.md) before trying it.

## Other hardware: NanoVNA V2_2 (unofficial port)

Have a **NanoVNA V2_2** (for example the Zeenko SAA-2N, 4" screen, up to 3 GHz)?
**ukbodypilot** has ported DipStick to it, running on the open NanoVNA V2
firmware: [ukbodypilot/NanoVNA-V2-DipStick](https://github.com/ukbodypilot/NanoVNA-V2-DipStick).
It uses the same DipStick screens through the `DT_V2` build option in this repo,
so it follows DipStick's releases. It's an unofficial port: download it, and
report its bugs, there, not here.

## Features

- **Portrait, ports on top**, like a handheld analyzer. Big, smooth text
  (Atkinson Hyperlegible) that's easy to read at arm's length.
- **Calibration wizard**: an arrow points at PORT 1, then OPEN, SHORT, LOAD.
  If you attach the wrong part it tells you ("That reads like an OPEN").
  Calibrations are saved by range: HF all bands, VHF/UHF, LoRa/33cm, or one band.
- **Antenna Check**: large SWR at your target frequency with a star rating,
  the best SWR and where it is (flagged when the dip is past the sweep edge),
  impedance at the target, 2:1 bandwidth, SWR at both band edges, and a
  **lengthen / shorten** hint. **MODE** (tap it or push the jog) moves the
  target to the CW, digital, SSB, AM or FM part of the band plan for your
  ITU region (Settings → ITU region).
- **Band presets**: 160m to 23cm, LoRa 433/868/915, Airband, MURS, Marine,
  GMRS/FRS and CB. Each shows which saved calibration covers it.
- **Band ▲ / ▼**: the arrow keys either side of BAND in Antenna Check step to
  the next band (30m → 20m, 10m → 6m), no menus.
- **Charts**: SWR, Smith (with the 2:1 circle) and R + jX across the band, with
  a marker you move with the jog or a tap: frequency, SWR, impedance and
  return loss at the marker.
- **Cable Check**: coax length (feet or metres, from the coax type's velocity
  factor: pick a cable from the list, or type your own), loss on the band you're using, a loss table for every band from
  160m to 70cm plus LoRa 868 and 915 (with a LoRa calibration), also per
  100 ft / 100 m, and whether the far end is open or
  shorted, with the distance to a short.
- **Coax Test**: a cable's impedance (Z0), measured with the far end open and
  then shorted (Z0 = square root of Z open x Z short, so no length or VF
  needed). Enter the real length and it also works out the velocity factor;
  USE VF saves it as Cable Check's custom VF. Handy for unmarked coax and
  home-made transmission lines.
- **Multi-band scan**: best SWR and frequency in every band of a group, for
  multiband antennas, each with a 0-5 star rating.
- **Tune Mode**: one frequency, live. Big SWR with a star rating, impedance, series L or C, return
  loss, |Z|, phase and Q, and an SWR meter with a best-seen mark, for adjusting a tuner, a whip or
  a matching network. Jog or the - / + keys move the frequency, or press FREQ
  to type one in (e.g. 14.074 MHz).
- **SD card backup** (H4 hardware 4.3 and later): Settings > Back up to SD saves
  every calibration to the card's `DIPSTICK` folder; Restore from SD brings them
  back. With nothing calibrated, DipStick loads them from the card on first start.
- **Saved Results**: SAVE a reading in Antenna Check (the newest 10 are kept),
  then COMPARE draws it under a live sweep of the same band: before and after
  a trim, a storm or a new feedline.
- **Starter calibrations built in** (HF, VHF/UHF, LoRa/33cm), so a freshly
  flashed H4 measures straight away. They are approximate and say STARTER;
  calibrating a range with your own kit replaces its starter. (Before DT-1.03
  they had OPEN and SHORT swapped; see the changelog. Always do your own.)
- **Help pages**: tap a screen title with a **?** for what the screen does.
- **75 Ω reference** (Settings) for TV coax and 75 Ω antennas.
- Powers up on the **last band you used**.
- **Five themes**: DT (black and yellow), Night red, Daylight, Phosphor green,
  Colorblind-safe. Plus brightness, screen orientation, jog direction, touch
  calibration, generator chip and firmware update mode in Settings.
- **English or Slovak** (Settings → Language / Jazyk) on the H4, the F V2, the F V3
  and the LiteVNA 64.
- Warns when nothing is connected, when the response is flat (dummy load or
  lossy coax), and when there is no calibration.
- A small easter egg, hidden on the About screen.

## Install

Hardware: **NanoVNA-H4** (STM32F303, 4" screen). For the 2.8" NanoVNA-H, see
*DipStick Lite* above.

Flashing can't damage an H4: the update (DFU) mode is built into the chip and
can't be erased, so a flash that goes wrong is always recoverable (see
*If it won't start* below). DipStick is a test release and, like any
third-party firmware, you install it **at your own risk**.

**Before you start**

1. Download `NanoVNA-H4_DT-x.y.bin` from [Releases](../../releases). Check its
   SHA-256 against the one on the release page, and make sure it is the **H4**
   file (the NanoVNA-H file gives an H4 a blank screen).
2. Charge the H4 and use a good USB data cable. Don't unplug it while flashing.
   Not sure the cable carries data? Plug the unit in while it is running
   normally and look for a new serial port. Nothing new means a charge-only cable.
   - Windows: a new COM port in Device Manager → Ports.
   - Mac: `ls /dev/cu.usbmodem*`
   - Linux: `ls /dev/ttyACM*`
3. Put the H4 in update (DFU) mode. The screen stays dark.
   - From DipStick: Settings → Firmware update (press twice).
   - From the stock firmware, for a first install: CONFIG → EXPERT SETTINGS →
     DFU → RESET AND ENTER DFU.
   - Or hold the jog button in while switching on.

**Choose a flashing tool**

| | dfu-util | STM32CubeProgrammer |
|---|---|---|
| Runs on | Linux, Mac, Windows | Windows, Mac, Linux |
| Works on | every H4 | only H4s that show **256 KB** (see step 2) |
| How | three commands | point and click |

Not sure? Use dfu-util: it works on every H4, and you don't need to know
whether yours is a 128 KB or a 256 KB unit.

**dfu-util**

1. Install it:
   - **Linux**: `sudo apt install dfu-util` (Debian, Ubuntu, Raspberry Pi OS),
     `sudo dnf install dfu-util` (Fedora) or `sudo pacman -S dfu-util` (Arch).
   - **Mac**: `brew install dfu-util`.
   - **Windows**: unpack the
     [dfu-util binaries](https://dfu-util.sourceforge.net/releases/dfu-util-0.11-binaries.tar.xz)
     (7-Zip opens `.tar.xz`) and run the commands below in its `win64` folder.
2. With the H4 in update mode, check that dfu-util sees it:
   ```
   dfu-util -l
   ```
   It should list a device `[0483:df11]`. If it doesn't:
   - **Linux**: if it lists the device but can't open it (`LIBUSB_ERROR_ACCESS`
     or a permission error), put `sudo` in front of this command and the two
     below.
   - **Windows**: install the WinUSB driver for "STM32 BOOTLOADER" with
     [Zadig](https://zadig.akeo.ie/), then try again.
   - **Any system**: check the cable carries data and the screen is dark
     (update mode).
3. Back up (firmware, settings and calibrations):
   ```
   dfu-util -d 0483:df11 -a 0 -s 0x08000000:262144 -U h4-backup.bin
   ```
4. Flash:
   ```
   dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D NanoVNA-H4_DT-x.y.bin
   ```

**STM32CubeProgrammer** (free from ST)

1. Choose **USB**, then **Connect**.
2. Look at **Target information → NVM size**:
   - **256 KB**: carry on below.
   - **128 KB**: stop here and use dfu-util instead. CubeProgrammer won't write
     DipStick on these (*"Operation exceeds memory limits"*), and may not back
     up your calibrations either. See *128 KB units* below.
3. **Back up**: on the Device memory tab, address `0x08000000`, size `0x40000`
   (256 KB), **Read**, then **Save as** `h4-backup.bin`.
4. **Erasing & Programming**: the `.bin`, start address `0x08000000`,
   **Start Programming**. Leave "Full chip erase" unticked (it wipes your
   calibrations), and never change the **Option bytes** (that can lock the chip).

**After flashing**: switch it off and on. Check Settings → Generator chip
matches your H4's oscillator chip; updates can reset it. Most new units are
MS5351; hardware version **4.4_ZK** (on the back label) is **SWC5351**.

### 128 KB units

The H4's chip comes in a 128 KB and a 256 KB version made from the same silicon;
ST only guarantees the first 128 KB on the cheaper one. Every H4 build, stock
NanoVNA-D included, uses the full 256 KB (settings and calibrations live at the
top of it), so these units already rely on that memory, and they normally work.
STM32CubeProgrammer shows which one you have, and it is the only tool that
cares: dfu-util flashes both the same way, so with dfu-util you don't need to know.
DipStick has been tested on 256 KB units; on a unit that reports 128 KB it is
**at your own risk**. One 128 KB unit has been reported to lose its
calibrations when switched off (issue #34): DipStick checks every save, and
tells you on the Calibrated screen when the flash did not keep it. If yours
does this, please add your hardware version to that issue.

### If it won't start

Hold the jog button in while switching it on: the screen stays dark and the H4
is in update mode. Flash your backup (`h4-backup.bin`, the same way you flash
DipStick), DipStick again, or the H4 file from
[NanoVNA-D releases](https://github.com/DiSlord/NanoVNA-D/releases).

### Do I need to load calibrations?

No: you can measure straight away. What you start with depends on what was
already there:

| Your H4 before installing | What DipStick does on first start | Shown as |
|---|---|---|
| Already running DipStick 0.8 or later | Keeps your calibrations | your ranges |
| Stock firmware or DipStick 0.6, with a calibration saved (most new H4s ship with one) | Imports it once | **IMPORTED** |
| An SD card with a `DIPSTICK` folder of `.CAL` files in it | Loads them, if nothing else was found | **FROM SD** |
| Any range still without one (HF, VHF/UHF, LoRa/33cm) | Uses the built-in starter for it | **STARTER** |

Bands outside those ranges (23cm) show **NO CAL** until you calibrate them:
that is normal, not a fault. Press **CAL** on the band (or Main menu →
Calibrate) and follow the arrow: OPEN, SHORT, LOAD with the kit that came with
the H4. About a minute per range, and every band in the range is then ready.

STARTER, IMPORTED and FROM SD calibrations come from another unit (or the
factory's full-range one): they work, but are rough. For the best readings, calibrate each range
you use with your own kit and cables. Then **Settings → Back up to SD** keeps a
copy on the card.

Keep your calibrations when flashing: use the `dfu-util` command above as it
is, or don't tick "Full chip erase" in STM32CubeProgrammer.

To go back to stock, flash your backup or the H4 file from
[NanoVNA-D releases](https://github.com/DiSlord/NanoVNA-D/releases).

**What's different from stock in the H4 build:** from DT-1.0 there is no
Classic Mode: the NanoVNA-D graph screens, menus and keypads are not built, and
DipStick draws everything (that freed about 30 KB for the features above).
Sweeps go up to 201 points instead of 401 (plenty for antennas; Multi-band Scan
uses 51 per band, Tune Mode one frequency), and the serial
console on the internal header pins is off. USB is unchanged, so PC programs
like NanoVNA-Saver and NanoVNA-App connect as usual and can still drive full
sweeps. For the stock screens or 401-point lab work, flash stock NanoVNA-D.

## Quick start

1. **Main menu → Calibrate → HF all bands.** Follow the arrow: OPEN, SHORT,
   LOAD on PORT 1 (top right with the ports facing up). About a minute, once.
   (You can skip this at first: the STARTER calibration gives rough readings.)
2. **Antenna Check → BAND → HF → 20m.** Read the big number. The ▲ / ▼ keys
   either side of BAND step to the next band.
3. Turn the jog to move the target frequency, follow the SHORTEN / LENGTHEN
   hint, sweep again.

Calibrate at the point where your antenna connects (the end of your cable or
adapter). Redo it when you change cables or adapters.

## Controls

| | Jog up / down | Jog press | Jog long press |
|---|---|---|---|
| Lists | move selection | open | back |
| Antenna Check | move target frequency | main menu | main menu |
| Tune Mode | move frequency | next step size | main menu |
| Frequency pad | | enter as MHz | back to Tune Mode |
| Charts | move marker | next chart | main menu |
| Cable Check | coax type | measure | main menu |
| Help pages | | back | back |

Hold the jog up or down to keep moving; the longer you hold, the faster it
goes. The soft keys along the bottom and the list rows also work by touch. In
Antenna Check, tap the TARGET row to put the target back at the band center;
on a chart, tap to put the marker there. Tap a title with a **?** for help.
(Holding the jog *in* at power-on enters DFU update mode on the H4.)

## Building

```
git clone --recurse-submodules https://github.com/hamradiodude/<this-repo>.git
cd <this-repo>
make TARGET=F303          # build/H4.bin  (DipStick, NanoVNA-H4)
make TARGET=F072          # build/H.bin   (DipStick Lite, 2.8" NanoVNA-H)
```
Needs `arm-none-eabi-gcc` (tested with 13.2). Run `make clean` between the two
targets.

### Source map

| File | What it does |
|---|---|
| `vna_modules/dt_ui.c` | Portrait interface: navigation, jog/touch input, calibration wizard, multi-band scan, Cable Check, help |
| `vna_modules/dt_screens.c` | Draws each screen from a plain data model; themes |
| `vna_modules/dt_gfx.c` | Display list rendered in strips, anti-aliased text |
| `vna_modules/dt_analyzer.c` | SWR dip analysis, cable length / loss, 75 Ω reference, band presets, saved-calibration lookup |
| `vna_modules/dt_plot.c` | What the H4 build keeps of `plot.c` (DipStick draws every screen) |
| `vna_modules/dt_starter.c` | Built-in starter calibrations (generated data) |
| `vna_modules/dt_fonts.c` | Generated font bitmaps (see `tools/dtfont.py`, `vna_modules/FONTS-LICENSE.md`) |
| `vna_modules/dt_tools.c` | The LiteVNA's extra tools under Advanced (matching, stub, choke, dip meter, coil / capacitor, filter / loss) |
| `vna_modules/dt_fonts_sk.c` | The Slovak letters for those fonts (generated by `tools/dtfont_sk.py`; the F V2's 1.5 size is `NANOVNA_F_V2/dt_fonts_sk_x15.c`) |
| `vna_modules/dtl_ui.c` | DipStick Lite (NanoVNA-H): every screen, drawn with the stock LCD text and fill functions |
| `LITEVNA_64/` | The LiteVNA 64 port: board, signal and receiver code from AetherVNA, under the same screens |
| `tools/sim/dt_sim.c` | PC simulator: runs the real UI and analyzer code against a simulated antenna, cal parts, jog, touch and LCD |

### Testing on a PC

```
cd tools/sim
gcc -O1 -w -I../.. -I../../vna_modules -o dt_sim dt_sim.c ../../vna_modules/dt_screens.c \
    ../../vna_modules/dt_gfx.c ../../vna_modules/dt_fonts.c -lm
mkdir -p out && ./dt_sim
```
It walks every screen and path (calibration with wrong parts, bands, multi-band
scan, charts, a simulated coax for Cable Check, settings, help) and saves
screenshots to `out/`.

DipStick Lite has its own simulator, which also checks that a sweep redraws the
screen in place without blanking it:
```
cd tools/sim
gcc -O1 -w -o dtl_sim dtl_sim.c -lm
mkdir -p out_lite && ./dtl_sim
```

## Credits and licenses

- Firmware: GPL v3 or later, same as NanoVNA-D. See the source headers.
- NanoVNA-D by DiSlord; original NanoVNA by edy555 (ttrftech).
- Power-on band and CB / 23cm presets: ideas from
  [NanoAnalyzer](https://github.com/pcpackrat/NanoAnalyzer) by pcpackrat.

### Contributors

Thank you to everyone who has tested, reported and built DipStick:

- **whelgeson**: the coax list and custom velocity factor in Cable Check
  (PR #8), the dfu-util fix for "Operation exceeds memory limits" (issue #7), and
  Antenna Check MODE targets with ITU region band plans (PR #12).
- **qetuo**: testing and issue reports (band arrows into uncalibrated bands,
  button outlines on the dark themes, SWR at target as the main reading,
  23cm calibration check) and generator chip research (PR #6).
- **Mesh Dealer Dave** (MeshedUpMeshHead): reporting the 128 KB flashing
  problem with a clear log (issue #7).
- **k2ece** and **ensjens**: reporting the upside-down touchscreen (issue #5).
- **Kalib-KN4V**: reporting the upside-down screen on ST7789 NanoVNA-Hs (issue #9).
- **coreymckay4433** (YouTube): the idea for Coax Test (impedance and velocity
  factor of a cable).
- **ukbodypilot**: the NanoVNA V2_2 port and the `DT_V2` build option (PR #14).

Want to help? See [CONTRIBUTING.md](CONTRIBUTING.md).

### Supporters

DipStick is free. Thanks to everyone who supports the channel on
[Buy Me a Coffee](https://buymeacoffee.com/hamradiodude): you keep projects
like this going.

### Licenses and sources

- Text: Atkinson Hyperlegible by the Braille Institute (SIL Open Font
  License 1.1), converted to bitmaps; Ohm sign from DejaVu Sans. See
  `vna_modules/FONTS-LICENSE.md`.
- Original NanoVNA-D README: [doc/README-NanoVNA-D.md](doc/README-NanoVNA-D.md).

Not affiliated with RigExpert or any analyzer maker. Use at your own risk;
the NanoVNA puts out a very low-power signal and is not for transmitter power.

**Dude Tested** · 73
