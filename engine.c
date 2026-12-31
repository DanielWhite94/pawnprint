// A small UCI chess engine for Linux x86-64 that fits in one QR code (2953 bytes) without compression.
// No C library. Build with -DDEBUG for "perft N", "go depth N" and info lines.
typedef unsigned char u8; typedef unsigned long long u64; typedef long long i64;
#define RV static __attribute__((noinline))

enum { P = 1, N, B, R, Q, K, BLACK = 8, UNMOVED = 16 }; // UNMOVED is only kept on kings and rooks, for castling.
enum { MATE = 30000, HASH = 1 << 22, NONE = 127 };

typedef struct { // The board is last so that the rest is within reach of short addresses.
	u64 key;
	int ply;        // Since the start of the game.
	int fifty;
	u8 king[16];    // Indexed by side, so only 0 and 8 are used.
	int side;       // 0 or BLACK. The key is made from this and all below.
	int ep;         // Square behind a pawn that has just moved two, or NONE.
	u8 b[128];      // 0x88 board: a1 = 0, h8 = 0x77.
} Pos;
typedef struct { u64 key; int move; short score; signed char depth; u8 bound; } Entry; // bound: 1 at least, 2 at most

static Entry tt[HASH];
static u64 keys[10000];
static int history[32][128];
static int best_move;
#ifdef DEBUG
static int nodes;
#endif
static u64 stop_at; // In CPU clock cycles.
static u8 stack[1 << 23];
static Pos root;
static char word[4096]; // The GUI is trusted not to send words longer than this.

// Queen and king, of which the second half is for bishops. Then knight, rook and pawn. Each ends with 0.
__attribute__((aligned(1))) static const signed char dirs[] = { 1, -1, 16, -16, 15, -15, 17, -17, 0, 14, -14, 18, -18, 31, -31, 33, -33, 0, 1, -1, 16, -16, 0, 16, 15, 17, 0 };
__attribute__((aligned(1))) static const u8 first[] = { 8, 23, 9, 4, 18, 0, 0 };
// Per piece: value / 8, then the bonus for being central (times 0 to 24) and for each rank forward.
__attribute__((aligned(1))) static const signed char evals[][3] = { {0}, {11, 0, 6}, {38, 2, 3}, {41, 1, 1}, {62, 0, 1}, {121, 0, 1}, {0, -2, -7} };

// Pack together the bits that a mask selects, and the reverse. Between them they turn a move into text and back.
static int pext(int x, int mask) { __asm__("pext %2, %1, %0" : "=r"(x) : "r"(x), "r"(mask)); return x; }
static int pdep(int x, int mask) { __asm__("pdep %2, %1, %0" : "=r"(x) : "r"(x), "r"(mask)); return x; }
static i64 sys(i64 n, i64 a, const void *b, i64 c) {
	__asm__ volatile("syscall" : "+a"(n) : "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
	return n;
}
static u64 now(void) { u64 a; __asm__ volatile("rdtsc; shl $32, %%rdx; add %%rdx, %%rax" : "=a"(a) :: "rdx"); return a; }
RV void print(const char *s) { int n = 0; while (s[n]) n++; sys(1, 1, s, n); }

RV int attacked(const Pos *p, int sq, int by) {
	for (int i = 0; i < 17; i++) { // That includes one 0, which only finds the piece on the square itself.
		int d = dirs[i], s = sq, c;
		do {
			s += d;
			if (s & 0x88) break;
			c = p->b[s];
			int t = c & 7;
			if (c && (c & BLACK) == by && (i > 7 ? t == N : t == Q || t == (i < 4 ? R : B) ||
					(s == sq + d && (t == K || (t == P && i > 3 && (d > 0) == by >> 3)))))
				return 1;
		} while (!c && i < 8);
	}
	return 0;
}
RV void flip(Pos *p, int ep) { // Pass the move to the other side, and work out the new key.
	p->ep = ep;
	p->side ^= BLACK;
	u64 k = 0;
	for (int i = 0; i < 17; i++) k = ((k << 29 | k >> 35) ^ ((u64 *)&p->side)[i]) * 0x9e3779b97f4a7c15;
	keys[++p->ply] = p->key = k;
}

static int evaluate(const Pos *p) {
	int v = 0;
	for (int s = 0; s < 128; s++) {
		int c = p->b[s], f = s & 7, r = s >> 4;
		const signed char *e = evals[c & 7];
		if (c & BLACK) r ^= 7;
		int x = e[0] * 8 + e[1] * (f * (f ^ 7) + r * (r ^ 7)) + e[2] * r;
		v += (c & BLACK) == p->side ? x : -x;
	}
	return v;
}

// from | to << 8 | promotion << 16, and anything above that is ignored. Returns whether the move is illegal.
RV int make(Pos *p, int m) {
	int f = m & 127, t = m >> 8 & 127, promo = m >> 16 & 7, c = p->b[f] & 15, d = t - f, ep = NONE, bad = 0, enemy = p->side ^ BLACK;
	p->fifty++;
	if (p->b[t] || (c & 7) == P) p->fifty = 0;
	p->b[t] = promo ? promo | p->side : c;
	p->b[f] = 0;
	if ((c & 7) == P) {
		if (t == p->ep) p->b[t ^ 16] = 0;
		if (!(d & 31)) ep = t ^ 16;
	}
	if ((c & 7) == K) {
		p->king[p->side] = t;
		if (d * d == 4) {
			p->b[d < 0 ? t - 2 : t + 1] = 0;
			p->b[f + (d >> 1)] = R | p->side;
			bad = attacked(p, f, enemy) | attacked(p, f + (d >> 1), enemy);
		}
	}
	flip(p, ep);
	return bad | attacked(p, p->king[enemy ^ BLACK], enemy);
}

// Pseudo-legal moves, with a score for ordering from bit 19 up. With caps, only captures and promotions.
RV int *gen(const Pos *p, int *l, int caps, int hash) { // Returns the end of the list.
	for (int f = 0; f < 128; f++) {
		int c = p->b[f], piece = c & 7;
		if ((c & BLACK) != p->side) continue;
		for (int i = first[piece], d; (d = dirs[i]); i++) {
			int t = f, v, q;
			if (piece == P && p->side) d = -d;
			do {
				t += d;
				if (t & 0x88) break;
				v = p->b[t]; q = 0;
				if (v && (v & BLACK) == p->side) break;
				if (piece == K && v && t != f + d) break; // Castling can't capture.
				if (piece == P) {
					if (i == 23 ? v : !v && t != p->ep) break;
					if (((t + 16) & 127) < 32) q = Q;
				}
				if (v || q || !caps) do {
					int m = f | t << 8 | q << 16;
					*l++ = m | (m == hash ? 4000 : v || q ? 2000 + ((v & 7) + q) * 8 - piece : history[c][t]) << 19;
				} while (q && --q > P);
			} while (!v && (piece == P ? i == 23 && (t & 0x70) == (p->side ? 0x50 : 0x20) :
					// A king goes on to a second square to castle. Whether it is attacked on the way is left to make().
					piece == K ? i < 2 && t == f + d && c & UNMOVED && (d > 0 ? p->b[f + 3] : p->b[f - 3] ? 0 : p->b[f - 4]) & UNMOVED : piece > N));
		}
	}
	return l;
}

static void finish(void) __attribute__((noreturn));
void _start(void);

RV int search(const Pos *p, int depth, int alpha, int beta) {
	int list[256], best = p->ply - MATE, move = 0, count = 0, pv = beta - alpha > 1, check = attacked(p, p->king[p->side], p->side ^ BLACK), s;
	Pos c;
	if (depth > 1 && now() > stop_at) finish(); // The first pass, to depth 1, always ends, so that there is a move.
#ifdef DEBUG
	nodes++;
#endif
	if (p != &root) {
		if (p->fifty > 99) return 0;
		for (int i = 4; i <= p->fifty; i += 2) if (keys[p->ply - i] == p->key) return 0;
	}
	if (depth < 0) depth = 0;
	depth += check;

	Entry *e = tt + (p->key >> 42);
	if (e->key == p->key) {
		move = e->move;
		if (!pv && e->depth >= depth && e->bound & (e->score >= beta ? 1 : 2)) return e->score;
	}
	if (!check) {
		int ev = evaluate(p);
		if (depth <= 0) {
			best = ev;
			if (ev > alpha) alpha = ev;
			if (ev >= beta) return ev;
		} else if (depth > 2 && ev >= beta && !pv) { // Null move
			c = *p;
			c.fifty = 0;
			flip(&c, NONE);
			s = -search(&c, depth - 4, -beta, 1 - beta);
			if (s >= beta) return beta;
		}
	}

	int *end = gen(p, list, !depth, move), bound = 2;
	for (int *l = list; l < end; l++) {
		for (int *k = l; ++k < end;) if (*k > *l) { int x = *l; *l = *k; *k = x; }
		int m = *l, quiet = m >> 19 < 2000;
		c = *p;
		if (make(&c, m)) continue;
		// Later moves first get a search with an empty window, and less deep if they are quiet.
		int less = depth - 1;
		if (quiet && depth > 2 && count > 3) less -= 1 + (count >> 4);
		s = alpha + 1;
		if (count++) s = -search(&c, less, -alpha - 1, -alpha);
		if (s > alpha) s = -search(&c, depth - 1, -beta, -alpha);
		if (s > best) best = s;
		if (s > alpha) {
			alpha = s; move = m & 0x7ffff;
			if (p == &root) best_move = m;
			if (s >= beta) {
				bound = 1;
				int *h = &history[p->b[m & 127]][m >> 8 & 127];
				if (quiet) *h += (1900 - *h) * depth >> 6;
				break;
			}
		}
	}
	if (!count && depth > 0) return check ? best : 0;
	*e = (Entry){ p->key, move, best, depth, bound };
	return best;
}

#ifdef DEBUG
static void number(i64 n) {
	char t[24]; int i = 23, neg = n < 0; t[23] = 0; if (neg) n = -n;
	do t[--i] = '0' + n % 10; while (n /= 10);
	if (neg) t[--i] = '-';
	print(t + i);
}
static u64 perft(const Pos *p, int depth) {
	int list[256]; u64 r = 0;
	if (!depth) return 1;
	int *end = gen(p, list, 0, 0);
	for (int *l = list; l < end; l++) { Pos c = *p; if (!make(&c, *l)) r += perft(&c, depth - 1); }
	return r;
}
#endif

RV void die(void) { sys(231, 0, 0, 0); }
static char end; // The character that ended the last word.
RV int token(void) { // Reads a word and returns its first four characters, as one int.
	char *w = word;
	for (;;) {
		if (sys(0, 0, w, 1) < 1) die();
		if (*w > ' ') w++;
		else if (w > word || *w == '\n') break;
	}
	end = *w;
	*(int *)w = 0;
	return *(int *)word;
}
RV int num(void) { int n = 0; token(); for (char *s = word; *s >= '0'; s++) n = n * 10 + *s - '0'; return n; }

void __attribute__((used, noreturn)) _start(void) {
	// Not quite the end of the stack, as gcc may keep locals of this function above rsp.
	__asm__ volatile("mov %0, %%rsp" :: "i"(stack + sizeof stack - 4096));
	for (;;) {
		int w = token();
		if (w == 'icu') print("id name pawnprint\nuciok\n");
		if (w == 'ersi') print("readyok\n");
		if (w == 'tiuq') die();
		if (w == 'isop') {
			root = (Pos){ .ep = NONE, .king = { [0] = 4, [BLACK] = 0x74 } };
			for (int f = 0; f < 8; f++) {
				int c = "\x14\2\3\5\x16\3\2\x14"[f];
				root.b[f] = c; root.b[f + 0x70] = c | BLACK;
				root.b[f + 0x10] = P; root.b[f + 0x60] = P | BLACK;
			}
			while (end != '\n') {
				w = token();
				if ((w & 0xf000) == 0x3000) { // The second character is a digit, so it's a move.
					// The product has the promotion piece in its top 3 bits for each of n, b, r and q.
					make(&root, pdep(pext(w - 0x31613161, 0x07070707), 0x7777) | (word[4] * 3523960153u >> 29) << 16);
				}
			}
		}
#ifdef DEBUG
		if (w == 'frep') { number(perft(&root, num())); print("\n"); end = '\n'; }
#endif
		if (w == 'og') {
			int max = 99, time = 0;
			while (end != '\n') {
				w = token();
				if ((w & 0xffff) == (root.side ? 'tb' : 'tw')) time = num(); // wtime. The increment is left to add up.
#ifdef DEBUG
				if (w == 'tped') { max = num(); time = 1 << 30; end = '\n'; }
#endif
			}
			stop_at = now() + ((u64)time << 17); // A 27th of the time at 3.6 GHz, or more if slower.
			for (int d = 1; d <= max; d++) {
#ifdef DEBUG
				u64 t = now();
				int s = search(&root, d, -MATE, MATE);
				print("info depth "); number(d); print(" score cp "); number(s); print(" nodes "); number(nodes); print(" kcycles "); number((now() - t) / 1000); print("\n");
#else
				search(&root, d, -MATE, MATE);
#endif
			}
			finish();
		}
		while (end != '\n') token();
	}
}

// Prints the best move and goes back for the next command, throwing away all the stack that the search was using.
static void finish(void) {
	static __attribute__((aligned(1))) char reply[] = "bestmove xxxxx\n";
	int m = best_move;
	*(int *)(reply + 9) = 0x31613161 + pdep(pext(m, 0x7777), 0x07070707);
	reply[13] = "  nbrq"[m >> 16 & 7];
	print(reply);
	_start();
}
