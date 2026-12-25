# Turn32

**This 16×16 image is the machine code that reads its own orientation.**

<p align="center">
  <img src="marker.svg" width="240" height="240" alt="Upright Turn32 marker. Each row holds two bytes of the x86-64 function.">
</p>

Read the cells from left to right, two bytes per row, and you get **eight x86-64 instructions**. Give that function a rotated copy of the image and it returns the number of clockwise quarter turns. It gets the answer right even if **any seven cells** are wrong.

The function and the marker share one address in [turn32.c](turn32.c). The renderer reads those 32 bytes directly from the executable. Only the local function runs. A scan is always input data.

## Run it

Use GCC on Linux x86-64 with a CPU that supports `POPCNT`.

```sh
gcc -O3 -std=c11 -Wall -Wextra turn32.c -o turn32
./turn32
./turn32 --full
```

The default run tests all **11,185,668** combinations of rotation and zero to three wrong cells. It also checks inverted colors and reproduces an eight-cell failure. The full run adds **2,817,976,772** cases by testing every distinct error pattern of weight at most seven after XOR, for each rotation.

```sh
./turn32 --pbm > marker.pbm       # 16×16 image as plain (ASCII) PBM
./turn32 --svg | cmp - marker.svg # Compare the function's image with this README
objdump -d -Mintel --disassemble=turn32 turn32
```

## How it works

Pack each row with black as 1 and the most significant bit on the left of each byte. Read the 32 bytes as four little-endian 64-bit words. The function combines the words with XOR, counts the set bits and divides by 16, rounding down.

```asm
movabs  rax, 0x14825d463c440d15
xor     rax, rsi
xor     rax, rdx
xor     rax, rdi
xor     rax, rcx
popcnt  rax, rax
shr     rax, 4
ret
```

| Clockwise rotation | Set bits | With up to 7 wrong cells | Return value |
| --- | ---: | ---: | ---: |
| 0°   | 7  | 0–14  | 0 |
| 90°  | 23 | 16–30 | 1 |
| 180° | 39 | 32–46 | 2 |
| 270° | 55 | 48–62 | 3 |

Each flipped cell toggles one bit of the XOR result. Flips at the same position in different words can cancel. Seven flips therefore change the count by at most seven, keeping it in the same group of 16. Every possible change to the XOR result can be reproduced by flipping bits in the first word alone. That's what makes the full check practical.

**Try the boundary.** Rotate the marker 90° clockwise. Starting at the top left of that rotated grid, count rows and columns from 1. Flip columns 1, 2, 7, 9, 11, 12 and 15 of row 1. The count drops from 23 to 16 and the function still returns 1. Flip row 2, column 8. The count drops to 15 and the answer changes to 0.

**Invert the entire image** and the answer stays the same. Each of the four words is XORed with the same all-ones mask, so the four masks cancel.

## Finding the bytes

Changing the constant also changes 64 cells of the picture. Even two encodings of the same XOR instruction can give different pictures. The [search](search.cpp) varies the register order, XOR encodings and bit order, then uses simulated annealing to find a constant that puts all four counts near the centers of their intervals.

To replay the search with its original seed, run the optional C++17 program. It evaluates candidate images as data.

```sh
g++ -O3 -std=c++17 -Wall -Wextra search.cpp -o search
./search
```

The reference run found the following bytes on trial 2047, with the most significant bit first.

```text
48b8150d443c465d82144831f04833c24831f84833c1f3480fb8c048c1e804c3
```

## Scope

Turn32 assumes a known marker already sampled on an aligned grid. A camera pipeline would still need to locate the square, correct perspective and classify the cells. Unrelated images can produce plausible answers, and a count of 64 returns 4. The result alone cannot establish that the marker is present.

This experiment was developed with AI assistance for the design, search, implementation and verification.

## License

MIT. See [LICENSE](LICENSE).
