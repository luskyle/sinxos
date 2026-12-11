OUTPUT_ARCH(aarch64)
ENTRY(__start)

PHDRS
{
  text PT_LOAD FLAGS(7);
}

SECTIONS
{
  . = 0x80000;
  _start = .;

  .text :
  {
    _stext = .;
    *(.start .start.*)
    *(.text .text.*)
    *(.text.cold)
    *(.text.unlikely)
    *(.fixup)
    *(.gnu.warning)
  } :text

  . = ALIGN(4096);
  .init_section :
  {
    _sinit = ABSOLUTE(.);
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
    KEEP(*(.init_array .ctors))
    _einit = ABSOLUTE(.);
  } :text

  . = ALIGN(4096);
  .vector :
  {
    _vector_start = .;
    KEEP(*(.exc_vector_table))
    KEEP(*(".exc_vector_table.*"))
    KEEP(*(.vectors))
    _vector_end = .;
  } :text

  . = ALIGN(4096);
  _etext = .;
  _sztext = _etext - _stext;
  _sload = .;
  . += 1048576;
  _eload = .;
  _szload = _eload - _sload;

  . = ALIGN(4096);
  .rodata :
  {
    _srodata = .;
    *(.rodata .rodata.*)
    *(.data.rel.ro .data.rel.ro.*)
  } :text
  . = ALIGN(4096);
  _erodata = .;
  _szrodata = _erodata - _srodata;
  _eronly = .;

  . = ALIGN(4096);
  .data :
  {
    _sdata = .;
    *(.data.page_aligned)
    *(.data)
    . = ALIGN(8);
    __start_impls = .;
    KEEP(*(.impls))
    . = ALIGN(4);
    __stop_impls = .;
    *(.data.rel .data.rel.*)
    CONSTRUCTORS
  } :text
  _edata = .;

  .bss :
  {
    . = ALIGN(8);
    _sbss = .;
    *(.bss .bss.*)
    *(COMMON)
    . = ALIGN(8);
  } :text
  . = ALIGN(4096);
  _ebss = .;
  _szbss = _ebss - _sbss;

  .initstack :
  {
    _s_initstack = .;
    *(.initstack)
    . = ALIGN(16);
  } :text
  . = ALIGN(4096);
  _e_initstack = .;
  g_idle_topstack = .;
  _szdata = _e_initstack - _sdata;

  /DISCARD/ :
  {
    *(.exit.text)
    *(.exit.data)
    *(.exitcall.exit)
  }
}
