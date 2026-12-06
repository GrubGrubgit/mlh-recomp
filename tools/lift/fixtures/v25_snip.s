# ENTRY
rte_leaf:
  moveq #$5, d0
  rte
# ENTRY
rtr_leaf:
  moveq #$7, d1
  rtr
# ENTRY
trapv_leaf:
  moveq #$9, d2
  trapv
  moveq #$3, d3
  rts
