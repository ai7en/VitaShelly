#ifndef __QRGEN_H__
#define __QRGEN_H__

#include <stdint.h>

#define QRGEN_MAX_SIZE 57

// Encodes text (byte mode, error correction L, versions 1-6 = up to 134 bytes).
// On success returns the side length in modules and fills modules[y * size + x] (1 = dark).
// Returns 0 if the text does not fit.
int qrgenEncode(const char *text, uint8_t modules[QRGEN_MAX_SIZE * QRGEN_MAX_SIZE]);

#endif
