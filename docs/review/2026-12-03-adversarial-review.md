> 存档：2026-12-04 自 /tmp/audit_tasks/pomelo.report.md 原样复制（返工落地轮；门禁日志原在 /tmp/audit_tasks/pomelo.gate.log）。

# pomelo 对抗审查报告（dispatch 2026-12-03）

- 仓库：/home/cui/workspaces/pomelo，HEAD `7024076`（`git log --oneline -3`：`7024076 test: retry the gate once on a load flake` / `781de2f docs: tick codex audit fixes` / `ca37013 docs: sync guides to irq dma and spawn fixes`）
- 审查方式：只读，未改仓库任何文件；构建在 /tmp/pomelo-gate 独立目录进行
- 全量门禁日志：/tmp/audit_tasks/pomelo.gate.log

## 门禁亲跑

实跑 configure + build + ctest（gcc 15.2.0，QEMU i386）：

```
CONFIGURE_EXIT=0   （-- Configuring done / POMELO_CAN_LINK_M32 - Success）
BUILD_EXIT=0       （ninja 100/100 步全绿；6 条 ld RWX LOAD segment 警告，见 P2-6）
CTEST_EXIT=0
100% tests passed, 0 tests failed out of 19
Total Test time (real) =  79.47 sec
```

19 个用例逐一通过：fresh-image + 7 个 QEMU 冒烟（smoke 7.07s / smoke-ps2 2.98s / smoke-mouse 13.26s / smoke-net 5.44s / smoke-clear 17.99s / smoke-reboot 17.06s / walkthrough 14.92s）+ 11 个 unit（unit-fs / unit-net / unit-irq-guard / unit-mmio-guard / unit-tty-puts / unit-spawn-cap / unit-pdir-free / unit-irq-release / unit-dma / unit-frame-nest / unit-mkfs）。无失败详情可贴（全部通过）。

## 三类必查

### ① 注释语言 —— PASS

扫描方法：自写扫描器（先掩蔽 C 字符串/字符字面量再走 `/* */`、`//`、`#`、`;` 注释，标非 ASCII），覆盖 git 追踪的全部 86 个源文件（.c/.h/.S/.s/.sh/.ld/.py），并用 `grep -rnP '[^\x00-\x7F]'` 对 kernel/ servers/ apps/ boot/ tools/*.sh tests/ 交叉复核；另手工查了 CMakeLists.txt、.github/workflows/*.yml、docs/.vitepress/*.mts、theme/*.css 的注释。

- **非英文注释：0 个文件，0 行。**
- 全部源码仅 2 处非 ASCII 字符，均为英文文本里的破折号（U+2014），不是语言违规：
  - kernel/mm/paging.c:7（C 注释内英文破折号）
  - .github/workflows/ci.yml:3（shell 注释内英文破折号）
- 中文只出现在 docs/zh/**、README.zh.md、docs/.vitepress/config.mts 的 zh 标签字符串里——是面向用户的文档/界面文案，不是代码注释，属有意为之。

### ② 文档与代码一致性

实测基线：`docs/guide/*.md` = 18 页，`docs/zh/guide/*.md` = 18 页且同名一一对应（diff 为空）；`ctest -N` = 19；`find kernel -type f` = 30 文件 2196 行，boot 5 文件 199 行，合计 **35 文件 / 2395 行**；从 /tmp 跑 `tools/docs-chapters.sh check` 输出 `checked 38 baseline pages against 38 built pages`，exit 0；vitepress pin ^1.6.4 → lock 1.6.4，与 npm dist-tags（latest=1.6.4）一致。

逐条不符（file:line 均为声称处 vs 实测）：

1. **todo.md:5** — 开着的 BLOCKED 项验收写「save/check **34 页**零漂移」，实测基线 38 页；同文件 todo.md:58 自己写着「34→38」，todo.md:35/56 也已用 38。唯一一条未闭环项的验收标准过期，照它执行会误判回归。
2. **todo.md:13-15** — 「英文 17 页 / 中文 17 页」「16 章双语配对」，实测 18/18 页（glossary + architecture + 01–16）。历史记录口径，但照它数页数会数错。
3. **docs/审计-文档一致性.md:171**（及 :36、:115 同口径）— 「17 ctest registrations」，实测 19：unit-dma（CMakeLists.txt:254）与 unit-frame-nest（:266）落地后未回填，unit-mkfs 也已从 :251 移到 :272。
4. **docs/审计-文档一致性.md:169** — 「33 files / 2194 lines (kernel 28 @1995)」，实测 35/2395（kernel 30/2196）；而教材 docs/guide/intro.md:20 写的正是 35/2395，与实测完全吻合——审计表落后于教材，教材才是对的。
5. **docs/审计-文档一致性.md:175** — 「sidebar 20 links each」，实测每侧 18 条（config.mts:19-28/33-37/42-47/52 = 8+4+5+1），同行自己又写「18/18 guide pages paired」，同句自相矛盾。
6. **docs/审计-文档一致性.md:40** — 「README.md:102、README.zh.md:91」，实测 `pnpm --prefix docs run dev` 在 README.md:106、README.zh.md:94（该行在「已核一致」抽样节，按其自述政策是要跟着走的现行行号）。
7. **README.md:20 / README.zh.md:18** — ctest 注释只列 7 个 QEMU 冒烟项，11 个 unit + fresh-image fixture 在两份 README 零出现（grep 'unit' 无命中）。不算错但读者会误判测试覆盖面。
8. **docs/review/2026-11-01-code-review.md 行号漂移**（内容主张均属实，行号多处失效）：
   - :21 六处 user_ok 声称 :43/:47/:58/:69/:74/:88，实测 :45/:49/:62/:72/:79/:90（+1~+5）
   - :28 fsrw.c:74 的 `if (b < 0)` 拦截现于 :87（+13）；shell.h:38 的 FS_REFUSED 现于 shell.h:66（**+28**）
   - :33 sock.c:259-264 现 sock_send_seg 在 :224-228（−35）；:42 sock.c:380/:436 现于 :298/:401（−33/−35）
   - :65 fsrw.c:83-87 的 do_commit 现 96-104（+13）；:53 的裸 `&inodes[m->arg0]` 写法已重构为 ino_at()（fsrw.c:35）
   - 准确无漂移的锚点也有（arp.c:34、char.c:28、syscall.c:62、cmd_fs.c:66-70），不是全盘作废
9. **docs/审计-文档一致性.md** 证据列漂移：:107(D2) intr.c:21-22→实 :26-27；:114(D9) irq.c:60-71→irq_release 实 :90（+30）；:161(E1) syscall.md:148-159→实 :177-197（+29）。
10. **docs/guide/paging.md:72** —「SYS_MMIO 拒绝 span 以下任何页、不做身份检查（any task may map any device page）」：与代码一致（kernel/mm/paging.h:22 只查 `pa >= SPAN`）。文档如实，但该「设计决定」的安全后果见 §③ P1。

核过为一致的锚点（抽全不抽偏）：intro.md:20 的 35/2395；syscall.md 的「fifteen」个系统调用（syscall.h SYS_YIELD=0..SYS_IRQ_EOI=14 = 15）；en/zh 18:18 配对；docs-chapters 38/38 零漂移；README 徽章指向的 nightly.yml/ci.yml/docs.yml 均存在且徽章可达（nightly - passing）；releases/tag/nightly 存在且指向 HEAD 7024076，资产与 nightly.yml 产出清单一致。

### ③ 安全

- **命令注入**：无。tools/*.sh 无 eval/反引号；全部 C 无 system()/popen()。nightly.yml:58 的 `${{ inputs.qemu_extra }}` 未加引号直接拼进 shell 命令行，是 workflow_dispatch 输入到 shell 的注入面（见 P2-5）。
- **路径逃逸**：无实际暴露。mkfs.c:62 用种子目录项拼路径，但种子目录被 CMakeLists.txt:99/:133 钉死为仓内 `tools/mkfs/seed`，遍历项受控；mkfs 输出写 argv[1] 属宿主工具正常行为。
- **凭据泄漏**：无。全仓无明文密钥/token；.github/workflows 仅使用 `github.token`（docs.yml:14 id-token、nightly.yml:87 GH_TOKEN），标准用法。
- **无界输入放大**（详见分级）：
  - ②提到的用户态 IPC 回复信任链（shell.c:52-53、fsio.c:42、netsh.c:130）——`struct msg.arg0` 是 `int`（kernel/ipc/ipc.h:15），可负；`ipc_send`（kernel/ipc/ipc.c:29-31）不校验发送方身份，任意任务可给任意收件箱投递消息。合法服务端本身不会发负值（tty.c:33 的 arg0 来自 :57 的长度钳制），但 shell 的 `sys_recv` 不筛来源，伪造消息可被当作服务端回复读走。
  - nic.c:137 接收描述符长度未做上界钳制（下界由 net.c:29/:32 拦）。
  - frame_free 无物理地址上界校验（当前调用面到不了，防御纵深缺失）。

## 分级发现

### P0（无）

门禁 19/19 全绿、无凭据泄漏、无命令注入、无可直接利用的内核提权路径。

### P1

**P1-1 SYS_MMIO 无属主门禁，环形 3 可借总线主控 DMA 写内核内存（信任边界设计缺口）**

- kernel/syscall/syscall.c:155-157：
  ```c
  case SYS_MMIO:
      r->eax = mmio_map(r->ebx);
      return;
  ```
- kernel/mm/paging.h:22：`static inline int mmio_pa_ok(u32 pa) { return pa >= SPAN; }` — 只查下界，无上界、无属主。
- kernel/mm/paging.c:63-77：`mmio_map` 对 `pa >= SPAN` 一律建 `PTE_P|PTE_RW|PTE_US` 映射。

精确调用链（对照同一文件里做对了的 SYS_V2P）：
1. 任意 ring-3 任务 `SYS_MMIO(网卡 MMIO 物理址 ≥16MB)` → syscall.c:156 → mmio_map 建用户可写映射，无任何能力检查。
2. 该任务经窗口改写 e1000 的描述符基址寄存器（RDBA/TDBA）→ 网卡总线主控 DMA 按寄存器里的**物理地址**直读直写内存，**不经过任何任务的页表**。
3. DMA 目标可以是 span 以下的内核内存（帧位图、任务表）——SYS_MMIO 拒 <SPAN 的页映射，但拦不住设备替你写 <SPAN。内核内存被改写，无缺页、无日志。
4. 对照：SYS_V2P（syscall.c:141-153）在同函数里要求 `irq_line_of(cur) >= 0` 才 `dma_pin`（:149-151）——作者在 DMA 侧建了 IRQ 属主门，MMIO 侧却完全敞开，信任姿态不一致。
5. docs/guide/paging.md:72 自己写明「It checks no *identity*, though: any task may map any device page」——文档如实记录了决定，但只论证了「设备内存不是私有财产」，未考虑「拿到设备窗口 = 拿到设备 = 拿到它的 DMA」，而 DMA 可以越过页表打内核。另外 mmio_pa_ok 无上界：QEMU 默认 128MB 内存下，16MB~128MB 的普通 RAM 也满足 `pa >= SPAN`，与 paging.c:58-62 注释「span 以上是设备内存」的前提不符。

为什么是问题：这是唯一一条 ring-3 触达内核内存的现实通路（probe 的「碰内核内存就死」防线拦不住借道设备）。当前系统内任务全部来自固定注册表、相互信任，故实际风险是设计层面的；但 SYS_V2P/dma_pin/irq 属主体系的存在说明本项目**有意**按「驱动须持线」建模，MMIO 是这套体系上漏掉的一扇门。

修法一句话：SYS_MMIO 加与 SYS_V2P 同款的门——`irq_line_of(cur) >= 0` 才允许建映射（或按 IRQ 属主校验该 pa 属于已认领设备），并给 mmio_pa_ok 补上界。

### P2

**P2-1 frame_free 无物理地址上界校验（防御纵深）**
- kernel/mm/frame.c:46-56（`unmark(pa / 4096)` 在 :53；位图 `static u8 used[NFRAMES/8]` 512 字节在 :14，`first_free` 紧随其后在 :15）。pa ≥ 16MB 时 `used[f>>3]` 越界写，恰好先踩 first_free。
- 为什么是问题：pdir_free 对 ≥SPAN 的 PTE 跳过、dma_pinned 提前返回，当前调用面到不了，但这是唯一没有下界也没上界的位图入口，未来一处调用疏忽就是静默内存腐坏。
- 修法一句话：frame_free 开头加 `if (pa >= FRAME_TOP) return;`。

**P2-2 nic_sweep 不钳制接收描述符长度**
- servers/net/nic.c:135-141：`net_rx(rx_bufs[rx_head], rx_ring[rx_head].len)`（:137），缓冲区仅 `RX_BUF=2048`（net.h:92，rx_bufs 定义 nic.c:18），len 是 u16 最大 65535。
- 为什么是问题：网卡报异常大 len（硬件故障/恶意卡/描述符踩写）时，net_rx 可越过 2048 字节缓冲读至多 ~63KB 陈旧内存并当包解析；net.c:28-37 只拦下界（len<14、ARP<42），无上界。
- 修法一句话：`net_rx(rx_bufs[rx_head], rx_ring[rx_head].len & (RX_BUF - 1))` 或显式 `len > RX_BUF ? 拒收`。

**P2-3 用户态 IPC 回复长度字段裸信任（负值 → memcpy 巨量）**
- apps/shell/shell.c:52-53：`int n = m.arg0 < max - 1 ? m.arg0 : max - 1; memcpy(buf, m.data, n);` — arg0 为 int（ipc.h:15），负值直接当 size_t 用。
- apps/shell/fsio.c:42：`memcpy(buf, r.data, r.arg0);`；apps/netsh/netsh.c:130：`req_send(sock, m->data, m->arg0);`
- 为什么是问题：ipc_send 不验发送方（ipc.c:29-31），shell 的 sys_recv 不筛来源；系统内任一任务发一条 MSG_TTY_GETLINE 且 arg0=-1 的伪造消息，shell 在 getline 等待期会收到它并做 4GB memcpy——ring-3 自崩（任务被 task_fault 回收），是 DoS/健壮性问题，无提权（今天也没有不可信任务加载器）。
- 修法一句话：三处消费前钳 `n = n < 0 ? 0 : (n > MSG_DATA ? MSG_DATA : n)`（fs/net 服务端已有同款钳制，客户端补齐）。

**P2-4 文档计数与审计台账漂移（②全表）**
- 代表：todo.md:5「34 页」（实测 38，且与 todo.md:58 自述矛盾）；docs/审计-文档一致性.md:171「17 测」（实测 19，CMakeLists.txt:254/:266 未回填）、:169「33 files/2194 行」（实测 35/2395，intro.md:20 才是对的）、:175「sidebar 20」（实测 18）；README.md:20 ctest 注释漏 11 个 unit。
- 为什么是问题：审计台账是按行号复核的工具，行号/计数失效会让下一轮审计复核错对象；BLOCKED 项验收标准过期会让闭环判断失真。
- 修法一句话：跑一次 `docs-chapters check` 后批量回填 todo.md 与两份审计文档的计数/行号（历史存证行按其政策加「已漂移」注记即可）。

**P2-5 nightly.yml 的 qemu_extra 未引号插值**
- .github/workflows/nightly.yml:57-58：`$${{ inputs.qemu_extra }}` 直接拼进 `run: |` shell。
- 为什么是问题：workflow_dispatch 输入未加引号进入 shell，持 dispatch 权限者可注入任意命令（自助仓库里即自伤，属加固项）。
- 修法一句话：写成 `sh -c 'exec ... "$@"' _ "$NIGHTLY_QEMU_EXTRA"` 或至少加双引号。

**P2-6 链接器 RWX LOAD segment 警告（6 条）**
- 构建日志 53/57/64/79/98/123 行：ufs/utty/unetsh/ushell/unet/kernel 各一条 `has a LOAD segment with RWX permissions`。
- 为什么是问题：教学内核的 loader 段同时可写可执行，弱化了「代码段只读」这一课的正确示范（QEMU 不禁，真实硬件 W^X 策略会拒）。
- 修法一句话：链接脚本把 .text 与 .data/.bss 分到不同 PHDR（或加 `-Wl,--no-warn-rwx-segments` 并在教材注明取舍）。

**P2-7 nightly 双机腿在同机并发会抢宿主端口**
- .github/workflows/nightly.yml:32-33（matrix [q35, pc]）+ :50-51（两腿都跑 ctest，含 smoke-net 绑定 hostfwd tcp:2323/udp:2325）。
- 为什么是问题：若 vars.CI_RUNNER 指向单台自托管 runner，两腿并行会在宿主端口上相撞假红。
- 修法一句话：给 job 加 `concurrency: { group: pomelo-nightly, cancel-in-progress: false }` 或 max-parallel: 1。

**P2-8 tools/smoke.sh netargs 变量未引号展开**
- tools/smoke.sh:17-18 定义多行 `netargs`，:29 处 `$netargs`（不带引号）按空白分词拼接——当前值无空白敏感项所以无害，属易踩雷写法。
- 修法一句话：改用数组或 `set --` 传参后 `"$@"` 展开。

## 结论

**需返工（轻量）**——P1 的 SYS_MMIO 属主缺口与既有「驱动须持 IRQ 线」的设计自相矛盾、且是唯一 ring-3 打内核的通路，一行门禁即可闭合；其余 P1 之外均为文档回填与加固项，门禁 19/19 全绿说明功能面是健康的。
