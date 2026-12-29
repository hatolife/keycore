ENTRY(start_secure)
MEMORY {
 S (rx) : ORIGIN = 0x10000000, LENGTH = 64K
 G (rx) : ORIGIN = __gateway_start, LENGTH = 32
 D (rwx) : ORIGIN = 0x30000000, LENGTH = 32K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >S
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
