// Local Legacy equivalents of the authoritative bot colours. GPL version 2 or later.
#ifndef ArmageTron_GAIPALETTE_H
#define ArmageTron_GAIPALETTE_H

#include "tColor.h"

namespace gAIPalette
{
struct Entry
{
    REAL stock[3], warm[3];
};

constexpr Entry entries[] = {
    {{1, .2, .2}, {1, .34, .02}},
    {{.2, 1, .2}, {1, .58, .02}},
    {{.2, .2, 1}, {1, .16, .015}},
    {{1, 1, .2}, {1, .45, .025}},
    {{1, .2, 1}, {.90, .23, .02}},
    {{.2, 1, 1}, {.90, .50, .025}},
    {{1, .6, .2}, {.80, .20, .01}},
    {{1, .2, .6}, {1, .65, .035}},
    {{.6, .2, 1}, {1, .40, .04}},
    {{.2, .6, 1}, {.80, .36, .02}},
    {{1, 1, 1}, {1, .54, .035}},
    {{.2, .2, .2}, {.88, .14, .025}},
    {{.5, .5, .5}, {.95, .29, .03}},
};
constexpr int Count = sizeof(entries) / sizeof(entries[0]);

inline tShortColor ToShort(REAL const rgb[3])
{
    return tShortColor(rgb[0] * 15, rgb[1] * 15, rgb[2] * 15);
}

inline tShortColor Legacy(tShortColor const& colour)
{
    for (auto const& entry : entries)
        if (colour == ToShort(entry.stock))
            return ToShort(entry.warm);
    return colour; // Preserve custom bot colours.
}
}
#endif
