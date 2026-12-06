/*
  VitaShelly
  Space usage view and duplicate finder.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "browser.h"
#include "file.h"
#include "utils.h"
#include "glass.h"
#include "theme.h"
#include "logger.h"
#include "sha1.h"
#include "reports.h"
#include "message_dialog.h"

#include <vita2d.h>
#include <strings.h>

enum { MODE_NONE = 0, MODE_USAGE, MODE_DUPES, MODE_PICK, MODE_COLL };

typedef struct { char name[128]; uint64_t size; int is_folder; } UsageRow;
typedef struct { char *path; uint64_t size; } FileRec;
typedef struct { char *text; uint64_t size; int header; int marked; int group; } DupRow;

static int mode = MODE_NONE;
static volatile int gen = 0; // bumping it cancels a running scan
static volatile int scanning = 0;
static volatile uint64_t scan_files = 0, scan_bytes = 0;
static char phase[48];

static char cur_path[MAX_PATH_LENGTH];
static char stack[8][MAX_PATH_LENGTH];
static int depth = 0;

static UsageRow *urows = NULL;
static int n_urows = 0;
static uint64_t usage_total = 0;

static DupRow *drows = NULL;
static int n_drows = 0;
static uint64_t dup_reclaimable = 0;
static int dup_groups = 0;

static volatile int threads_running = 0;
typedef struct { char *path; uint64_t size; uint64_t key; SceDateTime dt; } CollRow;
static CollRow *crows = NULL;
static int n_crows = 0;
static int coll_kind = 0;

static const char *coll_names[] = {
  "Recent files (newest first)", "Large files (over 100 MB)", "Images", "Disc images and PBP",
  "Packages and archives", "Music and video",
};
#define N_COLL 6

static int cursor = 0, scroll = 0;

#define ROWS_VISIBLE 15
#define MAX_FILES 120000
#define MIN_DUP_SIZE 4096
#define FULL_HASH_LIMIT (8ull * 1024 * 1024)

static void freeResults(void) {
  free(urows);
  urows = NULL;
  n_urows = 0;
  if (drows) {
    int i;
    for (i = 0; i < n_drows; i++)
      free(drows[i].text);
    free(drows);
  }
  drows = NULL;
  n_drows = 0;
  if (crows) {
    int i;
    for (i = 0; i < n_crows; i++)
      free(crows[i].path);
    free(crows);
  }
  crows = NULL;
  n_crows = 0;
  cursor = scroll = 0;
}

/* ---------------- scanning ---------------- */

static uint64_t dirSize(const char *path, int my_gen, int level) {
  if (gen != my_gen || level > 24)
    return 0;

  SceUID dfd = sceIoDopen(path);
  if (dfd < 0)
    return 0;

  uint64_t total = 0;
  SceIoDirent *d = malloc(sizeof(SceIoDirent));
  if (!d) {
    sceIoDclose(dfd);
    return 0;
  }

  while (gen == my_gen) {
    memset(d, 0, sizeof(*d));
    if (sceIoDread(dfd, d) <= 0)
      break;
    if (SCE_S_ISDIR(d->d_stat.st_mode)) {
      char *sub = malloc(MAX_PATH_LENGTH);
      if (sub) {
        snprintf(sub, MAX_PATH_LENGTH, "%s%s%s", path, hasEndSlash(path) ? "" : "/", d->d_name);
        total += dirSize(sub, my_gen, level + 1);
        free(sub);
      }
    } else {
      total += d->d_stat.st_size;
      scan_files++;
      scan_bytes += d->d_stat.st_size;
    }
  }

  free(d);
  sceIoDclose(dfd);
  return total;
}

static int cmpUsage(const void *a, const void *b) {
  const UsageRow *x = a, *y = b;
  return (x->size < y->size) - (x->size > y->size);
}

static int usageThread(SceSize args, void *argp) {
  int my_gen = *(int *)argp;
  __sync_fetch_and_add(&threads_running, 1);
  char path[MAX_PATH_LENGTH];
  snprintf(path, sizeof(path), "%s", cur_path);

  UsageRow *rows = NULL;
  int n = 0, cap = 0;
  uint64_t total = 0;

  SceUID dfd = sceIoDopen(path);
  SceIoDirent *d = malloc(sizeof(SceIoDirent));
  while (dfd >= 0 && d && gen == my_gen) {
    memset(d, 0, sizeof(*d));
    if (sceIoDread(dfd, d) <= 0)
      break;

    if (n == cap) {
      cap = cap ? cap * 2 : 256;
      UsageRow *nr = realloc(rows, cap * sizeof(UsageRow));
      if (!nr)
        break;
      rows = nr;
    }

    UsageRow *r = &rows[n++];
    memset(r, 0, sizeof(*r));
    snprintf(r->name, sizeof(r->name), "%s", d->d_name);
    r->is_folder = SCE_S_ISDIR(d->d_stat.st_mode);
    if (r->is_folder) {
      char *sub = malloc(MAX_PATH_LENGTH);
      if (sub) {
        snprintf(sub, MAX_PATH_LENGTH, "%s%s%s", path, hasEndSlash(path) ? "" : "/", d->d_name);
        r->size = dirSize(sub, my_gen, 0);
        free(sub);
      }
    } else {
      r->size = d->d_stat.st_size;
      scan_files++;
    }
    total += r->size;
  }
  free(d);
  if (dfd >= 0)
    sceIoDclose(dfd);

  if (gen == my_gen) {
    qsort(rows, n, sizeof(UsageRow), cmpUsage);
    freeResults();
    urows = rows;
    n_urows = n;
    usage_total = total;
    __sync_synchronize();
    scanning = 0;
    vsLog("usage scan %s: %d entries, %llu bytes", path, n, (unsigned long long)total);
  } else {
    free(rows);
  }

  __sync_fetch_and_sub(&threads_running, 1);
  return sceKernelExitDeleteThread(0);
}

/* duplicates */

static FileRec *files = NULL;
static int n_files = 0;

static void walk(const char *path, int my_gen, int level) {
  if (gen != my_gen || level > 24 || n_files >= MAX_FILES)
    return;

  SceUID dfd = sceIoDopen(path);
  if (dfd < 0)
    return;

  SceIoDirent *d = malloc(sizeof(SceIoDirent));
  while (d && gen == my_gen && n_files < MAX_FILES) {
    memset(d, 0, sizeof(*d));
    if (sceIoDread(dfd, d) <= 0)
      break;

    char *full = malloc(MAX_PATH_LENGTH);
    if (!full)
      break;
    snprintf(full, MAX_PATH_LENGTH, "%s%s%s", path, hasEndSlash(path) ? "" : "/", d->d_name);

    if (SCE_S_ISDIR(d->d_stat.st_mode)) {
      walk(full, my_gen, level + 1);
      free(full);
    } else if (d->d_stat.st_size >= MIN_DUP_SIZE) {
      FileRec *nf = realloc(files, (n_files + 1) * sizeof(FileRec));
      if (!nf) {
        free(full);
        break;
      }
      files = nf;
      files[n_files].path = strdup(full);
      files[n_files].size = d->d_stat.st_size;
      n_files++;
      scan_files++;
      free(full);
    } else {
      free(full);
    }
  }
  free(d);
  sceIoDclose(dfd);
}

static int cmpFileSize(const void *a, const void *b) {
  const FileRec *x = a, *y = b;
  return (x->size < y->size) - (x->size > y->size);
}

typedef struct { FileRec *f; uint8_t hash[20]; } Hashed;

static int cmpHashed(const void *a, const void *b) {
  return memcmp(((const Hashed *)a)->hash, ((const Hashed *)b)->hash, 20);
}

// Full SHA-1 for small files, size + three 64 KB samples (head, middle, tail) for big ones
static int hashFile(const FileRec *f, uint8_t out[20], uint8_t *buf, int my_gen) {
  SceUID fd = sceIoOpen(f->path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return -1;

  SHA1_CTX c;
  sha1_init(&c);
  uint64_t size = f->size;
  sha1_update(&c, (const BYTE *)&size, sizeof(size));

  const int chunk = 64 * 1024;
  if (size <= FULL_HASH_LIMIT) {
    int n;
    while (gen == my_gen && (n = sceIoRead(fd, buf, chunk)) > 0) {
      sha1_update(&c, buf, n);
      scan_bytes += n;
    }
  } else {
    uint64_t offs[3] = { 0, size / 2, size - chunk };
    int i;
    for (i = 0; i < 3; i++) {
      sceIoLseek(fd, offs[i], SCE_SEEK_SET);
      int n = sceIoRead(fd, buf, chunk);
      if (n > 0)
        sha1_update(&c, buf, n);
      scan_bytes += chunk;
    }
  }

  sceIoClose(fd);
  sha1_final(&c, out);
  return gen == my_gen ? 0 : -1;
}

typedef struct { int first, count; uint64_t size; int sampled; Hashed *h; } Group;

static int cmpGroup(const void *a, const void *b) {
  const Group *x = a, *y = b;
  uint64_t wx = x->size * (x->count - 1), wy = y->size * (y->count - 1);
  return (wx < wy) - (wx > wy);
}

static int dupThread(SceSize args, void *argp) {
  int my_gen = *(int *)argp;
  __sync_fetch_and_add(&threads_running, 1);
  char path[MAX_PATH_LENGTH];
  snprintf(path, sizeof(path), "%s", cur_path);

  files = NULL;
  n_files = 0;
  snprintf(phase, sizeof(phase), "Listing files");
  walk(path, my_gen, 0);

  Group *groups = NULL;
  int ng = 0, gcap = 0;
  Hashed **keep = NULL; // hashed arrays kept alive for all groups
  int nkeep = 0;

  if (gen == my_gen && n_files > 1) {
    qsort(files, n_files, sizeof(FileRec), cmpFileSize);
    snprintf(phase, sizeof(phase), "Comparing files");
    scan_files = 0;
    scan_bytes = 0;

    uint8_t *buf = memalign(4096, 64 * 1024);
    int i = 0;
    while (i < n_files && gen == my_gen) {
      int j = i;
      while (j < n_files && files[j].size == files[i].size)
        j++;

      if (j - i >= 2 && buf) {
        int cnt = j - i;
        Hashed *h = malloc(cnt * sizeof(Hashed));
        int ok = 0, k;
        if (h) {
          for (k = i; k < j && gen == my_gen; k++) {
            h[ok].f = &files[k];
            if (hashFile(&files[k], h[ok].hash, buf, my_gen) == 0)
              ok++;
            scan_files++;
          }
          qsort(h, ok, sizeof(Hashed), cmpHashed);
          int a = 0;
          while (a < ok) {
            int b = a + 1;
            while (b < ok && memcmp(h[a].hash, h[b].hash, 20) == 0)
              b++;
            if (b - a >= 2) {
              if (ng == gcap) {
                gcap = gcap ? gcap * 2 : 64;
                Group *ngp = realloc(groups, gcap * sizeof(Group));
                if (!ngp)
                  break;
                groups = ngp;
              }
              groups[ng].first = a;
              groups[ng].count = b - a;
              groups[ng].size = files[i].size;
              groups[ng].sampled = files[i].size > FULL_HASH_LIMIT;
              groups[ng].h = h;
              ng++;
            }
            a = b;
          }
          keep = realloc(keep, (nkeep + 1) * sizeof(Hashed *));
          keep[nkeep++] = h;
        }
      }
      i = j;
    }
    free(buf);
  }

  if (gen == my_gen) {
    qsort(groups, ng, sizeof(Group), cmpGroup);

    int total_rows = 0, g;
    for (g = 0; g < ng; g++)
      total_rows += 1 + groups[g].count;

    DupRow *rows = calloc(total_rows ? total_rows : 1, sizeof(DupRow));
    int r = 0;
    uint64_t reclaim = 0;
    for (g = 0; g < ng && rows; g++) {
      char sz[20];
      getSizeString(sz, groups[g].size);
      char head[96];
      snprintf(head, sizeof(head), "%d copies x %s%s", groups[g].count, sz, groups[g].sampled ? "  (sampled)" : "");
      rows[r].text = strdup(head);
      rows[r].header = 1;
      rows[r].size = groups[g].size;
      rows[r].group = g;
      r++;
      int k;
      for (k = 0; k < groups[g].count; k++) {
        rows[r].text = strdup(groups[g].h[groups[g].first + k].f->path);
        rows[r].size = groups[g].size;
        rows[r].group = g;
        r++;
      }
      reclaim += groups[g].size * (groups[g].count - 1);
    }

    freeResults();
    drows = rows;
    n_drows = rows ? r : 0;
    dup_groups = ng;
    dup_reclaimable = reclaim;
    __sync_synchronize();
    scanning = 0;
    vsLog("duplicate scan %s: %d files, %d groups, %llu bytes reclaimable", path, n_files, ng, (unsigned long long)reclaim);
  }

  int k;
  for (k = 0; k < nkeep; k++)
    free(keep[k]);
  free(keep);
  free(groups);
  for (k = 0; k < n_files; k++)
    free(files[k].path);
  free(files);
  files = NULL;
  n_files = 0;

  __sync_fetch_and_sub(&threads_running, 1);
  return sceKernelExitDeleteThread(0);
}

/* smart collections */

static int extIn(const char *name, const char *list) {
  const char *e = strrchr(name, '.');
  if (!e)
    return 0;
  e++;
  size_t l = strlen(e);
  const char *p = list;
  while (*p) {
    const char *q = strchr(p, ',');
    size_t pl = q ? (size_t)(q - p) : strlen(p);
    if (pl == l && strncasecmp(p, e, l) == 0)
      return 1;
    if (!q)
      break;
    p = q + 1;
  }
  return 0;
}

static int collMatch(int kind, const char *name, uint64_t size) {
  switch (kind) {
    case 0: return 1;
    case 1: return size >= 100ull * 1024 * 1024;
    case 2: return extIn(name, "jpg,jpeg,png,bmp,gif,webp");
    case 3: return extIn(name, "iso,cso,chd,bin,cue,img,pbp");
    case 4: return extIn(name, "vpk,zip,7z,rar,tar,gz,pkg");
    case 5: return extIn(name, "mp3,ogg,flac,wav,aac,m4a,mp4,mkv,avi,webm");
  }
  return 0;
}

static uint64_t dtKey(const SceDateTime *t) {
  return ((((((uint64_t)t->year * 13 + t->month) * 32 + t->day) * 24 + t->hour) * 60 + t->minute) * 60) + t->second;
}

static int collNewestFirst = 1;

static int cmpColl(const void *a, const void *b) {
  const CollRow *x = a, *y = b;
  if (collNewestFirst)
    return (x->key < y->key) - (x->key > y->key);
  return (x->size < y->size) - (x->size > y->size);
}

#define COLL_CAP 30000
static CollRow *coll_tmp = NULL;
static int coll_tmp_n = 0;

static void collWalk(const char *path, int kind, int my_gen, int level, int top) {
  if (gen != my_gen || level > 24 || coll_tmp_n >= COLL_CAP)
    return;

  SceUID dfd = sceIoDopen(path);
  if (dfd < 0)
    return;

  SceIoDirent *d = malloc(sizeof(SceIoDirent));
  while (d && gen == my_gen && coll_tmp_n < COLL_CAP) {
    memset(d, 0, sizeof(*d));
    if (sceIoDread(dfd, d) <= 0)
      break;

    if (SCE_S_ISDIR(d->d_stat.st_mode)) {
      // system folders hold thousands of files nobody browses
      if (top && (!strcasecmp(d->d_name, "app") || !strcasecmp(d->d_name, "patch") ||
                  !strcasecmp(d->d_name, "addcont") || !strcasecmp(d->d_name, "user") ||
                  !strcasecmp(d->d_name, "appmeta") || !strcasecmp(d->d_name, "license") ||
                  !strcasecmp(d->d_name, "theme") || !strcasecmp(d->d_name, "temp")))
        continue;
      char *sub = malloc(MAX_PATH_LENGTH);
      if (sub) {
        snprintf(sub, MAX_PATH_LENGTH, "%s%s%s", path, hasEndSlash(path) ? "" : "/", d->d_name);
        collWalk(sub, kind, my_gen, level + 1, 0);
        free(sub);
      }
    } else {
      scan_files++;
      if (collMatch(kind, d->d_name, d->d_stat.st_size)) {
        CollRow *nr = realloc(coll_tmp, (coll_tmp_n + 1) * sizeof(CollRow));
        if (!nr)
          break;
        coll_tmp = nr;
        CollRow *r = &coll_tmp[coll_tmp_n++];
        char *full = malloc(MAX_PATH_LENGTH);
        snprintf(full, MAX_PATH_LENGTH, "%s%s%s", path, hasEndSlash(path) ? "" : "/", d->d_name);
        r->path = full;
        r->size = d->d_stat.st_size;
        r->dt = d->d_stat.st_mtime;
        r->key = dtKey(&r->dt);
      }
    }
  }
  free(d);
  sceIoDclose(dfd);
}

static int collThread(SceSize args, void *argp) {
  int my_gen = *(int *)argp;
  __sync_fetch_and_add(&threads_running, 1);
  int kind = coll_kind;

  coll_tmp = NULL;
  coll_tmp_n = 0;
  collWalk("ux0:", kind, my_gen, 0, 1);

  int i;
  if (gen == my_gen) {
    collNewestFirst = (kind != 1 && kind != 3 && kind != 4);
    qsort(coll_tmp, coll_tmp_n, sizeof(CollRow), cmpColl);
    int keep = coll_tmp_n > 500 ? 500 : coll_tmp_n;
    for (i = keep; i < coll_tmp_n; i++)
      free(coll_tmp[i].path);

    freeResults();
    crows = coll_tmp;
    n_crows = keep;
    coll_tmp = NULL;
    __sync_synchronize();
    scanning = 0;
    vsLog("collection %d: %d files", kind, keep);
  }

  if (coll_tmp) {
    for (i = 0; i < coll_tmp_n; i++)
      free(coll_tmp[i].path);
    free(coll_tmp);
  }
  coll_tmp = NULL;
  coll_tmp_n = 0;

  __sync_fetch_and_sub(&threads_running, 1);
  return sceKernelExitDeleteThread(0);
}

/* ---------------- control ---------------- */

static void startScan(int (*fn)(SceSize, void *)) {
  gen++; // cancel anything still running and wait for it: scans share global buffers
  while (threads_running > 0)
    sceKernelDelayThread(10 * 1000);
  freeResults();
  scanning = 1;
  scan_files = scan_bytes = 0;
  phase[0] = '\0';
  int my_gen = ++gen;
  static int arg;
  arg = my_gen;
  SceUID thid = sceKernelCreateThread("report_scan", fn, 0x40, 0x100000, 0, 0, NULL);
  if (thid >= 0)
    sceKernelStartThread(thid, sizeof(arg), &arg);
  else
    scanning = 0;
}

void reportStartUsage(const char *path) {
  mode = MODE_USAGE;
  depth = 0;
  snprintf(cur_path, sizeof(cur_path), "%s", path);
  removeEndSlash(cur_path);
  startScan(usageThread);
}

void reportStartCollections(void) {
  gen++;
  while (threads_running > 0)
    sceKernelDelayThread(10 * 1000);
  freeResults();
  scanning = 0;
  mode = MODE_PICK;
}

void reportStartDuplicates(const char *path) {
  mode = MODE_DUPES;
  snprintf(cur_path, sizeof(cur_path), "%s", path);
  removeEndSlash(cur_path);
  startScan(dupThread);
}

int reportActive(void) {
  return mode != MODE_NONE;
}

static void closeReport(void) {
  gen++;
  scanning = 0;
  mode = MODE_NONE;
  freeResults();
}

static int rowCount(void) {
  if (mode == MODE_PICK)
    return N_COLL;
  if (mode == MODE_COLL)
    return n_crows;
  return mode == MODE_USAGE ? n_urows : n_drows;
}

static void moveCursor(int delta) {
  int n = rowCount();
  if (n == 0)
    return;
  cursor += delta;
  if (cursor < 0) cursor = 0;
  if (cursor >= n) cursor = n - 1;
  if (cursor < scroll) scroll = cursor;
  if (cursor >= scroll + ROWS_VISIBLE) scroll = cursor - ROWS_VISIBLE + 1;
}

// A group needs at least one unmarked copy
static int groupHasOtherUnmarked(int row) {
  int g = drows[row].group, i, unmarked = 0;
  for (i = 0; i < n_drows; i++)
    if (!drows[i].header && drows[i].group == g && !drows[i].marked && i != row)
      unmarked++;
  return unmarked > 0;
}

int reportMarkedCount(uint64_t *bytes) {
  int i, n = 0;
  uint64_t b = 0;
  for (i = 0; i < n_drows; i++)
    if (!drows[i].header && drows[i].marked) {
      n++;
      b += drows[i].size;
    }
  if (bytes)
    *bytes = b;
  return n;
}

int reportDeleteMarked(void) {
  int i, deleted = 0;
  for (i = 0; i < n_drows; i++) {
    if (!drows[i].header && drows[i].marked) {
      int r = removePath(drows[i].text, NULL);
      vsLog("duplicate delete %s -> 0x%08X", drows[i].text, r);
      if (r >= 0)
        deleted++;
    }
  }

  // Rescan so the list reflects what is really left
  if (mode == MODE_DUPES)
    startScan(dupThread);
  return deleted > 0;
}

void reportCtrl(void) {
  if (pressed_pad[PAD_CANCEL]) {
    if (scanning) {
      closeReport();
    } else if (mode == MODE_COLL) {
      gen++;
      while (threads_running > 0)
        sceKernelDelayThread(10 * 1000);
      freeResults();
      mode = MODE_PICK;
    } else if (mode == MODE_USAGE && depth > 0) {
      snprintf(cur_path, sizeof(cur_path), "%s", stack[--depth]);
      startScan(usageThread);
    } else {
      closeReport();
    }
    return;
  }

  if (scanning)
    return;

  if (hold_pad[PAD_UP] || hold2_pad[PAD_LEFT_ANALOG_UP])
    moveCursor(-1);
  else if (hold_pad[PAD_DOWN] || hold2_pad[PAD_LEFT_ANALOG_DOWN])
    moveCursor(1);
  else if (hold_pad[PAD_LTRIGGER])
    moveCursor(-ROWS_VISIBLE);
  else if (hold_pad[PAD_RTRIGGER])
    moveCursor(ROWS_VISIBLE);

  if (mode == MODE_PICK) {
    if (pressed_pad[PAD_ENTER]) {
      coll_kind = cursor;
      mode = MODE_COLL;
      startScan(collThread);
    }
  } else if (mode == MODE_COLL) {
    if (pressed_pad[PAD_ENTER] && n_crows > 0) {
      char dir[MAX_PATH_LENGTH], name[MAX_NAME_LENGTH];
      snprintf(dir, sizeof(dir), "%s", crows[cursor].path);
      char *slash = strrchr(dir, '/');
      if (slash) {
        snprintf(name, sizeof(name), "%s", slash + 1);
        slash[1] = '\0';
        closeReport();
        if (jump_to_directory_track_current_path(dir) >= 0)
          setFocusOnFilename(name);
      }
    }
  } else if (mode == MODE_USAGE) {
    if (pressed_pad[PAD_ENTER] && n_urows > 0 && urows[cursor].is_folder && depth < 7) {
      snprintf(stack[depth++], MAX_PATH_LENGTH, "%s", cur_path);
      char next[MAX_PATH_LENGTH];
      snprintf(next, sizeof(next), "%s/%s", cur_path, urows[cursor].name);
      snprintf(cur_path, sizeof(cur_path), "%s", next);
      startScan(usageThread);
    }
  } else if (mode == MODE_DUPES) {
    if ((pressed_pad[PAD_ENTER] || pressed_pad[PAD_SQUARE]) && n_drows > 0 && !drows[cursor].header) {
      if (drows[cursor].marked)
        drows[cursor].marked = 0;
      else if (groupHasOtherUnmarked(cursor))
        drows[cursor].marked = 1;
    }

    if (pressed_pad[PAD_TRIANGLE] && reportMarkedCount(NULL) > 0) {
      uint64_t bytes = 0;
      int cnt = reportMarkedCount(&bytes);
      char s[20];
      getSizeString(s, bytes);
      initMessageDialog(SCE_MSG_DIALOG_BUTTON_TYPE_YESNO, "Delete %d duplicate files (%s)?", cnt, s);
      setDialogStep(DIALOG_STEP_DUP_DELETE_QUESTION);
    }
  }
}

/* ---------------- drawing ---------------- */

static void clipLeft(float x, float y, float w, uint32_t color, const char *text) {
  vita2d_set_clip_rectangle(x, y, x + w, y + 24.0f);
  pgf_draw_text(x, y, color, text);
  vita2d_disable_clipping();
}

void drawReport(void) {
  if (mode == MODE_NONE)
    return;

  const float x = 10.0f, y = 80.0f, w = 940.0f, h = 400.0f;
  drawGlassModalPanel(x, y, w, h, 20.0f);

  char title[160], sz[20];
  if (mode == MODE_PICK) {
    snprintf(title, sizeof(title), "Smart collections (ux0:)");
  } else if (mode == MODE_COLL) {
    snprintf(title, sizeof(title), "%s%s", coll_names[coll_kind], scanning ? "" : (n_crows >= 500 ? "   -   first 500" : ""));
  } else if (mode == MODE_USAGE) {
    getSizeString(sz, usage_total);
    snprintf(title, sizeof(title), "Space usage: %s%s%s", cur_path, scanning ? "" : "   -   ", scanning ? "" : sz);
  } else {
    getSizeString(sz, dup_reclaimable);
    if (scanning)
      snprintf(title, sizeof(title), "Duplicates: %s", cur_path);
    else
      snprintf(title, sizeof(title), "Duplicates: %d groups, %s can be freed", dup_groups, sz);
  }
  clipLeft(x + 20.0f, y + 10.0f, w - 40.0f, ACCENT_COLOR, title);

  if (scanning) {
    char line[128];
    getSizeString(sz, scan_bytes);
    int dots = (int)((sceKernelGetProcessTimeWide() / 400000) % 4);
    snprintf(line, sizeof(line), "%s%.*s  %llu files%s%s", phase[0] ? phase : "Scanning", dots, "...",
             (unsigned long long)scan_files, scan_bytes ? ",  " : "", scan_bytes ? sz : "");
    pgf_draw_text(x + (w - pgf_text_width(line)) / 2.0f, y + h / 2.0f - 12.0f, GLASS_TEXT_COLOR, line);
    pgf_draw_text(x + (w - pgf_text_width("Circle: cancel")) / 2.0f, y + h / 2.0f + 18.0f, GLASS_TEXT_DIM_COLOR, "Circle: cancel");
    return;
  }

  int n = rowCount();
  if (n == 0) {
    const char *m = mode == MODE_USAGE ? "Empty folder" : mode == MODE_COLL ? "Nothing found" : "No duplicates found";
    pgf_draw_text(x + (w - pgf_text_width(m)) / 2.0f, y + h / 2.0f - 12.0f, GLASS_TEXT_COLOR, m);
  }

  int i;
  for (i = 0; i < ROWS_VISIBLE; i++) {
    int idx = scroll + i;
    if (idx >= n)
      break;
    float ry = y + 44.0f + i * 22.0f;

    if (idx == cursor)
      drawRoundedRect(x + 10.0f, ry - 1.0f, w - 20.0f, 22.0f, 10.0f, FOCUS_COLOR);

    if (mode == MODE_PICK) {
      clipLeft(x + 24.0f, ry, w - 48.0f, GLASS_TEXT_COLOR, coll_names[idx]);
    } else if (mode == MODE_COLL) {
      CollRow *r = &crows[idx];
      const char *base = strrchr(r->path, '/');
      base = base ? base + 1 : r->path;
      clipLeft(x + 24.0f, ry, 330.0f, GLASS_TEXT_COLOR, base);
      char folder[MAX_PATH_LENGTH];
      snprintf(folder, sizeof(folder), "%s", r->path);
      char *sl = strrchr(folder, '/');
      if (sl)
        *sl = '\0';
      clipLeft(x + 370.0f, ry, 290.0f, GLASS_TEXT_DIM_COLOR, folder);
      getSizeString(sz, r->size);
      pgf_draw_text(x + 790.0f - pgf_text_width(sz), ry, GLASS_TEXT_COLOR, sz);
      char date[24];
      snprintf(date, sizeof(date), "%02d/%02d/%04d", r->dt.day, r->dt.month, r->dt.year);
      pgf_draw_text(x + w - 24.0f - pgf_text_width(date), ry, GLASS_TEXT_DIM_COLOR, date);
    } else if (mode == MODE_USAGE) {
      UsageRow *r = &urows[idx];
      uint32_t col = r->is_folder ? ACCENT_COLOR : GLASS_TEXT_COLOR;
      clipLeft(x + 24.0f, ry, 400.0f, col, r->name);

      float frac = urows[0].size ? (float)((double)r->size / (double)urows[0].size) : 0.0f;
      drawRoundedRect(x + 440.0f, ry + 7.0f, 330.0f, 8.0f, 4.0f, RGBA8(255, 255, 255, 30));
      if (frac > 0.0f)
        drawRoundedRect(x + 440.0f, ry + 7.0f, MAX(8.0f, 330.0f * frac), 8.0f, 4.0f, ACCENT_COLOR);

      getSizeString(sz, r->size);
      pgf_draw_text(x + w - 24.0f - pgf_text_width(sz), ry, GLASS_TEXT_COLOR, sz);
    } else {
      DupRow *r = &drows[idx];
      if (r->header) {
        clipLeft(x + 20.0f, ry, w - 40.0f, ACCENT_COLOR, r->text);
      } else {
        pgf_draw_text(x + 24.0f, ry, r->marked ? RGBA8(251, 113, 133, 255) : GLASS_TEXT_DIM_COLOR, r->marked ? "[x]" : "[ ]");
        clipLeft(x + 70.0f, ry, w - 94.0f, r->marked ? RGBA8(251, 113, 133, 255) : GLASS_TEXT_COLOR, r->text);
      }
    }
  }

  // Scrollbar
  if (n > ROWS_VISIBLE) {
    float th = 22.0f * ROWS_VISIBLE;
    float bh = MAX(20.0f, th * ROWS_VISIBLE / n);
    float by = y + 44.0f + (th - bh) * scroll / (float)(n - ROWS_VISIBLE);
    drawRoundedRect(x + w - 10.0f, by, 4.0f, bh, 2.0f, RGBA8(255, 255, 255, 90));
  }

  const char *hint = mode == MODE_PICK ? "Cross: open collection    Circle: close"
                   : mode == MODE_COLL ? "Cross: show in folder    Circle: back"
                   : mode == MODE_USAGE ? "Cross: open folder    Circle: back / close"
                                        : "Cross/Square: mark    Triangle: delete marked    Circle: close";
  pgf_draw_text(x + 20.0f, y + h - 30.0f, GLASS_TEXT_DIM_COLOR, hint);
}
