#ifndef ARMAGETRON_LIGHT_COLOUR_H
#define ARMAGETRON_LIGHT_COLOUR_H

// Bike inlays, ribbon edges and the illuminated membrane share display RGB.
// Keep the glow in the source colour. Only the hottest part of a resolved
// filament gets a pale glint. Limit the sum uniformly before RGB8 clipping.
namespace gLightColour
{
inline char const* ShaderSource()
{
    return R"GLSL(#version 120
vec3 lightCore(vec3 tint,float heat) {
    float glint=0.08*smoothstep(0.35,0.9,heat)+0.46*smoothstep(0.94,1.0,heat);
    return mix(tint,vec3(1.0),glint);
}
vec3 boundedLight(vec3 emission) {
    float peak=max(emission.r,max(emission.g,emission.b));
    float scale=min(1.0,0.98/max(peak,0.00001));
    return emission*scale;
}
)GLSL";
}
} // namespace gLightColour
#endif
