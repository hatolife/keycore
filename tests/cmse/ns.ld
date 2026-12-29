ENTRY(start_ns)
MEMORY {
 NS (rx) : ORIGIN = 0x80000000, LENGTH = 64K
 D (rwx) : ORIGIN = __data_start, LENGTH = 64K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >NS
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
