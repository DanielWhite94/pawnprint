#!/usr/bin/env python3
"""Match between two engines. Usage: match.py <engine A> <engine B> <games> [ms per side] [increment ms] [seed]
Each pair of games starts with the same 6 random plies, with colours swapped. With an increment of -1 the clock never
runs down, so that each move gets the same time and none are lost on time. One game at a time, at low priority."""
import math, os, random, subprocess, sys, time
import chess
os.nice(19)
a, b, games = sys.argv[1], sys.argv[2], int(sys.argv[3]); base, inc, seed = (list(map(int, sys.argv[4:])) + [2000, 20, 1][len(sys.argv) - 4:])
class Engine:
    def __init__(s, path): s.p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
    def go(s, bd, c):
        s.p.stdin.write("position startpos moves %s\ngo wtime %d btime %d winc %d binc %d\n" % (" ".join(m.uci() for m in bd.move_stack), c[0], c[1], max(inc, 0), max(inc, 0)))
        while True:
            l = s.p.stdout.readline()
            if not l: raise SystemExit("Engine died: " + bd.fen())
            if l.startswith("bestmove"): return chess.Move.from_uci(l.split()[1])
def report():
    p = (w + d / 2) / n; sd = math.sqrt(max(1e-9, (w * (1 - p) ** 2 + d * (.5 - p) ** 2 + l * p * p) / n / n)); f = lambda x: -400 * math.log10(1 / min(max(x, .001), .999) - 1)
    print("A: +%d =%d -%d, %.1f%%, Elo %+.0f (95%%: %+.0f to %+.0f), lost on time: %d" % (w, d, l, 100 * p, f(p), f(p - 1.96 * sd), f(p + 1.96 * sd), flags), flush=True)

e = [Engine(os.path.abspath(a)), Engine(os.path.abspath(b))]; rng = random.Random(seed); w = d = l = flags = 0; n = 0
for g in range(games):
    if g % 2 == 0:
        while True:
            start = chess.Board()
            for _ in range(6): start.push(rng.choice(list(start.legal_moves)))
            if not start.is_game_over(): break
    bd = start.copy(); c = [base, base]; res = None
    while not bd.is_game_over(claim_draw=True):
        i = 0 if bd.turn else 1; t = time.time(); m = e[i ^ g % 2].go(bd, c); c[i] -= int((time.time() - t) * 1000)
        if m not in bd.legal_moves: raise SystemExit("Illegal %s: %s" % (m, bd.fen()))
        if c[i] < 0 <= inc: res = i; flags += 1; break
        c[i] += inc; bd.push(m)
        if inc < 0: c = [base, base]
    r = bd.result(claim_draw=True); s = 0.5 if res is None and "/" in r else float((res == 1) if res is not None else r == "1-0")
    if g % 2: s = 1 - s
    w += s == 1; d += s == .5; l += s == 0; n += 1
    if n % 10 == 0 or n == games: report() # So that a match that is stopped still tells something.
