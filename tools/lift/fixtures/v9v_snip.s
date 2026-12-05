v_d1:
  divu.w #$a, d0
  divu.w #$2, d1
  rts
v_d2:
  divu.w #$a, d4
  divu.w d3, d2
  rts
v_d3:
  divu.w #$1, d4
  divu.w #$0, d5
  rts
v_d4:
  divs.w d2, d4
  divs.w d3, d5
  divs.w d7, d6
  rts
