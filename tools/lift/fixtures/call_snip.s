callee:
  moveq #$5, d0
  rts
caller:
  jsr callee
  moveq #$7, d1
  rts
