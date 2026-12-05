prologue_demo:
  move.l a5, -(a7)
  lea.l -$10.w, a5
  move.w #$7, d0
  move.w d0, -(a7)
  move.w (a7)+, d1
  movea.l (a7)+, a5
  rts
