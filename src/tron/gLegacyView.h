// View-dependent Legacy geometry. GPL version 2 or later.
#ifndef ARMAGETRON_LEGACY_VIEW_H
#define ARMAGETRON_LEGACY_VIEW_H
#include "aa_config.h"
#ifndef DEDICATED
#include "rDisplayList.h"
#include "rGL.h"
#include "rScreen.h"
#include "rSysdep.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif

// Query the active pass so the test works for mirrors and split screens.
// Never bake visibility or a reduced mesh into a persistent display list.
class gLegacyView
{
    GLfloat view[16], projection[16];
    GLfloat planes[6][4] = {};
    bool const recording = rDisplayList::IsRecording();

public:
    gLegacyView()
    {
        if (!recording)
        {
            glGetFloatv(GL_MODELVIEW_MATRIX, view);
            glGetFloatv(GL_PROJECTION_MATRIX, projection);
            // One segment can test many batches against the same frustum.
            for (int i = 0; i < 6; ++i)
                for (int row = 0; row < 4; ++row)
                {
                    float const sign = (i & 1) ? 1.f : -1.f;
                    float const weight = projection[4 * row + 3] + sign * projection[4 * row + i / 2];
                    for (int col = 0; col < 4; ++col)
                        planes[i][col] += weight * view[4 * col + row];
                }
        }
    }

    // The floor pass reverses the world Z axis. A rear-view camera flips
    // its projection instead, so it still sees the direct stadium lamps.
    bool FloorReflection() const
    {
        if (recording)
            return false;
        return view[0] * (view[5] * view[10] - view[6] * view[9])
             + view[1] * (view[6] * view[8] - view[4] * view[10])
             + view[2] * (view[4] * view[9] - view[5] * view[8]) < 0;
    }

    static bool BoundedSubmissions()
    {
        return sr_IsAsahiG15C() && !rDisplayList::IsRecording();
    }

    // Large Legacy scenes can exhaust the G15C tiler's parameter buffer on
    // Asahi. Keep the original triangle order and submit partial batches
    // without waiting for the GPU. Both stadium and bike draws share the
    // budget across split screens and mirrors until SDL presents the frame.
    static void DrawTriangles(GLsizei count, std::ptrdiff_t indexOffset = -1, GLuint const* indices = nullptr)
    {
        // GL_TRIANGLES ignores an incomplete primitive at the end of a draw.
        count -= count % 3;
        static GLsizei pending = 0;
        static unsigned frame = 0;
        constexpr GLsizei limit = 8192 * 3;
        bool const bounded = BoundedSubmissions();
        if (bounded && frame != rSysDep::PresentedFrames())
        {
            frame = rSysDep::PresentedFrames();
            pending = 0;
        }
        for (GLsizei first = 0; first < count; )
        {
            // An exact fit can finish with the normal swap. Only force
            // submission if another triangle needs space before that swap.
            if (bounded && pending == limit)
            {
                glFlush();
                pending = 0;
            }
            GLsizei const size = bounded ? std::min(count - first, limit - pending) : count;
            if (indices)
                glDrawElements(GL_TRIANGLES, size, GL_UNSIGNED_INT, indices + first);
            else if (indexOffset >= 0)
                glDrawElements(GL_TRIANGLES, size, GL_UNSIGNED_INT,
                               reinterpret_cast<void const*>(indexOffset + first * sizeof(GLuint)));
            else
                glDrawArrays(GL_TRIANGLES, first, size);
            first += size;
            if (bounded)
                pending += size;
        }
    }

    struct Pixel
    {
        float x, y;
    };

    struct Position { float x, y, z; };
    struct Pose { float shift, roll; };

    // A false result leaves visibility to the GPU for the entire part.
    // The caller supplies a model-to-clip matrix and a single-sample viewport.
    static bool Project(Position const* points, Pose const* weights, std::size_t count,
                        float lean, float const* matrix, float width, float height, Pixel* screen)
    {
        std::size_t i = 0;
#if defined(__aarch64__) && defined(__ARM_NEON)
        // Project four rigid vertices together. A near-plane crossing
        // requires the same conservative fallback as the scalar path.
        if (lean == 0.f)
        {
            float32x4_t const half = vdupq_n_f32(.5f);
            for (; i + 4 <= count; i += 4)
            {
                float xyz[12];
                static_assert(sizeof(xyz) == 4 * sizeof(Position), "Packed XYZ positions");
                std::memcpy(xyz, points + i, sizeof(xyz));
                auto const p = vld3q_f32(xyz);
                auto clip = [&](int row)
                {
                    return matrix[row] * p.val[0] + matrix[row + 4] * p.val[1]
                         + matrix[row + 8] * p.val[2] + vdupq_n_f32(matrix[row + 12]);
                };
                auto const w = clip(3);
                if (!(vminvq_f32(w) > .5f))
                    return false;
                auto const scale = half / w;
                float32x4x2_t const xy = {{
                    width * (clip(0) * scale + half) - half,
                    height * (clip(1) * scale + half) - half
                }};
                float pixels[8];
                vst2q_f32(pixels, xy);
                static_assert(sizeof(pixels) == 4 * sizeof(Pixel), "Packed XY projections");
                std::memcpy(screen + i, pixels, sizeof(pixels));
            }
        }
#endif
        for (; i < count; ++i)
        {
            Position p = points[i];
            if (lean != 0)
            {
                // Match the rider vertex shader's roll about the spine.
                float const s = lean * weights[i].roll, c = 1 - .5f * s * s;
                float const z = p.z - 1.5f;
                p.z = s * p.y + c * z + 1.5f;
                p.y = c * p.y - s * z + weights[i].shift * lean;
            }
            auto clip = [&](int row)
            {
                return matrix[row] * p.x + matrix[row + 4] * p.y + matrix[row + 8] * p.z + matrix[row + 12];
            };
            float const w = clip(3);
            if (!(w > .5f))
                return false;
            float const scale = .5f / w;
            screen[i] = {width * (clip(0) * scale + .5f) - .5f,
                         height * (clip(1) * scale + .5f) - .5f};
        }
        return true;
    }

    static constexpr float samplePad = .0625f;

    // Output has room for count indices. Write the surviving triangles
    // in submission order, including a short final group.
    static GLsizei FilterTriangles(Pixel const* screen, GLuint const* indices, GLsizei count,
                                   int winding, GLuint* output)
    {
        GLsizei i = 0, used = 0;
#if defined(__aarch64__) && defined(__ARM_NEON)
        // Four triangles per vector. Every lane uses the same sample grid,
        // winding margin and edge tie rules as CanCoverPixel below.
        using Four = float32x4_t;
        Four const pad = vdupq_n_f32(samplePad);
        Four const one = vdupq_n_f32(1.f);
        auto point = [&](GLuint index)
        {
            float32x2_t xy;
            static_assert(sizeof(Pixel) == sizeof(xy), "Packed XY coordinates");
            std::memcpy(&xy, &screen[index], sizeof(xy));
            return xy;
        };
        auto gather = [&](GLuint const* v)
        {
            auto const lo = vcombine_f32(point(v[0]), point(v[3]));
            auto const hi = vcombine_f32(point(v[6]), point(v[9]));
            return vuzpq_f32(lo, hi);
        };
        for (; i <= count - 12; i += 12)
        {
            auto const a = gather(indices + i), b = gather(indices + i + 1), c = gather(indices + i + 2);
            Four const ax = a.val[0], ay = a.val[1], bx = b.val[0], by = b.val[1], cx = c.val[0], cy = c.val[1];
            Four const x0 = vrndpq_f32(vminq_f32(ax, vminq_f32(bx, cx)) - pad);
            Four const y0 = vrndpq_f32(vminq_f32(ay, vminq_f32(by, cy)) - pad);
            Four const x1 = vmaxq_f32(ax, vmaxq_f32(bx, cx)) + pad;
            Four const y1 = vmaxq_f32(ay, vmaxq_f32(by, cy)) + pad;
            auto keep = ~(vcgtq_f32(x0, x1) | vcgtq_f32(y0, y1));
            Four const dx = bx - ax, dy = by - ay, ex = cx - ax, ey = cy - ay;
            Four const area = dx * ey - dy * ex;
            if (winding)
            {
                Four const margin = 2.f * pad * (vabsq_f32(dx) + vabsq_f32(dy) + vabsq_f32(ex) + vabsq_f32(ey) + 4.f * pad);
                keep &= ~vcltq_f32(area * static_cast<float>(winding), -margin);
            }
            auto const single = vcltq_f32(x1 - x0, one) & vcltq_f32(y1 - y0, one);
            if (vmaxvq_u32(single & keep))
            {
                auto outside = [&](Four px, Four py, Four qx, Four qy)
                {
                    Four const x = qx - px, y = qy - py;
                    Four const cross = x * (y0 - py) - y * (x0 - px);
                    Four const directed = vbslq_f32(vcgtzq_f32(area), cross, -cross);
                    return vcltq_f32(directed, -pad * (vabsq_f32(x) + vabsq_f32(y)));
                };
                keep &= ~(single & (outside(ax, ay, bx, by) | outside(bx, by, cx, cy) | outside(cx, cy, ax, ay)));
            }
            // A rejected lane writes into the unused suffix. The next
            // accepted lane overwrites it. Only the compact prefix is drawn.
            for (int lane = 0; lane < 4; ++lane)
            {
                std::memcpy(output + used, indices + i + 3 * lane, 3 * sizeof(GLuint));
                used += keep[lane] & 3;
            }
        }
#endif
        for (; i <= count - 3; i += 3)
        {
            GLuint const a = indices[i], b = indices[i + 1], c = indices[i + 2];
            if (CanCoverPixel(screen[a], screen[b], screen[c], winding))
            {
                output[used++] = a;
                output[used++] = b;
                output[used++] = c;
            }
        }
        return used;
    }

    // Projected coordinates have integer pixel centres. On a single-sample
    // target a triangle between centres costs tiler space but draws nothing.
    // Expand by 1/16 pixel for subpixel snapping and transform roundoff.
    static bool CanCoverPixel(Pixel a, Pixel b, Pixel c, int winding)
    {
        constexpr float pad = samplePad;
        float const x0 = std::ceil(std::min({a.x, b.x, c.x}) - pad);
        float const x1 = std::max({a.x, b.x, c.x}) + pad;
        if (x0 > x1)
            return false;
        float const y0 = std::ceil(std::min({a.y, b.y, c.y}) - pad);
        float const y1 = std::max({a.y, b.y, c.y}) + pad;
        if (y0 > y1)
            return false;

        // Only closed parts cull back faces. Near an edge-on view snapping
        // either endpoint can reverse the signed area, so retain ties.
        float const dx = b.x - a.x, dy = b.y - a.y, ex = c.x - a.x, ey = c.y - a.y;
        float const area = dx * ey - dy * ex;
        float const margin = 2 * pad * (std::abs(dx) + std::abs(dy) + std::abs(ex) + std::abs(ey) + 4 * pad);
        if (area * winding < -margin)
            return false;

        // A single candidate sample may still lie outside a slanted edge.
        if (x1 - x0 < 1 && y1 - y0 < 1)
        {
            auto outside = [&](Pixel p, Pixel q)
            {
                float const x = q.x - p.x, y = q.y - p.y;
                float const cross = x * (y0 - p.y) - y * (x0 - p.x);
                return (area > 0 ? cross : -cross) < -pad * (std::abs(x) + std::abs(y));
            };
            if (outside(a, b) || outside(b, c) || outside(c, a))
                return false;
        }
        return true;
    }

    // Reject a box only if every corner lies outside the same clip plane.
    bool Outside(std::array<float, 3> low, std::array<float, 3> high) const
    {
        if (recording)
            return false;
        for (auto const& plane : planes)
        {
            float const nearest = plane[3] + plane[0] * (plane[0] > 0 ? high[0] : low[0])
                                           + plane[1] * (plane[1] > 0 ? high[1] : low[1])
                                           + plane[2] * (plane[2] > 0 ? high[2] : low[2]);
            if (nearest < -.001f)
                return true;
        }
        return false;
    }

    // A model unit projected at the origin of the cycle, in screen pixels.
    bool Small(float pixels) const
    {
        if (recording || view[14] >= 0 || projection[11] != -1)
            return false;
        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        float const scale = std::sqrt(view[0] * view[0] + view[1] * view[1] + view[2] * view[2]);
        return std::abs(projection[5]) * scale * viewport[3] < -2 * view[14] * pixels;
    }
};
#endif
#endif
