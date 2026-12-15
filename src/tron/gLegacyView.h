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

    static bool BoundedSubmissions()
    {
        return std::strstr(gl_renderer, "Apple M3 Max (G15C") &&
               std::strstr(gl_vendor, "Mesa") && !rDisplayList::IsRecording();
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

    // Projected coordinates have integer pixel centres. On a single-sample
    // target a triangle between centres costs tiler space but draws nothing.
    // Expand by 1/16 pixel for subpixel snapping and transform roundoff.
    static bool CanCoverPixel(Pixel a, Pixel b, Pixel c, int winding)
    {
        constexpr float pad = .0625f;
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
