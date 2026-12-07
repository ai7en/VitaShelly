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

#ifndef __GLASS_H__
#define __GLASS_H__

#include <stdint.h>
#include <vita2d.h>

enum UiStyles {
  UI_STYLE_AURORA, // dark, cold glass (default)
  UI_STYLE_FROST,  // light frosted glass
  UI_STYLE_EMBER,  // warm dark glass
  UI_STYLE_MIDNIGHT, // near-black (OLED friendly)
  UI_STYLE_GRAPHITE, // neutral dark grey
  UI_STYLE_FOREST,   // dark green
  UI_STYLE_SUNSET,   // dark magenta / coral
  UI_STYLE_SAKURA,   // light pink
  UI_STYLE_OCEAN,    // deep blue / teal
  UI_STYLE_AMETHYST, // dark purple
  UI_STYLE_CRIMSON,  // dark red
  UI_STYLE_MOCHA,    // warm brown
  UI_STYLE_MINT,     // light green
  UI_STYLE_LAVENDER, // light violet
  UI_STYLE_COUNT
};

// Glass colors (set by the active style)
extern uint32_t GLASS_FILL_COLOR;
extern uint32_t GLASS_BORDER_COLOR;
extern uint32_t GLASS_SHADOW_COLOR;
extern uint32_t GLASS_DIM_COLOR;
extern uint32_t GLASS_TEXT_COLOR;
extern uint32_t GLASS_TEXT_DIM_COLOR;
extern uint32_t ACCENT_COLOR;

// Initializes the glass module and applies the style (also sets all theme colors)
void glassInit(int style);
void glassFinish();

// Applies a style at runtime (regenerates background, updates theme colors)
void glassSetStyle(int style);
int glassGetStyle();
void glassSetPalette(int palette);
int glassGetPalette();
void glassSetOpacity(int level); // 0..4: clear, transparent, normal, dense, solid
int glassGetOpacity();
void glassSetBlur(int level);    // 0..2: sharp, soft, very soft (background)
int glassGetBlur();
void glassSetAcrylic(int level); // 0..2: off, light grain, strong grain
int glassGetAcrylic();
const char *glassPaletteName(int palette);
int glassPaletteCount();
const char *glassStyleName(int style);

// Focus color: accent of the style, or the user selected focus color
uint32_t glassFocusColor();
uint32_t glassFocusFill();
uint32_t glassFocusBorder();

// Primitives. Radius is clamped to what fits and to the available pre-rendered sizes.
void drawRoundedRect(float x, float y, float w, float h, float r, uint32_t color);
void drawRoundedBorder(float x, float y, float w, float h, float r, uint32_t color);

// Translucent panel with soft shadow, fill and 1px border
void drawGlassPanel(float x, float y, float w, float h, float r);

// Denser variant for modal elements (menus, dialogs) that cover text
void drawGlassModalPanel(float x, float y, float w, float h, float r);

// Highlight capsule for the focused row
void drawFocusCapsule(float x, float y, float w, float h);

// Full screen blurred background of the active style
void drawGlassBackground();

// Dim everything behind a modal element
void drawGlassDim();

// Dialog panel that grows from its center (scale 0..1), with dimmed background
void drawGlassDialog(float x, float y, float w, float h, float scale);

#endif
