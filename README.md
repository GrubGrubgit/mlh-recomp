# mlh-recomp

Mutant League Hockey static-recomp output (portable C). Built from mlh-disasm; mirrors bm-recomp workflow.

## Stage 1: 68k interpreter (current)

src/interp.c plus src/cpu.h plus src/main.c: a direct-execution 68k interpreter used as the
semantic reference before transpiling to C. It boots the real ROM from the reset vector,
passes the region check and the full-ROM checksum 0x3583AC09, and runs 8M steps into
boot (VDP init, VRAM clears) with zero off-track PCs versus the BlastEm oracle coverage.
It currently parks at the first VBLANK-wait loop at 0x3FE (bra to self) - interrupt
emulation (IRQ6/VBLANK via vector 0x78) plus a minimal VDP-status model is the next work item.

Usage: make, then ./recomp ROM STEPS DUMPAT - traces each PC to the project
scratch itrace file (never committed) and can dump all registers at step DUMPAT.

## Bugs fixed in the interpreter (record)

- An-direct EA mode 1 had no resolve_ea case (fell into absolute-short, ate the next
  word): suba.l a0,a0 set a0 to garbage and the checksum summed the wrong range.
- BGT and BLE conditions missed their Z term (acted as BGE and BLT): the checksum
  loop ran one extra iteration and failed.
- ADDI and SUBI wrote back only the immediate, dropping the destination value.
- Register shifts decoded direction and type from the wrong bits (bit 5 and bits 4-3
  instead of bit 3 and bits 5-4): every shift except ASR and ROL ran as the wrong op.
- CMPA.L was wrongly excluded by the EOR guard and stopped the run; carry and borrow in
do_add and do_sub now mask inputs and use 64-bit carry (fixes UB shift-by-32).

## Known gaps (see parent DEBT.md)

EOR-to-Dn decodes as CMP (silent), CMPM unhandled, ASL and LSR family V-flag and
mem-shift X and C and V edge cases approximate, ADDX and SUBX stop loudly, STOP and TRAP
and privilege and interrupts not yet implemented.
