/* 0133。試験器の再リンク専用。リセット先を0に固定し、ROM用ヘッダを持たない。 */
MEMORY {
 S (rx) : ORIGIN = 0x10000000, LENGTH = 512K
 G (rx) : ORIGIN = 0x100fffe0, LENGTH = 32
 D (rw) : ORIGIN = 0x20000000, LENGTH = 240K
 T (rw) : ORIGIN = 0x2003c000, LENGTH = 16K
 F (rw) : ORIGIN = 0x10100000, LENGTH = 592K
 O (rw) : ORIGIN = 0x10194000, LENGTH = 8K
}
SECTIONS {
 .text : {
  LONG(stack_top) LONG(0)
  KEEP(*(.vectors)) *(.text*) *(.rodata*)
 } >S
 .data : { *(.data*) } >D AT>S
 .bss (NOLOAD) : { *(.bss*) *(COMMON) } >D
 .stack (NOLOAD) : { stack_bottom = .; . += LENGTH(T); stack_top = .; } >T
 .owner (NOLOAD) : { *(.owner_flash) } >O
 .simulated (NOLOAD) : { *(.flash) } >F
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
ASSERT(ADDR(.gnu.sgstubs) == ORIGIN(G) && SIZEOF(.gnu.sgstubs) == 32, "wrong gateway")
ASSERT(stack_bottom == 0x2003c000 && stack_top == 0x20040000, "wrong secure stack")
ASSERT(ADDR(.bss) + SIZEOF(.bss) <= stack_bottom, "secure stack collision")
ASSERT(LOADADDR(.data) + SIZEOF(.data) <= 0x10080000, "secure data load overflow")
