# Dude Tested firmware changelog

## DipStick for the LiteVNA 64, V0.5 (experimental)
- **First version run on a real unit**: works, no problems found. Not yet tried on a
  unit: USB. (The microSD slot is not used by DipStick.)
- **Port 2 (S21)**: a new tool under Advanced, **Filter / Loss** (Slovak: Filter / útlm),
  measures through a filter, cable or attenuator from PORT 1 to PORT 2: loss (or gain) at
  the marker, the least loss and where, the −3 dB width and the input SWR, on a chart over
  a calibration range, with ZOOM around the marker.
- **THRU**: pressed in that tool with the two cables joined by a barrel. It's saved with
  the range's calibration; calibrating that range again drops it (it depends on the new
  one). The correction is AetherVNA's enhanced response: port 2's match as port 1 sees it
  comes out. No isolation step, so readings far down a stop band are rough.
- Port 2 is measured only while Filter / Loss is on screen (or a PC asks for S21), so the
  other screens keep their speed. The capture is AetherVNA's three-segment one.
- **USB**: `data 1` and the scan mask's S21 now carry real readings, corrected when the
  calibration used has a THRU; `cal` says whether it has one.
- `make -C LITEVNA_64 test` also checks the error correction against a full one-path model:
  S11 and S21 exact for parts matched on their output side, and the leftover otherwise
  within the mismatch limit.

## DipStick for the LiteVNA 64, V0.4 (experimental, not yet run on a unit)
- **To 6.3 GHz**, the unit's whole range (3 GHz before). Frequencies are 64-bit in this
  build only; the H4, F V2, F V3 and Lite builds are unchanged (same sizes, and the H4's
  reference screens match pixel for pixel).
- Calibrate has a fifth range, **3 to 6.3 GHz** (a sixth calibration slot).
- Antenna Check and Multi-band Scan have a **Microwave** group: 13cm, Wi-Fi 2.4, Wi-Fi 5,
  6cm and FPV 5.8. BAND up / down steps among them.
- Above 3 GHz the receiver gain follows AetherVNA's table (x3 to 5.3 GHz, x8 above),
  checked there with a thru; with an open or short above 1 GHz it is not yet checked.
- Tune shows a series L or C under 10 nH / 10 pF with two decimals (GHz parts).
- USB: sweeps to 6.3 GHz too.
- Calibrations saved by V0.1-V0.3 are not read (their frequencies were 32-bit); nobody
  has run those on a unit, so nothing is lost.

## DipStick for the LiteVNA 64, V0.3 (experimental, not yet run on a unit)
- **USB**: the unit shows up on a computer as a serial port, the same kind every NanoVNA
  firmware uses (0483:5740; no driver needed on Windows 10 and later), and answers the
  NanoVNA shell commands PC programs use: `info`, `version`, `sweep`, `scan` (with the
  output mask), `frequencies`, `data`, plus `cal` and `reset` / `reset dfu`. NanoVNA-Saver
  and NanoVNA-App can read sweeps and save them as Touchstone files.
- Port 1 only (S21 reads 0), 50 kHz to 3 GHz (6.3 GHz from V0.4), up to 401 points. A PC sweep runs between
  the screen's own points, with the calibration that covers its range, so the screen goes
  on as it was.
- The driver is AetherVNA's, which has run on the LiteVNA 64, adapted: always clocked from
  the TCXO, and replies that nobody reads are dropped after 300 ms instead of stopping
  the screen.
- `make -C LITEVNA_64 test` now also plays NanoVNA-Saver against the driver and the shell
  on the PC: enumeration, finding the unit, every command, 401-point sweeps, flow control.

## DipStick for the LiteVNA 64, V0.2 (experimental, not yet run on a unit)
- **Five new tools under Advanced**, LiteVNA only (it has the room): each measures live.
  - **Matching**: the L-network (a coil and a capacitor) that brings an antenna to 1:1 at
    one frequency, drawn as a picture of where each part goes. Starts at the Antenna Check
    target; the jog or OTHER steps through the other ways, a low-pass one first.
  - **Cut a Stub**: how long to cut a 1/4 or 1/2 wave piece of coax (far end open or
    shorted), from the coax chosen in Cable Check. Connect the piece and it shows where it
    resonates and how much more to cut off, until ON FREQUENCY.
  - **Choke Test**: a common-mode choke's impedance on every HF band, rated good (over
    1 kΩ), OK (500 Ω) or weak, with a chart.
  - **Dip Meter**: a small loop on PORT 1 finds the resonance of a trap or tuned circuit
    nearby: frequency, depth and a rough Q. ZOOM looks closer.
  - **Coil / Capacitor**: L or C at a frequency you pick, with Q, and which way to change
    the frequency when a part is too small or too large to read there.
- The start-up, update-mode, error and touch calibration screens are in Slovak too.
- The start screen is drawn the way Settings → Screen says, not always the default way up.
- The simulator checks each tool on a simulated part (a choke, a coax stub, a tuned
  circuit near a loop, a coil, a capacitor, low and high impedance antennas): every
  L-network it offers brings the antenna to SWR under 1.05.
- Not yet: USB (in V0.3), and the microSD slot.

## Slovak language (H4, F V2, F V3, LiteVNA 64; not yet in a release)
- **Settings → Language / Jazyk** switches every DipStick screen between English and
  Slovak (slovenčina): menus, keys, notes, warnings and the help pages. It is the first
  row of Settings, named in both languages so it can be found from either one, and it
  takes effect at once. Units already set up stay in English until it is changed.
- The Slovak is kept plain: short everyday words and polite instructions ("Pripojte",
  "Stlačte"). SWR, MHz and PORT 1 stay as they are, and so do OPEN, SHORT and LOAD,
  because that is what the calibration parts say on them.
- The letters with accents come from the same font as the rest (Atkinson Hyperlegible),
  so they read the same. ĺ and Ĺ, which that font lacks, are put together from l and
  the accent of á.
- Still in English: the touch calibration screen, and on the F V2 the start-up,
  update-mode and error screens (the LiteVNA 64 has them in Slovak from V0.2). DipStick Lite (2.8" H) stays English: it has
  no room and draws with the H's own font.
- The simulator now goes through every screen in every state in both languages and fails
  if any text runs into other text or off the screen, or if a letter is missing from the
  fonts. The H4 run saves the Slovak screens to look over (`out/*_sk_*.ppm`).
- Settings has 13 rows on the H4 now; the list is drawn a little tighter to fit.

## DipStick for the LiteVNA 64, V0.1 (experimental, not yet run on a unit)
- A first build for Zeenko's LiteVNA 64: `LiteVNA64_DipStick-V0.1.bin`, from
  the new `LITEVNA_64/` folder (`make -C LITEVNA_64`). It installs through
  Zeenko's own bootloader, which it never writes, so the stock firmware can
  always go back on.
- Built on [AetherVNA](https://github.com/aethersdr/AetherVNA), the AetherSDR
  project's open firmware for the LiteVNA 64 (GPL v3 or later). Its probe
  firmware mapped the board, and its synthesizer, receiver and board code is
  used here; DipStick's screens, calibration and storage sit on top, as on the
  NanoVNA-F V2. AetherVNA was pointed out by FortWorthMadScientist (issue #25).
- The jog's push can't be read by the firmware, so on this unit a click left or
  right moves, **holding right opens** and **holding left goes back**. Touch
  works everywhere, and Settings → Touch calibration redoes the touch mapping.
- Reflection (port 1) only, 50 kHz to 3 GHz for now, with the same four
  calibration ranges as the V2_2 build (HF, VHF/UHF, LoRa/33cm, 1 to 3 GHz).
  No USB, brightness or microSD yet.
- A watchdog restarts a hung unit, and two hangs in a row hand over to
  Zeenko's update mode, so a bad build can always be replaced.
- Checked so far: it builds, the simulator runs the screens as this build draws
  them, and a PC test checks the jog gestures. Nobody has run it on a LiteVNA
  yet.

## DT-1.14 (4" NanoVNA-H4, experimental)
- **The main menu is shorter.** It had grown to 11 entries. It now has 8:
  Antenna Check, Multi-band Scan, Tune Mode, Cable Check, Saved Results,
  Calibrate, Settings and Advanced. The SWR, Smith and R + jX charts and Coax
  Test moved under **Advanced**, one press further away. Hold the push in a
  chart or in Coax Test to return to Advanced, and again for the main menu.
  New technical screens will go under Advanced, so the first screen stays
  short.
- The help line under the main menu shows again. With 11 rows there was no
  room for it. Each entry also has the right line: a missing Coax Test line
  had shifted the ones after it (found and fixed by tanganyika).
- **Fixed: the wrong-part check during calibration could reject a correct
  kit** on a unit with a weak signal near 1 GHz (issue #72, found and measured
  by NickLD on a 2.8" H; the H4 uses the same rule). The SHORT step now warns
  only when the parts are clearly wrong. Where it is not clear, the LOAD step
  settles it: a LOAD that reads the same as the OPEN step did shows "OPEN and
  LOAD match" and offers REDO OPEN. On some units, on the 800 to 1000 MHz
  range, a LOAD at the OPEN step is caught one step later than in DT-1.13.
- **Fixed: the `capture` command over USB could hang the unit** when it
  arrived while a live screen was drawing (issue #80, reported on Lite by
  raveofthewaves; the H4 has the same code). Found by reading the code; not
  yet confirmed on hardware.
- ITU Region 1: 60m now spans the UK allocation, 5.2585 to 5.4065 MHz, which
  also covers the 5.3515 to 5.3665 MHz most of Region 1 has (by tanganyika).
  Regions 2 and 3 are unchanged.
- Experimental: not yet run on a real H4. DT-1.13 stays the tested version
  until this one is confirmed.

## DipStick Lite 0.13 (2.8" NanoVNA-H, experimental)
- **Fixed: on a unit with a weak signal near 1 GHz, the LoRa/33cm range could
  not be calibrated** (issue #72, found and measured by NickLD). The wrong-part
  check added in 0.12 expects a correct OPEN and SHORT to read close to equal
  and opposite. On his unit they are further apart than the limit allowed, so
  the SHORT step always said "The OPEN step read a LOAD", and that warning had
  no IGNORE key. The SHORT step now warns only when the parts are clearly
  wrong. Where it is not clear, the LOAD step settles it: if the LOAD reads
  the same as the OPEN step did, the screen says "OPEN and LOAD read alike"
  and offers REDO.
- Every calibration warning now has IGNORE, so a warning can never block a
  range.
- On some units, on the 800 to 1000 MHz range, a LOAD fitted at the OPEN step
  is now caught at the LOAD step, one step later than in 0.12.
- **Fixed: the `capture` command over USB could hang the unit** when it
  arrived while a live screen was drawing (issue #80, reported by
  raveofthewaves). The command now waits for the drawing to finish. The cause
  was found by reading the code; the fix has not yet been confirmed on the
  unit that showed the hang.
- ITU Region 1: 60m now spans the UK allocation, 5.2585 to 5.4065 MHz, which
  also covers the 5.3515 to 5.3665 MHz most of Region 1 has (by tanganyika).
  Regions 2 and 3 are unchanged. Lite shares its band table with the H4, so
  this came in with 0.13.
- NickLD's readings are in the simulator tests as a second real unit, next to
  the one measured for 0.12.
- The Smith chart file is rebuilt with the same fixes:
  `NanoVNA-H_DipStick-Lite-0.13-smith-experimental.bin`.
- **A test release: neither file has run on a real unit yet.** Both pass the
  simulator, including the readings from the unit in issue #72. 0.12 stays
  the tested version until 0.13 is confirmed on hardware.

## DipStick for the NanoVNA-F V2, V0.15 (experimental)
- **A shorter main menu, and a new Advanced menu**, as in DT-1.14 on the H4.
  The main menu now has 8 entries: Antenna Check, Multi-band Scan, Tune Mode,
  Cable Check, Saved Results, Calibrate, Settings and Advanced. The SWR, Smith
  and R + jX charts and Coax Test are under **Advanced**. Hold the middle key
  in a chart or in Coax Test to return to Advanced, and again for the main
  menu. More technical features will be added under Advanced in later
  versions.
- The help line under the main menu shows again; with 11 rows there was no
  room for it (the lines themselves were put right by tanganyika).
- New: your call sign on the main menu, by olibob. Put a text file called
  `callsign.txt` (up to 50 characters) on the drive `update.bin` goes on, and
  switch off and on. The stock firmware reads the same file. DipStick only
  reads the drive. The line sits just above the keys.
- **Fixed: the wrong-part check during calibration could reject a correct
  kit** on a unit with a weak signal near 1 GHz (issue #72, measured by NickLD
  on a 2.8" H; the F V2 uses the same rule). The SHORT step now warns only
  when the parts are clearly wrong. Where it is not clear, the LOAD step
  settles it, with "OPEN and LOAD match" and REDO OPEN.
- ITU Region 1: 60m now spans the UK allocation, 5.2585 to 5.4065 MHz (by
  tanganyika). Regions 2 and 3 are unchanged.
- The call sign was run on a Rev.C unit by olibob and on a Rev.D unit, in a
  test build before this one. **The V0.15 files themselves have not run on
  hardware yet.**
- The call sign is not on the H4 (its RAM is nearly full) or DipStick Lite
  (its flash is nearly full). Not on the F V3 yet: how its drive's chip is
  wired has not been checked.

## DipStick for the NanoVNA-F V3, V0.2 (experimental)
- **V0.1 has now run on a real V3**, tested by anribeson on one unit (Rev.B
  board, MAX-type synthesizers, screen ID 008000). The screen and touch work,
  it calibrates, it read antennas the tester knows well and a 50 ohm load correctly
  after calibrating, and going back to the stock firmware worked. Boards with
  LMX-type synthesizers are still untried.
- V0.2 has the same signal code as V0.1, with the changes in F V2 V0.15: the
  shorter main menu with Advanced, the calibration fix, the help line and the
  Region 1 60m range. No call sign line on the V3 yet.
- The file is now `NanoVNA-FV3_DipStick-V0.2.bin`, without "untested" in its
  name. **V0.2 itself has not run on a real unit yet.**
- The picture is 480 x 720 on a 480 x 800 panel, so about 5 mm at the top and
  at the bottom stays dark. That is by design, as on the F V2.

## DT-1.13 (4" NanoVNA-H4, experimental)

- **The wrong-part check during calibration now holds on every band.** Until now
  it judged by the size of the readings, and on the 800 to 1000 MHz range a LOAD
  fitted at the OPEN step was only just caught on the unit measured (by one point
  out of 201); other units would miss it. The check now looks at the shape: a real
  OPEN and SHORT read close to equal and opposite, and a real LOAD sits well away
  from both. The limits come from readings recorded on a real H4 (hardware 4.3_MS)
  on all three ranges, and those readings are now part of the simulator tests.
- A wrong OPEN is reported at the SHORT step, as "OPEN read like a LOAD". The OPEN
  step itself cannot be judged alone. The calibration screen's tip now says so.
- Antenna Check: "No dip: dummy load or lossy feedline?" now reads "NO DIP:
  Broadband antenna, dummy load or lossy coax." Broadband antennas with a lossy
  matching unit (the Comet CHA-250B type) really do read flat.
- The `info` command over USB adds a DipStick support link, and marks the existing
  donation line as NanoVNA-D's (DiSlord's).
- DT-1.12 was run on a real H4 (4.3_MS) before this: it installs, keeps
  calibrations, calibrates on all three ranges, and works over USB. On that
  unit all three Generator chip settings calibrated and measured correctly.

## DipStick for the NanoVNA-F V3, V0.1 (untested)

- A first build for SYSJOINT's NanoVNA-F V3: `NanoVNA-FV3_DipStick-V0.1-untested.bin`
  (`make -C NANOVNA_F_V2 V3=1`). **It has never run on a real V3.** It is the
  F V2 port with a new signal file, `rf_v3.c`, written from what the V3's stock
  firmware (App v0.6.0) sends to its chips: two Si5351s, and LMX2572-type or
  MAX2870-type synthesizers depending on the board.
- Checked in an emulator against the stock firmware: the same chip settings for
  370 frequencies and for start-up, on both board types. Not checked, because it
  needs a real unit: the screen, the touch panel, and whether a measurement works.
- 50 kHz to 3 GHz, port 1 only. Settings are kept after the program in flash.
- The two F V2 files are unchanged, byte for byte.

## DipStick for the NanoVNA-F V2, V0.14 (experimental)
- New: a build for Rev.C units, by olibob (pull request #47), in its own file:
  `NanoVNA-FV2-RevC_DipStick-V0.14.bin` (`make -C NANOVNA_F_V2 REVC=1`). Their
  processor has less memory, so the standard file stops at `Running APP...`.
  Rev.C also has other signal generator chips above 135 MHz. Tested by him on
  one Rev.C unit, with screen ID `008000`: against the stock firmware on the
  same unit it read SWR 1.07 where stock read 1.1.
- Which one do you have? Look at the stock firmware's About screen before
  installing: the Hardware line says `Rev.C` or `Rev.D`. The two files are
  not interchangeable.
- Rev.C keeps its settings and calibrations just after the firmware, where the
  stock file also reaches. So going from stock to DipStick, or back, loses
  them: redo the touch calibration and the calibrations. Updating DipStick
  keeps both.
- Rev.D: no change to how it works. The file differs from V0.13 only through
  the shared calibration code changed in DT-1.12 (which the F V2 already
  behaved like) and the version number.

## DT-1.12 (4" NanoVNA-H4, experimental)
- Fixed: the OPEN calibration step could warn "That reads like a LOAD" with an
  OPEN fitted, on a unit whose raw signal is small. This is the same fault
  Damien0505 found on the 2.8" H (issue #45): below 300 MHz the OPEN step
  compared the raw reading with a fixed number. The OPEN step is no longer
  judged on its own on any band: the SHORT step compares the two, and sends
  you back to OPEN if that step read a LOAD. No H4 has been reported with
  this fault; the check now works the same way on the H4, the H and the F V2.
- `info` over USB reports DT-1.12.

## DT-1.11 (4" NanoVNA-H4, experimental)
- Fixed: on the calibration screen, fitting the wrong part at the SHORT step
  wrote 4 bytes past the end of a text buffer (the "Step 2 needs the SHORT..."
  line is 67 characters and the buffer held 63). Found by raveofthewaves by
  running the simulators under AddressSanitizer (pull request #38).
- Fixed: screenshots taken over USB (the `capture` command, used by PC programs
  and VNA Mirror) came out scrambled, because the screen is drawn in portrait
  and was read in landscape. By ruchirguitar (pull request #40). Tested by him
  on the 2.8" H; not yet tried on an H4.
- Tests: the simulators now run under AddressSanitizer and UBSan in CI, and an
  out-of-bounds read in one test is fixed (raveofthewaves, pull request #38).
- `info` over USB reports DT-1.11.

## DipStick Lite 0.12 (2.8" NanoVNA-H, experimental)
- **The wrong-part check during calibration now holds on every range**, as on the
  H4 in DT-1.13. Lite judged by the size of the readings; on the 800 to 1000 MHz
  range a LOAD fitted at the OPEN step was caught on some runs and missed on
  others (41 of 101 points on a real H, where it needs more than half). It now
  looks at the shape: a real OPEN and SHORT read close to equal and opposite, and
  a real LOAD sits well away from both. Readings recorded on a real 2.8" H on all
  three ranges are in the simulator tests.
- Antenna Check: a flat reading now says "NO DIP" with "Broadband antenna, dummy
  load or lossy coax." under it.
- The `info` command over USB adds a DipStick support link.
- **A second, experimental file with a Smith chart:**
  `NanoVNA-H_DipStick-Lite-0.12-smith-experimental.bin` (`make TARGET=F072
  SMITH=1`). It leaves out SD card support, which Lite's screens never used, and
  that frees about 8 KB on a chip that had 3 KB left. Menu → Smith Chart shows
  the band's trace on the chart with the 50 ohm circle and the SWR 2:1 circle, a
  marker moved with the jog, and frequency, SWR and R ± jX at the marker. What
  it loses: the `sd_list`, `sd_read` and `sd_delete` console commands and
  running a `config.ini` from a card at power-on. If your H has a card slot,
  take the card out for this build.
- Tested on a real 2.8" H through the Smith file: it installs, keeps
  calibrations, calibrates, catches a LOAD at the OPEN step on the 800 to
  1000 MHz range, and the Smith chart reads correctly with a load, an open, a
  short and an antenna. The standard 0.12 file is the same code without the
  Smith screen and has not been run on hardware separately.

## DipStick Lite 0.11 (2.8" NanoVNA-H, experimental)
- Fixed: on some units the OPEN calibration step always warned "That reads
  like a LOAD", whatever was fitted (issue #45, found and traced by
  Damien0505). The OPEN step compared the raw reading with a fixed number, and
  the raw signal is about ten times smaller on some units than on others. The
  OPEN step is no longer judged on its own: the SHORT step compares the two,
  and sends you back to OPEN if that step read a LOAD.
- New: Menu → HF Overview. One sweep from 1.5 to 31 MHz with the SWR curve, the
  HF bands marked, and the best SWR in each of the 10 HF bands. ZOOM opens
  Antenna Check on the band at the marker. It uses the HF ALL calibration. For
  multiband antennas such as an EFHW (related to issue #27). By ruchirguitar
  (pull request #43).
- New: hold the jog to keep moving, as on the H4: the menu, the SWR Chart
  marker, Tune Mode and the Coax Test length. By ruchirguitar (pull request
  #41).
- New: Menu → Power on: start on the last band (as before, the default) or on
  the menu. By ruchirguitar (pull request #42).
- Fixed: on a list, a tap in the gap between the last row and the keys opened a
  row that was not on screen (at the top of the menu it reversed the jog), and
  that gap kept part of the previous screen. By ruchirguitar (pull request
  #39).
- Fixed: screenshots over USB (`capture`) came out scrambled (issue #26). By
  ruchirguitar (pull request #40).
- Changed: `info` over USB reports `Board: NanoVNA-H`, as the stock firmware
  does, so NanoVNA-Saver allows sweeps up to 1.5 GHz. It was `NanoVNA`, which
  NanoVNA-Saver limits to 300 MHz. By Specter242 (pull request #36).
- About 3 KB of flash is left on the H.

## DipStick for the NanoVNA-F V2, V0.13 (experimental)
- Fixed: the 4-byte text buffer overrun on the calibration wrong-part screen
  (see DT-1.11; the screens are shared).
- Everything else is as in V0.12.

## DT-1.10 (4" NanoVNA-H4, experimental)
- Fixed: PC programs such as NanoVNA-Saver connected but failed as soon as
  they asked for a sweep, scan or calibration, and the H4 froze until it was
  switched off (issue #29). The H4 build has no serial console, and the USB-only
  start-up path never set up the queue a PC command waits on. Found and fixed by
  Specter242 (pull request #35). DipStick Lite was not affected.
- `info` over USB reports DT-1.10.

## DipStick for the NanoVNA-F V2, V0.12 (experimental)
- New: other LCD panels. F V2 units are built with several different screens,
  told apart by a screen ID (the six digits after `LCD:` on the update screen).
  Until now DipStick only had the settings for `LCD:004000`, so units with
  another panel stayed blank or showed a broken picture (issues #30, #33).
  DipStick now reads the ID at start-up and sends the settings the stock
  firmware (v0.6.5) sends for that panel. Only `004000` has been tested on a
  real unit: please report how yours behaves.
- New: Settings → About shows the screen ID.
- Units with `LCD:008000` have two possible settings. Holding the right key at
  power-on selects the second one for that session.
- Nothing changes on `LCD:004000` units: the same settings are sent as before.

## DT-1.09 (2.8" and 4" NanoVNA-H4, test build)
- Fixed: Touch calibration started by tapping its Settings row took that same
  tap as its first point. "TOUCH UPPER LEFT" was gone before you could read
  it, and the routine then waited for one tap more than it asked for (issue
  #19, thanks dtpoirot-git). It now waits for your finger to lift first.
  Starting it with the jog push always worked. If taps have landed in the
  wrong place since you calibrated by tap, run Touch calibration once more.
- Fixed: in Settings, a tap on a row in the lower half of the list could act
  on the row above it (a tap on About armed Firmware update). The list has
  been drawn with tighter rows since DT-1.08 added a twelfth, and the tap code
  still used the old row height. The jog was not affected.
- Fixed: the Antenna Check help page split a word across two lines and its
  last section ran off the bottom. Cable Check's help is easier to read. The
  tests now open every help page and fail if any text does not fit.
- `info` over USB reports DT-1.09.

## DipStick Lite 0.10 (2.8" NanoVNA-H, test build)
- Fixed: Touch cal started by tapping its row took that tap as its first
  point, so only "TOUCH LOWER RIGHT" could be seen, more than once (issue #19,
  thanks dtpoirot-git). It now waits for your finger to lift first.
- Fixed: the touch calibration is now saved when it finishes. Before, it was
  lost at power-off unless another setting was changed afterwards.
- New: Menu → PC link (USB or serial port). This is the stock firmware's
  CONNECTION setting, which DipStick Lite kept but gave no way to see or
  change. A unit left on SERIAL answers nothing over USB, so PC programs and
  USB bridges cannot find it; it should read USB. (The H4 build has no serial
  console: its link is always USB.)
- `info` over USB now says DipStick Lite and its own version.

## DipStick for the NanoVNA-F V2, V0.11 (experimental)
- Fixed: Touch calibration started by tapping its Settings row took the first
  cross from that tap (the F V2's form of issue #19). It now waits for your
  finger to lift. Starting it with the middle key always worked.
- Fixed: typing too high a frequency in Tune Mode said "Too high for the H4".
- Help pages: the main menu page now describes the three keys and no longer
  mentions starter calibrations (this build has none); the Settings page no
  longer mentions an SD card; the Antenna Check page fix from DT-1.09.

## DipStick for the NanoVNA-F V2, V0.10 (experimental, first pre-release)
- New hardware: DipStick as its own firmware for SYSJOINT's NanoVNA-F V2,
  written from scratch for the board (`NANOVNA_F_V2/`). Antenna Check,
  Multi-band Scan, Tune Mode, Cable Check, Coax Test, the charts, the
  calibration wizard, saved results and settings work. Not yet: brightness,
  USB, PORT 2 (S21), turning the screen over.
- Installed through the unit's own update drive: rename the download to
  `update.bin`. Tested on one Rev.D unit.

## DipStick Lite 0.9 (2.8" NanoVNA-H, test release)
- New: battery percentage at the right end of the title bar, on every screen
  (issue #15, thanks Diaz-762). It turns white on red at 10% or less. Worked
  out from the battery voltage, so treat it as a rough guide: it reads high
  while the unit is charging. Boards that cannot measure the battery (older
  NanoVNA-H boards without diode D2) show nothing, as before.

## DipStick Lite 0.8 (2.8" NanoVNA-H, test release)
- New: MODE under TARGET in Antenna Check (BAND, CW, DIGITAL, SSB, AM, FM).
  Tap it or push the jog: TARGET moves to the middle of that part of the band
  plan. Only the modes a band uses come up. From whelgeson (PR #12).
- New: Menu → ITU region (Region 1, 2 or 3). Sets the MODE targets and the band
  edges that differ by region. Region 2 (the Americas) is the default.
- Jog push in Antenna Check now steps MODE. Hold the jog in, or press MENU, to
  go back to the menu.
- Easier to read: the small text is now bold, and labels are a lighter grey.
  "Firmware update" in the menu is now "Firmware".

## DipStick Lite 0.7 (2.8" NanoVNA-H, test release)
- Fixed: the first Coax Test screen (the length) had no way back to the menu
  except holding the jog in (issue #11, thanks qetuo). Keys are now MENU, -, +,
  NEXT; tap the STEP row to change the step.

## DipStick Lite 0.6 (2.8" NanoVNA-H, test release)
- New: Coax Test (menu). Measure a cable with the far end open, then shorted:
  it shows the impedance Z0 (from Z_open x Z_short, so no length or VF needed)
  and the one-way delay. Enter the real length first and it also shows the
  velocity factor. Suggested by coreymckay4433 on YouTube.
- DipStick's smooth fonts (Atkinson Hyperlegible) instead of the stock 6x10,
  drawn a strip at a time through the stock screen buffer: no extra RAM.
- Faster text drawing (no divide per pixel; the H's chip has no divide).
- Includes the 0.4 fix for ST7789 screens.
- Flash: about 88 of 96 KB used; RAM about 14.5 of 16 KB.

## DipStick Lite 0.4 (2.8" NanoVNA-H)
- Fixed: on Hs with an ST7789 screen, the picture came up upside down while
  touch and the jog were set for the right way up (issue #9, thanks
  Kalib-KN4V). The ST7789's two portrait orientations were the wrong way round.
  If you changed Screen, Jog or mirrored the touch calibration to work around
  it, set Screen to "ports up", Jog to "normal" and run Touch cal again.

## DipStick Lite 0.3 (2.8" NanoVNA-H, first public test)
- DipStick for the 2.8" NanoVNA-H: Antenna Check, Tune Mode, SWR Chart, Cable
  Check and the calibration wizard (HF ALL, VHF/UHF, LoRa/33cm), in portrait
  with the ports on top, using the H's stock font.
- Sweeps redraw values in place instead of clearing the screen, so nothing
  blinks once a second.
- Menu: Firmware update (press twice), Screen (turn it the other way up), Jog
  (reverse), Touch cal, Generator chip, About (tap five times).

## DT-1.08
- New: MODE under TARGET in Antenna Check (BAND, CW, DIGITAL, SSB, AM, FM).
  Tap it or push the jog: TARGET moves to the middle of that part of the IARU
  band plan. Only the modes a band uses come up. From whelgeson (PR #12).
- New: Settings → ITU region (Region 1, 2 or 3). Sets the MODE targets and the
  band edges that differ by region (160m, 80m, 40m, 6m, 2m, 70cm). Region 2
  (the Americas) is the default; units updated from DT-0.4/0.5 stay on Region 2.
- Jog push in Antenna Check now steps MODE. Hold the jog in, or press MENU, to
  go back to the menu.

## DT-1.07
- Fixed: the first Coax Test screen (the length) had no way back to the menu
  except holding the jog in (issue #11, thanks qetuo). Keys are now MENU, STEP,
  -, +, NEXT.

## DT-1.06
- New: Coax Test (main menu). Measure a cable with the far end open, then
  shorted: it shows the impedance Z0 (Z_open x Z_short, so no length or VF
  needed) and the one-way delay. Enter the real length first and it also shows
  the velocity factor, and USE VF saves it as Cable Check's custom VF. Same
  measurement as DipStick Lite 0.6. Suggested by coreymckay4433 on YouTube.
- Fixed RAM is 32,648 of the 32,768 bytes guaranteed on 128 KB-reporting H4s
  (the build checks it).

## DT-1.05
- The DUDE APPROVED easter egg no longer flickers on and off when the SWR
  hovers around 1.00: it has moved to the About screen (tap it five times).
- About now reads "DipStick by Dude Tested".

## DT-1.04
- Cable Check: COAX opens a list of every cable with its velocity factor, and
  CUSTOM lets you type your own (0.30 to 0.99). Thanks to whelgeson (PR #8).
- If a calibration doesn't read back from flash after saving, DipStick now says
  "Not saved" instead of "Calibrated". On H4s whose chip reports 128 KB of
  flash, the upper flash is not guaranteed (see the README, *128 KB units*).
- The build now stops if fixed RAM would pass 32 KB, the RAM guaranteed on
  those H4s.
- README and manual: install with STM32CubeProgrammer after checking NVM size,
  or dfu-util (Mac, Linux, 128 KB units); backup, recovery, and SWC5351 for
  hardware 4.4_ZK. Thanks to Mesh Dealer Dave for reporting it, and to
  whelgeson for the dfu-util tip (issue #7).

## DT-1.03
- Fixed: the built-in STARTER calibrations (HF, VHF/UHF and LoRa / 33cm) had
  OPEN and SHORT swapped. I mixed up the OPEN and SHORT plugs when I made
  them. SWR was right, but Cable Check called every open cable a SHORT, and
  the Smith chart and R + jX showed impedances mirrored. The starters are
  corrected, and an old swapped starter already on your H4 is replaced at
  power-on. Calibrations you made yourself are never touched.
- The starters are better now, but they come from another H4: always
  calibrate each range with your own kit. If every cable reads SHORT in
  Cable Check, check your own calibration plugs the same way: an empty
  PORT 1 is always a true OPEN.

## DT-1.02
- Settings → About: two QR codes, Buy Me a Coffee and the Dude Tested YouTube
  channel, drawn dark on white so phones scan them on any theme.
- Cable Check: loss at LoRa 868 and 915 MHz too, measured with your LoRa / 33cm
  calibration when you have one. The loss table now has 12 bands, and long
  lists tighten their rows to fit the screen.

## DT-1.01
- Cable Check: loss on the band you're using ("LOSS ON 20m"), plus the other
  side of 28 / 146 MHz.
- Cable Check: new TABLE key with the loss on every band, 160m to 70cm, one
  way through the cable and per 100 ft (or 100 m) from the measured length.
  Bands losing more than 3 dB (half the power) show in orange.
- Cable Check keys: COAX, FT / M, TABLE, MENU, MEASURE.
- Hold the jog up or down to keep moving: after 0.4 s it repeats (target
  frequency, Tune frequency, chart marker, lists), and speeds up after 2 s
  and 4 s. Let go to stop.
- Fixed: touch and the jog worked upside down (screen fine) on H4s where
  the stock firmware's FLIP DISPLAY had been turned on. DipStick now clears
  that setting at power-on. If you mirrored your touch calibration to work
  around it, run Settings → Touch calibration again normally. Thanks to
  k2ece and ensjens for reporting it (issue #5).

## DT-1.0
- **Classic Mode removed** from the H4 build: DipStick draws every screen.
  That freed about 30 KB of flash for everything below. For the stock
  NanoVNA-D screens, flash stock NanoVNA-D. USB / PC programs unchanged.
- **Charts**: DipStick's own portrait SWR, Smith (2:1 circle) and R + jX
  charts with a marker (jog or tap): frequency, SWR, impedance, return loss.
  Jog push or CHART switches chart; the arrows step bands.
- **Cable Check**: coax length in feet or metres from the coax type's velocity
  factor (RG-58, RG-8X, RG-213, LMR-240, LMR-400, RG-174, RG-316, RG-6,
  RG-59), loss at 28 and 146 MHz, open or shorted far end with the distance to
  a short, and a warning when an antenna is still connected.
- **Starter calibrations built in** for HF, VHF/UHF and LoRa/33cm, used for
  any of those ranges with nothing else: a freshly flashed H4 measures
  straight away. Shown as STARTER (status bar in orange); calibrating a range
  replaces it. Calibrate still says START HERE until you do.
- **Help pages**: tap a title with a ? for what that screen does.
- **75 Ω reference** in Settings: SWR and the Smith chart against 75 Ω.
- **Tune Mode**: new |Z|, phase and Q row.
- **Settings**: Generator chip (Si5351 / MS5351 / SWC5351, was only in Classic)
  and Firmware update (DFU, press twice).

## DT-0.94
- Calibration on 23cm (and other high ranges): the OPEN step no longer says
  "reads like a LOAD" when the part is right. Above 300 MHz the H4's raw
  signal is much weaker, so the OPEN is now only judged on its own up to
  300 MHz. Above that, the SHORT step compares the two, and if the OPEN was
  really a LOAD it says "OPEN read like a LOAD" with a REDO OPEN key.
- Reported by qetuo, thanks!

## DT-0.93
- Antenna Check's big number is now the SWR at your TARGET frequency (where
  you'll operate), with GOOD / OK / HIGH and the stars rating it. Before, it
  was the lowest SWR in the sweep, which is misleading when that lowest point
  is just the edge of the sweep.
- New BEST SWR row: the lowest SWR and its frequency, e.g. "1.20 at 14.050
  MHz", or "1.24 at low edge" in orange when the real dip is outside the sweep
- The impedance row is now at the target too (Z AT TARGET)
- SHORTEN / LENGTHEN hint unchanged
- Reported by qetuo, thanks!

## DT-0.92
- Band ▲ / ▼ now also open bands with no calibration (e.g. LoRa 433 to
  LoRa 868). They show NO CAL, NOT CALIBRATED and a CAL key instead of being
  skipped, so it doesn't look like the key did nothing.
- Soft keys are drawn as buttons (filled, outlined, with gaps) in every
  theme. Before, only the last key stood out and the others looked like
  plain text on the dark themes.
- No star rating when there is no calibration (readings are rough)
- Both issues reported by qetuo, thanks!

## DT-0.91
- Type a frequency in Tune Mode: FREQ (or tap the frequency) opens a number
  pad. Type e.g. 14.074 and press MHz, or 7150 and press kHz. Jog push is
  MHz, BACK leaves it unchanged. 10 kHz up to the H4's top end.
- Star rating (0-5) in Tune Mode too, under GOOD / OK / HIGH
- H4 build leaves out Classic Mode's SD file browser, TIFF screenshots and
  firmware dump to make room. DipStick's SD backup and restore are unchanged.

## DT-0.9
- Band up / down on Antenna Check: the two arrow keys either side of BAND
  step to the next calibrated band (30m to 20m, 10m to 6m). Amateur bands
  are one chain; LoRa and the other services step among themselves. Bands
  with no calibration are skipped. The band is remembered for power-up once
  it has stayed for 5 seconds (one flash write, not one per press).
- Tap the TARGET row to put the target back at band center (was a key)
- Debug build: the "alive" log line is every 30 s instead of 3 s

## DT-0.8
- SD card (H4 hardware 4.3 and later): Settings > Back up to SD writes every
  calibration slot to DIPSTICK/SLOTn.CAL; Restore from SD (press twice)
  puts them back. On a first start with nothing calibrated, DipStick loads
  any DIPSTICK/*.CAL from the card and shows them as FROM SD.
- Calibration spike repair: readings taken right after the generator
  changes mode (300 MHz on the H4) could leave a few nonsense points;
  they are now replaced from their neighbours after every calibration
- H4 build leaves out backup-register restore, data smoothing, grid values
  and resonance search (Classic-only) to make room
- Jog wheel direction fixed for the ports-on-top screen (rolling up moves
  up); the flipped screen swaps it back, and Settings > Jog still reverses it
- Fixed: 201-point builds never drew DipStick (the Classic Smith chart
  stayed up). Its drawing memory was borrowed from the classic plot's
  trace index, which shrinks with the point count to about 4 KB; DipStick
  now has its own 8 KB.
- Fixed: a freeze at power-on after moving from a 401-point build. Marker
  positions and the point count restored from flash or the backup
  registers could point past the end of the 201-point arrays; both are
  now clamped. The calibration import is marked done before it runs.
- Imports calibrations kept in the stock layout once, on the first start:
  a seller's factory calibration, or one made in DipStick 0.6. They are
  resampled to 201 points, saved to free slots and shown as IMPORTED.
  Your own calibrations of the same range take priority.
- Stars are larger (their own 16 and 24 px fonts) and always yellow
- Star rating (0-5) for the dip SWR in Antenna Check, Multi-band Scan and
  Saved Results: 5 at 1.20 or lower, 4 to 1.50, 3 to 2.00, 2 to 2.50,
  1 to 3.00
- Fixed: 0.7 could stop at power-on on the Classic Smith chart. Drawing
  Antenna Check ran out of stack on the UI thread; the curve points now
  live off the stack and the thread has 1.5 KB instead of 1 KB
- Always starts in DipStick at power-on, even if Classic Mode was in use
  (hold the jog up or down at power-on for Classic)
- Tune Mode: one frequency, live. SWR, impedance, series L or C, return
  loss and an SWR meter with a best-seen mark. Jog or - / + moves the
  frequency; STEP (or a jog press) cycles 100 Hz to 1 MHz.
- Sweeps are 201 points (was 401): faster, about 11 KB more free RAM,
  and calibrations take half the flash, so all 7 slots are back
  (HF, VHF/UHF, LoRa/33cm and 4 single-band). Recalibrate after updating.
- Saved results now live in a fixed flash page next to the settings, so
  later calibration changes never move them. Results saved in 0.7 are
  not carried over.

## DT-0.7
- Saved Results: SAVE in Antenna Check keeps the result (newest 10).
  COMPARE draws a saved curve under a live sweep of the same band, with
  "was 1.20 · 14.050" under the verdict. DELETE asks before deleting.
- Antenna Check keys are now BAND, TARGET, SAVE, MENU (theme stays in
  Settings). While comparing, TARGET becomes CLEAR.
- Fixed: ON TARGET could show leftover numbers after it
- H4 flash layout: 5 calibration slots instead of 7 (HF, VHF/UHF,
  LoRa/33cm and 2 single-band), freeing 32 KB for new features.
  Recalibrate once after updating.

## DT-0.6
- Powers up on the last band used (if a calibration still covers it)
- New presets: 23cm, CB (26.965–27.405 MHz)

## DT-0.5
- Multi-band scan (best SWR and dip frequency per band, per group)
- First run lands on Calibrate (START HERE)
- Not-calibrated warning on Antenna Check with a CAL key
- Settings: brightness, touch calibration
- Never stuck in classic screens: long-press the jog, or ◀ DT MENU
- Bands with no dip show HIGH
- Removed from the H4 build to free flash: old classic analyzer panel,
  S21 lab measurements, serial-header console

## DT-0.4.1
- Start-in-Classic shortcut moved to jog up/down at power-on
  (jog press at power-on is the H4's DFU mode)

## DT-0.4
- Portrait full-screen interface, ports on top
- Calibration wizard with port arrow and wrong-part check
- Atkinson Hyperlegible anti-aliased text, five themes

## DT-0.3
- DUDE APPROVED easter egg

## DT-0.2
- 33cm, LoRa 433/868/915, Airband, MURS, Marine, GMRS/FRS presets

## DT-0.1
- Antenna check mode on the classic screen, ham band presets, yellow/black theme
