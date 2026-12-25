/*
 * Turn32  |  A 16 x 16 marker made from its own orientation decoder
 *
 * Linux x86-64, System V ABI, GCC, CPU with POPCNT
 *     gcc -O3 -std=c11 -Wall -Wextra turn32.c -o turn32
 *     ./turn32            # Test the four turns and every 1, 2 or 3 cell error
 *     ./turn32 --full     # Also test all distinct folded errors up to weight 7
 *     ./turn32 --pbm > marker.pbm   # Write the exact 16 x 16 image as plain PBM
 *     ./turn32 --svg > marker.svg   # Draw it with a white margin for display
 *
 * Each row contains two bytes of code, MSB at the left of each byte, 1 = black.
 * Capture an already aligned square, pack the same way, and read each 8 bytes
 * as a little-endian uint64_t. Only the local function runs. The scan is data.
 * The function returns the number of clockwise quarter turns from upright.
 * It cannot locate a marker, authenticate it or reliably reject other images.
 *
 * The mask and the particular instruction encodings were selected together
 * by searching for four popcounts centered in successive 16-wide intervals.
 * Even changing to an equivalent encoding can break the marker.
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(__x86_64__) || !defined(__linux__)
#error This example targets Linux x86-64.
#endif

/* One copy in the executable text section, with both a function symbol
   and a read-only byte label. No dynamic execution or writable code. */
extern uint64_t turn32(uint64_t, uint64_t, uint64_t, uint64_t);
extern const unsigned char marker[32];
__asm__(
    ".pushsection .text\n"
    ".globl turn32, marker\n"
    ".type turn32, @function\n"
    "turn32:\n"
    "marker:\n"
    "movabs $0x14825d463c440d15, %rax\n"
    "xor %rsi, %rax\n"
    ".byte 0x48, 0x33, 0xc2\n"  /* xor %rdx, %rax, alternate encoding */
    "xor %rdi, %rax\n"
    ".byte 0x48, 0x33, 0xc1\n"  /* xor %rcx, %rax, alternate encoding */
    "popcnt %rax, %rax\n"
    "shr $4, %rax\n"
    "ret\n"
    ".size turn32, .-turn32\n"
    ".if (.-turn32) != 32\n.error \"Expected 32 marker bytes\"\n.endif\n"
    ".popsection\n"
);

static unsigned cell(const unsigned char *p, int i) {
    return (p[i / 8] >> (7 - i % 8)) & 1;
}

/* Draw one path per row directly from the function's bytes. */
static void print_svg(void) {
    puts("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"-2 -2 20 20\""
         " width=\"400\" height=\"400\" shape-rendering=\"crispEdges\">");
    puts("  <title>Turn32, upright</title>");
    puts("  <rect x=\"-2\" y=\"-2\" width=\"20\" height=\"20\" fill=\"white\"/>");
    for (int r = 0; r < 16; ++r) {
        printf("  <path d=\"");
        for (int c = 0; c < 16; ++c)
            if (cell(marker, r * 16 + c)) printf("M%d %dh1v1h-1z", c, r);
        puts("\"/>");
    }
    puts("</svg>");
}

/* Output is buffered, so a full disk only shows up when it is flushed. */
static int finish(void) {
    if (fflush(stdout) || ferror(stdout)) {
        perror("Cannot write the output");
        return EXIT_FAILURE;
    }
    return 0;
}

static void rotate(unsigned char *p) {
    unsigned char out[32] = {0};
    for (int i = 0; i < 256; ++i) {
        int j = (i % 16) * 16 + 15 - i / 16;
        out[j / 8] |= cell(p, i) << (7 - j % 8);
    }
    memcpy(p, out, sizeof out);
}

static void check(const uint64_t *w, int turn) {
    if (turn32(w[0], w[1], w[2], w[3]) != (unsigned)turn) {
        fprintf(stderr, "Unexpected decode at %d degrees\n", 90 * turn);
        exit(EXIT_FAILURE);
    }
}

/* Enumerate subsets once, restoring the input as each branch unwinds. */
static uint64_t test_cells(uint64_t *w, int turn, int start, int depth) {
    check(w, turn);
    uint64_t n = 1;
    if (depth == 0) return n;
    for (int i = start; i < 256; ++i) {
        w[i / 64] ^= UINT64_C(1) << (i % 64);
        n += test_cells(w, turn, i + 1, depth - 1);
        w[i / 64] ^= UINT64_C(1) << (i % 64);
    }
    return n;
}

/* Four words are XORed together, so any k corrupted cells toggle at most k
   of the 64 folded bits. Every such result can be represented by flips in
   word zero. Enumerate all these subsets, including the empty set. */
static uint64_t test_folded(uint64_t a, uint64_t b, uint64_t c, uint64_t d,
                            uint64_t turn, int start, int depth) {
    if (turn32(a, b, c, d) != turn) {
        fprintf(stderr, "Failed folded check at turn %" PRIu64 "\n", turn);
        exit(EXIT_FAILURE);
    }
    uint64_t n = 1;
    if (depth == 0) return n;
    for (int i = start; i < 64; ++i)
        n += test_folded(a ^ (UINT64_C(1) << i), b, c, d, turn, i + 1, depth - 1);
    return n;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--svg")) {
        print_svg();
        return finish();
    }
    if (argc == 2 && !strcmp(argv[1], "--pbm")) {
        puts("P1\n16 16");
        for (int i = 0; i < 256; ++i)
            printf("%u%c", cell(marker, i), i % 16 == 15 ? '\n' : ' ');
        return finish();
    }
    int full = argc == 2 && !strcmp(argv[1], "--full");
    if (argc != 1 && !full) {
        fprintf(stderr, "Usage: %s [--full|--pbm|--svg]\n", argv[0]);
        return 1;
    }
    if (!__builtin_cpu_supports("popcnt")) {
        fprintf(stderr, "POPCNT is required.\n");
        return 1;
    }
    unsigned char image[32];
    memcpy(image, marker, 32);
    uint64_t cells = 0, folded = 0;
    for (int turn = 0; turn < 4; ++turn) {
        uint64_t w[4];
        memcpy(w, image, 32);
        uint64_t x = UINT64_C(0x14825d463c440d15) ^ w[0] ^ w[1] ^ w[2] ^ w[3];
        int score = __builtin_popcountll(x);
        if (score != 7 + 16 * turn) {
            fprintf(stderr, "Incorrect marker encoding.\n");
            return 1;
        }
        printf("%3d degrees    popcount %2d    returned %" PRIu64 "\n",
               90 * turn, score, turn32(w[0], w[1], w[2], w[3]));
        cells += test_cells(w, turn, 0, 3);
        if (full) folded += test_folded(w[0], w[1], w[2], w[3], turn, 0, 7);
        /* The four complements cancel, so reversing contrast works too. */
        uint64_t inverted[] = {~w[0], ~w[1], ~w[2], ~w[3]};
        check(inverted, turn);
        /* Show tightness. At 90 degrees, clear eight ones to move 23 to 15. */
        if (turn == 1) {
            uint64_t y = x;
            for (int i = 0; i < 8; ++i) y &= y - 1;
            w[0] ^= x ^ y;
            check(w, 0);
        }
        rotate(image);
    }
    if (memcmp(image, marker, 32)) return 1;
    printf("Passed %" PRIu64 " input cases with 0 to 3 errors.\n", cells);
    if (full) printf("Passed %" PRIu64 " folded cases with 0 to 7 errors.\n", folded);
    puts("Confirmed a failing 8-cell pattern at 90 degrees.");
    return finish();
}
