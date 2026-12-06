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

#include <archive.h>
#include <archive_entry.h>
#include <vita2d.h>
#include <strings.h>

struct archive *open_archive(const char *filename);

#define PREVIEW_DELAY_US (350 * 1000)
#define PREVIEW_MAX_ICON (2 * 1024 * 1024)

static char current_key[MAX_PATH_LENGTH];
static uint64_t key_since = 0;
static int loaded = 0;
static vita2d_texture *tex = NULL;

static void *iconFromVpk(const char *vpk, int *size) {
  struct archive *a = open_archive(vpk);
  if (!a)
    return NULL;

  void *data = NULL;
  struct archive_entry *e;
  while (archive_read_next_header(a, &e) == ARCHIVE_OK) {
    const char *name = archive_entry_pathname(e);
    if (name && strcasecmp(name, "sce_sys/icon0.png") == 0) {
      int64_t sz = archive_entry_size(e);
      if (sz > 0 && sz <= PREVIEW_MAX_ICON) {
        data = malloc(sz);
        if (data) {
          if (archive_read_data(a, data, sz) == sz) {
            *size = (int)sz;
          } else {
            free(data);
            data = NULL;
          }
        }
      }
      break;
    }
  }

  archive_read_free(a);
  return data;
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

void drawCoverPreview(void) {
  if (!vitashell_config.show_preview || getDialogStep() != DIALOG_STEP_NONE || isInArchive())
    return;

  FileListEntry *e = fileListGetNthEntry(&file_list, base_pos + rel_pos);
  const char *ext = e ? strrchr(e->name, '.') : NULL;
  int is_vpk = e && !e->is_folder && ext && strcasecmp(ext, ".vpk") == 0;

  if (!e || strcmp(e->name, DIR_UP) == 0 || !(e->is_folder || is_vpk)) {
    current_key[0] = '\0';
    if (tex) {
      vita2d_free_texture(tex);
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
      vita2d_free_texture(tex);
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
