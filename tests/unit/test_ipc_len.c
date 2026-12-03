/* unit-ipc-len: the client-side reply clamp. ipc.h is a header of
 * pure inlines, so this test includes it directly and checks the rule
 * every client runs before memcpying a reply -- no production
 * translation unit needed. The fs and net services clamp on their
 * side; this is the other end of the same trust boundary: ipc_send
 * vets no sender, so a forged reply's negative length must never
 * reach a memcpy as a four-gigabyte size. */

#include <stdio.h>
#include <limits.h>

#include "kernel/ipc/ipc.h"

static int fails;
#define CHECK(cond, msg) do { \
    if (cond) printf("ok: %s\n", msg); \
    else { printf("FAIL: %s\n", msg); fails++; } \
} while (0)

int main(void) {
    CHECK(ipc_len_clamp(-1) == 0, "negative reply length clamps to 0");
    CHECK(ipc_len_clamp(INT_MIN) == 0, "the most negative length clamps to 0");
    CHECK(ipc_len_clamp(0) == 0, "zero length stays 0");
    CHECK(ipc_len_clamp(17) == 17, "an honest length passes through");
    CHECK(ipc_len_clamp(MSG_DATA) == MSG_DATA, "length at MSG_DATA kept");
    CHECK(ipc_len_clamp(MSG_DATA + 1) == MSG_DATA,
          "length above MSG_DATA clamped");
    CHECK(ipc_len_clamp(INT_MAX) == MSG_DATA, "a huge claimed length clamped");

    if (fails) { printf("unit-ipc-len: %d failure(s)\n", fails); return 1; }
    printf("unit-ipc-len: all ok\n");
    return 0;
}
