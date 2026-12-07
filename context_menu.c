/*
  VitaShell
  Copyright (C) 2015-2018, TheFloW

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "main.h"
#include "context_menu.h"
#include "theme.h"
#include "language.h"
#include "utils.h"

static int ctx_menu_mode = CONTEXT_MENU_CLOSED;
static float ctx_cur_menu_width = 0.0f;

static ContextMenu *cur_ctx = NULL;

int getContextMenuMode() {
  return ctx_menu_mode;
}

void setContextMenu(ContextMenu *ctx) {
  cur_ctx = ctx;
}

void setContextMenuMode(int mode) {
  ctx_menu_mode = mode;
}

// The menu can have more rows than the screen: scroll so that the selected row stays visible
#define CTX_MAX_ROWS 18

static int ctxScrollRows(ContextMenu *ctx) {
  if (ctx->sel < 0 || ctx->sel >= ctx->n_entries)
    return 0;
  int pos = ctx->entries[ctx->sel].pos;
  return pos > CTX_MAX_ROWS - 1 ? pos - (CTX_MAX_ROWS - 1) : 0;
}

static int ctxRowHidden(ContextMenu *ctx, int i, int scroll) {
  int row = ctx->entries[i].pos - scroll;
  return row < 0 || row > CTX_MAX_ROWS - 1;
}

static void ctxDrawScrollMark(ContextMenu *ctx, int scroll, float x, float w) {
  if (scroll <= 0)
    return;
  // A thin bar on the panel's inner edge tells that there are more rows above
  vita2d_draw_rectangle(x + w - 6.0f, START_Y, 3.0f, FONT_Y_SPACE * CTX_MAX_ROWS, (GLASS_TEXT_COLOR & 0x00FFFFFF) | (0x30u << 24));
  float th = FONT_Y_SPACE * CTX_MAX_ROWS * CTX_MAX_ROWS / (float)(CTX_MAX_ROWS + scroll);
  vita2d_draw_rectangle(x + w - 6.0f, START_Y + FONT_Y_SPACE * CTX_MAX_ROWS - th, 3.0f, th, ACCENT_COLOR);
}

void drawContextMenu() {
  if (!cur_ctx)
    return;

  // Closing context menu
  if (ctx_menu_mode == CONTEXT_MENU_CLOSING) {
    if (ctx_cur_menu_width > 0.0f) {
      ctx_cur_menu_width -= easeOut(0.0f, ctx_cur_menu_width, 0.375f, 0.5f);
    } else {
      ctx_menu_mode = CONTEXT_MENU_CLOSED;
    }
  }

  // Opening context menu
  if (ctx_menu_mode == CONTEXT_MENU_OPENING) {
    if (ctx_cur_menu_width < cur_ctx->max_width) {
      ctx_cur_menu_width += easeOut(ctx_cur_menu_width, cur_ctx->max_width, 0.375f, 0.5f);
    } else {
      ctx_menu_mode = CONTEXT_MENU_OPENED;
    }
  }

  if (cur_ctx->parent) {
    // Closing context menu 'More'
    if (ctx_menu_mode == CONTEXT_MENU_MORE_CLOSING) {
      if (ctx_cur_menu_width > cur_ctx->parent->max_width) {
        ctx_cur_menu_width -= easeOut(cur_ctx->parent->max_width, ctx_cur_menu_width, 0.375f, 0.5f);
      } else {
        cur_ctx = cur_ctx->parent;
        ctx_menu_mode = CONTEXT_MENU_MORE_CLOSED;
      }
    }

    // Opening context menu 'More'
    if (ctx_menu_mode == CONTEXT_MENU_MORE_OPENING) {
      if (ctx_cur_menu_width < cur_ctx->max_width + cur_ctx->parent->max_width) {
        ctx_cur_menu_width += easeOut(ctx_cur_menu_width, cur_ctx->max_width+cur_ctx->parent->max_width, 0.375f, 0.5f);
      } else {
        ctx_menu_mode = CONTEXT_MENU_MORE_OPENED;
      }
    }
  }

  // Draw context menu
  if (ctx_menu_mode != CONTEXT_MENU_CLOSED) {
    // Glass panels: one for the menu, a second one for 'More'
    float panel_x = SCREEN_WIDTH - ctx_cur_menu_width + 8.0f;
    float panel_w = 0.0f;
    float more_x = 0.0f, more_w = 0.0f;

    drawGlassDim();

    if (!cur_ctx->parent) {
      panel_w = ctx_cur_menu_width - 16.0f;
      drawGlassModalPanel(panel_x, 8.0f, panel_w, SCREEN_HEIGHT - 16.0f, 24.0f);
    } else {
      panel_w = cur_ctx->parent->max_width - 12.0f;
      more_x = SCREEN_WIDTH - ctx_cur_menu_width + cur_ctx->parent->max_width + 4.0f;
      more_w = SCREEN_WIDTH - 8.0f - more_x;
      drawGlassModalPanel(panel_x, 8.0f, panel_w, SCREEN_HEIGHT - 16.0f, 24.0f);
      drawGlassModalPanel(more_x, 8.0f, more_w, SCREEN_HEIGHT - 16.0f, 24.0f);
    }

    ContextMenu *ctx = cur_ctx;
    if (ctx->parent)
      ctx = ctx->parent;

    ctxDrawScrollMark(ctx, ctxScrollRows(ctx), panel_x, panel_w);

    int i;
    int scroll_main = ctxScrollRows(ctx);
    for (i = 0; i < ctx->n_entries; i++) {
      if (ctxRowHidden(ctx, i, scroll_main))
        continue;
      float y = START_Y + ((ctx->entries[i].pos - scroll_main) * FONT_Y_SPACE);

      uint32_t color = CONTEXT_MENU_TEXT_COLOR;

      if (i == ctx->sel) {
        if (ctx_menu_mode != CONTEXT_MENU_MORE_OPENED && ctx_menu_mode != CONTEXT_MENU_MORE_OPENING) {
          color = CONTEXT_MENU_FOCUS_COLOR;
          drawFocusCapsule(panel_x + 6.0f, y + 2.0f, panel_w - 12.0f, FONT_Y_SPACE);
        }
      }

      if (ctx->entries[i].visibility == CTX_INVISIBLE)
        color = INVISIBLE_COLOR;

      // Draw entry text
      pgf_draw_text(SCREEN_WIDTH - ctx_cur_menu_width + CONTEXT_MENU_MARGIN, y, color, language_container[ctx->entries[i].name]);

      // Draw arrow for 'More'
      if (ctx->entries[i].flags & CTX_FLAG_MORE) {
        char *arrow = RIGHT_ARROW;
        
        if (ctx->sel == i) {
          if (ctx_menu_mode == CONTEXT_MENU_MORE_OPENED ||
            ctx_menu_mode == CONTEXT_MENU_MORE_OPENING) {
            arrow = LEFT_ARROW;
          }
        }

        pgf_draw_text(SCREEN_WIDTH - ctx_cur_menu_width + ctx->max_width - pgf_text_width(arrow) - CONTEXT_MENU_MARGIN, y, color, arrow);
      }
    }

    if (ctx_menu_mode == CONTEXT_MENU_MORE_CLOSING ||
        ctx_menu_mode == CONTEXT_MENU_MORE_OPENED ||
        ctx_menu_mode == CONTEXT_MENU_MORE_OPENING) {
      int scroll_more = ctxScrollRows(cur_ctx);
      ctxDrawScrollMark(cur_ctx, scroll_more, more_x, more_w);
      for (i = 0; i < cur_ctx->n_entries; i++) {
        if (ctxRowHidden(cur_ctx, i, scroll_more))
          continue;
        float y = START_Y + ((cur_ctx->entries[i].pos - scroll_more) * FONT_Y_SPACE);

        uint32_t color = CONTEXT_MENU_TEXT_COLOR;

        if (i == cur_ctx->sel) {
          if (ctx_menu_mode != CONTEXT_MENU_MORE_CLOSING) {
            color = CONTEXT_MENU_FOCUS_COLOR;
            drawFocusCapsule(more_x + 6.0f, y + 2.0f, more_w - 12.0f, FONT_Y_SPACE);
          }
        }

        if (cur_ctx->entries[i].visibility == CTX_INVISIBLE)
          color = INVISIBLE_COLOR;

        // Draw entry text
        pgf_draw_text(SCREEN_WIDTH - ctx_cur_menu_width + ctx->max_width + CONTEXT_MENU_MARGIN, y, color, language_container[cur_ctx->entries[i].name]);
      }
    }
  }
}

void contextMenuCtrl() {
  if (!cur_ctx)
    return;

  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP]) {
    if (ctx_menu_mode == CONTEXT_MENU_OPENED || ctx_menu_mode == CONTEXT_MENU_MORE_OPENED) {
      int i;
      for (i = cur_ctx->n_entries - 1; i >= 0; i--) {
        if (cur_ctx->entries[i].visibility == CTX_VISIBLE) {
          if (i < cur_ctx->sel) {
            cur_ctx->sel = i;
            break;
          }
        }
      }
    }
  } else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN]) {
    if (ctx_menu_mode == CONTEXT_MENU_OPENED || ctx_menu_mode == CONTEXT_MENU_MORE_OPENED) {
      int i;
      for (i = 0; i < cur_ctx->n_entries; i++) {
        if (cur_ctx->entries[i].visibility == CTX_VISIBLE) {
          if (i > cur_ctx->sel) {
            if (!(cur_ctx->entries[i].flags & CTX_FLAG_BARRIER) || (hold_count[PAD_DOWN] <= 1 && hold2_count[PAD_LEFT_ANALOG_DOWN] <= 1))
              cur_ctx->sel = i;
            break;
          }
        }
      }
    }
  }

  // Close
  if (pressed_pad[PAD_TRIANGLE]) {
    ctx_menu_mode = CONTEXT_MENU_CLOSING;
  }

  // Back
  if (pressed_pad[PAD_CANCEL] || pressed_pad[PAD_LEFT]) {
    if (ctx_menu_mode == CONTEXT_MENU_MORE_OPENED) {
      ctx_menu_mode = CONTEXT_MENU_MORE_CLOSING;
    } else {
      ctx_menu_mode = CONTEXT_MENU_CLOSING;
    }
  }

  // Handle
  if (pressed_pad[PAD_ENTER] || pressed_pad[PAD_RIGHT]) {
    if (ctx_menu_mode == CONTEXT_MENU_OPENED || ctx_menu_mode == CONTEXT_MENU_MORE_OPENED) {
      if (cur_ctx->callback)
        ctx_menu_mode = cur_ctx->callback(cur_ctx->sel, cur_ctx->context);
    }
  }
}
