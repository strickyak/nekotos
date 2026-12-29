# NekotOS Fatal Crashes and Postmortem Analysis

This document describes how fatal crashes happen in NekotOS, how the
Copico-Bonobo Postmortem facility captures a full 16 KB RAM snapshot,
how to synthetically induce a crash for testing, and how to analyze
captured postmortem files with `tfr9/v5/build/tether -just-decode-pm`.

---

## 1. How Fatal Crashes Occur

All unrecoverable faults in NekotOS converge on `gFatal(const char* why, gword arg)`
in `kernel/kern.c`. There are two main ways execution reaches `gFatal()`:

1. **Software assertions and explicit fatal calls**
   - `gAssert(cond)` expands to `if (!(cond)) gFatal(__FILE__, __LINE__)`.
   - Kernel subsystems call `gFatal()` directly on unrecoverable errors, e.g.:
     - `gFatal("BONOBO", status)` — Bonobo portal command timed out waiting for `'b'` (`kernel/bonobo.c`).
     - `gFatal("SPSZ", size)` — outbound packet payload exceeded 64 bytes (`kernel/network.c`).
     - `gFatal("RECV CAST NOMEM", 0)` — out of 64-byte chunks (`kernel/network.c`).
     - `gFatal("LAMB", Vdg.sacrificial_lamb)` — stray write corrupted the guard byte (`kernel/irq.c`).

2. **6809 hardware trap interrupts (`SWI`, `SWI2`, `SWI3`, `FIRQ`)**
   - During `setup()` (`kernel/main.c`), NekotOS installs `JMP` relays at the
     CoCo 2 interrupt relay table (`$0100` `SWI3`, `$0103` `SWI2`, `$0106` `SWI`,
     `$010F` `FIRQ`, and matching CoCo 3 relays at `$FEEE..$FEFD`).
   - NekotOS also fills scratchpad `$0000..$000F` and wiped `.text.startup`
     code with `$3F` (`SWI` opcodes) so stray jumps into zeroed or recycled
     memory immediately trap.
   - Each trap handler stores the hardware stack pointer (`S`, pointing to the
     12-byte 6809 interrupt frame `CC, A, B, DP, X, Y, U, PC`) into
     `gKern.saved_stack_pointer` before calling `gFatal("SWI" | "SWI2" | "SWI3" | "FIRQ", saved_stack_pointer)`.

When `gFatal(why, arg)` runs:
1. IRQs are disabled (`orcc #$10`).
2. The display switches back to the text chat screen (`NowSwitchToChatScreen()`).
3. `FATAL <arg>: <why> $` is printed into the 4-line `STIFF` strip (`$0420..$049F`).
4. If built with `NET_TYPE=bonobo` and `POSTMORTEM=1`, `PostmortemTrigger()` runs (see below).
5. Finally, the CPU enters `FatalSpin()`, which loops forever incrementing the
   2-byte counter at `$0400..$0401` (visible as two rapidly spinning characters
   in the top-left corner of the screen).

---

## 2. How the Bonobo Postmortem Facility Works

For `for-16k-bonobo`, `nekotos/Makefile` enables `POSTMORTEM ?= 1` by default
(and `CONSOLE_MIRROR ?= 1`).

1. **6809 capture (`kernel/postmortem.c`):**
   - `gFatal()` calls `PostmortemTrigger()`. If `$0100` already holds the
     `SWI3` relay `JMP` and `gKern.postmortem_active` is `0`, it sets
     `gKern.postmortem_active = 1` and executes `swi3`.
   - The `SWI3` instruction pushes a fresh 12-byte register frame onto the
     hardware stack and jumps to the naked assembly entry `_gFatalSWI3_entry`.
   - Seeing `gKern.postmortem_active != 0`, `_gFatalSWI3_entry` jumps directly
     to `_PostmortemDump` without pushing anything onto the stack:
     - Disables IRQ and FIRQ (`orcc #$50`).
     - Saves `S` into `gKern.postmortem_sp` (leaving any earlier hardware trap
       frame at `gKern.saved_stack_pointer` completely untouched).
     - Writes command `247` (`PM_BEGIN`) to Bonobo `$FF68` (which aborts any
       in-flight or stalled `1..100` read on Bonobo and stops the NMI timer).
     - Streams all 16 KB of RAM (`$0000..$3FFF`) in 256 × 64-byte chunks using
       `164` (`100 + 64`), 64 data writes to `$FF6A`, and `246` (`PM_PUSH`).
     - Sends `245` (`PM_END`) and falls through to `_PostmortemSpin` (`$0400..$0401`
       spinner), still touching zero stack bytes.
   - Every wait loop for `'b'` has a bounded timeout so the CoCo still falls
     through to `_PostmortemSpin` cleanly if Bonobo is absent or unplugged.

2. **Bonobo RP2040 firmware (`tfr9/v5/firmware/products/bonobo24/bonobo.cpp`):**
   - Emits COBS+checksum frames `C_BONOBO_PM_BEGIN` (`153`),
     `C_BONOBO_PM_DATA` (`154`, `[addr_hi, addr_lo, 64 RAM bytes]`), and
     `C_BONOBO_PM_END` (`155`) over USB CDC ACM to `tether`.

3. **Tether + MCP (`tfr9/v5/host/cmd/tether/bonobo.go`, `nekotos/mcp/mcp.go`):**
   - Reassembles the 16 KB RAM image and immediately overwrites the WebSocket
     console shadow RAM so `http://localhost:8080/` (or `:8081/`) shows the
     exact `$0400..$05FF` crash screen.
   - Opens a short sideband TCP query (`"bonobo-pm-meta"`) to MCP on the same
     `-mcp` port to fetch the absolute `kernel_map` and `game_map` pathnames
     for the active kernel/game (installed by `nekotos/common.mk` and
     `create-submakefile.sh` alongside the `.decb` and `.game` files).
   - Writes `/tmp/postmortem-YYYYMMDD-HHMMSS-<hash>.pm` (override directory with
     `-pm_dir=...`) and prints the exact `-just-decode-pm` command on stderr.

---

## 3. Synthetically Inducing a Crash

NekotOS includes a built-in test game, `games/crash/game.c`, specifically for
testing fatal crashes and postmortem capture:

```c
#include "kernel/public.h"

void setup() {
  gNetworkLog("crash test: triggering SWI");
  asm volatile(
      "  lda #$12\n"
      "  ldb #$34\n"
      "  ldx #$5678\n"
      "  ldy #$9ABC\n"
      "  ldu #$DEF0\n"
      "  swi\n");
}

void loop() {}
```

To trigger it on a running CoCo 2:
1. If a game is currently running, press **BREAK** to return focus to the chat prompt.
2. Type `/R CRASH` and press **ENTER**.
3. The CoCo 2 will load `crash.<hash>.game`, execute `SWI` with those sentinel
   registers, print `FATAL <sp>: SWI $` in the `STIFF` strip, dump all 16 KB of
   RAM through Bonobo, and spin `$0400..$0401`.
4. `tether` will print the saved path, e.g.:
   ```text
   *** NEKOTOS POSTMORTEM SAVED: /tmp/postmortem-20261229-155341-1c99b9a54c2bf457.pm (16384 bytes, hash=1c99b9a54c2bf457) ***
   *** Maps: kernel="/home/strick/coco-shelf/build-frobio/pizga/Internal/NEKOTOS/kernel.for-16k-bonobo.1c99b9a54c2bf457.map" game="/home/strick/coco-shelf/build-frobio/pizga/Internal/NEKOTOS/crash.1c99b9a54c2bf457.map" ***
   *** Analyze with: tether -just-decode-pm=/tmp/postmortem-20261229-155341-1c99b9a54c2bf457.pm ***
   ```

To induce a software-only fatal in your own game or kernel code, call
`gFatal("MYERR", code)` or `gAssert(0)`. That exercises the `postmortem_sp`
(`SWI3`) frame without a prior hardware trap frame (`saved_stack_pointer == 0`).

---

## 4. Analyzing a Postmortem with `-just-decode-pm`

Run `tfr9/v5/build/tether` with `-just-decode-pm`:

```sh
tfr9/v5/build/tether -just-decode-pm=/tmp/postmortem-YYYYMMDD-HHMMSS-<hash>.pm
```

Because `tether` embeds the absolute `kernel_map` and `game_map` paths from MCP
into the `.pm` header, no extra flags are normally required. If you want to
override the embedded map paths (for example, when analyzing a dump copied from
another machine), pass `-linkmap` and/or `-game_map`:

```sh
tfr9/v5/build/tether \
  -just-decode-pm=/tmp/postmortem-YYYYMMDD-HHMMSS-<hash>.pm \
  -linkmap=/path/to/_kernel.decb.map \
  -game_map=/path/to/mygame.map
```

### Reading the Decoded Output

The decoder prints:
- **Header & Maps:** Capture timestamp, 8-byte kernel hash (verified against RAM `$0118..$011F`), and the kernel/game `.map` files used.
- **VDG Text Screen (`$0400..$05FF`):** All 16×32 characters decoded to ASCII, including the top spinner bar, `STIFF` log (`FATAL ...`), and chat/input lines.
- **`gKern` state:** `in_game`, `focus_game`, `focus_debug`, `nmi_handler`, `saved_stack_pointer`, `postmortem_sp`, `postmortem_active`, and `bonobo_busy`.
- **6809 Registers & Stack:**
  - *Hardware Trap Frame (`saved_stack_pointer`):* Shown whenever the crash began with a hardware `SWI`/`SWI2`/`SWI3`/`FIRQ`. Displays `PC` (symbolized via `.map`), `U`, `X`, `Y`, `D` (`A`/`B`), `DP`, `CC` (`[EFHINZVC]`), 6 instructions disassembled at `PC`, and symbolized stack words above the frame.
  - *Postmortem SWI3 Frame (`postmortem_sp`):* Captured inside `PostmortemTrigger()` at the end of `gFatal()`, useful for tracing back callers of `gFatal()` on software assertions.
- **Kernel Timers:** `gMono` (`seconds`, `decis`, `ticks`) and `gWall` (wall-clock date/time).
- **Hex Dumps:** Direct Page (`$0000..$00FF`) and Kernel Stack (`$0100..$0200`).

---

## 5. Postmortem File Format (`NKPM\x02`)

Each `.pm` file uses a tagged header so future postmortem formats can coexist:

| Offset | Size | Field |
| :--- | :---: | :--- |
| `0` | 5 | Magic + version: `"NKPM\x02"` |
| `5` | 1 | Reserved (`0x00`) |
| `6` | 2 | Big-endian `uint16` `meta_len` (JSON metadata byte length) |
| `8` | 8 | 8-byte NekotOS kernel hash (copied from RAM `$0118..$011F`) |
| `16` | 8 | Big-endian `uint64` Unix timestamp (seconds) |
| `24` | `meta_len` | UTF-8 JSON metadata (`kernel_map`, `game_map`, `kernel_target`, `game_name`) |
| `24 + meta_len` | `16384` | Raw 16 KB CoCo 2 RAM (`$0000..$3FFF`) |
