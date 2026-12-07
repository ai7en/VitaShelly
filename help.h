#ifndef __HELP_H__
#define __HELP_H__

// Hotkey reminder: a full help screen (More > Hotkeys) and a small panel that pops up
// while the Left button (shortcut modifier) is held.
void helpStart(void);
int helpActive(void);
void helpCtrl(void);
void drawHelp(void);

// Call every frame from the browser loop: shows the hint after Left is held for a moment
void drawHelpHint(int allowed);

#endif
