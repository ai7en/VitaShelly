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
  modified = confirm_discard = picking = 0;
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

static void close_editor(void) {
  freeAll();
  active = 0;
}

void taiEditorCtrl(void) {
  uint64_t now = sceKernelGetProcessTimeWide();
  if (pending_del >= 0 && now > pending_until)
    pending_del = -1;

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

  if (pressed_pad[PAD_START]) {
    int r = save();
    if (r < 0) {
      errorDialog(r);
    } else {
      modified = 0;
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
                "Cross: on/off   Square: remove   L/R: move   Triangle: add   START: save   Circle: back");
}
