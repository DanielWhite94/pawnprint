#!/usr/bin/env python3
"""Tests for pawnprint. Usage: test.py [positions] [games] [seed]
Compares move counts (perft 2) with python-chess in random positions, then plays the engine against random moves,
checking that every reply is legal. One low-priority thread.
"""
import os, random, subprocess, sys
import chess
os.nice(19)
HERE = os.path.dirname(os.path.abspath(__file__))
POSITIONS, GAMES, SEED = (list(map(int, sys.argv[1:])) + [150, 6, 1][len(sys.argv) - 1:])[:3]
rng = random.Random(SEED)

class Engine:
    def __init__(self, name): self.p = subprocess.Popen([os.path.join(HERE, "..", name)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
    def ask(self, line, until=""):
        self.p.stdin.write(line + "\n")
        while True:
            l = self.p.stdout.readline()
            if not l: raise SystemExit("Engine died, code %s, after %s" % (self.p.wait(), line))
            if l.startswith(until): return l.strip()

def line(b): return "position startpos" + (" moves " + " ".join(m.uci() for m in b.move_stack) if b.move_stack else "")
def perft(b, d):
    if d == 1: return b.legal_moves.count()
    n = 0
    for m in b.legal_moves: b.push(m); n += perft(b, d - 1); b.pop()
    return n
def pick(b):
    m = list(b.legal_moves); special = [x for x in m if b.is_castling(x) or b.is_en_passant(x) or x.promotion or b.piece_type_at(x.from_square) == chess.PAWN]
    return rng.choice(special if special and rng.random() < .5 else m)

e = Engine("pawnprint-debug"); seen = dict(castling=0, ep=0, promotion=0, check=0); n = 0
while n < POSITIONS:
    b = chess.Board()
    for _ in range(rng.randrange(150)):
        if b.is_game_over(): break
        b.push(pick(b))
        if n % 3 == 0 and b.has_legal_en_passant(): break
    e.p.stdin.write(line(b) + "\n"); got, want = int(e.ask("perft 2")), perft(b, 2); n += 1
    m = list(b.legal_moves)
    seen["castling"] += any(map(b.is_castling, m)); seen["ep"] += any(map(b.is_en_passant, m)); seen["promotion"] += any(x.promotion for x in m); seen["check"] += b.is_check()
    if got != want: raise SystemExit("perft 2 gives %d, not %d: %s\n%s" % (got, want, b.fen(), line(b)))
print("ok   moves:", n, "positions, of which", seen)

e = Engine("pawnprint"); assert e.ask("uci", "uciok") and e.ask("isready", "readyok"); results = {}
for g in range(GAMES):
    b = chess.Board()
    while not b.is_game_over(claim_draw=True):
        if b.turn == (g % 2 == 0):
            e.p.stdin.write(line(b) + "\n"); m = chess.Move.from_uci(e.ask("go wtime 1000 btime 1000 winc 0 binc 0", "bestmove").split()[1])
            if m not in b.legal_moves: raise SystemExit("Illegal move %s: %s\n%s" % (m, b.fen(), line(b)))
        else: m = rng.choice(list(b.legal_moves))
        b.push(m)
    r = b.result(claim_draw=True); r = "draw" if "/" in r else "win" if (r == "1-0") == (g % 2 == 0) else "loss"; results[r] = results.get(r, 0) + 1
print("ok   games against random moves:", results)

n = 0
for g in range(3 if GAMES else 0): # With nearly no time, it must still give a legal move each time, and never an old one.
    b = chess.Board()
    while not b.is_game_over(claim_draw=True):
        e.p.stdin.write("isready\n" + line(b) + "\n"); m = chess.Move.from_uci(e.ask("go wtime %d btime %d" % (g, g), "bestmove").split()[1]); n += 1
        if m not in b.legal_moves: raise SystemExit("Illegal move %s with no time: %s\n%s" % (m, b.fen(), line(b)))
        b.push(m)
print("ok   moves with nearly no time:", n)
e.p.stdin.write("quit\n"); e.p.wait(5); print("ok   quit")
