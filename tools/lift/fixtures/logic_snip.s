andw_demo:
  and.w #$ff, d0
  rts
orw_demo:
  or.w #$60, d3
  or.w -$35a4.w, d0
  rts
eorw_demo:
  eori.w #$80, d0
  eor.w d4, d5
  rts
mulu_demo:
  mulu.w d0, d2
  mulu.w #$2d, d0
  rts
scc_demo:
  sne.b d3
  smi.b d4
  rts
miscc_demo:
  andi.b #$fb, ccr
  btst d4, -$12(a6)
  rts
