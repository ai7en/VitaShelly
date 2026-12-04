/*
  VitaShelly
  CUE/BIN and ISO -> CHD (CD-ROM, CHD v5, cdzl codec) writer.
  GPLv3, see LICENSE.
*/

#ifndef __CHD_WRITE_H__
#define __CHD_WRITE_H__

#include <stdint.h>
#include "chd_convert.h" // result codes and ChdProgress

#define CHDW_ERR_CUE (-10) // unreadable or unsupported cue sheet / missing bin

// Returns number of raw bytes that will be processed (for progress) or a negative error.
int64_t chdWriteSize(const char *src_path);

// src_path is a .cue (with its .bin files next to it) or an .iso. Returns CHDCONV_* codes.
int chdWrite(const char *src_path, const char *chd_path, int level, ChdProgress cb, void *user);

#endif
