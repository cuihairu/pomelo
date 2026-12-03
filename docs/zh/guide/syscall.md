# 06 · 系统调用门

对应代码:`kernel/syscall/`

## 服务为什么需要门

用户态任务想发消息、想阻塞、想重启机器,都必须请内核代办——因为这些事都需要
**内核特权**:写任务表、碰队列、访问硬件。请求内核的通道就是系统调用。

在真微内核里,这条通道由 CPU 特权级 + 跳转门硬件保证。Pomelo 的服务任务
早年全在 ring0,但**接口**从第一天就照做:一个软中断门 `int 0x80`,把“进
内核”这件事形式化下来。[第 14 章](/zh/guide/ring3)任务搬进 ring 3 时,这扇门
加上 `DPL=3` 就成了用户到内核的唯一通道——接口没改,只是门上挂了锁。

## 一张十五行的分发表

```c
enum {
    SYS_YIELD   = 0,   /* 让出 CPU */
    SYS_SEND    = 1,   /* 发送消息 */
    SYS_RECV    = 2,   /* 接收消息(可能阻塞) */
    SYS_IRQ_WAIT= 3,   /* 等待某个 IRQ */
    SYS_REBOOT  = 4,   /* 重启 */
    SYS_WRITE   = 5,   /* ebx=buf, ecx=len: 控制台输出,内核侧 */
    SYS_CLEAR   = 6,   /* 清屏 */
    SYS_SPAWN   = 7,   /* ebx=name: 按名字启动一个已注册程序 */
    SYS_PS      = 8,   /* ebx=buf, ecx=max: 任务表快照 */
    SYS_UPTIME  = 9,   /* 开机秒数:心跳倒回来 */
    SYS_MEM     = 10,  /* ebx=&mem_info: 帧位图,数一遍 */
    SYS_IRQ_ENABLE = 11, /* ebx=irq: 放行 PIC 脚,认领这条线 */
    SYS_V2P     = 12,  /* ebx=va: 虚拟到物理,给 DMA 描述符用 */
    SYS_MMIO    = 13,  /* ebx=pa: 映一页设备寄存器,返回虚拟地址
                        * (16 MiB span 以下的 pa 被拒:那是 RAM,不是设备) */
    SYS_IRQ_EOI = 14,  /* ebx=irq: 重排这条自己认领的线 */
};
```

内核侧按号分派——但**每一个跨过门口的指针都先过校验**。参数走寄存器(eax=号,ebx/ecx=参),返回值写回 eax。校验只有一个助手 `user_ok`:范围必须落在用户区,且它踩到的每一页都必须在**调用者自己**的页目录里映射着;否则一个坏指针崩的是**内核**,而不是递上它的那个任务(`kernel/syscall/syscall.c:27-36`):

```c
static int user_ok(const void *p, u32 len) {
    u32 a = (u32)p, b = a + len;
    if (b < a) return 0;                       /* 回绕 */
    if (a < USER_BASE || b > USER_STACK_TOP) return 0;
    while (a < b) {
        if (!v2p(a)) return 0;                 /* 洞:这一页没映射 */
        a = (a & ~0xFFFu) + 4096;
    }
    return 1;
}
```

```c
void syscall_entry(struct regs *r) {
    switch (r->eax) {
    case SYS_YIELD:
        sched_tick();                 /* 轮转:把 CPU 交给下一位 */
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
        irq_wait(r->ebx);             /* ebx 是 IRQ 掩码 */
        r->eax = 0;
        return;
    case SYS_REBOOT:
        reboot_now();                 /* 往 0x64 口打一拍,重启 */
        return;
    case SYS_WRITE:
        /* 这里的 ecx 是无符号;巨长会在 user_ok 的范围检查上撞回绕而败,
         * 而不是把控制台循环撑爆。 */
        if (!user_ok((const void *)r->ebx, r->ecx)) { r->eax = -1; return; }
        con_write((const char *)r->ebx, r->ecx);   /* 控制台归内核管 */
        r->eax = 0;
        return;
    case SYS_CLEAR:
        con_clear();
        r->eax = 0;
        return;
    case SYS_SPAWN:
        /* sched_spawn 至多读 PROG_NAME 个字节的程序名。 */
        if (!user_ok((const void *)r->ebx, PROG_NAME)) { r->eax = -1; return; }
        r->eax = sched_spawn((const char *)r->ebx);
        return;
    case SYS_PS: {
        /* ps_snapshot 至多写 NTASK-1 行,不管 max 说什么。 */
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
        /* PIC 掩码和 IDT 都是内核地盘,握着线的驱动来这里开口子。
         * 挂上的桩是空的:唤醒人是 irq.c,设备自己的中断状态由驱动
         * 清。认领这个动作把这条线的 EOI 从内核挪给驱动(sys_irq_eoi),
         * 电平触发下得先让设备闭嘴再重排 8259。三道门挤在一个条件里,
         * 硬件直到三道全过才被碰,一次拒绝留下的 PIC 和来时一模一样:
         * irq_no_ok 要先来(irq.c 按线号索引自己的表,一个越界的号
         * 会把掩码(1u << 16+)甩出边界,戳到不属于任何人的 PIC 端口),
         * 然后 irq_kernel(时钟、键盘、串口、鼠标和级联是内核自留的,
         * 认领内核线会把它的 EOI 钉死),最后才是 irq_claim——排他的
         * 动作:别的活驱动握着的线会被拒。认领赶在 pic_irq_enable 之前,
         * 也是同一个道理。 */
        if (!irq_no_ok(r->ebx) || irq_kernel(r->ebx) ||
            irq_claim(r->ebx) < 0) {
            r->eax = -1;
            return;
        }
        pic_irq_enable(r->ebx);
        irq_install(r->ebx, net_irq_stub);
        /* 赢下这条线也意味着卡刚被重置——而重置正是掐断死驱动 DMA
         * 的那一手。前任经 sys_v2p 盖过章的帧如今都安静了,在这里归还
         * 给帧池(dma_release),赶在本驱动给自己盖章之前。 */
        dma_release(r->ebx);
        r->eax = 0;
        return;
    case SYS_IRQ_EOI:
        /* 认领的另一半:驱动让设备闭了嘴,现在 PIC 才可以重排。内核
         * 投递时故意跳过 EOI,就是为了把顺序留给这里的驱动——由主人
         * 发,而且只由主人发:陌生人的 EOI 会把一条人家还没闭嘴的线
         * 重新武装,第二道门(irq_owned_by)防的就是这个。少了同样的
         * 范围检查,pic_eoi 会痛快地给一条 16 号以上的线发 EOI——
         * 或者给一次从未触发过的 8-15 从芯片发——把 in-service 位
         * 钉死在那儿。 */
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
        /* 握着一条线,就是任务向内核申报自己在开哪张卡:此后它换来的
         * 每个机器地址,都是任务死后卡可能还在写的帧。真帧在此盖章
         * (dma_pin),好让它活得过驱动;16 MiB span 之上的页是卡自己的
         * 寄存器窗口,根本不是帧。 */
        if (pa && pa < SPAN) {
            int line = irq_line_of(cur);
            if (line >= 0) dma_pin(line, pa);
        }
        return;
    }
    case SYS_MMIO:
        if (!mmio_allowed(r->ebx, irq_line_of(cur))) {
            r->eax = 0;                     /* 无线,或 RAM:不开窗 */
            return;
        }
        r->eax = mmio_map(r->ebx);
        return;
    }
    r->eax = -1;                      /* 没这个号 */
}
```

## 用户态的调用约定

服务任务不能直接调 `ipc_send`,而是走同一个 `gate` 助手把参数塞进寄存器、触发 `int 0x80`,每个调用号在它那上面套一行包装:

```c
/* 用户态:只走 int 0x80 这一扇门进内核。 */
static inline i32 gate(int n, int a, int b) {
    i32 ret;
    __asm__ volatile("int $0x80"
        : "=a"(ret) : "a"(n), "b"(a), "c"(b) : "memory");
    return ret;
}
static inline int  sys_send(int dst, struct msg *m) { return gate(SYS_SEND, dst, (int)m); }
static inline int  sys_recv(struct msg *m)          { return gate(SYS_RECV, (int)m, 1); }
...
static inline u32  sys_mmio(u32 pa)                 { return gate(SYS_MMIO, (int)pa, 0); }
...
static inline void sys_send_wait(int dst, struct msg *m) {
    while (sys_send(dst, m) < 0) sys_yield();      /* 队列满了就重试,而不是丢 */
}
```

(`...` 截掉的是另外十三个号——每一个都是同样的一行;后面跟 `sys_send_wait`,是所有请求/应答调用方共用的重试循环。)

`int 0x80` 让 CPU 转到 IDT 第 128 项——我们在 `idt_init` 里把它接到
`intr_stub_128`。桩补一个假的错误码、压上向量号,跳进 `intr_common` 保存
`regs` 现场,交给 `intr_dispatch`;它认出 0x80 才转手 `syscall_entry`。
这条路径和[中断章](/zh/guide/interrupts)用的是同一套桩机制,只是入口不同。

## 一扇门,而不是一堆函数

值得强调:Pomelo 的任务和内核之间**只有这十五个调用**。读文件、按键,统统
不经过系统调用,而是服务与服务之间的消息(走 `SYS_SEND`/`SYS_RECV`);
`SYS_WRITE`/`SYS_CLEAR` 是仅有的例外——屏幕归内核管,任务想说话只有这一个
出口(缘由见[第 14 章](/zh/guide/ring3))。最新的四个(11–14)是网卡驱动住进
ring 3 时添的:开中断线、确认收讫、DMA 描述符的物理地址、设备寄存器的映射——
驱动要的特权,内核一概不白给,一次一个门。四个里如今有两个改答 int
(`sys_irq_enable` 和 `sys_irq_eoi` 从 void 改成了 int),服务看得见拒绝,
不用把失败当成功来猜。`SYS_V2P` 也不再是单纯的翻译:内核交给握线任务的机器
地址,是任务死后卡可能还在写的帧,所以真帧要盖章(`dma_pin`,按帧基址去重),
`frame_free` 见了盖章的帧拒不放手——下一次 `frame_alloc` 就不会把卡还在涂的
那一页发给新任务。章要等这条线被再次认领时才收回:net 死了,帧保持占用;下一轮
bringup 重置卡(这一手恰好停掉旧 DMA)、认领线,`SYS_IRQ_ENABLE` 在成功路径上
归还死驱动的帧——盖章必须先摘,否则守卫会把自己的 free 吞掉,帧被永远攥住。
若这条线再没人认领,大约十帧就永远钉在那里,这是内核故意的取舍:宁可漏掉几帧,
也不让一张卡覆写活任务的内存。系统调用表越小,内核越小;内核越小,
越接近微内核的本来面目。

## 本章文件

```
kernel/syscall/syscall.h   调用号与用户态 inline 包装
kernel/syscall/syscall.c   int 0x80 入口与分发表
```

下一章进入用户态世界:[磁盘格式](/zh/guide/disk-format)。
