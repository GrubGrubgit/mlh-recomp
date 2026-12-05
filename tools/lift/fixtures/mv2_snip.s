jmp_demo:
  jmp $1234.l
  moveq #$9, d0
target1234:
  moveq #$5, d0
  rts
mvl5_demo:
  move.l $4(a5), -$3c0e.w
  move.l #$11111111, d3
  rts
mvl6_demo:
  move.l #$1bad6, -$10(a6)
  move.l (a1), -(a7)
  rts
mvl7_demo:
  move.l $4(a2), $6(a1)
  move.l a5, d0
  rts
mvw6_demo:
  move.w $a(a5), -$3d30.w
  move.w -$3cda.w, -(a7)
  rts
mvw7_demo:
  move.w a4, d3
  rts
mvb4_demo:
  move.b (a1)+, (a0)+
  move.b d2, -$14c0.w
  rts
mvb5_demo:
  move.b $b(a0), -(a7)
  cmpi.b #$20, (a0)
  rts
mva_demo:
  movea.l d1, a0
  movea.l d1, a5
  rts
cmpbd_demo:
  cmp.b d0, d2
  cmp.b (a5), d0
  rts
cmpl_demo:
  cmp.l d3, d0
  cmp.l -$35aa.w, d1
  rts
