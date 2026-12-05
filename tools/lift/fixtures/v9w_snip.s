w_d1:
  lsl.l d1, d0
  lsl.l d3, d2
  rts
w_d2:
  lsl.w d2, d1
  rts
w_d3:
  lsr.w d2, d1
  lsr.w d4, d3
  rts
w_d4:
  asr.l d2, d0
  asr.l d1, d3
  rts
w_d5:
  asl.l d4, d5
  asl.w d3, d1
  rts
w_d6:
  ror.l d2, d0
  ror.l d3, d1
  rts
w_d7:
  addx.l d0, d4
  subx.l d3, d0
  rts
w_d8:
  subx.b d0, d0
  rts
w_d9:
  sbcd.b d4, d0
  sbcd.b d1, d5
  rts
