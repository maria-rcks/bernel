/* The image runs in the top 2 GiB and loads at 2 MiB. Each part starts on a 2 MiB boundary, so it
   can be mapped with large pages and still have its own permissions. */
ENTRY(pvh_entry)
PHDRS { text PT_LOAD FLAGS(5); rodata PT_LOAD FLAGS(4); data PT_LOAD FLAGS(6); note PT_NOTE FLAGS(4); }
KBASE = 0xffffffff80000000;
SECTIONS {
  . = KBASE + 0x200000;
  k_text = .;
  .text : AT(ADDR(.text) - KBASE) { *(.text.boot) *(.text .text.*) } :text
  k_text_end = .;
  . = ALIGN(0x200000);
  k_rodata = .;
  .rodata : AT(ADDR(.rodata) - KBASE) { *(.rodata) . = ALIGN(8); k_smap_sites = .; KEEP(*(.rodata.smap)) k_smap_sites_end = .; *(.rodata.*) *(.blood_blame) . = ALIGN(8); k_syms = .; KEEP(*(.ksyms)) } :rodata
  .note.pvh : AT(ADDR(.note.pvh) - KBASE) { KEEP(*(.note.pvh)) } :rodata :note
  k_rodata_end = .;
  . = ALIGN(0x200000);
  k_data = .;
  .data : AT(ADDR(.data) - KBASE) { *(.data .data.*) } :data
  k_bss = .;
  .bss : AT(ADDR(.bss) - KBASE) { *(.bss .bss.*) *(COMMON) } :data
  . = ALIGN(4096);
  k_end = .;
  pvh_entry = pvh_start - KBASE;
  /DISCARD/ : { *(.comment) *(.eh_frame*) *(.llvm_addrsig) *(.note.GNU-stack) }
}
