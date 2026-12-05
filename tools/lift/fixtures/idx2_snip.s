idxmv_demo:
  move.l (a0,d0), -(a7)
  move.l d0, $6(a5,d1)
  rts
idxmv2_demo:
  move.w (a3,d0), $14(a0)
  move.w d0, (a2,d4)
  rts
idxmv3_demo:
  move.b (a1,d0), $68(a4,d1)
  move.b d1, $3(a5,d0)
  rts
idxmv4_demo:
  move.w $24(a5), $2a(a5,d0)
  move.w $4(a1,d2), $c(a5)
  rts
idxmv5_demo:
  move.l $4(a0,d0), -(a7)
  cmpi.b #$20, (a4,d1)
  rts
idxmv6_demo:
  move.l (a0,d0), (a2)
  move.w (a3,d0), (a2)+
  rts
idxmv7_demo:
  move.b (a1,d3), (a0)+
  cmp.b (a1,d5), d3
  rts
idxmv8_demo:
  move.l (a0,d0), $2c(a3)
  move.l (a2), (a7,d0)
  rts
idxmv9_demo:
  move.b $2(a5,d3), (a0)
  move.w $2(a0,d0), -$1880.w
  rts
idxmv10_demo:
  move.b d0, (a0,d1)
  move.w d3, (a0,d0)
  rts
idxmm_demo:
  movem.w (a4,d0), d0-d2
  movem.w $10(a4,d5), d3-d4
  rts
