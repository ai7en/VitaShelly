/*
  VitaShelly
  Preview windows on the right: image preview and info cards (game folders, VPK/PBP packages,
  .sfo files, text files, ZIP archives).
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "browser.h"
#include "file.h"
#include "utils.h"
#include "glass.h"
#include "message_dialog.h"
#include "vitashell_config.h"
#include "preview.h"
#include "logger.h"
#include "sfo.h"
#include "disc.h"

#include <setjmp.h>
#include <zlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <jpeglib.h>
#include <vita2d.h>
#include <strings.h>

#define PREVIEW_DELAY_US (350 * 1000)
#define PREVIEW_MAX_ICON (2 * 1024 * 1024)

// Textures may still be used by the GPU for a couple of frames after the last draw, so they
// are released a few frames later instead of right away.
#define TRASH_SIZE 8
static struct { vita2d_texture *tex; int age; } trash[TRASH_SIZE];

static void deferredFree(vita2d_texture *t) {
  int i;
  for (i = 0; i < TRASH_SIZE; i++) {
    if (!trash[i].tex) {
      trash[i].tex = t;
      trash[i].age = 0;
      return;
    }
  }
  vita2d_wait_rendering_done(); // trash full (rapid scrolling): safe point is not available, be careful
  vita2d_free_texture(t);
}

static void trashTick(void) {
  int i;
  for (i = 0; i < TRASH_SIZE; i++) {
    if (trash[i].tex && ++trash[i].age > 4) {
      vita2d_free_texture(trash[i].tex);
      trash[i].tex = NULL;
    }
  }
}


/* ---------------- info cards ---------------- */

enum { CARD_NONE = 0, CARD_GAME, CARD_LIST };

#define CARD_MAX_LINES 12
#define CARD_LINE_LEN 80

typedef struct {
  int kind;
  char head[96];                       // title / heading
  char lines[CARD_MAX_LINES][CARD_LINE_LEN];
  int nlines;
  vita2d_texture *icon;
} Card;

static Card card;
static char card_key[MAX_PATH_LENGTH];
static uint64_t card_since = 0;
static int card_loaded = 0;

static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }

static void cardAdd(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void cardAdd(const char *fmt, ...) {
  if (card.nlines >= CARD_MAX_LINES)
    return;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(card.lines[card.nlines++], CARD_LINE_LEN, fmt, ap);
  va_end(ap);
}

static void cardClear(void) {
  if (card.icon)
    deferredFree(card.icon);
  memset(&card, 0, sizeof(card));
}

// Result of looking into a ZIP/VPK without extracting everything
typedef struct {
  int ok;
  uint32_t count;
  uint64_t unpacked, packed;
  char top[8][48];  // first top-level names
  int ntop;
} ZipInfo;

// Reads the central directory, fills `info`, and extracts up to n wanted entries (case-insensitive
// names, max PREVIEW_MAX_ICON each). No streaming through the package: a few seeks only.
static void zipLook(const char *path, const char **wanted, void **outs, int *sizes, int n, ZipInfo *info) {
  memset(info, 0, sizeof(*info));
  int k;
  for (k = 0; k < n; k++) {
    outs[k] = NULL;
    sizes[k] = 0;
  }

  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return;

  uint8_t *cd = NULL;
  int64_t fsize = sceIoLseek(fd, 0, SCE_SEEK_END);
  if (fsize < 22)
    goto END;

  uint8_t tail[65557 + 22];
  int64_t tail_len = fsize < (int64_t)sizeof(tail) ? fsize : (int64_t)sizeof(tail);
  sceIoLseek(fd, fsize - tail_len, SCE_SEEK_SET);
  if (sceIoRead(fd, tail, tail_len) != tail_len)
    goto END;

  int64_t i;
  for (i = tail_len - 22; i >= 0; i--)
    if (rd32(tail + i) == 0x06054b50)
      break;
  if (i < 0)
    goto END;

  uint32_t cd_size = rd32(tail + i + 12), cd_off = rd32(tail + i + 16);
  if (cd_off == 0xFFFFFFFFu || cd_size == 0 || cd_size > 16 * 1024 * 1024)
    goto END; // zip64 or implausible

  cd = malloc(cd_size);
  if (!cd)
    goto END;
  sceIoLseek(fd, cd_off, SCE_SEEK_SET);
  if (sceIoRead(fd, cd, cd_size) != (int)cd_size)
    goto END;

  info->ok = 1;

  uint32_t pos = 0;
  while (pos + 46 <= cd_size && rd32(cd + pos) == 0x02014b50) {
    uint16_t method = rd16(cd + pos + 10);
    uint32_t csize = rd32(cd + pos + 20), usize = rd32(cd + pos + 24);
    uint16_t nlen = rd16(cd + pos + 28), elen = rd16(cd + pos + 30), clen = rd16(cd + pos + 32);
    uint32_t loff = rd32(cd + pos + 42);
    const char *name = (const char *)cd + pos + 46;

    if (pos + 46 + nlen > cd_size)
      break;

    info->count++;
    info->unpacked += usize;
    info->packed += csize;

    // distinct top-level names (first 8)
    {
      char first[48];
      int len = 0;
      while (len < nlen && len < 47 && name[len] != '/')
        first[len] = name[len], len++;
      first[len] = '\0';
      int is_dir_top = len < nlen; // had a slash
      if (len > 0 && info->ntop < 8) {
        int dup = 0, t;
        for (t = 0; t < info->ntop; t++)
          if (strncmp(info->top[t], first, len) == 0 && (info->top[t][len] == '\0' || info->top[t][len] == '/'))
            dup = 1;
        if (!dup)
          snprintf(info->top[info->ntop++], 48, "%s%s", first, is_dir_top ? "/" : "");
      }
    }

    for (k = 0; k < n; k++) {
      if (outs[k] || nlen != strlen(wanted[k]) || strncasecmp(name, wanted[k], nlen) != 0)
        continue;
      if (usize == 0 || usize > PREVIEW_MAX_ICON || csize > PREVIEW_MAX_ICON || (method != 0 && method != 8))
        continue;

      uint8_t lh[30];
      sceIoLseek(fd, loff, SCE_SEEK_SET);
      if (sceIoRead(fd, lh, 30) != 30 || rd32(lh) != 0x04034b50)
        continue;
      sceIoLseek(fd, (int64_t)loff + 30 + rd16(lh + 26) + rd16(lh + 28), SCE_SEEK_SET);

      uint8_t *comp = malloc(csize);
      uint8_t *out = malloc(usize + 1);
      int good = 0;
      if (comp && out && sceIoRead(fd, comp, csize) == (int)csize) {
        if (method == 0) {
          memcpy(out, comp, usize < csize ? usize : csize);
          good = 1;
        } else {
          z_stream z;
          memset(&z, 0, sizeof(z));
          if (inflateInit2(&z, -15) == Z_OK) {
            z.next_in = comp;
            z.avail_in = csize;
            z.next_out = out;
            z.avail_out = usize;
            good = inflate(&z, Z_FINISH) == Z_STREAM_END;
            inflateEnd(&z);
          }
        }
      }
      free(comp);
      if (good) {
        out[usize] = 0;
        outs[k] = out;
        sizes[k] = usize;
      } else {
        free(out);
      }
    }

    pos += 46 + nlen + elen + clen;
  }

END:
  free(cd);
  sceIoClose(fd);
}

// Section `index` of an EBOOT.PBP (0 = PARAM.SFO, 1 = ICON0.PNG); returns malloc'ed data
static void *pbpSection(const char *pbp, int index, int *size) {
  SceUID fd = sceIoOpen(pbp, SCE_O_RDONLY, 0);
  if (fd < 0)
    return NULL;

  void *buf = NULL;
  uint32_t hdr[10];
  if (sceIoRead(fd, hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == 0x50425000) {
    uint32_t start = hdr[2 + index];
    uint32_t end = (index < 7) ? hdr[3 + index] : 0;
    if (end > start && end - start <= PREVIEW_MAX_ICON) {
      buf = malloc(end - start + 1);
      sceIoLseek(fd, start, SCE_SEEK_SET);
      if (buf && sceIoRead(fd, buf, end - start) == (int)(end - start)) {
        ((char *)buf)[end - start] = 0;
        *size = end - start;
      } else {
        free(buf);
        buf = NULL;
      }
    }
  }
  sceIoClose(fd);
  return buf;
}

static const char *categoryName(const char *c) {
  if (!strcmp(c, "gd") || !strcmp(c, "gda")) return "Game / app";
  if (!strcmp(c, "gdc") || !strcmp(c, "gdd")) return "Game (cartridge)";
  if (!strcmp(c, "gp")) return "Patch";
  if (!strcmp(c, "gdb")) return "Game (PS Mobile)";
  if (!strcmp(c, "ac")) return "Add-on";
  if (!strcmp(c, "ME")) return "PSP game";
  if (!strcmp(c, "EG")) return "PS1 game";
  if (!strcmp(c, "MG")) return "PSP save";
  return c;
}

// Validates and copies an SFO into a zero-padded buffer so the (unchecked) SFO helpers cannot read out of bounds
static void *safeSfoCopy(const void *src, int size) {
  if (!src || size < (int)sizeof(SfoHeader) || size > 256 * 1024)
    return NULL;
  const SfoHeader *h = src;
  if (h->magic != SFO_MAGIC || h->count > 64 || h->keyofs >= (uint32_t)size || h->valofs >= (uint32_t)size ||
      sizeof(SfoHeader) + h->count * sizeof(SfoEntry) > (size_t)size)
    return NULL;
  const SfoEntry *e = (const SfoEntry *)((const uint8_t *)src + sizeof(SfoHeader));
  uint32_t i;
  for (i = 0; i < h->count; i++)
    if (h->keyofs + e[i].nameofs >= (uint32_t)size || h->valofs + e[i].dataofs >= (uint32_t)size)
      return NULL;
  uint8_t *copy = calloc(1, size + 64);
  if (copy)
    memcpy(copy, src, size);
  return copy;
}

static void gameCardFromSfo(const void *sfo_raw, int sfo_size, vita2d_texture *icon_tex) {
  void *sfo = safeSfoCopy(sfo_raw, sfo_size);
  if (!sfo) {
    if (icon_tex) {
      card.kind = CARD_GAME;
      card.icon = icon_tex;
    }
    return;
  }

  char title[96] = "", id[32] = "", ver[16] = "", cat[16] = "", sysver[16] = "";
  getSfoString((void *)sfo, "TITLE", title, sizeof(title));
  if (getSfoString((void *)sfo, "TITLE_ID", id, sizeof(id)) < 0)
    getSfoString((void *)sfo, "DISC_ID", id, sizeof(id));
  if (getSfoString((void *)sfo, "APP_VER", ver, sizeof(ver)) < 0)
    getSfoString((void *)sfo, "DISC_VERSION", ver, sizeof(ver));
  getSfoString((void *)sfo, "CATEGORY", cat, sizeof(cat));
  getSfoString((void *)sfo, "PSP_SYSTEM_VER", sysver, sizeof(sysver));

  card.kind = CARD_GAME;
  snprintf(card.head, sizeof(card.head), "%s", title[0] ? title : "(no title)");
  if (id[0]) cardAdd("ID: %s", id);
  if (ver[0]) cardAdd("Version: %s", ver);
  if (cat[0]) cardAdd("Type: %s", categoryName(cat));
  if (sysver[0]) cardAdd("Needs PSP firmware %s", sysver);
  card.icon = icon_tex;
  free(sfo);
}

static vita2d_texture *pngFromBuffer(void *data, int size) {
  return (data && size > 0) ? vita2d_load_PNG_buffer(data) : NULL;
}

static void cardSizeLine(const char *label, uint64_t size) {
  char s[20];
  getSizeString(s, size);
  cardAdd("%s %s", label, s);
}

static void cardGameFolder(const char *dir) {
  char p[MAX_PATH_LENGTH];
  void *sfo = NULL, *icon = NULL;
  int sfo_size = 0, icon_size = 0;

  snprintf(p, sizeof(p), "%s/sce_sys/param.sfo", dir);
  SceIoStat st;
  if (sceIoGetstat(p, &st) >= 0 && st.st_size > 0 && st.st_size <= 256 * 1024)
    sfo_size = allocateReadFile(p, &sfo);

  snprintf(p, sizeof(p), "%s/sce_sys/icon0.png", dir);
  if (sceIoGetstat(p, &st) >= 0 && st.st_size > 0 && st.st_size <= PREVIEW_MAX_ICON)
    icon_size = allocateReadFile(p, &icon);

  if (!sfo) {
    // PSP / PS1 folder: take everything from EBOOT.PBP
    snprintf(p, sizeof(p), "%s/EBOOT.PBP", dir);
    if (checkFileExist(p)) {
      sfo = pbpSection(p, 0, &sfo_size);
      if (!icon)
        icon = pbpSection(p, 1, &icon_size);
    }
  }

  if (sfo || icon)
    gameCardFromSfo(sfo, sfo_size, pngFromBuffer(icon, icon_size));

  free(sfo);
  free(icon);
}

static void cardPbpFile(const char *path) {
  int sfo_size = 0, icon_size = 0;
  void *sfo = pbpSection(path, 0, &sfo_size);
  void *icon = pbpSection(path, 1, &icon_size);
  if (sfo)
    gameCardFromSfo(sfo, sfo_size, pngFromBuffer(icon, icon_size));
  free(sfo);
  free(icon);
}

static void cardZip(const char *path, int is_vpk) {
  const char *want[2] = { "sce_sys/param.sfo", "sce_sys/icon0.png" };
  void *outs[2];
  int sizes[2];
  ZipInfo zi;
  zipLook(path, want, outs, sizes, 2, &zi);

  if (is_vpk && outs[0]) {
    gameCardFromSfo(outs[0], sizes[0], pngFromBuffer(outs[1], sizes[1]));
    if (zi.ok) {
      cardAdd("%u files", zi.count);
      cardSizeLine("Unpacked:", zi.unpacked);
    }
  } else if (zi.ok) {
    card.kind = CARD_LIST;
    snprintf(card.head, sizeof(card.head), "%s", is_vpk ? "VPK package" : "ZIP archive");
    cardAdd("%u files", zi.count);
    cardSizeLine("Unpacked:", zi.unpacked);
    if (zi.unpacked > 0)
      cardAdd("Ratio: %d%%", (int)(zi.packed * 100 / zi.unpacked));
    int t;
    for (t = 0; t < zi.ntop; t++)
      cardAdd("  %s", zi.top[t]);
  }

  free(outs[0]);
  free(outs[1]);
}

static void cardDisc(const char *path) {
  DiscInfo di;
  discInfo(path, &di);
  if (di.format[0] == '\0')
    return;

  card.kind = CARD_GAME;
  card.icon = pngFromBuffer(di.icon, di.icon_size);
  free(di.icon);

  if (!di.ok) {
    snprintf(card.head, sizeof(card.head), "%s image", di.format);
    cardAdd("No ISO9660 filesystem found");
    cardAdd("(audio CD, unusual layout or damaged)");
    return;
  }

  snprintf(card.head, sizeof(card.head), "%s", di.title[0] ? di.title : (di.label[0] ? di.label : "(no label)"));
  cardAdd("%s  -  %s", di.platform, di.format);
  if (di.id[0]) cardAdd("ID: %s", di.id);
  if (di.region[0]) cardAdd("Region: %s", di.region);
  if (di.version[0]) cardAdd("Version: %s", di.version);
  if (di.firmware[0]) cardAdd("Needs PSP firmware %s", di.firmware);
  if (di.label[0] && di.title[0]) cardAdd("Label: %s", di.label);
  if (di.unpacked != di.size && di.unpacked > 0)
    cardAdd("Ratio: %d%% of %s", (int)(di.size * 100 / di.unpacked), "original");
}

static void cardSfoFile(const char *path) {
  void *buf = NULL;
  SceIoStat st;
  if (sceIoGetstat(path, &st) < 0 || st.st_size <= 0 || st.st_size > 256 * 1024)
    return;
  int size = allocateReadFile(path, &buf);
  if (size < (int)sizeof(SfoHeader)) {
    free(buf);
    return;
  }

  void *safe = safeSfoCopy(buf, size);
  free(buf);
  if (!safe)
    return;
  buf = safe;

  SfoHeader *h = (SfoHeader *)buf;

  card.kind = CARD_LIST;
  snprintf(card.head, sizeof(card.head), "PARAM.SFO");

  SfoEntry *e = (SfoEntry *)((uint8_t *)buf + sizeof(SfoHeader));
  uint32_t i;
  for (i = 0; i < h->count && card.nlines < CARD_MAX_LINES; i++) {
    if ((uint8_t *)(e + i + 1) > (uint8_t *)buf + size)
      break;
    const char *key = (const char *)buf + h->keyofs + e[i].nameofs;
    const uint8_t *val = (const uint8_t *)buf + h->valofs + e[i].dataofs;
    if (key >= (const char *)buf + size || val >= (const uint8_t *)buf + size)
      continue;
    if (e[i].type == PSF_TYPE_STR)
      cardAdd("%s = %.50s", key, (const char *)val);
    else if (e[i].type == PSF_TYPE_VAL)
      cardAdd("%s = 0x%X", key, (unsigned)rd32(val));
  }

  free(buf);
}

static int isTextExt(const char *name) {
  static const char *exts[] = { ".txt", ".log", ".ini", ".cfg", ".conf", ".md", ".json", ".xml", ".lua",
                                ".c", ".h", ".cpp", ".py", ".sh", ".yml", ".yaml", ".csv", ".html", ".css",
                                ".js", ".toml", ".cmake", ".nfo", ".diz", NULL };
  const char *e = strrchr(name, '.');
  if (!e)
    return 0;
  int i;
  for (i = 0; exts[i]; i++)
    if (!strcasecmp(e, exts[i]))
      return 1;
  return 0;
}

static void cardText(const char *path) {
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return;

  char buf[2049];
  int n = sceIoRead(fd, buf, 2048);
  sceIoClose(fd);
  if (n <= 0)
    return;
  buf[n] = 0;

  int i;
  for (i = 0; i < n && i < 512; i++) {
    if (buf[i] == 0) {
      card.kind = CARD_LIST;
      snprintf(card.head, sizeof(card.head), "Binary file");
      return;
    }
  }

  card.kind = CARD_LIST;
  snprintf(card.head, sizeof(card.head), "Text");

  char *p = buf;
  while (*p && card.nlines < CARD_MAX_LINES) {
    char *nl = strchr(p, '\n');
    if (nl)
      *nl = 0;
    char line[CARD_LINE_LEN];
    int len = 0;
    for (; *p && len < 56; p++) {
      if (*p == '\r')
        continue;
      line[len++] = (*p == '\t') ? ' ' : *p;
    }
    line[len] = 0;
    cardAdd("%s", line);
    if (!nl)
      break;
    p = nl + 1;
  }
}

static void buildCard(const char *path, FileListEntry *e) {
  const char *ext = strrchr(e->name, '.');

  if (e->is_folder) {
    cardGameFolder(path);
  } else if (ext && !strcasecmp(ext, ".vpk")) {
    cardZip(path, 1);
  } else if (ext && !strcasecmp(ext, ".zip")) {
    cardZip(path, 0);
  } else if (ext && !strcasecmp(ext, ".pbp")) {
    cardPbpFile(path);
  } else if (ext && !strcasecmp(ext, ".sfo")) {
    cardSfoFile(path);
  } else if (ext && (!strcasecmp(ext, ".iso") || !strcasecmp(ext, ".cso") || !strcasecmp(ext, ".bin") ||
                     !strcasecmp(ext, ".img"))) {
    cardDisc(path);
  } else if (isTextExt(e->name)) {
    cardText(path);
  }

  SceIoStat st;
  if (!e->is_folder && card.kind != CARD_NONE && sceIoGetstat(path, &st) >= 0)
    cardSizeLine("File:", st.st_size);
}

static int wantsCard(FileListEntry *e) {
  if (!e || strcmp(e->name, DIR_UP) == 0)
    return 0;
  if (e->is_folder)
    return 1;
  const char *ext = strrchr(e->name, '.');
  if (!ext)
    return 0;
  return !strcasecmp(ext, ".vpk") || !strcasecmp(ext, ".zip") || !strcasecmp(ext, ".pbp") ||
         !strcasecmp(ext, ".sfo") || !strcasecmp(ext, ".iso") || !strcasecmp(ext, ".cso") ||
         !strcasecmp(ext, ".bin") || !strcasecmp(ext, ".img") || isTextExt(e->name);
}

static void clipText(float x, float y, float w, uint32_t color, const char *text) {
  vita2d_set_clip_rectangle(x, y, x + w, y + 24.0f);
  pgf_draw_text(x, y, color, text);
  vita2d_disable_clipping();
}

static void drawCardWindow(void) {
  FileListEntry *e = fileListGetNthEntry(&file_list, base_pos + rel_pos);

  if (!wantsCard(e)) {
    card_key[0] = '\0';
    cardClear();
    return;
  }

  char key[MAX_PATH_LENGTH];
  snprintf(key, sizeof(key), "%s%s", file_list.path, e->name);

  uint64_t now = sceKernelGetProcessTimeWide();
  if (strcmp(key, card_key) != 0) {
    strcpy(card_key, key);
    card_since = now;
    card_loaded = 0;
    cardClear();
    return;
  }

  if (!card_loaded && now - card_since >= PREVIEW_DELAY_US) {
    card_loaded = 1;
    char path[MAX_PATH_LENGTH];
    snprintf(path, sizeof(path), "%s", key);
    if (e->is_folder)
      removeEndSlash(path);
    buildCard(path, e);
  }

  if (card.kind == CARD_NONE)
    return;

  const float x = 560.0f, w = 380.0f;
  float y = 94.0f;

  if (card.kind == CARD_GAME) {
    float h = 160.0f + (card.nlines > 4 ? (card.nlines - 4) * 22.0f : 0.0f);
    drawGlassModalPanel(x, y, w, h, 22.0f);
    float ix = x + 16.0f, iy = y + 16.0f, isz = 128.0f;
    if (card.icon) {
      float tw = vita2d_texture_get_width(card.icon), th = vita2d_texture_get_height(card.icon);
      float sc = MIN(isz / tw, isz / th);
      vita2d_draw_texture_scale(card.icon, ix + (isz - tw * sc) / 2.0f, iy + (isz - th * sc) / 2.0f, sc, sc);
    }
    float tx = ix + isz + 16.0f, tw2 = w - (tx - x) - 14.0f;
    clipText(tx, iy, tw2, GLASS_TEXT_COLOR, card.head);
    int i;
    for (i = 0; i < card.nlines; i++)
      clipText(tx, iy + 30.0f + i * 22.0f, tw2, GLASS_TEXT_DIM_COLOR, card.lines[i]);
  } else {
    float h = 56.0f + card.nlines * 22.0f + 12.0f;
    drawGlassModalPanel(x, y, w, h, 22.0f);
    clipText(x + 16.0f, y + 12.0f, w - 32.0f, GLASS_TEXT_COLOR, card.head);
    int i;
    for (i = 0; i < card.nlines; i++)
      clipText(x + 16.0f, y + 40.0f + i * 22.0f, w - 32.0f, GLASS_TEXT_DIM_COLOR, card.lines[i]);
  }
}

/* ---------------- image preview window ---------------- */

#define IMG_BOX_W 396
#define IMG_BOX_H 240
#define IMG_MAX_JPEG (16 * 1024 * 1024)
#define IMG_MAX_PNG (8 * 1024 * 1024)
#define IMG_MAX_BMP (4 * 1024 * 1024)
#define IMG_MAX_PIXELS (4 * 1000 * 1000)

static int preview_hidden = 0;
static char img_key[MAX_PATH_LENGTH];
static uint64_t img_since = 0;
static int img_loaded = 0;
static vita2d_texture *img_tex = NULL;
static int img_w = 0, img_h = 0;
static const char *img_type = "";
static char img_size[20], img_date[32], img_name[MAX_NAME_LENGTH];
static int img_too_large = 0;

void togglePreviewHidden(void) {
  preview_hidden = !preview_hidden;
}

struct jerr {
  struct jpeg_error_mgr pub;
  jmp_buf jb;
};

static void jerrExit(j_common_ptr c) {
  longjmp(((struct jerr *)c->err)->jb, 1);
}

// Decodes a JPEG already scaled down (1/1..1/8) so large photos never fill the RAM
static vita2d_texture *decodeJpegScaled(const void *data, size_t size, int *w, int *h) {
  struct jpeg_decompress_struct cinfo;
  struct jerr jerr;
  vita2d_texture *tex = NULL;
  uint8_t *row = NULL;

  cinfo.err = jpeg_std_error(&jerr.pub);
  jerr.pub.error_exit = jerrExit;
  if (setjmp(jerr.jb)) {
    jpeg_destroy_decompress(&cinfo);
    free(row);
    if (tex)
      vita2d_free_texture(tex);
    return NULL;
  }

  jpeg_create_decompress(&cinfo);
  jpeg_mem_src(&cinfo, (const unsigned char *)data, size);
  jpeg_read_header(&cinfo, TRUE);

  *w = cinfo.image_width;
  *h = cinfo.image_height;

  int denom = 1;
  while (denom < 8 && ((int)cinfo.image_width / denom > IMG_BOX_W * 2 || (int)cinfo.image_height / denom > IMG_BOX_H * 2))
    denom *= 2;
  cinfo.scale_num = 1;
  cinfo.scale_denom = denom;
  cinfo.out_color_space = JCS_EXT_RGBA;

  jpeg_start_decompress(&cinfo);

  tex = vita2d_create_empty_texture(cinfo.output_width, cinfo.output_height);
  if (!tex)
    longjmp(jerr.jb, 1);

  uint8_t *dst = vita2d_texture_get_datap(tex);
  int stride = vita2d_texture_get_stride(tex);
  row = malloc(cinfo.output_width * 4);
  if (!row)
    longjmp(jerr.jb, 1);

  while (cinfo.output_scanline < cinfo.output_height) {
    uint8_t *p = row;
    jpeg_read_scanlines(&cinfo, &p, 1);
    memcpy(dst + (cinfo.output_scanline - 1) * stride, row, cinfo.output_width * 4);
  }

  jpeg_finish_decompress(&cinfo);
  jpeg_destroy_decompress(&cinfo);
  free(row);
  return tex;
}

static int imageTypeOf(const char *name) {
  const char *e = strrchr(name, '.');
  if (!e) return 0;
  if (!strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg")) return 1;
  if (!strcasecmp(e, ".png")) return 2;
  if (!strcasecmp(e, ".bmp")) return 3;
  return 0;
}

static void freeImage(void) {
  if (img_tex) {
    deferredFree(img_tex);
    img_tex = NULL;
  }
  img_w = img_h = 0;
  img_too_large = 0;
}

static void loadImage(const char *path, int type) {
  SceIoStat st;
  memset(&st, 0, sizeof(st));
  if (sceIoGetstat(path, &st) < 0)
    return;

  getSizeString(img_size, st.st_size);
  SceDateTime lt;
  convertUtcToLocalTime(&lt, &st.st_mtime);
  snprintf(img_date, sizeof(img_date), "%02d/%02d/%04d %02d:%02d", lt.day, lt.month, lt.year, lt.hour, lt.minute);

  if (type == 1) {
    img_type = "JPEG";
    vsLog("preview: JPEG %s %lld bytes", path, (long long)st.st_size);
    if (st.st_size > IMG_MAX_JPEG) {
      img_too_large = 1;
      return;
    }
    void *data = NULL;
    int n = allocateReadFile(path, &data);
    if (n > 0 && data)
      img_tex = decodeJpegScaled(data, n, &img_w, &img_h);
    free(data);
  } else if (type == 2) {
    img_type = "PNG";
    uint8_t hdr[24];
    int hdr_ok = 0;
    if (ReadFile(path, hdr, sizeof(hdr)) == (int)sizeof(hdr) && !memcmp(hdr + 1, "PNG", 3)) {
      img_w = (hdr[16] << 24) | (hdr[17] << 16) | (hdr[18] << 8) | hdr[19];
      img_h = (hdr[20] << 24) | (hdr[21] << 16) | (hdr[22] << 8) | hdr[23];
      hdr_ok = img_w > 0 && img_h > 0;
    }
    vsLog("preview: PNG %s %dx%d %lld bytes", path, img_w, img_h, (long long)st.st_size);
    if (!hdr_ok || st.st_size > IMG_MAX_PNG || (long long)img_w * img_h > IMG_MAX_PIXELS || img_w > 4096 || img_h > 4096) {
      img_too_large = 1;
      return;
    }
    img_tex = vita2d_load_PNG_file(path);
    vsLog("preview: PNG decoded %s", img_tex ? "ok" : "failed");
  } else if (type == 3) {
    img_type = "BMP";
    if (st.st_size > IMG_MAX_BMP) {
      img_too_large = 1;
      return;
    }
    img_tex = vita2d_load_BMP_file(path);
    if (img_tex) {
      img_w = vita2d_texture_get_width(img_tex);
      img_h = vita2d_texture_get_height(img_tex);
    }
  }
}

static void drawImageWindow(void) {
  FileListEntry *e = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  int type = (e && !e->is_folder) ? imageTypeOf(e->name) : 0;

  if (preview_hidden || !type || strcmp(e->name, DIR_UP) == 0) {
    img_key[0] = '\0';
    freeImage();
    return;
  }

  char key[MAX_PATH_LENGTH];
  snprintf(key, sizeof(key), "%s%s", file_list.path, e->name);

  uint64_t now = sceKernelGetProcessTimeWide();
  if (strcmp(key, img_key) != 0) {
    strcpy(img_key, key);
    img_since = now;
    img_loaded = 0;
    freeImage();
    return;
  }

  if (!img_loaded && now - img_since >= PREVIEW_DELAY_US) {
    img_loaded = 1;
    snprintf(img_name, sizeof(img_name), "%s", e->name);
    loadImage(key, type);
  }

  if (!img_loaded)
    return; // still waiting for the cursor to rest

  const float x = 520.0f, y = 94.0f, w = 420.0f, h = 368.0f;
  drawGlassModalPanel(x, y, w, h, 22.0f);

  // Image box
  drawRoundedRect(x + 12.0f, y + 12.0f, IMG_BOX_W, IMG_BOX_H, 12.0f, RGBA8(0, 0, 0, 90));
  if (img_tex) {
    float tw = vita2d_texture_get_width(img_tex), th = vita2d_texture_get_height(img_tex);
    float sc = MIN(IMG_BOX_W / tw, IMG_BOX_H / th);
    float dx = x + 12.0f + (IMG_BOX_W - tw * sc) / 2.0f;
    float dy = y + 12.0f + (IMG_BOX_H - th * sc) / 2.0f;
    vita2d_draw_texture_scale(img_tex, dx, dy, sc, sc);
  } else {
    const char *msg = img_too_large ? "Too large to preview" : "Cannot decode";
    pgf_draw_text(x + 12.0f + (IMG_BOX_W - pgf_text_width(msg)) / 2.0f, y + 12.0f + IMG_BOX_H / 2.0f - 10.0f, GLASS_TEXT_DIM_COLOR, msg);
  }

  vita2d_set_clip_rectangle(x + 14.0f, y + 264.0f, x + w - 14.0f, y + 288.0f);
  pgf_draw_text(x + 16.0f, y + 264.0f, GLASS_TEXT_COLOR, img_name);
  vita2d_disable_clipping();

  char line[96];
  if (img_w > 0 && img_h > 0)
    snprintf(line, sizeof(line), "%d x %d  -  %s", img_w, img_h, img_type);
  else
    snprintf(line, sizeof(line), "%s", img_type);
  pgf_draw_text(x + 16.0f, y + 292.0f, GLASS_TEXT_DIM_COLOR, line);

  snprintf(line, sizeof(line), "%s  -  %s", img_size, img_date);
  pgf_draw_text(x + 16.0f, y + 316.0f, GLASS_TEXT_DIM_COLOR, line);

  pgf_draw_text(x + 16.0f, y + 342.0f, GLASS_TEXT_DIM_COLOR, "Right: hide");
}

// Icon (PNG bytes, malloc'ed) of a .vpk/.zip (sce_sys/icon0.png) or .pbp (ICON0.PNG); NULL if none.
void *previewReadIcon(const char *path, int *size) {
  const char *dot = strrchr(path, '.');
  *size = 0;
  if (!dot)
    return NULL;

  if (strcasecmp(dot, ".pbp") == 0)
    return pbpSection(path, 1, size);

  if (strcasecmp(dot, ".vpk") == 0 || strcasecmp(dot, ".zip") == 0) {
    const char *want[1] = { "sce_sys/icon0.png" };
    void *outs[1];
    int sizes[1];
    ZipInfo zi;
    zipLook(path, want, outs, sizes, 1, &zi);
    if (outs[0])
      *size = sizes[0];
    return outs[0];
  }
  return NULL;
}

extern int dualVisible();

void drawCoverPreview(void) {
  if (dualVisible())
    return; // the second pane uses that space
  trashTick();
  if (!vitashell_config.show_preview || getDialogStep() != DIALOG_STEP_NONE || isInArchive())
    return;

  drawImageWindow();
  drawCardWindow();
}
