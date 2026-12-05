tst_demo:
  move.l $100(a5), d0
  tst.w d0
  beq.b Lz
  cmpi.b #$5, $10(a5)
  bne.b Lnz
Lz:
  move.l d0, -$4(a6)
Lnz:
  rts
