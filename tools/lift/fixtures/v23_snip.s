sub23:
  moveq #$5, d0
  rts
caller23a:
  bsr.b sub23
  moveq #$7, d1
  rts
caller23b:
  bsr.b $2000
  moveq #$9, d2
  rts
sub23abs:
  moveq #$b, d3
  rts
