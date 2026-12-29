# How Copico-Bonobo Boots NekotOS

## 1. Hardware: RP2040 Pico + Portals (No Cartridge EEPROM)

**Copico-Bonobo v2.4** (`spoon24b` hardware; firmware in
`tfr9/v5/firmware/products/bonobo24/`) plugs into the CoCo cartridge port and
uses a **Raspberry Pi Pico (RP2040)** tethered over USB CDC ACM to a host PC
running `tfr9/v5/build/tether`.

- There is **no cartridge ROM/EEPROM** and no Ethernet chip on the card.
- Instead, the RP2040 controls `G_SPOON`, `G_HALT`, `G_SLENB`, `G_CART`,
  `G_NMI`, and the 8-bit data bus (`GD0..GD7`, `G_DIR`), while sensing
  `G_RESET` (active-low input), `G_ECLK`, and four 74LS138-decoded I/O strobes
  at `$FF68..$FF6B` (`G_WC`, `G_RC`, `G_WD`, `G_RD`).

---

## 2. What Runs on the RP2040 (`bonobo24.uf2`)

The firmware (`tfr9/v5/build/bonobo24.uf2`, built via `make -C tfr9/v5 bonobo24`)
contains two embedded 6809 payloads plus the PIO bus engines:

| Component | Source | Purpose |
| :--- | :--- | :--- |
| **Spoon-feed boot engine** | `bonobo.cpp`, `vector.pio`, `spoon.pio`, `bootdata.h` | Holds the 6809 halted after Reset, spoon-feeds a reset vector (`$8888`), runs CoCo 3/PIA/SAM init pokes, and spoon-feeds `LoadOS` into CoCo RAM (`$3000..$3930`) via synthesized `LDD #imm ; STD addr` and final `JMP entry` instruction pairs. |
| **Embedded `LoadOS` (`_loados.decb.h`)** | `bonobo24/loados/*.c` | Tiny 6809 stage-1 network loader compiled with `gcc6809` at `$3000` (`loados.script`) and converted to 32-bit PIO word pairs by `decb_to_word_pairs.c`. |
| **Portal state machines** | `status.pio`, `read.pio` (`PIO0`), `control.pio`, `write.pio` (`PIO1`) | Implement the `$FF68` (control/status) and `$FF6A` (data) byte portal at `clkdiv = 2` (62.5 MHz) with triple-`wait` edge debouncing across both PIO blocks. |
| **USB COBS+checksum link** | `bonobo.cpp` + `tfr9/v5/firmware/lib/core/{cobs.h,cobs_tx.h}` | Frames MCP stream bytes (`P_BONOBO_MCP = 150`), diagnostics (`C_PUTCHAR = 193`), reset notifications (`151`), live console mirroring (`152`), and Postmortem RAM dumps (`153..155`) over USB to `tether`. |

---

## 3. Portal Protocol (`$FF68` Control/Status, `$FF6A` Data)

Both `LoadOS` and `nekotos/kernel/bonobo.c` talk to the RP2040 through the
same `$FF68`/`$FF6A` portal. After writing any command byte to `$FF68`, the
6809 polls `$FF68` until it reads `'b'` (`$62`) acknowledging completion:

| Command (`$FF68`) | Purpose |
| :--- | :--- |
| `1..100` | Request `n` bytes from MCP (`McpBuf` → `smR` TX FIFO), then read `n` bytes from `$FF6A`. |
| `101..200` | Prepare to write `n = cmd - 100` bytes to `$FF6A` (`smW` RX FIFO → `xfer_buffer`). |
| `250` | Query `McpBuf` unread byte count (returns 2-byte big-endian count via `$FF6A`). |
| `251` | `PUSH` the buffered `1..100` bytes to `tether`/MCP in a `P_BONOBO_MCP` COBS frame. |
| `252` | Probe Bonobo presence and reset portal buffers / NMI timer. |
| `248` / `249` | Start/stop programmable repeating NMI timer (2-byte microseconds, `0` = stop) / 2000 Hz timer. |
| `244` | Mirror local console init/VDG bytes (`LoadOS` / NekotOS `STIFF`) to `tether` (`C_BONOBO_CONSOLE`). |
| `247` / `246` / `245` | Postmortem `PM_BEGIN` (aborts any stalled read), `PM_PUSH` (64-byte RAM chunk), and `PM_END`. |

---

## 4. Boot Sequence into NekotOS

1. **Host side (`lemma-waiter` + `tfr9/v5/build/tether`):**
   - `lemma-waiter` listens on TCP `:2321` (serving `Internal/NEKOTOS/`).
   - `tfr9/v5/build/tether -wire=/dev/ttyACM0 -mcp=localhost:2321 -handle=... -name=... -airport=...`
     opens the USB COBS link to Bonobo, connects to `lemma-waiter:2321`, and
     sends the Axiom-style hello blocks (`0xDF00`, `0x01DA`, `0xFF00..0xFF03`
     handle/name/zone/airport, and `0x0000 = "bonobo-nekotos"`).
   - `lemma-waiter` (`frobio/frob3/lemma/waiter.go`) recognizes `"bonobo-nekotos"`
     and hands the TCP connection directly to `mcp.MCP(...)`.

2. **Hardware Reset & Spoon-Feeding `LoadOS`:**
   - Pressing **Reset** on the CoCo 2 triggers `SpoonFeed()` on the RP2040.
   - The RP2040 lowers `HALT` and `SPOON`, debounces Reset, waits 400 ms,
     spoon-feeds reset vector `$8888`, executes `COCO3_INIT_DATA`, and
     spoon-feeds `loados.decb` into `$3000..$3930` followed by `JMP entry`.
   - The RP2040 releases `HALT`/`SPOON`, emits `C_BONOBO_RESET`, and starts the
     four portal state machines (`StartPortals()` / `OperatePortals()`).

3. **`LoadOS` requests the NekotOS kernel:**
   - `LoadOS` initializes PIA/SAM/GIME, mirrors its `"LOADOS"` banner to
     `tether`, probes Bonobo (`cmd 252`), and sends `CMD_HELLO_NEKOT (64)` with
     `p = 16` and payload `"for-16k-bonobo"` over `P_BONOBO_MCP`.
   - MCP (`nekotos/mcp/mcp.go`) reads `kernel.for-16k-bonobo.decb` and streams
     it back as `NEKOT_POKE (66)` quint packets followed by `NEKOT_CALL (67)`
     jumping to the kernel entry point (`entry`).

4. **NekotOS takes over the live portal & MCP session:**
   - `nekotos` runs `setup()`, installs the interrupt relays (`$0100..$010F`),
     copies the 8-byte kernel hash (`$0118..$011F` → `$0018..$001F`), probes
     Bonobo (`cmd 252`), and sends `HelloMCP()` (`GREETING(1)` and
     `GREETING(2)` with the kernel hash).
   - From that point on, `nekotos/kernel/bonobo.c` exchanges the standard
     5-byte-quint MCP protocol over `P_BONOBO_MCP`, while `tether` mirrors the
     32×16 text console (`http://localhost:8080/`) and stands ready to capture
     16 KB Postmortem dumps into `/tmp/postmortem-*.pm`.
