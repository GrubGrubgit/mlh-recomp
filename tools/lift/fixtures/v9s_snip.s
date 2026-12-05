s1_demo:
  move.l $4(a0,d0), $6a(a3)
  move.l (a1), (a2)
  rts
s2_demo:
  lsr.w (a6)
  lsr.w -$c(a6)
  lsr.w -$380c.w
  rts
s3_demo:
  cmp.l #$800, d1
  cmp.l #$3d70a, d0
  cmp.l #$800000, d2
  rts
s4_demo:
  move.w $1cfea.l, (a1)
  move.l #$58020003, $c00004.l
  move.l #$40020010, $c00004.l
  rts
s5_demo:
  move.b (a0,d1), (a1,d2)
  move.b (a0,d1), (a0)
  rts
s6_demo:
  cmpa.l (a1)+, a0
  cmpi.w #$40, $6(a4,d0)
  addi.w #$c0, $14(a5)
  rts
s7_demo:
  movea.w (a0,d0), a0
  pea.l $c0000080.l
  rts
s8_demo:
  addi.l #$c00, $10(a5)
  addi.l #$2d00, $10(a5)
  rts
s9_demo:
  muls.w $6(a5), d1
  btst d0, (a1)
  rts
s10_demo:
  move.b (a1)+, (a2)
  cmpi.b #$20, (a3)+
  rts
s11_demo:
  move.b (a5)+, $11(a3)
  move.w (a0)+, (a1)
  rts
s12_demo:
  tst.l $a10008.l
  cmpa.w -$4272.w, a0
  not.w -$10(a6)
  move.b -$187c.w, $1f(a0)
  rts
s13_demo:
  sub.w $4(a0,d2), d1
  rts
