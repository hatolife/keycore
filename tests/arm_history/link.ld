ENTRY(reset)
MEMORY {
 S (rx) : ORIGIN = 0x10000000, LENGTH = 256K
 D (rwx) : ORIGIN = 0x10080000, LENGTH = 112K
 T (rw) : ORIGIN = 0x1009c000, LENGTH = 16K
 F (rw) : ORIGIN = 0x10100000, LENGTH = 48K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >S
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 .stack (NOLOAD) : { stack_bottom = .; . += LENGTH(T); stack_top = .; } >T
 .simulated (NOLOAD) : { *(.flash) } >F
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
ASSERT(SIZEOF(.simulated) == 48K, "wrong simulated flash size")
