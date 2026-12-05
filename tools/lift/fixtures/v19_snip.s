v19_movemnd:
  movem.w d0-d1, -$e(a6)
  movem.w -$e(a6), d2-d3
  rts
