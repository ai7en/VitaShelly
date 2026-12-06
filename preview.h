#ifndef __PREVIEW_H__
#define __PREVIEW_H__

// Draws the LiveArea icon of the focused game folder / VPK as a small card.
void drawCoverPreview(void);

// Icon of a VPK/ZIP/PBP as PNG bytes (malloc'ed, caller frees); NULL if there is none
void *previewReadIcon(const char *path, int *size);

// Right arrow in the file browser: hide / show the image preview window
void togglePreviewHidden(void);

#endif
