/*
  VitaShelly
  Game disc image information (ISO / CSO / raw BIN): ISO9660 reader, PSP and PS1 detection.
  GPLv3, see LICENSE.
*/

#define _GNU_SOURCE
#include <string.h>
#include "main.h"
#include "disc.h"
#include "sfo.h"

#include <zlib.h>
#include <strings.h>
#include <ctype.h>

enum { IMG_ISO, IMG_CSO, IMG_RAW };

typedef struct {
  int kind;
  SceUID fd;
  uint64_t file_size, total;   // total = logical (uncompressed) size
  uint32_t bs;                 // CSO block size
  int align;
  int secsize, dataoff;        // RAW sectors
  uint8_t *blk;                // CSO cache
  int64_t blk_no;
  uint8_t *cbuf;
} Img;

static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static int preadAt(SceUID fd, uint64_t off, void *buf, uint32_t len) {
  if (sceIoLseek(fd, off, SCE_SEEK_SET) < 0)
    return -1;
  return sceIoRead(fd, buf, len) == (int)len ? 0 : -1;
}

static int csoBlock(Img *im, int64_t n) {
  if (im->blk_no == n)
    return 0;
  if ((uint64_t)n * im->bs >= im->total)
    return -1;

  uint32_t idx[2];
  if (preadAt(im->fd, 24 + (uint64_t)n * 4, idx, 8) < 0)
    return -1;

  uint32_t a = idx[0], b = idx[1];
  int plain = (a & 0x80000000u) != 0;
  uint64_t off = (uint64_t)(a & 0x7FFFFFFFu) << im->align;
  uint64_t end = (uint64_t)(b & 0x7FFFFFFFu) << im->align;
  if (end <= off || end - off > im->bs * 2u)
    return -1;
  uint32_t clen = (uint32_t)(end - off);

  if (plain) {
    if (preadAt(im->fd, off, im->blk, im->bs < clen ? im->bs : clen) < 0)
      return -1;
  } else {
    if (preadAt(im->fd, off, im->cbuf, clen) < 0)
      return -1;
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (inflateInit2(&z, -15) != Z_OK)
      return -1;
    z.next_in = im->cbuf;
    z.avail_in = clen;
    z.next_out = im->blk;
    z.avail_out = im->bs;
    int r = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    if (r != Z_STREAM_END && r != Z_OK && r != Z_BUF_ERROR)
      return -1;
  }

  im->blk_no = n;
  return 0;
}

// Reads one 2048-byte logical sector
static int readSector(Img *im, uint32_t lba, uint8_t *out) {
  switch (im->kind) {
    case IMG_ISO:
      return preadAt(im->fd, (uint64_t)lba * 2048, out, 2048);
    case IMG_RAW:
      return preadAt(im->fd, (uint64_t)lba * im->secsize + im->dataoff, out, 2048);
    case IMG_CSO: {
      uint64_t off = (uint64_t)lba * 2048;
      uint32_t done = 0;
      while (done < 2048) {
        int64_t n = (off + done) / im->bs;
        uint32_t within = (off + done) % im->bs;
        if (csoBlock(im, n) < 0)
          return -1;
        uint32_t take = im->bs - within;
        if (take > 2048 - done)
          take = 2048 - done;
        memcpy(out + done, im->blk + within, take);
        done += take;
      }
      return 0;
    }
  }
  return -1;
}

static int nameEq(const uint8_t *rec_name, int len, const char *want) {
  int wl = strlen(want), i;
  // strip ";1" version suffix
  for (i = 0; i < len; i++)
    if (rec_name[i] == ';')
      len = i;
  if (len > 0 && rec_name[len - 1] == '.')
    len--;
  if (len != wl)
    return 0;
  for (i = 0; i < len; i++)
    if (tolower(rec_name[i]) != tolower((unsigned char)want[i]))
      return 0;
  return 1;
}

// Looks `path` up starting at the root directory record; returns file data (malloc'ed) or NULL
static void *isoReadFile(Img *im, uint32_t root_lba, uint32_t root_size, const char *path, uint32_t max, int *out_size) {
  uint32_t dir_lba = root_lba, dir_size = root_size;
  char comp[64];

  while (*path) {
    const char *slash = strchr(path, '/');
    int cl = slash ? (int)(slash - path) : (int)strlen(path);
    if (cl <= 0 || cl >= (int)sizeof(comp))
      return NULL;
    memcpy(comp, path, cl);
    comp[cl] = 0;
    int is_last = (slash == NULL);

    if (dir_size == 0 || dir_size > 512 * 1024)
      return NULL;
    uint32_t nsec = (dir_size + 2047) / 2048;
    uint8_t *dir = malloc(nsec * 2048);
    if (!dir)
      return NULL;
    uint32_t s;
    for (s = 0; s < nsec; s++)
      if (readSector(im, dir_lba + s, dir + s * 2048) < 0) {
        free(dir);
        return NULL;
      }

    int found = 0;
    uint32_t pos = 0, flba = 0, fsize = 0;
    while (pos < dir_size) {
      uint8_t len = dir[pos];
      if (len == 0) { // padding to next sector
        pos = (pos / 2048 + 1) * 2048;
        continue;
      }
      if (pos + len > nsec * 2048 || len < 34)
        break;
      uint8_t nl = dir[pos + 32];
      if (pos + 33 + nl <= nsec * 2048 && nameEq(dir + pos + 33, nl, comp)) {
        flba = le32(dir + pos + 2);
        fsize = le32(dir + pos + 10);
        found = 1;
        if (!is_last && !(dir[pos + 25] & 2))
          found = 0; // intermediate component must be a directory
        if (found)
          break;
      }
      pos += len;
    }
    free(dir);
    if (!found)
      return NULL;

    if (is_last) {
      if (fsize == 0 || fsize > max)
        return NULL;
      uint32_t ns = (fsize + 2047) / 2048;
      uint8_t *data = malloc(ns * 2048 + 1);
      if (!data)
        return NULL;
      for (s = 0; s < ns; s++)
        if (readSector(im, flba + s, data + s * 2048) < 0) {
          free(data);
          return NULL;
        }
      data[fsize] = 0;
      *out_size = fsize;
      return data;
    }

    dir_lba = flba;
    dir_size = fsize;
    path = slash + 1;
  }
  return NULL;
}

static void regionFromId(const char *id, char *out, int len) {
  struct { const char *p; const char *r; } t[] = {
    { "SLUS", "NTSC-U (USA)" }, { "SCUS", "NTSC-U (USA)" }, { "ULUS", "USA" }, { "UCUS", "USA" },
    { "NPUH", "USA" },
    { "SLES", "PAL (Europe)" }, { "SCES", "PAL (Europe)" }, { "ULES", "Europe" }, { "UCES", "Europe" },
    { "SLPS", "NTSC-J (Japan)" }, { "SCPS", "NTSC-J (Japan)" }, { "SLPM", "NTSC-J (Japan)" },
    { "SCAJ", "Asia" }, { "ULJS", "Japan" }, { "ULJM", "Japan" }, { "UCJS", "Japan" }, { "UCJM", "Japan" },
    { "ULAS", "Asia" }, { "UCAS", "Asia" },
  };
  size_t i;
  for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
    if (strncasecmp(id, t[i].p, 4) == 0) {
      snprintf(out, len, "%s", t[i].r);
      return;
    }
}

void discInfo(const char *path, DiscInfo *info) {
  memset(info, 0, sizeof(*info));

  Img im;
  memset(&im, 0, sizeof(im));
  im.blk_no = -1;
  im.fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (im.fd < 0)
    return;

  im.file_size = sceIoLseek(im.fd, 0, SCE_SEEK_END);
  info->size = info->unpacked = im.file_size;

  uint8_t hdr[32];
  if (preadAt(im.fd, 0, hdr, sizeof(hdr)) < 0)
    goto END;

  if (memcmp(hdr, "CISO", 4) == 0) {
    im.kind = IMG_CSO;
    im.total = le32(hdr + 8) | ((uint64_t)le32(hdr + 12) << 32);
    im.bs = le32(hdr + 16);
    im.align = hdr[21];
    if (im.bs < 2048 || im.bs > 65536 || im.total == 0)
      goto END;
    im.blk = malloc(im.bs);
    im.cbuf = malloc(im.bs * 2);
    if (!im.blk || !im.cbuf)
      goto END;
    snprintf(info->format, sizeof(info->format), "CSO");
    info->unpacked = im.total;
  } else if (hdr[0] == 0 && hdr[11] == 0 && memcmp(hdr + 1, "\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", 10) == 0) {
    im.kind = IMG_RAW;
    im.secsize = 2352;
    im.dataoff = (hdr[15] == 2) ? 24 : 16;
    snprintf(info->format, sizeof(info->format), "BIN (raw 2352)");
  } else {
    im.kind = IMG_ISO;
    snprintf(info->format, sizeof(info->format), "ISO");
  }

  uint8_t pvd[2048];
  if (readSector(&im, 16, pvd) < 0 || memcmp(pvd + 1, "CD001", 5) != 0)
    goto END;

  info->ok = 1;
  memcpy(info->label, pvd + 40, 32);
  info->label[32] = 0;
  {
    int l = strlen(info->label);
    while (l > 0 && info->label[l - 1] == ' ')
      info->label[--l] = 0;
  }

  uint32_t root_lba = le32(pvd + 156 + 2), root_size = le32(pvd + 156 + 10);

  int sz = 0;
  void *sfo = isoReadFile(&im, root_lba, root_size, "PSP_GAME/PARAM.SFO", 64 * 1024, &sz);
  if (sfo && sz > (int)sizeof(SfoHeader)) {
    snprintf(info->platform, sizeof(info->platform), "PSP");
    // zero padding was added by isoReadFile only for 1 byte; make a safe padded copy
    uint8_t *safe = calloc(1, sz + 64);
    if (safe) {
      memcpy(safe, sfo, sz);
      const SfoHeader *h = (const SfoHeader *)safe;
      int valid = h->magic == SFO_MAGIC && h->count <= 64 && h->keyofs < (uint32_t)sz && h->valofs < (uint32_t)sz &&
                  sizeof(SfoHeader) + h->count * sizeof(SfoEntry) <= (size_t)sz;
      if (valid) {
        const SfoEntry *e = (const SfoEntry *)(safe + sizeof(SfoHeader));
        uint32_t i;
        for (i = 0; i < h->count; i++)
          if (h->keyofs + e[i].nameofs >= (uint32_t)sz || h->valofs + e[i].dataofs >= (uint32_t)sz)
            valid = 0;
      }
      if (valid) {
        getSfoString(safe, "TITLE", info->title, sizeof(info->title));
        getSfoString(safe, "DISC_ID", info->id, sizeof(info->id));
        getSfoString(safe, "DISC_VERSION", info->version, sizeof(info->version));
        getSfoString(safe, "PSP_SYSTEM_VER", info->firmware, sizeof(info->firmware));
      }
      free(safe);
    }
    free(sfo);
    info->icon = isoReadFile(&im, root_lba, root_size, "PSP_GAME/ICON0.PNG", 2 * 1024 * 1024, &info->icon_size);
  } else {
    free(sfo);
    int cs = 0;
    char *cnf = isoReadFile(&im, root_lba, root_size, "SYSTEM.CNF", 4096, &cs);
    if (cnf) {
      snprintf(info->platform, sizeof(info->platform), "PS1");
      char *boot = strcasestr(cnf, "cdrom");
      if (boot) {
        char *p = strpbrk(boot, "\\/");
        if (p) {
          p++;
          char *e = strpbrk(p, ";\r\n ");
          int l = e ? (int)(e - p) : (int)strlen(p);
          if (l > 0 && l < (int)sizeof(info->id))
            snprintf(info->id, sizeof(info->id), "%.*s", l, p);
        }
      }
      free(cnf);
    } else {
      snprintf(info->platform, sizeof(info->platform), "Data disc");
    }
  }

  if (info->id[0])
    regionFromId(info->id, info->region, sizeof(info->region));

END:
  free(im.blk);
  free(im.cbuf);
  sceIoClose(im.fd);
}
