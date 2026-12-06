#ifndef __REPORTS_H__
#define __REPORTS_H__

// Full-panel result views: space usage by folder and duplicate finder.
void reportStartUsage(const char *path);
void reportStartDuplicates(const char *path);
void reportStartCollections(void);

int reportActive(void);
void reportCtrl(void);
void drawReport(void);

// Called by the dialog code after the user answered the "delete duplicates" question
// Returns 1 if the file list should be refreshed
int reportDeleteMarked(void);
int reportMarkedCount(uint64_t *bytes);

#endif
