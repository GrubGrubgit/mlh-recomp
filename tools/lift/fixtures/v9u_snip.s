u_call:
  movea.l #$1000, a0
  jsr (a0)
  movea.l #$1004, a0
  jmp (a0)
  rts
u_t1:
  moveq #$11, d0
  rts
u_t2:
  moveq #$22, d0
  rts
u_idx:
  jsr (a1,d0)
  rts
u_def:
  movea.l #$2000, a0
  jsr (a0)
  rts
u_jmp:
  jmp $1004(pc)
  rts
