idxw_demo:
  move.w (a0,d0), d0
  move.w $2(a1,d2), d1
  rts
idxa_demo:
  movea.l (a0,d0), a0
  movea.l $14(a6,d1), a1
  rts
idxb_demo:
  move.b (a5,d4), d0
  move.b -$21(a5,d0), d1
  rts
idxcmp_demo:
  cmp.w (a1,d1), d0
  cmp.w $4e(a5,d1), d3
  rts
idxlea_demo:
  lea.l (a4,d0), a0
  lea.l $6(a4,d0), a1
  rts
idxclr_demo:
  clr.b (a4,d0)
  clr.b $3d(a5,d0)
  rts
idxtst_demo:
  tst.l $6(a5,d1)
  tst.b (a0,d1)
  rts
idxalu_demo:
  add.w (a0,d2), d0
  sub.w (a0,d3), d1
  rts
idxmul_demo:
  mulu.w (a0,d1), d0
  rts
idxmovl_demo:
  move.l (a0,d0), d0
  move.l $6(a5,d1), d2
  rts
idxadda_demo:
  adda.w (a0,d2), a0
  or.b (a1,d1), d0
  rts
idxor_demo:
  or.w (a0,d1.l), d0
  rts
idxbit_demo:
  btst #$7, $1(a0,d2)
  bchg #$0, (a0,d1)
  rts
idxbit2_demo:
  btst d2, $1(a0,d0)
  rts
