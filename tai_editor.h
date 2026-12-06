#ifndef __TAI_EDITOR_H__
#define __TAI_EDITOR_H__

// Editor for the taiHEN plugin list (ur0:tai/config.txt): enable/disable, remove,
// reorder and add plugins, with a backup of the old file on every save.
void taiEditorStart(void);
int taiEditorActive(void);
void taiEditorCtrl(void);
void drawTaiEditor(void);

#endif
