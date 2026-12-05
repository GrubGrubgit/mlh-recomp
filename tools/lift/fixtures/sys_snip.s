and_demo:
  and.b #$f, d0
  rts
ccr_demo:
  eori.b #$4, ccr
  rts
sr_demo:
  move.w sr, -(a7)
  ori.w #$700, sr
  rts
