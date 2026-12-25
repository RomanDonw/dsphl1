#include "dspmodule.h"

const unsigned short dspmodule_requiredAPIversion = 5;

DSPModuleReturnCode dspmodule_startup(const DSPLoaderAPI * restrict lapi, DSPModuleStartupFunctionOptions * restrict opts)
{
    opts->sysname = "dsphl1";
    opts->dispname = "Half-Life DSP";
    return DSPModuleReturnCode_Quit;
}

DSPModuleReturnCode dspmodule_process(const DSPLoaderAPI * restrict lapi, DSPModuleProcessFunctionOptions * restrict opts)
{ return DSPModuleReturnCode_Quit; }
