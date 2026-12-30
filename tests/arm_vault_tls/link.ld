ENTRY(reset)
MEMORY {
 S (rx) : ORIGIN = 0x10000000, LENGTH = 512K
 G (rx) : ORIGIN = 0x100fffe0, LENGTH = 32
 D (rwx) : ORIGIN = 0x10080000, LENGTH = 240K
 T (rw) : ORIGIN = 0x100bc000, LENGTH = 16K
 O (rw) : ORIGIN = 0x10194000, LENGTH = 8K
 F (rw) : ORIGIN = 0x10100000, LENGTH = 592K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >S
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 .stack (NOLOAD) : { stack_bottom = .; . += LENGTH(T); stack_top = .; } >T
 .owner (NOLOAD) : { *(.owner_flash) } >O
 .simulated (NOLOAD) : { *(.flash) } >F
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
ASSERT(SIZEOF(.simulated) == 592K, "wrong simulated flash size")
ASSERT(SIZEOF(.owner) == 0 || SIZEOF(.owner) == 8K, "wrong owner storage size")
