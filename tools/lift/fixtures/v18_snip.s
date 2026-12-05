v18_movemneg:
  movem.w d0-d1, -$100.w
  movem.w -$100.w, d2-d3
  rts
