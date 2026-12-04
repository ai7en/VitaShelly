/*
  VitaShelly
  CUE/BIN and ISO -> CHD (CD-ROM, CHD v5, cdzl codec) writer.
  GPLv3, see LICENSE.

  File layout: header (124 bytes) | compressed hunks | compressed map | metadata.
  Hunk = 8 CD frames (2448 bytes). Each hunk is stored cdzl-compressed, or raw if that is not smaller.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <zlib.h>

#include "libchdr/include/libchdr/chd.h"
#include "libchdr/include/libchdr/cdrom.h"
#include "sha1.h"
#include "chd_write.h"

#define FRAME CD_FRAME_SIZE
#define HUNK_FRAMES 8
#define HUNK_BYTES (FRAME * HUNK_FRAMES)
#define MAX_TRACKS 99
#define MAX_FILES 99
#define PATH_MAX_LEN 1024

#define TYPE_CDZL 0
#define TYPE_NONE 4
#define LENGTH_BITS 15 // enough for HUNK_BYTES (19584 < 32768)

typedef struct {
  char path[PATH_MAX_LEN];
  uint64_t size;
} BinFile;

typedef struct {
  int file;          // index into files
  const char *type;  // CHD type name
  int sector_size;   // bytes per sector in the BIN
  int data_size;     // bytes copied into the frame
  int audio;
  int64_t idx0, idx1; // frame positions inside the file (-1 if absent)
  int pregap_virtual;
  int postgap;
  // computed
  int64_t start;     // first frame stored in the CHD (inside the file)
  int frames;        // frames stored in the CHD
  int pregap_data;   // pregap frames included in "frames"
  int pad;
} Track;

typedef struct {
  BinFile files[MAX_FILES];
  int nfiles;
  Track tracks[MAX_TRACKS];
  int ntracks;
} Disc;

// ---- helpers ----

static uint16_t crc16(const uint8_t *data, uint32_t len) {
  uint16_t crc = 0xffff;
  while (len--) {
    crc ^= (uint16_t)(*data++) << 8;
    for (int i = 0; i < 8; i++)
      crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
  }
  return crc;
}

static void put16(uint8_t *p, uint32_t v) { p[0] = v >> 8; p[1] = v; }
static void put24(uint8_t *p, uint32_t v) { p[0] = v >> 16; p[1] = v >> 8; p[2] = v; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void put48(uint8_t *p, uint64_t v) { put16(p, (uint32_t)(v >> 32)); put32(p + 2, (uint32_t)v); }
static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)(v >> 32)); put32(p + 4, (uint32_t)v); }

static int parseMsf(const char *s, int64_t *out) {
  int m, sec, f;
  if (sscanf(s, "%d:%d:%d", &m, &sec, &f) != 3)
    return 0;
  *out = (int64_t)m * 60 * 75 + sec * 75 + f;
  return 1;
}

static uint64_t fileSize(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return 0;
  fseek(f, 0, SEEK_END);
  long long sz = ftell(f);
  fclose(f);
  return sz < 0 ? 0 : (uint64_t)sz;
}

static int endsWithNoCase(const char *s, const char *ext) {
  size_t a = strlen(s), b = strlen(ext);
  if (a < b)
    return 0;
  for (size_t i = 0; i < b; i++)
    if (tolower((unsigned char)s[a - b + i]) != tolower((unsigned char)ext[i]))
      return 0;
  return 1;
}

static void dirOf(const char *path, char *dir) {
  snprintf(dir, PATH_MAX_LEN, "%s", path);
  char *s1 = strrchr(dir, '/'), *s2 = strrchr(dir, '\\'), *s3 = strrchr(dir, ':');
  char *s = s1 > s2 ? s1 : s2;
  if (s3 > s) s = s3;
  if (s) s[1] = '\0'; else dir[0] = '\0';
}

// ---- disc description ----

static int setMode(Track *t, const char *mode) {
  struct { const char *cue, *type; int sector, data; } m[] = {
    { "MODE1/2352", "MODE1_RAW",   2352, 2352 },
    { "MODE1/2048", "MODE1",       2048, 2048 },
    { "MODE2/2352", "MODE2_RAW",   2352, 2352 },
    { "MODE2/2336", "MODE2",       2336, 2336 },
    { "MODE2/2048", "MODE2_FORM1", 2048, 2048 },
    { "MODE2/2324", "MODE2_FORM2", 2324, 2324 },
    { "AUDIO",      "AUDIO",       2352, 2352 },
  };
  for (unsigned i = 0; i < sizeof(m) / sizeof(m[0]); i++) {
    if (strcasecmp(mode, m[i].cue) == 0) {
      t->type = m[i].type;
      t->sector_size = m[i].sector;
      t->data_size = m[i].data;
      t->audio = (i == 6);
      return 1;
    }
  }
  return 0;
}

static int parseCue(const char *cue_path, Disc *d) {
  FILE *f = fopen(cue_path, "rb");
  if (!f)
    return CHDW_ERR_CUE;

  char dir[PATH_MAX_LEN];
  dirOf(cue_path, dir);

  char line[1200];
  int cur_file = -1;
  Track *t = NULL;

  while (fgets(line, sizeof(line), f)) {
    char *p = line;
    while (*p == ' ' || *p == '\t' || (unsigned char)*p == 0xEF || (unsigned char)*p == 0xBB || (unsigned char)*p == 0xBF) p++;

    if (strncasecmp(p, "FILE", 4) == 0) {
      char name[PATH_MAX_LEN];
      char *q1 = strchr(p, '"');
      if (q1) {
        char *q2 = strchr(q1 + 1, '"');
        if (!q2) { fclose(f); return CHDW_ERR_CUE; }
        *q2 = '\0';
        snprintf(name, sizeof(name), "%s", q1 + 1);
      } else if (sscanf(p + 4, " %1023s", name) != 1) {
        fclose(f);
        return CHDW_ERR_CUE;
      }
      if (d->nfiles >= MAX_FILES) { fclose(f); return CHDW_ERR_CUE; }
      BinFile *bf = &d->files[d->nfiles];
      snprintf(bf->path, sizeof(bf->path), "%s%s", dir, name);
      bf->size = fileSize(bf->path);
      if (bf->size == 0) { fclose(f); return CHDW_ERR_CUE; }
      cur_file = d->nfiles++;
    } else if (strncasecmp(p, "TRACK", 5) == 0) {
      int num; char mode[32];
      if (sscanf(p + 5, " %d %31s", &num, mode) != 2 || cur_file < 0 || d->ntracks >= MAX_TRACKS) { fclose(f); return CHDW_ERR_CUE; }
      t = &d->tracks[d->ntracks++];
      memset(t, 0, sizeof(*t));
      t->file = cur_file;
      t->idx0 = t->idx1 = -1;
      if (!setMode(t, mode)) { fclose(f); return CHDW_ERR_CUE; }
    } else if (strncasecmp(p, "INDEX", 5) == 0 && t) {
      int idx; char pos[32]; int64_t fr;
      if (sscanf(p + 5, " %d %31s", &idx, pos) != 2 || !parseMsf(pos, &fr)) { fclose(f); return CHDW_ERR_CUE; }
      if (idx == 0) t->idx0 = fr; else if (idx == 1) t->idx1 = fr;
    } else if (strncasecmp(p, "PREGAP", 6) == 0 && t) {
      char pos[32]; int64_t fr;
      if (sscanf(p + 6, " %31s", pos) != 1 || !parseMsf(pos, &fr)) { fclose(f); return CHDW_ERR_CUE; }
      t->pregap_virtual = (int)fr;
    } else if (strncasecmp(p, "POSTGAP", 7) == 0 && t) {
      char pos[32]; int64_t fr;
      if (sscanf(p + 7, " %31s", pos) != 1 || !parseMsf(pos, &fr)) { fclose(f); return CHDW_ERR_CUE; }
      t->postgap = (int)fr;
    }
  }
  fclose(f);

  if (d->ntracks == 0)
    return CHDW_ERR_CUE;

  // Compute stored frames per track
  for (int i = 0; i < d->ntracks; i++) {
    Track *tr = &d->tracks[i];
    if (tr->idx1 < 0)
      return CHDW_ERR_CUE;
    tr->start = tr->idx0 >= 0 ? tr->idx0 : tr->idx1;

    int64_t end;
    if (i + 1 < d->ntracks && d->tracks[i + 1].file == tr->file) {
      Track *nx = &d->tracks[i + 1];
      end = nx->idx0 >= 0 ? nx->idx0 : nx->idx1;
    } else {
      end = (int64_t)(d->files[tr->file].size / tr->sector_size);
    }
    if (end <= tr->start)
      return CHDW_ERR_CUE;

    tr->frames = (int)(end - tr->start);
    tr->pregap_data = tr->idx0 >= 0 ? (int)(tr->idx1 - tr->idx0) : 0;
    tr->pad = ((tr->frames + CD_TRACK_PADDING - 1) / CD_TRACK_PADDING) * CD_TRACK_PADDING - tr->frames;
  }

  return CHDCONV_OK;
}

static int describeSource(const char *path, Disc *d) {
  memset(d, 0, sizeof(*d));
  if (endsWithNoCase(path, ".iso")) {
    BinFile *bf = &d->files[0];
    snprintf(bf->path, sizeof(bf->path), "%s", path);
    bf->size = fileSize(path);
    if (bf->size < 2048)
      return CHDW_ERR_CUE;
    d->nfiles = 1;
    d->ntracks = 1;
    Track *t = &d->tracks[0];
    setMode(t, "MODE1/2048");
    t->idx0 = -1; t->idx1 = 0; t->start = 0;
    t->frames = (int)((bf->size + 2047) / 2048);
    t->pad = ((t->frames + 3) / 4) * 4 - t->frames;
    return CHDCONV_OK;
  }
  return parseCue(path, d);
}

int64_t chdWriteSize(const char *src_path) {
  Disc *d = malloc(sizeof(Disc));
  if (!d)
    return CHDCONV_ERR_MEM;
  int64_t res = describeSource(src_path, d);
  if (res == CHDCONV_OK) {
    res = 0;
    for (int i = 0; i < d->ntracks; i++)
      res += (int64_t)d->tracks[i].frames * d->tracks[i].sector_size;
  }
  free(d);
  return res;
}

// ---- bit writer (MSB first) ----

typedef struct {
  uint8_t *buf;
  size_t pos;   // bit position
} BitWriter;

static void putBits(BitWriter *w, uint32_t value, int bits) {
  for (int i = bits - 1; i >= 0; i--) {
    if ((value >> i) & 1)
      w->buf[w->pos >> 3] |= 0x80 >> (w->pos & 7);
    w->pos++;
  }
}

// ---- compression of one hunk (cdzl) ----

typedef struct {
  z_stream zs;
  int ok;
  uint8_t *scratch;   // sectors (8 * 2352) followed by subcode (8 * 96)
  uint8_t *comp;      // output buffer
  uint32_t comp_cap;
} Hunker;

static int deflateBuf(z_stream *zs, const uint8_t *src, uint32_t len, uint8_t *dst, uint32_t cap, uint32_t *outlen) {
  deflateReset(zs);
  zs->next_in = (Bytef *)src;
  zs->avail_in = len;
  zs->next_out = dst;
  zs->avail_out = cap;
  if (deflate(zs, Z_FINISH) != Z_STREAM_END)
    return 0;
  *outlen = (uint32_t)zs->total_out;
  return 1;
}

// Returns compressed length (header included) or 0 if it does not fit / is not smaller
static uint32_t compressHunk(Hunker *h, const uint8_t *hunk) {
  const uint32_t ecc_bytes = (HUNK_FRAMES + 7) / 8;
  const uint32_t header_bytes = ecc_bytes + 2;
  uint8_t *sect = h->scratch;
  uint8_t *sub = h->scratch + HUNK_FRAMES * CD_MAX_SECTOR_DATA;
  uint8_t *out = h->comp;
  static const uint8_t sync[12] = { 0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00 };

  memset(out, 0, ecc_bytes);
  for (int i = 0; i < HUNK_FRAMES; i++) {
    uint8_t *s = sect + i * CD_MAX_SECTOR_DATA;
    memcpy(s, hunk + i * FRAME, CD_MAX_SECTOR_DATA);
    memcpy(sub + i * CD_MAX_SUBCODE_DATA, hunk + i * FRAME + CD_MAX_SECTOR_DATA, CD_MAX_SUBCODE_DATA);
    if (memcmp(s, sync, 12) == 0 && ecc_verify(s)) {
      out[i / 8] |= 1 << (i % 8);
      memset(s, 0, 12);
      ecc_clear(s);
    }
  }

  uint32_t base_len = 0, sub_len = 0;
  if (!deflateBuf(&h->zs, sect, HUNK_FRAMES * CD_MAX_SECTOR_DATA, out + header_bytes, h->comp_cap - header_bytes, &base_len))
    return 0;
  if (base_len > 0xffff)
    return 0;
  out[ecc_bytes] = base_len >> 8;
  out[ecc_bytes + 1] = base_len;
  if (!deflateBuf(&h->zs, sub, HUNK_FRAMES * CD_MAX_SUBCODE_DATA, out + header_bytes + base_len, h->comp_cap - header_bytes - base_len, &sub_len))
    return 0;

  uint32_t total = header_bytes + base_len + sub_len;
  return total < HUNK_BYTES ? total : 0;
}

// ---- frame source ----

typedef struct {
  Disc *disc;
  int track;
  int frame_in_track;     // frames emitted for the current track (including padding)
  FILE *fp;
  int fp_file;
  uint64_t raw_done;
} Source;

static int sourceNext(Source *s, uint8_t *frame) {
  memset(frame, 0, FRAME);
  while (s->track < s->disc->ntracks) {
    Track *t = &s->disc->tracks[s->track];
    if (s->frame_in_track < t->frames) {
      if (s->fp_file != t->file) {
        if (s->fp)
          fclose(s->fp);
        s->fp = fopen(s->disc->files[t->file].path, "rb");
        s->fp_file = t->file;
        if (!s->fp)
          return CHDCONV_ERR_READ;
      }
      if (s->frame_in_track == 0) {
        if (fseek(s->fp, (long)(t->start * t->sector_size), SEEK_SET) != 0)
          return CHDCONV_ERR_READ;
      }
      size_t n = fread(frame, 1, t->sector_size, s->fp);
      // a short last sector (e.g. an ISO) is zero padded
      if (n != (size_t)t->sector_size && n == 0)
        return CHDCONV_ERR_READ;
      if (t->audio) {
        // CHD stores CD audio big endian
        for (int k = 0; k + 1 < CD_MAX_SECTOR_DATA; k += 2) {
          uint8_t a = frame[k];
          frame[k] = frame[k + 1];
          frame[k + 1] = a;
        }
      }
      s->frame_in_track++;
      s->raw_done += t->sector_size;
      return 1;
    }
    if (s->frame_in_track < t->frames + t->pad) {
      s->frame_in_track++;   // padding frame (zeros)
      return 1;
    }
    s->track++;
    s->frame_in_track = 0;
  }
  return 0; // end: caller pads with zero frames
}

// ---- writer ----

static int cmpEntry(const void *a, const void *b) { return memcmp(a, b, 24); }

int chdWrite(const char *src_path, const char *chd_path, int level, ChdProgress cb, void *user) {
  int res = CHDCONV_OK;
  Disc *disc = malloc(sizeof(Disc));
  FILE *out = NULL;
  uint8_t *hunk = NULL;
  uint8_t *map_entries = NULL;   // per hunk: type, length, crc
  uint32_t *lens = NULL;
  uint16_t *crcs = NULL;
  uint8_t *types = NULL;
  Hunker hk;
  memset(&hk, 0, sizeof(hk));
  Source src;
  memset(&src, 0, sizeof(src));
  src.fp_file = -1;
  SHA1_CTX raw_sha;

  if (!disc)
    return CHDCONV_ERR_MEM;
  res = describeSource(src_path, disc);
  if (res != CHDCONV_OK) {
    free(disc);
    return res;
  }
  src.disc = disc;

  uint64_t total_frames = 0, raw_total = 0;
  for (int i = 0; i < disc->ntracks; i++) {
    total_frames += disc->tracks[i].frames + disc->tracks[i].pad;
    raw_total += (uint64_t)disc->tracks[i].frames * disc->tracks[i].sector_size;
  }
  uint32_t hunks = (uint32_t)((total_frames + HUNK_FRAMES - 1) / HUNK_FRAMES);
  uint64_t logical = total_frames * FRAME;

  hunk = malloc(HUNK_BYTES);
  hk.scratch = malloc(HUNK_FRAMES * FRAME);
  hk.comp_cap = HUNK_BYTES + 1024;
  hk.comp = malloc(hk.comp_cap);
  lens = calloc(hunks, sizeof(uint32_t));
  crcs = calloc(hunks, sizeof(uint16_t));
  types = calloc(hunks, 1);
  if (!hunk || !hk.scratch || !hk.comp || !lens || !crcs || !types) { res = CHDCONV_ERR_MEM; goto done; }

  memset(&hk.zs, 0, sizeof(hk.zs));
  if (deflateInit2(&hk.zs, level, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) { res = CHDCONV_ERR_MEM; goto done; }
  hk.ok = 1;

  out = fopen(chd_path, "wb");
  if (!out) { res = CHDCONV_ERR_WRITE; goto done; }

  uint8_t header[124];
  memset(header, 0, sizeof(header));
  if (fwrite(header, 1, sizeof(header), out) != sizeof(header)) { res = CHDCONV_ERR_WRITE; goto done; }

  sha1_init(&raw_sha);
  uint64_t offset = sizeof(header);
  uint64_t hashed = 0;
  int eof = 0;

  for (uint32_t hn = 0; hn < hunks; hn++) {
    for (int fr = 0; fr < HUNK_FRAMES; fr++) {
      uint8_t *dst = hunk + fr * FRAME;
      if (!eof) {
        int r = sourceNext(&src, dst);
        if (r < 0) { res = r; goto done; }
        if (r == 0) { eof = 1; memset(dst, 0, FRAME); }
      } else {
        memset(dst, 0, FRAME);
      }
    }

    // raw hash covers the logical bytes only
    uint64_t take = HUNK_BYTES;
    if (hashed + take > logical)
      take = logical - hashed;
    sha1_update(&raw_sha, hunk, (size_t)take);
    hashed += take;

    uint32_t clen = compressHunk(&hk, hunk);
    const uint8_t *payload;
    uint32_t plen;
    if (clen) {
      types[hn] = TYPE_CDZL;
      payload = hk.comp;
      plen = clen;
    } else {
      types[hn] = TYPE_NONE;
      payload = hunk;
      plen = HUNK_BYTES;
    }
    lens[hn] = plen;
    crcs[hn] = crc16(hunk, HUNK_BYTES);

    if (fwrite(payload, 1, plen, out) != plen) { res = CHDCONV_ERR_WRITE; goto done; }
    offset += plen;

    if ((hn & 31) == 31 && cb && cb(src.raw_done, raw_total, user)) {
      res = CHDCONV_CANCELLED;
      goto done;
    }
  }

  // ---- map ----
  uint64_t map_offset = offset;
  size_t bits = 64 + (size_t)hunks * 4;
  for (uint32_t i = 0; i < hunks; i++)
    bits += (types[i] == TYPE_CDZL ? LENGTH_BITS : 0) + 16;
  size_t map_bytes = (bits + 7) / 8;

  uint8_t *map = calloc(16 + map_bytes, 1);
  map_entries = calloc(hunks, 12);
  if (!map || !map_entries) { free(map); res = CHDCONV_ERR_MEM; goto done; }

  BitWriter bw = { map + 16, 0 };
  // huffman tree: 16 symbols, each 4 bits long (code == symbol)
  for (int i = 0; i < 16; i++)
    putBits(&bw, 4, 4);
  for (uint32_t i = 0; i < hunks; i++)
    putBits(&bw, types[i], 4);
  uint64_t cur = sizeof(header);
  for (uint32_t i = 0; i < hunks; i++) {
    uint8_t *e = map_entries + i * 12;
    e[0] = types[i];
    put24(e + 1, types[i] == TYPE_CDZL ? lens[i] : HUNK_BYTES);
    put48(e + 4, cur);
    put16(e + 10, crcs[i]);
    if (types[i] == TYPE_CDZL)
      putBits(&bw, lens[i], LENGTH_BITS);
    putBits(&bw, crcs[i], 16);
    cur += lens[i];
  }

  put32(map, (uint32_t)map_bytes);
  put48(map + 4, sizeof(header));
  put16(map + 10, crc16(map_entries, hunks * 12));
  map[12] = LENGTH_BITS;
  map[13] = 0;
  map[14] = 0;
  if (fwrite(map, 1, 16 + map_bytes, out) != 16 + map_bytes) { free(map); res = CHDCONV_ERR_WRITE; goto done; }
  free(map);
  offset += 16 + map_bytes;

  // ---- metadata ----
  uint64_t meta_offset = offset;
  uint8_t (*hashes)[24] = calloc(disc->ntracks, 24);
  if (!hashes) { res = CHDCONV_ERR_MEM; goto done; }

  for (int i = 0; i < disc->ntracks; i++) {
    Track *t = &disc->tracks[i];
    char text[256];
    int pregap = t->pregap_data ? t->pregap_data : t->pregap_virtual;
    char pgtype[40];
    if (t->pregap_data)
      snprintf(pgtype, sizeof(pgtype), "V%s", t->type);
    else
      snprintf(pgtype, sizeof(pgtype), "%s", t->type);
    int len = snprintf(text, sizeof(text), "TRACK:%d TYPE:%s SUBTYPE:NONE FRAMES:%d PREGAP:%d PGTYPE:%s PGSUB:NONE POSTGAP:%d",
                       i + 1, t->type, t->frames, pregap, pgtype, t->postgap) + 1;

    uint8_t eh[16];
    memcpy(eh, "CHT2", 4);
    eh[4] = 1; // checksummed
    put24(eh + 5, len);
    put64(eh + 8, i + 1 < disc->ntracks ? offset + 16 + len : 0);
    if (fwrite(eh, 1, 16, out) != 16 || fwrite(text, 1, len, out) != (size_t)len) { free(hashes); res = CHDCONV_ERR_WRITE; goto done; }
    offset += 16 + len;

    SHA1_CTX c;
    sha1_init(&c);
    sha1_update(&c, (const BYTE *)text, len);
    memcpy(hashes[i], "CHT2", 4);
    sha1_final(&c, hashes[i] + 4);
  }

  // ---- header ----
  uint8_t raw_hash[20], final_hash[20];
  sha1_final(&raw_sha, raw_hash);
  qsort(hashes, disc->ntracks, 24, cmpEntry);
  {
    SHA1_CTX c;
    sha1_init(&c);
    sha1_update(&c, raw_hash, 20);
    for (int i = 0; i < disc->ntracks; i++)
      sha1_update(&c, hashes[i], 24);
    sha1_final(&c, final_hash);
  }
  free(hashes);

  memset(header, 0, sizeof(header));
  memcpy(header, "MComprHD", 8);
  put32(header + 8, 124);
  put32(header + 12, 5);
  put32(header + 16, CHD_MAKE_TAG('c', 'd', 'z', 'l'));
  put64(header + 32, logical);
  put64(header + 40, map_offset);
  put64(header + 48, meta_offset);
  put32(header + 56, HUNK_BYTES);
  put32(header + 60, FRAME);
  memcpy(header + 64, raw_hash, 20);
  memcpy(header + 84, final_hash, 20);

  if (fseek(out, 0, SEEK_SET) != 0 || fwrite(header, 1, sizeof(header), out) != sizeof(header)) { res = CHDCONV_ERR_WRITE; goto done; }

  if (cb)
    cb(raw_total, raw_total, user);

done:
  if (out && fclose(out) != 0 && res == CHDCONV_OK)
    res = CHDCONV_ERR_WRITE;
  if (res != CHDCONV_OK && out)
    remove(chd_path);
  if (src.fp)
    fclose(src.fp);
  if (hk.ok)
    deflateEnd(&hk.zs);
  free(hunk); free(hk.scratch); free(hk.comp);
  free(lens); free(crcs); free(types); free(map_entries);
  free(disc);
  return res;
}
