/*
  VitaShelly
  taiHEN plugin list editor.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "file.h"
#include "utils.h"
#include "glass.h"
#include "theme.h"
#include "logger.h"
#include "tai_editor.h"
#include "history.h"

#include <psp2/rtc.h>

#include <vita2d.h>
#include <strings.h>

#define MAX_LINES 600
#define LINE_LEN 256
#define ROWS_VISIBLE 14

enum { T_OTHER = 0, T_SECTION, T_PLUGIN, T_DISABLED };

typedef struct { int type; char text[LINE_LEN]; } Line;

typedef struct { char path[MAX_PATH_LENGTH]; } Cand;
#define MAX_CAND 128

static int active = 0;
static char cfg_path[MAX_PATH_LENGTH];
static Line *lines = NULL;
static int n_lines = 0;
static int modified = 0;
static int vis[MAX_LINES], n_vis = 0;
static int cursor = 0, scroll = 0;

static Cand *cands = NULL;
static int n_cands = 0, picking = 0, pick_cursor = 0, pick_scroll = 0;

static char message[96];
static uint64_t message_until = 0;
static int pending_del = -1;
static uint64_t pending_until = 0;
static int confirm_discard = 0;

#define BK_ROOT "ux0:VitaShelly/backups"
#define MAX_BK 64
static int bk_mode = 0;
static char bk_names[MAX_BK][40];
static int bk_n = 0, bk_cursor = 0, bk_scroll = 0;
static int bk_pending = 0, bk_pending_idx = -1; // 1 restore, 2 delete
static uint64_t bk_pending_until = 0;

static void say(const char *m) {
  snprintf(message, sizeof(message), "%s", m);
  message_until = sceKernelGetProcessTimeWide() + 3500000ULL;
}

static int isPluginPath(const char *s) {
  size_t l = strlen(s);
  if (l < 6 || !strchr(s, ':'))
    return 0;
  return strcasecmp(s + l - 6, ".suprx") == 0 || strcasecmp(s + l - 6, ".skprx") == 0;
}

static char *trim(char *s) {
  while (*s == ' ' || *s == '\t')
    s++;
  char *e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'))
    *--e = '\0';
  return s;
}

static void classify(Line *l, const char *raw) {
  char tmp[LINE_LEN];
  snprintf(tmp, sizeof(tmp), "%s", raw);
  char *t = trim(tmp);

  if (t[0] == '*') {
    l->type = T_SECTION;
    snprintf(l->text, LINE_LEN, "%s", t);
  } else if (t[0] == '#') {
    char *r = trim(t + 1);
    if (isPluginPath(r)) {
      l->type = T_DISABLED;
      snprintf(l->text, LINE_LEN, "%s", r);
    } else {
      l->type = T_OTHER;
      snprintf(l->text, LINE_LEN, "%s", raw);
    }
  } else if (isPluginPath(t)) {
    l->type = T_PLUGIN;
    snprintf(l->text, LINE_LEN, "%s", t);
  } else {
    l->type = T_OTHER;
    snprintf(l->text, LINE_LEN, "%s", raw);
  }
}

static void rebuildVis(void) {
  int i;
  n_vis = 0;
  for (i = 0; i < n_lines; i++)
    if (lines[i].type != T_OTHER)
      vis[n_vis++] = i;
  if (cursor >= n_vis) cursor = n_vis - 1;
  if (cursor < 0) cursor = 0;
  if (cursor < scroll) scroll = cursor;
  if (cursor >= scroll + ROWS_VISIBLE) scroll = cursor - ROWS_VISIBLE + 1;
}

static void selectLine(int line) {
  int i;
  for (i = 0; i < n_vis; i++)
    if (vis[i] == line) {
      cursor = i;
      break;
    }
  rebuildVis();
}

static int loadFile(void) {
  const char *names[] = { "ur0:tai/config.txt", "ux0:tai/config.txt" };
  int i;
  void *buf = NULL;
  int size = -1;

  for (i = 0; i < 2; i++) {
    size = allocateReadFile(names[i], &buf);
    if (size >= 0) {
      snprintf(cfg_path, sizeof(cfg_path), "%s", names[i]);
      break;
    }
  }
  if (size < 0)
    return size;

  lines = calloc(MAX_LINES, sizeof(Line));
  if (!lines) {
    free(buf);
    return VITASHELL_ERROR_NO_MEMORY;
  }

  n_lines = 0;
  char *p = buf, *end = (char *)buf + size;
  while (p < end && n_lines < MAX_LINES) {
    char *nl = memchr(p, '\n', end - p);
    int len = nl ? (int)(nl - p) : (int)(end - p);
    char raw[LINE_LEN];
    if (len >= LINE_LEN)
      len = LINE_LEN - 1;
    memcpy(raw, p, len);
    raw[len] = '\0';
    if (len > 0 && raw[len - 1] == '\r')
      raw[len - 1] = '\0';
    classify(&lines[n_lines++], raw);
    p = nl ? nl + 1 : end;
  }
  free(buf);
  return 0;
}

static void freeAll(void) {
  free(lines);
  lines = NULL;
  free(cands);
  cands = NULL;
  n_lines = n_cands = 0;
}

void taiEditorStart(void) {
  if (active)
    return;
  memset(message, 0, sizeof(message));
  modified = confirm_discard = picking = bk_mode = bk_pending = 0;
  pending_del = -1;
  cursor = scroll = 0;

  int r = loadFile();
  if (r < 0) {
    errorDialog(r);
    return;
  }
  active = 1;
  rebuildVis();
}

int taiEditorActive(void) {
  return active;
}

static const char *sectionOf(int line) {
  int i;
  for (i = line; i >= 0; i--)
    if (lines[i].type == T_SECTION)
      return lines[i].text;
  return "";
}

static int exists(const char *path) {
  return checkFileExist(path);
}

static int lineWarn(int line) { // 1 missing file, 2 kernel/user mismatch
  Line *l = &lines[line];
  if (l->type != T_PLUGIN && l->type != T_DISABLED)
    return 0;
  if (!exists(l->text))
    return 1;
  size_t n = strlen(l->text);
  int kernel_file = strcasecmp(l->text + n - 6, ".skprx") == 0;
  int kernel_sec = strcasecmp(sectionOf(line), "*KERNEL") == 0;
  return (kernel_file != kernel_sec) ? 2 : 0;
}

static int save(void) {
  size_t cap = 1, i;
  for (i = 0; i < (size_t)n_lines; i++)
    cap += strlen(lines[i].text) + 3;
  char *out = malloc(cap);
  if (!out)
    return VITASHELL_ERROR_NO_MEMORY;

  size_t o = 0;
  for (i = 0; i < (size_t)n_lines; i++) {
    if (lines[i].type == T_DISABLED)
      out[o++] = '#';
    size_t l = strlen(lines[i].text);
    memcpy(out + o, lines[i].text, l);
    o += l;
    out[o++] = '\n';
  }

  // Backup of what is on disk now, then write through a temporary file
  char bak[MAX_PATH_LENGTH + 8], tmp[MAX_PATH_LENGTH + 8];
  snprintf(bak, sizeof(bak), "%s.bak", cfg_path);
  snprintf(tmp, sizeof(tmp), "%s.new", cfg_path);

  void *old = NULL;
  int osz = allocateReadFile(cfg_path, &old);
  if (osz >= 0) {
    WriteFile(bak, old, osz);
    free(old);
  }

  int r = WriteFile(tmp, out, (int)o);
  free(out);
  if (r < 0 || (size_t)r != o) {
    sceIoRemove(tmp);
    return r < 0 ? r : -1;
  }

  sceIoRemove(cfg_path);
  r = sceIoRename(tmp, cfg_path);
  if (r < 0) {
    // put the old file back
    if (osz >= 0)
      sceIoRename(bak, cfg_path);
    vsLog("tai editor: rename failed 0x%08X", r);
    return r;
  }
  vsLog("tai editor: saved %s (%d lines)", cfg_path, n_lines);
  return 0;
}

static void collectDir(const char *dir) {
  SceUID d = sceIoDopen(dir);
  if (d < 0)
    return;
  SceIoDirent e;
  memset(&e, 0, sizeof(e));
  while (sceIoDread(d, &e) > 0 && n_cands < MAX_CAND) {
    if (!SCE_S_ISDIR(e.d_stat.st_mode)) {
      char full[MAX_PATH_LENGTH];
      snprintf(full, sizeof(full), "%s/%s", dir, e.d_name);
      if (isPluginPath(full)) {
        int i, dup = 0;
        for (i = 0; i < n_lines; i++)
          if ((lines[i].type == T_PLUGIN || lines[i].type == T_DISABLED) && strcasecmp(lines[i].text, full) == 0)
            dup = 1;
        if (!dup)
          snprintf(cands[n_cands++].path, MAX_PATH_LENGTH, "%s", full);
      }
    }
    memset(&e, 0, sizeof(e));
  }
  sceIoDclose(d);
}

static void startPicker(void) {
  free(cands);
  cands = calloc(MAX_CAND, sizeof(Cand));
  n_cands = 0;
  if (!cands)
    return;
  collectDir("ur0:tai");
  collectDir("ux0:tai");
  collectDir("ur0:tai/plugins");
  collectDir("ux0:tai/plugins");
  collectDir("ux0:data/tai");
  if (n_cands == 0) {
    say("No plugin files found in ur0:tai or ux0:tai");
    return;
  }
  picking = 1;
  pick_cursor = pick_scroll = 0;
}

static void insertAfter(int idx, const char *path) {
  if (n_lines >= MAX_LINES)
    return;
  memmove(&lines[idx + 2], &lines[idx + 1], (n_lines - idx - 1) * sizeof(Line));
  n_lines++;
  lines[idx + 1].type = T_PLUGIN;
  snprintf(lines[idx + 1].text, LINE_LEN, "%s", path);
  modified = 1;
  rebuildVis();
  selectLine(idx + 1);
}


/* ---------------- backups ---------------- */

static void bkRefresh(void) {
  bk_n = 0;
  SceUID d = sceIoDopen(BK_ROOT);
  if (d < 0)
    return;
  SceIoDirent e;
  memset(&e, 0, sizeof(e));
  while (sceIoDread(d, &e) > 0 && bk_n < MAX_BK) {
    if (SCE_S_ISDIR(e.d_stat.st_mode) && strncmp(e.d_name, "tai-", 4) == 0)
      snprintf(bk_names[bk_n++], sizeof(bk_names[0]), "%s", e.d_name);
    memset(&e, 0, sizeof(e));
  }
  sceIoDclose(d);

  // Newest first (the names sort by date)
  int i, j;
  for (i = 0; i < bk_n; i++)
    for (j = i + 1; j < bk_n; j++)
      if (strcmp(bk_names[j], bk_names[i]) > 0) {
        char t[40];
        memcpy(t, bk_names[i], sizeof(t));
        memcpy(bk_names[i], bk_names[j], sizeof(t));
        memcpy(bk_names[j], t, sizeof(t));
      }
  if (bk_cursor >= bk_n) bk_cursor = bk_n - 1;
  if (bk_cursor < 0) bk_cursor = 0;
}

static int bkCreate(void) {
  if (modified)
    return -2; // save first, the backup must match what is on disk

  SceDateTime t;
  memset(&t, 0, sizeof(t));
  sceRtcGetCurrentClockLocalTime(&t);

  char dir[MAX_PATH_LENGTH], files[MAX_PATH_LENGTH], p[MAX_PATH_LENGTH + 64];
  snprintf(dir, sizeof(dir), BK_ROOT "/tai-%04d-%02d-%02d_%02d-%02d-%02d", t.year, t.month, t.day, t.hour,
           t.minute, t.second);
  snprintf(files, sizeof(files), "%s/files", dir);

  sceIoMkdir("ux0:VitaShelly", 0777);
  sceIoMkdir(BK_ROOT, 0777);
  sceIoMkdir(dir, 0777);
  sceIoMkdir(files, 0777);

  snprintf(p, sizeof(p), "%s/config.txt", dir);
  int r = copyFile(cfg_path, p, NULL);
  if (r <= 0)
    return r < 0 ? r : -1;

  snprintf(p, sizeof(p), "%s/manifest.txt", dir);
  char manifest[8192];
  int mo = 0, i, n = 0;
  mo += snprintf(manifest, sizeof(manifest), "%s\n", cfg_path);
  for (i = 0; i < n_lines; i++) {
    if ((lines[i].type != T_PLUGIN && lines[i].type != T_DISABLED) || !exists(lines[i].text))
      continue;
    // The same plugin can be listed in several sections: keep one copy
    int k, dup = 0;
    for (k = 0; k < i; k++)
      if ((lines[k].type == T_PLUGIN || lines[k].type == T_DISABLED) && strcmp(lines[k].text, lines[i].text) == 0)
        dup = 1;
    if (dup)
      continue;

    const char *base = strrchr(lines[i].text, '/');
    base = base ? base + 1 : lines[i].text;
    char dst[MAX_PATH_LENGTH + 64];
    snprintf(dst, sizeof(dst), "%s/%03d_%s", files, n, base);
    if (copyFile(lines[i].text, dst, NULL) > 0 && mo + 300 < (int)sizeof(manifest)) {
      mo += snprintf(manifest + mo, sizeof(manifest) - mo, "%03d_%s|%s\n", n, base, lines[i].text);
      n++;
    }
  }
  WriteFile(p, manifest, mo);
  vsLog("tai backup %s (%d plugin files)", dir, n);
  return n;
}

static int bkRestore(const char *name) {
  char dir[MAX_PATH_LENGTH], p[MAX_PATH_LENGTH + 64];
  snprintf(dir, sizeof(dir), BK_ROOT "/%s", name);
  snprintf(p, sizeof(p), "%s/manifest.txt", dir);

  void *mf = NULL;
  int size = allocateReadFile(p, &mf);
  if (size < 0)
    return size;

  char *text = malloc(size + 1);
  if (!text) {
    free(mf);
    return VITASHELL_ERROR_NO_MEMORY;
  }
  memcpy(text, mf, size);
  text[size] = '\0';
  free(mf);

  int failed = 0, restored = 0;
  char *save = NULL;
  char *line = strtok_r(text, "\n", &save);
  char target_cfg[MAX_PATH_LENGTH] = "";
  int first = 1;
  while (line) {
    char *bar = strchr(line, '|');
    if (first) {
      snprintf(target_cfg, sizeof(target_cfg), "%s", line);
      first = 0;
    } else if (bar) {
      *bar = '\0';
      char src[MAX_PATH_LENGTH + 64];
      snprintf(src, sizeof(src), "%s/files/%s", dir, line);
      if (copyFile(src, bar + 1, NULL) > 0)
        restored++;
      else
        failed++;
    }
    line = strtok_r(NULL, "\n", &save);
  }
  free(text);

  if (target_cfg[0]) {
    snprintf(p, sizeof(p), "%s/config.txt", dir);
    if (copyFile(p, target_cfg, NULL) <= 0)
      return -1;
    snprintf(cfg_path, sizeof(cfg_path), "%s", target_cfg);
  }
  vsLog("tai restore %s: %d files, %d failed", name, restored, failed);
  return failed > 0 ? 1000 + failed : 0;
}

static void reloadFromDisk(void) {
  char keep[MAX_PATH_LENGTH];
  snprintf(keep, sizeof(keep), "%s", cfg_path);
  free(lines);
  lines = NULL;
  if (loadFile() < 0) {
    snprintf(cfg_path, sizeof(cfg_path), "%s", keep);
    n_lines = 0;
  }
  modified = 0;
  cursor = scroll = 0;
  rebuildVis();
}

static void bkCtrl(void) {
  uint64_t now = sceKernelGetProcessTimeWide();
  if (bk_pending && now > bk_pending_until)
    bk_pending = 0;

  if (pressed_pad[PAD_CANCEL]) {
    bk_mode = 0;
    return;
  }

  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) bk_cursor--;
  else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) bk_cursor++;
  if (bk_cursor >= bk_n) bk_cursor = bk_n - 1;
  if (bk_cursor < 0) bk_cursor = 0;
  if (bk_cursor < bk_scroll) bk_scroll = bk_cursor;
  if (bk_cursor >= bk_scroll + ROWS_VISIBLE) bk_scroll = bk_cursor - ROWS_VISIBLE + 1;

  if (pressed_pad[PAD_TRIANGLE]) {
    int r = bkCreate();
    if (r == -2) {
      say("Save the config first (START), then make a backup");
    } else if (r < 0) {
      errorDialog(r);
    } else {
      char m[96];
      snprintf(m, sizeof(m), "Backup created: config + %d plugin files", r);
      say(m);
      historyAdd("Plugin backup created", 0);
      bkRefresh();
      bk_cursor = 0;
      bk_scroll = 0;
    }
    return;
  }

  if (bk_n == 0)
    return;

  if (pressed_pad[PAD_ENTER]) {
    if (bk_pending == 1 && bk_pending_idx == bk_cursor) {
      bk_pending = 0;
      int r = bkRestore(bk_names[bk_cursor]);
      char h[96];
      snprintf(h, sizeof(h), "Plugin backup restored: %s", bk_names[bk_cursor]);
      historyAdd(h, r < 0 ? r : 0);
      if (r < 0) {
        errorDialog(r);
      } else {
        reloadFromDisk();
        say(r > 0 ? "Restored, some plugin files failed. Restart the Vita" : "Restored. Restart the Vita to apply");
      }
    } else {
      bk_pending = 1;
      bk_pending_idx = bk_cursor;
      bk_pending_until = now + 3000000ULL;
      say("Press Cross again to restore this backup (overwrites current files)");
    }
  } else if (pressed_pad[PAD_SQUARE]) {
    if (bk_pending == 2 && bk_pending_idx == bk_cursor) {
      bk_pending = 0;
      char dir[MAX_PATH_LENGTH];
      snprintf(dir, sizeof(dir), BK_ROOT "/%s", bk_names[bk_cursor]);
      removePath(dir, NULL);
      bkRefresh();
      say("Backup deleted");
    } else {
      bk_pending = 2;
      bk_pending_idx = bk_cursor;
      bk_pending_until = now + 3000000ULL;
      say("Press Square again to delete this backup");
    }
  }
}

static void close_editor(void) {
  freeAll();
  active = 0;
}

void taiEditorCtrl(void) {
  uint64_t now = sceKernelGetProcessTimeWide();
  if (pending_del >= 0 && now > pending_until)
    pending_del = -1;

  if (bk_mode) {
    bkCtrl();
    return;
  }

  if (picking) {
    if (pressed_pad[PAD_CANCEL]) {
      picking = 0;
      return;
    }
    if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) pick_cursor--;
    else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) pick_cursor++;
    if (pick_cursor < 0) pick_cursor = 0;
    if (pick_cursor >= n_cands) pick_cursor = n_cands - 1;
    if (pick_cursor < pick_scroll) pick_scroll = pick_cursor;
    if (pick_cursor >= pick_scroll + ROWS_VISIBLE) pick_scroll = pick_cursor - ROWS_VISIBLE + 1;

    if (pressed_pad[PAD_ENTER] && n_vis > 0) {
      insertAfter(vis[cursor], cands[pick_cursor].path);
      picking = 0;
    } else if (pressed_pad[PAD_ENTER] && n_lines == 0) {
      picking = 0;
    }
    return;
  }

  if (pressed_pad[PAD_CANCEL]) {
    if (modified && !confirm_discard) {
      confirm_discard = 1;
      say("Unsaved changes. Circle again to discard, START to save");
      return;
    }
    close_editor();
    return;
  }
  confirm_discard = 0;

  if (n_vis == 0)
    return;

  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) cursor--;
  else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) cursor++;
  if (cursor < 0) cursor = 0;
  if (cursor >= n_vis) cursor = n_vis - 1;
  if (cursor < scroll) scroll = cursor;
  if (cursor >= scroll + ROWS_VISIBLE) scroll = cursor - ROWS_VISIBLE + 1;

  int li = vis[cursor];
  Line *l = &lines[li];
  int is_plugin = l->type == T_PLUGIN || l->type == T_DISABLED;

  if (pressed_pad[PAD_ENTER] && is_plugin) {
    l->type = l->type == T_PLUGIN ? T_DISABLED : T_PLUGIN;
    modified = 1;
  }

  if (pressed_pad[PAD_SQUARE] && is_plugin) {
    if (pending_del == li) {
      memmove(&lines[li], &lines[li + 1], (n_lines - li - 1) * sizeof(Line));
      n_lines--;
      pending_del = -1;
      modified = 1;
      rebuildVis();
    } else {
      pending_del = li;
      pending_until = now + 3000000ULL;
      say("Press Square again to remove this line");
    }
  }

  if ((pressed_pad[PAD_LTRIGGER] || pressed_pad[PAD_RTRIGGER]) && is_plugin) {
    int dir = pressed_pad[PAD_LTRIGGER] ? -1 : 1;
    int j = li + dir;
    if (j >= 0 && j < n_lines) {
      Line t = lines[li];
      lines[li] = lines[j];
      lines[j] = t;
      modified = 1;
      rebuildVis();
      selectLine(j);
    }
  }

  if (pressed_pad[PAD_TRIANGLE])
    startPicker();

  if (pressed_pad[PAD_SELECT]) {
    bkRefresh();
    bk_mode = 1;
    bk_pending = 0;
    bk_cursor = bk_scroll = 0;
    return;
  }

  if (pressed_pad[PAD_START]) {
    int r = save();
    if (r < 0) {
      errorDialog(r);
    } else {
      modified = 0;
      historyAdd("Plugin editor: config.txt saved", 0);
      say("Saved (backup: config.txt.bak). Restart the Vita to apply");
    }
  }
}

static void clipText(float x, float y, float w, uint32_t color, const char *text) {
  vita2d_set_clip_rectangle(x, y, x + w, y + 24.0f);
  pgf_draw_text(x, y, color, text);
  vita2d_disable_clipping();
}

void drawTaiEditor(void) {
  if (!active)
    return;

  const float x = 10.0f, y = 80.0f, w = 940.0f, h = 400.0f;
  drawGlassModalPanel(x, y, w, h, 20.0f);

  char title[160];
  snprintf(title, sizeof(title), "Plugin editor: %s%s", cfg_path, modified ? "   [modified]" : "");
  clipText(x + 20.0f, y + 10.0f, w - 40.0f, ACCENT_COLOR, title);

  const uint32_t warn = RGBA8(255, 130, 115, 255);

  if (bk_mode) {
    pgf_draw_text(x + 24.0f, y + 40.0f, GLASS_TEXT_DIM_COLOR, "Backups of config.txt and plugin files (ux0:VitaShelly/backups):");
    if (bk_n == 0)
      pgf_draw_text(x + 24.0f, y + 72.0f, GLASS_TEXT_COLOR, "No backups yet. Triangle creates one");
    int bi;
    for (bi = 0; bi < ROWS_VISIBLE; bi++) {
      int idx = bk_scroll + bi;
      if (idx >= bk_n)
        break;
      float ry = y + 68.0f + bi * 20.0f;
      if (idx == bk_cursor)
        drawRoundedRect(x + 10.0f, ry - 1.0f, w - 20.0f, 21.0f, 10.0f, FOCUS_COLOR);
      pgf_draw_text(x + 24.0f, ry, GLASS_TEXT_COLOR, bk_names[idx] + 4);
    }
    uint64_t bnow = sceKernelGetProcessTimeWide();
    if (message[0] && bnow < message_until)
      pgf_draw_text(x + 24.0f, y + h - 56.0f, GLASS_TEXT_COLOR, message);
    pgf_draw_text(x + 24.0f, y + h - 30.0f, GLASS_TEXT_DIM_COLOR,
                  "Triangle: new backup   Cross: restore   Square: delete   Circle: back");
    return;
  }

  if (picking) {
    pgf_draw_text(x + 24.0f, y + 40.0f, GLASS_TEXT_DIM_COLOR, "Add plugin after the selected line:");
    int i;
    for (i = 0; i < ROWS_VISIBLE; i++) {
      int idx = pick_scroll + i;
      if (idx >= n_cands)
        break;
      float ry = y + 68.0f + i * 20.0f;
      if (idx == pick_cursor)
        drawRoundedRect(x + 10.0f, ry - 1.0f, w - 20.0f, 21.0f, 10.0f, FOCUS_COLOR);
      clipText(x + 24.0f, ry, w - 48.0f, GLASS_TEXT_COLOR, cands[idx].path);
    }
    pgf_draw_text(x + 24.0f, y + h - 30.0f, GLASS_TEXT_DIM_COLOR, "Cross: add    Circle: back");
    return;
  }

  if (n_vis == 0)
    pgf_draw_text(x + 24.0f, y + 60.0f, GLASS_TEXT_COLOR, "The file has no sections or plugins");

  int i;
  for (i = 0; i < ROWS_VISIBLE; i++) {
    int idx = scroll + i;
    if (idx >= n_vis)
      break;
    int li = vis[idx];
    Line *l = &lines[li];
    float ry = y + 42.0f + i * 22.0f;

    if (idx == cursor)
      drawRoundedRect(x + 10.0f, ry - 1.0f, w - 20.0f, 22.0f, 10.0f, FOCUS_COLOR);

    if (l->type == T_SECTION) {
      clipText(x + 24.0f, ry, w - 48.0f, ACCENT_COLOR, l->text);
    } else {
      int on = l->type == T_PLUGIN;
      int wv = lineWarn(li);
      pgf_draw_text(x + 40.0f, ry, on ? GLASS_TEXT_COLOR : GLASS_TEXT_DIM_COLOR, on ? "[x]" : "[ ]");
      clipText(x + 90.0f, ry, w - 240.0f, on ? GLASS_TEXT_COLOR : GLASS_TEXT_DIM_COLOR, l->text);
      if (wv) {
        const char *m = wv == 1 ? "file missing" : "wrong section?";
        pgf_draw_text(x + w - 24.0f - pgf_text_width(m), ry, warn, m);
      }
    }
  }

  uint64_t now = sceKernelGetProcessTimeWide();
  if (message[0] && now < message_until)
    pgf_draw_text(x + 24.0f, y + h - 56.0f, GLASS_TEXT_COLOR, message);

  pgf_draw_text(x + 24.0f, y + h - 30.0f, GLASS_TEXT_DIM_COLOR,
                "Cross: on/off  Square: remove  L/R: move  Triangle: add  START: save  SELECT: backups  Circle: back");
}
