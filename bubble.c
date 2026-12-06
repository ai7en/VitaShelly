#include "main.h"
#include "file.h"
#include "utils.h"
#include "package_installer.h"
#include "bubble.h"
#include "logger.h"

// Layout of the PBP header: "\0PBP", version, then 8 section offsets
// (PARAM.SFO, ICON0.PNG, ICON1.PMF, PIC0.PNG, PIC1.PNG, SND0.AT3, DATA.PSP, DATA.PSAR)
static int extractPbpSection(const char *pbp, int index, const char *dst) {
  SceUID fd = sceIoOpen(pbp, SCE_O_RDONLY, 0);
  if (fd < 0)
    return fd;

  uint32_t hdr[10];
  if (sceIoRead(fd, hdr, sizeof(hdr)) != sizeof(hdr) || hdr[0] != 0x50425000) {
    sceIoClose(fd);
    return -1;
  }

  uint32_t start = hdr[2 + index];
  uint32_t end = (index < 7) ? hdr[3 + index] : (uint32_t)sceIoLseek(fd, 0, SCE_SEEK_END);
  if (end <= start || end - start > 4 * 1024 * 1024) {
    sceIoClose(fd);
    return -1; // empty or implausible
  }

  void *buf = malloc(end - start);
  if (!buf) {
    sceIoClose(fd);
    return VITASHELL_ERROR_NO_MEMORY;
  }

  sceIoLseek(fd, start, SCE_SEEK_SET);
  int rd = sceIoRead(fd, buf, end - start);
  sceIoClose(fd);

  int res = (rd == (int)(end - start)) ? WriteFile(dst, buf, rd) : -1;
  free(buf);
  return res;
}

int createPspBubble(const char *game_dir) {
  char pbp[MAX_PATH_LENGTH], sce_sys[MAX_PATH_LENGTH], path[MAX_PATH_LENGTH];

  snprintf(pbp, sizeof(pbp), "%s/EBOOT.PBP", game_dir);
  if (!checkFileExist(pbp))
    return -1;

  snprintf(sce_sys, sizeof(sce_sys), "%s/sce_sys", game_dir);
  sceIoMkdir(sce_sys, 0777);

  snprintf(path, sizeof(path), "%s/param.sfo", sce_sys);
  if (!checkFileExist(path)) {
    int res = extractPbpSection(pbp, 0, path);
    if (res < 0)
      return res;
  }

  snprintf(path, sizeof(path), "%s/icon0.png", sce_sys);
  if (!checkFileExist(path))
    extractPbpSection(pbp, 1, path); // optional

  int pr = promoteApp(game_dir);
  vsLog("bubble: %s -> 0x%08X", game_dir, pr);
  return pr;
}
