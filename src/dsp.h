#ifndef DSP_H
#define DSP_H

#include <stdbool.h>

struct portable_samplepair_s { int left, right; }
typedef portable_samplepair_t;

void SX_Init(void);
void SX_Free(void);
char SX_SetPreset(int preset);
void SX_RoomFX(portable_samplepair_t *paint, int num_samples);

#endif