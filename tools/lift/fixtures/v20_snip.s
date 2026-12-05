v20_self:
  cmpi.l #$0, d0
  beq.b v20_out
  subq.w #$1, d0
  bra.b v20_self
v20_out:
  rts
