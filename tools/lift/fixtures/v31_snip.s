# ENTRY
movem_abs_forms:
  movem.w $1ca58.l, d0-d3
  movem.w $ff00.w, d4-d5
  movem.l d6-d7, $ffc010.l
  rts
