# ENTRY
moveal_imm_full32:
  movea.l #$44444444, a1
  move.l a1, d0
  movea.l #$66666666, a1
  move.l a1, d1
  movea.l #$55555555, a2
  move.l a2, d2
  movea.l #$ffff0000, a0
  move.l a0, d3
  rts
