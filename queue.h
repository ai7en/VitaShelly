#ifndef __QUEUE_H__
#define __QUEUE_H__

#include "main.h"
#include "cso_process.h"
#include "extract_all.h"
#include "fs_jobs.h"

// Background job queue: jobs run one after another in a worker thread while the
// user keeps browsing. Progress is drawn as a small capsule in the header.

enum { QJOB_CSO = 0, QJOB_EXTRACT = 1, QJOB_FS = 2 };

#define QUEUE_MAX_JOBS 32

// Copies the job data; returns 0 if queued, <0 if the queue is full / out of memory
int queueAddCso(const CsoBatch *batch, const char *label);
int queueAddExtract(const ExtractArguments *args, const char *label);
// Takes ownership of job->names (freed also when queueing fails)
int queueAddFs(const FsJob *job, const char *label);

// Called by job code
void queueSetProgress(uint64_t done, uint64_t total);
int queueCancelled(void);
int queueHasSpace(const char *path, uint64_t needed); // 1 if ok, else error code <0

// Main thread, once per frame. Returns 1 when something finished:
// *name is the item to focus (empty on failure), *error is <0 if it failed.
int queuePoll(char *name, int name_size, int *error);

int queueActive(void);
void queueCancelAll(void);
void drawQueueStatus(void);

#endif
