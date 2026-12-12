/* DipStick for the LiteVNA 64 (Artery AT32F403ACGT7: 1 MB flash in two banks, 96 KB RAM).
 *   0x08000000  16 KB   Zeenko's bootloader (never written)
 *   0x08004000  496 KB  the application (this image; the stock firmware goes here too)
 *   0x08080000  512 KB  second bank: DipStick's settings and calibrations (FLASH2_BASE in hw.h)
 * The vector table goes first: the bootloader starts the image at 0x08004000.
 */
MEMORY {
  FLASH (rx)  : ORIGIN = 0x08004000, LENGTH = 496K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 96K
}
ENTRY(reset_handler)
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
  .text : {
    KEEP(*(.vectors))
    *(.text*) *(.rodata*)
    . = ALIGN(4);
  } > FLASH
  _sidata = LOADADDR(.data);
  .data : { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  .bss (NOLOAD) : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /* not cleared at start-up: the boot guard counts watchdog resets here */
  .noinit (NOLOAD) : { *(.noinit*) . = ALIGN(4); _end_static = .; } > RAM
  ASSERT(_estack - _end_static >= 8K, "less than 8 KB of RAM left for the stack")
}
