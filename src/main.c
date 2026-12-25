#include "dspmodule.h"

#include <stddef.h>
#include <stdbool.h>
#include <string.h>

const unsigned short dspmodule_requiredAPIversion = 5;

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

    sxmod1cur = sxmod1 = 350 * (idsp_dma_speed / 11025);
    sxmod2cur = sxmod2 = 450 * (idsp_dma_speed / 11025);

    opts->sysname = "dsphl1";
    opts->dispname = "Half-Life DSP";
    opts->forcerate = DSP_DMA_SPEED;
    return DSPModuleReturnCode_Continue;
}

DSPModuleReturnCode dspmodule_process(const DSPLoaderAPI * restrict lapi, DSPModuleProcessFunctionOptions * restrict opts)
{
    float *outleft = lapi->getportbuffer(ports.outleft, opts->duration);
    float *outright = lapi->getportbuffer(ports.outright, opts->duration);
    if (!outleft && !outright) return DSPModuleReturnCode_Continue;

    const float *inleft = lapi->getportbuffer(ports.inleft, opts->duration);
    const float *inright = lapi->getportbuffer(ports.inright, opts->duration);

    frame_t frames[opts->duration];
    
}
