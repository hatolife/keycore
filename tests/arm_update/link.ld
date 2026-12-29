ENTRY(reset)
MEMORY {
 S (rx) : ORIGIN = 0x10000000, LENGTH = 768K
 D (rwx) : ORIGIN = 0x100c0000, LENGTH = 64K
 T (rw) : ORIGIN = 0x100d0000, LENGTH = 16K
 F (rw) : ORIGIN = 0x10100000, LENGTH = 1024K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >S
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 .stack (NOLOAD) : { stack_bottom = .; . += LENGTH(T); stack_top = .; } >T
 .simulated (NOLOAD) : { *(.flash) } >F
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
ASSERT(SIZEOF(.simulated) == 1024K, "wrong simulated flash size")
