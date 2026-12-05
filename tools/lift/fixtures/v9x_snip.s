x_disp:
  jmp $1000(pc,d0)
  rts
x_c0:
  moveq #$11, d0
  rts
x_c1:
  moveq #$3, d0
  rol.l #$2, d0
  and.w $a(a2), d0
  ori.b #$c8, $46(a6,d1)
  ori.b #$b4, -$56(a6,a2.l)
  move.b -$187a.w, (a0,d3)
  rts
