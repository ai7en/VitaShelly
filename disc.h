#ifndef __DISC_H__
#define __DISC_H__

#include "main.h"

typedef struct {
  int ok;                 // 1 if the image could be opened as ISO9660
  char format[24];        // "ISO", "CSO", "BIN (raw 2352)"
  char label[40];         // volume label
  char platform[16];      // "PSP", "PS1", "Data disc"
  char title[96];
  char id[24];
  char version[16];
  char region[24];
  char firmware[16];
  uint64_t size;          // file size
  uint64_t unpacked;      // CSO: uncompressed size, otherwise = size
  void *icon;             // malloc'ed PNG data (PSP ICON0.PNG) or NULL
  int icon_size;
} DiscInfo;

// Reads the ISO9660 structure of .iso/.cso/.bin/.img images without extracting them.
void discInfo(const char *path, DiscInfo *info);

#endif
