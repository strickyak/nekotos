# How CocoIOr Boots NekotOS

## 1. Hardware: WIZnet W5100S + 8 KB EEPROM (No MCU)

Rick Uland's **CocoIOr** cartridge has no onboard microcontroller. It combines:

- A **WIZnet W5100S** hardware TCP/IP Ethernet chip mapped at `$FF68..$FF6B`
  (or `$FF78..$FF7B` depending on jumper/MPI slot).
- An **8 KB cartridge EEPROM** mapped at `$C000..$DFFF`.

---

## 2. What Goes in the CocoIOr EEPROM (`axiom41.rom`)

The EEPROM image is **`axiom41.rom`**, built in `frobio/frob3/axiom41/`
(see `frobio/frob3/frob3.mk`; flashed via `burn-a41.dsk` or `burn-rom-fast.lem`).

| Address Range | Source | Purpose |
| :--- | :--- | :--- |
| `$C000..$C2FF` | `axiom41.asm`, `rescue.c` | Color BASIC autostart header (`'D' 'K'`) + rescue stub (relocates itself to `$2000` in RAM so it can reflash the EEPROM if needed). |
| `$C300..$DF7F` | `axcore.c` | Initializes the W5100S (MAC, DHCP / LAN discovery), opens **W5100S Socket 1** over TCP to `lemma-waiter` (port `2321`), sends the Axiom hello blocks, and runs the Lemma boot/menu loader. |
| `$DF80..$DFFF` | `axiom41.asm` (`TRAILING_DATA`, `struct axiom4_rom_tail` at `$DFC0..$DFFF`) | Per-card configuration stored at the tail of the EEPROM: waiter IP & port, DNS, hailing string, 8-byte **hostname**, 5-byte MAC tail (`02:...`), and 16-byte authentication secrets. |

---

## 3. Boot Sequence into NekotOS

1. **Cold boot into Axiom41:**
   On power-up or reset, Color BASIC jumps to `$C000`. `axiom41.rom` brings up
   the W5100S, obtains an IP address, connects **W5100S Socket 1** over TCP to
   `lemma-waiter:2321`, and sends the Axiom hello blocks (including `$DF00`,
   which carries the card's hostname/handle).

2. **Lemma uploads NekotOS as a `.lem`:**
   From the Lemma menu (`frobio/frob3/lemma/pages.go`), selecting
   `.nekotos-cocoio.lem` or `.test98.lem` causes `lemma-waiter` to stream
   `nekotos/build-for-16k-cocoio/_kernel.decb` (installed to
   `Internal/LEMMINGS/test98.lem` by `nekotos/common.mk`) into CoCo RAM and
   jump to it.

3. **Warm Socket 1 handoff (no reconnect):**
   `nekotos/kernel/wiznet.c` does **not** re-initialize Ethernet, DHCP, or TCP.
   `Wiznet_Init()` simply probes `$FF68` and `$FF78` (`FindWizPort()`, checking
   `command == 3`) and **inherits the already-open Socket 1** (`B = $0500`,
   TX ring `$4800`, RX ring `$6800`) left open by Axiom41.

4. **Protocol switch to MCP:**
   NekotOS's `HelloMCP()` sends `CMD_HELLO_NEKOT (64)` over that live Socket 1.
   `lemma-waiter` (`frobio/frob3/lemma/waiter.go`) recognizes
   `CMD_HELLO_NEKOTOS (64)` and hands the exact same TCP connection straight to
   `mcp.MCP(...)`. From that point on, NekotOS speaks the identical 5-byte-quint
   MCP protocol directly over Ethernet with no PC `tether` in between.
