moveaw_demo:
  movea.w #$0, a0
  movea.w a5, a4
  movea.w $3a(a5), a0
  movea.w -$3d46.w, a5
  rts
adda_demo:
  adda.w d2, a5
  adda.w #$4aa, a0
  rts
cmpa_demo:
  cmpa.w $24(a6), a5
  cmpa.l -$383a.w, a4
  rts
cmpx_demo:
  cmp.w $4(a5), d1
  cmpi.w #$300, $20(a5)
  cmpi.l #$ffffc406, -$3c0a.w
  rts
sr2_demo:
  andi.w #$f8ff, sr
  rts
