/*
  VitaShelly
  Background job queue for conversions and extraction.
  GPLv3, see LICENSE.
*/

#include "main.h"
#include "browser.h"
#include "utils.h"
#include "glass.h"
#include "queue.h"
#include "logger.h"
#include "history.h"

typedef struct {
  int type;
  char label[48];
  void *data;
} QueueJob;

static QueueJob *jobs[QUEUE_MAX_JOBS];
static volatile int q_head = 0, q_tail = 0; // jobs[q_head % MAX .. q_tail)
static volatile int running = 0;

static volatile int cancel_flag = 0;
static volatile uint64_t prog_done = 0, prog_total = 1;
static char cur_label[48];
static volatile int cur_index = 0, cur_count = 0; // finished / total in this run

// Results waiting for the main thread
static volatile int result_ready = 0;
static int result_error = 0;
static char result_name[MAX_NAME_LENGTH];

void queueSetProgress(uint64_t done, uint64_t total) {
  prog_total = total ? total : 1;
  prog_done = done;
}

int queueCancelled(void) {
  return cancel_flag;
}

int queueHasSpace(const char *path, uint64_t needed) {
  char device[8] = "";
  const char *p = strchr(path, ':');
  if (p && (p - path) < 7) {
    memcpy(device, path, p - path + 1);
    device[p - path + 1] = '\0';
  }

  uint64_t free_size = 0, max_size = 0;
  if (getPartitionFreeSpace(device, &free_size, &max_size) < 0)
    return 1; // unknown, try anyway

  uint64_t extra = (strcmp(device, "ux0:") == 0) ? 40 * 1024 * 1024 : 0;
  return (needed >= free_size + extra) ? (int)0x8001001C : 1;
}

static void freeJob(QueueJob *job) {
  if (job->type == QJOB_FS && job->data)
    fsjob_free((FsJob *)job->data);
  free(job->data);
  free(job);
}

static int runJob(QueueJob *job) {
  switch (job->type) {
    case QJOB_CSO:
      return cso_run((CsoBatch *)job->data, result_name, sizeof(result_name));
    case QJOB_EXTRACT:
      return extract_run((ExtractArguments *)job->data, result_name, sizeof(result_name));
    case QJOB_FS:
      return fsjob_run((FsJob *)job->data, result_name, sizeof(result_name));
  }
  return -1;
}

static int worker(SceSize args, void *argp) {
  while (1) {
    while (q_head < q_tail) {
      QueueJob *job = jobs[q_head % QUEUE_MAX_JOBS];
      jobs[q_head % QUEUE_MAX_JOBS] = NULL;
      q_head++;

      snprintf(cur_label, sizeof(cur_label), "%s", job->label);
      vsLog("queue: start %s (type %d)", job->label, job->type);
      prog_done = 0;
      prog_total = 1;

      // Wait until the main thread has consumed the previous result
      while (result_ready)
        sceKernelDelayThread(50 * 1000);

      result_name[0] = '\0';
      powerLock();
      int res = runJob(job);
      powerUnlock();

      vsLog("queue: finished %s -> %d", job->label, res);
      {
        const char *kind = "Job";
        if (job->type == QJOB_CSO) kind = "Convert";
        else if (job->type == QJOB_EXTRACT) kind = "Extract";
        else if (job->type == QJOB_FS) {
          int k = ((FsJob *)job->data)->kind;
          kind = k == FSJOB_ZIP ? "Compress" : k == FSJOB_MOVE ? "Move" : "Copy";
        }
        char ht[200];
        snprintf(ht, sizeof(ht), "%s: %s", kind, job->label);
        historyAdd(ht, res < 0 ? res : (cancel_flag || (res == 0 && !result_name[0]) ? 1 : 0));
      }
      freeJob(job);
      cur_index++;

      if (res != 0 || result_name[0]) { // 0 with no name = cancelled
        result_error = (res < 0) ? res : 0;
        result_ready = 1;
      }

      if (cancel_flag) {
        // Drop everything that was still waiting
        while (q_head < q_tail) {
          QueueJob *j = jobs[q_head % QUEUE_MAX_JOBS];
          jobs[q_head % QUEUE_MAX_JOBS] = NULL;
          q_head++;
          if (j)
            freeJob(j);
        }
        cancel_flag = 0;
      }
    }

    running = 0;
    // A job may have been added between the check and clearing the flag
    if (q_head < q_tail && __sync_bool_compare_and_swap(&running, 0, 1))
      continue;
    break;
  }

  cur_index = cur_count = 0;
  return sceKernelExitDeleteThread(0);
}

static int add(int type, const void *data, size_t size, const char *label) {
  if (q_tail - q_head >= QUEUE_MAX_JOBS)
    return -1;

  QueueJob *job = calloc(1, sizeof(QueueJob));
  void *copy = malloc(size);
  if (!job || !copy) {
    free(job);
    free(copy);
    return VITASHELL_ERROR_NO_MEMORY;
  }

  job->type = type;
  job->data = copy;
  memcpy(copy, data, size);
  snprintf(job->label, sizeof(job->label), "%s", label);

  if (q_head == q_tail && !running)
    cur_index = cur_count = 0;
  cur_count++;

  jobs[q_tail % QUEUE_MAX_JOBS] = job;
  __sync_synchronize();
  q_tail++;

  if (__sync_bool_compare_and_swap(&running, 0, 1)) {
    SceUID thid = sceKernelCreateThread("queue_worker", worker, 0x40, 0x100000, 0, 0, NULL);
    if (thid < 0) {
      running = 0;
      return thid;
    }
    sceKernelStartThread(thid, 0, NULL);
  }

  return 0;
}

int queueAddCso(const CsoBatch *batch, const char *label) {
  return add(QJOB_CSO, batch, sizeof(CsoBatch), label);
}

int queueAddExtract(const ExtractArguments *args, const char *label) {
  return add(QJOB_EXTRACT, args, sizeof(ExtractArguments), label);
}

int queueAddFs(const FsJob *job, const char *label) {
  int r = add(QJOB_FS, job, sizeof(FsJob), label);
  if (r < 0)
    free(job->names);
  return r;
}

int queueActive(void) {
  return running || q_head < q_tail;
}

void queueCancelAll(void) {
  if (queueActive())
    cancel_flag = 1;
}

int queuePoll(char *name, int name_size, int *error) {
  if (!result_ready)
    return 0;

  snprintf(name, name_size, "%s", result_name);
  *error = result_error;
  __sync_synchronize();
  result_ready = 0;
  return 1;
}

void drawQueueStatus(void) {
  if (!queueActive())
    return;

  float x = 250.0f, y = SHELL_MARGIN_Y - 2.0f, w = 340.0f, h = 28.0f;
  drawGlassPanel(x, y, w, h, h / 2.0f);

  float frac = (float)((double)prog_done / (double)prog_total);
  if (frac < 0.0f) frac = 0.0f;
  if (frac > 1.0f) frac = 1.0f;
  if (frac > 0.0f)
    drawRoundedRect(x + 4.0f, y + h - 8.0f, (w - 8.0f) * frac, 4.0f, 2.0f, ACCENT_COLOR);

  char text[96];
  int n = cur_index + 1 > cur_count ? cur_count : cur_index + 1;
  snprintf(text, sizeof(text), "%d/%d  %s  %d%%", n, cur_count, cur_label, (int)(frac * 100.0f));
  vita2d_set_clip_rectangle(x + 10.0f, y, x + w - 10.0f, y + h);
  pgf_draw_text(x + 12.0f, y + 2.0f, GLASS_TEXT_COLOR, text);
  vita2d_disable_clipping();
}
