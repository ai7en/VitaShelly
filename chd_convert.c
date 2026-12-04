/*
  VitaShelly
  CHD (CD-ROM) -> BIN/CUE extraction using libchdr.
  GPLv3, see LICENSE.

  Output follows what "chdman extractcd" produces: one BIN with the data of all tracks
  one after another (padding frames of the CHD skipped, audio converted to little endian)
  and a CUE sheet describing the tracks.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libchdr/include/libchdr/chd.h"
#include "libchdr/include/libchdr/cdrom.h"
#include "chd_convert.h"

#define MAX_TRACKS CD_MAX_TRACKS
#define OUT_BUF (1024 * 1024)

typedef struct {
  int type;        // CD_TRACK_*
  int frames;      // frames stored in the CHD for this track (including stored pregap)
  int pregap;
  int pregap_in_data;
  int postgap;
  int datasize;    // bytes written per frame
  int audio;
  const char *cue_mode;
  int pad_frames;  // padding frames following the track in the CHD
} TrackInfo;

typedef struct {
  const char *name;
  int type;
  int size;
  const char *cue;
} TypeInfo;

static const TypeInfo types[] = {
  { "MODE1",          CD_TRACK_MODE1,          2048, "MODE1/2048" },
  { "MODE1_RAW",      CD_TRACK_MODE1_RAW,      2352, "MODE1/2352" },
  { "MODE2",          CD_TRACK_MODE2,          2336, "MODE2/2336" },
  { "MODE2_FORM1",    CD_TRACK_MODE2_FORM1,    2048, "MODE2/2048" },
  { "MODE2_FORM2",    CD_TRACK_MODE2_FORM2,    2324, "MODE2/2324" },
  { "MODE2_FORM_MIX", CD_TRACK_MODE2_FORM_MIX, 2336, "MODE2/2336" },
  { "MODE2_RAW",      CD_TRACK_MODE2_RAW,      2352, "MODE2/2352" },
  { "AUDIO",          CD_TRACK_AUDIO,          2352, "AUDIO" },
};

static const TypeInfo *findType(const char *name) {
  for (unsigned i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
    if (strcmp(types[i].name, name) == 0)
      return &types[i];
  }
  return NULL;
}

// Reads the track list from the metadata. Returns number of tracks or negative error.
static int readTracks(chd_file *chd, TrackInfo *tracks) {
  int count = 0;

  for (int i = 0; i < MAX_TRACKS; i++) {
    char meta[512];
    uint32_t len = 0;
    int trk = 0, frames = 0, pregap = 0, postgap = 0;
    char type[32] = "", sub[32] = "", pgtype[32] = "", pgsub[32] = "";

    chd_error err = chd_get_metadata(chd, CDROM_TRACK_METADATA2_TAG, i, meta, sizeof(meta) - 1, &len, NULL, NULL);
    if (err == CHDERR_NONE) {
      meta[len < sizeof(meta) - 1 ? len : sizeof(meta) - 1] = '\0';
      if (sscanf(meta, CDROM_TRACK_METADATA2_FORMAT, &trk, type, sub, &frames, &pregap, pgtype, pgsub, &postgap) != 8)
        return CHDCONV_ERR_FORMAT;
    } else {
      err = chd_get_metadata(chd, CDROM_TRACK_METADATA_TAG, i, meta, sizeof(meta) - 1, &len, NULL, NULL);
      if (err != CHDERR_NONE)
        break;
      meta[len < sizeof(meta) - 1 ? len : sizeof(meta) - 1] = '\0';
      if (sscanf(meta, CDROM_TRACK_METADATA_FORMAT, &trk, type, sub, &frames) != 4)
        return CHDCONV_ERR_FORMAT;
      pregap = postgap = 0;
      pgtype[0] = '\0';
    }

    if (trk != i + 1 || frames <= 0)
      return CHDCONV_ERR_FORMAT;

    const TypeInfo *ti = findType(type);
    if (!ti)
      return CHDCONV_ERR_FORMAT;

    TrackInfo *t = &tracks[count++];
    memset(t, 0, sizeof(*t));
    t->type = ti->type;
    t->datasize = ti->size;
    t->audio = (ti->type == CD_TRACK_AUDIO);
    t->cue_mode = ti->cue;
    t->frames = frames;
    t->pregap = pregap;
    t->pregap_in_data = (pregap > 0 && pgtype[0] == 'V');
    t->postgap = postgap;
    t->pad_frames = ((frames + CD_TRACK_PADDING - 1) / CD_TRACK_PADDING) * CD_TRACK_PADDING - frames;
  }

  return count > 0 ? count : CHDCONV_ERR_FORMAT;
}

static chd_file *openCd(const char *path, TrackInfo *tracks, int *ntracks) {
  chd_file *chd = NULL;
  if (chd_open(path, CHD_OPEN_READ, NULL, &chd) != CHDERR_NONE)
    return NULL;

  const chd_header *h = chd_get_header(chd);
  if (!h || h->unitbytes != CD_FRAME_SIZE || h->hunkbytes % CD_FRAME_SIZE != 0) {
    chd_close(chd);
    return NULL;
  }

  int n = readTracks(chd, tracks);
  if (n <= 0) {
    chd_close(chd);
    return NULL;
  }

  *ntracks = n;
  return chd;
}

int64_t chdCdFrames(const char *chd_path) {
  TrackInfo tracks[MAX_TRACKS];
  int n = 0;
  chd_file *chd = openCd(chd_path, tracks, &n);
  if (!chd)
    return CHDCONV_ERR_FORMAT;

  int64_t total = 0;
  for (int i = 0; i < n; i++)
    total += tracks[i].frames;

  chd_close(chd);
  return total;
}

static void msf(char *out, int frame) {
  sprintf(out, "%02d:%02d:%02d", frame / (60 * 75), (frame / 75) % 60, frame % 75);
}

int chdToBinCue(const char *chd_path, const char *bin_path, const char *cue_path,
                const char *bin_name, ChdProgress cb, void *user) {
  TrackInfo tracks[MAX_TRACKS];
  int n = 0;
  int res = CHDCONV_OK;
  FILE *bin = NULL, *cue = NULL;
  uint8_t *hunk = NULL, *outbuf = NULL;
  int outlen = 0;

  chd_file *chd = openCd(chd_path, tracks, &n);
  if (!chd)
    return CHDCONV_ERR_FORMAT;

  const chd_header *h = chd_get_header(chd);
  uint32_t fph = h->hunkbytes / CD_FRAME_SIZE;

  hunk = malloc(h->hunkbytes);
  outbuf = malloc(OUT_BUF + CD_MAX_SECTOR_DATA);
  if (!hunk || !outbuf) {
    res = CHDCONV_ERR_MEM;
    goto done;
  }

  bin = fopen(bin_path, "wb");
  cue = fopen(cue_path, "wb");
  if (!bin || !cue) {
    res = CHDCONV_ERR_WRITE;
    goto done;
  }

  uint64_t total = 0;
  for (int i = 0; i < n; i++)
    total += tracks[i].frames;

  fprintf(cue, "FILE \"%s\" BINARY\r\n", bin_name);

  uint32_t chd_frame = 0;      // running frame index in the CHD
  uint32_t out_frame = 0;      // running frame index in the BIN
  uint64_t done = 0;
  int64_t cur_hunk = -1;

  for (int t = 0; t < n; t++) {
    TrackInfo *tr = &tracks[t];
    char pos[16], pos2[16];

    fprintf(cue, "  TRACK %02d %s\r\n", t + 1, tr->cue_mode);

    if (tr->pregap > 0 && tr->pregap_in_data) {
      msf(pos, out_frame);
      msf(pos2, out_frame + tr->pregap);
      fprintf(cue, "    INDEX 00 %s\r\n    INDEX 01 %s\r\n", pos, pos2);
    } else if (tr->pregap > 0) {
      msf(pos, tr->pregap);
      msf(pos2, out_frame);
      fprintf(cue, "    PREGAP %s\r\n    INDEX 01 %s\r\n", pos, pos2);
    } else {
      msf(pos, out_frame);
      fprintf(cue, "    INDEX 01 %s\r\n", pos);
    }
    if (tr->postgap > 0) {
      msf(pos, tr->postgap);
      fprintf(cue, "    POSTGAP %s\r\n", pos);
    }

    for (int f = 0; f < tr->frames; f++, chd_frame++) {
      uint32_t hn = chd_frame / fph;
      if ((int64_t)hn != cur_hunk) {
        if (chd_read(chd, hn, hunk) != CHDERR_NONE) {
          res = CHDCONV_ERR_READ;
          goto done;
        }
        cur_hunk = hn;
      }

      const uint8_t *src = hunk + (chd_frame % fph) * CD_FRAME_SIZE;
      uint8_t *dst = outbuf + outlen;
      memcpy(dst, src, tr->datasize);
      if (tr->audio) {
        // CHD stores CD audio big endian, BIN files are little endian
        for (int k = 0; k + 1 < tr->datasize; k += 2) {
          uint8_t a = dst[k];
          dst[k] = dst[k + 1];
          dst[k + 1] = a;
        }
      }
      outlen += tr->datasize;
      out_frame++;
      done++;

      if (outlen >= OUT_BUF) {
        if (fwrite(outbuf, 1, outlen, bin) != (size_t)outlen) {
          res = CHDCONV_ERR_WRITE;
          goto done;
        }
        outlen = 0;
        if (cb && cb(done, total, user)) {
          res = CHDCONV_CANCELLED;
          goto done;
        }
      }
    }

    chd_frame += tr->pad_frames; // padding frames are not part of the disc
  }

  if (outlen > 0 && fwrite(outbuf, 1, outlen, bin) != (size_t)outlen) {
    res = CHDCONV_ERR_WRITE;
    goto done;
  }
  if (cb)
    cb(total, total, user);

done:
  if (bin && fclose(bin) != 0 && res == CHDCONV_OK)
    res = CHDCONV_ERR_WRITE;
  if (cue && fclose(cue) != 0 && res == CHDCONV_OK)
    res = CHDCONV_ERR_WRITE;
  if (res != CHDCONV_OK) {
    remove(bin_path);
    remove(cue_path);
  }
  free(hunk);
  free(outbuf);
  chd_close(chd);
  return res;
}
