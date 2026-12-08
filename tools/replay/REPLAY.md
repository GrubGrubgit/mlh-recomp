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
