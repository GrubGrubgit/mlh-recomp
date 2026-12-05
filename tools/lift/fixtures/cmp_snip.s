cmp_demo:
  cmpa.w d0, a0
  bne.b Lne
  eori.b #$3, $0(a5)
Lne:
  clr.l (a0)+
  rts
cmpi_demo:
  cmpa.w #$8005, a0
  bne.b Lne2
  eori.b #$3, $0(a5)
Lne2:
  clr.l (a0)+
  rts
