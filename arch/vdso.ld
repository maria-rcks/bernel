/* One page and one segment for all of it, with the numbers of kernel/vdso.blood in its last 64 bytes. */
PHDRS { all PT_LOAD FILEHDR PHDRS FLAGS(5); dynamic PT_DYNAMIC FLAGS(4); unwind PT_GNU_EH_FRAME FLAGS(4); }
SECTIONS {
  . = SIZEOF_HEADERS;
  .hash : { *(.hash) } :all
  .gnu.hash : { *(.gnu.hash) } :all
  .dynsym : { *(.dynsym) } :all
  .dynstr : { *(.dynstr) } :all
  .gnu.version : { *(.gnu.version) } :all
  .gnu.version_d : { *(.gnu.version_d) } :all
  .dynamic : { *(.dynamic) } :all :dynamic
  .eh_frame_hdr : { *(.eh_frame_hdr) } :all :unwind
  .eh_frame : { *(.eh_frame) } :all
  .text : { *(.text) } :all
  . = 4096 - 64;
  .numbers : { *(.numbers) . += 40; } :all
  /DISCARD/ : { *(.comment) *(.note.*) *(.llvm_addrsig) *(.data) *(.bss) }
}
VERSION { LINUX_2.6 { global: __vdso_*; local: *; }; }
