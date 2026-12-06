/*
  VitaShelly
  Activity history.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "file.h"
#include "utils.h"
#include "glass.h"
#include "theme.h"
#include "history.h"

#include <vita2d.h>
#include <psp2/rtc.h>

#define HIST_FILE "ux0:VitaShelly/history.txt"
#define HIST_OLD "ux0:VitaShelly/history.old.txt"
#define HIST_MAX_BYTES (96 * 1024)
#define HIST_ROWS 200
#define ROWS_VISIBLE 14

typedef struct {
  char when[20];
  int result;
  char text[160];
} Entry;

static volatile int lock = 0;

void historyAdd(const char *text, int result) {
  SceDateTime t;
  memset(&t, 0, sizeof(t));
  sceRtcGetCurrentClockLocalTime(&t);

  char line[256];
  int n = snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d|%d|%.170s\n", t.year, t.month, t.day, t.hour,
                   t.minute, result, text);
  if (n <= 0)
    return;
  if (n >= (int)sizeof(line))
    n = sizeof(line) - 1;
  for (int i = 0; i < n - 1; i++)
    if (line[i] == '\r' || line[i] == '\n')
      line[i] = ' ';

  while (__sync_lock_test_and_set(&lock, 1))
    sceKernelDelayThread(1000);

  sceIoMkdir("ux0:VitaShelly", 0777);
  SceIoStat st;
  if (sceIoGetstat(HIST_FILE, &st) >= 0 && st.st_size > HIST_MAX_BYTES) {
    sceIoRemove(HIST_OLD);
    sceIoRename(HIST_FILE, HIST_OLD);
  }
  SceUID fd = sceIoOpen(HIST_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
  if (fd >= 0) {
    sceIoWrite(fd, line, n);
    sceIoClose(fd);
  }

  __sync_lock_release(&lock);
}

/* ---------------- view ---------------- */

static int active = 0;
static Entry *entries = NULL; // newest first
static int n_entries = 0, cursor = 0, scroll = 0;

static void loadEntries(void) {
  free(entries);
  entries = calloc(HIST_ROWS, sizeof(Entry));
  n_entries = 0;
  if (!entries)
    return;

  while (__sync_lock_test_and_set(&lock, 1))
    sceKernelDelayThread(1000);

  SceUID fd = sceIoOpen(HIST_FILE, SCE_O_RDONLY, 0);
  char *buf = NULL;
  int size = 0;
  if (fd >= 0) {
    int64_t total = sceIoLseek(fd, 0, SCE_SEEK_END);
    int64_t from = total > 48 * 1024 ? total - 48 * 1024 : 0;
    sceIoLseek(fd, from, SCE_SEEK_SET);
    buf = malloc((size_t)(total - from) + 1);
    if (buf) {
      size = sceIoRead(fd, buf, (size_t)(total - from));
      if (size < 0)
        size = 0;
      buf[size] = '\0';
    }
    sceIoClose(fd);
  }
  __sync_lock_release(&lock);

  if (!buf)
    return;

  // Walk the lines from the end so the newest come first
  char *end = buf + size;
  while (end > buf && n_entries < HIST_ROWS) {
    char *p = end;
    if (p > buf && p[-1] == '\n')
      p--;
    char *e = p;
    while (p > buf && p[-1] != '\n')
      p--;
    end = p;
    if (e == p)
      continue;
    *e = '\0';

    char *b1 = strchr(p, '|');
    if (!b1)
      continue;
    char *b2 = strchr(b1 + 1, '|');
    if (!b2)
      continue;
    Entry *en = &entries[n_entries++];
    snprintf(en->when, sizeof(en->when), "%.*s", (int)(b1 - p) < 19 ? (int)(b1 - p) : 19, p);
    en->result = atoi(b1 + 1);
    snprintf(en->text, sizeof(en->text), "%s", b2 + 1);
  }
  free(buf);
}

void historyStartView(void) {
  if (active)
    return;
  loadEntries();
  cursor = scroll = 0;
  active = 1;
}

int historyActive(void) {
  return active;
}

void historyCtrl(void) {
  if (pressed_pad[PAD_CANCEL]) {
    free(entries);
    entries = NULL;
    n_entries = 0;
    active = 0;
    return;
  }

  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) cursor--;
  else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) cursor++;
  else if (hold_pad[PAD_LTRIGGER]) cursor -= ROWS_VISIBLE;
  else if (hold_pad[PAD_RTRIGGER]) cursor += ROWS_VISIBLE;

  if (cursor >= n_entries) cursor = n_entries - 1;
  if (cursor < 0) cursor = 0;
  if (cursor < scroll) scroll = cursor;
  if (cursor >= scroll + ROWS_VISIBLE) scroll = cursor - ROWS_VISIBLE + 1;
}

static void clipText(float x, float y, float w, uint32_t color, const char *text) {
  vita2d_set_clip_rectangle(x, y, x + w, y + 24.0f);
  pgf_draw_text(x, y, color, text);
  vita2d_disable_clipping();
}

void drawHistory(void) {
  if (!active)
    return;

  const float x = 10.0f, y = 80.0f, w = 940.0f, h = 400.0f;
  drawGlassModalPanel(x, y, w, h, 20.0f);

  char title[64];
  snprintf(title, sizeof(title), "Activity history (%d)", n_entries);
  pgf_draw_text(x + 20.0f, y + 10.0f, ACCENT_COLOR, title);

  if (n_entries == 0)
    pgf_draw_text(x + 24.0f, y + 60.0f, GLASS_TEXT_COLOR, "Nothing yet");

  const uint32_t warn = RGBA8(255, 130, 115, 255);
  int i;
  for (i = 0; i < ROWS_VISIBLE; i++) {
    int idx = scroll + i;
    if (idx >= n_entries)
      break;
    Entry *en = &entries[idx];
    float ry = y + 42.0f + i * 22.0f;

    if (idx == cursor)
      drawRoundedRect(x + 10.0f, ry - 1.0f, w - 20.0f, 22.0f, 10.0f, FOCUS_COLOR);

    char st[24];
    uint32_t col = GLASS_TEXT_COLOR;
    if (en->result == 0) {
      snprintf(st, sizeof(st), "OK");
    } else if (en->result == 1) {
      snprintf(st, sizeof(st), "cancelled");
      col = GLASS_TEXT_DIM_COLOR;
    } else {
      snprintf(st, sizeof(st), "0x%08X", (unsigned)en->result);
      col = warn;
    }

    pgf_draw_text(x + 24.0f, ry, GLASS_TEXT_DIM_COLOR, en->when);
    clipText(x + 200.0f, ry, w - 200.0f - 150.0f, GLASS_TEXT_COLOR, en->text);
    pgf_draw_text(x + w - 24.0f - pgf_text_width(st), ry, col, st);
  }

  pgf_draw_text(x + 24.0f, y + h - 30.0f, GLASS_TEXT_DIM_COLOR, "Up/Down: scroll    Circle: close");
}
