// Local optical effects; no simulation state. GPL version 2 or later.
#ifndef ARMAGETRON_LIGHTCYCLE_EFFECTS_H
#define ARMAGETRON_LIGHTCYCLE_EFFECTS_H
#include "aa_config.h"
#ifndef DEDICATED
namespace gLightcycleEffects
{
void Render(float r, float g, float b, float seconds, float speed, float birthAge);
void GroundLight(float r, float g, float b, float assembly, bool braking, bool small,
                 float speed, float bank);
}
#endif
#endif
