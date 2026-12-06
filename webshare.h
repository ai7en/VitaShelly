#ifndef __WEBSHARE_H__
#define __WEBSHARE_H__

// Wi-Fi file transfer: small HTTP server (browse, download, upload) with a
// secret token in the URL, plus an overlay showing the address and a QR code.
void webshareStart(void);
// Single-file mode: serves only this file at a secret URL (QR code on screen)
void webshareStartFile(const char *path);
int webshareActive(void);
void webshareCtrl(void);
void drawWebshare(void);

#endif
