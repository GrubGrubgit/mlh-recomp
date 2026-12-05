hold_timers_clear:
  lea.l $b056.w, a0
  clr.l (a0)+
  clr.l (a0)
  rts
