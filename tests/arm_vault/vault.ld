ENTRY(reset)
MEMORY {
 S (rx) : ORIGIN = 0x10000000, LENGTH = 256K
 D (rwx) : ORIGIN = 0x30000000, LENGTH = 24K
 T (rw) : ORIGIN = 0x30006000, LENGTH = 8K
 F (rw) : ORIGIN = 0x10100000, LENGTH = 592K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >S
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 .stack (NOLOAD) : { stack_bottom = .; . += LENGTH(T); stack_top = .; } >T
 .simulated (NOLOAD) : { *(.flash) } >F
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
ASSERT(SIZEOF(.simulated) == 592K, "wrong simulated flash size")
