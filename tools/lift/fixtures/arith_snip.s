arith_demo:
  move.w #$10, d0
  add.w d0, d0
  addq.w #$1, d0
  cmp.w #$21, d0
  bne.b Lne
  exg.l d0, d1
Lne:
  rts
carry_demo:
  addq.w #$1, d0
  rts
