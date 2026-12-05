andi_demo:
  andi.b #$8, $3a1(a4)
  andi.w #$ff, d0
  rts
bitd_demo:
  bclr d4, -$12(a6)
  bset #$7, (a0)
  rts
bitl_demo:
  bclr.l #$1f, d0
  bclr.l d0, d3
  bset.l d1, d0
  rts
bitm_demo:
  bchg.b #$3, (a1)
  bclr.b #$3, (a1)
  btst.b #$3, (a1)
  rts
subb_demo:
  sub.b $6(a0), d0
  sub.b (a1), d1
  rts
addl_demo:
  add.l d1, $8(a5)
  rts
subw_demo:
  sub.w -$3cde.w, d2
  rts
eorw_demo:
  eor.w d1, (a7)
  eor.w d0, $4(a5)
  rts
movep_demo:
  movep.w $0(a0), d1
  rts
andw_demo:
  and.w d4, d2
  or.w d4, d2
  rts
andl_demo:
  and.l d1, d2
  eor.l d1, d0
  rts
muls_demo:
  muls.w (a7)+, d0
  rts
roxr_demo:
  roxr.b #$1, d3
  rts
