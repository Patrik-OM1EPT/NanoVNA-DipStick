# DipStick for the LiteVNA 64 (Artery AT32F403A). Bare metal: needs only arm-none-eabi-gcc.
#   make        -> build/LiteVNA64_DipStick-$(VERSION).bin   (experimental: not yet run on a unit)
#   make test   -> builds and runs the jog gesture, USB shell and calibration tests on this PC
# Install it as you would a stock LiteVNA firmware update: the image goes at 0x08004000,
# behind Zeenko's bootloader, which is never written (see README.md).
CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
HOSTCC ?= cc
VERSION = V0.5
DEFS    = -DDT_V2 -DDT_LITEVNA
CFLAGS  = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -O2 -ffunction-sections -fdata-sections \
          -fno-strict-aliasing -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable \
          -std=gnu11 $(DEFS) -I. -I.. -I../vna_modules
LDFLAGS = -T link.ld -nostartfiles -Wl,--gc-sections -specs=nano.specs -specs=nosys.specs
SRCS    = dipstick.c hw.c rf.c usb.c ../vna_modules/dt_screens.c ../vna_modules/dt_gfx.c ../vna_modules/dt_fonts.c
OUT     = build/LiteVNA64_DipStick-$(VERSION)

all: $(OUT).bin
$(OUT).elf: $(SRCS) hw.h rf.h jog.h shell.c link.ld ../vna_modules/dt_ui.c ../vna_modules/dt_analyzer.c ../vna_modules/dt_tools.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -Wl,-Map=$(OUT).map -o $@ $(SRCS) -lm
$(OUT).bin: $(OUT).elf
	$(OBJCOPY) -O binary $< $@
	$(SIZE) $<
test: jog.h jog_test.c usb_test.c usb.c shell.c hw.h rf.h cal_math.h cal_test.c
	@mkdir -p build
	$(HOSTCC) -O1 -Wall -o build/jog_test jog_test.c
	build/jog_test
	$(HOSTCC) -O1 -Wall -Wno-unused-function -I. -I../vna_modules -o build/usb_test usb_test.c -lm
	build/usb_test
	$(HOSTCC) -O1 -Wall -o build/cal_test cal_test.c -lm
	build/cal_test
clean:
	rm -rf build
.PHONY: all test clean
