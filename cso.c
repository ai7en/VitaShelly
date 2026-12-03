/*
  VitaShelly
  ISO <-> CSO (CISO v1) converter.
  GPLv3, see LICENSE.

  Format: 24 byte header "CISO", u32 header size (24), u64 uncompressed size,
  u32 block size, u8 version, u8 index shift, 2 reserved bytes; then (blocks + 1)
  u32 index entries (bit 31 = block stored uncompressed, other bits = offset >> shift),
  then the blocks (raw deflate, no zlib header).
*/

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "cso.h"

#ifdef CSO_HOST
#include <fcntl.h>
#include <unistd.h>
typedef int CsoFd;
#define CSO_OPEN_R(p)   open(p, O_RDONLY)
#define CSO_OPEN_W(p)   open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644)
#define CSO_READ(f,b,n) read(f, b, n)
#define CSO_WRITE(f,b,n) write(f, b, n)
#define CSO_CLOSE(f)    close(f)
#define CSO_SIZE(f)     ((int64_t)lseek(f, 0, SEEK_END))
#define CSO_REWIND(f)   lseek(f, 0, SEEK_SET)
#define CSO_REMOVE(p)   unlink(p)
#else
#include <psp2/io/fcntl.h>
typedef SceUID CsoFd;
#define CSO_OPEN_R(p)   sceIoOpen(p, SCE_O_RDONLY, 0)
#define CSO_OPEN_W(p)   sceIoOpen(p, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777)
#define CSO_READ(f,b,n) sceIoRead(f, b, n)
#define CSO_WRITE(f,b,n) sceIoWrite(f, b, n)
#define CSO_CLOSE(f)    sceIoClose(f)
#define CSO_SIZE(f)     ((int64_t)sceIoLseek(f, 0, SCE_SEEK_END))
#define CSO_REWIND(f)   sceIoLseek(f, 0, SCE_SEEK_SET)
#define CSO_REMOVE(p)   sceIoRemove(p)
#endif

#define CSO_ERR_IO      (-1)
#define CSO_ERR_MEM     (-2)
#define CSO_ERR_FORMAT  (-3)

#define IO_CHUNK (1024 * 1024)

static int readFull(CsoFd fd, void *buf, int size) {
  uint8_t *p = (uint8_t *)buf;
  int total = 0;
  while (total < size) {
    int r = CSO_READ(fd, p + total, size - total);
    if (r < 0)
      return r;
    if (r == 0)
      break;
    total += r;
  }
  return total;
}

static int writeFull(CsoFd fd, const void *buf, int size) {
  const uint8_t *p = (const uint8_t *)buf;
  int total = 0;
  while (total < size) {
    int w = CSO_WRITE(fd, p + total, size - total);
    if (w <= 0)
      return -1;
    total += w;
  }
  return total;
}

static void put32(uint8_t *p, uint32_t v) {
  p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

static uint32_t get32(const uint8_t *p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

int csoCompress(const char *src, const char *dst, int level, CsoProgress cb, void *user) {
  int res = 0;
  CsoFd in = -1, out = -1;
  uint8_t *rbuf = NULL, *wbuf = NULL, *cbuf = NULL;
  uint32_t *index = NULL;
  z_stream zs;
  int zinit = 0;

  in = CSO_OPEN_R(src);
  if (in < 0)
    return CSO_ERR_IO;

  int64_t size = CSO_SIZE(in);
  if (size <= 0) {
    CSO_CLOSE(in);
    return CSO_ERR_IO;
  }
  CSO_REWIND(in);

  uint32_t blocks = (uint32_t)((size + CSO_BLOCK_SIZE - 1) / CSO_BLOCK_SIZE);
  int shift = (size >= 0x70000000LL) ? 2 : 0;
  uint32_t align = 1u << shift;

  out = CSO_OPEN_W(dst);
  if (out < 0) {
    CSO_CLOSE(in);
    return CSO_ERR_IO;
  }

  rbuf = malloc(IO_CHUNK);
  wbuf = malloc(IO_CHUNK + 2 * CSO_BLOCK_SIZE + 16);
  cbuf = malloc(CSO_BLOCK_SIZE * 2);
  index = calloc(blocks + 1, sizeof(uint32_t));
  if (!rbuf || !wbuf || !cbuf || !index) {
    res = CSO_ERR_MEM;
    goto done;
  }

  memset(&zs, 0, sizeof(zs));
  if (deflateInit2(&zs, level, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
    res = CSO_ERR_MEM;
    goto done;
  }
  zinit = 1;

  // Header + placeholder index
  uint8_t header[24];
  memset(header, 0, sizeof(header));
  memcpy(header, "CISO", 4);
  put32(header + 4, 24);
  put32(header + 8, (uint32_t)size);
  put32(header + 12, (uint32_t)((uint64_t)size >> 32));
  put32(header + 16, CSO_BLOCK_SIZE);
  header[20] = 1;
  header[21] = shift;

  uint64_t index_bytes = (uint64_t)(blocks + 1) * 4;
  if (writeFull(out, header, 24) < 0) { res = CSO_ERR_IO; goto done; }
  {
    // write zeros for the index
    memset(wbuf, 0, IO_CHUNK);
    uint64_t left = index_bytes;
    while (left > 0) {
      int n = left > IO_CHUNK ? IO_CHUNK : (int)left;
      if (writeFull(out, wbuf, n) < 0) { res = CSO_ERR_IO; goto done; }
      left -= n;
    }
  }

  uint64_t pos = 24 + index_bytes; // logical file position of next byte to be buffered
  int wlen = 0;
  uint64_t done_bytes = 0;
  uint32_t block = 0;

  // Position must be aligned for the first block
  while (pos & (align - 1)) {
    wbuf[wlen++] = 0;
    pos++;
  }

  while (block < blocks) {
    int want = IO_CHUNK;
    int got = readFull(in, rbuf, want);
    if (got < 0) { res = CSO_ERR_IO; goto done; }
    if (got == 0)
      break;

    int nblocks = (got + CSO_BLOCK_SIZE - 1) / CSO_BLOCK_SIZE;
    if (got % CSO_BLOCK_SIZE)
      memset(rbuf + got, 0, CSO_BLOCK_SIZE - (got % CSO_BLOCK_SIZE));

    for (int b = 0; b < nblocks && block < blocks; b++, block++) {
      uint8_t *data = rbuf + (size_t)b * CSO_BLOCK_SIZE;

      deflateReset(&zs);
      zs.next_in = data;
      zs.avail_in = CSO_BLOCK_SIZE;
      zs.next_out = cbuf;
      zs.avail_out = CSO_BLOCK_SIZE * 2;
      int zr = deflate(&zs, Z_FINISH);
      uint32_t clen = (zr == Z_STREAM_END) ? (uint32_t)zs.total_out : CSO_BLOCK_SIZE;

      uint32_t entry = (uint32_t)(pos >> shift);
      const uint8_t *src_data;
      uint32_t len;
      if (zr == Z_STREAM_END && clen < CSO_BLOCK_SIZE) {
        src_data = cbuf;
        len = clen;
      } else {
        entry |= 0x80000000u;
        src_data = data;
        len = CSO_BLOCK_SIZE;
      }
      index[block] = entry;

      memcpy(wbuf + wlen, src_data, len);
      wlen += len;
      pos += len;

      while (pos & (align - 1)) {
        wbuf[wlen++] = 0;
        pos++;
      }

      if (wlen >= IO_CHUNK) {
        if (writeFull(out, wbuf, wlen) < 0) { res = CSO_ERR_IO; goto done; }
        wlen = 0;
      }
    }

    done_bytes += got;
    if (cb && cb(done_bytes, (uint64_t)size, user)) {
      res = 0;
      goto cancelled;
    }
  }

  if (block != blocks) { res = CSO_ERR_IO; goto done; }

  if (wlen > 0 && writeFull(out, wbuf, wlen) < 0) { res = CSO_ERR_IO; goto done; }
  index[blocks] = (uint32_t)(pos >> shift);

  // Write the real index
  {
    CSO_CLOSE(out);
    out = -1;
#ifdef CSO_HOST
    out = open(dst, O_WRONLY);
    if (out >= 0) lseek(out, 24, SEEK_SET);
#else
    out = sceIoOpen(dst, SCE_O_WRONLY, 0777);
    if (out >= 0) sceIoLseek(out, 24, SCE_SEEK_SET);
#endif
    if (out < 0) { res = CSO_ERR_IO; goto done; }

    uint8_t *ib = malloc(IO_CHUNK);
    if (!ib) { res = CSO_ERR_MEM; goto done; }
    uint32_t i = 0, total = blocks + 1;
    while (i < total) {
      uint32_t n = total - i;
      if (n > IO_CHUNK / 4) n = IO_CHUNK / 4;
      for (uint32_t k = 0; k < n; k++)
        put32(ib + k * 4, index[i + k]);
      if (writeFull(out, ib, n * 4) < 0) { free(ib); res = CSO_ERR_IO; goto done; }
      i += n;
    }
    free(ib);
  }

  res = 1;
  goto done;

cancelled:
  res = 0;
done:
  if (zinit) deflateEnd(&zs);
  if (in >= 0) CSO_CLOSE(in);
  if (out >= 0) CSO_CLOSE(out);
  if (res <= 0)
    CSO_REMOVE(dst);
  free(rbuf); free(wbuf); free(cbuf); free(index);
  return res;
}

int csoDecompress(const char *src, const char *dst, CsoProgress cb, void *user) {
  int res = 0;
  CsoFd in = -1, out = -1;
  uint8_t *ibuf = NULL, *obuf = NULL, *bbuf = NULL, *idx_raw = NULL;
  z_stream zs;
  int zinit = 0;

  in = CSO_OPEN_R(src);
  if (in < 0)
    return CSO_ERR_IO;

  uint8_t header[24];
  if (readFull(in, header, 24) != 24 || memcmp(header, "CISO", 4) != 0) {
    CSO_CLOSE(in);
    return CSO_ERR_FORMAT;
  }

  uint64_t total = (uint64_t)get32(header + 8) | ((uint64_t)get32(header + 12) << 32);
  uint32_t bsize = get32(header + 16);
  int shift = header[21];
  if (bsize < 512 || bsize > 65536 || (bsize & (bsize - 1)) || total == 0 || shift > 8) {
    CSO_CLOSE(in);
    return CSO_ERR_FORMAT;
  }

  uint32_t blocks = (uint32_t)((total + bsize - 1) / bsize);
  idx_raw = malloc((size_t)(blocks + 1) * 4);
  obuf = malloc(IO_CHUNK + bsize);
  bbuf = malloc(bsize * 2 + 64);
  ibuf = malloc(IO_CHUNK);
  if (!idx_raw || !obuf || !bbuf || !ibuf) { res = CSO_ERR_MEM; goto done; }

  if (readFull(in, idx_raw, (blocks + 1) * 4) != (int)((blocks + 1) * 4)) { res = CSO_ERR_FORMAT; goto done; }

  out = CSO_OPEN_W(dst);
  if (out < 0) { res = CSO_ERR_IO; goto done; }

  memset(&zs, 0, sizeof(zs));
  if (inflateInit2(&zs, -15) != Z_OK) { res = CSO_ERR_MEM; goto done; }
  zinit = 1;

  // Sequential buffered reader over the data area
  uint64_t file_pos = 24 + (uint64_t)(blocks + 1) * 4;
  int ilen = 0, ioff = 0; // bytes available in ibuf / consumed
  uint64_t buf_pos = file_pos; // file offset of ibuf[ioff]

  int olen = 0;
  uint64_t written = 0;

  for (uint32_t b = 0; b < blocks; b++) {
    uint32_t e0 = get32(idx_raw + b * 4), e1 = get32(idx_raw + (b + 1) * 4);
    int plain = (e0 & 0x80000000u) != 0;
    uint64_t off = (uint64_t)(e0 & 0x7FFFFFFFu) << shift;
    uint64_t end = (uint64_t)(e1 & 0x7FFFFFFFu) << shift;
    uint32_t len = plain ? bsize : (uint32_t)(end - off);
    if (end < off || len > bsize * 2 + 64) { res = CSO_ERR_FORMAT; goto done; }

    // Skip forward to off (blocks are sequential, only padding may be skipped)
    while (buf_pos < off) {
      uint64_t skip = off - buf_pos;
      int avail = ilen - ioff;
      if (avail == 0) {
        ilen = readFull(in, ibuf, IO_CHUNK); ioff = 0;
        if (ilen <= 0) { res = CSO_ERR_FORMAT; goto done; }
        avail = ilen;
      }
      int n = skip > (uint64_t)avail ? avail : (int)skip;
      ioff += n; buf_pos += n;
    }
    if (buf_pos != off) { res = CSO_ERR_FORMAT; goto done; }

    // Read len bytes into bbuf
    uint32_t have = 0;
    while (have < len) {
      int avail = ilen - ioff;
      if (avail == 0) {
        ilen = readFull(in, ibuf, IO_CHUNK); ioff = 0;
        if (ilen <= 0) { res = CSO_ERR_FORMAT; goto done; }
        avail = ilen;
      }
      int n = (len - have) > (uint32_t)avail ? avail : (int)(len - have);
      memcpy(bbuf + have, ibuf + ioff, n);
      ioff += n; buf_pos += n; have += n;
    }

    uint8_t *dest = obuf + olen;
    if (plain) {
      memcpy(dest, bbuf, bsize);
    } else {
      inflateReset(&zs);
      zs.next_in = bbuf;
      zs.avail_in = len;
      zs.next_out = dest;
      zs.avail_out = bsize;
      int zr = inflate(&zs, Z_FINISH);
      if ((zr != Z_STREAM_END && zr != Z_BUF_ERROR) || zs.total_out != bsize) { res = CSO_ERR_FORMAT; goto done; }
    }

    int outlen = bsize;
    if (b == blocks - 1) {
      uint64_t rest = total - (uint64_t)b * bsize;
      if (rest < bsize) outlen = (int)rest;
    }
    olen += outlen;
    written += outlen;

    if (olen >= IO_CHUNK) {
      if (writeFull(out, obuf, olen) < 0) { res = CSO_ERR_IO; goto done; }
      olen = 0;
      if (cb && cb(written, total, user)) { res = 0; goto done; }
    }
  }

  if (olen > 0 && writeFull(out, obuf, olen) < 0) { res = CSO_ERR_IO; goto done; }
  if (cb) cb(total, total, user);
  res = 1;

done:
  if (zinit) inflateEnd(&zs);
  if (in >= 0) CSO_CLOSE(in);
  if (out >= 0) CSO_CLOSE(out);
  if (res <= 0 && out >= 0) CSO_REMOVE(dst);
  free(idx_raw); free(obuf); free(bbuf); free(ibuf);
  return res;
}
