ENTRY(start_ns)
__ns_top = __data_start >= 0x80020000 ? 0x80040000 : 0x80020000;
MEMORY {
 NS (rx) : ORIGIN = 0x80000000, LENGTH = 64K
 D (rw) : ORIGIN = __data_start, LENGTH = __ns_top - 8K - __data_start
 T (rw) : ORIGIN = __ns_top - 8K, LENGTH = 8K
}
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } >NS
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) } >D
 .stack (NOLOAD) : { ns_bottom = .; . += LENGTH(T); ns_top = .; } >T
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
ASSERT(__data_start == 0x80011000 || __data_start == 0x80021000 || __data_start == 0x80021100, "invalid NS data start")
