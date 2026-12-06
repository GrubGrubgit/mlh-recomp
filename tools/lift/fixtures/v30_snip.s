# ENTRY
leal_se_forms:
  lea.l -$1e9c.w, a0
  move.l a0, d0
  lea.l -$4f00.w, a5
  move.l a5, d1
  lea.l $ffffc2dc.l, a3
  move.l a3, d2
  lea.l $1f0.l, a4
  move.l a4, d3
  rts
