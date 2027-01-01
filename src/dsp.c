/*
	dsp.c - digital signal processing algorithms for audio FX

	Copyright (C) 2009 Uncle Mike
	Copyright (C) 2016-2024 Alibek Omarov
	Copyright (C) 2026-2027 RomanDonw

	Based on s_dsp.c from Xash3D FWGS (http://github.com/FWGS/xash3d-fwgs,
		commit 42f29a9e5e8667ce8e6c6051f62c2e35fd67e323).
	Modified by RomanDonw, 2026-2027: adaptation for independent usage.

	This program is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
	GNU General Public License for more details.
*/

#include "dsp.h"

#include <stddef.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>

#define Q_min(a, b) ((a) < (b) ? (a) : (b))
#define RNDLONG(min, max) ((((long)rand()) % (((long)max) - ((long)min) + 1)) + ((long)min))

#define bound(min, x, max) ((x) > (max) ? (max) : ((x) < (min) ? (min) : (x)))
#define CLIP16(x) (bound(SHRT_MIN + 8, (x), SHRT_MAX - 8))

#define MAX_ROOM_TYPES   (sizeof(rgsxpre) / sizeof(*rgsxpre))
#define MAX_MONO_DELAY   0.4f
#define MAX_REVERB_DELAY 0.1f
#define REVERB_XFADE     32
#define MAX_STEREO_DELAY 0.1f
#define MAXLP            10

typedef struct sx_preset_s
{
	float	room_lp;	// lowpass
	float	room_mod;	// modulation

	// reverb
	float	room_size;
	float	room_refl;
	float	room_rvblp;

	// delay
	float	room_delay;
	float	room_feedback;
	float	room_dlylp;
	float	room_left;
} sx_preset_t;

typedef struct dly_s
{
	size_t	cdelaysamplesmax;	// delay line array size

	// delay line pointers
	size_t	idelayinput;
	size_t	idelayoutput;

	// crossfade
	int	idelayoutputxf;	// output pointer
	int	xfade;		// value

	int	delaysamples;	// delay setting
	int	delayfeedback;	// feedback setting

	// lowpass
	int	lp;		// is lowpass enabled
	int	lp0, lp1, lp2;	// lowpass buffer

	// modulation
	int	mod;
	int	modcur;

	// delay line
	int	*lpdelayline, *lpdelayline2;
} dly_t;

static const sx_preset_t rgsxpre[] =
{
//          -------reverb--------  -------delay--------
// lp  mod  size   refl   rvblp  delay  feedback  dlylp  left
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.0,   0.0,      2.0,   0.0    }, // 0 off
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.065, 0.1,      0.0,   0.01   }, // 1 generic
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.02,  0.75,     0.0,   0.01   }, // 2 metalic
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.03,  0.78,     0.0,   0.02   }, // 3
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.06,  0.77,     0.0,   0.03   }, // 4
{ 0.0, 0.0, 0.05,  0.85,  1.0,   0.008, 0.96,     2.0,   0.01   }, // 5 tunnel
{ 0.0, 0.0, 0.05,  0.88,  1.0,   0.01,  0.98,     2.0,   0.02   }, // 6
{ 0.0, 0.0, 0.05,  0.92,  1.0,   0.015, 0.995,    2.0,   0.04   }, // 7
{ 0.0, 0.0, 0.05,  0.84,  1.0,   0.0,   0.0,      2.0,   0.012  }, // 8 chamber
{ 0.0, 0.0, 0.05,  0.9,   1.0,   0.0,   0.0,      2.0,   0.008  }, // 9
{ 0.0, 0.0, 0.05,  0.95,  1.0,   0.0,   0.0,      2.0,   0.004  }, // 10
{ 0.0, 0.0, 0.05,  0.7,   0.0,   0.0,   0.0,      2.0,   0.012  }, // 11 brite
{ 0.0, 0.0, 0.055, 0.78,  0.0,   0.0,   0.0,      2.0,   0.008  }, // 12
{ 0.0, 0.0, 0.05,  0.86,  0.0,   0.0,   0.0,      2.0,   0.002  }, // 13
{ 1.0, 0.0, 0.0,   0.0,   1.0,   0.0,   0.0,      2.0,   0.01   }, // 14 water
{ 1.0, 0.0, 0.0,   0.0,   1.0,   0.06,  0.85,     2.0,   0.02   }, // 15
{ 1.0, 0.0, 0.0,   0.0,   1.0,   0.2,   0.6,      2.0,   0.05   }, // 16
{ 0.0, 0.0, 0.05,  0.8,   1.0,   0.0,   0.48,     2.0,   0.016  }, // 17 concrete
{ 0.0, 0.0, 0.06,  0.9,   1.0,   0.0,   0.52,     2.0,   0.01   }, // 18
{ 0.0, 0.0, 0.07,  0.94,  1.0,   0.3,   0.6,      2.0,   0.008  }, // 19
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.3,   0.42,     2.0,   0.0    }, // 20 outside
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.35,  0.48,     2.0,   0.0    }, // 21
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.38,  0.6,      2.0,   0.0    }, // 22
{ 0.0, 0.0, 0.05,  0.9,   1.0,   0.2,   0.28,     0.0,   0.0    }, // 23 cavern
{ 0.0, 0.0, 0.07,  0.9,   1.0,   0.3,   0.4,      0.0,   0.0    }, // 24
{ 0.0, 0.0, 0.09,  0.9,   1.0,   0.35,  0.5,      0.0,   0.0    }, // 25
{ 0.0, 1.0, 0.01,  0.9,   0.0,   0.0,   0.0,      2.0,   0.05   }, // 26 weirdo
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.009, 0.999,    2.0,   0.04   }, // 27
{ 0.0, 0.0, 0.001, 0.999, 0.0,   0.2,   0.8,      2.0,   0.05   }  // 28
};

// 0x0045dca8 enginegl.exe
// SHA256: 42383d32cd712e59ee2c1bd78b7ba48814e680e7026c4223e730111f34a60d66
static const sx_preset_t rgsxpre_hlalpha052[] =
{
//          -------reverb--------  -------delay--------
// lp  mod  size   refl   rvblp  delay  feedback  dlylp  left
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.0,   0.0,      2.0,   0.0    }, // 0 off
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.08,  0.8,      2.0,   0.0    }, // 1 generic
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.02,  0.75,     0.0,   0.001  }, // 2 metalic
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.03,  0.78,     0.0,   0.002  }, // 3
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.06,  0.77,     0.0,   0.003  }, // 4
{ 0.0, 0.0, 0.05,  0.85,  1.0,   0.008, 0.96,     2.0,   0.01   }, // 5 tunnel
{ 0.0, 0.0, 0.05,  0.88,  1.0,   0.01,  0.98,     2.0,   0.02   }, // 6
{ 0.0, 0.0, 0.05,  0.92,  1.0,   0.015, 0.995,    2.0,   0.04   }, // 7
{ 0.0, 0.0, 0.05,  0.84,  1.0,   0.0,   0.0,      2.0,   0.003  }, // 8 chamber
{ 0.0, 0.0, 0.05,  0.9,   1.0,   0.0,   0.0,      2.0,   0.002  }, // 9
{ 0.0, 0.0, 0.05,  0.95,  1.0,   0.0,   0.0,      2.0,   0.001  }, // 10
{ 0.0, 0.0, 0.05,  0.7,   0.0,   0.0,   0.0,      2.0,   0.003  }, // 11 brite
{ 0.0, 0.0, 0.055, 0.78,  0.0,   0.0,   0.0,      2.0,   0.002  }, // 12
{ 0.0, 0.0, 0.05,  0.86,  0.0,   0.0,   0.0,      2.0,   0.001  }, // 13
{ 1.0, 1.0, 0.0,   0.0,   1.0,   0.0,   0.0,      2.0,   0.01   }, // 14 water
{ 1.0, 1.0, 0.0,   0.0,   1.0,   0.06,  0.85,     2.0,   0.02   }, // 15
{ 1.0, 1.0, 0.0,   0.0,   1.0,   0.2,   0.6,      2.0,   0.05   }, // 16
{ 0.0, 0.0, 0.05,  0.8,   1.0,   0.15,  0.48,     2.0,   0.008  }, // 17 concrete
{ 0.0, 0.0, 0.06,  0.9,   1.0,   0.22,  0.52,     2.0,   0.005  }, // 18
{ 0.0, 0.0, 0.07,  0.94,  1.0,   0.3,   0.6,      2.0,   0.001  }, // 19
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.3,   0.42,     2.0,   0.0    }, // 20 outside
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.35,  0.48,     2.0,   0.0    }, // 21
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.38,  0.6,      2.0,   0.0    }, // 22
{ 0.0, 0.0, 0.05,  0.9,   1.0,   0.2,   0.28,     0.0,   0.0    }, // 23 cavern
{ 0.0, 0.0, 0.07,  0.9,   1.0,   0.3,   0.4,      0.0,   0.0    }, // 24
{ 0.0, 0.0, 0.09,  0.9,   1.0,   0.35,  0.5,      0.0,   0.0    }, // 25
{ 0.0, 1.0, 0.01,  0.9,   0.0,   0.0,   0.0,      2.0,   0.05   }, // 26 weirdo
{ 0.0, 0.0, 0.0,   0.0,   1.0,   0.009, 0.999,    2.0,   0.04   }, // 27
{ 0.0, 0.0, 0.001, 0.999, 0.0,   0.2,   0.8,      2.0,   0.05   }, // 28
};

static const sx_preset_t *ptable = rgsxpre;

convar_t room_type = {0, false};

convar_t room_off = {0, false}, dsp_coeff_table = {0, false}, roomwater_type = {14, false}, hisound = {2, false};
convar_t sxmod_mod = {0, false}, sxmod_lowpass = {0, false};
convar_t sxste_delay = {0, false}, sxrvb_lp = {1, false}, sxrvb_feedback = {0, false}, sxrvb_size = {0, false};
convar_t sxdly_lp = {1, false}, sxdly_feedback = {0.2, false}, sxdly_delay = {0.8, false};

static int			idsp_dma_speed;
static int			idsp_room;
static int			room_typeprev;

// routines
static int			sxamodl, sxamodr;      // amplitude modulation values
static int			sxamodlt, sxamodrt;    // modulation targets
static int			sxmod1cur, sxmod2cur;
static int			sxmod1, sxmod2;
static int			sxhires;

static dly_t monodly;
static dly_t reverbdly[2];
static dly_t stereodly;

static int			rgsxlp[MAXLP];

static inline void Cvar_DirectSetValue(convar_t *ptr, float value)
{ ptr->value = value; ptr->changed = true; }

//static void SX_Profiling_f( void );

/*
============
SX_ReloadRoomFX

============
*/
static void SX_ReloadRoomFX( void )
{
	sxste_delay.changed = true;
	sxrvb_feedback.changed = true;
	sxdly_delay.changed = true;
	room_type.changed = true;
}

/*
============
SX_Init()

Starts sound crackling system
============
*/
void SX_Init( void )
{
	dly_t nulldly = { 0 };

	monodly = nulldly;
	reverbdly[0] = nulldly;
	reverbdly[1] = nulldly;
	stereodly = nulldly;

	memset( rgsxlp, 0, sizeof( rgsxlp ));

	sxamodr = sxamodl = sxamodrt = sxamodlt = 255;
	idsp_dma_speed = 11025;

	hisound.changed = true;
	sxhires = 2;

	sxmod1cur = sxmod1 = 350 * ( idsp_dma_speed / 11025 );
	sxmod2cur = sxmod2 = 450 * ( idsp_dma_speed / 11025 );

	room_off.changed = true;
	dsp_coeff_table.changed = true;

	roomwater_type.changed = true;
	room_type.changed = true;

	sxmod_lowpass.changed = true;
	sxmod_mod.changed = true;

	sxrvb_size.changed = true;
	sxrvb_feedback.changed = true;
	sxrvb_lp.changed = true;

	sxdly_delay.changed = true;
	sxdly_feedback.changed = true;
	sxdly_lp.changed = true;

	sxste_delay.changed = true;

	SX_ReloadRoomFX();
}

/*
===========
DLY_Free

Free memory allocated for DSP
===========
*/
static void DLY_Free( dly_t *dly )
{
	free(dly->lpdelayline); dly->lpdelayline = NULL;
	free(dly->lpdelayline2); dly->lpdelayline2 = NULL;
}

/*
==========
SX_Shutdown

Stop DSP processor
==========
*/
void SX_Free( void )
{
	DLY_Free( &monodly );
	DLY_Free( &reverbdly[0] );
	DLY_Free( &reverbdly[1] );
	DLY_Free( &stereodly );
}


/*
===========
DLY_Init

Initialize dly
===========
*/
static char DLY_Init( dly_t *cur, float delay, bool initsecondline)
{
	DLY_Free( cur ); // free dly if it's allocated

	cur->cdelaysamplesmax = ((int)(delay * idsp_dma_speed) << sxhires) + 1;

	if (!(cur->lpdelayline = malloc(cur->cdelaysamplesmax * sizeof( int )))) return 1;
	memset(cur->lpdelayline, 0, cur->cdelaysamplesmax * sizeof( int ));

	if (initsecondline)
	{
		if (!(cur->lpdelayline2 = malloc(cur->cdelaysamplesmax * sizeof( int )))) { free(cur->lpdelayline); return 1; }
		memset(cur->lpdelayline2, 0, cur->cdelaysamplesmax * sizeof( int ));
	}

	cur->xfade = 0;

	// init modulation
	cur->mod = cur->modcur = 0;

	// init lowpass
	cur->lp = 1;
	cur->lp0 = cur->lp1 = cur->lp2 = 0;

	cur->idelayinput = 0;
	cur->idelayoutput = cur->cdelaysamplesmax - cur->delaysamples; // NOTE: delaysamples must be set!!!

	return 0;
}

/*
============
DLY_MovePointer

Checks overflow and moves pointer
============
*/
static void DLY_MovePointer( dly_t *dly )
{
	if( ++dly->idelayinput >= dly->cdelaysamplesmax )
		dly->idelayinput = 0;

	if( ++dly->idelayoutput >= dly->cdelaysamplesmax )
		dly->idelayoutput = 0;
}

/*
=============
DLY_CheckNewStereoDelayVal

Update stereo processor settings if we are in new room
=============
*/
static char DLY_CheckNewStereoDelayVal( void )
{
	dly_t *dly = &stereodly;
	float delay = sxste_delay.value;

	if( !sxste_delay.changed)
		return 0;

	if( delay == 0 )
	{
		DLY_Free( dly );
	}
	else
	{
		int	samples;

		delay = Q_min( delay, MAX_STEREO_DELAY );
		samples = (int)(delay * idsp_dma_speed) << sxhires;

		// re-init dly
		if( !dly->lpdelayline )
		{
			dly->delaysamples = samples;
			char res = DLY_Init( dly, MAX_STEREO_DELAY, true);
			if (res) return res;
		}

		if( dly->delaysamples != samples )
		{
			dly->xfade = 128;
			dly->idelayoutputxf = dly->idelayinput - samples;
			if( dly->idelayoutputxf < 0 )
				dly->idelayoutputxf += dly->cdelaysamplesmax;
		}

		dly->modcur = dly->mod = 0;

		if( dly->delaysamples == 0 )
			DLY_Free( dly );
	}

	return 0;
}

/*
=============
DLY_DoStereoDelay

Do stereo processing
=============
*/
static void DLY_DoStereoDelay( portable_samplepair_t *paint, int count )
{
	dly_t *dly = &stereodly;

	if( !dly->lpdelayline )
		return; // inactive

	for( ; count; count--, paint++ )
	{
		int delay1, delay2;

		if( dly->mod && --dly->modcur < 0 )
			dly->modcur = dly->mod;

		delay1 = dly->lpdelayline[dly->idelayoutput];
		delay2 = dly->lpdelayline2[dly->idelayoutput];

		// process only if crossfading, active left value or delayline
		if( delay1 || delay2 || paint->left || paint->right || dly->xfade )
		{
			// set up new crossfade, if not crossfading, not modulating, but going to
			if( !dly->xfade && !dly->modcur && dly->mod )
			{
				dly->idelayoutputxf = dly->idelayoutput + ((RNDLONG( 0, 255 ) * dly->delaysamples ) >> 9 );

				dly->xfade = 128;
			}

			dly->idelayoutputxf %= dly->cdelaysamplesmax;

			// modify delay, if crossfading
			if( dly->xfade )
			{
				int samplexf1 = dly->lpdelayline[dly->idelayoutputxf] * (128 - dly->xfade) >> 7;
				int samplexf2 = dly->lpdelayline2[dly->idelayoutputxf] * (128 - dly->xfade) >> 7;
				delay1 = samplexf1 + ((delay1 * dly->xfade) >> 7);
				delay2 = samplexf2 + ((delay2 * dly->xfade) >> 7);

				if( ++dly->idelayoutputxf >= dly->cdelaysamplesmax )
					dly->idelayoutputxf = 0;

				if( --dly->xfade == 0 )
					dly->idelayoutput = dly->idelayoutputxf;
			}

			// save left value to delay line
			dly->lpdelayline[dly->idelayinput] = CLIP16( paint->left );
			dly->lpdelayline2[dly->idelayinput] = CLIP16( paint->right );

			// paint new delay value
			paint->left = delay1;
			paint->right = delay2;
		}
		else
		{
			// clear delay line
			dly->lpdelayline[dly->idelayinput] = 0;
			dly->lpdelayline2[dly->idelayinput] = 0;
		}

		DLY_MovePointer( dly );
	}
}

/*
=============
DLY_CheckNewDelayVal

Update delay processor settings if we are in new room
=============
*/
static char DLY_CheckNewDelayVal( void )
{
	dly_t *dly = &monodly;
	float delay = sxdly_delay.value;

	if( sxdly_delay.changed)
	{
		if( delay == 0 )
		{
			DLY_Free( dly );
		}
		else
		{
			delay = Q_min( delay, MAX_MONO_DELAY );
			dly->delaysamples = (int)(delay * idsp_dma_speed) << sxhires;

			// init dly
			if( !dly->lpdelayline )
			{
				char res = DLY_Init( dly, MAX_MONO_DELAY, false);
				if (res) return res;
			}

			if( dly->lpdelayline )
			{
				memset( dly->lpdelayline, 0, dly->cdelaysamplesmax * sizeof( int ) );
				dly->lp0 = dly->lp1 = dly->lp2 = 0;
			}

			dly->idelayinput = 0;
			dly->idelayoutput = dly->cdelaysamplesmax - dly->delaysamples;

			if( !dly->delaysamples )
				DLY_Free( dly );

		}
	}

	dly->lp = sxdly_lp.value;
	dly->delayfeedback = 255 * sxdly_feedback.value;

	return 0;
}

/*
=============
DLY_DoDelay

Do delay processing
=============
*/
static void DLY_DoDelay( portable_samplepair_t *paint, int count )
{
	dly_t *dly = &monodly;

	if( !dly->lpdelayline || !count )
		return; // inactive

	for( ; count; count--, paint++ )
	{
		int delay = dly->lpdelayline[dly->idelayoutput];

		// don't process if delay line and left/right samples are zero
		if( delay || paint->left || paint->right )
		{
			// calculate delayed value from average
			int val = (( paint->left + paint->right ) >> 1 ) + (( dly->delayfeedback * delay ) >> 8);
			val = CLIP16( val );

			if( dly->lp ) // lowpass
			{
				val = ( dly->lp0 + dly->lp1 + val ) / 3;
				dly->lp0 = dly->lp1;
				dly->lp1 = val;
			}

			dly->lpdelayline[dly->idelayinput] = val;

			val >>= 2;

			paint->left = CLIP16( paint->left + val );
			paint->right = CLIP16( paint->right + val );
		}
		else
		{
			dly->lpdelayline[dly->idelayinput] = 0;
			dly->lp0 = dly->lp1 = dly->lp2 = 0;
		}

		DLY_MovePointer( dly );
	}
}

/*
===========
RVB_SetUpDly

Set up dly for reverb
===========
*/
static char RVB_SetUpDly( dly_t *dly, float delay, int kmod )
{
	int	samples;

	delay = Q_min( delay, MAX_REVERB_DELAY );
	samples = (int)(delay * idsp_dma_speed) << sxhires;

	if( !dly->lpdelayline )
	{
		dly->delaysamples = samples;
		char res = DLY_Init( dly, MAX_REVERB_DELAY, false);
		if (res) return res;
	}

	dly->modcur = dly->mod = (int)(kmod * idsp_dma_speed / 11025) << sxhires;

	// set up crossfade, if delay has changed
	if( dly->delaysamples != samples )
	{
		dly->idelayoutputxf = dly->idelayinput - samples;
		if( dly->idelayoutputxf < 0 )
			dly->idelayoutputxf += dly->cdelaysamplesmax;
		dly->xfade = REVERB_XFADE;
	}

	if( !dly->delaysamples )
		DLY_Free( dly );

	return 0;
}

/*
===========
RVB_CheckNewReverbVal

Update reverb settings if we are in new room
===========
*/
static char RVB_CheckNewReverbVal( void )
{
	dly_t *dly1 = &reverbdly[0];
	dly_t *dly2 = &reverbdly[1];
	float delay = sxrvb_size.value;

	if(sxrvb_size.changed)
	{
		if( delay == 0.0f )
		{
			DLY_Free( dly1 );
			DLY_Free( dly2 );
		}
		else
		{
			char res = RVB_SetUpDly( dly1, delay, 500 );
			if (res) return res;

			if (res = RVB_SetUpDly( dly2, delay * 0.71f, 700 )) { DLY_Free(dly1); return res; }
		}
	}

	dly1->lp = dly2->lp = sxrvb_lp.value;
	dly1->delayfeedback = dly2->delayfeedback = (int)(255 * sxrvb_feedback.value);

	return 0;
}

/*
===========
RVB_DoReverbForOneDly

Do reverberation for one dly
===========
*/
static int RVB_DoReverbForOneDly( dly_t *dly, const int vlr, const portable_samplepair_t *samplepair )
{
	int	delay;
	int	voutm = 0;

	if( --dly->modcur < 0 )
		dly->modcur = dly->mod;

	delay = dly->lpdelayline[dly->idelayoutput];

	if( dly->xfade || delay || samplepair->left || samplepair->right )
	{
		int	val, valt;

		// modulate delay rate
		if( !dly->mod )
		{
			dly->idelayoutputxf = dly->idelayoutput + ((RNDLONG( 0, 255 ) * delay) >> 9 );

			dly->idelayoutputxf %= dly->cdelaysamplesmax;

			dly->xfade = REVERB_XFADE;
		}

		if( dly->xfade )
		{
			int samplexf = (dly->lpdelayline[dly->idelayoutputxf] * (REVERB_XFADE - dly->xfade)) / REVERB_XFADE;
			delay = ((delay * dly->xfade) / REVERB_XFADE) + samplexf;

			if( ++dly->idelayoutputxf >= dly->cdelaysamplesmax )
				dly->idelayoutputxf = 0;

			if( --dly->xfade == 0 )
				dly->idelayoutput = dly->idelayoutputxf;
		}


		if( delay )
		{
			val = vlr + ( ( dly->delayfeedback * delay ) >> 8 );
			val = CLIP16( val );
		}
		else
			val = vlr;

		if( dly->lp )
		{
			valt = (dly->lp0 + val) >> 1;
			dly->lp0 = val;
		}
		else
			valt = val;

		voutm = dly->lpdelayline[dly->idelayinput] = valt;
	}
	else
	{
		voutm = dly->lpdelayline[dly->idelayinput] = 0;
		dly->lp0 = 0;
	}

	DLY_MovePointer( dly );

	return voutm;

}

/*
===========
RVB_DoReverb

Do reverberation processing
===========
*/
static void RVB_DoReverb( portable_samplepair_t *paint, int count )
{
	dly_t *dly1 = &reverbdly[0];
	dly_t *dly2 = &reverbdly[1];

	if( !dly1->lpdelayline )
		return;

	for( ; count; count--, paint++ )
	{
		int vlr = ( paint->left + paint->right ) >> 1;
		int voutm;

		voutm = RVB_DoReverbForOneDly( dly1, vlr, paint );
		voutm += RVB_DoReverbForOneDly( dly2, vlr, paint );

		if( dsp_coeff_table.value == 1.0f )
			voutm /= 6; // alpha
		else voutm = (11 * voutm) >> 6;

		paint->left = CLIP16( paint->left + voutm );
		paint->right = CLIP16( paint->right + voutm );
	}
}

/*
===========
RVB_DoAMod

Do amplification modulation processing
===========
*/
static void RVB_DoAMod( portable_samplepair_t *paint, int count )
{
	if( !sxmod_lowpass.value && !sxmod_mod.value)
		return;

	for( ; count; count--, paint++ )
	{
		portable_samplepair_t res = *paint;

		if( sxmod_lowpass.value )
		{
			res.left  = rgsxlp[0] + rgsxlp[1] + rgsxlp[2] + rgsxlp[3] + rgsxlp[4] + res.left;
			res.right = rgsxlp[5] + rgsxlp[6] + rgsxlp[7] + rgsxlp[8] + rgsxlp[9] + res.right;

			res.left >>= 2;
			res.right >>= 2;

			rgsxlp[4] = paint->left;
			rgsxlp[9] = paint->right;

			rgsxlp[0] = rgsxlp[1];
			rgsxlp[1] = rgsxlp[2];
			rgsxlp[2] = rgsxlp[3];
			rgsxlp[3] = rgsxlp[4];
			rgsxlp[4] = rgsxlp[5];
			rgsxlp[5] = rgsxlp[6];
			rgsxlp[6] = rgsxlp[7];
			rgsxlp[7] = rgsxlp[8];
			rgsxlp[8] = rgsxlp[9];
		}

		if( sxmod_mod.value)
		{
			if( --sxmod1cur < 0 )
				sxmod1cur = sxmod1;

			if( !sxmod1 )
				sxamodlt = RNDLONG( 32, 255 );

			if( --sxmod2cur < 0 )
				sxmod2cur = sxmod2;

			if( !sxmod2 )
				sxamodrt = RNDLONG( 32, 255 );

			res.left = (sxamodl * res.left) >> 8;
			res.right = (sxamodr * res.right) >> 8;

			if( sxamodl < sxamodlt )
				sxamodl++;
			else if( sxamodl > sxamodlt )
				sxamodl--;

			if( sxamodr < sxamodrt )
				sxamodr++;
			else if( sxamodr > sxamodrt )
				sxamodr--;
		}

		paint->left = CLIP16( res.left );
		paint->right = CLIP16( res.right );
	}
}

static char SX_CheckPresets( void )
{
	if( dsp_coeff_table.changed)
	{
		switch( (int)dsp_coeff_table.value )
		{
		case 0: // release
			ptable = rgsxpre;
			break;
		case 1: // alpha
			ptable = rgsxpre_hlalpha052;
			break;
		default:
			ptable = rgsxpre;
			break;
		}

		SX_ReloadRoomFX();
		room_typeprev = -1;
		dsp_coeff_table.changed = false;
	}

	idsp_room = /*cl.local.waterlevel > 2 ? roomwater_type.value :*/ room_type.value;

	// don't pass invalid presets
	idsp_room = bound( 0, idsp_room, MAX_ROOM_TYPES );

	if( hisound.changed)
	{
		sxhires = bound(0, (int)hisound.value, 3);
		hisound.changed = false;
	}

	if( idsp_room == room_typeprev && idsp_room == 0 )
		return 0;

	if( idsp_room != room_typeprev )
	{
		const sx_preset_t *cur = &ptable[idsp_room];

		Cvar_DirectSetValue( &sxmod_lowpass, cur->room_lp );
		Cvar_DirectSetValue( &sxmod_mod, cur->room_mod );
		Cvar_DirectSetValue( &sxrvb_size, cur->room_size );
		Cvar_DirectSetValue( &sxrvb_feedback, cur->room_refl );
		Cvar_DirectSetValue( &sxrvb_lp, cur->room_rvblp );
		Cvar_DirectSetValue( &sxdly_delay, cur->room_delay );
		Cvar_DirectSetValue( &sxdly_feedback, cur->room_feedback );
		Cvar_DirectSetValue( &sxdly_lp, cur->room_dlylp );
		Cvar_DirectSetValue( &sxste_delay, cur->room_left );
	}

	room_typeprev = idsp_room;

	char res = RVB_CheckNewReverbVal( );
	if (res) return res;
	if (res = DLY_CheckNewDelayVal( )) return res;
	if (res = DLY_CheckNewStereoDelayVal()) return res;

	sxrvb_size.changed = false;
	sxdly_delay.changed = false;
	sxste_delay.changed = false;

	return 0;
}

/*
===========
SX_RoomFX

(xash dsp interface)
===========
*/

char SX_RoomFX( portable_samplepair_t *paint, int num_samples )
{
	if( room_off.value || !num_samples ) return 0;

	char res = SX_CheckPresets();
	if (res) return res;

	RVB_DoAMod( paint, num_samples );
	RVB_DoReverb( paint, num_samples );
	DLY_DoDelay( paint, num_samples );
	DLY_DoStereoDelay( paint, num_samples );

	return 0;
}

/*
===========
SX_ClearState

(xash dsp interface)
===========
*/
void SX_ClearState( void )
{
	//Cvar_DirectSet( &room_type, "0" );
	room_type.value = 0;
	SX_ReloadRoomFX();
}

#if 0
static void SX_Profiling_f( void )
{
	portable_samplepair_t	testbuffer[512];
	float			oldroom = room_type
	double			start, end;

	for( int i = 0; i < ARRAYSIZE( testbuffer ); i++ )
	{
		testbuffer[i].left = COM_RandomLong( 0, 3000 );
		testbuffer[i].right = COM_RandomLong( 0, 3000 );
	}

	if( Cmd_Argc() > 1 )
	{
		Cvar_DirectSetValue( &room_type, Q_atof( Cmd_Argv( 1 )));
		SX_ReloadRoomFX();
		SX_CheckPresets(); // we just need idsp_room immediately, for message below
	}

	Con_Printf( "Profiling 10000 calls to DSP. Sample count is 512, room_type is %i\n", idsp_room );

	start = Platform_DoubleTime();
	for( int calls = 10000; calls; calls-- )
	{
		SX_RoomFX( testbuffer, 512 );
	}
	end = Platform_DoubleTime();

	Con_Printf( "----------\nTook %g seconds.\n", end - start );

	if( Cmd_Argc() > 1 )
	{
		Cvar_DirectSetValue( &room_type, oldroom );
		SX_ReloadRoomFX();
		SX_CheckPresets();
	}
}
#endif