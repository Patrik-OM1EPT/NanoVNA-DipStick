# DipStick for the LiteVNA 64 (experimental)

DipStick as its own firmware for Zeenko's **LiteVNA 64** (4" touch screen,
50 kHz to 6.3 GHz). The screens and the analyzer are the same source files the
NanoVNA-H4 build uses (`vna_modules/dt_*.c`), at the H4's size: the LiteVNA's
480 x 320 panel, turned upright.

The LiteVNA ships with closed firmware. This port stands on
[AetherVNA](https://github.com/aethersdr/AetherVNA), an open, clean-room
firmware for the LiteVNA 64 by the AetherSDR project (GPL v3 or later). Its
probe firmware worked out the board: the pins, the synthesizers, the receiver
and how to sample it. The signal and receiver code (`rf.c`) and most of the
board code (`hw.c`) come from AetherVNA. DipStick adds its screens,
calibration, storage and controls on top, the way the NanoVNA-F V2 port does.

**Status: experimental; V0.5 has run on one unit so far, with no problems
found.** USB has not been tried on a unit yet. The measurement code is
AetherVNA's, from its own unit (hardware revision 2: AT32F403A, MS5351M, two
MAX2871). The current build is **V0.5**.

Working, by design: Antenna Check, Multi-band Scan, Tune Mode, Cable Check,
Coax Test, the charts, the open / short / load calibration wizard, saved
results, settings, firmware update mode, and the tools below.

## Tools (LiteVNA only)

The LiteVNA has room the other models don't, so it has six more tools under
**Advanced**. Each one measures live: change something and the screen follows.

| Tool | What you connect | What it tells you |
|---|---|---|
| **Matching** | the antenna | the coil and capacitor (an L-network) that bring it to 1:1 at one frequency, drawn as a picture: which part goes in line, which goes to ground, and on which side. It starts at the Antenna Check target. The jog or OTHER shows the other ways to do it; a low-pass one comes first, as it also cuts harmonics |
| **Cut a Stub** | a piece of coax, far end open or shorted | how long to cut a 1/4 or 1/2 wave piece for a frequency, from the coax's velocity factor (the coax chosen in Cable Check). Then where the piece resonates now, and how much more to cut off, until it says ON FREQUENCY |
| **Choke Test** | a common-mode choke, from the centre pin to the shell | its impedance on every HF band: over 1 kΩ good, 500 Ω OK, less weak. Needs the HF calibration |
| **Dip Meter** | a small wire loop, held near a trap or tuned circuit | the circuit's resonant frequency, the dip's depth and a rough Q. ZOOM looks closer. Works with no calibration too |
| **Coil / Capacitor** | the part, straight across the port | a coil's µH or a capacitor's pF at the frequency shown, and its Q. If the part is too small or too large to read there, it says which way to change the frequency |
| **Filter / Loss** (from V0.5) | a filter, cable or attenuator from PORT 1 to **PORT 2** | how much signal it loses (or an amplifier gains) at the marker, the least loss and where, the −3 dB width, and the input SWR, on a chart over a calibration range. ZOOM looks closer around the marker |

### Port 2: Filter / Loss (from V0.5)

The signal always leaves by PORT 1; PORT 2 only listens. To measure through a part:

1. Calibrate the range as usual (OPEN, SHORT, LOAD on PORT 1).
2. Open **Advanced → Filter / Loss**. RANGE picks the calibration range.
3. Join the two cables you'll measure with, using a barrel, and press **THRU**.
   It's kept with that range's calibration; calibrating the range again drops it,
   because it depends on the new one, and the tool asks for it again.
4. Put the part where the barrel was.

The correction is AetherVNA's "enhanced response": the THRU also measures how
well PORT 2 is matched, as PORT 1 sees it, so the mismatch at PORT 1's end
comes out. Not corrected: leakage between the ports (no isolation step), so
readings far down a filter's stop band, past about 50 dB, are rough; and
PORT 2's own match against a part that is badly matched on its output side
(at −20 dB on PORT 2 and −10 dB on the part, up to 0.28 dB). Port 2 is
measured only while this tool is on screen, so the other screens keep their
speed.

Each has a help page: tap its title.

## USB: PC programs (from V0.3)

Plugged into a computer, the unit shows up as a serial port (COM port on
Windows, `/dev/ttyACM0` on Linux), the same kind every NanoVNA firmware uses
(USB ID 0483:5740). Windows 10 and later need no driver. **NanoVNA-Saver** and
**NanoVNA-App** connect to it as a NanoVNA: they can read sweeps, show them
and **save them as Touchstone files** (`.s1p`) for other programs or a forum
post. The screen goes on as usual while a PC is connected.

- S11 and S21 (from V0.5; S21 read 0 before). S21 is corrected when the
  calibration used has a THRU (made in Filter / Loss), otherwise it is the raw
  ratio, as on other NanoVNAs; `cal` says which. Port 2 is measured only when
  the PC asks for S21 (a plain `scan`, or `data 1`), as it takes a third longer.
- 50 kHz to 6.3 GHz, up to 401 points a sweep.
- The PC's sweeps use the calibration on the screen if it covers their range,
  otherwise the saved one that covers it most closely, otherwise none: calibrate
  on the unit first, over the range you'll sweep from the PC.
- In a terminal (115200 baud, any settings work), the commands are `help`,
  `info`, `version`, `sweep`, `scan`, `frequencies`, `data`, `cal` (which
  calibration a sweep uses), and `reset` (`reset dfu` starts Zeenko's update
  mode, so the unit can be updated without the jog).

Not yet: brightness control (the backlight is full on), the microSD slot,
full two-port correction (S12 and S22 would need the part turned round).

## Installing, and going back

DipStick goes in through Zeenko's own bootloader, the same way as a stock
LiteVNA firmware update. The bootloader is never written, so the stock
firmware can always go back on.

**Before you start:** download Zeenko's latest firmware file for the LiteVNA
64 and keep it somewhere safe. That file is your way back.

1. Put the LiteVNA in update mode: switch it on **holding the jog in**.
2. Load `LiteVNA64_DipStick-Vx.y.bin` with the program you use for Zeenko's
   firmware updates, exactly as you would load their file.
3. Switch the unit off and on. DipStick starts.

**To go back to the stock firmware**, do the same with Zeenko's file. From
DipStick, Settings → Firmware update (press twice) also puts the unit in
update mode.

If a computer ever shows a device called **AT32 Bootloader DFU**, that is the
processor's own loader, not Zeenko's. Do not flash through it: switch the unit
fully off (USB unplugged) and on again. AetherVNA found it can start when the
jog is held during a reset, so DipStick waits for the jog to be let go before
it restarts into update mode.

DipStick keeps its settings and calibrations in the second half of the flash
(from `0x08080000`). It never writes the bootloader or the first half, where
the firmware itself lives.

**If DipStick hangs**, the watchdog restarts it after about 2 seconds. If it
hangs twice in a row, it hands over to Zeenko's update mode on its own, so a
bad build can always be replaced without opening the case.

## Using it

The LiteVNA's jog can be pushed in, but the push is not wired to anything the
firmware can read. So:

| Jog | Does |
|---|---|
| Click left or right | Move (one step a click) |
| Hold right (half a second) | Open: what the H4's push does, e.g. next MODE in Antenna Check |
| Hold left (half a second) | Back: what holding the H4's push does |

Holding does not repeat a move, as it does on the H4. Touch works everywhere:
tap rows and the keys along the bottom. Settings → Jog direction swaps left and
right, Settings → Screen turns the picture over.

Touch works from the first start with the mapping AetherVNA measured on its
unit. If taps land in the wrong place, use Settings → Touch calibration (three
crosses).

Nothing is calibrated out of the box: start with **Calibrate**. Calibration
takes a little longer than on the H4. Each point is measured at least twice, and below
100 MHz the signal source needs 6 ms to settle at each frequency.

### Range

50 kHz to 6.3 GHz, the whole range of the unit (from V0.4; 3 GHz before).
6.0-6.3 GHz is past the MAX2871's datasheet but tuned and read cleanly on
AetherVNA's unit.

- **Calibrate** has a fifth range, **3 to 6.3 GHz**.
- **Antenna Check** has a **Microwave** group: 13cm, Wi-Fi 2.4, Wi-Fi 5, 6cm
  and FPV 5.8 (band edges only, no mode presets).
- Above 3 GHz the receiver uses AetherVNA's gains (x3 to 5.3 GHz, x8 above).
  AetherVNA checked them with a thru on port 2; with an open or short on port
  1 above 1 GHz they are not yet checked, so watch for odd readings there.
- Readings are a little noisier up there (synthesizer phase noise): about
  0.01 dB at 3-5 GHz and 0.05 dB at 5-6.3 GHz sweep to sweep, by AetherVNA's
  measurements. Fine for SWR; a short cable and a good calibration matter
  more at these frequencies than anything else.
- Frequencies are 64-bit numbers in this build only (32 bits stop at 4.29
  GHz); the other models' builds are unchanged.

## Trying it on your unit

V0.5 has run on one unit. More reports help, especially from other hardware
revisions; please open an issue with what you saw. Most useful:

- Does the start screen read **DipStick** the right way round? Upside down
  is fixed by Settings → Screen. A **mirrored** picture is a bug: please say so.
- Do taps land where you touch?
- Clicking the jog right: does the highlight move **down** the list? If not,
  Settings → Jog direction fixes it, but please report it.
- After calibrating HF ALL, what does Antenna Check show with the **50 ohm
  load** fitted (SWR, R and X)? And with an antenna you know, against the stock
  firmware or another analyzer?
- Do the start screen or the menus show any red warnings?
- The tools: does **Coil / Capacitor** read a part you know the value of? Does
  **Matching** with the 50 ohm load fitted say nothing is needed?
- USB (not yet tried on any unit): does a COM port appear when it's plugged in? Does NanoVNA-Saver connect
  and show the same SWR as the screen? If the port doesn't appear, Device
  Manager's error for it (or `dmesg` on Linux) helps.
- Above 3 GHz: after calibrating 3 to 6.3 GHz, what does Antenna Check show
  with the 50 ohm load, and with a 5.8 GHz antenna you know?
- Port 2: after the THRU in Filter / Loss, does the barrel read 0.0 dB across
  the range? A known attenuator (10 dB, say), or a cable whose loss you know?
  With the two ports left open, how far down does it read (the leakage)?

## Building

Needs only `arm-none-eabi-gcc` (with newlib-nano):

    make -C LITEVNA_64          # build/LiteVNA64_DipStick-<version>.bin
    make -C LITEVNA_64 test     # the jog gestures, the USB shell and the error correction, on this PC

The simulator runs the shared screens as this build draws them:

    cd tools/sim
    gcc -O1 -w -DDT_V2 -DDT_LITEVNA -I../.. -I../../vna_modules -o dt_sim_lv dt_sim.c \
        ../../vna_modules/dt_screens.c ../../vna_modules/dt_gfx.c ../../vna_modules/dt_fonts.c -lm
    mkdir -p out && ./dt_sim_lv

| File | What it is |
|---|---|
| `dipstick.c` | The firmware under the screens: sweeps, one-port calibration, storage, jog, touch. It supplies the NanoVNA-D names `dt_ui.c` and `dt_analyzer.c` are written against (after `NANOVNA_F_V2/dipstick.c`) |
| `hw.c` | Board support: start-up, clock, watchdog, pins, screen, touch, battery, flash (mostly from AetherVNA) |
| `rf.c` | Signal source and receiver: MS5351M and MAX2871 tuning, coherent sampling (from AetherVNA) |
| `jog.h` | What clicks and holds of the jog mean; `jog_test.c` checks it |
| `usb.c` | USB serial port (CDC-ACM), polled (from AetherVNA) |
| `shell.c` | The NanoVNA shell commands PC programs use; `usb_test.c` plays NanoVNA-Saver against `usb.c` and it, including enumeration |

No interrupts and no RTOS: one loop sweeps, reads the jog and touch, and draws.
USB is polled from it, between sweep points and while the screen is drawn, and
a command from the PC runs between two of the screen's sweep points.

## Hardware notes

All from AetherVNA's notes (its `NOTES.md` has the measurements behind them),
for its LiteVNA 64, hardware revision 2.

| Part | What it is |
|---|---|
| Processor | Artery AT32F403ACGT7 (Cortex-M4F, 1 MB flash in two banks, 96 KB RAM), run at 48 MHz from the 24 MHz TCXO so sampling is locked to the synthesizers |
| Screen | 480 x 320, SPI (ST7796S / ILI9488 type), write only |
| Touch | HR2046 (TSC2046 type), on the screen's SPI; also reads the battery |
| Source below 100 MHz | MS5351M (I2C, 0x60): stimulus on CLK2, LO 12 kHz above on CLK0 |
| Source from 100 MHz | Two MAX2871: stimulus and LO, 12 kHz apart |
| Receiver | One mixer, switched between the reference path and the ports; 12 kHz IF sampled by the processor's ADC at 24 MHz / 41 |
| Flash | Zeenko's bootloader `0x08000000`-`0x08003FFF`, firmware from `0x08004000` |

| Signal | Pin |
|---|---|
| Receiver IF (ADC channel 0) | PA0 |
| MAX2871 clock / data, LE stimulus / LO | PA2 / PA3, PA1 / PA4 |
| Backlight (high = on) | PA5 |
| Stimulus to reference path / port 1 | PA6 high / low |
| Receiver: port 1 or reference / port 2 | PA7 low / high |
| Source: MS5351M / MAX2871 | PA8 low / high |
| Screen select, data/command | PA15, PB6 |
| SPI1 clock / MISO / MOSI (remapped) | PB3 / PB4 / PB5 |
| Touch select, pen down | PB7, PB8 |
| microSD select (not used, held high) | PB9 |
| MS5351M I2C clock / data | PB10 / PB11 |
| Jog left (ADC channel 9, pulled to 0 V) / right (low) | PB1 / PB13 |
| IF gain | PB14, PB15 |

GPL v3 or later, same as NanoVNA-D and AetherVNA.
