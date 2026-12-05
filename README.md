# mlh-recomp

Mutant League Hockey static-recomp output (portable C). Built from mlh-disasm; mirrors bm-recomp workflow.

## Product path: static lift (current)

tools/lift (LIFTER.md, runtime.h, lift.py) emits one C function per ROM function into gen/. `make test` builds and runs the fixture tests (v0: leaf PASS). Oracle is the BlastEm fork + ROM.

## Superseded scaffold (NOT product, NOT oracle)

reference-interp-SUPERSEDED/ (moved from src/ 2026-12-06 per owner order): a hand-written 68k interpreter. Never in the plan or spec. Kept in history only; never built, never a parity target.

---

## History: superseded interpreter notes (NOT current)

src/interp.c plus src/cpu.h plus src/main.c: a direct-execution 68k interpreter used as the
semantic reference before transpiling to C. It boots the real ROM from the reset vector,
passes the region check and the full-ROM checksum 0x3583AC09, and runs 8M steps into
boot (VDP init, VRAM clears, currently 0x30B8) with zero off-track PCs versus the BlastEm
oracle coverage (276 unique PCs, all observed). The first VBLANK-wait loop at 0x3FE (bra to self) - interrupt
emulation (IRQ6/VBLANK via vector 0x78) plus a minimal VDP-status model is the next work item.

Usage: make, then ./recomp ROM STEPS DUMPAT - traces each PC to the project
scratch itrace file (never committed) and can dump all registers at step DUMPAT.

## Bugs fixed in the interpreter (record)

- An-direct EA mode 1 had no resolve_ea case (fell into absolute-short, ate the next
  word): suba.l a0,a0 set a0 to garbage and the checksum summed the wrong range.
- BGT and BLE conditions missed their Z term (acted as BGE and BLT): the checksum
  loop ran one extra iteration and failed.
- ADDI and SUBI wrote back only the immediate, dropping the destination value.
- Register shifts used the wrong bit split (ir bit 8, type bits 5-4, dir bit 3). Correct 68k split is count bits 11-9, direction bit 8, size bits 7-6, count-mode bit 5, type bits 4-3, reg bits 2-0. The old split turned ASL into ASR-with-register-count (often count 0, a no-op) and hung boot in the 0x2E0C copy loop; vasm-assembled ASL/ASR pairs confirm the mapping.
- CMPA.L was wrongly excluded by the EOR guard and stopped the run; carry and borrow in
do_add and do_sub now mask inputs and use 64-bit carry (fixes UB shift-by-32).
- PC-relative EA used the post-extension PC as base (off by 2). d16-PC, d8-PC-Xn now use extension-address base (cpu.pc - 2); LEA tables resolve correctly (a0 0xA00000, a1 0xA11100, etc).
- SR restores now swap USP and SSP on S-bit change (write_sr); RTR preserves the high byte, RTE pops SR and PC with supervisor-frame handling; reset starts supervisor 0x2700. Without the swap the 0x149AC epilogue restores garbage stacks.
- BTST always wrote back even for test-only sub 0, corrupting memory; test-only BTST no longer writes. Cart ROM writes (below 0x200000) are ignored as on hardware, so Z80 copy and IO writes cannot corrupt the image.

## Known gaps (see parent DEBT.md)

EOR-to-Dn decodes as CMP (silent), CMPM unhandled, ASL and LSR family V-flag and
mem-shift X and C and V edge cases approximate, ADDX and SUBX stop loudly, STOP and TRAP
and privilege and interrupts not yet implemented.
