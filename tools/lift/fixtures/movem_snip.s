movem_demo:
  movem.l d4/a5, -(a7)
  movem.l (a7)+, d6/a4
  rts
movemw_demo:
  movem.w d0-d1, -(a7)
  movem.w (a7)+, d0-d1
  rts
