#ifndef ARMAGETRON_LIGHTCYCLE_MATERIAL_H
#define ARMAGETRON_LIGHTCYCLE_MATERIAL_H

#include "aa_config.h"

#ifndef DEDICATED
#include "rGL.h"
#include "rScreen.h"
#include "tConsole.h"
#include "gLightColour.h"
#include <algorithm>
#include <cmath>

// Smooth materials for the sculpted lightcycle. Geometry continues to provide
// ordinary GL materials and normals, so machines without shaders use lighting
// from the compatibility renderer. The trim and its spill use the player colour.
class gLightcycleMaterial
{
#ifdef HAVE_GLEW
    static GLuint& Program()
    {
        static GLuint value = 0;
        return value;
    }
    static bool& Failed()
    {
        static bool value = false;
        return value;
    }
    struct LightBindings
    {
        GLint colour = -1, axis = -1, shape = -1, rear = -1, front = -1, reactorA = -1, reactorB = -1;
        GLint clock = -1, drive = -1, brake = -1, assembly = -1, origin = -1, up = -1, forward = -1;
        GLint worldX = -1, worldY = -1, worldZ = -1, position = -1, bounce = -1;
        GLint opticalMask = -1, axleHeight = -1, riderLean = -1;
    };
    static LightBindings& Lights()
    {
        static LightBindings value;
        return value;
    }

    static void Unload()
    {
        if (Program())
            glDeleteProgram(Program());
        Program() = 0;
        Failed() = false;
        Lights() = LightBindings();
    }

    static GLuint Compile(GLenum type, char const* source)
    {
        GLuint shader = glCreateShader(type);
        char const* sources[] = {gLightColour::ShaderSource(), sr_fastRender ? "#define RACE_VIEW 1\n" : "", source};
        glShaderSource(shader, type == GL_FRAGMENT_SHADER ? 3 : 1,
                       type == GL_FRAGMENT_SHADER ? sources : &source, NULL);
        glCompileShader(shader);
        GLint success = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            char message[1024] = "";
            glGetShaderInfoLog(shader, sizeof(message) - 1, NULL, message);
            con << "Lightcycle material: " << message << "\n";
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }

    static bool Prepare()
    {
        static rCallbackBeforeScreenModeChange cleanup(&Unload);
        if (Program())
            return true;
        if (Failed() || !GLEW_VERSION_2_0)
            return false;

        char const* vertex =
            "#version 120\n"
            "varying vec3 viewPosition;\n"
            "varying vec3 viewNormal;\n"
            "varying vec3 localPosition;\n"
            "varying float riderPart;\n"
            "varying vec4 surfaceFinish;\n"
            "varying vec3 surfaceBase;\n"
            "varying vec4 opticalData;\n"
            "varying float authoredMode;\n"
            "varying vec2 authoredRing;\n"
            "uniform float riderLean;\n"
            "void main() {\n"
            // Pose the new rider in model space before any mirror transform.
            "    vec4 point = gl_Vertex;\n"
            "    vec3 normal = gl_Normal;\n"
            "    if (gl_MultiTexCoord3.x > 1.5) {\n"
            "        vec2 pose = gl_MultiTexCoord0.zw * riderLean;\n"
            "        float s = pose.y, c = 1.0 - 0.5 * s * s;\n"
            "        mat2 roll = mat2(c, s, -s, c);\n"
            "        point.yz = roll * (point.yz - vec2(0.0, 1.50)) + vec2(pose.x, 1.50);\n"
            "        normal.yz = roll * normal.yz;\n"
            "    }\n"
            "    vec4 p = gl_ModelViewMatrix * point;\n"
            "    viewPosition = p.xyz;\n"
            "    viewNormal = gl_NormalMatrix * normal;\n"
            "    localPosition = gl_Vertex.xyz;\n"
            "    riderPart = gl_MultiTexCoord3.x;\n"
            "    surfaceFinish = gl_MultiTexCoord2;\n"
            "    opticalData = gl_MultiTexCoord0;\n"
            "    authoredMode = gl_MultiTexCoord1.x;\n"
            "    authoredRing = gl_MultiTexCoord1.yz;\n"
            // The four motion channels belong to the rider. Wheels instead
            // store a constant finish ID per face in optical.z. Resolve it
            // here so a rotating rim needs no extra textures or draw calls.
            "    surfaceBase = gl_FrontMaterial.diffuse.rgb;\n"
            "    if (authoredRing.y > 0.0) {\n"
            "        float finish = floor(opticalData.z + 0.5);\n"
            "        if (finish == 1.0) {\n"
            "            surfaceBase = vec3(0.036, 0.057, 0.071);\n"
            "            surfaceFinish = vec4(0.36, 0.86, 0.10, 0.0);\n"
            "        } else if (finish == 2.0) {\n"
            "            surfaceBase = vec3(0.155, 0.215, 0.240);\n"
            "            surfaceFinish = vec4(0.119, 0.965, 0.32, 0.0);\n"
            "        } else if (finish == 3.0) {\n"
            "            surfaceBase = vec3(0.021, 0.034, 0.043);\n"
            "            surfaceFinish = vec4(0.173, 0.86, 0.43, 0.0);\n"
            "        } else if (finish == 5.0) {\n"
            "            surfaceBase = vec3(0.002, 0.003, 0.005);\n"
            "            surfaceFinish = vec4(0.52, 0.17, 0.0, 0.0);\n"
            "        }\n"
            "    } else if (riderPart > 1.5 && authoredMode > 2.5) {\n"
            "        surfaceBase = vec3(0.008, 0.011, 0.015);\n"
            "        surfaceFinish = vec4(0.26, 0.0, 0.21, 0.0);\n"
            "    }\n"
            "    gl_Position = gl_ProjectionMatrix * p;\n"
            "    gl_ClipVertex = p;\n"
            "}\n";
        char const* fragment =
            "varying vec3 viewPosition;\n"
            "varying vec3 viewNormal;\n"
            "varying vec3 localPosition;\n"
            "varying float riderPart;\n"
            "varying vec4 surfaceFinish;\n"
            "varying vec3 surfaceBase;\n"
            "varying vec4 opticalData;\n"
            "varying float authoredMode;\n"
            "varying vec2 authoredRing;\n"
            "uniform vec2 arenaPosition;\n"
            "uniform mat3 bounce;\n"
            "uniform sampler2D opticalMask;\n"
            "uniform float cycleClock;\n"
            "uniform float driveEnergy;\n"
            "uniform float braking;\n"
            "uniform float assembly;\n"
            "uniform vec3 cycleOrigin;\n"
            "uniform vec3 cycleUp;\n"
            "uniform vec3 cycleForward;\n"
            "uniform vec3 worldX;\n"
            "uniform vec3 worldY;\n"
            "uniform vec3 worldZ;\n"
            "uniform vec3 neonColour;\n"
            "uniform vec3 cycleAxis;\n"
            "uniform vec3 ringShape;\n" // radius, half width, local light reach
            "uniform vec2 axleHeight;\n"
            "uniform vec3 rearLight;\n"
            "uniform vec3 frontLight;\n"
            "uniform vec3 reactorA;\n"
            "uniform vec3 reactorB;\n"
            // Procedural finish is filtered by its pixel footprint. Fine grain
            // appears as resolution permits and converges to its average at a
            // distance instead of turning into swimming one-pixel noise.
            "float grain(float phase) {\n"
            "    float visible = 1.0 - smoothstep(0.65, 3.0, fwidth(phase));\n"
            "    return sin(phase) * visible;\n"
            "}\n"
            "float highlight(vec3 n, vec3 v, vec3 l, float power) {\n"
            "    vec3 dx = dFdx(n), dy = dFdy(n);\n"
            "    float variance = max(dot(dx, dx), dot(dy, dy));\n"
            // A wider filtered highlight must get dimmer as it spreads. The
            // previous filter retained peak brightness while broadening, which
            // made small black fairings and metal barrels look uniformly grey.
            "    float filtered = power / (1.0 + power * variance * 0.75);\n"
            "    return pow(max(dot(n, normalize(v + l)), 0.0), filtered) * filtered / power;\n"
            "}\n"
            // A hard inlay has two edges. Integrate their overlap with
            // the pixel so even a subpixel strip retains its share of light.
            "float inlayCoverage(float coordinate, float halfWidth, float pixel) {\n"
            "    float inv = 1.0 / max(pixel, 0.00001);\n"
            "    return clamp((halfWidth - abs(coordinate)) * inv + 0.5, 0.0, min(1.0, 2.0 * halfWidth * inv));\n"
            "}\n"
            "float lightStrip(float coordinate, float width) {\n"
            "    float footprint = fwidth(coordinate) * 0.65;\n"
            "    float inverseWidth = inversesqrt(width * width + footprint * footprint);\n"
            "    float offset = coordinate * inverseWidth;\n"
            // Compact approximation to exp(-offset^2) for the filtered strips.
            "    float stripWeight = max(0.0, 1.0 - 0.125 * offset * offset);\n"
            "    stripWeight *= stripWeight;\n"
            "    stripWeight *= stripWeight;\n"
            "    return stripWeight * stripWeight * width * inverseWidth;\n"
            "}\n"
            "float fifthPower(float x) {\n"
            "    float x2 = x * x;\n"
            "    return x2 * x2 * x;\n"
            "}\n"
            "vec3 surfaceSpecular(vec3 n, vec3 v, vec3 l, float roughness, vec3 f0) {\n"
            "    vec3 h = normalize(v + l);\n"
            "    float nv = max(dot(n, v), 0.035), nl = max(dot(n, l), 0.0);\n"
            "    float nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);\n"
            "    vec3 dx = dFdx(n), dy = dFdy(n);\n"
            "    float variance = max(dot(dx, dx), dot(dy, dy));\n"
            "    float alpha = max(0.035, roughness * roughness + variance * 0.65);\n"
            "    float a2 = alpha * alpha;\n"
            "    float denominator = nh * nh * (a2 - 1.0) + 1.0;\n"
            "    float distribution = a2 / max(3.14159265 * denominator * denominator, 0.00001);\n"
            "    float k = (roughness + 1.0) * (roughness + 1.0) * 0.125;\n"
            "    float visibility = (nv * (1.0 - k) + k) * (nl * (1.0 - k) + k);\n"
            "    vec3 fresnel = f0 + (vec3(1.0) - f0) * fifthPower(1.0 - vh);\n"
            "    return fresnel * (0.25 * distribution * nl / visibility);\n"
            "}\n"
            "vec3 displayColour(vec3 linear) {\n"
            "    linear = max(linear, vec3(0.0));\n"
            "    vec3 low = linear * 12.92;\n"
            "    vec3 high = 1.055 * pow(linear, vec3(1.0 / 2.4)) - 0.055;\n"
            "    return mix(low, high, step(vec3(0.0031308), linear));\n"
            "}\n"
            // Evaluate the nearest emitting part of an annulus/strip, not a
            // point at the empty wheel hub. The light follows the real bike in
            // normal views and in the mirrored floor pass.
            "vec3 neonSample(vec3 source, vec3 n, vec3 v, float reach) {\n"
            "    vec3 delta = source - viewPosition;\n"
            "    float distance2 = dot(delta, delta);\n"
            "    float distance = sqrt(max(distance2, 0.000001));\n"
            "    vec3 l = delta / distance;\n"
            "    float attenuation = 1.0 / (1.0 + distance2 / (reach * reach));\n"
            "    attenuation *= 1.0 - smoothstep(reach * 1.5, reach * 3.0, distance);\n"
            "    float diffuse = max(dot(n, l), 0.0);\n"
            "    float shine = highlight(n, v, l, max(12.0, gl_FrontMaterial.shininess * 1.25));\n"
            "    vec3 response = gl_FrontMaterial.diffuse.rgb * (1.35 * diffuse);\n"
            "    response += gl_FrontMaterial.specular.rgb * (0.29 * shine * diffuse);\n"
            "    return neonColour * response * attenuation;\n"
            "}\n"
            "vec3 ringLight(vec3 center, vec3 n, vec3 v) {\n"
            "    vec3 delta = viewPosition - center;\n"
            "    float axial = dot(delta, cycleAxis);\n"
            "    vec3 radial = delta - cycleAxis * axial;\n"
            "    radial /= max(length(radial), 0.0001);\n"
            "    float side = step(0.0, axial) * 2.0 - 1.0;\n"
            "    vec3 source = center + radial * ringShape.x + cycleAxis * side * ringShape.y;\n"
            "    return neonSample(source, n, v, ringShape.z);\n"
            "}\n"
            "vec3 reactorLight(vec3 n, vec3 v) {\n"
            "    vec3 axis = reactorB - reactorA;\n"
            "    float t = clamp(dot(viewPosition - reactorA, axis) / max(dot(axis, axis), 0.000001), 0.0, 1.0);\n"
            "    vec3 center = reactorA + axis * t;\n"
            "    float side = step(0.0, dot(viewPosition - center, cycleAxis)) * 2.0 - 1.0;\n"
            "    return neonSample(center + cycleAxis * side * ringShape.y * 0.96, n, v, ringShape.z * 0.8);\n"
            "}\n"
            "vec3 surfaceColour(float wheel, float radial) {\n"
            "    vec3 n = normalize(viewNormal);\n"
            "    vec3 v = normalize(-viewPosition);\n"
            "    float facing = dot(n, v);\n"
            "    if (facing < 0.0) n = -n;\n"
            "    vec3 key = normalize(gl_LightSource[0].position.xyz);\n"
            "    vec3 fill = normalize(gl_LightSource[1].position.xyz);\n"
            // The mesh identifies each finish explicitly. Ordinary GL materials
            // still supply colour and remain usable by compatibility lighting.
            "    vec3 albedo = surfaceBase;\n"
            "    vec3 specularColour = gl_FrontMaterial.specular.rgb;\n"
            "    float metal = surfaceFinish.y;\n"
            "    float coated = surfaceFinish.z;\n"
            "    float cloth = surfaceFinish.w;\n"
            "    float grazing = 1.0 - min(abs(facing), 1.0);\n"
            "    float rim = grazing * grazing;\n"
            "    float finish = 1.0;\n"
            "    if (authoredMode < 0.5) {\n"
            "        float brushed = grain(localPosition.y * 930.0 + localPosition.z * 41.0);\n"
            "        float weave = grain(localPosition.x * 330.0) * grain(localPosition.z * 310.0);\n"
            "        float fineGrain = grain(dot(localPosition, vec3(680.0, 430.0, 750.0)));\n"
            "        finish += metal * brushed * 0.065 + cloth * weave * 0.055;\n"
            "        finish += (1.0 - metal) * (1.0 - cloth) * fineGrain * 0.012;\n"
            "    }\n"
            // The recessed barrel sees mostly the opposite side of the
            // wheel. A broad, occluded sky reflection keeps the satin bore
            // distinct from the polished lip, even when viewed end-on.
            // A constant material ID can arrive just above or below the integer
            // after perspective interpolation. Keep a single finish per face.
            "    float wheelFinish = floor(opticalData.z + 0.5);\n"
            "    if (authoredRing.y > 0.0 && (wheelFinish == 1.0 || wheelFinish == 5.0)) {\n"
            "        float depth = smoothstep(0.02, 0.45, abs(localPosition.y));\n"
            "        float sky = max(0.0, dot(n, worldZ));\n"
            "        float brushed = 0.15 + 1.68 * sky * sky + 0.49 * rim;\n"
            "        return albedo * brushed * (0.27 + depth) + neonColour * depth * depth * 0.006;\n"
            "    }\n"
            "    vec3 keyColour = vec3(0.77, 0.91, 1.0);\n"
            "    vec3 fillColour = vec3(0.17, 0.38, 0.61);\n"
            "    vec3 illumination = vec3(0.033, 0.049, 0.078);\n"
            "    illumination += keyColour * max(dot(n, key), 0.0) * 0.46;\n"
            "    illumination += fillColour * max(dot(n, fill), 0.0) * 0.34;\n"
            "    vec3 body = albedo * illumination * finish * mix(1.0, 0.08, metal);\n"
            "    body += gl_FrontMaterial.ambient.rgb * (0.12 - 0.088 * metal);\n"
            // Muted textile and brushed armour frame the lacquer and glass.
            "    float skylight = 0.24 + 0.76 * max(0.0, dot(n, worldZ));\n"
            "    vec2 normalXY = vec2(dot(n, worldX), dot(n, worldY));\n"
            "    vec3 spill = clamp(bounce * vec3(0.35, normalXY), 0.0, 1.0);\n"
            "    body += spill * (0.012 + rim * 0.15) * (1.0 - 0.50 * cloth);\n"
            "    if (authoredMode > 0.5 && cloth > 0.5) {\n"
            "        float weave = grain(dot(localPosition, vec3(217.0, 193.0, 157.0))) *\n"
            "                      grain(dot(localPosition, vec3(170.0, -201.0, -219.0)));\n"
            "        body += vec3(0.006, 0.009, 0.015) * skylight;\n"
            "        body += vec3(0.033, 0.055, 0.082) * rim * (0.46 + skylight);\n"
            "        return body * (1.0 + 0.075 * weave) + neonColour * (0.007 + 0.05 * rim) * (1.0 - skylight);\n"
            "    }\n"
            "    bool helmet = riderPart > 1.5 && abs(opticalData.x) > 0.5;\n"
            "    float visor = helmet && opticalData.x < 0.0 ? 1.0 : 0.0;\n"
            "    float roughness = mix(surfaceFinish.x, 0.11, visor);\n"
            "    vec3 f0 = mix(vec3(mix(0.035, 0.022, cloth)), specularColour * 0.92, metal);\n"
            "    if (authoredMode > 0.5) f0 = mix(vec3(0.040), albedo, metal);\n"
            "    f0 = mix(f0, vec3(0.065, 0.12, 0.18), visor);\n"
            "    body *= 1.0 - 0.90 * visor;\n"
            "    body += keyColour * surfaceSpecular(n, v, key, roughness, f0) * 0.62;\n"
            "    if (authoredMode < 0.5) body += fillColour * surfaceSpecular(n, v, fill, roughness, f0) * 0.28;\n"
            "    vec3 reflected = reflect(-v, n);\n"
            "    vec3 ray = vec3(dot(reflected, worldX), dot(reflected, worldY), dot(reflected, worldZ));\n"
            "    float sky = smoothstep(-0.10, 0.80, ray.z);\n"
            "    vec3 environment = mix(vec3(0.002, 0.006, 0.018), vec3(0.012, 0.031, 0.083), sky);\n"
            // Project the reflected ray onto a fixed canopy. Filter the lamp
            // spacing before wrapping so a distant reflection fades smoothly.
            "    vec3 delta = viewPosition - cycleOrigin;\n"
            "    vec2 xy = arenaPosition + vec2(dot(delta, worldX), dot(delta, worldY));\n"
            "    vec2 ceiling = xy + ray.xy * ((12.0 - dot(delta, worldZ)) / max(0.20, ray.z));\n"
            "    vec2 panel = ceiling / 18.0;\n"
            "    vec2 footprint = fwidth(panel);\n"
            "    vec2 band = abs(fract(panel + 0.5) - 0.5);\n"
            "    vec2 width = vec2(0.032 + 0.082 * roughness) + 0.50 * footprint;\n"
            "    vec2 bars = (1.0 - smoothstep(vec2(0.0), width, band)) * min(vec2(1.0), 0.048 / width);\n"
            "    vec2 ends = smoothstep(vec2(0.075), vec2(0.23), band.yx);\n"
            "    float lamps = dot(bars * ends, vec2(1.0, 0.48)) * smoothstep(0.22, 0.62, ray.z);\n"
            "    float fascia = lightStrip(ray.z - 0.085, 0.012 + roughness * 0.022);\n"
            "    float overhead = lightStrip(ray.z - 0.62, 0.072 + roughness * 0.09);\n"
            "    float softbox = fifthPower(max(dot(ray, normalize(vec3(-0.35, 0.55, 0.76))), 0.0));\n"
            "    environment += vec3(0.07, 0.26, 0.49) * softbox;\n"
            "    environment += vec3(4.4, 5.7, 6.8) * lamps;\n"
            "    environment += vec3(0.68, 1.15, 1.52) * fascia + vec3(0.10, 0.27, 0.48) * overhead;\n"
            "    if (authoredMode > 0.5) {\n"
            "        float polish = max(metal, coated);\n"
            "        float track = max(0.0, 1.0 - abs(ray.z + 0.36) * 3.0);\n"
            "        float edge = lightStrip(ray.z - 0.59, 0.014 + roughness * 0.026);\n"
            "        float bank = smoothstep(0.15, 0.85, abs(ray.x - 0.4 * ray.y));\n"
            "        environment += vec3(3.9, 4.8, 5.3) * edge * bank * polish;\n"
            // Broad reflections from the four corners give the curved black
            // shell a shoulder between the narrow lamps. Let the existing
            // grazing reflection take over at the silhouette.
            "        if (authoredMode > 2.5 && riderPart < 0.5) {\n"
            "            float corner = lightStrip(abs(ray.x) - abs(ray.y), 0.18 + 0.26 * roughness);\n"
            "            float span = smoothstep(-0.14, 0.32, ray.z) * (1.0 - smoothstep(0.76, 1.0, ray.z));\n"
            "            environment += vec3(0.75, 1.22, 1.68) * corner * span * (1.0 - rim);\n"
            "            body += vec3(0.025, 0.047, 0.065) * coated * skylight * rim;\n"
            "        }\n"
            "        environment += neonColour * (0.39 * track * track);\n"
            "        vec3 passing = clamp(bounce * vec3(0.20, ray.xy), 0.0, 1.0);\n"
            "        environment += passing * polish * (1.1 + 4.8 * lightStrip(ray.z + 0.12, 0.19));\n"
            "        if (visor > 0.5) {\n"
            "            float horizon = lightStrip(ray.z - 0.21, 0.024);\n"
            "            float rail = lightStrip(ray.z + 0.43, 0.043) * smoothstep(0.0, 0.7, abs(ray.y + ray.x));\n"
            "            environment += vec3(0.43, 1.32, 1.87) * rail;\n"
            "            environment += vec3(0.06, 0.22, 0.45) * lightStrip(ray.z + 0.32, 0.146);\n"
            "            environment += vec3(2.2, 3.3, 4.0) * horizon;\n"
            "            environment += vec3(0.16, 0.54, 0.95) * lightStrip(ray.z - 0.29, 0.13);\n"
            "        }\n"
            "        environment += vec3(0.55, 0.77, 0.97) * overhead * (0.24 + bank);\n"
            "        body += vec3(0.002, 0.006, 0.013) * skylight;\n"
            "        body += vec3(0.025, 0.048, 0.080) * rim * (0.46 + skylight) * (0.42 + 0.78 * polish);\n"
            "        body += neonColour * (0.008 + 0.055 * rim) * (1.0 - skylight);\n"
            "    }\n"
            "    if (authoredMode > 0.5) environment *= 1.0 - 0.61 * metal;\n"
            // Two long overhead sources model the bright shoulder and its
            // narrow silver edge. Filter their width and energy as a bike
            // recedes. The coat has its own dielectric reflection above the
            // dark metal and does not tint these lights with the player hue.
            "    if (authoredMode > 0.5 && coated > 0.0 && (riderPart < 0.5 || visor > 0.5)) {\n"
            "        float shoulder = ray.z - 0.74 + 0.105 * ray.y;\n"
            "        float spread = lightStrip(shoulder, 0.116 + 0.18 * roughness);\n"
            "        float line = lightStrip(shoulder - 0.095, 0.009 + 0.059 * roughness);\n"
            "        float flank = lightStrip(ray.z + 0.065 + 0.12 * ray.x, 0.014 + 0.081 * roughness);\n"
            "        float coat = coated * (0.04 + 0.52 * fifthPower(grazing));\n"
            "        vec3 source = vec3(0.76, 0.88, 1.0) * (0.38 * spread + 8.5 * line + 3.4 * flank);\n"
            "        environment += source;\n"
            "        body += source * coat;\n"
            "    }\n"
            // Rough surfaces lose the sharp grazing mirror, while coated panels
            // retain it. Cloth has a diffuse edge below, not a chrome silhouette.
            "    vec3 reflectance = f0 + (vec3(max(1.0 - roughness, 0.04)) - f0) * (rim * rim * grazing);\n"
            "    body += environment * reflectance * finish * mix(0.30, 1.0, max(coated, metal)) * (1.0 - cloth * 0.80);\n"
            // A softer cloth edge helps the rider read as fabric next to the
            // glass-coated armour without making the whole suit metallic.
            "    body += albedo * cloth * (rim * grazing) * 0.38;\n"
            "    if (authoredMode < 0.5) body += ringLight(rearLight, n, v) + ringLight(frontLight, n, v) + reactorLight(n, v);\n"
            // Let the crown pick up the canopy as it banks. The wider,
            // blue-grey reflection sits behind the sharp edge of the glass.
            "    if (helmet) {\n"
            "        float crown = lightStrip(ray.z - 0.74 + 0.08 * ray.y, 0.132);\n"
            "        float trim = lightStrip(ray.z - 0.70 + 0.08 * ray.y, 0.026);\n"
            "        float rimLight = lightStrip(ray.z + 0.07, 0.055);\n"
            "        float bank = smoothstep(0.06, 0.65, abs(ray.x + 0.44 * ray.y));\n"
            "        body += vec3(0.16, 0.25, 0.33) * (bank * (crown + 1.3 * trim) + 0.64 * rimLight);\n"
            "        body += vec3(0.04, 0.12, 0.16) * (rim + visor * (0.26 + 0.48 * sky));\n"
            "    }\n"
            "    float cavity = wheel * (1.0 - smoothstep(0.47, 0.53, radial)) * (1.0 - smoothstep(0.06, 0.43, abs(localPosition.y)));\n"
            "    body *= 1.0 - cavity * metal * 0.80;\n"
            "    return min(body, vec3(0.94));\n"
            "}\n"
            "void main() {\n"
            "    float modelHeight = dot(viewPosition - cycleOrigin, cycleUp);\n"
            "    float modelX = dot(viewPosition - cycleOrigin, cycleForward);\n"
            "    float axle = modelX < 0.2 ? -1.45 : 1.55;\n"
            "    float axleZ = modelX < 0.2 ? axleHeight.x : axleHeight.y;\n"
            "    float radial = length(vec2(modelX - axle, modelHeight - axleZ));\n"
            "    float wheel = (1.0 - smoothstep(0.74, 0.82, radial)) * step(0.62, abs(modelX - 0.2));\n"
            "    float buildAt = 0.0, scan = 0.0;\n"
            "    if (assembly < 0.999 && riderPart < 0.5) {\n"
            "        float sweep = (atan(modelHeight - axleZ, modelX - axle) + 3.14159265) / 6.2831853;\n"
            "        float wheelBuild = 0.15 + sweep * 0.32;\n"
            "        float bodyBuild = 0.34 + 0.30 * (1.0 - smoothstep(-1.8, 2.2, modelX));\n"
            "        bodyBuild += 0.12 * smoothstep(0.5, 1.6, modelHeight);\n"
            "        buildAt = mix(bodyBuild, wheelBuild, wheel);\n"
            "        float scanOffset = (assembly - buildAt) / 0.035;\n"
            "        scan = exp(-scanOffset * scanOffset);\n"
            "    }\n"
            // Fully emissive parts replace the surface in the compositing step.
            "    vec3 emission = gl_FrontMaterial.emission.rgb;\n"
            "    float coverage = step(0.0001, max(emission.r, max(emission.g, emission.b)));\n"
            "    vec3 body = vec3(0.0);\n"
            "    if (coverage < 0.5) {\n"
            // Lighting is evaluated in linear intensity; the compatibility
            // framebuffer expects display RGB. Encode the opaque material once
            // so dark paint retains its shape. Inlay colours are already display RGB.
            // At racing resolution, fold the stadium lights into one broad
            // reflection. Retain the same trim, brake, assembly and mask code.
            "#ifdef RACE_VIEW\n"
            "        vec3 n = normalize(viewNormal);\n"
            "        vec3 v = normalize(-viewPosition);\n"
            "        float rim = 1.0 - abs(dot(n, v));\n"
            "        float z = dot(reflect(-v, n), worldZ);\n"
            "        float strip = 1.0 - smoothstep(0.0, 0.20, abs(z - 0.22));\n"
            "        float sky = 0.15 + 0.30 * max(z, 0.0);\n"
            "        float stripEdge = lightStrip(z - 0.69, 0.028 + 0.08 * surfaceFinish.x);\n"
            "        body = surfaceBase * 1.45 + vec3(0.21, 0.35, 0.46) *\n"
            "               (sky + 0.52 * strip + rim * rim) * (1.0 - 0.47 * surfaceFinish.w);\n"
            "        body += vec3(0.66, 0.76, 0.84) * stripEdge * max(surfaceFinish.y, surfaceFinish.z);\n"
            "#else\n"
            "        body = displayColour(surfaceColour(wheel, radial));\n"
            "#endif\n"
            // Black paint may reflect the arena, but its highlights must not
            // become a second luminous skin in the scene's bloom extraction.
            "        if (authoredMode > 0.5) {\n"
            "            float peak = max(max(body.r, body.g), max(body.b, 0.00001));\n"
            "            body *= min(0.54 + 0.46 * smoothstep(0.25, 0.65, peak), 0.91 / peak);\n"
            "        }\n"
            "    }\n"
            // An emitter is not also a reflective black surface. Keep a small
            // optical core, then bound the complete light before the RGB8 target
            // clips channels; otherwise cyan wheels turn almost solid white.
            "    if (authoredMode > 0.5) {\n"
            "        float heat = 0.0;\n"
            "        float halo = 0.0;\n"
            "        if (authoredMode > 1.5 && authoredMode < 2.5 && riderPart < 1.5) {\n"
            "            coverage = texture2D(opticalMask, opticalData.xy).r;\n"
            "            coverage = smoothstep(0.015, 0.74, coverage);\n"
            "        }\n"
            "        if (authoredMode > 2.5 && riderPart < 0.5) {\n"
            "            float seam = inlayCoverage(opticalData.w, 0.012, fwidth(opticalData.w));\n"
            "            coverage = clamp(opticalData.z, 0.0, 1.0) * seam;\n"
            "        }\n"
            // The shell wraps over the tyre. Carry the same two light channels
            // across both surfaces using the lateral coordinate, which stays
            // fixed as the wheel turns. The paired channels narrow at the seat.
            // The light channels follow the exterior only. Projecting them
            // through the wheel also painted a false ring inside the bore.
            "        if (riderPart < 0.5 && (authoredRing.y <= 0.0 || opticalData.z > 2.5 && opticalData.z < 4.5)) {\n"
            "            float side = abs(localPosition.y);\n"
            "            float taper = smoothstep(0.76, 1.37, modelHeight);\n"
            "            float channel = side - mix(0.314, 0.164, taper);\n"
            "            float extent = smoothstep(0.64, 1.06, abs(modelX - 0.05));\n"
            "            float pixel = fwidth(channel);\n"
            "            float strip = inlayCoverage(channel, 0.015, pixel);\n"
            "            coverage = max(coverage, strip * extent);\n"
            "            heat = inlayCoverage(channel, 0.007, pixel) * extent;\n"
            "            halo = lightStrip(channel, 0.046) * extent;\n"
            "        }\n"
            "        if (authoredRing.y > 0.0) {\n"
            "            float offset = length(localPosition.xz) - authoredRing.x;\n"
            "            float outside = smoothstep(0.30, 0.40, abs(localPosition.y));\n"
            // Blend the geometric light boundary over its pixel footprint.
            // Retain the original inlays on the tread and distant wheels.
            "            float width = max(fwidth(offset), 0.00001);\n"
            "            float band = authoredRing.y;\n"
            "            float lens = inlayCoverage(offset, band, width);\n"
            "            float core = inlayCoverage(offset, min(0.029, band * 0.64), width);\n"
            "            float rim = 1.0 - smoothstep(band, 1.7 * band, abs(offset));\n"
            "            coverage = mix(coverage, lens, outside * rim * min(1.0, band / width));\n"
            "            heat = max(heat, core * outside);\n"
            "            halo = max(halo, lightStrip(offset, 0.089) * outside);\n"
            "        }\n"
            // At oblique angles the housing hides the recessed light faces.
            // Carry the three apertures onto the cover, following its slope.
            "        if (riderPart < 0.5 && authoredRing.y <= 0.0) {\n"
            "            vec2 slot = localPosition.xz - vec2(0.26, 0.72);\n"
            "            slot.y += 0.13 * slot.x;\n"
            "            float row = min(abs(slot.y), abs(abs(slot.y) - 0.082));\n"
            "            float aperture = inlayCoverage(row, 0.025, fwidth(slot.y));\n"
            "            vec2 d = slot / vec2(0.316, 0.147);\n"
            "            float recess = 1.0 - smoothstep(0.29, 0.34, abs(localPosition.y));\n"
            "            float lamp = recess * (1.0 - smoothstep(0.56, 1.05, length(d * d)));\n"
            "            coverage = max(coverage, lamp * aperture);\n"
            "            heat = max(heat, lamp * coverage);\n"
            "            halo = max(halo, 0.72 * lamp);\n"
            "        }\n"
            // The baked distance follows the mesh through the shoulder roll.
            // It lights the fabric beside the piping, including in the glass.
            "        if (riderPart > 1.5) {\n"
            "            float edge = opticalData.y / clamp(fwidth(opticalData.y), 0.00001, 0.05);\n"
            "            coverage = max(coverage, 0.66 * max(0.0, 1.0 - 1.58 * edge));\n"
            "            halo = lightStrip(opticalData.y, 0.038);\n"
            "            heat = 0.79 + 0.16 * max(0.0, dot(normalize(viewNormal), worldZ));\n"
            "        }\n"
            "        body += neonColour * (0.23 + 0.07 * driveEnergy) * halo;\n"
            "        float cool = smoothstep(0.12, 0.80, neonColour.b - neonColour.r);\n"
            "        vec3 hot = lightCore(neonColour, heat);\n"
            "        float glint = smoothstep(0.32, 0.92, heat);\n"
            // Let the centre of a resolved lens approach white. The outer
            // strip and the light scattered on the paint retain team hue.
            "        emission = mix(hot, vec3(1.0), (0.76 + 0.13 * cool) * glint) * coverage;\n"
            // Two fixed lenses on the nose. Rotating tyre inlays always
            // retain their team colour, even when passing behind a lens.
            "        if (riderPart < 0.5 && authoredRing.y <= 0.0 && modelX > 1.91) {\n"
            "            float lens = smoothstep(1.91, 2.04, modelX) * (1.0 - smoothstep(0.03, 0.065, abs(abs(localPosition.y) - 0.28)));\n"
            "            lens *= smoothstep(0.24, 0.42, modelHeight) * (1.0 - smoothstep(0.86, 1.04, modelHeight));\n"
            "            coverage = max(coverage, lens);\n"
            "            emission = mix(emission, vec3(0.78, 0.94, 1.0), lens);\n"
            "            body += vec3(0.21, 0.44, 0.70) * lightStrip(abs(localPosition.y) - 0.28, 0.110) *\n"
            "                    smoothstep(1.91, 2.14, modelX) * lightStrip(modelHeight - 0.62, 0.42);\n"
            "        }\n"
            "    } else {\n"
            "        float pulse = pow(0.5 + 0.5 * grain(localPosition.x * 19.0 - cycleClock * 9.0), 6.0);\n"
            "        float opticalCore = lightStrip(radial - 0.608, 0.012);\n"
            "        float opticalRing = wheel * smoothstep(0.550, 0.558, radial) * (1.0 - smoothstep(0.645, 0.652, radial));\n"
            "        float lightProfile = mix(1.0, 0.62 + opticalCore * 0.56, opticalRing);\n"
            "        emission *= lightProfile;\n"
            "        emission *= 1.08 + 0.025 * pulse + 0.04 * driveEnergy;\n"
            "    }\n"
            "    body *= 1.0 - coverage;\n"
            "    if (braking > 0.5) {\n"
            "        float rear = wheel * (1.0 - smoothstep(-2.05, -1.75, modelX));\n"
            "        float bands = lightStrip(abs(modelHeight - 0.82) - 0.12, 0.034);\n"
            "        emission += rear * bands * lightCore(neonColour, bands);\n"
            "    }\n"
            "    if (assembly < buildAt && riderPart < 0.5) {\n"
            "        if (assembly + 0.22 < buildAt || assembly < 0.08) discard;\n"
            "        float gx = abs(sin(modelX * 20.0)), gz = abs(sin(modelHeight * 24.0));\n"
            "        float grid = min(gx / max(fwidth(gx), 0.06), gz / max(fwidth(gz), 0.06));\n"
            "        if (grid > 0.65) discard;\n"
            "        float build = 1.0 - smoothstep(0.02, 0.22, buildAt - assembly);\n"
            "        gl_FragColor = vec4(lightCore(neonColour, build) * (0.30 + 0.55 * build), 1.0);\n"
            "        return;\n"
            "    }\n"
            "    gl_FragColor = vec4(boundedLight(body + emission + neonColour * scan), gl_FrontMaterial.diffuse.a);\n"
            "}\n";
        GLuint vs = Compile(GL_VERTEX_SHADER, vertex);
        GLuint fs = Compile(GL_FRAGMENT_SHADER, fragment);
        if (vs && fs)
        {
            Program() = glCreateProgram();
            glAttachShader(Program(), vs);
            glAttachShader(Program(), fs);
            glLinkProgram(Program());
            GLint success = GL_FALSE;
            glGetProgramiv(Program(), GL_LINK_STATUS, &success);
            if (!success)
            {
                glDeleteProgram(Program());
                Program() = 0;
            }
            else
            {
                Lights().colour = glGetUniformLocation(Program(), "neonColour");
                Lights().axis = glGetUniformLocation(Program(), "cycleAxis");
                Lights().shape = glGetUniformLocation(Program(), "ringShape");
                Lights().axleHeight = glGetUniformLocation(Program(), "axleHeight");
                Lights().riderLean = glGetUniformLocation(Program(), "riderLean");
                Lights().rear = glGetUniformLocation(Program(), "rearLight");
                Lights().front = glGetUniformLocation(Program(), "frontLight");
                Lights().reactorA = glGetUniformLocation(Program(), "reactorA");
                Lights().reactorB = glGetUniformLocation(Program(), "reactorB");
                Lights().clock = glGetUniformLocation(Program(), "cycleClock");
                Lights().drive = glGetUniformLocation(Program(), "driveEnergy");
                Lights().brake = glGetUniformLocation(Program(), "braking");
                Lights().assembly = glGetUniformLocation(Program(), "assembly");
                Lights().origin = glGetUniformLocation(Program(), "cycleOrigin");
                Lights().up = glGetUniformLocation(Program(), "cycleUp");
                Lights().forward = glGetUniformLocation(Program(), "cycleForward");
                Lights().worldX = glGetUniformLocation(Program(), "worldX");
                Lights().worldY = glGetUniformLocation(Program(), "worldY");
                Lights().position = glGetUniformLocation(Program(), "arenaPosition");
                Lights().bounce = glGetUniformLocation(Program(), "bounce");
                Lights().worldZ = glGetUniformLocation(Program(), "worldZ");
                Lights().opticalMask = glGetUniformLocation(Program(), "opticalMask");
            }
        }
        if (vs)
            glDeleteShader(vs);
        if (fs)
            glDeleteShader(fs);
        if (!Program())
        {
            Failed() = true;
            con << "Lightcycle material: using compatibility lighting.\n";
        }
        if (Program() && sr_hiddenWindow)
            std::cerr << "Legacy cycle material: staged construction shader linked.\n";
        return Program() != 0;
    }
#endif

public:
    // Constant and directional terms for each colour channel, in arena
    // space. A pair of passing riders contributes smoothly on both sides.
    struct Bounce
    {
        float coefficients[9];
        Bounce() : coefficients{} {}
        void Add(float x, float y, float r, float g, float b)
        {
            float const distance2 = x*x + y*y;
            if (!(distance2 < 144.f))
                return;
            float const fade = 1.f - distance2 / 144.f;
            float const power = fade * fade / (1.f + .10f * distance2);
            float const invLength = 1.f / std::sqrt(distance2 + .16f);
            float const colour[] = {r, g, b};
            for (int i = 0; i < 3; ++i)
            {
                float const flux = power * colour[i] * colour[i];
                coefficients[i] += flux;
                coefficients[i + 3] += flux * x * invLength;
                coefficients[i + 6] += flux * y * invLength;
            }
        }
    };

    class Scope
    {
    public:
        Scope(float r, float g, float b, float rearAxle, float frontAxle, float rearRadius, float frontRadius,
              float seconds = 0, float drive = 0, float assembly = 1, float const* worldToView = nullptr,
              bool braking = false, float worldX = 0, float worldY = 0, Bounce const& bounce = {})
        {
#ifdef HAVE_GLEW
            if (Prepare())
            {
                glGetIntegerv(GL_CURRENT_PROGRAM, &previous_);
                glUseProgram(Program());
                glUniform1i(Lights().opticalMask, 0);
                active_ = true;
                GLfloat matrix[16];
                glGetFloatv(GL_MODELVIEW_MATRIX, matrix);
                // Capture the arena transform before per-bike yaw/bank/scale.
                // Its reflected Z basis also handles the floor reflection pass.
                float const* environmentMatrix = worldToView ? worldToView : matrix;
                auto direction = [&](GLint uniform, int column)
                {
                    float x = environmentMatrix[column], y = environmentMatrix[column + 1], z = environmentMatrix[column + 2];
                    float length = std::max(std::sqrt(x * x + y * y + z * z), .0001f);
                    glUniform3f(uniform, x / length, y / length, z / length);
                };
                direction(Lights().worldX, 0);
                direction(Lights().worldY, 4);
                direction(Lights().worldZ, 8);
                auto point = [&](GLint uniform, float x, float y, float z)
                {
                    glUniform3f(uniform,
                                matrix[0] * x + matrix[4] * y + matrix[8] * z + matrix[12],
                                matrix[1] * x + matrix[5] * y + matrix[9] * z + matrix[13],
                                matrix[2] * x + matrix[6] * y + matrix[10] * z + matrix[14]);
                };
                float scale = std::sqrt(matrix[4] * matrix[4] + matrix[5] * matrix[5] + matrix[6] * matrix[6]);
                scale = std::max(scale, .0001f);
                glUniform3f(Lights().colour, r, g, b);
                glUniform1f(Lights().clock, std::isfinite(seconds) ? std::fmod(seconds, 2048.f) : 0.f);
                glUniform1f(Lights().drive, std::max(0.f, std::min(1.f, drive)));
                glUniform2f(Lights().position, worldX, worldY);
                glUniformMatrix3fv(Lights().bounce, 1, GL_FALSE, bounce.coefficients);
                glUniform1f(Lights().brake, braking ? 1.f : 0.f);
                glUniform1f(Lights().assembly, std::max(0.f, std::min(1.f, assembly)));
                point(Lights().origin, 0, 0, 0);
                glUniform3f(Lights().up, matrix[8] / (scale * scale), matrix[9] / (scale * scale), matrix[10] / (scale * scale));
                glUniform3f(Lights().forward, matrix[0] / (scale * scale), matrix[1] / (scale * scale), matrix[2] / (scale * scale));
                glUniform3f(Lights().axis, matrix[4] / scale, matrix[5] / scale, matrix[6] / scale);
                // Use exactly the same lean for projection and shading. The
                // side axis has vertical component sin(bank), up to sin(.42).
                float const* up = environmentMatrix + 8;
                float const length = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
                float const vertical = (matrix[4] * up[0] + matrix[5] * up[1] + matrix[6] * up[2]) /
                                       (scale * std::max(length, .0001f));
                riderLean_ = std::max(-1.f, std::min(1.f, -vertical / .40776f));
                glUniform1f(Lights().riderLean, riderLean_);
                glUniform2f(Lights().axleHeight, rearRadius, frontRadius);
                float const wheelRadius = .5f * (rearRadius + frontRadius);
                glUniform3f(Lights().shape, wheelRadius * .84306f * scale, wheelRadius * .61944f * scale, wheelRadius * .50f * scale);
                point(Lights().rear, rearAxle, 0, rearRadius);
                point(Lights().front, frontAxle, 0, frontRadius);
                point(Lights().reactorA, -.32f, 0, .73f);
                point(Lights().reactorB, .22f, 0, .73f);
            }
#endif
        }
        ~Scope()
        {
#ifdef HAVE_GLEW
            if (active_)
                glUseProgram(previous_);
#endif
        }
        Scope(Scope const&) = delete;
        Scope& operator=(Scope const&) = delete;

        bool IsActive() const { return active_; }
        float RiderLean() const { return riderLean_; }

    private:
        bool active_ = false;
        float riderLean_ = 0;
#ifdef HAVE_GLEW
        GLint previous_ = 0;
#endif
    };
};
#endif
#endif
