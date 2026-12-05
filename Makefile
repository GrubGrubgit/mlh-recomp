CC=gcc
CFLAGS=-O2 -Wall
all: recomp
recomp: src/interp.c src/main.c src/vdp.c src/io.c src/sound.c src/cpu.h
	$(CC) $(CFLAGS) -o recomp src/interp.c src/main.c src/vdp.c src/io.c src/sound.c
