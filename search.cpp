// Replay the search for Turn32. Candidates are byte arrays, never executed.
// g++ -O3 -std=c++17 -Wall -Wextra search.cpp -o search
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>

using Word = std::uint64_t;
using Image = std::array<unsigned char, 32>;
using Folds = std::array<Word, 4>;

// The immediate is both a part of the image and the decoder's XOR mask.
Folds measure(Image code, Word mask, int bit_order) {
    for (int i = 0; i < 8; ++i)
        code[2 + i] = static_cast<unsigned char>(mask >> (8 * i));

    Folds folds{mask, mask, mask, mask};
    for (int i = 0; i < 256; ++i) {
        if (((code[i / 8] >> (i % 8)) & 1) == 0) continue;
        int row = i / 16;
        int col = (i % 16) ^ bit_order;  // 7 for MSB first, 0 for LSB first
        for (auto &fold : folds) {
            int bit = row * 16 + (col ^ bit_order);
            fold ^= Word{1} << (bit % 64);
            int old_row = row;
            row = col;
            col = 15 - old_row;
        }
    }
    return folds;
}

Folds difference(Folds a, const Folds &b) {
    for (int i = 0; i < 4; ++i) a[i] ^= b[i];
    return a;
}

// Each 16-wide interval has two central counts. Either survives 7 flips.
int loss(const Folds &folds) {
    int total = 0;
    for (int i = 0; i < 4; ++i) {
        int offset = __builtin_popcountll(folds[i]) - 16 * i;
        int distance = offset - std::clamp(offset, 7, 8);
        total += distance * distance;
    }
    return total;
}

int main() {
    // Leave space for the 8-byte mask and four 3-byte XORs.
    Image code{0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0,
               0x48, 0, 0, 0x48, 0, 0, 0x48, 0, 0, 0x48, 0, 0,
               0xf3, 0x48, 0x0f, 0xb8, 0xc0, 0x48, 0xc1, 0xe8, 4, 0xc3};
    std::array<int, 4> regs{1, 2, 6, 7};  // rcx, rdx, rsi, rdi
    std::mt19937_64 rng(301);
    constexpr int steps = 12000;
    for (int trial = 0; trial < 5000; ++trial) {
        // Try both bit orders, 24 permutations and 16 opcode combinations.
        int bit_order = (trial % 2) * 7;
        if (trial && bit_order == 0)
            std::next_permutation(regs.begin(), regs.end());
        for (int i = 0; i < 4; ++i) {
            bool reverse = ((trial / 48) >> i) & 1;
            code[11 + 3 * i] = reverse ? 0x33 : 0x31;
            code[12 + 3 * i] = 0xc0 | (reverse ? regs[i] : regs[i] << 3);
        }

        // Rotation and XOR are linear over bits. Cache the effect of
        // changing each mask bit once per choice of instruction bytes.
        Folds base = measure(code, 0, bit_order);
        std::array<Folds, 64> delta;
        for (int b = 0; b < 64; ++b)
            delta[b] = difference(measure(code, Word{1} << b, bit_order), base);

        Word mask = rng();
        Folds current = measure(code, mask, bit_order);
        int cost = loss(current);
        for (int step = 0; step < steps && cost; ++step) {
            int bit = rng() & 63;
            Folds next = difference(current, delta[bit]);
            int candidate = loss(next);
            int increase = candidate - cost;
            double temperature = 0.18 * (64 - step * 64 / steps);
            if (increase > 0 && (increase >= 650 ||
                rng() * 0x1p-64 >= std::exp(-increase / temperature))) continue;
            mask ^= Word{1} << bit;
            current = next;
            cost = candidate;
        }
        if (cost == 0 && loss(measure(code, mask, bit_order)) == 0) {
            for (int i = 0; i < 8; ++i)
                code[2 + i] = static_cast<unsigned char>(mask >> (8 * i));
            std::printf("Trial %d, %s first\n", trial, bit_order ? "MSB" : "LSB");
            for (unsigned byte : code) std::printf("%02x", byte);
            std::printf("\nCounts");
            for (Word word : current) std::printf(" %d", __builtin_popcountll(word));
            std::puts("");
            if (std::fflush(stdout) || std::ferror(stdout)) {
                std::perror("Cannot write the result");
                return 1;
            }
            return 0;
        }
    }
    std::fputs("Search budget exhausted.\n", stderr);
    return 1;
}
