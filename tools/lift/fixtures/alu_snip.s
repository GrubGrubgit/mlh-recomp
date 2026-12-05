alu_demo:
  sub.w #$5, d0
  asr.l #$1, d0
  lsl.w #$2, d1
  tst.l d0
  clr.b $0(a5)
  rts
borrow_demo:
  sub.w #$5, d0
  rts
shr_demo:
  lsr.w #$1, d0
  rts
