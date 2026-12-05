t9q_moveb:
  move.b $200400.l, d0
  rts
t9q_movel:
  move.l -$100.w, $10(a1)
  move.l #$12345678, -$f0.w
  rts
t9q_neg:
  neg.b d0
  neg.w -$8(a2)
  rts
t9q_mulcmp:
  mulu.w $400.w, d2
  cmpi.l #$11223344, d3
  rts
t9q_cmpadd:
  cmpi.w #$1234, $200500.l
  add.l (a0)+, d4
  rts
t9q_roxsub:
  roxl.w #$1, d5
  sub.l a6, d6
  rts
t9q_movea:
  movea.w d0, a1
  movea.w (a2), a3
  rts
t9q_memmv:
  move.w (a0)+, $10(a1)
  move.l (a2), -$4(a3)
  rts
t9q_absl:
  move.l $200600.l, $14(a4)
  move.w a5, (a6)
  rts
t9q_scc:
  st.b d0
  sf.b d1
  cmpi.l #$11223344, d7
  rts
