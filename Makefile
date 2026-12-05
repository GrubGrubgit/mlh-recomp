CC=gcc
CFLAGS=-O2 -Wall
# Product path: static lift (tools/lift -> gen). Interpreter lives in
# reference-interp-SUPERSEDED (superseded scaffold, not built, not oracle).
# Gate: lift fixture tests build and pass. Oracle is the BlastEm fork + ROM.
test:
	mkdir -p ../scratch/lift-v0
	python3 tools/lift/lift.py tools/lift/fixtures/leaf_snip.s ../scratch/lift-v0/leaf.c
	python3 tools/lift/lift.py tools/lift/fixtures/clear_snip.s ../scratch/lift-v0/clear.c
	python3 tools/lift/lift.py tools/lift/fixtures/branch_snip.s ../scratch/lift-v0/branch.c
	python3 tools/lift/lift.py tools/lift/fixtures/call_snip.s ../scratch/lift-v0/call.c
	python3 tools/lift/lift.py tools/lift/fixtures/prologue_snip.s ../scratch/lift-v0/prologue.c
	python3 tools/lift/lift.py tools/lift/fixtures/copy_snip.s ../scratch/lift-v0/copy.c
	python3 tools/lift/lift.py tools/lift/fixtures/tst_snip.s
	python3 tools/lift/lift.py tools/lift/fixtures/byte_snip.s ../scratch/lift-v0/byte.c
	python3 tools/lift/lift.py tools/lift/fixtures/movem_snip.s ../scratch/lift-v0/movem.c
	python3 tools/lift/lift.py tools/lift/fixtures/arith_snip.s ../scratch/lift-v0/arith.c ../scratch/lift-v0/tst.c
	cp tools/lift/runtime.h ../scratch/lift-v0/runtime.h
	cp tools/lift/fixtures/test_leaf.c ../scratch/lift-v0/test_leaf.c
	cp tools/lift/fixtures/test_clear.c ../scratch/lift-v0/test_clear.c
	cp tools/lift/fixtures/test_branch.c ../scratch/lift-v0/test_branch.c
	cp tools/lift/fixtures/test_call.c ../scratch/lift-v0/test_call.c
	cp tools/lift/fixtures/test_prologue.c ../scratch/lift-v0/test_prologue.c
	cp tools/lift/fixtures/test_copy.c ../scratch/lift-v0/test_copy.c
	cp tools/lift/fixtures/test_tst.c ../scratch
	cp tools/lift/fixtures/test_byte.c ../scratch/lift-v0/test_byte.c
	cp tools/lift/fixtures/test_movem.c ../scratch/lift-v0/test_movem.c
	cp tools/lift/fixtures/test_arith.c ../scratch/lift-v0/test_arith.c/lift-v0/test_tst.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_leaf ../scratch/lift-v0/test_leaf.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_clear ../scratch/lift-v0/test_clear.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_branch ../scratch/lift-v0/test_branch.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_call ../scratch/lift-v0/test_call.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_prologue ../scratch/lift-v0/test_prologue.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_copy ../scratch/lift-v0/test_copy.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_tst ../scratch
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_byte ../scratch/lift-v0/test_byte.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_movem ../scratch/lift-v0/test_movem.c
	$(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_arith ../scratch/lift-v0/test_arith.c/lift-v0/test_tst.c
	../scratch/lift-v0/test_leaf
	../scratch/lift-v0/test_clear
	../scratch/lift-v0/test_branch
	../scratch/lift-v0/test_call
	../scratch/lift-v0/test_prologue
	../scratch/lift-v0/test_copy
	../scratch/lift-v0/test_tst
	../scratch/lift-v0/test_byte
	../scratch/lift-v0/test_movem
	../scratch/lift-v0/test_arith
