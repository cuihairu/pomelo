#ifndef POMELO_IPC_H
#define POMELO_IPC_H

#include "../types.h"

#define MSG_DATA 56      /* payload bytes carried per message */
#define MSGQ_CAP 16      /* deep enough for one shell output burst */

/* Fixed-size messages: no allocation, no lifetime questions. The `type`
 * field selects the protocol (see servers/fs/fs.h, servers/tty/tty.h);
 * args and data mean whatever the two endpoints agree on. */
struct msg {
    int src;             /* filled in by the kernel on send */
    int type;
    int arg0, arg1, arg2;
    char data[MSG_DATA];
};

struct msgq {
    struct msg buf[MSGQ_CAP];
    int head, count;
};

/* A reply's length crosses the trust boundary exactly as much as a
 * request's: ipc_send vets neither the sender nor the fields, so any
 * task can hand any mailbox a message whose arg claims a length. A
 * client memcpying a reply clamps first -- the same rule the fs and
 * net services already apply on their side. Pure, so the unit test
 * shares the exact rule the clients run. */
static inline int ipc_len_clamp(int n) {
    if (n < 0) return 0;
    if (n > MSG_DATA) return MSG_DATA;
    return n;
}

void msgq_reset(struct msgq *q);
int  ipc_send(int dst, struct msg *m);       /* 0 ok, -1 queue full */
int  ipc_send_kernel(int dst, struct msg *m); /* same, signed by the kernel */
int  ipc_can_send(int dst);                  /* room for one more message? */
int  ipc_recv(struct msg *out, int block);   /* 0 ok, -1 if !block and empty */

#endif
