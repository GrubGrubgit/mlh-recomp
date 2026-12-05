y_alu:
  addi.w #$20, d3
  subi.w #$1c, d5
  ori.w #$c00, d2
  divu.w -$2(a6), d1
  add.l -$1956.w, d0
  adda.l a3, a1
  cmpi.l #$5, (a4)
  cmp.l (a5), d0
  rts
y_abs:
  subq.w #$1, $300000.l
  addq.w #$1, $300002.l
  clr.w $300004.l
  st.b $300006.l
  rts
y_move:
  movep.l $0(a1), d1
  move.l d6, (a6,d4)
  move.l a1, (a3,d6)
  move.l $300300.l, d3
  move.l $300300.l, (a6,d4)
  move.l $10(a1), (a2)+
  move.b $11(a1), (a2)+
  move.b -(a3), d7
  tst.b -(a1)
  rts
y_trap:
  illegal
  rts
