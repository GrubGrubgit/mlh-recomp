v14_rec:
  cmpi.l #$0, d0
  beq.b v14_done
  subq.w #$1, d0
  bsr.b v14_rec
v14_done:
  rts
