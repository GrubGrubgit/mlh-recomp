CC=gcc
CFLAGS=-O2 -Wall
# Product path: static lift (tools/lift -> gen). Interpreter lives in
# reference-interp-SUPERSEDED (superseded scaffold, not built, not oracle).
# v0 gate: lift fixture test builds and passes.
test:
	mkdir -p ../scratch/lift-v0
	python3 tools/lift/lift.py tools/lift/fixtures/leaf_snip.s ../scratch/lift-v0/leaf.c
	cp tools/lift/runtime.h ../scratch/lift-v0/runtime.h
	cp tools/lift/fixtures/test_leaf.c ../scratch/lift-v0/test_leaf.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_leaf ../scratch/lift-v0/test_leaf.c
	../scratch/lift-v0/test_leaf
