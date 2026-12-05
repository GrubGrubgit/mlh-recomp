t1_demo:
  move.l $2000(pc,d0), -(a7)
  move.l $2010(pc,d1.l), -(a7)
  rts
t2_demo:
  move.w $2020(pc,d2), d3
  move.w $2040(pc,d4.l), d5
  rts
t3_demo:
  move.w $2030(pc,d2), $8(a5)
  move.w $2034(pc,d2), -$8(a5)
  rts
t4_demo:
  move.b $2040(pc,d4), d5
  move.b $2050(pc,d7.l), d6
  rts
t5_demo:
  movea.l $2060(pc,d0), a1
  rts
t6_demo:
  lea.l $2070(pc,d1), a2
  rts
t7_demo:
  add.b $2080(pc,d3), d6
  rts
