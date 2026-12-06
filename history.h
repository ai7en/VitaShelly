#ifndef __HISTORY_H__
#define __HISTORY_H__

// Activity history (ux0:VitaShelly/history.txt): what the queue, the web page and
// the plugin editor did, with the time and the result.
// result: 0 = ok, 1 = cancelled, <0 = error code
void historyAdd(const char *text, int result);

void historyStartView(void);
int historyActive(void);
void historyCtrl(void);
void drawHistory(void);

#endif
