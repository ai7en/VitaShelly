#ifndef __WEBSHARE_H__
#define __WEBSHARE_H__

// Wi-Fi file transfer: small HTTP server (browse, download, upload) with a
// secret token in the URL, plus an overlay showing the address and a QR code.
void webshareStart(void);
int webshareActive(void);
void webshareCtrl(void);
void drawWebshare(void);

#endif
