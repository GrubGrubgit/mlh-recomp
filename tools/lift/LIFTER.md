# Lifter (68k to portable C) -- main-session lift

Goal: translate each analyzed Code range into C functions with explicit CPU state (see runtime.h), resolving jsr/bsr/rts as C calls, jmp/bra as gotos/calls, trap/rte as runtime switches. Mirrors def7cmrvqe recomp/tools/lift pattern (main-session integration, not side-game busy work).

Current: mlh-recomp/src is the Stage-1 interpreter (semantic reference). This lift is Stage-2: static per-function C in mlh-recomp/gen/.

## v0 (in progress)
- runtime.h: D0-D7 A0-A7 SR PC cycles + RD/WR helpers + setZN.
- lift.py handles: moveq, nop, rts, jsr-label (C call), bra-label (goto), bne/beq (cond goto) -- fixture-driven, one group at a time.
- Fixture: fixtures/leaf_snip.s (real leaf fn) -> lift + run checks.
- Whole-ROM rule: fall-through tail-call, branch-to-entry call+return, same as BM.
