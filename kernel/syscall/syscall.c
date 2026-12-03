#include "syscall.h"
#include "../char.h"
#include "../intr/intr.h"
#include "../mm/dma.h"
#include "../mm/paging.h"
#include "../sched/sched.h"

/* Everything the kernel will ever do for a task, on one page. */

/* The net driver's wake stub: does nothing itself -- irq_raise does the
 * waking -- it only gives the line an owner so empty lines stay masked. */
void net_irq_stub(void) { }

static void reboot_now(void) {
    intr_disable();
    for (;;) {                 /* pulse the 8042 reset line; loops if not */
        outb(0x64, 0xFE);
        halt();
    }
}

/* A pointer that crossed the gate is a trust boundary: ring 3 may hand
 * us anything. Validate before dereferencing -- the range must sit in the
 * user region and every page it touches must be mapped in the calling
 * task's address space, or a bad pointer would fault the kernel (panic)
 * instead of the task that passed it. v2p walks the caller's own map. */
static int user_ok(const void *p, u32 len) {
    u32 a = (u32)p, b = a + len;
    if (b < a) return 0;                       /* wrapped around */
    if (a < USER_BASE || b > USER_STACK_TOP) return 0;
    while (a < b) {
        if (!v2p(a)) return 0;                 /* a hole: page not mapped */
        a = (a & ~0xFFFu) + 4096;
    }
    return 1;
}

void syscall_entry(struct regs *r) {
    switch (r->eax) {
    case SYS_YIELD:
        sched_tick();                 /* round-robin: hand over the CPU */
        r->eax = 0;
        return;
    case SYS_SEND:
        if (!user_ok((void *)r->ecx, sizeof(struct msg))) { r->eax = -1; return; }
        r->eax = ipc_send(r->ebx, (struct msg *)r->ecx);
        return;
    case SYS_RECV:
        if (!user_ok((void *)r->ebx, sizeof(struct msg))) { r->eax = -1; return; }
        r->eax = ipc_recv((struct msg *)r->ebx, r->ecx);
        return;
    case SYS_IRQ_WAIT:
        irq_wait(r->ebx);
        r->eax = 0;
        return;
    case SYS_REBOOT:
        reboot_now();
        return;
    case SYS_WRITE:
        /* ecx is unsigned here; a huge length fails the user_ok range
         * check on the wrap instead of overflowing the console loop. */
        if (!user_ok((const void *)r->ebx, r->ecx)) { r->eax = -1; return; }
        con_write((const char *)r->ebx, r->ecx);
        r->eax = 0;
        return;
    case SYS_CLEAR:
        con_clear();
        r->eax = 0;
        return;
    case SYS_SPAWN:
        /* sched_spawn reads at most PROG_NAME bytes of the name. */
        if (!user_ok((const void *)r->ebx, PROG_NAME)) { r->eax = -1; return; }
        r->eax = sched_spawn((const char *)r->ebx);
        return;
    case SYS_PS: {
        /* ps_snapshot writes at most NTASK-1 rows, whatever max says. */
        u32 want = (u32)r->ecx;
        if (want > NTASK) want = NTASK;
        if (!user_ok((void *)r->ebx, want * sizeof(struct ps_entry))) {
            r->eax = -1;
            return;
        }
        r->eax = ps_snapshot((struct ps_entry *)r->ebx, r->ecx);
        return;
    }
    case SYS_UPTIME:
        r->eax = sched_uptime();
        return;
    case SYS_MEM:
        if (!user_ok((void *)r->ebx, sizeof(struct mem_info))) {
            r->eax = -1;
            return;
        }
        frame_stats((struct mem_info *)r->ebx);
        r->eax = 0;
        return;
    case SYS_IRQ_ENABLE:
        /* The pic mask and the idt are kernel territory; the driver that
         * owns the line asks here. The stub is empty by design: waking
         * the waiter is irq.c's job, and the driver clears the device's
         * own interrupt state once it runs. Claiming the line is what
         * moves its eoi from the kernel to the driver (sys_irq_eoi).
         * irq_no_ok first: irq.c indexes its tables by the line number,
         * and a bogus one would shift past the mask (1u << 16+) and poke
         * pic ports that belong to nobody. irq_kernel next: the clock,
         * keyboard, serial, mouse and cascade are the kernel's own, and
         * a claimed kernel line would strand its eoi. irq_claim last of
         * all is the exclusive act -- a line another live driver holds
         * is refused, and the claim runs before the pic line opens so a
         * refusal never unmasks hardware nobody owns. */
        if (!irq_no_ok(r->ebx) || irq_kernel(r->ebx) ||
            irq_claim(r->ebx) < 0) {
            r->eax = -1;
            return;
        }
        pic_irq_enable(r->ebx);
        irq_install(r->ebx, net_irq_stub);
        /* The driver that wins this line has just reset the card, which
         * is also what stops the dead driver's DMA -- so the frames the
         * previous claimant stamped through sys_v2p are quiet now and
         * can go back to the pool. */
        dma_release(r->ebx);
        r->eax = 0;
        return;
    case SYS_IRQ_EOI:
        /* The other half of owning a line: the driver quieted its device,
         * now the pic may re-arm it. The kernel skipped the eoi on
         * delivery exactly so this could happen in the right order -- by
         * the owner, and nobody else: an eoi from a stranger would
         * re-arm a line its driver may still be quieting. irq_no_ok
         * matters as much as it does above: pic_eoi would happily ack a
         * line 16+ (or a slave ack for 8-15 that never fired) and strand
         * in-service bits. */
        if (!irq_no_ok(r->ebx) || !irq_owned_by(r->ebx, cur)) {
            r->eax = -1;
            return;
        }
        pic_eoi(r->ebx);
        r->eax = 0;
        return;
    case SYS_V2P: {
        u32 pa = v2p(r->ebx);
        r->eax = pa;
        /* A task that claims a line is telling the kernel which card it
         * drives, so every machine address it converts afterwards is a
         * frame the card may still write into after the task dies. Pin
         * it (dma.h) -- a device page above the span is the card's own
         * register window, not a frame at all. */
        if (pa && pa < SPAN) {
            int line = irq_line_of(cur);
            if (line >= 0) dma_pin(line, pa);
        }
        return;
    }
    case SYS_MMIO:
        /* Opening a device window is a driver's act, not a consumer
         * good: the window is the card's till, and whoever holds it can
         * aim the card's DMA at any physical page -- the kernel's
         * included, with no page table in the way. So the same identity
         * rule SYS_V2P applies on the machine-address side applies here
         * on the register side: no claimed line, no window. The range
         * half (mmio_pa_ok) keeps the RAM under the PCI hole out;
         * mmio_map answers 0, the same refusal a failed map gives. */
        if (!mmio_allowed(r->ebx, irq_line_of(cur))) {
            r->eax = 0;
            return;
        }
        r->eax = mmio_map(r->ebx);
        return;
    }
    r->eax = -1;                      /* unknown syscall number */
}
