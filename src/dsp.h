#ifndef DSP_H
#define DSP_H

#include <stdbool.h>

struct portable_samplepair_s { int left, right; }
typedef portable_samplepair_t;

struct convar_s
{
	float value;
	bool changed;
} typedef convar_t;

extern convar_t room_type;

void SX_Init( void );
void SX_Free( void );
void SX_RoomFX( portable_samplepair_t *paint, int num_samples );
void SX_ClearState( void );

#endif