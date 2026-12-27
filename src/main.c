#include "dspmodule.h"

#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>
#include <stdlib.h>

#include "dsp.h"

const unsigned short dspmodule_requiredAPIversion = 5;

#if 0

struct dly_s
{
    size_t maxqueuesamples;
    size_t inptr, outptr;

    int outxf, xfade, duration, feedback;
    bool lp;
    int lp0, lp1, lp2;

    bool mod;
    int modcur;

    int *line;
} typedef dly_t;

static dly_t monodly = {0}, reverbdly[2] = {0}, stereodly = {0};

#define MAXLP 10
static int rgsxlp[MAXLP] = {0};

static int sxamodr = 255, sxamodl = 255, sxamodrt = 255, sxamodlt = 255;
static int sxmod1cur, sxmod2cur, sxmod1, sxmod2, sxhires = 2;

#define DSP_DMA_SPEED 48000;
static int idsp_dma_speed = DSP_DMA_SPEED;

struct frame_s { int left, right; } typedef frame_t;

static struct
{
    float lowpass, mod;
    float rvbsize, rvbfeedback, rvblp;
    float dlyduration, dlyfeedback, dlylp;
    float stedelay;
} dspopts;

#define MAX_MONO_DELAY 0.4
#define MAX_REVERB_DELAY 0.1
#define REVERB_XFADE 32
#define MAX_STEREO_DELAY 0.1

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

static char dly_init(dly_t *dly, float delay);
static void dly_free(dly_t *dly);

#endif

static struct
{
    void *inleft, *inright, *outleft, *outright;
} ports;

DSPModuleReturnCode dspmodule_startup(const DSPLoaderAPI * restrict lapi, DSPModuleStartupFunctionOptions * restrict opts)
{

    if (!(ports.inleft = lapi->addport("inleft", NULL, DSPPortDirection_Input, 0)))
    { lapi->log(DSPLogLevel_Fatal, "failed creating input left port"); return DSPModuleReturnCode_Stop; }
    if (!(ports.inright = lapi->addport("inright", NULL, DSPPortDirection_Input, 0)))
    { lapi->log(DSPLogLevel_Fatal, "failed creating input right port"); return DSPModuleReturnCode_Stop; }

    if (!(ports.outleft = lapi->addport("outleft", NULL, DSPPortDirection_Output, 0)))
    { lapi->log(DSPLogLevel_Fatal, "failed creating output left port"); return DSPModuleReturnCode_Stop; }
    if (!(ports.outright = lapi->addport("outright", NULL, DSPPortDirection_Output, 0)))
    { lapi->log(DSPLogLevel_Fatal, "failed creating output right port"); return DSPModuleReturnCode_Stop; }

    #if 0
    sxmod1cur = sxmod1 = 350 * (idsp_dma_speed / 11025);
    sxmod2cur = sxmod2 = 450 * (idsp_dma_speed / 11025);

    // check new delay val.
    {
        float delay = MIN(dspopts.dlyduration, MAX_MONO_DELAY);
        monodly.duration = (int)(delay * idsp_dma_speed) << sxhires;
        monodly.outptr = monodly.maxqueuesamples - monodly.duration;
        
        monodly.lp = false;//sxdly_lp.value
        monodly.feedback = 255 * dspopts.dlyfeedback;
    }
    #endif

    SX_Init();

    opts->sysname = "dsphl1";
    opts->dispname = "Half-Life DSP";
    opts->forcerate = 48000;
    return DSPModuleReturnCode_Continue;
}

DSPModuleReturnCode dspmodule_process(const DSPLoaderAPI * restrict lapi, DSPModuleProcessFunctionOptions * restrict opts)
{
    if (opts->rate != 48000) { lapi->log(DSPLogLevel_Fatal, "incomatible rate"); return DSPModuleReturnCode_Stop; }

    float *outleft = lapi->getportbuffer(ports.outleft, opts->duration);
    float *outright = lapi->getportbuffer(ports.outright, opts->duration);
    if (!outleft && !outright) return DSPModuleReturnCode_Continue;

    const float *inleft = lapi->getportbuffer(ports.inleft, opts->duration);
    const float *inright = lapi->getportbuffer(ports.inright, opts->duration);

    #if 0
    porta frames[opts->duration];
    for (unsigned long i = 0; i < opts->duration; i++)
    {
        frames[i].left = (inleft ? inleft[i] : 0) * (USHRT_MAX) + SHRT_MIN;
        frames[i].right = (inright ? inright[i] : 0) * (USHRT_MAX) + SHRT_MIN;
    }
    #endif

    portable_samplepair_t buff[opts->duration];
    for (unsigned long i = 0; i < opts->duration; i++)
    {
        buff[i].left = (inleft ? inleft[i] : 0) * SHRT_MAX;
        buff[i].right = (inright ? inright[i] : 0) * SHRT_MAX;
    }

    double time = opts->nsectime / (double)1000000000;
    static double starttime = -1;
    if (starttime < 0) starttime = time;
    double worktime = time - starttime;

    static bool presettoggled = false;
    if (!presettoggled && worktime > 10)
    {
        presettoggled = true;
        room_type.value = 19;
        room_type.changed = true;
        lapi->log(DSPLogLevel_Info, "room_type changed");
    }

    if (SX_RoomFX(buff, opts->duration))
    { lapi->log(DSPLogLevel_Fatal, "SX_RoomFX error"); return DSPModuleReturnCode_Stop; }

    static bool statprinted = false;
    if (!statprinted && presettoggled)
    {
        statprinted = true;
        lapi->log(DSPLogLevel_Info, "sx_mod: %f\nsxmod_lowpass: %f\nsxdly_delay: %f\nsxdly_feedback: %f\n",
            sxmod_mod, sxmod_lowpass, sxdly_delay, sxdly_feedback);
    }

    for (unsigned long i = 0; i < opts->duration; i++)
    {
        if (outleft) outleft[i] = (inleft ? inleft[i] : 0) + buff[i].left / (float)SHRT_MAX;
        if (outright) outright[i] = (inright ? inright[i] : 0) + buff[i].right / (float)SHRT_MAX;
    }

    return DSPModuleReturnCode_Continue;
}
#if 0
static char dly_init(dly_t *dly, float delay, int duration)
{
    dly_free(dly);

    dly->maxqueuesamples = ((int)(delay * idsp_dma_speed) << sxhires) + 1;
    if (!(dly->line = malloc(dly->maxqueuesamples * sizeof(int)))) return 1;
    memset(dly->line, 0, dly->maxqueuesamples * sizeof(int));
    dly->xfade = 0;

    dly->mod = dly->modcur = 0;
    dly->lp = true;
    dly->lp0 = dly->lp1 = dly->lp2 = 0;

    dly->inptr = 0;
    if (duration > 0) dly->duration = duration; // auxiliary code.
    dly->outptr = dly->maxqueuesamples - dly->duration;
    return 0;
}

static void dly_free(dly_t *dly)
{
    free(dly->line);
    dly->line = NULL;
}

static void dly_movepointer(dly_t *dly)
{
    if (++dly->inptr >= dly->maxqueuesamples) dly->inptr = 0;
    if (++dly->outptr >= dly->maxqueuesamples) dly->outptr = 0;
}

static char dly_checknewdelayval(void)
{
    float delay = dspopts.dlyduration;
    if (delay == 0) dly_free(&monodly);
    else
    {
        delay = MIN(delay, MAX_MONO_DELAY);
        monodly.duration = (int)(delay * idsp_dma_speed) << sxhires;
        if (monodly.line)
        {
            memset(monodly.line, 0, monodly.maxqueuesamples * sizeof(int));
            monodly.lp0 = monodly.lp1 = monodly.lp2 = 0;
        }
        else dly_init(&monodly, MAX_MONO_DELAY, -1);

        if (!monodly.duration) dly_free(&monodly);
    }
}
#endif