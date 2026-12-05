copy_demo:
  move.w d0, d1
  move.w $100(a5), d2
  move.w d2, $102(a5)
  move.w #$ff, -$20.w
  rts
