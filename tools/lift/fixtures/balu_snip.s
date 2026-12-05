addb1_demo:
  add.b d1, d0
  add.b #$2d, d0
  rts
addb2_demo:
  add.b $6(a0), d0
  add.b -$4f19.w, d0
  rts
subb1_demo:
  sub.b d1, d0
  sub.b -$4286.w, d2
  rts
subb2_demo:
  sub.b d0, $6b(a5)
  rts
addw_demo:
  add.w (a7)+, d0
  rts
subw1_demo:
  sub.w (a7)+, d0
  sub.w (a0), d0
  rts
subw2_demo:
  sub.w d0, $e(a5)
  sub.w d0, (a1)
  rts
btst_demo:
  btst.l #$6, d0
  btst.l d1, d3
  rts
lea_demo:
  lea.l (a4), a0
  lea.l $b874(pc), a3
  rts
misc2_demo:
  addq.l #$8, a4
  cmp.w (a0), d0
  rts
