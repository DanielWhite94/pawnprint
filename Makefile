# pawnprint: a chess engine that fits in one QR code (at most 2953 bytes).
# make: the engine, and pawnprint-debug with "perft N", "go depth N" and info lines. make test and make qr need the Python packages in the README.
# The last few options before -fwrapv were found by trial. They only save bytes, so try others when you change the code.
FLAGS = -std=gnu11 -Wall -Wextra -Wno-multichar -Oz -fno-code-hoisting -fno-tree-loop-optimize -fno-forward-propagate -fno-tree-coalesce-vars -fwrapv -ffreestanding -nostdlib -static -fno-pic -no-pie -fno-stack-protector \
	-fcf-protection=none -fno-asynchronous-unwind-tables -fno-ident -fno-builtin -mno-sse -fno-jump-tables \
	-fno-tree-loop-distribute-patterns -falign-functions=1 -falign-jumps=1 -falign-loops=1 -falign-labels=1 -fwhole-program \
	-Wl,-T,link.ld -Wl,--build-id=none -Wl,-z,noexecstack -Wl,--no-warn-rwx-segments

all: pawnprint pawnprint-debug size

pawnprint: engine.c start.S link.ld Makefile
	gcc $(FLAGS) engine.c start.S -o $@.elf
	objcopy -O binary $@.elf $@
	chmod +x $@

pawnprint-debug: engine.c start.S link.ld Makefile
	gcc $(FLAGS) -DDEBUG engine.c start.S -o $@.elf
	objcopy -O binary $@.elf $@
	chmod +x $@

size: pawnprint
	@n=$$(stat -c %s pawnprint); echo "$$n bytes of 2953"; test $$n -le 2953 || { echo "Too big for a QR code"; exit 1; }

test: all
	python3 testing/test.py

qr: all
	python3 testing/qr.py

clean:
	rm -f pawnprint pawnprint.elf pawnprint-debug pawnprint-debug.elf

.PHONY: all size test qr clean
