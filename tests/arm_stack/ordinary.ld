/* 0133。通常側コード、共有領域、静的データ、MSPを分離する。起動不可。 */
MEMORY {
 C (rx) : ORIGIN = 0x20040000, LENGTH = 128K
 M (rw) : ORIGIN = 0x20060000, LENGTH = 0x1100
 D (rw) : ORIGIN = 0x20061100, LENGTH = 0x1cf00
 T (rw) : ORIGIN = 0x2007e000, LENGTH = 8K
}
SECTIONS {
 .text : {
  LONG(ns_top) LONG(0)
  KEEP(*(.vectors)) *(.text*) *(.rodata*)
 } >C
 .shared (NOLOAD) : {
  __keycore_ns_mailbox = .; . += 1024;
  __keycore_anchor_mailbox = .; . += 512; . += 512;
  __keycore_tls_mailbox = .; . += 2048; . += 256;
 } >M
 .data : { *(.data*) } >D
 .bss (NOLOAD) : { *(.bss*) *(COMMON) } >D
 .stack (NOLOAD) : { ns_bottom = .; . += LENGTH(T); ns_top = .; } >T
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
ASSERT(__keycore_ns_mailbox == 0x20060000 && __keycore_anchor_mailbox == 0x20060400, "wrong mailbox")
ASSERT(__keycore_tls_mailbox == 0x20060800 && SIZEOF(.shared) == 0x1100, "wrong TLS mailbox")
ASSERT(ns_bottom == 0x2007e000 && ns_top == 0x20080000, "wrong NS stack")
ASSERT(ADDR(.bss) + SIZEOF(.bss) <= ns_bottom, "NS stack collision")
