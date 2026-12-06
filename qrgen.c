/*
  VitaShelly
  Small QR code generator (byte mode, ECC level L, versions 1-10).
  GPLv3, see LICENSE.
*/

#include "qrgen.h"

#include <string.h>
#include <stdlib.h>

#define MAXV 6 // versions 7+ (version info blocks) are not needed for short URLs
#define N QRGEN_MAX_SIZE

static const int ECC_PER_BLOCK[MAXV + 1] = { 0, 7, 10, 15, 20, 26, 18 };
static const int NUM_BLOCKS[MAXV + 1] = { 0, 1, 1, 1, 1, 1, 2 };

static uint8_t mod[N][N];
static uint8_t fn[N][N];
static int size;

static int rawModules(int v) {
  int r = (16 * v + 128) * v + 64;
  if (v >= 2) {
    int na = v / 7 + 2;
    r -= (25 * na - 10) * na - 55;
    if (v >= 7)
      r -= 36;
  }
  return r;
}

static int dataCodewords(int v) {
  return rawModules(v) / 8 - ECC_PER_BLOCK[v] * NUM_BLOCKS[v];
}

static void setFn(int x, int y, int dark) {
  if (x < 0 || y < 0 || x >= size || y >= size)
    return;
  mod[y][x] = dark ? 1 : 0;
  fn[y][x] = 1;
}

static int bitAt(uint32_t v, int i) {
  return (v >> i) & 1;
}

static void drawFormat(int mask) {
  int data = (1 << 3) | mask; // ECC level L = 01
  int rem = data, i;
  for (i = 0; i < 10; i++)
    rem = (rem << 1) ^ ((rem >> 9) * 0x537);
  int bits = ((data << 10) | rem) ^ 0x5412;

  for (i = 0; i <= 5; i++) setFn(8, i, bitAt(bits, i));
  setFn(8, 7, bitAt(bits, 6));
  setFn(8, 8, bitAt(bits, 7));
  setFn(7, 8, bitAt(bits, 8));
  for (i = 9; i < 15; i++) setFn(14 - i, 8, bitAt(bits, i));

  for (i = 0; i < 8; i++) setFn(size - 1 - i, 8, bitAt(bits, i));
  for (i = 8; i < 15; i++) setFn(8, size - 15 + i, bitAt(bits, i));
  setFn(8, size - 8, 1);
}

static void drawFunctionPatterns(int v) {
  int i, j;
  memset(mod, 0, sizeof(mod));
  memset(fn, 0, sizeof(fn));

  for (i = 0; i < size; i++) {
    setFn(6, i, i % 2 == 0);
    setFn(i, 6, i % 2 == 0);
  }

  int fc[3][2] = { { 3, 3 }, { size - 4, 3 }, { 3, size - 4 } };
  for (i = 0; i < 3; i++) {
    for (int dy = -4; dy <= 4; dy++) {
      for (int dx = -4; dx <= 4; dx++) {
        int d = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        setFn(fc[i][0] + dx, fc[i][1] + dy, d != 2 && d != 4);
      }
    }
  }

  if (v >= 2) {
    int na = v / 7 + 2;
    int step = (v * 4 + na * 2 + 1) / (na * 2 - 2) * 2;
    int pos[8];
    pos[0] = 6;
    for (i = na - 1, j = size - 7; i >= 1; i--, j -= step)
      pos[i] = j;
    for (i = 0; i < na; i++) {
      for (j = 0; j < na; j++) {
        if ((i == 0 && j == 0) || (i == 0 && j == na - 1) || (i == na - 1 && j == 0))
          continue;
        for (int dy = -2; dy <= 2; dy++)
          for (int dx = -2; dx <= 2; dx++) {
            int d = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
            setFn(pos[i] + dx, pos[j] + dy, d != 1);
          }
      }
    }
  }

  drawFormat(0);

  if (v >= 7) {
    int rem = v;
    for (i = 0; i < 12; i++)
      rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
    uint32_t bits = ((uint32_t)v << 12) | rem;
    for (i = 0; i < 18; i++) {
      int c = bitAt(bits, i);
      int a = size - 11 + i % 3, b = i / 3;
      setFn(a, b, c);
      setFn(b, a, c);
    }
  }
}

static uint8_t gfMul(uint8_t x, uint8_t y) {
  int z = 0, i;
  for (i = 7; i >= 0; i--) {
    z = (z << 1) ^ ((z >> 7) * 0x11D);
    z ^= ((y >> i) & 1) * x;
  }
  return (uint8_t)z;
}

static void rsRemainder(const uint8_t *data, int len, int degree, uint8_t *out) {
  uint8_t div[32];
  int i, j;
  memset(div, 0, sizeof(div));
  div[degree - 1] = 1;
  uint8_t root = 1;
  for (i = 0; i < degree; i++) {
    for (j = 0; j < degree; j++) {
      div[j] = gfMul(div[j], root);
      if (j + 1 < degree)
        div[j] ^= div[j + 1];
    }
    root = gfMul(root, 0x02);
  }

  memset(out, 0, degree);
  for (i = 0; i < len; i++) {
    uint8_t factor = data[i] ^ out[0];
    memmove(out, out + 1, degree - 1);
    out[degree - 1] = 0;
    for (j = 0; j < degree; j++)
      out[j] ^= gfMul(div[j], factor);
  }
}

static int maskBit(int mask, int x, int y) {
  switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  }
}

static void applyMask(int mask) {
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      if (!fn[y][x] && maskBit(mask, x, y))
        mod[y][x] ^= 1;
}

static int penalty(void) {
  int p = 0, x, y, run, dark = 0;

  for (y = 0; y < size; y++) {
    run = 1;
    for (x = 1; x <= size; x++) {
      if (x < size && mod[y][x] == mod[y][x - 1]) {
        run++;
      } else {
        if (run >= 5) p += 3 + (run - 5);
        run = 1;
      }
    }
  }
  for (x = 0; x < size; x++) {
    run = 1;
    for (y = 1; y <= size; y++) {
      if (y < size && mod[y][x] == mod[y - 1][x]) {
        run++;
      } else {
        if (run >= 5) p += 3 + (run - 5);
        run = 1;
      }
    }
  }
  for (y = 0; y < size - 1; y++)
    for (x = 0; x < size - 1; x++)
      if (mod[y][x] == mod[y][x + 1] && mod[y][x] == mod[y + 1][x] && mod[y][x] == mod[y + 1][x + 1])
        p += 3;
  for (y = 0; y < size; y++)
    for (x = 0; x < size; x++)
      dark += mod[y][x];
  int total = size * size;
  int k = abs(dark * 20 - total * 10) / total; // steps of 5% away from 50%
  p += k * 10;
  return p;
}

int qrgenEncode(const char *text, uint8_t out[QRGEN_MAX_SIZE * QRGEN_MAX_SIZE]) {
  int len = (int)strlen(text), v, i, j;

  for (v = 1; v <= MAXV; v++) {
    int cc = v <= 9 ? 8 : 16;
    if (4 + cc + 8 * len <= dataCodewords(v) * 8)
      break;
  }
  if (v > MAXV)
    return 0;

  size = v * 4 + 17;
  int dcw = dataCodewords(v);
  int raw = rawModules(v) / 8;
  int nb = NUM_BLOCKS[v], ecl = ECC_PER_BLOCK[v];

  // Bit stream
  uint8_t data[400];
  memset(data, 0, sizeof(data));
  int nbits = 0;
#define PUT(val, cnt) do { for (int b_ = (cnt) - 1; b_ >= 0; b_--) { \
    if (((val) >> b_) & 1) data[nbits >> 3] |= 0x80 >> (nbits & 7); nbits++; } } while (0)
  PUT(4, 4);
  PUT(len, v <= 9 ? 8 : 16);
  for (i = 0; i < len; i++)
    PUT((unsigned char)text[i], 8);
  int cap = dcw * 8;
  int term = cap - nbits < 4 ? cap - nbits : 4;
  nbits += term;
  nbits = (nbits + 7) & ~7;
  for (uint8_t pad = 0xEC; nbits < cap; pad ^= 0xEC ^ 0x11) {
    data[nbits >> 3] = pad;
    nbits += 8;
  }

  // Split into blocks, add ECC, interleave
  int nshort = nb - raw % nb;
  int shortLen = raw / nb;
  uint8_t blocks[4][80];
  int k = 0;
  for (i = 0; i < nb; i++) {
    int dl = shortLen - ecl + (i < nshort ? 0 : 1);
    uint8_t ecc[32];
    rsRemainder(data + k, dl, ecl, ecc);
    int pos = 0;
    for (j = 0; j < dl; j++)
      blocks[i][pos++] = data[k + j];
    if (i < nshort)
      blocks[i][pos++] = 0; // placeholder, skipped when interleaving
    for (j = 0; j < ecl; j++)
      blocks[i][pos++] = ecc[j];
    k += dl;
  }
  uint8_t result[400];
  int rn = 0;
  for (i = 0; i < shortLen + 1; i++)
    for (j = 0; j < nb; j++)
      if (i != shortLen - ecl || j >= nshort)
        result[rn++] = blocks[j][i];

  drawFunctionPatterns(v);

  // Place codewords in the zigzag order
  int bi = 0;
  for (int right = size - 1; right >= 1; right -= 2) {
    if (right == 6)
      right = 5;
    for (int vert = 0; vert < size; vert++) {
      for (j = 0; j < 2; j++) {
        int x = right - j;
        int up = ((right + 1) & 2) == 0;
        int y = up ? size - 1 - vert : vert;
        if (!fn[y][x] && bi < rn * 8) {
          mod[y][x] = (result[bi >> 3] >> (7 - (bi & 7))) & 1;
          bi++;
        }
      }
    }
  }

  int best = 0, bestP = 1 << 30;
  for (int m = 0; m < 8; m++) {
    applyMask(m);
    drawFormat(m);
    int p = penalty();
    if (p < bestP) {
      bestP = p;
      best = m;
    }
    applyMask(m);
  }
  applyMask(best);
  drawFormat(best);

  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      out[y * size + x] = mod[y][x];
  return size;
}
