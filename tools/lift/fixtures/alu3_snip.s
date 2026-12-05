addl_demo:
  add.l d2, d0
  add.l d1, d0
  rts
addl2_demo:
  add.l d0, (a5)
  sub.l d0, (a5)
  rts
addl3_demo:
  add.l $8(a6), d1
  sub.l $8(a5), d1
  rts
orl_demo:
  or.l #$40000000, d1
  or.l d1, d0
  rts
andl_demo:
  and.l #$fff, d0
  neg.l d0
  rts
muls_demo:
  muls.w d1, d2
  mulu.w -$6(a6), d1
  rts
mulu_demo:
  mulu.w (a0), d0
  rts
adda_demo:
  adda.l d0, a0
  adda.l d0, a5
  rts
suba_demo:
  suba.l #$18, a7
  suba.w d4, a7
  rts
suba2_demo:
  suba.w #$5c, a7
  adda.w -$1952.w, a0
  rts
cmpa_demo:
  cmpa.w a1, a5
  cmpa.l a5, a0
  rts
