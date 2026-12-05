cmpb_demo:
  cmp.b $69(a5), d0
  cmp.b #$11, d0
  rts
cmpl_demo:
  cmp.l $c(a1), d0
  rts
addqb_demo:
  addq.b #$1, -$3ce4.w
  addq.b #$1, $71(a5)
  rts
