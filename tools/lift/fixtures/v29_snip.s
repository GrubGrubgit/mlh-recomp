# ENTRY
wait29x:
  cmp.w #$10, d0
  bge.b $3100
  moveq #$7, d1
  rts
# ENTRY
wait29y:
  cmp.w d0, d1
  bge.b wait29y
  moveq #$9, d2
  rts
