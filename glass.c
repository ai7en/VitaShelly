/*
  VitaShelly
  Glass UI: rounded translucent panels, blurred procedural background, UI styles.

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

#include <math.h>
#include <string.h>

#include "main.h"
#include "theme.h"
#include "glass.h"

uint32_t GLASS_FILL_COLOR;
uint32_t GLASS_BORDER_COLOR;
uint32_t GLASS_SHADOW_COLOR;
uint32_t GLASS_DIM_COLOR;
uint32_t GLASS_TEXT_COLOR;
uint32_t GLASS_TEXT_DIM_COLOR;
uint32_t ACCENT_COLOR;

#define GLASS_BG_WIDTH 192
#define GLASS_BG_HEIGHT 108

typedef struct {
  float x, y, sigma; // position and size in screen fractions
  uint8_t r, g, b;
  float alpha;
} GlassBlob;

typedef struct {
  const char *name;

  // Background gradient (diagonal): start, middle, end
  uint8_t grad[3][3];
  GlassBlob blobs[3];

  uint8_t accent[3];
  uint8_t text[3];
  uint8_t text_dim_alpha;
  uint8_t glass[3];     // glass fill rgb
  uint8_t glass_alpha;
  uint8_t border[3];
  uint8_t border_alpha;
  uint8_t shadow_alpha;
  uint8_t dim[3];
  uint8_t dim_alpha;

  uint8_t image[3];     // image file color
  uint8_t archive[3];   // archive file color
  uint8_t danger[3];    // hex nibble, errors
  uint8_t highlight[3]; // text highlight
  uint8_t marked_alpha;
} GlassStyle;

static const GlassStyle glass_styles[UI_STYLE_COUNT] = {
  // Aurora
  {
    "Aurora",
    { { 11, 18, 38 }, { 27, 20, 70 }, { 13, 43, 62 } },
    { { 0.05f, 0.10f, 0.34f, 56, 189, 248, 0.70f },
      { 0.95f, 0.50f, 0.32f, 124, 58, 237, 0.80f },
      { 0.55f, 1.00f, 0.36f, 6, 182, 212, 0.60f } },
    { 56, 189, 248 },
    { 255, 255, 255 }, 184,
    { 16, 18, 44 }, 82,
    { 255, 255, 255 }, 36,
    92,
    { 5, 8, 22 }, 128,
    { 244, 114, 182 }, { 251, 191, 36 }, { 251, 113, 133 }, { 253, 224, 71 },
    40
  },
  // Frost
  {
    "Frost",
    { { 219, 234, 254 }, { 233, 213, 255 }, { 253, 228, 207 } },
    { { 0.10f, 0.90f, 0.32f, 79, 124, 255, 0.40f },
      { 0.95f, 0.00f, 0.28f, 251, 146, 160, 0.55f },
      { 0.50f, 0.50f, 0.40f, 255, 255, 255, 0.25f } },
    { 79, 124, 255 },
    { 20, 33, 61 }, 184,
    { 255, 255, 255 }, 128,
    { 255, 255, 255 }, 204,
    36,
    { 40, 50, 90 }, 56,
    { 219, 39, 119 }, { 217, 119, 6 }, { 190, 18, 60 }, { 217, 119, 6 },
    26
  },
  // Ember
  {
    "Ember",
    { { 26, 15, 12 }, { 43, 20, 16 }, { 28, 18, 32 } },
    { { 0.35f, 0.00f, 0.34f, 251, 146, 60, 0.60f },
      { 1.00f, 1.00f, 0.32f, 190, 60, 90, 0.65f },
      { 0.00f, 0.90f, 0.28f, 120, 40, 80, 0.45f } },
    { 251, 146, 60 },
    { 255, 247, 237 }, 184,
    { 40, 22, 18 }, 92,
    { 255, 220, 190 }, 41,
    102,
    { 10, 4, 3 }, 128,
    { 249, 168, 212 }, { 252, 211, 77 }, { 251, 113, 133 }, { 253, 224, 71 },
    36
  },
  // Midnight
  {
    "Midnight",
    { { 3, 4, 8 }, { 7, 9, 16 }, { 3, 7, 12 } },
    { { 0.15f, 0.05f, 0.30f, 40, 70, 150, 0.40f },
      { 0.95f, 0.95f, 0.30f, 90, 50, 160, 0.35f },
      { 0.50f, 0.55f, 0.40f, 0, 110, 130, 0.22f } },
    { 94, 234, 212 },
    { 255, 255, 255 }, 176,
    { 12, 14, 24 }, 120,
    { 255, 255, 255 }, 28,
    110,
    { 0, 0, 0 }, 150,
    { 196, 181, 253 }, { 125, 211, 252 }, { 251, 113, 133 }, { 253, 224, 71 },
    34
  },
  // Graphite
  {
    "Graphite",
    { { 22, 23, 27 }, { 33, 35, 41 }, { 20, 22, 27 } },
    { { 0.10f, 0.10f, 0.34f, 110, 125, 150, 0.35f },
      { 0.95f, 0.60f, 0.32f, 90, 100, 130, 0.35f },
      { 0.50f, 1.00f, 0.36f, 140, 150, 170, 0.22f } },
    { 147, 197, 253 },
    { 245, 247, 250 }, 176,
    { 40, 43, 50 }, 130,
    { 255, 255, 255 }, 34,
    100,
    { 8, 9, 12 }, 130,
    { 196, 181, 253 }, { 134, 239, 172 }, { 251, 113, 133 }, { 253, 224, 71 },
    38
  },
  // Forest
  {
    "Forest",
    { { 6, 22, 18 }, { 10, 38, 30 }, { 8, 26, 34 } },
    { { 0.10f, 0.10f, 0.34f, 52, 211, 153, 0.50f },
      { 0.95f, 0.55f, 0.32f, 16, 120, 100, 0.65f },
      { 0.55f, 1.00f, 0.36f, 45, 212, 191, 0.40f } },
    { 52, 211, 153 },
    { 240, 255, 250 }, 184,
    { 10, 36, 30 }, 96,
    { 220, 255, 240 }, 36,
    96,
    { 2, 12, 9 }, 128,
    { 125, 211, 252 }, { 190, 242, 100 }, { 251, 113, 133 }, { 253, 224, 71 },
    38
  },
  // Sunset
  {
    "Sunset",
    { { 28, 12, 40 }, { 58, 20, 62 }, { 20, 16, 50 } },
    { { 0.20f, 0.00f, 0.34f, 251, 113, 133, 0.60f },
      { 0.95f, 0.70f, 0.34f, 168, 85, 247, 0.65f },
      { 0.40f, 1.00f, 0.30f, 251, 146, 120, 0.30f } },
    { 251, 113, 133 },
    { 255, 245, 250 }, 184,
    { 44, 18, 54 }, 92,
    { 255, 220, 240 }, 38,
    98,
    { 12, 4, 20 }, 128,
    { 196, 181, 253 }, { 253, 186, 116 }, { 251, 113, 133 }, { 253, 224, 71 },
    38
  },
  // Sakura (light)
  {
    "Sakura",
    { { 255, 236, 243 }, { 250, 228, 255 }, { 255, 243, 232 } },
    { { 0.10f, 0.90f, 0.32f, 251, 113, 160, 0.40f },
      { 0.95f, 0.05f, 0.28f, 196, 148, 255, 0.45f },
      { 0.50f, 0.50f, 0.40f, 255, 255, 255, 0.28f } },
    { 219, 39, 119 },
    { 60, 28, 52 }, 184,
    { 255, 255, 255 }, 130,
    { 255, 255, 255 }, 204,
    34,
    { 90, 40, 80 }, 52,
    { 124, 58, 237 }, { 190, 24, 93 }, { 190, 18, 60 }, { 217, 119, 6 },
    26
  },
};

static int glass_style = UI_STYLE_AURORA;
static vita2d_texture *glass_bg = NULL;

// Pre-rendered rounded rectangle sizes
static const int glass_radii[] = { 2, 4, 6, 8, 10, 12, 16, 20, 24, 32 };
#define N_GLASS_RADII (sizeof(glass_radii) / sizeof(glass_radii[0]))

static vita2d_texture *fill_tex[N_GLASS_RADII];
static vita2d_texture *ring_tex[N_GLASS_RADII];

static float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

static uint32_t makeColor(const uint8_t *rgb, int alpha) {
  return RGBA8(rgb[0], rgb[1], rgb[2], alpha);
}

static uint32_t withAlpha(uint32_t color, int alpha) {
  return (color & 0x00FFFFFF) | ((uint32_t)(alpha & 0xFF) << 24);
}

// Signed distance to a rounded rectangle of half-size (half, half), corner radius r
static float roundedSdf(float px, float py, float half, float r) {
  float qx = fabsf(px) - (half - r);
  float qy = fabsf(py) - (half - r);
  float mx = qx > 0.0f ? qx : 0.0f;
  float my = qy > 0.0f ? qy : 0.0f;
  float inner = qx > qy ? qx : qy;
  if (inner > 0.0f)
    inner = 0.0f;
  return sqrtf(mx * mx + my * my) + inner - r;
}

static vita2d_texture *createRoundedTexture(int r, int ring) {
  int size = 2 * r + 2;
  vita2d_texture *tex = vita2d_create_empty_texture(size, size);
  if (!tex)
    return NULL;

  uint8_t *data = (uint8_t *)vita2d_texture_get_datap(tex);
  int stride = vita2d_texture_get_stride(tex);
  float half = size / 2.0f;
  float bw = 1.5f;

  int x, y;
  for (y = 0; y < size; y++) {
    uint32_t *row = (uint32_t *)(data + y * stride);
    for (x = 0; x < size; x++) {
      float d = roundedSdf(x + 0.5f - half, y + 0.5f - half, half, (float)r);
      float a;
      if (ring)
        a = clampf(0.5f - (fabsf(d + bw / 2.0f) - bw / 2.0f), 0.0f, 1.0f);
      else
        a = clampf(0.5f - d, 0.0f, 1.0f);
      row[x] = RGBA8(255, 255, 255, (int)(a * 255.0f + 0.5f));
    }
  }

  vita2d_texture_set_filters(tex, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
  return tex;
}

static int pickRadius(float r, float w, float h) {
  float limit = r;
  if (w / 2.0f < limit)
    limit = w / 2.0f;
  if (h / 2.0f < limit)
    limit = h / 2.0f;

  int i, best = -1;
  for (i = 0; i < (int)N_GLASS_RADII; i++) {
    if ((float)glass_radii[i] <= limit)
      best = i;
  }
  return best;
}

static void drawNineSlice(vita2d_texture *tex, int r, float x, float y, float w, float h, uint32_t color, int center) {
  int size = 2 * r + 2;
  float fr = (float)r;
  float mw = w - 2.0f * fr;
  float mh = h - 2.0f * fr;

  // Corners
  vita2d_draw_texture_tint_part(tex, x, y, 0, 0, fr, fr, color);
  vita2d_draw_texture_tint_part(tex, x + w - fr, y, size - fr, 0, fr, fr, color);
  vita2d_draw_texture_tint_part(tex, x, y + h - fr, 0, size - fr, fr, fr, color);
  vita2d_draw_texture_tint_part(tex, x + w - fr, y + h - fr, size - fr, size - fr, fr, fr, color);

  // Edges
  if (mw > 0.0f) {
    vita2d_draw_texture_tint_part_scale(tex, x + fr, y, fr, 0, 2.0f, fr, mw / 2.0f, 1.0f, color);
    vita2d_draw_texture_tint_part_scale(tex, x + fr, y + h - fr, fr, size - fr, 2.0f, fr, mw / 2.0f, 1.0f, color);
  }

  if (mh > 0.0f) {
    vita2d_draw_texture_tint_part_scale(tex, x, y + fr, 0, fr, fr, 2.0f, 1.0f, mh / 2.0f, color);
    vita2d_draw_texture_tint_part_scale(tex, x + w - fr, y + fr, size - fr, fr, fr, 2.0f, 1.0f, mh / 2.0f, color);
  }

  // Center
  if (center && mw > 0.0f && mh > 0.0f)
    vita2d_draw_texture_tint_part_scale(tex, x + fr, y + fr, fr, fr, 2.0f, 2.0f, mw / 2.0f, mh / 2.0f, color);
}

void drawRoundedRect(float x, float y, float w, float h, float r, uint32_t color) {
  if ((color >> 24) == 0 || w <= 0.0f || h <= 0.0f)
    return;

  x = floorf(x + 0.5f);
  y = floorf(y + 0.5f);
  w = floorf(w + 0.5f);
  h = floorf(h + 0.5f);

  int i = pickRadius(r, w, h);
  if (i < 0 || !fill_tex[i]) {
    vita2d_draw_rectangle(x, y, w, h, color);
    return;
  }

  drawNineSlice(fill_tex[i], glass_radii[i], x, y, w, h, color, 1);
}

void drawRoundedBorder(float x, float y, float w, float h, float r, uint32_t color) {
  if ((color >> 24) == 0 || w <= 0.0f || h <= 0.0f)
    return;

  x = floorf(x + 0.5f);
  y = floorf(y + 0.5f);
  w = floorf(w + 0.5f);
  h = floorf(h + 0.5f);

  int i = pickRadius(r, w, h);
  if (i < 0 || !ring_tex[i])
    return;

  drawNineSlice(ring_tex[i], glass_radii[i], x, y, w, h, color, 0);
}

static void drawPanel(float x, float y, float w, float h, float r, uint32_t fill) {
  // Soft shadow: a few growing, very faint rounded rects below the panel
  int i;
  for (i = 3; i >= 1; i--) {
    float grow = i * 3.0f;
    drawRoundedRect(x - grow, y - grow + 5.0f, w + 2.0f * grow, h + 2.0f * grow, r + grow, GLASS_SHADOW_COLOR);
  }

  drawRoundedRect(x, y, w, h, r, fill);

  // Light edge, gives the panel its glassy look
  drawRoundedBorder(x, y, w, h, r, GLASS_BORDER_COLOR);
}

void drawGlassPanel(float x, float y, float w, float h, float r) {
  drawPanel(x, y, w, h, r, GLASS_FILL_COLOR);
}

// Modal panels sit on top of text, so they are much denser than the shell panels
void drawGlassModalPanel(float x, float y, float w, float h, float r) {
  int alpha = GLASS_FILL_COLOR >> 24;
  alpha += (255 - alpha) * 7 / 10;
  drawPanel(x, y, w, h, r, withAlpha(GLASS_FILL_COLOR, alpha));
}

void drawFocusCapsule(float x, float y, float w, float h) {
  float r = h / 2.0f;
  drawRoundedRect(x, y, w, h, r, glassFocusFill());
  drawRoundedBorder(x, y, w, h, r, glassFocusBorder());
}

static int glass_opacity = 1;
static void applyColors(const GlassStyle *s);

void glassSetOpacity(int level) {
  if (level < 0 || level > 2)
    level = 1;
  glass_opacity = level;
  applyColors(&glass_styles[glass_style]);
}

int glassGetOpacity() {
  return glass_opacity;
}

void drawGlassBackground() {
  if (glass_bg && !vitashell_config.flat_background) {
    vita2d_draw_texture_scale(glass_bg, 0.0f, 0.0f,
                              (float)SCREEN_WIDTH / GLASS_BG_WIDTH, (float)SCREEN_HEIGHT / GLASS_BG_HEIGHT);
  } else {
    vita2d_draw_rectangle(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, BACKGROUND_COLOR);
  }
}

void drawGlassDim() {
  vita2d_draw_rectangle(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, GLASS_DIM_COLOR);
}

void drawGlassDialog(float x, float y, float w, float h, float scale) {
  if (scale <= 0.0f)
    return;
  if (scale > 1.0f)
    scale = 1.0f;

  int alpha = (int)((GLASS_DIM_COLOR >> 24) * scale);
  vita2d_draw_rectangle(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, withAlpha(GLASS_DIM_COLOR, alpha));

  float sw = w * scale;
  float sh = h * scale;
  drawGlassModalPanel(x + (w - sw) / 2.0f, y + (h - sh) / 2.0f, sw, sh, 22.0f);
}

static void generateBackground(const GlassStyle *s) {
  if (!glass_bg) {
    glass_bg = vita2d_create_empty_texture(GLASS_BG_WIDTH, GLASS_BG_HEIGHT);
    if (!glass_bg)
      return;
    vita2d_texture_set_filters(glass_bg, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
  }

  uint8_t *data = (uint8_t *)vita2d_texture_get_datap(glass_bg);
  int stride = vita2d_texture_get_stride(glass_bg);
  float aspect = (float)GLASS_BG_WIDTH / GLASS_BG_HEIGHT;

  int x, y, i, c;
  for (y = 0; y < GLASS_BG_HEIGHT; y++) {
    uint32_t *row = (uint32_t *)(data + y * stride);
    for (x = 0; x < GLASS_BG_WIDTH; x++) {
      float fx = (x + 0.5f) / GLASS_BG_WIDTH;
      float fy = (y + 0.5f) / GLASS_BG_HEIGHT;

      // Diagonal gradient
      float t = clampf(fx * 0.6f + fy * 0.4f, 0.0f, 1.0f);
      float col[3];
      for (c = 0; c < 3; c++) {
        if (t < 0.55f)
          col[c] = s->grad[0][c] + (s->grad[1][c] - s->grad[0][c]) * (t / 0.55f);
        else
          col[c] = s->grad[1][c] + (s->grad[2][c] - s->grad[1][c]) * ((t - 0.55f) / 0.45f);
      }

      // Soft light blobs
      for (i = 0; i < 3; i++) {
        const GlassBlob *b = &s->blobs[i];
        float dx = (fx - b->x) * aspect;
        float dy = fy - b->y;
        float sg = b->sigma * 1.3f;
        float k = b->alpha * expf(-(dx * dx + dy * dy) / (2.0f * sg * sg));
        col[0] += (b->r - col[0]) * k;
        col[1] += (b->g - col[1]) * k;
        col[2] += (b->b - col[2]) * k;
      }

      // Tiny ordered noise against banding
      float noise = (float)(((x * 7 + y * 13) ^ (x * y)) & 3) - 1.5f;
      for (c = 0; c < 3; c++)
        col[c] = clampf(col[c] + noise * 0.5f, 0.0f, 255.0f);

      row[x] = RGBA8((int)(col[0] + 0.5f), (int)(col[1] + 0.5f), (int)(col[2] + 0.5f), 255);
    }
  }
}

// Accent palettes: folders/accent, archives, images (0 = style default)
static const uint8_t glass_palettes[][3][3] = {
  { { 56, 189, 248 }, { 45, 212, 191 }, { 167, 139, 250 } },  // Ice
  { { 167, 139, 250 }, { 240, 171, 252 }, { 125, 211, 252 } }, // Violet
  { { 52, 211, 153 }, { 94, 234, 212 }, { 196, 181, 253 } },  // Mint
  { { 251, 113, 133 }, { 253, 164, 175 }, { 147, 197, 253 } }, // Rose
  { { 96, 165, 250 }, { 251, 191, 36 }, { 244, 114, 182 } },  // Azure + gold
  { { 226, 232, 240 }, { 148, 163, 184 }, { 203, 213, 225 } }, // Mono
};
#define N_GLASS_PALETTES ((int)(sizeof(glass_palettes) / sizeof(glass_palettes[0])))

static const char *glass_palette_names[] = {
  "Style default", "Ice", "Violet", "Mint", "Rose", "Azure + Gold", "Mono"
};

static int glass_palette = 0;

static void applyColors(const GlassStyle *s);

void glassSetPalette(int palette) {
  if (palette < 0 || palette > N_GLASS_PALETTES)
    palette = 0;
  glass_palette = palette;
  applyColors(&glass_styles[glass_style]);
}

int glassGetPalette() {
  return glass_palette;
}

const char *glassPaletteName(int palette) {
  if (palette < 0 || palette > N_GLASS_PALETTES)
    palette = 0;
  return glass_palette_names[palette];
}

int glassPaletteCount() {
  return N_GLASS_PALETTES + 1;
}

// Palette color, darkened for light styles so it stays readable
static uint32_t paletteColor(const GlassStyle *s, int slot, const uint8_t *fallback) {
  if (glass_palette <= 0)
    return makeColor(fallback, 255);
  const uint8_t *c = glass_palettes[glass_palette - 1][slot];
  if (s->text[0] < 128) // light styles
    return RGBA8(c[0] * 62 / 100, c[1] * 62 / 100, c[2] * 62 / 100, 255);
  return makeColor(c, 255);
}

static void applyColors(const GlassStyle *s) {
  uint32_t accent = paletteColor(s, 0, s->accent);
  uint32_t text = makeColor(s->text, 255);
  uint32_t text_dim = makeColor(s->text, s->text_dim_alpha);

  ACCENT_COLOR = accent;
  GLASS_TEXT_COLOR = text;
  GLASS_TEXT_DIM_COLOR = text_dim;
  {
    // Panel opacity: 0 = transparent, 1 = normal, 2 = dense
    int a = s->glass_alpha;
    if (glass_opacity == 0)
      a = a * 6 / 10;
    else if (glass_opacity == 2)
      a = a + (255 - a) * 55 / 100;
    GLASS_FILL_COLOR = makeColor(s->glass, a);
  }
  GLASS_BORDER_COLOR = makeColor(s->border, s->border_alpha);
  GLASS_SHADOW_COLOR = RGBA8(0, 0, 0, s->shadow_alpha / 3);
  GLASS_DIM_COLOR = makeColor(s->dim, s->dim_alpha);

  uint32_t image = paletteColor(s, 2, s->image);
  uint32_t archive = paletteColor(s, 1, s->archive);
  uint32_t danger = makeColor(s->danger, 255);
  uint32_t highlight = makeColor(s->highlight, 255);

  // Shell
  BACKGROUND_COLOR = makeColor(s->grad[1], 255);
  TITLE_COLOR = accent;
  PATH_COLOR = text_dim;
  DATE_TIME_COLOR = text;

  // Settings
  SETTINGS_MENU_COLOR = GLASS_FILL_COLOR;
  SETTINGS_MENU_FOCUS_COLOR = withAlpha(accent, 0x47);
  SETTINGS_MENU_TITLE_COLOR = text;
  SETTINGS_MENU_ITEM_COLOR = text_dim;
  SETTINGS_MENU_OPTION_COLOR = accent;

  // File browser
  FOCUS_COLOR = accent;
  FILE_COLOR = text;
  FILE_SYMLINK_COLOR = text;
  FOLDER_SYMLINK_COLOR = text;
  SFO_COLOR = text;
  TXT_COLOR = text;
  FOLDER_COLOR = accent;
  IMAGE_COLOR = image;
  ARCHIVE_COLOR = archive;
  SCROLL_BAR_COLOR = accent;
  SCROLL_BAR_BG_COLOR = withAlpha(text, 0x24);
  MARKED_COLOR = withAlpha(text, s->marked_alpha);

  // Context menu
  CONTEXT_MENU_TEXT_COLOR = text;
  CONTEXT_MENU_FOCUS_COLOR = text;
  CONTEXT_MENU_COLOR = GLASS_FILL_COLOR;
  CONTEXT_MENU_MORE_COLOR = GLASS_FILL_COLOR;
  INVISIBLE_COLOR = withAlpha(text, 0x59);

  // Dialogs
  DIALOG_COLOR = text;
  DIALOG_BG_COLOR = GLASS_FILL_COLOR;
  PROGRESS_BAR_COLOR = accent;
  PROGRESS_BAR_BG_COLOR = withAlpha(text, 0x30);

  // Hex editor
  HEX_COLOR = text;
  HEX_OFFSET_COLOR = accent;
  HEX_NIBBLE_COLOR = danger;

  // Text editor
  TEXT_COLOR = text;
  TEXT_FOCUS_COLOR = accent;
  TEXT_LINE_NUMBER_COLOR = withAlpha(text, 0x80);
  TEXT_LINE_NUMBER_COLOR_FOCUS = text_dim;
  TEXT_HIGHLIGHT_COLOR = highlight;

  // Photo viewer
  PHOTO_ZOOM_COLOR = text;

  // Audio player
  AUDIO_INFO_ASSIGN = accent;
  AUDIO_INFO = text;
  AUDIO_SPEED = text;
  AUDIO_TIME_CURRENT = accent;
  AUDIO_TIME_SLASH = text;
  AUDIO_TIME_TOTAL = text;
  AUDIO_TIME_BAR = accent;
  AUDIO_TIME_BAR_BG = withAlpha(text, 0x30);
}

void glassSetStyle(int style) {
  if (style < 0 || style >= UI_STYLE_COUNT)
    style = UI_STYLE_AURORA;

  glass_style = style;
  applyColors(&glass_styles[style]);
  generateBackground(&glass_styles[style]);
}

int glassGetStyle() {
  return glass_style;
}

const char *glassStyleName(int style) {
  if (style < 0 || style >= UI_STYLE_COUNT)
    return glass_styles[UI_STYLE_AURORA].name;
  return glass_styles[style].name;
}

uint32_t glassFocusColor() {
  int sel = vitashell_config.focus_color;
  if (sel <= 0 || sel >= (int)(sizeof(focus_color_options) / sizeof(focus_color_options[0])))
    return ACCENT_COLOR;
  return (uint32_t)focus_color_options[sel];
}

uint32_t glassFocusFill() {
  return withAlpha(glassFocusColor(), 0x47);
}

uint32_t glassFocusBorder() {
  return withAlpha(glassFocusColor(), 0xB8);
}

void glassInit(int style) {
  int i;
  for (i = 0; i < (int)N_GLASS_RADII; i++) {
    if (!fill_tex[i])
      fill_tex[i] = createRoundedTexture(glass_radii[i], 0);
    if (!ring_tex[i])
      ring_tex[i] = createRoundedTexture(glass_radii[i], 1);
  }

  glass_opacity = vitashell_config.glass_opacity;
  glassSetStyle(style);
  glassSetPalette(vitashell_config.accent_palette);
}

void glassFinish() {
  int i;
  for (i = 0; i < (int)N_GLASS_RADII; i++) {
    if (fill_tex[i]) {
      vita2d_free_texture(fill_tex[i]);
      fill_tex[i] = NULL;
    }
    if (ring_tex[i]) {
      vita2d_free_texture(ring_tex[i]);
      ring_tex[i] = NULL;
    }
  }

  if (glass_bg) {
    vita2d_free_texture(glass_bg);
    glass_bg = NULL;
  }
}
