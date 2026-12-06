/*
  VitaShelly
  Small persistent log, so failures can be read later instead of photographed.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "logger.h"

#include <stdarg.h>
#include <psp2/rtc.h>

#define LOG_FILE "ux0:VitaShelly/log.txt"
#define LOG_OLD  "ux0:VitaShelly/log.old.txt"
#define LOG_MAX  (200 * 1024)

static volatile int log_lock = 0;
static int checked = 0;

void logf_(const char *fmt, ...) {
  while (__sync_lock_test_and_set(&log_lock, 1))
    sceKernelDelayThread(1000);

  if (!checked) {
    checked = 1;
    sceIoMkdir("ux0:VitaShelly", 0777);
    SceIoStat st;
    if (sceIoGetstat(LOG_FILE, &st) >= 0 && st.st_size > LOG_MAX) {
      sceIoRemove(LOG_OLD);
      sceIoRename(LOG_FILE, LOG_OLD);
    }
  }

  SceUID fd = sceIoOpen(LOG_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
  if (fd >= 0) {
    SceDateTime t;
    sceRtcGetCurrentClockLocalTime(&t);

    char line[640];
    int n = snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d:%02d  ", t.year, t.month, t.day,
                     t.hour, t.minute, t.second);

    va_list ap;
    va_start(ap, fmt);
    n += vsnprintf(line + n, sizeof(line) - n - 2, fmt, ap);
    va_end(ap);

    if (n > (int)sizeof(line) - 2)
      n = sizeof(line) - 2;
    line[n++] = '\n';
    sceIoWrite(fd, line, n);
    sceIoClose(fd);
  }

  __sync_lock_release(&log_lock);
}
