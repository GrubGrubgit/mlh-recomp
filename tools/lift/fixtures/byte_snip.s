byte_demo:
  move.b d0, d1
  move.b $100(a5), d2
  move.b d2, $102(a5)
  rts
