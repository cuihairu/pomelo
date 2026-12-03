/* Link the kernel at 1M, multiboot header first so `-kernel` finds it.
 * Two load segments keep the kernel's own code read-execute and its
 * data read-write -- the kernel holds itself to the same W^X it would
 * teach. */
ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);               /* R-X: boot code and constants */
    data PT_LOAD FLAGS(6);               /* RW-: data and the zeroed bss */
}

SECTIONS
{
    . = 1M;

    .text : ALIGN(4) {
        KEEP(*(.multiboot))
        *(.text*)
    } :text

    .rodata : ALIGN(4) {
        *(.rodata*)
    } :text

    .data : ALIGN(4) {
        *(.data*)
    } :data

    .bss : ALIGN(4) {
        *(COMMON)
        *(.bss*)
    } :data

    kernel_end = .;
}
