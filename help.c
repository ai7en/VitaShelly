/*
  VitaShelly
  Hotkey reminder.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "utils.h"
#include "glass.h"
#include "theme.h"
#include "help.h"

#include <vita2d.h>

typedef struct {
  const char *key; // NULL = section heading
  const char *text;
} HelpLine;

static const HelpLine help_lines[] = {
  { NULL, "Hold Left, then press" },
  { "Cross", "New tab (opens in the current folder)" },
  { "L / R", "Previous / next tab" },
  { "Start", "Close the current tab" },
  { "Select", "Switch the active pane (dual pane)" },
  { "Up", "Dual pane on / off" },
  { "Square", "Bookmarks" },
  { "Triangle", "Recent files" },
  { "Circle", "Scan a QR code" },

  { NULL, "File list" },
  { "Cross", "Open the folder or file" },
  { "Circle", "Go up one level" },
  { "Square", "Mark / unmark a file" },
  { "Triangle", "Context menu (More has the extra tools)" },
  { "L / R", "Page up / page down" },
  { "Right", "Hide / show the image preview" },
  { "Start", "Settings" },
  { "Select", "USB / FTP / QR (see Settings)" },

  { NULL, "Background jobs" },
  { "L + R + Select", "Cancel every job in the queue" },

  { NULL, "More menu (Triangle > More)" },
  { "Web transfer", "Browse, download and upload from a browser" },
  { "Send file via QR", "Phone downloads the selected file" },
  { "Plugin editor", "ur0:tai/config.txt, SELECT = backups" },
  { "Space usage", "What takes the space in a folder" },
  { "Find duplicates", "Same files in a folder tree" },
  { "Smart collections", "Games, ROMs, images, big files" },
  { "Activity history", "What the queue and the web page did" },
};
#define N_LINES ((int)(sizeof(help_lines) / sizeof(help_lines[0])))
#define ROWS_VISIBLE 14

static int active = 0, scroll = 0;

void helpStart(void) {
  active = 1;
  scroll = 0;
}

int helpActive(void) {
  return active;
}

void helpCtrl(void) {
  if (pressed_pad[PAD_CANCEL] || pressed_pad[PAD_START]) {
    active = 0;
    return;
  }
  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) scroll--;
  else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) scroll++;
  else if (hold_pad[PAD_LTRIGGER]) scroll -= ROWS_VISIBLE;
  else if (hold_pad[PAD_RTRIGGER]) scroll += ROWS_VISIBLE;

  if (scroll > N_LINES - ROWS_VISIBLE) scroll = N_LINES - ROWS_VISIBLE;
  if (scroll < 0) scroll = 0;
}

void drawHelp(void) {
  if (!active)
    return;

  const float x = 130.0f, y = 70.0f, w = 700.0f, h = 400.0f;
  drawGlassModalPanel(x, y, w, h, 20.0f);
  pgf_draw_text(x + 24.0f, y + 12.0f, ACCENT_COLOR, "Hotkeys");

  int i;
  for (i = 0; i < ROWS_VISIBLE; i++) {
    int idx = scroll + i;
    if (idx >= N_LINES)
      break;
    const HelpLine *l = &help_lines[idx];
    float ry = y + 46.0f + i * 23.0f;
    if (!l->key) {
      pgf_draw_text(x + 24.0f, ry, ACCENT_COLOR, l->text);
    } else {
      pgf_draw_text(x + 44.0f, ry, GLASS_TEXT_COLOR, l->key);
      pgf_draw_text(x + 230.0f, ry, GLASS_TEXT_DIM_COLOR, l->text);
    }
  }

  if (N_LINES > ROWS_VISIBLE) {
    float track = 23.0f * ROWS_VISIBLE;
    float th = track * ROWS_VISIBLE / N_LINES;
    float ty = y + 46.0f + (track - th) * scroll / (N_LINES - ROWS_VISIBLE);
    drawRoundedRect(x + w - 16.0f, y + 46.0f, 4.0f, track, 2.0f, SCROLL_BAR_BG_COLOR);
    drawRoundedRect(x + w - 16.0f, ty, 4.0f, th, 2.0f, SCROLL_BAR_COLOR);
  }

  pgf_draw_text(x + 24.0f, y + h - 30.0f, GLASS_TEXT_DIM_COLOR, "Up/Down, L/R: scroll    Circle: close");
}

// Small panel while Left is held
static SceUInt64 left_since = 0;

void drawHelpHint(int allowed) {
  if (!current_pad[PAD_LEFT] || !allowed) {
    left_since = 0;
    return;
  }

  SceUInt64 now = sceKernelGetProcessTimeWide();
  if (!left_since)
    left_since = now;
  if (now - left_since < 450000ULL)
    return;

  static const char *rows[][2] = {
    { "Cross", "New tab" },
    { "L / R", "Previous / next tab" },
    { "Start", "Close tab" },
    { "Select", "Switch pane (dual pane)" },
    { "Up", "Dual pane on / off" },
    { "Square", "Bookmarks" },
    { "Triangle", "Recent files" },
    { "Circle", "Scan QR code" },
  };
  const int n = (int)(sizeof(rows) / sizeof(rows[0]));

  const float w = 380.0f, h = 40.0f + n * 23.0f + 10.0f;
  const float x = (SCREEN_WIDTH - w) / 2.0f, y = SCREEN_HEIGHT - h - 60.0f;
  drawGlassModalPanel(x, y, w, h, 18.0f);
  pgf_draw_text(x + 20.0f, y + 8.0f, ACCENT_COLOR, "Left +");

  int i;
  for (i = 0; i < n; i++) {
    float ry = y + 36.0f + i * 23.0f;
    pgf_draw_text(x + 24.0f, ry, GLASS_TEXT_COLOR, rows[i][0]);
    pgf_draw_text(x + 130.0f, ry, GLASS_TEXT_DIM_COLOR, rows[i][1]);
  }
}
