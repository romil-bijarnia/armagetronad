// Cycle assembly, ground illumination and optical effects. GPL version 2 or later.
#include "gLightcycleEffects.h"
#include "gLightcycleModel.h"
#define DONTDOIT
#include "aa_config.h"
#ifndef DEDICATED
#include "rGL.h"
#include "rRender.h"
#include <algorithm>
#include <cmath>

namespace gLightcycleEffects
{
void Render(float r, float g, float b, float seconds, float speed, float birthAge)
{
    if (!std::isfinite(seconds) || !std::isfinite(speed))
        return;
    RenderEnd();
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT |
                 GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT | GL_POLYGON_BIT);
#ifdef HAVE_GLEW
    GLint program = 0, texture = GL_TEXTURE0;
    if (GLEW_VERSION_2_0)
    {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glUseProgram(0);
    }
    if (GLEW_VERSION_1_3)
    {
        glGetIntegerv(GL_ACTIVE_TEXTURE, &texture);
        GLint units = 1;
        glGetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
        for (GLint unit = 0; unit < units; ++unit)
        {
            glActiveTexture(GL_TEXTURE0 + unit);
            glDisable(GL_TEXTURE_1D);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_TEXTURE_3D);
            glDisable(GL_TEXTURE_CUBE_MAP);
        }
        glActiveTexture(GL_TEXTURE0);
    }
    if (GLEW_VERSION_1_4)
        glBlendEquation(GL_FUNC_ADD);
#endif
    glDisable(GL_TEXTURE_1D);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glShadeModel(GL_SMOOTH);
    float const pi = 3.14159265358979323846f;
    float drive = std::max(0.f, std::min(1.f, (speed - 4.f) / 40.f));
    float clock = std::fmod(seconds, 2048.f);
    auto colour = [&](float alpha, float hot = 0.f)
    {
        glColor4f(r + (1 - r) * hot, g + (1 - g) * hot, b + (1 - b) * hot, alpha);
    };

    // Short wisps peel off the emitter. Their longitudinal travel follows time,
    // while wheel registers follow distance; a stopped cycle has no speed wake.
    for (int i = 0; i < 7 && drive > 0; ++i)
    {
        float phase = clock * (1.2f + .05f * i) + i * .6180339f;
        phase -= std::floor(phase);
        float side = i % 2 ? -1.f : 1.f;
        float x = gLightcycleModel::RearEmitterX() - phase * (.9f + drive);
        float y = side * (.07f + .13f * phase);
        float z = .20f + .10f * (i % 4) + .025f * std::sin(clock * 3 + i);
        float width = .009f + .009f * (1 - phase);
        float length = .15f + .27f * drive;
        float fade = std::sin(phase * pi) * drive * .30f;
        BeginQuads();
        colour(0);
        glVertex3f(x - length, y, z - width);
        colour(fade, .25f);
        glVertex3f(x, y, z - width);
        colour(fade, .25f);
        glVertex3f(x, y, z + width);
        colour(0);
        glVertex3f(x - length, y, z + width);
    }
    RenderEnd();

    // Wheel hoops establish the vehicle first. The chassis grows between them,
    // then these temporary construction lines resolve into the actual shell.
    // Absolute birth age keeps the reflection and main image in the same stage.
    if (std::isfinite(birthAge) && birthAge >= 0 && birthAge < 1.25f)
    {
        float u = birthAge / 1.25f;
        auto smooth = [](float a, float b, float x)
        {
            x = std::max(0.f, std::min(1.f, (x - a) / (b - a)));
            return x * x * (3 - 2 * x);
        };
        float resolve = 1 - smooth(.64f, 1.f, u);
        for (int wheel = 0; wheel < 2; ++wheel)
        {
            float progress = smooth(.015f + .04f * wheel, .50f + .04f * wheel, u);
            float const axle = wheel ? gLightcycleModel::FrontAxle : gLightcycleModel::RearAxle;
            float const wheelRadius = gLightcycleModel::ModelWheelRadius(wheel);
            for (int ring = 0; ring < 3; ++ring)
            {
                float side = (ring - 1) * .44f;
                float radius = wheelRadius + (.20f + .06f * ring) * (1 - progress);
                BeginTriangleStrip();
                for (int i = 0; i <= 96; ++i)
                {
                    float f = i / 96.f;
                    float a = 2 * pi * (f * progress + .10f * ring + (wheel ? u * .25f : -u * .25f));
                    float edge = std::min(1.f, (1 - f) * 12.f);
                    colour(resolve * edge * .75f, .15f);
                    glVertex3f(axle + (radius - .010f) * std::cos(a), side, wheelRadius + (radius - .010f) * std::sin(a));
                    glVertex3f(axle + (radius + .010f) * std::cos(a), side, wheelRadius + (radius + .010f) * std::sin(a));
                }
                RenderEnd();
            }
        }
        float chassis = smooth(.18f, .67f, u);
        for (int rail = 0; rail < 12; ++rail)
        {
            float a = 2 * pi * rail / 12.f;
            float y = .40f * std::cos(a), z = .80f + .28f * std::sin(a);
            BeginTriangleStrip();
            for (int i = 0; i <= 24; ++i)
            {
                float f = i / 24.f, x = -1.45f + 3.00f * f * chassis;
                float bow = std::sin(f * pi) * .12f;
                float alpha = resolve * std::min(1.f, chassis * 5.f) * (.25f + .35f * (1 - f));
                colour(alpha, .25f);
                glVertex3f(x, y - bow * .4f, z + bow - .006f);
                glVertex3f(x, y - bow * .4f, z + bow + .006f);
            }
            RenderEnd();
        }
    }

    glPopAttrib();
#ifdef HAVE_GLEW
    if (GLEW_VERSION_2_0)
        glUseProgram(program);
    if (GLEW_VERSION_1_3)
        glActiveTexture(texture);
#endif
}
void GroundLight(float r, float g, float b, float assembly, bool braking, bool small,
                 float speed, float bank)
{
    if (!std::isfinite(speed) || !std::isfinite(bank))
        return;
    RenderEnd();
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                 GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_POLYGON_BIT | GL_LIGHTING_BIT);
#ifdef HAVE_GLEW
    GLint oldProgram = 0;
    if (GLEW_VERSION_2_0)
    {
        glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
        glUseProgram(0);
    }
#endif
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glShadeModel(GL_SMOOTH);

    // Fit contact occlusion to the actual axles and chassis. This replaces the
    // old bike's rectangular shadow; it follows visual yaw without banking off
    // the floor. Fade it with assembly so no full-bike shadow precedes the bike.
    // Reuse the same circle and sample the falloff once per band. Most of
    // the projected area is in the outer bands where the pool fades to zero.
    struct Circle
    {
        float x[25], y[25];
        Circle()
        {
            for (int i = 0; i <= 24; ++i)
            {
                float angle = i * (2.f * M_PI / 24.f);
                x[i] = std::cos(angle);
                y[i] = std::sin(angle);
            }
        }
    };
    static Circle const circle;
    int const bands = small ? 3 : 5;
    int const stride = small ? 2 : 1;
    auto pool = [&](float x, float radiusX, float radiusY, float power, bool shadow)
    {
        float const z = shadow ? .017f : .014f;
        auto energy = [&](float radius)
        {
            float fade = 1.f - radius * radius;
            return power * assembly * fade * (shadow ? fade : std::exp(-4.f * radius * radius));
        };
        for (int band = 0; band < bands; ++band)
        {
            float inner = float(band) / bands, outer = float(band + 1) / bands;
            float low = energy(inner), high = energy(outer);
            glBegin(GL_QUAD_STRIP);
            for (int i = 0; i <= 24; i += stride)
            {
                float dx = radiusX * circle.x[i], dy = radiusY * circle.y[i];
                glColor4f(shadow ? 0 : r, shadow ? 0 : g, shadow ? 0 : b, low);
                glVertex3f(x + inner * dx, inner * dy, z);
                glColor4f(shadow ? 0 : r, shadow ? 0 : g, shadow ? 0 : b, high);
                glVertex3f(x + outer * dx, outer * dy, z);
            }
            glEnd();
        }
    };
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    // Stretch the soft pool itself on acceleration. Hard-edged streak
    // quads used to leave straight cuts and crescents under a banking bike.
    float const drive = std::max(0.f, std::min(1.f, speed / 60.f));
    float const stretch = drive / (1.f + 5.f * std::fabs(bank));
    pool(gLightcycleModel::RearAxle - .45f * stretch, braking ? 3.75f : 2.95f + stretch,
         2.52f, braking ? .65f : .33f, false);
    pool(gLightcycleModel::FrontAxle, 2.55f, 2.38f, .26f, false);
    pool(.15f, 2.50f, 1.84f, .10f, false);
    if (!small)
        pool(-.35f, 5.5f, 4.2f, .06f, false);

    // Occlude the reflected glow where the rubber touches the track.
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    pool(.05f, 1.85f, .65f, .61f, true);
    pool(gLightcycleModel::RearAxle, .44f, .36f, .87f, true);
    pool(gLightcycleModel::FrontAxle, .44f, .36f, .87f, true);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    // The nose lamps cast a cold pool distinct from the wheel inlays.
    // Keep the origin at the lenses and lead the turn as the bike banks.
    float const reach = (11.5f + 7.5f * drive) * (braking ? .77f : 1.f);
    float const lead = -std::max(-.42f, std::min(.42f, bank));
    constexpr int rows = 12, columns = 20;
    float profile[columns + 1];
    for (int i = 0; i <= columns; ++i)
    {
        float v = i * (2.f / columns) - 1.f;
        float falloff = 1.f - v * v;
        profile[i] = falloff * falloff;
    }
    float const sine = std::sin(bank), cosine = std::cos(bank);
    // A little scattered light just outside each ring helps the
    // silhouette stay legible in shadow. Keep the wheel centres dark.
    if (!small && assembly > 0)
    {
        for (int wheel = 0; wheel < 2; ++wheel)
        {
            float const axle = wheel ? gLightcycleModel::FrontAxle : gLightcycleModel::RearAxle;
            float const radius = gLightcycleModel::ModelWheelRadius(wheel);
            for (float side : {-1.f, 1.f})
            {
                auto vertex = [&](int i, float size, float alpha)
                {
                    float const z = radius * (1 + circle.y[i] * size);
                    float const y = side * .40f;
                    glColor4f(r, g, b, assembly * alpha);
                    glVertex3f(axle + radius * size * circle.x[i], y * cosine - z * sine, y * sine + z * cosine);
                };
                for (float extent : {.48f, 1.23f})
                {
                    glBegin(GL_QUAD_STRIP);
                    for (int i = 0; i <= 24; ++i)
                    {
                        vertex(i, .74f, .19f);
                        vertex(i, extent, 0);
                    }
                    glEnd();
                }
            }
        }
    }

    // A small volume of scattered light at the two lenses. Draw it
    // before the opaque bike so the cowling occludes the back of it.
    float const nose = gLightcycleModel::FrontAxle + .55f;
    float const lensHeight = .64f * cosine;
    float const lensOffset = -.64f * sine;
    for (float side : {-1.f, 1.f})
    {
        float const y = lensOffset + side * .28f * cosine;
        float const z = lensHeight + side * .28f * sine;
        for (int band = 0; band < 2; ++band)
        {
            float const radius = band ? .96f : .36f;
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(.75f, .94f, 1.f, assembly * (band ? .16f : .72f));
            glVertex3f(nose + .08f, y, z);
            glColor4f(.16f, .61f, 1.f, 0.f);
            for (int i = 0; i <= 24; i += 2 * stride)
                glVertex3f(nose, y + circle.x[i] * radius, z + circle.y[i] * radius * .44f);
            glEnd();
        }
    }

    // Two distinct patches at the nose converge into a single pool ahead
    // of the bike. Bias the samples towards the light source so the two
    // lobes separate at low resolution as well as in the full-size pass.
    auto project = [&](int row, int i)
    {
        float t = row * (1.f / rows);
        float u = t * (.32f + .68f * t);
        float v = i * (2.f / columns) - 1.f;
        float width = .86f + u * (3.65f + drive);
        float edge = (std::fabs(v * width) - .28f) / (.18f + 1.45f * u);
        float lens = std::max(0.f, 1.f - 2.25f * u) / (1.f + edge * edge);
        float fade = (1.f - u) * (1.f - u) * std::min(1.f, t * rows);
        float core = .68f * lens + .32f * profile[i] * (1.f - u);
        glColor4f(.19f + .81f * core, .78f + .22f * core, 1.f,
                  fade * profile[i] * (.39f + .65f * lens) * assembly);
        glVertex3f(gLightcycleModel::FrontAxle + .46f + u * reach,
                   v * width + lensOffset + lead * .38f * u * reach, .016f);
    };
    for (int row = 0; row < rows; row += stride)
    {
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= columns; i += stride)
        {
            project(row, i);
            project(row + stride, i);
        }
        glEnd();
    }
#ifdef HAVE_GLEW
    if (GLEW_VERSION_2_0)
        glUseProgram(oldProgram);
#endif
    glPopAttrib();
}

} // namespace gLightcycleEffects

#endif
