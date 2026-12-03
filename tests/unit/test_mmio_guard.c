/* unit-mmio-guard: the SYS_MMIO gate. Both halves live in mm/paging.h
 * as pure inlines, so this test includes that header directly and
 * checks the predicates the kernel itself runs -- no production
 * translation unit needed. The range half: everything below RAM_TOP is
 * RAM (the 16 MiB identity span is only its guarded prefix), the PCI
 * hole above it is device memory. The identity half: a window opens
 * only for a driver holding a claimed line -- a window onto a card is
 * a window onto its DMA, and that DMA knows no page table. */

#include <stdio.h>

#include "kernel/mm/paging.h"

static int fails;
#define CHECK(cond, msg) do { \
    if (cond) printf("ok: %s\n", msg); \
    else { printf("FAIL: %s\n", msg); fails++; } \
} while (0)

int main(void) {
    /* The range half. RAM below the hole never crosses into a task's
     * space: the 0x101000 the probe attack used, and just as much the
     * unguarded RAM between the span and RAM_TOP that the old rule
     * happily mapped as "device". */
    CHECK(!mmio_pa_ok(0), "pa 0 rejected");
    CHECK(!mmio_pa_ok(0x101000), "probe's 0x101000 rejected");
    CHECK(!mmio_pa_ok(SPAN - 1), "last identity page rejected");
    CHECK(!mmio_pa_ok(SPAN), "first unguarded RAM page rejected");
    CHECK(!mmio_pa_ok(0x4000000), "64MB RAM rejected");
    CHECK(!mmio_pa_ok(RAM_TOP - 1), "last RAM page rejected");
    CHECK(mmio_pa_ok(RAM_TOP), "the PCI hole begins");
    CHECK(mmio_pa_ok(0xFEBC0000), "the e1000's own window accepted");
    CHECK(mmio_pa_ok(0xF0000000), "top-of-space accepted");

    /* The identity half. No claimed line, no window -- even a hole
     * page; and a claimed line is no license to map RAM. */
    CHECK(!mmio_allowed(0xFEBC0000, -1), "a task with no line gets no window");
    CHECK(!mmio_allowed(0x101000, -1), "no line, and RAM refused anyway");
    CHECK(mmio_allowed(0xFEBC0000, 4), "a driver on line 4 maps its card");
    CHECK(!mmio_allowed(0x101000, 4), "a line is no license for RAM");

    if (fails) { printf("unit-mmio-guard: %d failure(s)\n", fails); return 1; }
    printf("unit-mmio-guard: all ok\n");
    return 0;
}
