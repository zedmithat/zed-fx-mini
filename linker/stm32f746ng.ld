ENTRY(Reset_Handler)
MEMORY {
  IMAGE (rx) : ORIGIN = DEFINED(run_from_sram) ? 0x20010400 : 0x08000000,
               LENGTH = DEFINED(run_from_sram) ? 239K : 1M
  DTCM (rw) : ORIGIN = 0x20000000, LENGTH = 64K
  AUDIO_DMA (rw) : ORIGIN = 0x20010000, LENGTH = 1K
  PROFILE_RAM (rw) : ORIGIN = 0x20040000, LENGTH = 48K
  ETH_RAM (rw) : ORIGIN = 0x2004C000, LENGTH = 16K
  FRAMEBUFFER (rw) : ORIGIN = 0xC0000000, LENGTH = 2M
  SDRAM_AUDIO (rw) : ORIGIN = 0xC0200000, LENGTH = 6M
}
_estack = ORIGIN(DTCM) + LENGTH(DTCM);
SECTIONS {
  .isr_vector : { KEEP(*(.isr_vector)) } > IMAGE
  .text : { *(.text*) *(.rodata*) KEEP(*(.init)) KEEP(*(.fini)) . = ALIGN(4); } > IMAGE
  .ARM.extab : { *(.ARM.extab*) } > IMAGE
  .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > IMAGE
  .preinit_array (READONLY) : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } > IMAGE
  .init_array (READONLY) : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) PROVIDE_HIDDEN(__init_array_end = .); } > IMAGE
  .fini_array (READONLY) : { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array)) PROVIDE_HIDDEN(__fini_array_end = .); } > IMAGE
  .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > DTCM AT>IMAGE
  _sidata = LOADADDR(.data);
  .bss (NOLOAD) : { . = ALIGN(8); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(8); _ebss = .; } > DTCM
  PROVIDE(end = _ebss);
  .audio_dma (NOLOAD) : ALIGN(32) { KEEP(*(.audio_dma.rx)) KEEP(*(.audio_dma.tx)) } > AUDIO_DMA
  .profile_capture (NOLOAD) : { *(.profile_capture) } > PROFILE_RAM
  .eth_dma (NOLOAD) : ALIGN(32) { *(.eth_dma) } > ETH_RAM
  .framebuffer (NOLOAD) : ALIGN(32) { __framebuffer = .; . += 480 * 272 * 4; } > FRAMEBUFFER
  .framebuffer_back 0xC0080000 (NOLOAD) : {
    __framebuffer_back = .;
    . += SIZEOF(.sdram) ? 480 * 272 * 4 : 0;
  } > FRAMEBUFFER
  .sdram (NOLOAD) : ALIGN(32) {
    *(.sdram.fx_a)
    . = ALIGN(32);
    *(.sdram.fx_b)
    *(.sdram .sdram.*)
    . = ALIGN(32);
  } > SDRAM_AUDIO
  .sdram_bss (NOLOAD) : ALIGN(32) {
    __sdram_bss_start = .; *(.sdram_bss .sdram_bss.*) . = ALIGN(32); __sdram_bss_end = .;
  } > SDRAM_AUDIO
}
ASSERT(_ebss + 8192 <= _estack, "Less than 8 KiB stack headroom")
ASSERT(SIZEOF(.audio_dma) == 1024, "Update MPU and linker together if audio geometry changes")

ASSERT(ADDR(.sdram) >= ORIGIN(FRAMEBUFFER)+LENGTH(FRAMEBUFFER), "FX pool overlaps LCD reservation")
ASSERT(!SIZEOF(.profile_capture) || _sidata+SIZEOF(.data)<=ORIGIN(PROFILE_RAM), "Image overlaps latency capture")
