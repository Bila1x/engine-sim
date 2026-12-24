#ifndef ATG_ENGINE_SIM_DTV_H
#define ATG_ENGINE_SIM_DTV_H

// The submodule is only needed when building with -DDTV=ON
#ifdef ATG_ENGINE_SIM_VIDEO_CAPTURE
#include "../dependencies/submodules/direct-to-video/include/dtv.h"
#endif /* ATG_ENGINE_SIM_VIDEO_CAPTURE */

#endif /* ATG_ENGINE_SIM_DTV_H */
