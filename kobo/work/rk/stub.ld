ENTRY(_start)
SECTIONS { . = 0x4c000000; .text : { *(.text*) } /DISCARD/ : { *(.ARM.*) *(.comment) } }
