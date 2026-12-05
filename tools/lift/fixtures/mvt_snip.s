mvl1_demo:
  move.l d0, d1
  move.l a0, (a5)
  rts
mvl2_demo:
  move.l d2, (a0)
  move.l a1, $c(a5)
  rts
mvl3_demo:
  move.l d3, (a1)+
  move.l (a2)+, (a3)+
  rts
mvl4_demo:
  move.l (a4), -$39ee.w
  move.l a5, -$4(a6)
  rts
mvw1_demo:
  move.w a5, -(a7)
  move.w a0, -(a7)
  rts
mvw2_demo:
  move.w a5, $4a0(a4)
  move.w $4(a1), -(a7)
  rts
mvw3_demo:
  move.w (a5), -(a7)
  move.w $c00004.l, d0
  rts
mvw4_demo:
  move.w -$359a.w, (a0)
  move.w -$187e.w, $10(a0)
  rts
mvw5_demo:
  move.w $4(a6), $4(a5)
  move.w d1, (a5)
  rts
mvsr_demo:
  move.w (a7)+, sr
  rts
mvb1_demo:
  move.b d0, (a5)
  move.b (a3)+, d0
  rts
mvb2_demo:
  move.b d1, (a0)+
  move.b (a0)+, d2
  rts
mvb3_demo:
  move.b $6e(a0), $6e(a5)
  rts
