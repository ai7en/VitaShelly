#ifndef __LOGGER_H__
#define __LOGGER_H__

// Appends a timestamped line to ux0:VitaShelly/log.txt (rotated at ~200 KB).
void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#define vsLog(...) logf_(__VA_ARGS__)

#endif
