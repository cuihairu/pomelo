# Pomelo

<p align="center"><a href="https://cuihairu.github.io/pomelo/zh/"><img src="https://img.shields.io/badge/%E6%96%87%E6%A1%A3-blue" alt="文档"></a> <a href="https://github.com/cuihairu/pomelo/actions/workflows/nightly.yml"><img src="https://github.com/cuihairu/pomelo/actions/workflows/nightly.yml/badge.svg" alt="nightly"></a></p>

> [English](README.md) | **中文**

> 用 C 写的 i386 微内核——小到一次读完,足够自学内核知识。

Pomelo 是一个 i386 平台的简易内核,用来自学内核知识,一个**逻辑微内核**:内核只做五件事
(中断分发、调度、IPC、系统调用门、分页)。除此之外的一切——文件系统、终端、
shell、网络——都是跑在消息传递之上的独立任务,而且每一个都住在自己 ring 3 的
地址空间里。它用 QEMU 直接启动,不需要安装引导器。

## 快速开始

```sh
cmake -B build && cmake --build build
ctest --test-dir build          # 在 QEMU 中启动:串口 shell、PS/2 键盘、鼠标、网络、擦屏与重启、walkthrough 各测一遍;另有 12 个宿主侧单测覆盖同一批边界护栏
```

## 本地测试口径

跑什么取决于改了什么——改一行文档不该触发编译。主 CI workflow 的
`paths-ignore` 已跳过纯文档 push;任何代码改动都让 CI 跑全量。

1. **文档改动**（`*.md`、`docs/**`、图片）：不编译。主 CI workflow 的
   `paths-ignore` 已跳过这些路径。
2. **代码改动**：CI 跑全量。想本地快循环,只跑你碰过的测试——
   `ctest -R '<改动测试>'`。

## 本地跑起来

QEMU 是唯一的运行依赖:

| 平台 | 安装 |
| --- | --- |
| Ubuntu / Debian | `sudo apt install qemu-system-x86 qemu-utils` |
| Fedora / CentOS | `sudo dnf install qemu-system-x86` |
| macOS | `brew install qemu` |
| Windows | `winget install qemu` |

`qemu-system-i386 --version` 确认装好,然后选一种模式:

```sh
# 串口模式:shell 就在你的终端里(退出:先按 Ctrl+A,再按 X)
qemu-system-i386 -M pc -kernel build/kernel -hda build/pomelo.img -nographic

# 显示模式:开一个真窗口,键盘走模拟 PS/2
qemu-system-i386 -M pc -kernel build/kernel -hda build/pomelo.img
```

`-M pc` 是特意写明的:qemu-system-i386 本来就默认 `pc` 机型,主 IDE 盘这块 ATA 驱动
够得着;换成 `-M q35` 盘就挂到 AHCI 后面够不着了,fs 服务会打印一行提示,之后对每个
请求都回一句 `fs: no disk`,shell 照常能用。[nightly workflow](https://github.com/cuihairu/pomelo/actions/workflows/nightly.yml)
每天把两种机型各真跑一遍,串口记录和启动截图都挂在 [nightly release](https://github.com/cuihairu/pomelo/releases/tag/nightly) 里。

## 目录

每个目录对应一个概念,教材章节顺序与目录顺序一致。这道分界线本身就是重点:
`kernel/` 只放每个任务都绕不开的五个机制,`servers/` 住着用户态服务,应用想
办事只能发消息。内核不解析磁盘格式;文件系统放在内核外面,磁盘上的 bug
想伤到内核,得先挤过那扇 IPC 的门。崩掉的服务也按出生的方式回来:shell 敲
`spawn` 按名字请一遍,内核把它建回老座位——任务号不变,发往它的消息照走。
内核唯一拥有的硬件是控制台——它自成一分类,不算五个机制之一。
`kernel/char.c`、`kernel/mouse.c` 与 `kernel/vga.c` 是平台控制台策略:键盘、
鼠标和串口的中断落在这里——处理函数必须跑在每个 cr3 都映射的那一个地址
空间——由它们把每次击键、每份鼠标样本变成一条消息投给 tty 服务;输出则
反过来,一个系统调用就够。

```
boot/       从上电到第一行 C:multiboot、GDT、IDT、PIT。
kernel/     微内核本体:五个机制——中断、调度、IPC、系统调用、分页。控制台
            硬件在这里自成一分类,不算五个机制:char.c、mouse.c、vga.c 喂
            tty 服务并渲染屏幕。
servers/fs/ 文件服务,以及它那套极简磁盘格式(超级块 + inode)。
servers/tty/ 终端服务:内核送来的字符攒成行。
servers/net/ e1000 驱动 + 最小 arp/ip/udp/tcp 栈 + socket 表,同住一个
            ring 3 任务。
apps/shell/ 命令行 REPL,通过 IPC 与各服务对话(跑在 ring 3)。
apps/probe/ 隔离演示:在 ring 3 打一行招呼,然后伸手摸内核内存,
            当场被击杀;spawn 能按名字把它扶回来。
apps/netsh/ 网络服务的第一个客户:两条回显回路加一句出站问候,全部由
            回答驱动。
tools/mkfs/ 宿主机工具,负责铺好磁盘镜像。
docs/       教材(VitePress),一章对应上面一个目录。
```

## 文档

完整教材在 `docs/`,用 VitePress 构建:

```sh
pnpm --prefix docs install
pnpm --prefix docs run dev
```

## 许可

MIT
