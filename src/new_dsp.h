#ifndef NEW_DSP_H
#define NEW_DSP_H

#include <stddef.h>

struct dspframe_s { short left, right; }
typedef dspframe_t;

char dsp_init(unsigned char preset);
void dsp_process(dspframe_t *frames, size_t count);
void dsp_quit(void);

#endif