w_main:
  jsr w_next
  rts
# ENTRY
w_tail:
  moveq #$5, d0
  bra.w w_next2
# ENTRY
w_next:
  moveq #$7, d0
  rts
# ENTRY
w_next2:
  addq.w #$1, d0
  rts
# ENTRY
w_cond:
  cmpi.l #$1, d0
  beq.b w_eq
  moveq #$0, d0
  rts
# ENTRY
w_eq:
  moveq #$9, d0
  rts
# ENTRY
w_sw:
  jmp $4000(pc,d0)
w_L0:
  moveq #$11, d0
  bra.w w_out
w_L1:
  moveq #$22, d0
  bra.w w_out
w_out:
  rts
