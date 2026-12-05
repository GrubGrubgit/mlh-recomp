link_demo:
  link.w a6, #$fff2
  rts
bitabs_demo:
  bset.b #$5, -$3599.w
  bset.l #$0, d3
  bset d4, -$12(a6)
  clr.w $4(a5)
  rts
