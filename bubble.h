#ifndef __BUBBLE_H__
#define __BUBBLE_H__

// Prepares sce_sys (param.sfo/icon0 taken from EBOOT.PBP if missing) and promotes the
// PSP/PS1 game folder so it appears as a LiveArea bubble. Returns <0 on error.
int createPspBubble(const char *game_dir);

#endif
