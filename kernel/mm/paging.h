#ifndef POMELO_PAGING_H
#define POMELO_PAGING_H

#include "../types.h"

/* Two-level x86 paging: 1024 entries per table, 4K pages, 4M per PDE. */

#define PTE_P  1
#define PTE_RW 2
#define PTE_US 4

/* The low 16 MB are identity-mapped in every page directory: the kernel,
 * its static stacks and all page tables themselves live below this line,
 * so ring 0 can always reach them no matter whose cr3 is loaded. */
#define SPAN  (16u << 20)
#define NPT   (SPAN >> 22)               /* 4 page tables cover the span */

/* The mmio gate, both halves of it. The range half: pa below RAM_TOP is
 * physical RAM -- the identity-mapped kernel world under the span, then
 * a belt of RAM the frame allocator never reaches -- and never crosses
 * into a task's space; only the PCI hole above the RAM may, which is
 * where the cards live (the e1000's register window lands at 0xfebc0000).
 * The identity half is mmio_allowed's: a window onto a card is a window
 * onto its DMA, and that DMA drives physical addresses with no page
 * table in the way, so a window opens only for a task holding a claimed
 * interrupt line -- the same driver-owns-a-card rule SYS_V2P applies on
 * the machine-address side. Pure, so the unit tests share the kernel's
 * exact rule. */
#define RAM_TOP  (128u << 20)            /* this machine's RAM ends here */
static inline int mmio_pa_ok(u32 pa) { return pa >= RAM_TOP; }
static inline int mmio_allowed(u32 pa, int line) {
    return line >= 0 && mmio_pa_ok(pa);
}

/* One user world: code and data land at USER_BASE, the stack hangs just
 * under USER_STACK_TOP. Two user tasks may share these addresses while
 * mapping different frames -- that is the isolation, after all. */
#define USER_BASE       0x40000000u
#define USER_STACK_TOP  0x40200000u

/* Device memory window: mmio_map hands out addresses here, one page per
 * distinct physical page. PCI MMIO lives near the top of the 32-bit
 * space, far above this machine's RAM, so a driver reaches its card
 * only through this window. */
#define MMIO_BASE       0x40800000u

extern u32 kernel_pdir[1024];            /* the boot directory, ring 0 only */

void paging_init(void);                  /* build the map, flip CR0.PG */
void load_cr3(u32 pa);                   /* switch address spaces */
u32  cr2_fault(void);                    /* faulting address, for the handler */
u32  v2p(u32 va);                        /* one walk of the current task's map */
u32  mmio_map(u32 pa);                   /* map one device page, return va */
u32  pdir_user_new(u32 blob_pa, u32 bytes);  /* dir for a user image */
void pdir_free(u32 dir);                 /* return every frame a dir owns */
void task_free_frames(int slot);         /* free a dead task's whole world */

#endif
