/*
  VitaShelly
  Cover preview: shows sce_sys/icon0.png of the focused folder or .vpk package.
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

#include <setjmp.h>
#include <zlib.h>
#include <stdio.h>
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

static char current_key[MAX_PATH_LENGTH];
static uint64_t key_since = 0;
static int loaded = 0;
static vita2d_texture *tex = NULL;

static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }

// Reads sce_sys/icon0.png straight from the ZIP central directory: a few seeks, no
// streaming through the (possibly huge) package like a generic archive reader would.
static void *iconFromVpk(const char *vpk, int *size) {
  SceUID fd = sceIoOpen(vpk, SCE_O_RDONLY, 0);
  if (fd < 0)
    return NULL;

  void *result = NULL;
  uint8_t *cd = NULL;
  uint8_t *comp = NULL;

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

  uint32_t pos = 0;
  while (pos + 46 <= cd_size && rd32(cd + pos) == 0x02014b50) {
    uint16_t method = rd16(cd + pos + 10);
    uint32_t csize = rd32(cd + pos + 20), usize = rd32(cd + pos + 24);
    uint16_t nlen = rd16(cd + pos + 28), elen = rd16(cd + pos + 30), clen = rd16(cd + pos + 32);
    uint32_t loff = rd32(cd + pos + 42);

    if (pos + 46 + nlen > cd_size)
      break;

    if (nlen == 17 && strncasecmp((const char *)cd + pos + 46, "sce_sys/icon0.png", 17) == 0) {
      if (usize == 0 || usize > PREVIEW_MAX_ICON || csize > PREVIEW_MAX_ICON || (method != 0 && method != 8))
        break;

      uint8_t lh[30];
      sceIoLseek(fd, loff, SCE_SEEK_SET);
      if (sceIoRead(fd, lh, 30) != 30 || rd32(lh) != 0x04034b50)
        break;
      sceIoLseek(fd, (int64_t)loff + 30 + rd16(lh + 26) + rd16(lh + 28), SCE_SEEK_SET);

      comp = malloc(csize);
      void *out = malloc(usize);
      if (!comp || !out || sceIoRead(fd, comp, csize) != (int)csize) {
        free(out);
        break;
      }

      if (method == 0) {
        memcpy(out, comp, usize < csize ? usize : csize);
        result = out;
        *size = usize;
      } else {
        z_stream z;
        memset(&z, 0, sizeof(z));
        if (inflateInit2(&z, -15) == Z_OK) {
          z.next_in = comp;
          z.avail_in = csize;
          z.next_out = out;
          z.avail_out = usize;
          int zr = inflate(&z, Z_FINISH);
          inflateEnd(&z);
          if (zr == Z_STREAM_END) {
            result = out;
            *size = usize;
          }
        }
        if (!result)
          free(out);
      }
      break;
    }

    pos += 46 + nlen + elen + clen;
  }

END:
  free(comp);
  free(cd);
  sceIoClose(fd);
  return result;
}

static void loadPreview(const char *path, int is_folder) {
  void *data = NULL;
  int size = 0;

  if (is_folder) {
    char icon[MAX_PATH_LENGTH];
    snprintf(icon, sizeof(icon), "%s/sce_sys/icon0.png", path);
    SceIoStat st;
    if (sceIoGetstat(icon, &st) >= 0 && st.st_size > 0 && st.st_size <= PREVIEW_MAX_ICON)
      size = allocateReadFile(icon, &data);
  } else {
    data = iconFromVpk(path, &size);
  }

  if (data && size > 0)
    tex = vita2d_load_PNG_buffer(data);

  free(data);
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
  // Opaque backing so size/date columns of the list do not show through the text
  drawRoundedRect(x, y, w, h, 22.0f, RGBA8(10, 12, 30, 255));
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

void drawCoverPreview(void) {
  trashTick();
  if (!vitashell_config.show_preview || getDialogStep() != DIALOG_STEP_NONE || isInArchive())
    return;

  drawImageWindow(); // images and cover cards never share a selection

  FileListEntry *e = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  const char *ext = e ? strrchr(e->name, '.') : NULL;
  int is_vpk = e && !e->is_folder && ext && strcasecmp(ext, ".vpk") == 0;

  if (!e || strcmp(e->name, DIR_UP) == 0 || !(e->is_folder || is_vpk)) {
    current_key[0] = '\0';
    if (tex) {
      deferredFree(tex);
      tex = NULL;
    }
    return;
  }

  char key[MAX_PATH_LENGTH];
  snprintf(key, sizeof(key), "%s%s", file_list.path, e->name);

  uint64_t now = sceKernelGetProcessTimeWide();
  if (strcmp(key, current_key) != 0) {
    strcpy(current_key, key);
    key_since = now;
    loaded = 0;
    if (tex) {
      deferredFree(tex);
      tex = NULL;
    }
    return;
  }

  if (!loaded && now - key_since >= PREVIEW_DELAY_US) {
    loaded = 1;
    char path[MAX_PATH_LENGTH];
    snprintf(path, sizeof(path), "%s", key);
    if (e->is_folder)
      removeEndSlash(path);
    loadPreview(path, e->is_folder);
  }

  if (tex) {
    float w = vita2d_texture_get_width(tex), h = vita2d_texture_get_height(tex);
    float size = 128.0f;
    float x = SCREEN_WIDTH - SHELL_MARGIN_X - size - 14.0f;
    float y = START_Y + 6.0f;
    drawGlassPanel(x - 7.0f, y - 7.0f, size + 14.0f, size + 14.0f, 14.0f);
    vita2d_draw_texture_scale(tex, x, y, size / w, size / h);
  }
}
