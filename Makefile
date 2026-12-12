CC=gcc
CFLAGS=-O2 -Wall
# Product path: static lift (tools/lift -> gen). Dead interpreter scaffold deleted 2026-12-07 per 8.3.
# Gate: lift fixture tests build and pass. Oracle is the BlastEm fork + ROM.
FIXTURES = leaf clear branch call prologue copy tst byte movem arith loop store cmp neg sys cmpb ea addr shift logic balu mvt alu2 alu3 misc3 mv2 bit idx idx2 t9q v9r v9s v9t v9u v9v v9w v9x v9y v10 v11 v12 v13 v14 v15 v16 v17 v18 v19 v20 v23 v25 v26 v27 v29 v30 v31
test:
	mkdir -p ../scratch/lift-v0
	cp ../engine/runtime.h ../scratch/lift-v0/runtime.h
	cp ../engine/z80core.h ../scratch/lift-v0/z80core.h
	cp ../engine/synth.h ../scratch/lift-v0/synth.h
	cp ../engine/synth_tables.h ../scratch/lift-v0/synth_tables.h
	for f in $(FIXTURES); do \
	  extra=""; if [ -f tools/lift/fixtures/$${f}_names.csv ]; then extra="tools/lift/fixtures/$${f}_names.csv"; fi; if [ -f tools/lift/fixtures/$${f}_dispatch.csv ]; then extra="$$extra tools/lift/fixtures/$${f}_dispatch.csv"; fi; \
  python3 tools/lift/lift.py tools/lift/fixtures/$${f}_snip.s ../scratch/lift-v0/$${f}.c $$extra && \
	  cp tools/lift/fixtures/test_$${f}.c ../scratch/lift-v0/test_$${f}.c && \
	  $(CC) $(CFLAGS) -I../scratch/lift-v0 -o ../scratch/lift-v0/test_$${f} ../scratch/lift-v0/test_$${f}.c && \
	  ../scratch/lift-v0/test_$${f} || exit 1; \
	done
