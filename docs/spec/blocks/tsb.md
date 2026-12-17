# TinySIMT simple bus (TSB)

Status: Decided by the main session under the owner's delegation of 2026-12-17
("You can make any decisions needed about the specs from now through phase 3 as
needed, just go with recommended"). The owner did not decide these items
personally. First version, 2026-12-17. Revision of 2026-12-17, decided by the
main session under the same delegation: former open item 1 resolved as
TSB-DATA-4 (controller byte/halfword encoding) and TSB-DATA-5 (misaligned
controller accesses trapped, never issued).

Conventions (clock, reset, cycle notation, naming, don't care): `README.md`
BLK-CONV-1..6.

## 1. Purpose

TSB is the point-to-point request/response protocol used by every memory-mapped
slave port in TinySIMT: the RAM ports, the IMEM controller write/read port and the
GPU register block (`gpu_regs_blk.md`). It is a protocol, not a module: each block
that has a TSB port instantiates the signals of section 3 with a per-port prefix.

Rules it implements or supports:
- LP-ORD-1 and LP-ORD-3 (program order and visibility of controller writes before
  START): TSB-OUT-1 together with TSB-ORD-1.
- The classification of word and non-word accesses that REG-ACC-1, MM-IMEM-4 and
  MM-RAM-2 refer to: TSB-DATA-2.
- The response rule for unsupported accesses (REG-ACC-1, REG-ACC-4, MM-IMEM-4,
  MM-ACC-1: no bus error, still a response): TSB-RSP-1.

## 2. Parameters

| Name | Value | Kind | Meaning |
|---|---|---|---|
| TSB_ADDR_W | 32 | fixed | byte address width (MM-AS-1) |
| TSB_DATA_W | 32 | fixed | data width |
| TSB_BE_W | TSB_DATA_W / 8 = 4 | fixed | byte-enable width, one bit per byte lane |

A slave port that sits behind an address decoder may receive only the low bits of
the address; its block spec then states the width of its `<p>_req_addr_i` (for
example `gpu_regs_blk` receives GPU_REG_ADDR_W = 12 bits). The decoded high bits are
not part of that port.

## 3. Signals

`<p>` is the port prefix chosen by the block spec (for example `bus`). Master
directions are as seen by the master, slave directions as seen by the slave.

| Signal (slave side) | Master dir | Slave dir | Width | Reset value | Description |
|---|---|---|---|---|---|
| `<p>_req_valid` | out | in | 1 | 0 (driven by the master, TSB-RST-1) | a request is presented |
| `<p>_req_ready` | in | out | 1 | don't care | the slave accepts the presented request in this cycle |
| `<p>_req_addr` | out | in | TSB_ADDR_W (or the port's stated width) | don't care when `req_valid` = 0 | byte address (TSB-DATA-1) |
| `<p>_req_we` | out | in | 1 | don't care when `req_valid` = 0 | 1 = write, 0 = read |
| `<p>_req_wdata` | out | in | TSB_DATA_W | don't care when `req_valid` = 0 or `req_we` = 0 | write data, byte lanes per TSB-DATA-1 |
| `<p>_req_be` | out | in | TSB_BE_W | don't care when `req_valid` = 0 | byte enables: for a write, the byte lanes written; for a read, the byte lanes requested (TSB-DATA-3) |
| `<p>_rsp_valid` | in | out | 1 | 0 (driven by the slave, TSB-RST-1) | a response is presented; the master always accepts it (no `rsp_ready`) |
| `<p>_rsp_rdata` | in | out | TSB_DATA_W | don't care when `rsp_valid` = 0 | read data; don't care in the response to a write |

In a block, each signal carries the suffix of its direction in that block (BLK-CONV-4).
A slave port named `bus` therefore has `bus_req_valid_i`, `bus_req_ready_o`,
`bus_req_addr_i`, `bus_req_we_i`, `bus_req_wdata_i`, `bus_req_be_i`,
`bus_rsp_valid_o`, `bus_rsp_rdata_o`; a master port named `m` has `m_req_valid_o`,
`m_req_ready_i`, ..., `m_rsp_valid_i`, `m_rsp_rdata_i`.

## 4. Protocol

Let a request **transfer** in cycle t, and let its response be in cycle r.

| ID | Rule |
|---|---|
| TSB-HS-1 | A request transfers in exactly the cycles in which `req_valid` = 1 and `req_ready` = 1. |
| TSB-HS-2 | If `req_valid` = 1 and `req_ready` = 0 in cycle c, then in cycle c + 1 `req_valid` = 1 and `req_addr`, `req_we`, `req_wdata` and `req_be` have the same values as in cycle c. (`req_wdata` must be stable even when `req_we` = 0; it is still not used.) |
| TSB-HS-3 | `req_ready` may take any value in any cycle, including while `req_valid` = 0, and may change from one cycle to the next while `req_valid` = 1. A slave may drive `req_ready` combinationally from `req_valid` and the other `req_*` signals of the same cycle. |
| TSB-HS-4 | **No combinational loops.** The master's `req_valid`, `req_addr`, `req_we`, `req_wdata` and `req_be` do not depend combinationally on `req_ready`. The slave's `rsp_valid` and `rsp_rdata` do not depend combinationally on any `req_*` signal of the same cycle. The master may drive its `req_*` signals combinationally from `rsp_valid` and `rsp_rdata` (needed for TSB-OUT-2). |
| TSB-RSP-1 | **Exactly one response per request**, reads and writes alike, including requests that the slave's spec ignores or answers with 0 (REG-ACC-1, REG-ACC-4, MM-IMEM-4, MM-ACC-1). The response is the single cycle r in which `rsp_valid` = 1 for that request. TSB has no error response. |
| TSB-RSP-2 | **Latency:** r >= t + 1. The value of r - t is defined by the slave's block spec (fixed or bounded). Every slave specified so far has fixed latency 1 (r = t + 1). |
| TSB-RSP-3 | A slave drives `rsp_valid` = 1 only in the response cycle of a request that has transferred and has not yet had its response. In every other cycle `rsp_valid` = 0. |
| TSB-RSP-4 | There is no `rsp_ready`. The master accepts the response in cycle r unconditionally. |
| TSB-RSP-5 | Responses are returned in request order. (With TSB-OUT-1 this holds automatically; it is stated so that a future multi-outstanding revision must revisit it.) |
| TSB-OUT-1 | **At most one outstanding request.** A request is outstanding in cycles t + 1 .. r - 1. In every cycle in which a request is outstanding, the master drives `req_valid` = 0. |
| TSB-OUT-2 | The earliest cycle in which the master may drive `req_valid` = 1 for its next request is the response cycle r of the previous request. A master that does so transfers back-to-back: with a latency-1 slave that keeps `req_ready` = 1, one request transfers per cycle. |
| TSB-ORD-1 | **Write completion.** A slave drives the response to a write only when the write has taken effect: every access to the same slave that transfers, on this port or on any other port of that slave, in cycle r or later observes the written bytes (unless they have been overwritten since). |
| TSB-ORD-2 | A read returns the contents of the addressed bytes as left by every write whose response cycle is earlier than the read's transfer cycle t, on any port of that slave (TSB-ORD-1). The result of a read that overlaps in time (transfer to response) with a write to the same location on another port of the same slave is defined by that slave's block spec, not by TSB. |

## 5. Data and byte lanes

| ID | Rule |
|---|---|
| TSB-DATA-1 | `req_addr` is a byte address. Byte lane i (i = 0..TSB_BE_W - 1) of `req_wdata` and `rsp_rdata` is bits [8i + 7 : 8i] and corresponds to the byte at address {req_addr[TSB_ADDR_W-1:2], i[1:0]} (little-endian, MM-AS-1). |
| TSB-DATA-2 | **Word access.** A request is a *word access* if and only if `req_addr[1:0]` = 2'b00 and `req_be` = 4'b1111. Every other request, including `req_be` = 4'b0000, is a *non-word access*. A slave's behavior for non-word accesses is defined by that slave's spec (REG-ACC-1 for the GPU registers, MM-IMEM-4 for IMEM, MM-RAM-2 for RAM); each still gets exactly one response (TSB-RSP-1). |
| TSB-DATA-3 | For a write, a slave that performs a write (according to its own spec) writes exactly the byte lanes i with `req_be[i]` = 1 and leaves the other bytes of the addressed word unchanged. For a read, the byte lanes i with `req_be[i]` = 1 of `rsp_rdata` carry the read data; the other lanes are don't care unless the slave's spec defines them (the GPU registers and IMEM return 0x00000000 for every non-word read, REG-ACC-1, MM-IMEM-4). |
| TSB-DATA-4 | **Controller master encoding.** The controller's TSB master encodes an access of size 1, 2 or 4 bytes at byte address A as `req_addr` = A (so `req_addr[31:2]` is the address of the containing word and `req_addr[1:0]` = A[1:0] is the byte offset) and `req_be` = 4'b0001 << A[1:0] (byte), 4'b0011 << A[1:0] (halfword, A[1:0] in {0, 2}) or 4'b1111 (word, A[1:0] = 0). For a write, data byte k of the stored value (k = 0 least significant) is in byte lane A[1:0] + k of `req_wdata` (TSB-DATA-1); the lanes with `req_be[i]` = 0 are don't care. For a read, the master takes the loaded bytes from the same lanes of `rsp_rdata`. A controller byte or halfword access is therefore a non-word access (TSB-DATA-2), and a controller word access is a word access. |
| TSB-DATA-5 | **No misaligned controller accesses on TSB.** A controller halfword access with A[0] = 1 or word access with A[1:0] != 0 is trapped by the controller core (RISC-V load or store address-misaligned exception) and never issued on TSB. Masters other than the controller are defined by their own block specs. For any master, a request that is not a word access by TSB-DATA-2 is a non-word access, so the slave behaviors of TSB-DATA-2 are defined for every (`req_addr`, `req_be`) pair, including pairs no master specified so far issues. |

## 6. Reset

| ID | Rule |
|---|---|
| TSB-RST-1 | In every cycle that follows a rising edge at which `rst_ni` = 0, the master drives `req_valid` = 0 and the slave drives `rsp_valid` = 0 (BLK-CONV-3). They keep these values until the master's and slave's own rules change them after `rst_ni` has returned to 1. |
| TSB-RST-2 | The master and the slave of one TSB link are reset by the same `rst_ni`. A request outstanding at a rising edge with `rst_ni` = 0 is abandoned: no response is given for it, and the slave's state change for it (if any) is undefined. |

## 7. Internal signals observable by DV

None. TSB is a protocol; DV observes only the signals of section 3 on the ports
named in each block spec.

## 8. DV checks implied by this spec (informative)

A TSB protocol checker (SVA bound to any TSB port) can assert, from the rules
above: TSB-HS-2 (stability while stalled); TSB-OUT-1 (no `req_valid` while
outstanding); TSB-RSP-1 and TSB-RSP-3 (one `rsp_valid` per transfer, none
spurious); TSB-RSP-2 (latency, using the slave's stated latency); TSB-RST-1;
BLK-CONV-6 (no X on `req_valid`, `req_ready`, `rsp_valid`). TSB-HS-4 is a
structural rule, checked by review or lint, not by simulation.

## 9. Open items

1. **RAM and IMEM latency.** Their TSB latencies (TSB-RSP-2) are set in their
   block specs, pending ADR 0002 A7 and A8 (an external framebuffer memory would
   not have latency 1).
