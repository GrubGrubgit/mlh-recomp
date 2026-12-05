maw_demo:
  movea.w (a7)+, a5
  movea.w (a7)+, a0
  rts
shb_demo:
  lsl.b #$2, d1
  lsr.l #$8, d0
  rts
shw_demo:
  lsl.l #$8, d0
  lsr.w #$1, d2
  rts
shw2_demo:
  lsl.w #$2, d3
  not.w d0
  rts
eorb_demo:
  eor.b d4, d3
  eor.b d4, d0
  rts
orb_demo:
  or.b d4, d0
  or.b $6(a4), d1
  rts
orb2_demo:
  or.b #$80, d3
  eori.b #$80, d0
  rts
eoriw_demo:
  eori.w #$1, -$3cde.w
  rts
stb_demo:
  st.b -$3bfb.w
  st.b $6f(a5)
  rts
subq_demo:
  subq.b #$1, d2
  subq.b #$1, $3a0(a4)
  rts
addq_demo:
  addq.b #$1, d0
  rts
cmpw_demo:
  cmp.w (a0)+, d1
  rts
addw_demo:
  add.w -$3d2c.w, d0
  rts
orw_demo:
  or.w d0, -$5000.w
  or.w (a0)+, d1
  rts
orw2_demo:
  or.w $2(a0), d0
  rts
