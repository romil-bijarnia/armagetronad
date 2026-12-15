#ifndef ARMAGETRON_LIGHTWALL_MATERIAL_H
#define ARMAGETRON_LIGHTWALL_MATERIAL_H

#include "aa_config.h"

#ifndef DEDICATED
#include "rGL.h"
#include "rRender.h"
#include "rScreen.h"
#include "rDisplayList.h"
#include "tConsole.h"
#include "gLightColour.h"
#include <algorithm>
#include <cmath>

// A continuous coloured sheet over the physical wall. Restrained flowing light
// supplies the liquid appearance while the geometry stays upright. The same
// material and derivative-filtered borders are used at every viewing distance.
class gLightwallMaterial
{
    static bool& ActiveState()
    {
        static bool value = false;
        return value;
    }
#ifdef HAVE_GLEW
    struct Bindings
    {
        GLint sheen = -1, time = -1, head = -1, viewport = -1;
        GLint pixelScale = -1, bank = -1;
        GLint emitter = -1, forward = -1, bikeScale = -1, tyreShape = -1;
        GLint scene = -1, sceneView = -1;
    };
    // The early pass writes every rail, then the opaque bikes are drawn.
    // The first sheet takes one reduced copy of this view for all its walls.
    // It cannot include another player's viewport or a previously drawn sheet.
    struct Background
    {
        GLuint texture = 0, framebuffer = 0;
        int width = 0, height = 0;
        bool pending = false, valid = false, failed = false;

        void Capture(GLint const* view)
        {
            pending = valid = false;
            if (failed || !GLEW_VERSION_3_0 || sr_fastRender || view[2] <= 0 || view[3] <= 0)
                return;
            GLint draw = 0, read = 0, samples = 0;
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
            glGetIntegerv(GL_SAMPLES, &samples);
            if (samples || draw != read)
                return;

            // The distortion is soft. Bound its texture to 1280x720 at 4K,
            // leaving the actual sheet and both filaments at native resolution.
            int const divisor = std::max(2, std::max((view[2] + 1279) / 1280, (view[3] + 719) / 720));
            int const w = std::max(1, view[2] / divisor), h = std::max(1, view[3] / divisor);
            if (!texture)
            {
                glGenTextures(1, &texture);
                glGenFramebuffers(1, &framebuffer);
                if (!framebuffer || !texture)
                {
                    failed = true;
                    return;
                }
                glBindTexture(GL_TEXTURE_2D, texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            }
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
            if (width != w || height != h)
            {
                glBindTexture(GL_TEXTURE_2D, texture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
                if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                {
                    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
                    failed = true;
                    return;
                }
                width = w;
                height = h;
            }
            bool const scissor = glIsEnabled(GL_SCISSOR_TEST);
            if (scissor)
                glDisable(GL_SCISSOR_TEST);
            glBlitFramebuffer(view[0], view[1], view[0] + view[2], view[1] + view[3],
                              0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            if (scissor)
                glEnable(GL_SCISSOR_TEST);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
            valid = true;
        }
    };
    static Background& Scene()
    {
        static Background background;
        return background;
    }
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
    static Bindings& Uniforms()
    {
        static Bindings value;
        return value;
    }
    static void Unload()
    {
        if (Scene().texture)
            glDeleteTextures(1, &Scene().texture);
        if (Scene().framebuffer)
            glDeleteFramebuffers(1, &Scene().framebuffer);
        Scene() = Background();
        if (Program())
            glDeleteProgram(Program());
        Program() = 0;
        Failed() = false;
        Uniforms() = Bindings();
        ActiveState() = false;
    }
    static GLuint Compile(GLenum kind, char const* source)
    {
        GLuint shader = glCreateShader(kind);
        char const* sources[] = {gLightColour::ShaderSource(), source};
        glShaderSource(shader, kind == GL_FRAGMENT_SHADER ? 2 : 1,
                       kind == GL_FRAGMENT_SHADER ? sources : &source, NULL);
        glCompileShader(shader);
        GLint success = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            char message[1024] = "";
            glGetShaderInfoLog(shader, sizeof(message) - 1, NULL, message);
            con << "Lightwall material: " << message << "\n";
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
        char const* vertex = R"GLSL(#version 120
varying vec3 wallCoord;
varying vec4 wallColour;
varying vec3 glassTint;
varying vec3 glowTint;
varying vec4 wallBottomClip;
varying vec4 wallTopClip;
varying float wallMirror;
varying vec2 wallWorld;
varying float wallHeight;
void main() {
    wallWorld=gl_Vertex.xy;
    // Floor footprints carry their half-length in units of the spill radius.
    wallHeight=gl_MultiTexCoord0.z < -4.5 ? gl_MultiTexCoord0.w : gl_Vertex.z;
    wallCoord=gl_MultiTexCoord0.xyz;
    wallColour=gl_Color;
    // Palette response is constant across a wall; evaluate it per vertex.
    vec3 tint=clamp(gl_Color.rgb,0.0,1.0);
    glassTint=pow(tint,vec3(1.20));
    glowTint=pow(tint,vec3(0.88));
    float height=max(gl_MultiTexCoord0.w,0.0001);
    // Mark the depth-writing line at the foot of the wall. It must
    // match the light of the sheet where it occludes the floor image.
    if (wallCoord.z == -1.0)
        wallCoord.y=1.0-step(0.5*height,gl_Vertex.z);
    wallBottomClip=gl_ModelViewProjectionMatrix*vec4(gl_Vertex.xy,0.0,1.0);
    wallTopClip=gl_ModelViewProjectionMatrix*vec4(gl_Vertex.xy,height,1.0);
    gl_ClipVertex=gl_ModelViewMatrix*gl_Vertex;
    wallMirror=1.0-step(0.0,dot(cross(gl_ModelViewMatrix[0].xyz,gl_ModelViewMatrix[1].xyz),gl_ModelViewMatrix[2].xyz));
    gl_Position=ftransform();
}
)GLSL";
        char const* fragment = R"GLSL(
uniform float floorSheen;
uniform float flowTime;
uniform float headCoord;
uniform float pixelScale;
uniform vec2 referenceViewport;
uniform vec2 rearEmitter;
uniform vec2 tyreShape;
uniform vec2 bikeForward;
uniform vec2 bankSinCos;
uniform float bikeScale;
uniform sampler2D scene;
uniform vec4 sceneView;
varying vec3 wallCoord;
varying vec4 wallColour;
varying vec3 glassTint;
varying vec3 glowTint;
varying vec4 wallBottomClip;
varying vec4 wallTopClip;
varying float wallMirror;
varying vec2 wallWorld;
varying float wallHeight;
vec3 railTint(float foot) {
    return min(vec3(1.0),glowTint*(1.0+0.115*foot));
}
float edgeCoverage(float v,float rate,float footprint) {
    float lo=max(0.0,v-footprint*0.5),hi=min(1.0,v+footprint*0.5);
    return (exp(-rate*lo)-exp(-rate*hi))/(rate*footprint);
}
// Measure along the fitted wall so a turn carries the flare with the tread.
// An old wall crossing the same point must stay cool.
float treadFlare(float v) {
    float reach=1.0-smoothstep(0.0,1.15,headCoord-wallCoord.x);
    return reach*smoothstep(0.93-0.28*reach,0.99-0.12*reach,v);
}
// Distance along the wall is continuous through a turn. Long folds carry
// the broad light, and their slope also bends the scene behind the glass.
// Filter before resolving the two narrow, stretched highlights: a distant
// wall must never acquire a second pair of sharp collision edges.
vec4 currents(float u, float v) {
    vec2 path = u + vec2(4.0, 1.0) + vec2(1.67, 2.13) * flowTime;
    vec2 surge = sin(path * vec2(0.71, 1.05) + vec2(0.0, 2.6));
    vec2 drift = sin(path * vec2(1.68, 1.34) + 1.14 * surge.yx + vec2(1.3, 0.54));
    vec2 fold = sin(path * vec2(3.16, 2.57) + 1.26 * drift + 0.59 * surge);
    vec2 centre = vec2(0.38, 0.58) + 0.155 * surge + 0.087 * drift + 0.032 * fold;
    // At close range the light folds back on itself like a ripple in
    // glass. Fade the extra curvature before subpixel ridges can flicker.
    float detail = 1.0 - smoothstep(0.012, 0.026, fwidth(v));
    vec2 ripple = sin(v * vec2(15.3, 19.7) + 2.1 * drift.yx + 1.55 * fold);
    vec2 offset = v - centre + detail * (0.064 + 0.031 * surge) * ripple;
    vec2 width = 0.032 + 0.013 * drift;
    vec2 radius = max(width, 4.0 * fwidth(offset));
    vec2 d = offset / radius;
    vec2 strength = 0.52 + 0.48 * cos(path * vec2(1.26, 1.78) + drift.yx);
    vec2 line = strength * (width / radius) / (1.0 + d*d);
    float wide = 0.5 + 0.5 * cos(1.09 * path.x + 0.91 * surge.y);
    float wave = v - 0.48 - 0.14 * surge.x;
    float wash = max(0.0, 1.0 - 3.4 * wave * wave);
    float light = wash*wash * (0.18 + 0.50 * wide) + dot(line, vec2(1.85, 1.61));
    // Grazing folds carry narrower, wandering highlights. Keep the same
    // flow field for transmitted light and its image below the glass.
    vec2 thread = sin(1.9 * drift + 0.7 * fold.yx + v * vec2(12.0, 15.0));
    vec2 fine = (offset + 0.045 * thread) / max(vec2(0.012), 2.0 * fwidth(offset));
    vec2 glints = strength / (1.0 + fine * fine);
    light += detail * (dot(line * line, vec2(0.57, 0.39)) + dot(glints, vec2(0.72, 0.64)));
    vec2 slope = 0.38 * drift + 0.20 * fold + 0.94 * d / (1.0 + d*d) + detail * (0.29 * ripple + 0.28 * thread);
    return vec4(wide, light, slope);
}
vec3 causticLight(float light,float footprint) {
    float strength=smoothstep(0.83,2.23,light)*(1.0-smoothstep(0.012,0.026,footprint));
    return vec3(0.24,0.27,0.30)*strength;
}
void main() {
    if (wallCoord.z < -4.5) {
        vec2 offset=vec2(max(abs(wallCoord.x)-wallHeight,0.0),wallCoord.y);
        float d=min(length(offset),1.0);
        float glow=(1.0-d)*(1.0-d)/(1.0+2.2*d);
        gl_FragColor=vec4(glowTint*(wallColour.a*glow*0.91),0.0);
        return;
    }
    if (wallCoord.z < -3.5) {
        float falloff=1.0-wallCoord.y;
        float glow=0.23*falloff*falloff*falloff;
        // Feather the outside of the upper lip by one pixel.
        float pixel=max(fwidth(wallCoord.y),0.0001);
        glow+=0.18*max(0.0,1.0-wallCoord.y/pixel);
        gl_FragColor=vec4(glowTint*(wallColour.a*glow*mix(1.0,0.4,wallMirror)),0.0);
        return;
    }
    // This quad sits below the floor. Toggle it at draw time so cached walls
    // always respect changes of mirror and floor mode.
    if (wallCoord.z < -2.5) {
        if (floorSheen == 0.0) discard;
        float v=clamp(wallCoord.y,0.0,1.0);
        float footprint=max(fwidth(wallCoord.y),0.0001);
        float lower=edgeCoverage(1.0-v,8.0,footprint);
        float upper=edgeCoverage(v,18.0,footprint);
        float resolved=(1.0-smoothstep(0.04,0.28,footprint)) *
                       (1.0-smoothstep(0.12,0.7,fwidth(wallCoord.x)));
        vec2 light=currents(wallCoord.x,v).xy;
        vec3 glass=glassTint*(0.081+resolved*(0.028*light.x+0.068*light.y));
        glass+=glowTint*(0.08*upper+0.30*lower);
        glass+=0.42*resolved*causticLight(light.y,footprint);
        glass+=mix(glowTint,vec3(1.0),0.57)*(0.47*treadFlare(v));
        float weight=wallColour.a*(0.31+0.46*v)*smoothstep(0.0,0.33,v);
        gl_FragColor=vec4(glass*weight,0.22*weight);
        return;
    }
    // Very tight local reversals can place the physical wall cut inside the
    // drawn rear tyre. Clip just that newborn overlap, in both main/mirror
    // passes; settled collision walls elsewhere keep their full silhouette.
    vec2 relative=wallWorld-rearEmitter;
    vec2 tyre=vec2(dot(relative,bikeForward)-tyreShape.x*bikeScale,
                   dot(relative,vec2(-bikeForward.y,bikeForward.x)));
    float tyreDistance=length(tyre/(vec2(tyreShape.y,0.46)*max(bikeScale,0.001)));
    if (wallCoord.z >= -1.5) {
        float side=tyre.y*bankSinCos.y+wallHeight*bankSinCos.x;
        float vertical=(wallHeight*bankSinCos.y-tyre.y*bankSinCos.x)/max(bikeScale,0.001)-tyreShape.y;
        tyreDistance=length(vec3(tyre.x/max(bikeScale,0.001)/tyreShape.y,
                                 side/max(bikeScale,0.001)/0.46,vertical/tyreShape.y));
    }
    float fresh=wallCoord.z < -1.5 ? 1.0 : 1.0-smoothstep(2.4,3.2,headCoord-wallCoord.x);
    // Let the fitted membrane meet the tread. The tyre depth hides
    // the overlap. Only fade out geometry well inside the wheel.
    float contact=mix(1.0,smoothstep(0.93,0.99,tyreDistance),fresh);
    if (contact<=0.0 || wallColour.a<=0.0) discard;
    if (wallCoord.z < -1.5) {
        gl_FragColor=vec4(wallColour.rgb*(wallColour.a*contact),0.0);
        return;
    }
    float mirror=mix(1.0,0.46,wallMirror);
    float fade=wallColour.a*contact*mirror;
    vec2 bottom=wallBottomClip.xy/max(wallBottomClip.w,0.0001);
    vec2 top=wallTopClip.xy/max(wallTopClip.w,0.0001);
    float ribbonPixels=length((top-bottom)*referenceViewport);
    if (wallCoord.z < -0.5) {
        // These lines write depth, so some samples never see the sheet
        // behind them. Match the resolved filament and soften distant pairs.
        float opacity=mix(0.31,0.98,smoothstep(1.0,8.0,ribbonPixels))*fade;
        gl_FragColor=vec4(railTint(wallCoord.y)*opacity,opacity);
        return;
    }
    float u=wallCoord.x,v=clamp(wallCoord.y,0.0,1.0);
    float footprint=max(fwidth(wallCoord.y),0.0001);
    // One optical material at every distance. Only unresolved surface detail
    // fades out; its colour, opacity and edge energy never switch to another LOD.
    float sheetPixels=1.0/max(length(vec2(dFdx(wallCoord.y),dFdy(wallCoord.y)))*pixelScale,0.0001);
    float resolved=smoothstep(3.0,18.0,min(ribbonPixels,sheetPixels));
    // The reference is a luminous membrane: a fine upper lip, a stronger
    // lower band and moving soft highlights through a see-through interior.
    // Average the sharp rail across the visible part of the pixel.
    // The wider falloff belongs to the light scattered inside the sheet.
    float lo=max(0.0,v-0.5*footprint), hi=min(1.0,v+0.5*footprint);
    float span=max(hi-lo,0.0001);
    float upper=clamp((0.034-lo)/span,0.0,1.0);
    float lower=clamp((hi-0.907)/span,0.0,1.0);
    float upperGlow=edgeCoverage(v,1.0/0.064,footprint);
    float lowerGlow=edgeCoverage(1.0-v,1.0/0.157,footprint);
    float flowing=resolved*(1.0-smoothstep(0.12,0.7,fwidth(u)));
    vec4 light=currents(u,v);
    float body=mix(0.40,0.162,resolved)+flowing*(0.064*light.x+0.167*light.y);
    vec3 emission=glassTint*body;
    emission+=glowTint*(0.34*upperGlow+0.68*lowerGlow);
    emission+=flowing*causticLight(light.y,footprint);
    // Narrow, near-white filament inside a saturated rim. Keep the
    // far silhouette coloured as the two edges approach pixel size.
    float filament=min(1.0,upper+lower);
    float heat=max(upper,lower)*resolved*(0.66+0.22*light.x);
    float crown=max(0.0,min(hi,0.025)-max(lo,0.008));
    float closeView=1.0-smoothstep(0.012,0.034,footprint);
    float foot=max(0.0,min(hi,0.964+0.012*closeView)-max(lo,0.923-0.010*closeView));
    float crownHeat=mix(0.77,0.19,smoothstep(0.012,0.036,footprint));
    float filamentLight=resolved*(crownHeat*crown+(0.87+0.07*closeView)*foot)/span;
    vec3 rail=lightCore(railTint(lower),heat);
    emission=mix(emission,rail,filament)+(vec3(1.0)-rail)*filamentLight;
    // Broaden only the lower light near the emitter. Leave the face above
    // it transparent, even where several fresh trails cross in one view.
    float flare=treadFlare(v)*resolved;
    emission=mix(emission,mix(glowTint,vec3(1.0),0.90),flare);
    emission=boundedLight(emission);

    float peak=max(emission.r,max(emission.g,emission.b));
    float opacity=min(0.98,max(0.18+0.13*flowing*min(light.y,1.0),peak*0.41+0.70*max(filament,flare)));
    // Replace part of the direct transmission with bent light from the
    // same viewport. Keep nearby overlapping sheets visible, and never
    // distort the hot rails, the contact line or the depth buffer.
    if (sceneView.z > 0.0) {
        float glass = flowing * smoothstep(0.025,0.13,min(v,1.0-v));
        float transmission = 0.68 * glass * (1.0-opacity);
        vec2 uv = gl_FragCoord.xy-sceneView.xy;
        vec2 bend = light.zw * vec2(0.52,1.0) * min(9.0*pixelScale,0.12/footprint);
        vec3 background = texture2D(scene,(uv+bend)*sceneView.zw).rgb;
        emission += background * (0.81+0.19*glassTint) * transmission;
        opacity += transmission;
    }
    gl_FragColor=vec4(emission*fade,opacity*fade);
}
)GLSL";
        GLuint vs = Compile(GL_VERTEX_SHADER, vertex), fs = Compile(GL_FRAGMENT_SHADER, fragment);
        if (vs && fs)
        {
            Program() = glCreateProgram();
            glAttachShader(Program(), vs);
            glAttachShader(Program(), fs);
            glLinkProgram(Program());
            GLint linked = GL_FALSE;
            glGetProgramiv(Program(), GL_LINK_STATUS, &linked);
            if (!linked)
            {
                char message[1024] = "";
                glGetProgramInfoLog(Program(), sizeof(message) - 1, NULL, message);
                con << "Lightwall material link: " << message << "\n";
                glDeleteProgram(Program());
                Program() = 0;
            }
        }
        if (vs)
            glDeleteShader(vs);
        if (fs)
            glDeleteShader(fs);
        if (!Program())
        {
            Failed() = true;
            con << "Lightwall material: using the textured energy sheet.\n";
            return false;
        }
        if (sr_hiddenWindow)
            std::cerr << "Legacy wall material: continuous coloured ribbon shader linked.\n";
        Uniforms().sheen = glGetUniformLocation(Program(), "floorSheen");
        Uniforms().time = glGetUniformLocation(Program(), "flowTime");
        Uniforms().head = glGetUniformLocation(Program(), "headCoord");
        Uniforms().viewport = glGetUniformLocation(Program(), "referenceViewport");
        Uniforms().bank = glGetUniformLocation(Program(), "bankSinCos");
        Uniforms().pixelScale = glGetUniformLocation(Program(), "pixelScale");
        Uniforms().emitter = glGetUniformLocation(Program(), "rearEmitter");
        Uniforms().tyreShape = glGetUniformLocation(Program(), "tyreShape");
        Uniforms().forward = glGetUniformLocation(Program(), "bikeForward");
        Uniforms().bikeScale = glGetUniformLocation(Program(), "bikeScale");
        Uniforms().scene = glGetUniformLocation(Program(), "scene");
        Uniforms().sceneView = glGetUniformLocation(Program(), "sceneView");
        return true;
    }
#endif
public:
    // Wall lists record the matching blend mode; this is true only after a
    // program has actually been bound, not merely when shaders are supported.
    static bool IsActive() { return ActiveState(); }

    static void BeginView()
    {
#ifdef HAVE_GLEW
        // Every cycle's edge pass runs before any cycle's membrane pass.
        Scene().pending = true;
        Scene().valid = false;
#endif
    }

    class Scope
    {
    public:
        Scope() = default;

        void Bind(float seconds, float head, float emitterX, float emitterY, float forwardX, float forwardY, float bikeScale, float rearOffset = .80f, float rearRadius = .73f, float bank = 0, bool transmit = false)
        {
#ifdef HAVE_GLEW
            // The caller enters before creating/calling any wall display list.
            // A surrounding renderer-owned list also falls back rather than
            // baking a program switch or stale animation uniforms into itself.
            if (bound_ || rDisplayList::IsRecording() || !GLEW_VERSION_2_0)
                return;
            RenderEnd();
            glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram_);
            glGetIntegerv(GL_ACTIVE_TEXTURE, &previousTexture_);
            previousActive_ = ActiveState();
            glActiveTexture(GL_TEXTURE0);
            bound_ = true;
            if (!Prepare())
            {
                // A failed optional shader must leave a real fixed-function
                // fallback, rather than inheriting another material's program.
                glUseProgram(0);
                ActiveState() = false;
                return;
            }
            glUseProgram(Program());
            float clock = std::isfinite(seconds) ? std::fmod(std::max(0.f, seconds), 2048.f) : 0;
            float distance = std::isfinite(head) ? std::max(0.f, head) : 0;
            glUniform1f(Uniforms().sheen, !sr_floorMirror && sr_floorDetail == rFLOOR_TEXTURE ? 1.f : 0.f);
            glUniform1f(Uniforms().time, clock);
            glUniform1f(Uniforms().head, distance);
            glUniform2f(Uniforms().emitter, emitterX, emitterY);
            glUniform2f(Uniforms().tyreShape, rearOffset, rearRadius);
            glUniform2f(Uniforms().forward, forwardX, forwardY);
            glUniform1f(Uniforms().bikeScale, bikeScale);
            glUniform1f(Uniforms().pixelScale, sr_screenHeight / 1080.f);
            glUniform2f(Uniforms().bank, std::sin(bank), std::cos(bank));
            GLint viewport[4];
            glGetIntegerv(GL_VIEWPORT, viewport);
            glUniform1i(Uniforms().scene, 1);
            if (transmit && (Scene().pending || Scene().valid) && !sr_fastRender)
            {
                glActiveTexture(GL_TEXTURE1);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousScene_);
                if (Scene().pending)
                    Scene().Capture(viewport);
                if (Scene().valid)
                    glBindTexture(GL_TEXTURE_2D, Scene().texture);
                glActiveTexture(GL_TEXTURE0);
            }
            if (transmit && Scene().valid)
                glUniform4f(Uniforms().sceneView, viewport[0], viewport[1], 1.f / viewport[2], 1.f / viewport[3]);
            else
                glUniform4f(Uniforms().sceneView, 0, 0, 0, 0);
            // Measure apparent height in 1080p reference pixels. Raising native
            // resolution improves sampling without restoring distant rail bars.
            glUniform2f(Uniforms().viewport, 540.f * viewport[2] / std::max(1, viewport[3]), 540.f);
            ActiveState() = true;
#else
            (void)seconds;
            (void)head;
            (void)emitterX;
            (void)emitterY;
            (void)forwardX;
            (void)forwardY;
            (void)bikeScale;
            (void)rearOffset;
            (void)rearRadius;
            (void)bank;
            (void)transmit;
#endif
        }
        ~Scope()
        {
#ifdef HAVE_GLEW
            if (bound_)
            {
                RenderEnd();
                ActiveState() = previousActive_;
                glUseProgram(previousProgram_);
                if (previousScene_ >= 0)
                {
                    glActiveTexture(GL_TEXTURE1);
                    glBindTexture(GL_TEXTURE_2D, previousScene_);
                }
                glActiveTexture(previousTexture_);
            }
#endif
        }
        Scope(Scope const&) = delete;
        Scope& operator=(Scope const&) = delete;

    private:
#ifdef HAVE_GLEW
        GLint previousProgram_ = 0, previousTexture_ = GL_TEXTURE0, previousScene_ = -1;
        bool bound_ = false, previousActive_ = false;
#endif
    };
};
#endif
#endif
