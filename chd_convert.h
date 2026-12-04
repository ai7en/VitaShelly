/*
  VitaShelly
  CHD (CD-ROM) -> BIN/CUE extraction using libchdr.
  GPLv3, see LICENSE.
*/

#ifndef __CHD_CONVERT_H__
#define __CHD_CONVERT_H__

#include <stdint.h>

// Progress callback: return non-zero to cancel
typedef int (*ChdProgress)(uint64_t done, uint64_t total, void *user);

#define CHDCONV_OK          1
#define CHDCONV_CANCELLED   0
#define CHDCONV_ERR_OPEN    (-1)
#define CHDCONV_ERR_FORMAT  (-2)  // not a CD-ROM CHD (or GD-ROM / unsupported)
#define CHDCONV_ERR_READ    (-3)
#define CHDCONV_ERR_WRITE   (-4)
#define CHDCONV_ERR_MEM     (-5)

// Total number of frames (sectors) to extract, or negative error. Also fills the number of tracks.
int64_t chdCdFrames(const char *chd_path);

// Extracts a CD CHD into one BIN with a CUE sheet. bin_name is the file name used inside the CUE.
int chdToBinCue(const char *chd_path, const char *bin_path, const char *cue_path,
                const char *bin_name, ChdProgress cb, void *user);

#endif
