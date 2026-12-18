/* Speculos-only fixed load address. This is not a hardware linker script. */
ENTRY(probe)
SECTIONS {
  .text 0x40000000 : { KEEP(*(.entry)) *(.text*) *(.rodata*) }
  .bss 0xda7a0000 (NOLOAD) : { _ebss = .; . += 0x4000; _estack = .; }
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.note*) }
}
