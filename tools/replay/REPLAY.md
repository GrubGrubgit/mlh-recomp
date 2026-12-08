# Replay v1 (L2 draft, lives in mlh-recomp; factored to engine at L5)
Replay = deterministic input log: version + game + start + frame inputs.
- Headers: 'v 1', 'game mlh', 'start power-on' (v1: power-on only).
- Change lines: 'f <frame> p1 <spec> p2 <spec>', spec '-' or comma buttons
  from up,down,left,right,a,b,c,start (3-button subset; x/y/z/mode rejected
  in v1 - 6-button TH-counter dance not modeled yet).
- Frames = video frames since reset, non-decreasing, matching the oracle
  frame-script clock (script_frame_now: action at frame N applies before
  frame N is emulated; frame-0 actions in BLASTEM_CTRL_INIT are on time).
- Hold-last semantics: state at frame F holds until the next change line.
  Redundant lines (same state twice) are dropped by the parser.
- Converters: replay.py to-framescript (oracle edge down/up lines),
  replay.py to-c (per-frame TH0/TH1 arrays for the lift boot driver).
- Roundtrip: replay.py roundtrip (parse -> emit -> parse stable).
- Saves = replays by determinism (BM precedent): saveSlot is v+frame+pads,
  load = fresh boot + fast-forward of the prefix. No savestate blobs in v1.
- boot_play.c (2026-12-08): headless determinism driver. Builds against
  ../../gen/mega.c + engine: cc -O2 -Wall -I../../../engine -o boot_play.elf boot_play.c
  Run: boot_play.elf <rom.bin> <replay> <outfile> <frames> [hashlog].
  PROOF 2026-12-08: start-60 twice byte-identical (120 hash lines), idle-60 diverges.
- AUTO-TRAP-LOG (2026-12-08, NES-port parity): any ml_trap/abort/SIGILL during
  a run lands in the trap branch of main instead of dying silent. Artifacts in
  cwd: ml-trap-f<frame>.log (TRAP-REPORT v1: signal, frame, trap name/val,
  registers, RAM hash, hash tail, rerun line), ml-trap-f<frame>.replay
  (trimmed slice leading exactly to the trap frame), ml-trap-f<frame>.ram
  (64K RAM snap). The per-frame hashlog (argv[5]) is the full trace.
  PROOF 2026-12-08: gameplay-2500 slice replays to the identical trap
  (frame 1642, D1=0 D4=0xFFF8 A0=0xFFFFE526, ram_hash identical, hashlogs
  byte-identical) with exit 3.
- NAMED-TRAP infra (2026-12-08): engine/runtime.h ml_trap(val, name) records
  the faulting function + value before trapping (trap_flag/code/namep
  exports for the frontend auto-report); lift.py emits ml_trap with the
  jump-table index / SR instead of bare lift_trap. Takes effect on next
  regen; current mega.c still traps via the lift_trap() compat wrapper.
