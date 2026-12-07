# Lifter (68k to portable C) -- main-session lift

Goal: translate each analyzed Code range into C functions with explicit CPU state (see runtime.h), resolving jsr/bsr/rts as C calls, jmp/bra as gotos/calls, trap/rte as runtime switches. Mirrors def7cmrvqe recomp/tools/lift pattern (main-session integration, not side-game busy work).

Current 2026-12-07: lift is the product path (Stage-1 interpreter deleted per 8.3). Static per-function C in gen/ (gitignored build output). Bus-accurate runtime lives in engine/ (symlinked as tools/lift/runtime.h, z80core.h).

## v0 (superseded 2026-12-06: coverage far beyond v0)
- runtime.h: D0-D7 A0-A7 SR PC cycles + RD/WR helpers + setZN.
- lift.py handles: moveq, nop, rts, jsr-label (C call), bra-label (goto), bne/beq (cond goto) -- fixture-driven, one group at a time.
- Fixture: fixtures/leaf_snip.s (real leaf fn) -> lift + run checks.
- Whole-ROM rule: fall-through tail-call, branch-to-entry call+return, same as BM.

## Current coverage 2026-12-07 (debt 5/20 CLOSED)
- lift.py 3112 lines, 578 emit sites: full ALU (add/sub/addx/subx/addq/subq/addi/subi/cmpi/and/or/eor/andi/ori/eori/not/neg/clr/tst/cmp/cmpa/mulu/muls/divu/divs/exg/ext/swap), shifts/rotates (asl/asr/lsl/lsr/rol/ror/roxl/roxr, dynamic + X-chain), bitops (btst/bset/bclr/bchg static+dynamic), movem/movep/lea/link/unlk/pea, branches/bcc/dbcc, jsr/jmp direct + indirect via dispatch() + indexed, trapv/rte/rtr/move-usp, bus-accurate RD/WR via engine/.
- Proof: 56/56 fixtures PASS, 1117 entries emitted (gen/mega_snip.s 29k lines), boot trajectories green to frame 550, survey 895/895.

## Bus accuracy 2026-12-07 (debt 6/20 CLOSED)
- RD8/16/32 + WR8/16/32 route 0xA00000-0xFF0000 through pump (VDP/IO/Z80) when pump_enabled (boot driver); fixtures see MEM semantics (pump off). Proof: engine/runtime.h pump_rd16/pump_wr16 bus ranges + idle/start490 + pack trajectories 0 diffs + 56/56 PASS.

## Indirect dispatch 2026-12-07 (debt 7/20 CLOSED)
- dispatch(uint32_t a) switch + gen/dispatch.csv 59 rows (jmp-pc-idx tables); jsr (An) +16, jmp (An) +8, jsr (d16,An,Xn) +22 per fork costs; v9u/v9x survey green. Whole-ROM indirect sites lift without trap.
