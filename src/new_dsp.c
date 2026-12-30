#include "new_dsp.h"

#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#include <limits.h>

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

struct dly_s
{
    short *line, *line2;
    size_t length;
    size_t inoffset, outoffset;

    int outxf, xfade, duration, feedback;
    bool lp;
    int lp0, lp1, lp2;

    bool mod;
    int modcur;
} typedef dly_t;

static struct { dly_t mono, reverb[2], stereo; } dlys;

#define MAX_MONO_DELAY 0.4f
#define MAX_REVERB_DELAY 0.1f
#define REVERB_XFADE 32
#define MAX_STEREO_DELAY 0.1f
#define MAXLP 10

static int rgsxlp[MAXLP];
static int sxamodr, sxamodl, sxamodrt, sxamodlt, idsp_dma_speed = 11025;
static int sxmod1cur, sxmod2cur, sxmod1, sxmod2;
static unsigned char sxhires;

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

static char dly_init(dly_t *dly, float delay, bool initsecondline);
static void dly_free(dly_t *dly);
static void dly_moveptr(dly_t *dly);
static char rvb_setupdly(dly_t *dly, float delay, int kmod);
static int rvb_proconedly(dly_t *dly, int vlr, bool hassignal);

static float sxmod_lowpass;
static float sxmod_mod;

char dsp_init(unsigned char preset)
{
    if (preset >= sizeof(rgsxpre) / sizeof(*rgsxpre)) return 1;

    memset(&dlys, 0, sizeof(dlys));
    memset(rgsxlp, 0, sizeof(rgsxlp));
    sxamodr = sxamodl = sxamodrt = sxamodlt = 255;
    sxhires = 2;
    sxmod1cur = sxmod1 = 350 * (idsp_dma_speed / 11025);
    sxmod2cur = sxmod2 = 450 * (idsp_dma_speed / 11025);

    sxmod_lowpass = rgsxpre[preset].room_lp;
    sxmod_mod = rgsxpre[preset].room_mod;
    float sxrvb_size = rgsxpre[preset].room_size;
    float sxrvb_feedback = rgsxpre[preset].room_refl;
    float sxrvb_lp = rgsxpre[preset].room_rvblp;
    float sxdly_delay = rgsxpre[preset].room_delay;
    float sxdly_feedback = rgsxpre[preset].room_feedback;
    float sxdly_lp = rgsxpre[preset].room_dlylp;
    float sxste_delay = rgsxpre[preset].room_left;

    char ret = 0;

    // RVB_CheckNewReverbVal
    {
        // branch !sxrvb_size ignored.
        if (sxrvb_size)
        {
            if (ret = rvb_setupdly(dlys.reverb, sxrvb_size, 500)) goto errq_generic;
            if (ret = rvb_setupdly(dlys.reverb + 1, sxrvb_size * 0.71, 700)) goto errq_afterrvbdly1;
        }

        dlys.reverb[0].lp = dlys.reverb[1].lp = (bool)sxrvb_lp;
        dlys.reverb[0].feedback = dlys.reverb[1].feedback = (int)(255 * sxrvb_feedback);
    }

    // DLY_CheckNewDelayVal
    if (sxdly_delay)
    {
        float delay = MIN(sxdly_delay, MAX_MONO_DELAY);
        dlys.mono.duration = (size_t)(delay * idsp_dma_speed) << sxhires;
        if (dlys.mono.duration && (ret = dly_init(&dlys.mono, MAX_MONO_DELAY, false))) goto errq_afterrvbdly2;
        // block if (dly->lpdelayline) ignored.
        // block dly->idelayinput ignored.
        //if (!dlys.mono.duration) dly_free(&dlys.mono); // maybe also remove it.
        dlys.mono.lp = (bool)sxdly_lp;
        dlys.mono.feedback = 255 * sxdly_feedback;
    }

    // DLY_CheckNewStereoDelayVal
    if (sxste_delay)
    {
        float delay = MIN(sxste_delay, MAX_STEREO_DELAY);
        size_t duration = (size_t)(delay * idsp_dma_speed) << sxhires;
        dlys.stereo.duration = duration;
        if (dlys.stereo.duration && (ret = dly_init(&dlys.stereo, MAX_STEREO_DELAY, true))) goto errq_aftermonodelay;
        // block dly->delaysamples != samples skipped.
        // dly->modcur = dly-mod = 0 ignored.
        // if (!dly->delaysamples) dly_free(...); ignored.
    }

    return 0;
    errq_afterstereodelay:
        dly_free(&dlys.stereo);
    errq_aftermonodelay:
        dly_free(&dlys.mono);
    errq_afterrvbdly2:
        dly_free(dlys.reverb + 1);
    errq_afterrvbdly1:
        dly_free(dlys.reverb);
    errq_generic:
    return ret;
}

#define RNDLONG(min, max) ((((long)rand()) % (((long)max) - ((long)min) + 1)) + ((long)min))
#define BOUND(min, x, max) ((x) > (max) ? (max) : ((x) < (min) ? (min) : (x)))
#define CLIP16(x) (BOUND(SHRT_MIN + 8, (x), SHRT_MAX - 8))

void dsp_process(dspframe_t *frames, size_t count)
{
    if (!count) return;

    // DoAMod
    if (sxmod_lowpass || sxmod_mod)
    {
        for (size_t i = 0; i < count; i++)
        {
            dspframe_t f = frames[i];
            
            if (sxmod_lowpass)
            {
                f.left += rgsxlp[0] + rgsxlp[1] + rgsxlp[2] + rgsxlp[3] + rgsxlp[4];
                f.right += rgsxlp[5] + rgsxlp[6] + rgsxlp[7] + rgsxlp[8] + rgsxlp[9];

                f.left >>= 2;
                f.right >>= 2;
                
                rgsxlp[4] = frames[i].left;
                rgsxlp[9] = frames[i].left;

                for (size_t j = 0; j < MAXLP - 1; j++) rgsxlp[j] = rgsxlp[j + 1];
            }

            if (sxmod_mod)
            {
                if (--sxmod1cur < 0) sxmod1cur = sxmod1;
                if (!sxmod1) sxamodlt = RNDLONG(32, 255);

                if (--sxmod2cur < 0) sxmod2cur = sxmod2;
                if (!sxmod2) sxamodrt = RNDLONG(32, 255);

                f.left = (sxamodl * f.left) >> 8;
                f.right = (sxamodr * f.right) >> 8;

                if (sxamodl < sxamodlt) sxamodl++;
                else if (sxamodl > sxamodlt) sxamodl--;

                if (sxamodr < sxamodrt) sxamodr++;
                else if (sxamodr > sxamodrt) sxamodr--;
            }

            frames[i].left = CLIP16(f.left);
            frames[i].right = CLIP16(f.right);
        }
    }

    // RVB_DoReverb
    {
        if (dlys.reverb[0].line)
        {
            for (size_t i = 0; i < count; i++)
            {
                int vlr = ((int)frames[i].left + (int)frames[i].right) >> 1;
                int voutm = rvb_proconedly(dlys.reverb, vlr, frames[i].left || frames[i].right);
                voutm += rvb_proconedly(dlys.reverb, vlr, frames[i].left || frames[i].right);
                // if (dsp_coeff_table == 1.0f) voutm /= 6; // alpha
                /*else*/voutm = (11 * voutm) >> 6;
                frames[i].left = CLIP16((int)frames[i].left + voutm);
                frames[i].right = CLIP16((int)frames[i].right + voutm);
            }
        }
    }

    // DLY_DoDelay
    {
        //if (count)
        if (dlys.mono.line)
        {
            for (size_t i = 0; i < count; i++)
            {
                short delay = dlys.mono.line[dlys.mono.outoffset];
                if (delay || frames[i].left || frames[i].right)
                {
                    // short val = ...
                    int val = CLIP16(((int)(frames[i].left + frames[i].right) >> 1) + ((int)(dlys.mono.feedback * delay) >> 8));
                    if (dlys.mono.lp)
                    {
                        val = (dlys.mono.lp0 + dlys.mono.lp1 + val) / 3;
                        dlys.mono.lp0 = dlys.mono.lp1;
                        dlys.mono.lp1 = val;
                    }

                    dlys.mono.line[dlys.mono.inoffset] = (short)val;
                    val >>= 2;

                    frames[i].left = CLIP16(frames[i].left + val);
                    frames[i].right = CLIP16(frames[i].right + val);
                }
                else
                {
                    dlys.mono.line[dlys.mono.inoffset] = 0;
                    dlys.mono.lp0 = dlys.mono.lp1 = dlys.mono.lp2 = 0;
                }
                dly_moveptr(&dlys.mono);
            }
        }
    }

    // DLY_DoStereoDelay
    {
        // maybe remove second check.
        if (dlys.stereo.line && dlys.stereo.line2)
        {
            for (size_t i = 0; i < count; i++)
            {
                if (dlys.stereo.mod && --dlys.stereo.modcur < 0) dlys.stereo.modcur = dlys.stereo.mod;
                int delay1 = dlys.stereo.line[dlys.stereo.outoffset];
                int delay2 = dlys.stereo.line2[dlys.stereo.outoffset];
                if (delay1 || delay2 || frames[i].left || frames[i].right)
                {
                    if ( dlys.stereo.mod && !dlys.stereo.xfade && !dlys.stereo.modcur)
                    {
                        dlys.stereo.outxf = dlys.stereo.outoffset + ((RNDLONG(0, 255) * dlys.stereo.duration) >> 9);
                        dlys.stereo.xfade = 128;
                    }
                    dlys.stereo.outxf %= dlys.stereo.length;

                    if (dlys.stereo.xfade)
                    {
                        int samplexf1 = dlys.stereo.line[dlys.stereo.outxf] * (128 - dlys.stereo.xfade) >> 7;
                        int samplexf2 = dlys.stereo.line2[dlys.stereo.outxf] * (128 - dlys.stereo.xfade) >> 7;

                        delay1 = samplexf1 + ((delay1 * dlys.stereo.xfade) >> 7);
                        delay2 = samplexf2 + ((delay2 * dlys.stereo.xfade) >> 7);

                        if (++dlys.stereo.outxf >= dlys.stereo.length) dlys.stereo.outxf = 0;
                        if (!(--dlys.stereo.xfade)) dlys.stereo.outoffset = dlys.stereo.outxf;
                    }

                    dlys.stereo.line[dlys.stereo.inoffset] = CLIP16(frames[i].left);
                    dlys.stereo.line2[dlys.stereo.inoffset] = CLIP16(frames[i].right);
                    frames[i].left = delay1;
                    frames[i].right = delay2;
                }
                else
                {
                    dlys.stereo.line[dlys.stereo.inoffset] = 0;
                    dlys.stereo.line2[dlys.stereo.inoffset] = 0;
                }
                dly_moveptr(&dlys.stereo);
            }
        }
    }
}

void dsp_quit(void)
{
    dly_free(&dlys.stereo);
    dly_free(&dlys.mono);
    dly_free(dlys.reverb + 1);
    dly_free(dlys.reverb);
}

static char dly_init(dly_t *dly, float delay, bool initsecondline)
{
    free(dly->line);

    {
        dly->length = ((size_t)(delay * idsp_dma_speed) << sxhires) + 1;
        const size_t linesz = dly->length * sizeof(short);
        if (!(dly->line = malloc(linesz))) return 1;
        memset(dly->line, 0, linesz);

        if (initsecondline)
        {
            if (!(dly->line2 = malloc(linesz))) { free(dly->line); return 1; }
            memset(dly->line2, 0, linesz);
        }
        else dly->line2 = NULL;
    }
    dly->xfade = 0;

    dly->mod = dly->modcur = 0;

    dly->lp = true;
    dly->lp0 = dly->lp1 = dly->lp2 = 0;

    dly->inoffset = 0;
    dly->outoffset = dly->length - dly->duration;

    return 0;
}

static void dly_free(dly_t *dly)
{
    if (dly->line)
    { free(dly->line); dly->line = NULL; }
    free(dly->line2); dly->line2 = NULL;
}

static void dly_moveptr(dly_t *dly)
{
    if (++dly->inoffset >= dly->length) dly->inoffset = 0;
    if (++dly->outoffset >= dly->length) dly->outoffset = 0;
}

// optimize it.
static char rvb_setupdly(dly_t *dly, float delay, int kmod)
{
    size_t duration = (size_t)(MIN(delay, MAX_REVERB_DELAY) * idsp_dma_speed) << sxhires;

    #if 0
    if (!dly->line)
    {
    #endif
    dly->duration = duration;
    if (duration)
    {
        //dly->duration = duration;
        char res = dly_init(dly, MAX_REVERB_DELAY, false);
        if (res) return res;
    }

    dly->modcur = (int)(kmod * idsp_dma_speed / 11025) << sxhires;

    #if 0
    if (dly->duration != duration)
    {
        dly->outxf = dly->inoffset - duration;
        if (dly->outxf < 0) dly->outxf += dly->length;
        dly->xfade = REVERB_XFADE;
    }

    if (!dly->duration) dly_free(dly);
    #endif

    return 0;
}

static int rvb_proconedly(dly_t *dly, int vlr, bool hassignal)
{
    int ret;
    if (--dly->modcur < 0) dly->modcur = dly->mod;
    short delay = dly->line[dly->outoffset];
    if (dly->xfade || delay || hassignal)
    {
        int val, valt;
        if (!dly->mod)
        {
            dly->outxf = dly->outoffset + ((RNDLONG(0, 255) * delay) >> 9);
            dly->outxf %= dly->length;
            dly->xfade = REVERB_XFADE;
        }
        if (dly->xfade)
        {
            int samplexf = (dly->line[dly->outxf] * (REVERB_XFADE - dly->xfade)) / REVERB_XFADE;
            delay = ((delay * dly->xfade) / REVERB_XFADE) + samplexf;
            if (++dly->outxf >= dly->length) dly->outxf = 0;
            if (!(--dly->xfade)) dly->outoffset = dly->outxf;
        }

        val = delay ? CLIP16(vlr + ((dly->feedback * delay) >> 8)) : vlr;
        if (dly->lp) { valt = (dly->lp0 + val) >> 1; dly->lp0 = val; }
        else valt = val;

        ret = dly->line[dly->inoffset] = valt;
    }
    else
    { ret = dly->line[dly->inoffset] = 0; dly->lp0 = 0; }

    dly_moveptr(dly);
    return ret;
}