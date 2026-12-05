mwpi_demo:
  move.w d0, (a0)+
  move.w d1, (a5)+
  rts
shm_demo:
  lsl.w (a6)
  asr.w $4(a5)
  rts
mlpi_demo:
  move.l (a1)+, (a2)
  move.w (a3)+, -(a7)
  rts
eorcmp_demo:
  eor.w d2, (a0)+
  cmp.b (a1)+, d3
  rts
sbbadd_demo:
  sub.b d0, (a1)+
  add.b d1, (a2)+
  rts
subadd_demo:
  sub.b #$40, d2
  add.l (a6), d0
  rts
addsub_demo:
  add.l #$10000, d2
  sub.l #$10001, d0
  rts
addw_demo:
  add.w a0, d2
  add.w (a5), d3
  rts
ornot_demo:
  or.l -$14d6.w, d0
  not.b d1
  not.l d2
  not.b -$100.w
  rts
andi_demo:
  andi.b #$c0, d0
  andi.b #$3f, d1
  andi.w #$3, -$6(a6)
  rts
andstk_demo:
  and.w (a0,d0), d1
  move.w (a2), $14(a7)
  rts
tst_demo:
  tst.b $200500.l
  tst.b (a0)+
  rts
mbmm_demo:
  move.b (a5), (a0)
  move.b $1(a5), (a1)
  move.b (a2), $1(a3)
  rts
stack_demo:
  move.l $10(a5), -(a7)
  move.l (a7)+, $10(a5)
  rts
stk2_demo:
  move.l (a0)+, $24(a7)
  move.l #$1234, (a1)
  rts
mbidx_demo:
  move.b (a1,d1), $1(a0)
  move.b (a3,d0), $2(a2)
  move.b (a4), $2(a5,d3)
  rts
mbidx2_demo:
  move.b $14(a0,d0), (a5,d0)
  move.b $3(a2,d0), $3(a2,d4)
  move.b #$0, (a1,d2)
  rts
mwidx_demo:
  move.w d0, $6(a0,d4)
  move.w $2(a1,d1), $2(a1,d4)
  rts
mlidx_demo:
  move.l $6(a1,d1), (a0)
  move.l a0, $14(a6,d1)
  rts
mlidx2_demo:
  move.l (a1), $34(a6,d1)
  move.w (a0,d0), $c00004.l
  rts
addamovep_demo:
  adda.w $4(a1,d0), a0
  movep.l d1, $2(a3)
  rts
rot_demo:
  ror.l #$1, d1
  roxr.l #$1, d3
  roxr.w #$1, d0
  roxl.l #$1, d4
  asl.b #$2, d5
  rts
oradd_demo:
  or.l $8(a5), d0
  add.w d0, -$100.w
  adda.w (a1)+, a2
  cmp.b -$200.w, d2
  rts
