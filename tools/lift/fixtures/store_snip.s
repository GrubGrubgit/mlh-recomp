store_demo:
  move.w d0, -$10.w
  move.l a0, -$12.w
  movea.l #$FFC900, a0
  move.w #$7, $4(a0)
  move.b #$9, d1
  rts
