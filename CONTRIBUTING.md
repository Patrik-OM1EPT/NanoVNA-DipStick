# Contributing to DipStick

Thanks for helping! Bug reports, testing on different units, docs fixes and code
are all welcome. Every contribution is credited in the changelog, the release
notes and the README.

## Reporting a bug

Use the **Bug report** form under Issues. The most useful details:

- which NanoVNA it is: the 4" H4, the 2.8" H (DipStick Lite), the F V2 or the LiteVNA 64
- the DipStick version (the About screen)
- the hardware version from the back label (for example 4.3_MS, 4.4_ZK)
- on an F V2: the screen ID, the six digits after `LCD:` on the update screen
- for flashing problems: the NVM size STM32CubeProgrammer shows, and the log
- a photo of the screen

Please keep personal details (addresses, phone numbers, serial numbers) out of
issues: they are public.

Many of the builds are tested by the people who own the hardware. If you try a
pre-release, a short "works on my 4.4_ZK" in its issue is as useful as a bug
report.

## Sending code

1. Fork the repository and make a branch.
2. Build (needs `arm-none-eabi-gcc`, tested with 13.2): `make TARGET=F303` for
   the H4, `make TARGET=F072` for DipStick Lite on the 2.8" H, or
   `make -C NANOVNA_F_V2` for the F V2 (add `REVC=1` for Rev.C boards), or
   `make -C LITEVNA_64` for the LiteVNA 64.
3. Test on a PC with the simulator. It runs the real DipStick code against a
   simulated antenna, calibration parts, jog, touch and screen:
   ```
   cd tools/sim
   gcc -O1 -w -I../.. -I../../vna_modules -o dt_sim dt_sim.c \
       ../../vna_modules/dt_screens.c ../../vna_modules/dt_gfx.c ../../vna_modules/dt_fonts.c -lm
   mkdir -p out && ./dt_sim
   ```
   It must end with `ALL PASSED`. Screenshots of every screen land in `out/`.
   DipStick Lite has its own: `gcc -O1 -w -o dtl_sim dtl_sim.c -lm`, then
   `mkdir -p out_lite && ./dtl_sim`. The exact commands for every build,
   with the sanitizers CI uses, are in `.github/workflows/ci.yml`.
4. Add a simulator test for anything new (see how the existing ones in
   `tools/sim/dt_sim.c` drive the jog, keys and touch).
5. Open a pull request. GitHub builds it and runs the tests automatically, and
   reports the firmware size and RAM use. Say which unit you tried it on, or
   that it has only run in the simulator.

**One change per pull request.** A bug fix, a new screen and a refactor are
three pull requests. Small ones are reviewed and merged within days; a large
mixed one has to wait until every part of it can be checked.

## House rules

- **Space is tight.** On the H4 the firmware has room to grow before the
  calibration area, but fixed RAM must stay under **32 KB**: that is all an H4
  whose chip reports 128 KB is guaranteed, and the build stops if it goes over.
  DipStick Lite has about 3 KB of flash left on the H, so a new Lite feature
  usually has to free the space it uses.
- **Keep the screens simple.** DipStick answers "is my antenna (or cable)
  good, and what do I change?" Features that help with that fit best.
- **One feature, every model that can hold it.** The H4, the F V2, the
  F V3 and the LiteVNA 64 share their screens (`vna_modules/dt_ui.c` and `dt_screens.c`), so a
  feature written for the H4 should also work on the F V2: build both and run
  both simulators. DipStick Lite has its own screens and very little room, so
  a feature goes there only if it fits. Fixes go to every model they apply
  to. If something cannot go to a model, say why in the pull request. One
  example: the call sign line is F V2 only, because the H4's RAM is nearly
  full.
- **Don't break saved data.** Calibrations, settings and saved results must
  survive an update. If you need a setting, look at how existing ones are
  stored in `config._reserved` before adding one.
- **No personal information or local paths** in code, comments or commits.
- Text on screen: short, plain English, no jargon where a plain word works.
- **Every text on the shared screens has a Slovak version.** Write it as
  `TR("English", "Slovensky")` (UTF-8 is fine in the source). Keep the Slovak as
  plain as the English, use the polite form ("Stlačte"), and leave SWR, PORT 1 and
  OPEN / SHORT / LOAD as they are. If you can't write Slovak, put the English in
  both and say so in the pull request: someone will translate it. The simulators
  check every screen in both languages; on the F V2, a letter no other Slovak text
  used needs `tools/dtfont_sk.py NANOVNA_F_V2 1.5 vna_modules/dt_ui.c vna_modules/dt_screens.c`
  (the simulator says so: "missing letters").

## License

DipStick is GPL v3 or later, like NanoVNA-D. By sending a pull request you
agree to license your contribution the same way.
