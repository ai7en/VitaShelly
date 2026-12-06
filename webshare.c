#define _GNU_SOURCE
/*
  VitaShelly
  Wi-Fi file transfer over HTTP.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "file.h"
#include "utils.h"
#include "glass.h"
#include "theme.h"
#include "logger.h"
#include "qrgen.h"
#include "webshare.h"
#include "webshare_page.h"
#include "preview.h"
#include "history.h"

#include <vita2d.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/rtc.h>

#define WS_PORT 8080
#define WS_BUF (64 * 1024)
#define WS_HDR 4096
#define WS_LIST_MAX (1024 * 1024)

static const char *roots[] = { "ux0:", "uma0:", "imc0:", "xmc0:" };

static SceUID thread_id = -1;
static volatile int stop_flag = 0;
static volatile int thread_done = 1;
static int shown = 0; // overlay visible
static int lock_taken = 0;

static char token[17];
static char ip[32];
static char url[96];
static uint8_t qr[QRGEN_MAX_SIZE * QRGEN_MAX_SIZE];
static int qr_size = 0;
static char status[160];
static char error_msg[96];

static volatile uint64_t bytes_in = 0, bytes_out = 0;
static volatile int requests = 0;
static volatile uint64_t cur_done = 0, cur_total = 0;
static char cur_name[128];
static int listen_fd = -1;
static char share_file[MAX_PATH_LENGTH]; // single-file mode: only this file is served

// ---------------------------------------------------------------- helpers

static int sendAll(int fd, const void *buf, int len) {
  const char *p = buf;
  while (len > 0) {
    if (stop_flag)
      return -1;
    int n = sceNetSend(fd, p, len, 0);
    if (n <= 0)
      return -1;
    p += n;
    len -= n;
  }
  return 0;
}

static void sendReply(int fd, int code, const char *reason, const char *type, const void *body, int len) {
  char h[256];
  int n = snprintf(h, sizeof(h),
                   "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\n"
                   "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                   code, reason, type, len);
  if (sendAll(fd, h, n) == 0 && len > 0)
    sendAll(fd, body, len);
}

static void sendError(int fd, int code, const char *reason) {
  sendReply(fd, code, reason, "text/plain", reason, (int)strlen(reason));
}

static int hexVal(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static void urlDecode(const char *s, int slen, char *out, int outsz) {
  int o = 0, i;
  for (i = 0; i < slen && o < outsz - 1; i++) {
    if (s[i] == '%' && i + 2 < slen + 0 && hexVal(s[i + 1]) >= 0 && hexVal(s[i + 2]) >= 0) {
      out[o++] = (char)(hexVal(s[i + 1]) * 16 + hexVal(s[i + 2]));
      i += 2;
    } else if (s[i] == '+') {
      out[o++] = ' ';
    } else {
      out[o++] = s[i];
    }
  }
  out[o] = '\0';
}

// Finds name=value in a query string
static int getParam(const char *query, const char *name, char *out, int outsz) {
  int nl = (int)strlen(name);
  const char *p = query;
  out[0] = '\0';
  while (p && *p) {
    const char *end = strchr(p, '&');
    int len = end ? (int)(end - p) : (int)strlen(p);
    if (len > nl && p[nl] == '=' && strncmp(p, name, nl) == 0) {
      urlDecode(p + nl + 1, len - nl - 1, out, outsz);
      return 1;
    }
    p = end ? end + 1 : NULL;
  }
  return 0;
}

// Only whole-path shapes like ux0:/folder/file are allowed, never "..".
static int pathAllowed(const char *p) {
  int i, ok = 0;
  for (i = 0; i < 4; i++) {
    size_t l = strlen(roots[i]);
    if (strncmp(p, roots[i], l) == 0 && (p[l] == '/' || p[l] == '\0')) {
      ok = 1;
      break;
    }
  }
  if (!ok || strchr(p, '\\') || strlen(p) >= MAX_PATH_LENGTH - 2)
    return 0;
  const char *s = p;
  while ((s = strstr(s, "..")) != NULL) {
    int starts = (s == p) || s[-1] == '/';
    int ends = s[2] == '\0' || s[2] == '/';
    if (starts && ends)
      return 0;
    s += 2;
  }
  return 1;
}

static int nameAllowed(const char *n) {
  if (!n[0] || strlen(n) > 200 || strchr(n, '/') || strchr(n, '\\') || strchr(n, ':'))
    return 0;
  if (strcmp(n, ".") == 0 || strcmp(n, "..") == 0)
    return 0;
  return 1;
}

typedef struct { char *buf; int len, cap; } Out;

static void outAdd(Out *o, const char *s, int n) {
  if (o->len + n + 1 > o->cap || !o->buf)
    return;
  memcpy(o->buf + o->len, s, n);
  o->len += n;
  o->buf[o->len] = '\0';
}

static void outJsonStr(Out *o, const char *s) {
  outAdd(o, "\"", 1);
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') {
      char t[2] = { '\\', (char)c };
      outAdd(o, t, 2);
    } else if (c < 0x20) {
      outAdd(o, " ", 1);
    } else {
      outAdd(o, (const char *)&c, 1);
    }
  }
  outAdd(o, "\"", 1);
}

// ---------------------------------------------------------------- handlers

static void handleList(int fd, const char *query) {
  char path[MAX_PATH_LENGTH];
  getParam(query, "p", path, sizeof(path));

  Out o = { malloc(WS_LIST_MAX), 0, WS_LIST_MAX };
  if (!o.buf) {
    sendError(fd, 500, "Out of memory");
    return;
  }
  o.buf[0] = '\0';
  int trunc = 0, i, n = 0;
  char tmp[64];

  if (path[0] == '\0') {
    outAdd(&o, "{\"path\":\"\",\"items\":[", 21);
    for (i = 0; i < 4; i++) {
      SceUID d = sceIoDopen(roots[i]);
      if (d < 0)
        continue;
      sceIoDclose(d);
      if (n++)
        outAdd(&o, ",", 1);
      outAdd(&o, "{\"n\":", 5);
      outJsonStr(&o, roots[i]);
      outAdd(&o, ",\"d\":1,\"s\":0}", 13);
    }
  } else {
    if (!pathAllowed(path)) {
      free(o.buf);
      sendError(fd, 403, "Forbidden");
      return;
    }
    // Normalise: directory path ends with "/"
    size_t pl = strlen(path);
    if (path[pl - 1] != '/' && pl < sizeof(path) - 1) {
      path[pl++] = '/';
      path[pl] = '\0';
    }
    SceUID d = sceIoDopen(path);
    if (d < 0) {
      free(o.buf);
      sendError(fd, 404, "Not found");
      return;
    }
    outAdd(&o, "{\"path\":", 8);
    outJsonStr(&o, path);
    outAdd(&o, ",\"items\":[", 10);

    SceIoDirent ent;
    memset(&ent, 0, sizeof(ent));
    while (sceIoDread(d, &ent) > 0) {
      if (strcmp(ent.d_name, ".") == 0 || strcmp(ent.d_name, "..") == 0) {
        memset(&ent, 0, sizeof(ent));
        continue;
      }
      if (o.len + 600 > o.cap) {
        trunc = 1;
        break;
      }
      if (n++)
        outAdd(&o, ",", 1);
      outAdd(&o, "{\"n\":", 5);
      outJsonStr(&o, ent.d_name);
      snprintf(tmp, sizeof(tmp), ",\"d\":%d,\"s\":%llu}", SCE_S_ISDIR(ent.d_stat.st_mode) ? 1 : 0,
               (unsigned long long)ent.d_stat.st_size);
      outAdd(&o, tmp, (int)strlen(tmp));
      memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(d);
  }
  snprintf(tmp, sizeof(tmp), "],\"trunc\":%d}", trunc);
  outAdd(&o, tmp, (int)strlen(tmp));

  sendReply(fd, 200, "OK", "application/json; charset=utf-8", o.buf, o.len);
  bytes_out += o.len;
  free(o.buf);
}

static void sendFile(int fd, const char *path, char *buf) {
  if (!pathAllowed(path) || path[strlen(path) - 1] == '/') {
    sendError(fd, 403, "Forbidden");
    return;
  }

  SceUID f = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (f < 0) {
    sendError(fd, 404, "Not found");
    return;
  }
  int64_t size = sceIoLseek(f, 0, SCE_SEEK_END);
  sceIoLseek(f, 0, SCE_SEEK_SET);
  if (size < 0) {
    sceIoClose(f);
    sendError(fd, 500, "Read error");
    return;
  }

  const char *base = strrchr(path, '/');
  base = base ? base + 1 : path;
  snprintf(cur_name, sizeof(cur_name), "%s", base);
  cur_total = (uint64_t)size;
  cur_done = 0;

  char name[160];
  int o = 0, i;
  for (i = 0; base[i] && o < (int)sizeof(name) - 4; i++) {
    unsigned char c = (unsigned char)base[i];
    if (c < 0x20 || c == '"' || c == '\\' || c >= 0x7F)
      name[o++] = '_';
    else
      name[o++] = (char)c;
  }
  name[o] = '\0';

  char h[512];
  int n = snprintf(h, sizeof(h),
                   "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                   "Content-Length: %lld\r\nContent-Disposition: attachment; filename=\"%s\"\r\n"
                   "Connection: close\r\n\r\n",
                   (long long)size, name);
  int ok = sendAll(fd, h, n) == 0;
  while (ok && !stop_flag) {
    int r = sceIoRead(f, buf, WS_BUF);
    if (r <= 0)
      break;
    if (sendAll(fd, buf, r) != 0) {
      ok = 0;
      break;
    }
    bytes_out += r;
    cur_done += r;
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
  }
  sceIoClose(f);
  vsLog("web download %s (%llu bytes) %s", path, (unsigned long long)cur_done, ok ? "ok" : "aborted");
  {
    char ht[MAX_PATH_LENGTH + 24];
    snprintf(ht, sizeof(ht), "Web: download %s", path);
    historyAdd(ht, ok ? 0 : 1);
  }
}

static void handleDownload(int fd, const char *query, char *buf) {
  char path[MAX_PATH_LENGTH];
  getParam(query, "p", path, sizeof(path));
  sendFile(fd, path, buf);
}

static int sendFileOps(int fd, int res) {
  if (res >= 0)
    sendReply(fd, 200, "OK", "text/plain", "OK", 2);
  else
    sendError(fd, 500, "Operation failed");
  return res;
}

static void handleMkdir(int fd, const char *query) {
  char dir[MAX_PATH_LENGTH], name[256], path[MAX_PATH_LENGTH + 260];
  getParam(query, "p", dir, sizeof(dir));
  getParam(query, "n", name, sizeof(name));
  if (!pathAllowed(dir) || !nameAllowed(name)) {
    sendError(fd, 403, "Forbidden");
    return;
  }
  size_t dl = strlen(dir);
  snprintf(path, sizeof(path), "%s%s%s", dir, dir[dl - 1] == '/' ? "" : "/", name);
  int r = sceIoMkdir(path, 0777);
  vsLog("web mkdir %s -> 0x%08X", path, r);
  {
    char ht[MAX_PATH_LENGTH + 24];
    snprintf(ht, sizeof(ht), "Web: new folder %s", path);
    historyAdd(ht, r < 0 ? r : 0);
  }
  sendFileOps(fd, r);
}

static int isRootPath(const char *p) {
  int i;
  for (i = 0; i < 4; i++) {
    size_t l = strlen(roots[i]);
    if (strncmp(p, roots[i], l) == 0 && (p[l] == '\0' || (p[l] == '/' && p[l + 1] == '\0')))
      return 1;
  }
  return 0;
}

static void handleRename(int fd, const char *query) {
  char path[MAX_PATH_LENGTH], name[256], dst[MAX_PATH_LENGTH + 260];
  getParam(query, "p", path, sizeof(path));
  getParam(query, "n", name, sizeof(name));
  size_t pl = strlen(path);
  while (pl > 1 && path[pl - 1] == '/')
    path[--pl] = '\0';
  if (!pathAllowed(path) || isRootPath(path) || !nameAllowed(name)) {
    sendError(fd, 403, "Forbidden");
    return;
  }
  snprintf(dst, sizeof(dst), "%s", path);
  char *sl = strrchr(dst, '/');
  if (!sl) {
    sendError(fd, 403, "Forbidden");
    return;
  }
  snprintf(sl + 1, sizeof(dst) - (sl + 1 - dst), "%s", name);
  if (checkFileExist(dst) || checkFolderExist(dst)) {
    sendError(fd, 409, "Already exists");
    return;
  }
  int r = sceIoRename(path, dst);
  vsLog("web rename %s -> %s: 0x%08X", path, dst, r);
  {
    char ht[2 * MAX_PATH_LENGTH + 24];
    snprintf(ht, sizeof(ht), "Web: rename %s to %s", path, name);
    historyAdd(ht, r < 0 ? r : 0);
  }
  sendFileOps(fd, r);
}

static void handleDelete(int fd, const char *query) {
  char path[MAX_PATH_LENGTH];
  getParam(query, "p", path, sizeof(path));
  size_t pl = strlen(path);
  while (pl > 1 && path[pl - 1] == '/')
    path[--pl] = '\0';
  if (!pathAllowed(path) || isRootPath(path)) {
    sendError(fd, 403, "Forbidden");
    return;
  }
  int r = removePath(path, NULL);
  vsLog("web delete %s -> %d", path, r);
  {
    char ht[MAX_PATH_LENGTH + 24];
    snprintf(ht, sizeof(ht), "Web: delete %s", path);
    historyAdd(ht, r > 0 ? 0 : -1);
  }
  sendFileOps(fd, r > 0 ? 0 : -1);
}

static void handleIcon(int fd, const char *query) {
  char path[MAX_PATH_LENGTH];
  getParam(query, "p", path, sizeof(path));
  if (!pathAllowed(path)) {
    sendError(fd, 403, "Forbidden");
    return;
  }
  int size = 0;
  void *png = previewReadIcon(path, &size);
  if (!png || size <= 0) {
    free(png);
    sendError(fd, 404, "No icon");
    return;
  }
  sendReply(fd, 200, "OK", "image/png", png, size);
  bytes_out += size;
  free(png);
}

// head/hlen: bytes of the body that were already received together with the header
static void handleUpload(int fd, const char *query, long long clen, const char *head, int hlen, char *buf) {
  char dir[MAX_PATH_LENGTH], name[256], path[MAX_PATH_LENGTH + 260], tmp[MAX_PATH_LENGTH + 270];
  getParam(query, "p", dir, sizeof(dir));
  getParam(query, "n", name, sizeof(name));

  if (!pathAllowed(dir) || !nameAllowed(name)) {
    sendError(fd, 403, "Forbidden");
    return;
  }
  if (clen < 0) {
    sendError(fd, 411, "Length required");
    return;
  }
  size_t dl = strlen(dir);
  snprintf(path, sizeof(path), "%s%s%s", dir, dir[dl - 1] == '/' ? "" : "/", name);
  snprintf(tmp, sizeof(tmp), "%s.part", path);

  SceUID f = sceIoOpen(tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (f < 0) {
    vsLog("web upload cannot open %s -> 0x%08X", tmp, f);
    sendError(fd, 500, "Cannot create file");
    return;
  }

  snprintf(cur_name, sizeof(cur_name), "%s", name);
  cur_total = (uint64_t)clen;
  cur_done = 0;

  long long left = clen;
  int ok = 1;

  if (hlen > 0) {
    if (hlen > left)
      hlen = (int)left;
    if (sceIoWrite(f, head, hlen) != hlen)
      ok = 0;
    left -= hlen;
    cur_done += hlen;
    bytes_in += hlen;
  }
  while (ok && left > 0 && !stop_flag) {
    int want = left > WS_BUF ? WS_BUF : (int)left;
    int r = sceNetRecv(fd, buf, want, 0);
    if (r <= 0) {
      ok = 0;
      break;
    }
    if (sceIoWrite(f, buf, r) != r) {
      ok = 0;
      break;
    }
    left -= r;
    cur_done += r;
    bytes_in += r;
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
  }
  sceIoClose(f);

  if (ok && left == 0) {
    sceIoRemove(path);
    int rr = sceIoRename(tmp, path);
    if (rr < 0) {
      sceIoRemove(tmp);
      vsLog("web upload rename failed 0x%08X", rr);
      sendError(fd, 500, "Rename failed");
    } else {
      sendReply(fd, 200, "OK", "text/plain", "OK", 2);
      vsLog("web upload %s (%lld bytes) ok", path, clen);
      {
        char ht[MAX_PATH_LENGTH + 280];
        snprintf(ht, sizeof(ht), "Web: upload %s", path);
        historyAdd(ht, 0);
      }
    }
  } else {
    sceIoRemove(tmp);
    vsLog("web upload %s aborted (%lld bytes left)", path, left);
    sendError(fd, 500, "Upload failed");
  }
}

// ---------------------------------------------------------------- server

static void handleClient(int fd, char *buf) {
  char hdr[WS_HDR];
  int got = 0, end = -1;

  while (got < WS_HDR - 1 && !stop_flag) {
    int r = sceNetRecv(fd, hdr + got, WS_HDR - 1 - got, 0);
    if (r <= 0)
      return;
    got += r;
    hdr[got] = '\0';
    char *e = strstr(hdr, "\r\n\r\n");
    if (e) {
      end = (int)(e - hdr) + 4;
      break;
    }
  }
  if (end < 0) {
    sendError(fd, 431, "Header too large");
    return;
  }
  requests++;

  char method[8] = "", target[1500] = "";
  if (sscanf(hdr, "%7s %1499s", method, target) != 2) {
    sendError(fd, 400, "Bad request");
    return;
  }

  long long clen = -1;
  const char *cl = strcasestr(hdr, "\r\nContent-Length:");
  if (cl)
    clen = atoll(cl + 17);

  // Token check: /<token>/...
  char expect[32];
  snprintf(expect, sizeof(expect), "/%s", token);
  size_t el = strlen(expect);
  if (strncmp(target, expect, el) != 0 || (target[el] != '/' && target[el] != '\0' && target[el] != '?')) {
    sendError(fd, 403, "Forbidden");
    return;
  }
  char *rest = target + el;
  if (*rest == '\0' && !share_file[0]) {
    // Redirect so relative URLs in the page work
    char h[200];
    int n = snprintf(h, sizeof(h), "HTTP/1.1 302 Found\r\nLocation: %s/\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", expect);
    sendAll(fd, h, n);
    return;
  }

  if (share_file[0]) {
    // Single-file mode: any valid request downloads the shared file, nothing else is reachable
    if (strcmp(method, "GET") == 0)
      sendFile(fd, share_file, buf);
    else
      sendError(fd, 403, "Forbidden");
    return;
  }

  char *query = strchr(rest, '?');
  if (query)
    *query++ = '\0';
  else
    query = rest + strlen(rest);

  if (strcmp(method, "GET") == 0 && strcmp(rest, "/") == 0) {
    sendReply(fd, 200, "OK", "text/html; charset=utf-8", webshare_page, (int)sizeof(webshare_page));
    bytes_out += sizeof(webshare_page);
  } else if (strcmp(method, "GET") == 0 && strcmp(rest, "/api/ls") == 0) {
    handleList(fd, query);
  } else if (strcmp(method, "GET") == 0 && strcmp(rest, "/api/dl") == 0) {
    handleDownload(fd, query, buf);
  } else if (strcmp(method, "GET") == 0 && strcmp(rest, "/api/icon") == 0) {
    handleIcon(fd, query);
  } else if (strcmp(method, "POST") == 0 && strcmp(rest, "/api/mkdir") == 0) {
    handleMkdir(fd, query);
  } else if (strcmp(method, "POST") == 0 && strcmp(rest, "/api/rename") == 0) {
    handleRename(fd, query);
  } else if (strcmp(method, "POST") == 0 && strcmp(rest, "/api/rm") == 0) {
    handleDelete(fd, query);
  } else if ((strcmp(method, "PUT") == 0 || strcmp(method, "POST") == 0) && strcmp(rest, "/api/up") == 0) {
    handleUpload(fd, query, clen, hdr + end, got - end, buf);
  } else {
    sendError(fd, 404, "Not found");
  }
}

static int serverThread(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  char *buf = malloc(WS_BUF);
  int one = 1, zero = 0;

  int s = sceNetSocket("vitashelly_web", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
  if (s < 0 || !buf) {
    snprintf(error_msg, sizeof(error_msg), "Cannot create socket (0x%08X)", s);
    goto out;
  }
  sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &one, sizeof(one));

  SceNetSockaddrIn addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = SCE_NET_AF_INET;
  addr.sin_port = sceNetHtons(WS_PORT);
  addr.sin_addr.s_addr = 0;

  int r = sceNetBind(s, (SceNetSockaddr *)&addr, sizeof(addr));
  if (r < 0) {
    snprintf(error_msg, sizeof(error_msg), "Port %d is busy (0x%08X)", WS_PORT, r);
    goto out;
  }
  if (sceNetListen(s, 4) < 0) {
    snprintf(error_msg, sizeof(error_msg), "Listen failed");
    goto out;
  }
  sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
  listen_fd = s;
  vsLog("web server started at %s", url);

  while (!stop_flag) {
    SceNetSockaddrIn ca;
    unsigned int cl = sizeof(ca);
    int c = sceNetAccept(s, (SceNetSockaddr *)&ca, &cl);
    if (c < 0) {
      sceKernelDelayThread(30 * 1000);
      continue;
    }
    int tmo = 2 * 1000 * 1000;
    sceNetSetsockopt(c, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &zero, sizeof(zero));
    sceNetSetsockopt(c, SCE_NET_SOL_SOCKET, SCE_NET_SO_RCVTIMEO, &tmo, sizeof(tmo));
    sceNetSetsockopt(c, SCE_NET_SOL_SOCKET, SCE_NET_SO_SNDTIMEO, &tmo, sizeof(tmo));
    handleClient(c, buf);
    sceNetSocketClose(c);
    cur_name[0] = '\0';
    cur_total = cur_done = 0;
  }

out:
  if (s >= 0)
    sceNetSocketClose(s);
  listen_fd = -1;
  free(buf);
  vsLog("web server stopped");
  thread_done = 1;
  return sceKernelExitDeleteThread(0);
}

// ---------------------------------------------------------------- UI

static void makeToken(void) {
  uint64_t t = sceKernelGetProcessTimeWide();
  SceRtcTick rt;
  sceRtcGetCurrentTick(&rt);
  uint64_t x = t * 6364136223846793005ULL + rt.tick + 1442695040888963407ULL;
  int i;
  for (i = 0; i < 16; i++) {
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    token[i] = "0123456789abcdef"[(x * 2685821657736338717ULL) >> 60];
  }
  token[16] = '\0';
}

static void startCommon(void);

void webshareStart(void) {
  if (shown)
    return;
  share_file[0] = '\0';
  startCommon();
}

void webshareStartFile(const char *path) {
  if (shown)
    return;
  if (!pathAllowed(path)) {
    shown = 1;
    share_file[0] = '\0';
    url[0] = '\0';
    qr_size = 0;
    thread_done = 1;
    snprintf(error_msg, sizeof(error_msg), "This location cannot be shared");
    return;
  }
  snprintf(share_file, sizeof(share_file), "%s", path);
  startCommon();
}

static void startCommon(void) {
  shown = 1;
  error_msg[0] = '\0';
  url[0] = '\0';
  qr_size = 0;
  bytes_in = bytes_out = 0;
  requests = 0;

  SceNetCtlInfo info;
  memset(&info, 0, sizeof(info));
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) < 0 || info.ip_address[0] == '\0') {
    snprintf(error_msg, sizeof(error_msg), "Not connected to Wi-Fi");
    thread_done = 1;
    return;
  }
  snprintf(ip, sizeof(ip), "%s", info.ip_address);
  makeToken();
  if (share_file[0])
    snprintf(url, sizeof(url), "http://%s:%d/%s/f", ip, WS_PORT, token);
  else
    snprintf(url, sizeof(url), "http://%s:%d/%s/", ip, WS_PORT, token);
  qr_size = qrgenEncode(url, qr);

  stop_flag = 0;
  thread_done = 0;
  thread_id = sceKernelCreateThread("webshare", serverThread, 0x40, 0x10000, 0, 0, NULL);
  if (thread_id < 0) {
    snprintf(error_msg, sizeof(error_msg), "Cannot start server thread");
    thread_done = 1;
    return;
  }
  powerLock();
  lock_taken = 1;
  sceKernelStartThread(thread_id, 0, NULL);
}

int webshareActive(void) {
  return shown;
}

static void finish(void) {
  if (lock_taken) {
    powerUnlock();
    lock_taken = 0;
  }
  thread_id = -1;
  if (!error_msg[0])
    shown = 0;
}

void webshareCtrl(void) {
  if (thread_done && thread_id >= 0)
    finish();

  if (pressed_pad[PAD_CANCEL]) {
    if (thread_done) {
      shown = 0;
    } else {
      stop_flag = 1; // overlay closes when the thread has ended
    }
  }
}

void drawWebshare(void) {
  if (!shown)
    return;

  if (thread_done && thread_id >= 0)
    finish();
  if (!shown)
    return;

  const float x = 130.0f, y = 70.0f, w = 700.0f, h = 400.0f;
  drawGlassModalPanel(x, y, w, h, 20.0f);

  pgf_draw_text(x + 24.0f, y + 12.0f, ACCENT_COLOR, share_file[0] ? "Send file" : "Web transfer");

  if (error_msg[0]) {
    pgf_draw_text(x + 24.0f, y + 60.0f, GLASS_TEXT_COLOR, error_msg);
    pgf_draw_text(x + 24.0f, y + h - 34.0f, GLASS_TEXT_DIM_COLOR, "Circle: close");
    return;
  }

  // QR code on a white tile
  if (qr_size > 0) {
    int cell = 250 / (qr_size + 8);
    if (cell < 2) cell = 2;
    float tile = (float)(qr_size + 8) * cell;
    float tx = x + 24.0f, ty = y + 50.0f;
    vita2d_draw_rectangle(tx, ty, tile, tile, RGBA8(255, 255, 255, 255));
    int mx, my;
    for (my = 0; my < qr_size; my++)
      for (mx = 0; mx < qr_size; mx++)
        if (qr[my * qr_size + mx])
          vita2d_draw_rectangle(tx + (mx + 4) * cell, ty + (my + 4) * cell, cell, cell, RGBA8(0, 0, 0, 255));
  }

  float rx = x + 300.0f;
  pgf_draw_text(rx, y + 52.0f, GLASS_TEXT_DIM_COLOR, "Open in a browser on the same Wi-Fi:");
  // URL may be long; split at the token
  char a[64], b[64];
  snprintf(a, sizeof(a), "http://%s:%d/", ip, WS_PORT);
  snprintf(b, sizeof(b), share_file[0] ? "%s/f" : "%s/", token);
  pgf_draw_text(rx, y + 82.0f, GLASS_TEXT_COLOR, a);
  pgf_draw_text(rx, y + 108.0f, ACCENT_COLOR, b);

  if (share_file[0]) {
    const char *base = strrchr(share_file, '/');
    char nm[72];
    snprintf(nm, sizeof(nm), "%.64s", base ? base + 1 : share_file);
    pgf_draw_text(rx, y + 150.0f, GLASS_TEXT_COLOR, nm);
    pgf_draw_text(rx, y + 176.0f, GLASS_TEXT_DIM_COLOR, "Scan the QR code: the file downloads on the phone.");
  } else {
    pgf_draw_text(rx, y + 150.0f, GLASS_TEXT_DIM_COLOR, "Or scan the QR code with a phone.");
    pgf_draw_text(rx, y + 176.0f, GLASS_TEXT_DIM_COLOR, "Browse, download, upload files.");
  }

  char sz1[20], sz2[20], line[160];
  getSizeString(sz1, bytes_out);
  getSizeString(sz2, bytes_in);
  snprintf(line, sizeof(line), "Sent %s   Received %s   Requests %d", sz1, sz2, requests);
  pgf_draw_text(rx, y + 222.0f, GLASS_TEXT_COLOR, line);

  if (cur_name[0] && cur_total > 0) {
    char nm[64];
    snprintf(nm, sizeof(nm), "%.55s", cur_name);
    pgf_draw_text(rx, y + 252.0f, GLASS_TEXT_COLOR, nm);
    float bw = w - 300.0f - 24.0f;
    drawRoundedRect(rx, y + 282.0f, bw, 10.0f, 5.0f, RGBA8(255, 255, 255, 50));
    float f = (float)((double)cur_done / (double)cur_total);
    if (f > 1.0f) f = 1.0f;
    if (f > 0.02f)
      drawRoundedRect(rx, y + 282.0f, bw * f, 10.0f, 5.0f, ACCENT_COLOR);
  }

  pgf_draw_text(x + 24.0f, y + h - 34.0f, GLASS_TEXT_DIM_COLOR,
                stop_flag ? "Stopping..." : "Circle: stop server    (link works only on your local network)");
}
