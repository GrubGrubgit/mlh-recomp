loop_demo:
  move.w #$3, d0
  move.w #$0, d1
Ltop:
  addq.w #$1, d1
  dbra d0, Ltop
  rts
