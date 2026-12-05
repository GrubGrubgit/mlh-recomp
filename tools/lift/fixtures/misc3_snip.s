unlk_demo:
  unlk a6
  rts
cmpib_demo:
  cmpi.b #$1, -$4f1f.w
  cmpi.b #$2, -$3ce4.w
  rts
subql_demo:
  subq.l #$1, a1
  subq.l #$7, d0
  rts
tas_demo:
  tas.b -$14c0.w
  tas.b -$14c0.w
  rts
addib_demo:
  addi.b #$c, $6b(a5)
  rts
cmpiw_demo:
  cmpi.w #$1b, (a7)
  cmpi.w #$7, (a7)
  rts
orccr_demo:
  ori.b #$4, ccr
  rts
addqw_demo:
  addq.w #$1, (a7)
  addq.w #$1, (a0)
  rts
addqw2_demo:
  addq.w #$2, a1
  addq.w #$8, a0
  addq.w #$1, a6
  rts
addwd_demo:
  add.w d0, $6(a0)
  add.w d1, $4(a5)
  rts
addql_demo:
  addq.l #$1, (a5)
  addq.l #$1, $8(a5)
  rts
addql2_demo:
  addq.l #$2, -$3b10.w
  addq.l #$1, d1
  rts
subqw_demo:
  subq.w #$2, a2
  rts
movep_demo:
  movep.w d0, $0(a0)
  rts
tstw_demo:
  tst.w $ffffbdba.l
  rts
