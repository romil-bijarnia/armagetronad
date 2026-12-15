// Guaranteed coverage of the projected arena floor. GPL version 2 or later.
#ifndef ARMAGETRON_FLOOR_COVERAGE_H
#define ARMAGETRON_FLOOR_COVERAGE_H

#include <algorithm>
#include <cmath>

namespace eFloorCoverage
{
// Only skip copying rows that the opaque filtered floor will overwrite.
// A perspective projection of a rectangle clipped to positive depth is
// convex. If both ends of two rows are inside, so is the strip between.
inline int CoveredRows(float const* m, float const* p, int height,
                       double left, double bottom, double right, double top)
{
    if (height <= 0 || !(left < right && bottom < top))
        return 0;
    for (int i = 0; i < 16; ++i)
        if (!std::isfinite(m[i]) || !std::isfinite(p[i]))
            return 0;
    if (p[0] == 0 || p[5] <= 0 || p[1] || p[2] || p[3] || p[4] || p[6] || p[7] ||
        p[11] != -1 || p[15] || m[3] || m[7] || m[11] || m[15] != 1)
        return 0;

    // Solve clip.xy = ndc.xy * clip.w on the world z=0 plane. Keep a
    // margin around the arena boundary, horizon and near/far clip planes.
    auto inside = [&](double x, double y)
    {
        double const u = (x + p[8]) / p[0], v = (y + p[9]) / p[5];
        double const a = m[0] + u * m[2], b = m[4] + u * m[6];
        double const c = m[1] + v * m[2], d = m[5] + v * m[6];
        double const det = a * d - b * c;
        if (std::abs(det) < 1.e-4)
            return false;
        double const e = -m[12] - u * m[14] - double(p[12]) / p[0];
        double const f = -m[13] - v * m[14] - double(p[13]) / p[5];
        double const wx = (e * d - b * f) / det, wy = (a * f - c * e) / det;
        double const w = -(m[2] * wx + m[6] * wy + m[14]);
        double const depth = p[14] - p[10] * w;
        double const pad = .05 + .0001 * (std::abs(wx) + std::abs(wy) + w);
        return w > 0 && w - std::abs(depth) > .001 &&
               left + pad < wx && wx < right - pad && bottom + pad < wy && wy < top - pad;
    };
    auto covered = [&](int row)
    {
        double const y = 2.0 * row / height - 1;
        return inside(-1.001, y) && inside(1.001, y);
    };
    if (!covered(0))
        return 0;
    if (covered(height))
        return height;
    int low = 0, high = height;
    while (high - low > 1)
    {
        int const mid = (low + high) / 2;
        if (covered(mid))
            low = mid;
        else
            high = mid;
    }
    return std::max(0, low - 2);
}
}
#endif
