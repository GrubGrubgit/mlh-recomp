timer_start:
  btst.b #$1, $7(a5)
  bne.b Lskip
  bset.b #$0, $7(a5)
  move.l $ca56.w, (a5)
Lskip:
  rts
