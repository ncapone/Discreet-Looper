MEMORY { FLASH (rx) : ORIGIN = 0x600248a0, LENGTH = 64K }
SECTIONS {
  .text : { KEEP(*(.text.entry_tape)) KEEP(*(.text.entry_bbd)) KEEP(*(.text.entry_dtape)) KEEP(*(.text.entry_dbbd)) *(.text*) *(.rodata*) } > FLASH
  /DISCARD/ : { *(.comment) *(.ARM.attributes) *(.note*) }
}
