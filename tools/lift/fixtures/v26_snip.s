# ENTRY
sr_set:
  move.w #$2700, sr
  rts
# ENTRY
usp_roundtrip:
  moveq #$40, d0
  movea.l d0, a6
  move a6, usp
  moveq #$0, d0
  movea.l d0, a6
  move usp, a6
  rts
# ENTRY
reset_tails_alu:
  move.l #$12345678, $ff0000.l
  move.l #$ff0000, d1
  movea.l d1, a2
  moveq #$40, d0
  movea.l d0, a0
  adda.l (a2)+, a0
  move.l #$abcdef01, d2
  andi.l #$ff, d2
  addi.l #$40000003, d2
  subi.b #$20, d2
  rts
# ENTRY
reset_tails_ror:
  moveq #$81, d1
  ror.b #$1, d1
  rts
