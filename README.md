# pawnprint

A complete chess engine in one QR code.

![The engine](pawnprint.png)

That picture is the whole program: a Linux x86-64 executable of 2953 bytes, which is exactly as much as the largest QR code can hold.
It plays full legal chess, speaks UCI and needs no other files, not even a C library.

It is written to be simple and easy to follow rather than strong, so that you can use it as a starting point for an engine of your own.
There is no compression or other trickery: `engine.c` is about 300 lines of C, and the compiler makes the rest.

## Running it

To get the engine out of the picture, with Python and the packages `zxing-cpp` and `pillow`:

    python3 -c "import zxingcpp; from PIL import Image; open('engine', 'wb').write(zxingcpp.read_barcodes(Image.open('pawnprint.png').convert('L'))[0].bytes)"
    chmod +x engine

The same file is here as `pawnprint`. Either can be added to any chess program that supports UCI engines, or tried by hand:

    printf 'uci\nposition startpos moves e2e4 e7e5\ngo wtime 60000 btime 60000\nquit\n' | ./pawnprint

It needs a processor with BMI2 (Intel from 2013, AMD from about 2015) and about 75 MB of memory.

## Building it

    make         the engine, and pawnprint-debug
    make test    checks the moves against python-chess, then plays some games
    make qr      makes the picture, reads it back and compares

The size depends on the compiler. It is 2953 bytes with gcc 13.3, and another version may need a few bytes saved somewhere.
`make` fails if the engine is too big. For the tests and the picture: `pip install chess segno zxing-cpp pillow`.

`pawnprint-debug` also understands `perft N` and `go depth N`, and shows its thinking.

## How it works

- `start.S` is the ELF header, written by hand, as the usual one and its padding would take far too much room. `link.ld` puts everything in one segment after it.
- `engine.c` is the engine:
  - The board is 0x88, with 128 squares of which half are off the board.
  - The search is alpha-beta with a hash table, null move, late move reductions, history, check extensions and a quiescence search.
  - The evaluation is material, being near the centre, and moving forward.
  - The hash key and evaluation are worked out from the whole board each time, which is slow but short.
  - When time runs out it prints the best move, drops the whole stack and goes back to the command loop, so the search needs no code for stopping.
- `testing/test.py` checks the moves, `testing/match.py` plays two engines against each other, and `testing/qr.py` makes the picture.

## What it leaves out

- `position fen`: games start from the normal position.
- The increment: it only looks at the time left, and uses about a 27th of it for each move (at 3.6 GHz, or more on a slower processor).
- Options, pondering, `go infinite`, `go movetime` and `stop`. It relies on the chess program to send sensible commands.

## Ideas for making it stronger

The code is already at the limit, so anything new needs room first. What helped most here was a simpler design, not cleverer code.
An earlier version of 4707 bytes also had killer moves, reverse futility pruning, a separate endgame evaluation, and a hash key and evaluation that were kept up to date.
It was some 230 Elo stronger (in 120 fast games), so those are good candidates, though we didn't measure which of them matters most.
Beyond that, the executable could unpack itself: compressed code leaves room for much more engine, if the unpacker is small.

## Other engines in a QR code

- [T1N1](https://github.com/cosmiolotl/t1n1), by cosmiolotl: a strong engine of 2952 bytes, and the inspiration for this one.
- [checkmatrix](https://github.com/DanielWhite94/checkmatrix): pawnprint's strong sibling. Only the executable is published.
- [iota](https://github.com/DanielWhite94/iota): the smallest of the family, and terrible at chess. It knows all the rules, and then plays the first legal move that it finds.

If you make one too, we'd love to hear about it.

## Licence

MIT, see `LICENSE`. Use it for whatever you like.
