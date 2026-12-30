# Plan: `nekotos-16k.pak` for CoCo 2 and CoCo 3 with Centipede 32z

This document explains how `.pak` software packs are built, mounted, and booted
in `tfr9/v5/`, and presents the design for a universal **`nekotos-16k.pak`**
that runs NekotOS-16K on **any CoCo 2 (≥16 KB RAM) or any CoCo 3** equipped
with a **Copico-Centipede 32z** tethered to `tfr9/v5/build/tether`.

---

## 1. How `.pak` Files Work in `tfr9/v5/`

A `.pak` file in `tfr9/v5/` is an **immutable stored-ZIP (`zip -0`) archive**
(or an unpacked development directory with the same layout), built by
`tfr9/v5/scripts/make-paks.sh` into `tfr9/v5/build/paks/<name>.pak`.

### 1.1 Anatomy of a `.pak`

| Member | Required? | Purpose |
| :--- | :---: | :--- |
| `manifest.txt` | Yes | Declarative `key = value` metadata read by `tether` on the PC (never executed; spec R18). Sets board compatibility and host-side defaults (`passive_boot`, `foggynet`, `pass_ctrl_c`, `os9_level`, `coco3_display`, `rw`, etc.). |
| `run.tcl` | Yes | Entry script sourced by the RP2350B's embedded Tcl 6.7c interpreter. Selects the hardware/engine target via `on <host> run <os> for <hw> [with ...]`, configures `Config(...)` (ROMs, disks, trace mode), and ends with `bye`. |
| Binary assets | Optional | Stored (uncompressed, method 0) ROMs, disk images, or DECB binaries read with O(1) zero-heap seeks by firmware `ZipArchiveNode` via `$pak_dir/<file>`. |
| `README.md` | Optional | Printed when the user passes `--help` on a `.pak`. |

### 1.2 End-to-End `.pak` Launch Lifecycle

1. **Host mount & manifest parsing (`tfr9/v5/host/cmd/tether/pak.go`):**
   - `tether <foo.pak> [argv...]` opens `<foo.pak>` read-only and exposes it
     zero-copy over VFS RPC at `/pak/<foo.pak>` (writable copies, if any, are
     staged at `/pak/rw/`).
   - `tether` parses `manifest.txt` (`parseManifestReader`), applies defaults
     for any CLI flags not explicitly given (`ApplyPakManifestDefaults`), and
     extracts host-side `key=value` overrides from `argv` (such as `drive0=...`,
     `vhd0=...`, `run=...`, `trace=...`).
2. **Watchdog-surviving `BootRequest` (`tconsole.go` → `boot-pak` PicoRPC):**
   - `tether` sends a `boot-pak` PicoRPC carrying `flags` (including
     `BOOT_REQ_FLAG_PASSIVE = 0x04` when `passive_boot = true`), `pak_path`
     (`"/pak/<foo.pak>"`), and the remaining `argv` tokens.
   - Centipede 32z stores `BootRequest` (with CRC32) in `__uninitialized_ram`
     and triggers a clean RP2350B watchdog reset (`rp2350_reset_standard()`).
3. **Phase 1: Hardware auto-detection (`centipede32z/main.cpp`):**
   - Core 1 holds `HALT#` and `RESET#` low, then runs `probe_reset_vector_sram()`
     with `pio0` SM 0 disabled (strictly passive; never drives `SLENB#` or `D0..D7`):
     - First ROM fetch `$8C1B` → real **CoCo 3** (`default_host = "coco3"`, passive USB-only `TCL>`).
     - First ROM fetch `$A027` → real **CoCo 1 / CoCo 2** (`default_host = "coco2"`).
   - When `BOOT_REQ_FLAG_PASSIVE` is set, Centipede skips the active `gspoon`
     PMODE4 console on CoCo 2 as well, keeping Phase 1 fast and `SLENB#`-free.
4. **Phase 1 → Phase 2 handoff (`run.tcl` → `bye`):**
   - Firmware waits for USB tether DTR, sets `pak_filepath`, `pak_dir`
     (`"/pak/<foo.pak>!"`), `board` (`"centipede32z"`), `default_host`, `argc`,
     and `argv`, and sources `$pak_dir/run.tcl`.
   - `run.tcl` invokes `on $host run <os> for <hw>` (validated against the
     table generated from `firmware/engines/ports.tsv`), loads any ROM/disk
     paths into `Config(...)`, and calls `bye`.
   - `centipede_targets.h` installs the claimed I/O devices (`IoReset` /
     `IoClaim` / `IoFinish`) and enters the selected Core 1 `IN_RAM` Gerbil
     engine loop.

---

## 2. Core Architectural Design for `nekotos-16k.pak`

### 2.1 One Minimal Subset for Both CoCo 2 (≥16 KB) and CoCo 3

NekotOS-16K is designed around the **lowest-common-denominator CoCo 2 16 KB
hardware subset**:

- `$0000..$3FFF` RAM (16 KB), VDG/SAM text + PMODE graphics (`$0400..$05FF`),
  PIA0 keyboard + 60 Hz VSYNC IRQ, PIA1 CSS/audio, and 0.895 MHz clock (`$FFD8`).
- `nekotos/kernel/main.c` **already initializes both CoCo 2 and CoCo 3**:
  - Writes `pia_reset_sequence`, SAM text mode at `$0400`, 0.895 MHz (`$FFD8`),
    and `gime_reset_sequence` (`$FF90 = $88`, `$FF91 = $00`, Task 0 MMU
    `$FFA0..$FFA7 = $38..$3F`, VDG-compatible palette `$FFB0..$FFBF`).
  - Installs all six interrupt relays (`SWI3`, `SWI2`, `FIRQ`, `IRQ`, `SWI`,
    `NMI`) into **both** the CoCo 2 relay table (`$0100..$010F`) **and** the
    CoCo 3 relay table (`$FEEE..$FEFD`).

Therefore, under Centipede 32z we do **not** need `SLENB#` RAM substitution
(`gerbil_sam64k`) or GIME emulation (`gerbil_gime`) on either machine:

- **Both CoCo 2 (≥16 KB) and CoCo 3 run under `gerbil_io` (`passive_boot = true`)!**
- The CoCo motherboard owns its own 16 KB+ RAM, VDG/GIME video, PIA0/PIA1,
  SAM, and internal ROM.
- Centipede 32z acts purely as a **zero-`SLENB#` smart cartridge**, driving only:
  1. **`$C000..$DFFF`** — an 8 KB external boot ROM (`loados-cart.rom`, served
     from `sram_disk11_rom` with zero `SLENB#`).
  2. **`$FF68..$FF6B`** — a 4-byte Bonobo-compatible network/control portal
     (`BonoboPort` in `IODriveMask`, strictly inside cartridge `SCS#` space:
     control/status aliased on `$FF68..$FF69` and data aliased on `$FF6A..$FF6B`,
     matching real Bonobo v2.4 hardware exactly).
     - *Hardware note:* On real Bonobo hardware, address line `A0` was not
       wired to the address decoder, so the card could not distinguish `$FF68`
       from `$FF69` or `$FF6A` from `$FF6B`. Aliasing `$FF6A` and `$FF6B` to
       the same data FIFO/buffer also allows 16-bit `LDD`/`STD` data transfers
       at `$FF6A..$FF6B`.

### 2.2 Cartridge I/O Interface: `BonoboPort` at `$FF68..$FF6B`

Rather than inventing a brand-new 6809 network driver, Centipede 32z emulates
the exact 4-byte **Bonobo v2.4 portal** at `$FF68..$FF6B` in a new device header
`tfr9/v5/firmware/lib/devices/bonobo_port.h`:

| Property | Benefit |
| :--- | :--- |
| **Binary compatibility** | Runs the **exact same `for-16k-bonobo` kernel and `.game` binaries** without a single 6809 kernel change. A CoCo 2 with Bonobo v2.4 and a CoCo 2/3 with Centipede 32z share the identical kernel hash and multiplayer shard. |
| **Zero `tether` protocol duplication** | Uses the exact COBS+checksum tags already implemented in `tfr9/v5/host/cmd/tether/bonobo.go`: `P_BONOBO_MCP = 150`, `C_BONOBO_RESET = 151`, `C_BONOBO_CONSOLE = 152`, `C_BONOBO_PM_BEGIN/DATA/END = 153..155`. |
| **Instant Core 1 SRAM execution** | Core 1 `IN_RAM` handlers read/write lock-free `CrossCoreFIFO` rings (`rx_ring`, `tx_ring`, `xfer_buf`) — no PIO splitting, no flash calls, and immediate `'b'` (`$62`) status acknowledgements. |
| **Full feature parity** | Supports `1..100` (read MCP), `101..200` (write buffer), `250` (query avail), `251` (push `P_BONOBO_MCP`), `252` (probe/reset), `248`/`249` (programmable NMI timer driving Centipede's `G_NMI`), `244` (Option B live console mirroring), and `247`/`246`/`245` (zero-stack 16 KB `SWI3` Postmortem). |
| **CoCo-safe address range** | `$FF68..$FF6B` (2 control + 2 data, identical to real Bonobo v2.4) is strictly within `$FF40..$FF7E`, never touches motherboard PIA/SAM/GIME/vectors, and avoids `$FF7F` (Multi-Pak). |

*(Future evolution: a `NET_TYPE=hydra` driver using a HydraPort head at
`$FF60..$FF63` can be added later if NekotOS ever needs to coexist with other
Hydra heads like `rtc`, `audio`, or `random`. Starting with `BonoboPort` at
`$FF68..$FF6B` gives immediate full compatibility across Bonobo v2.4 and
Centipede 32z.)*

### 2.3 Booting `LoadOS` via `$C000..$DFFF` on CoCo 2 and CoCo 3

Unlike Bonobo v2.4 (which has no cartridge ROM window and must spoon-feed
`loados.decb` via `HALT#`/`SPOON`), Centipede 32z serves an 8 KB cartridge ROM
at `$C000..$DFFF` from zero-wait-state SRAM (`sram_disk11_rom`):

1. **`loados-cart.rom` (8 KB, bundled inside `nekotos-16k.pak`):**
   - Built from `tfr9/v5/firmware/products/bonobo24/loados/` (the same `LoadOS`
     compiled at `$3000`, ~2.3 KB) prefixed with a tiny ~40-byte 6809 relocator
     at `$C000`:
     - `$C000..$C001`: `'D', 'K'` (`0x44, 0x4B`) for CoCo 1/2 Color BASIC
       autostart (`JMP $C002`).
     - On CoCo 3 (`on coco3 ...`), `setup_centipede_nekotos()` enables
       `g_coco3_boot_rom_redirect = true` (which intercepts `$8C1E` `$0A -> $08`
       so CoCo 3 executes `JMP $C000` on instruction #5 after Reset) and patches
       `$C000..$C001` in SRAM to `BRA $C002` (`0x20, 0x00`)!
     - `$C002`:
       1. `ORCC #$50` (disable IRQ/FIRQ) and `LDS #$4000` (top of 16 KB RAM).
       2. On CoCo 3 (harmless on CoCo 2): initialize Task 0/1 MMU `$FFA0..$FFAF`
          to `$38..$3F` and `$FF90 = $CC` (16K int + 16K ext ROM, MMU enabled)
          so `$3000..$3FFF` maps cleanly to CoCo 3 physical RAM while `$C000`
          remains readable.
       3. Copy the embedded `loados` binary from `$C100..$C9FF` into RAM at
          `$3000..$38FF` and `JMP entry` (`$3000`).
2. **Stage-1 `LoadOS` → Stage-2 NekotOS:**
   - Executing from `$3000` RAM, `LoadOS` configures PIA/SAM/GIME, mirrors its
     `"LOADOS"` banner via `cmd 244`, probes `$FF68` (`cmd 252`), and sends
     `CMD_HELLO_NEKOT (64)` (`p = 16`, `"for-16k-bonobo"`) to `tether` → MCP.
   - MCP streams `kernel.for-16k-bonobo.decb` via `NEKOT_POKE (66)` +
     `NEKOT_CALL (67)`.
   - NekotOS takes over, installs CoCo 2 (`$0100..$010F`) and CoCo 3
     (`$FEEE..$FEFD`) interrupt relays, probes `$FF68`, sends `GREETING(1)` +
     `GREETING(2)` (kernel hash), and enters the multiplayer chat shell.

```mermaid
flowchart LR
    Pak["nekotos-16k.pak<br/>manifest.txt, run.tcl,<br/>loados-cart.rom"] --> Tether["tfr9/v5 tether<br/>-pak + argv overrides<br/>(mcp/handle/name/airport/zone)"]
    Tether <-->|"USB COBS+CRC<br/>P_BONOBO_MCP (150)<br/>C_BONOBO_* (151..155)"| C32z["Centipede 32z RP2350B<br/>gerbil_io (zero SLENB#)<br/>$C000 ROM + $FF68 BonoboPort"]
    C32z <-->|"Cartridge Bus<br/>CoCo 2 (>=16K) or CoCo 3"| CoCo["6809E / 6309E<br/>16K RAM + VDG/GIME"]
    Tether <-->|"TCP :2321<br/>Axiom Hello + Quints"| MCP["MCP / lemma-waiter<br/>Multiplayer Rendezvous"]
    Tether -->|"WebSocket /ws<br/>:8080..:8099"| Web["Browser Console"]
    Tether -->|"NKPM v2 + MCP maps"| PM["/tmp/postmortem-*.pm"]
```

---

## 3. `.pak` Layout, `manifest.txt`, `run.tcl`, and CLI Arguments

### 3.1 Files Inside `nekotos-16k.pak`

```text
nekotos-16k.pak                 # Stored ZIP (zip -0), ~12 KB total
├── manifest.txt                # Declarative host tether defaults
├── run.tcl                     # RP2350B Tcl target launcher
├── loados-cart.rom             # 8 KB $C000..$DFFF LoadOS cartridge ROM
└── README.md                   # User help (--help)
```

### 3.2 `manifest.txt`

```ini
name = nekotos-16k
version = v5
description = NekotOS 16K Multiplayer Gaming Microkernel (CoCo 2 >=16K & CoCo 3)
boards = centipede32z
passive_boot = true
mcp = localhost:2321
handle = ZZZ
player_name = No Name
airport = ORD
zone =
```

*(Uses `player_name` in `manifest.txt` because `name` is already the `.pak`
package name in `parseManifestReader`; on the command line, `name=...` sets the
player's display name.)*

### 3.3 Command-Line Arguments & Precedence

Users invoke `nekotos-16k.pak` directly through `tether` or `tether.sh` and can
override `airport`, `zone`, `name`, `handle`, and `mcp` (plus `coco2`/`coco3`
or `trace=...`) as `.pak` positional arguments:

```sh
# Defaults from manifest.txt (connects to localhost:2321, auto-detects CoCo 2 or CoCo 3):
./tether.sh build/paks/nekotos-16k.pak

# Override identity and remote multiplayer MCP server:
./tether.sh build/paks/nekotos-16k.pak \
    mcp=pizga.net:2321 handle=STR name="Strick" airport=ORD zone=America/Chicago

# Override only airport & handle (zone auto-derived from airport by MCP):
./tether.sh build/paks/nekotos-16k.pak handle=YAK airport=SFO name="Henry"

# Explicit host override (optional; auto-detected by default):
./tether.sh build/paks/nekotos-16k.pak coco3 handle=STR airport=ORD
```

**Precedence order (highest to lowest):**
1. Explicit `tether` CLI flags (`-mcp=...`, `-handle=...`, `-name=...`, `-airport=...`, `-zone=...`).
2. Positional `.pak` `key=value` arguments (`mcp=...`, `handle=...`, `name=...`, `airport=...`, `zone=...`).
3. `manifest.txt` defaults (`mcp`, `handle`, `player_name`, `airport`, `zone`).
4. Built-in `tether` flag defaults (`handle="ZZZ"`, `name="No Name"`, `airport="ORD"`, `zone=""`).

**Host-only argument stripping:** `ApplyNekotosOverrides()` in `pak.go` consumes
`mcp=`, `handle=`, `name=`, `airport=`, and `zone=` on the PC before calling
`RunBootPak()`. They are used in `BonoboBridge.sendAxiomStyleHellos()` when
connecting to MCP, so they never waste space in the 256-byte `BootRequest.argv_buf`
on the RP2350B. Remaining tokens (`coco2`, `coco3`, `trace=...`) pass through to
`run.tcl`.

### 3.4 `run.tcl`

```tcl
if {[string compare $board tfr911h] == 0} {
  error "nekotos-16k.pak currently targets centipede32z (CoCo 2 or CoCo 3)"
}
if {[info exists default_host]} { set host $default_host } else { set host coco2 }
foreach arg $argv {
  if {[string compare $arg coco3] == 0} { set host coco3 }
  if {[string compare $arg coco2] == 0 || [string compare $arg coco1] == 0} { set host coco2 }
}
on $host run nekotos for bonobo
set Config(disk_rom) "$pak_dir/loados-cart.rom"
bye
```

---

## 4. Required Changes in `tfr9/v5/` and `nekotos/`

### 4.1 `tfr9/v5/firmware/engines/ports.tsv`
Add two target rows (plus `bonobo` port claims) and regenerate `ports_gen.h` via
`make gen-ports`:

```tsv
target	coco2	nekotos	bonobo	gerbil_io
target	coco3	nekotos	bonobo	gerbil_io
port	coco2	nekotos	bonobo	bonobo	0xff68	0xff6b
port	coco3	nekotos	bonobo	bonobo	0xff68	0xff6b
```

### 4.2 `tfr9/v5/firmware/lib/devices/bonobo_port.h` (NEW)
- Lock-free SRAM `CrossCoreFIFO` rings (`rx_ring` 4096 B, `tx_ring` 256 B) and
  command/postmortem/console-mirror state struct.
- Named `IN_RAM` Core 1 I/O handlers across the 4-byte window `$FF68..$FF6B`
  (zero lambdas, zero flash calls — passes `make check-io` and `make check-core1`):
  - `WriteControl($FF68/$FF69)`: handles `1..100`, `101..200`, `244`, `245`, `246`,
    `247`, `248`, `249`, `250`, `251`, `252`.
  - `ReadControl($FF68/$FF69)`: returns `'b'` (`$62`) once
    ready, or `$00` while waiting for `rx_ring` to reach `n` bytes (with
    `cmd 247` immediately aborting any stalled `1..100` wait).
  - `ReadData($FF6A/$FF6B)` / `WriteData($FF6A/$FF6B)`: both addresses alias
    the same sequential byte stream in `xfer_buf` (matching real Bonobo where
    `A0` is undecoded), enabling 16-bit `LDD`/`STD` transfers across `$FF6A..$FF6B`.
- Core 0 `BonoboPort::Pump()` (called in `centipede32z/main.cpp` background
  loop alongside `BeckerPort::Pump()`):
  - Drains incoming `P_BONOBO_MCP (150)` packets from `usb_packet_buf` into `rx_ring`.
  - Emits `P_BONOBO_MCP (150)` COBS frames on `cmd 251`, batched
    `C_BONOBO_CONSOLE (152)` on `cmd 244`, `C_BONOBO_PM_* (153..155)` on
    `cmd 247/246/245`, and `C_BONOBO_RESET (151)` when entering Phase 2.
  - Manages the repeating NMI timer (`cmd 248/249`) using Centipede's `G_NMI`
    line (`nmi_fuse` / `add_repeating_timer_us`).

### 4.3 `tfr9/v5/firmware/products/centipede32z/centipede_targets.h`
- Add `setup_centipede_nekotos_coco2()` and `setup_centipede_nekotos_coco3()`
  to `kCentipedeLaunchers`:
  - Load `g_config.disk_rom` (`loados-cart.rom`, 8 KB) into `sram_disk11_rom`.
  - On `coco2`: leave `$C000..$C001` as `'D','K'`, `g_coco3_boot_rom_redirect = false`,
    `g_disk11_rom_enabled = true`.
  - On `coco3`: patch `$C000..$C001` to `0x20, 0x00` (`BRA $C002`), set
    `g_coco3_boot_rom_redirect = true`, `g_disk11_rom_enabled = true`.
  - `IoReset(); BonoboPort::Install(0xFF68); IoFinish();`
  - Switch to `gerbil_fdc.pio` (fast zero-push passive PIO) when `g_passive_boot`
    is set, and launch `gerbil_io_foreground` (`LAUNCH_HOST_COCO3`, which
    releases `HALT#`/`RESET#` and lets the CoCo 2 or CoCo 3 boot naturally!).

### 4.4 `tfr9/v5/host/cmd/tether/{pak.go,tconsole.go}`
- **`pak.go`:**
  - Parse `mcp`, `handle`, `player_name`, `airport`, `zone` in `parseManifestReader()`
    and apply them in `ApplyPakManifestDefaults()`.
  - Add `ApplyNekotosOverrides(argv, explicitFlags)` to parse `mcp=`, `handle=`,
    `name=`, `airport=`, `zone=` from `.pak` positional arguments and strip them
    from the firmware `argv`.
- **`tconsole.go`:**
  - Call `ApplyNekotosOverrides()` right alongside `ApplyDriveOverrides()` in
    `main()`, before `RunBootPak()`.
  - Ensure `RunBootPak()` still runs normally when both `*PAK != ""` and
    `*MCP != ""`, while `RunSelect()` starts `BonoboBridge` and leaves `/pak`
    VFS `T_RPC` serving active (already always active in `RunSelect`).
  - Keep `-n` (`*NO_KEYBOARD = true`) as the default when `*MCP != ""` unless
    explicitly overridden.

### 4.5 `tfr9/v5/paks/nekotos-16k/` & `scripts/make-paks.sh`
- Add a small assembler/C build step (`loados-cart.rom`) combining a 6809
  `$C000` relocator header with `bonobo24/loados/loados.decb` (padded to 8 KB).
- Add `paks/nekotos-16k/{manifest.txt,run.tcl,README.md}` and pack
  `build/paks/nekotos-16k.pak` in `scripts/make-paks.sh`.

### 4.6 `nekotos/` Verification for Real CoCo 3 Hardware
- **Zero protocol changes required** — uses `for-16k-bonobo` as-is.
- Double-check two CoCo 3 details during hardware testing:
  1. **`gime_reset_sequence` & VDG compatibility (`kernel/main.c`):** verify
     `$FF90 = $88`, `$FF91 = $00`, `$FFA0..$FFA7 = $38..$3F` display cleanly on
     real CoCo 3 composite and RGB outputs in both green (CSS=0) and orange
     (CSS=1) text and PMODE1/3/4 game modes.
  2. **`PostmortemTrigger()` on CoCo 3 (`kernel/postmortem.c`):** `main.c`
     already installs `JMP _gFatalSWI3_entry` at both `$0100` (CoCo 2) and
     `$FEEE` (CoCo 3), so `SWI3` routes cleanly to `_PostmortemDump` on both
     machines and saves `/tmp/postmortem-*.pm` with embedded MCP map paths!

---

## 5. Future Extension: Running `nekotos-16k.pak` on TFR/911H

Because `BonoboPort` (`firmware/lib/devices/bonobo_port.h`) is board-agnostic
Core 0 + Core 1 SRAM code, adding one `ports.tsv` row:

```tsv
target	tfr911h	nekotos	bonobo	hamster_coco2
port	tfr911h	nekotos	bonobo	bonobo	0xff68	0xff6b
```

allows the **same `nekotos-16k.pak`** to also boot standalone on a **TFR/911H**
(emulated CoCo 2 motherboard + `$C000` `loados-cart.rom` + `BonoboPort`), with
browser video + keyboard over `tether`'s WebSocket console — ideal for
automated testing or playing NekotOS without a CoCo motherboard attached.

---

## 6. Verification Plan

1. **Host unit tests (`make -C tfr9/v5 test-host`):**
   - `tests/host/bonobo_port_test.cpp`: test `BonoboPort` state machine
     (`1..100`, `101..200`, `250`, `251`, `252`, `244`, `247`/`246`/`245`,
     and `247` aborting a stalled read) under ASan/UBSan.
   - `host/cmd/tether/pak_test.go`: test `manifest.txt` `mcp`/`handle`/
     `player_name`/`airport`/`zone` defaults, `.pak` `argv` overrides, and
     explicit CLI flag precedence.
   - `make -C tfr9/v5 check-io check-core1 check-heap check-sh`: verify zero
     Core 1 flash calls and zero lambda I/O handlers in `centipede32z.elf`.
2. **Hardware tests on a real 16K CoCo 2 + Centipede 32z:**
   - `./tether.sh build/paks/nekotos-16k.pak mcp=localhost:2321 handle=C2A name="CoCo2" airport=ORD`
   - Verify auto-detect picks `coco2`, `loados-cart.rom` boots into NekotOS,
     live console appears at `http://localhost:8080/`, games (`C`, `L`, `R`,
     `S`, `0`, `BREAK`) work, and `/R CRASH` produces `/tmp/postmortem-*.pm`
     decodable with `-just-decode-pm`.
3. **Hardware tests on a real CoCo 3 + Centipede 32z:**
   - Same exact `.pak` command (no `coco3` flag needed — auto-detected via `$8C1B`).
   - Verify `boot_rom_redirect` boots `loados-cart.rom` cleanly on CoCo 3, VDG
     compatibility screen + PMODE games render properly, and `/R CRASH`
     triggers Postmortem cleanly via `$FEEE`.
4. **Two-machine multiplayer shard test:**
   - Connect CoCo 2 (Bonobo v2.4) and CoCo 3 (Centipede 32z + `nekotos-16k.pak`)
     to the same `lemma-waiter` MCP with distinct `handle=` args and verify
     chat + multiplayer `spacewar` / `red` shard sync.
