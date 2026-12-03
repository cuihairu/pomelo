# Pomelo

<p align="center"><a href="https://cuihairu.github.io/pomelo/"><img src="https://img.shields.io/badge/docs-blue" alt="docs"></a> <a href="https://github.com/cuihairu/pomelo/actions/workflows/nightly.yml"><img src="https://github.com/cuihairu/pomelo/actions/workflows/nightly.yml/badge.svg" alt="nightly"></a></p>

> **English** | [中文](README.zh.md)

> A microkernel written in C — small enough to read in one sitting, built for learning how kernels work.

Pomelo is a small i386 kernel for studying OS internals on your own, built as a **logical microkernel**: the
kernel only does five things (interrupt dispatch, scheduling, IPC, a syscall
gate, paging). Everything else — the file system, the terminal, the shell, the
network — runs as separate tasks on top of message passing, and every one of
them lives in its own ring 3 address space. It boots straight from QEMU with no
bootloader to install.

## Quick start

```sh
cmake -B build && cmake --build build
ctest --test-dir build          # boots in QEMU: the serial shell, the PS/2 keyboard, the mouse, the network, the screen wipe, the reboot and the walkthrough; plus 12 host-side unit tests over the same boundary guards
```


## Test scope by change type

What you run depends on what changed — a one-line docs edit should not
trigger a build at all. The main CI workflow's `paths-ignore` already skips
docs-only pushes; any code change makes CI run the full suite.

1. **Docs-only changes** (`*.md`, `docs/**`, images): no build. The main CI
   workflow's `paths-ignore` already skips these paths.
2. **Code changes**: CI runs the full suite. For a fast local loop, run only
   the tests you touched — `ctest -R '<the test you touched>'`.

## Run it locally

QEMU is the only runtime dependency:

| OS | install |
| --- | --- |
| Ubuntu / Debian | `sudo apt install qemu-system-x86 qemu-utils` |
| Fedora / CentOS | `sudo dnf install qemu-system-x86` |
| macOS | `brew install qemu` |
| Windows | `winget install qemu` |

Confirm with `qemu-system-i386 --version`, then pick a mode:

```sh
# serial mode: the shell lands in your terminal (quit: Ctrl+A, then X)
qemu-system-i386 -M pc -kernel build/kernel -hda build/pomelo.img -nographic

# display mode: a real window, keyboard input via the emulated PS/2
qemu-system-i386 -M pc -kernel build/kernel -hda build/pomelo.img
```

`-M pc` is spelled out on purpose: `qemu-system-i386` already boots its default
`pc` machine, whose primary IDE disk this ATA driver reaches — swap in `-M q35`
and the disk moves behind AHCI, out of reach. The fs server prints a note and
answers every request with `fs: no disk`, so the shell stays usable. The
[nightly workflow](https://github.com/cuihairu/pomelo/actions/workflows/nightly.yml)
boots both machines every day and ships the serial log and a boot
screenshot with its [release](https://github.com/cuihairu/pomelo/releases/tag/nightly).

## Layout

Each directory is one concept, and the book follows the same order. The split
is the point: `kernel/` holds only the five mechanisms every task must pass
through, `servers/` holds the user-space services, and apps reach them purely
by passing messages. The kernel never parses a disk format; the file system
lives outside it so that a disk bug has to get through IPC before it can hurt
anyone. And a crashed service comes back the way it was born: `spawn` asks by
name, the kernel rebuilds it in its old seat — same task id, same senders
still addressing it. The one piece of hardware the kernel does own is the
console — its own category, not one of the five mechanisms. `kernel/char.c`,
`kernel/mouse.c` and `kernel/vga.c` are the platform-console policy: the
keyboard, mouse and serial interrupts land there because handlers must run
in the one address space every cr3 maps, and they turn each keystroke and
each motion sample into a message for the tty service — output is one
syscall away.

```
boot/       From power-on to the first line of C: multiboot, GDT, IDT, PIT.
kernel/     The microkernel: the five mechanisms — interrupts, scheduling,
            IPC, syscalls, paging. Console hardware is its own category
            here, not one of the five: char.c, mouse.c and vga.c feed the
            tty service and render the screen.
servers/fs/ A file server and its tiny on-disk format (superblock + inodes).
servers/tty/ A terminal server: kernel-delivered chars to a line buffer.
servers/net/ An e1000 driver, a minimal arp/ip/udp/tcp stack and a socket
            table, all in one ring 3 task.
apps/shell/ A REPL that talks to the services over IPC (runs at ring 3).
apps/probe/ The isolation probe: prints one line at ring 3, then reads
            kernel memory and rightly dies. Revivable with spawn.
apps/netsh/ The net service's first customer: two echo loops and one
            outbound greeting, driven by replies.
tools/mkfs/ The host tool that lays out the disk image.
docs/       The book (VitePress), one chapter per directory above.
```

## Documentation

The full text lives in `docs/` and is built with VitePress:

```sh
pnpm --prefix docs install
pnpm --prefix docs run dev
```

## License

MIT
