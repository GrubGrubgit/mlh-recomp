import sys
base = "/data/data/com.termux/files/home/storage/AiAgent/mutant-league/mlh-recomp"
blk = open(base + "/scratch-stage/v9i_block.txt").read()
p = base + "/tools/lift/lift.py"
s = open(p).read()
anchor = "        raise AssertionError('unhandled op: '+op)"
assert anchor in s, "anchor missing"
assert "move.w a5" not in s, "already inserted?"
s = s.replace(anchor, blk + anchor, 1)
open(p, "w").write(s)
print("insert ok", len(blk), len(s))
