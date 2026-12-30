ENTRY(reset)
MEMORY {
 S (rx) : ORIGIN = 0x10000000, LENGTH = 256K
 G (rx) : ORIGIN = 0x100fffe0, LENGTH = 32
 D (rwx) : ORIGIN = 0x10080000, LENGTH = 64K
 T (rw) : ORIGIN = 0x10090000, LENGTH = 16K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >S
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 .stack (NOLOAD) : { stack_bottom = .; . += LENGTH(T); stack_top = .; } >T
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
