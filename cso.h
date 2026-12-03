/*
  VitaShelly
  ISO <-> CSO (CISO v1) converter.
  GPLv3, see LICENSE.
*/

#ifndef __CSO_H__
#define __CSO_H__

#include <stdint.h>

#define CSO_BLOCK_SIZE 2048

// Progress callback: return non-zero to cancel
typedef int (*CsoProgress)(uint64_t done, uint64_t total, void *user);

// Returns 1 on success, 0 if cancelled, negative on error
int csoCompress(const char *src, const char *dst, int level, CsoProgress cb, void *user);
int csoDecompress(const char *src, const char *dst, CsoProgress cb, void *user);

#endif
