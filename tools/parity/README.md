# parity - committed verification harness (vendored from scratch 2026-12-07 for debt burn-down)

cap2.py: GDB capture driver (entry-bp + ret-bp, stray-tolerant, 3x RAM retry, ports snapshot).
cmpfn.py / cmp.py: oracle-vs-lift comparators (24-bit A-mask, sysbyte-masked SR: GDB CCR reads 0 under NEW_CORE stub).

Run logs + RAMs stay in scratch (never in git); cite log hashes in CHANGELOG.
Origin: scratch/parity/ (sibling sessions still use those copies; keep in sync when hardening).
