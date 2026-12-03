/* User programs link at 0x40000000, in their own address space. The
 * .hdr section rides first and carries the entry point as a plain
 * 32-bit value: the kernel reads the first four bytes of the embedded
 * blob to learn where to jump. .bss is folded into .data so objcopy's
 * flat binary contains every byte the task will touch. The two load
 * segments keep code and data apart: the lesson's programs are
 * read-execute plus read-write, not one writable-and-executable blob. */
OUTPUT_FORMAT(elf32-i386)
PHDRS
{
    text PT_LOAD FLAGS(5);               /* R-X: code and its constants */
    data PT_LOAD FLAGS(6);               /* RW-: data and the zeroed bss */
}
SECTIONS
{
    . = 0x40000000;
    .text : {
        KEEP(*(.hdr))
        *(.text*)
        *(.rodata*)
    } :text
    .data : {
        *(.data*)
        *(.bss*)
        *(COMMON)
    } :data
}
