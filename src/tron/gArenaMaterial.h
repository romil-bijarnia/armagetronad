#ifndef ARMAGETRON_ARENA_MATERIAL_H
#define ARMAGETRON_ARENA_MATERIAL_H

#include "gStuff.h"

#ifndef DEDICATED
#include "rTexture.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

// Procedural materials use the normal texture cache and context-loss handling.
class gArenaMaterial : public rISurfaceTexture
{
public:
    enum Kind
    {
        Floor,
        InlaidFloor,
        Trail,
        Rim
    };
    // One sheet of glass spans four grid intervals on each axis.
    static constexpr int DeckRepeat = 4;
    explicit gArenaMaterial(Kind kind)
        : rISurfaceTexture(IsFloor(kind) ? rTextureGroups::TEX_FLOOR : rTextureGroups::TEX_WALL,
                           true, IsFloor(kind), true),
          kind_(kind) {}

private:
    Kind kind_;
    static bool IsFloor(Kind kind) { return kind == Floor || kind == InlaidFloor; }

    class Surface : public rSurface
    {
    public:
        explicit Surface(SDL_Surface* surface) { Create(surface); }
    };

    static float Line(float distance, float width)
    {
        return std::max(0.f, 1.f - distance / width);
    }

    // Signed distance to a corner and the two straight edges of a pane.
    // The caller folds the coordinates at the pane's centre.
    static float Panel(float x, float y, float radius)
    {
        float const a = radius - x, b = radius - y;
        if (a <= 0 || b <= 0)
            return -std::min(x, y);
        return std::sqrt(a * a + b * b) - radius;
    }

    // Folded quarter of the deck. Wide uninterrupted lanes surround each
    // group of dark panels. Keep the bright marks flush with the glass.
    static float Inlay(float x, float y)
    {
        float const nearAxis = std::min(x, y), farAxis = std::max(x, y);
        float const bend = Panel(x - 3.5f, y - 3.5f, 7.f);
        float const d = std::fabs(bend);
        float const arc = .84f * Line(std::max(0.f, d - .045f), .059f)
                        + .16f * Line(d, .28f) + .075f * Line(d, 1.15f);
        float const surround = .30f * Line(std::fabs(bend + .73f), .090f)
                             * std::min(1.f, std::max(0.f, (26.f - farAxis) * 3.f));

        // A pair of recessed conduits turns through the centre cross.
        // Split the inner outline where it meets the long edge of a pane.
        float const cross = std::fabs(Panel(48.f - x - .64f, 48.f - y - .64f, 3.f));
        float const join = .50f * Line(cross, .103f) + .066f * Line(cross, .46f);
        float const longEdge = std::min(nearAxis - 5.15f, 46.6f - nearAxis);
        float const shortEdge = std::min(farAxis - 5.15f, 46.6f - farAxis);
        float const edge = std::fabs(Panel(longEdge, shortEdge, 5.6f));
        float const pane = Panel(std::min(x - 6.45f, 45.3f - x),
                                 std::min(y - 6.45f, 45.3f - y), 4.6f);
        float const groove = std::max(Line(std::fabs(x - 24.f), .072f),
                                      Line(std::fabs(y - 24.f), .072f));
        float const trim = .31f * Line(edge, .082f) + .19f * Line(std::fabs(pane), .087f)
                         + (pane < 0 ? .155f * groove : 0.f);
        float const glass = .046f + .017f * Line(d, 4.f) + .012f * Line(edge, 2.4f)
                          + (pane < 0 ? .012f : 0.f);
        return std::min(1.f, glass + arc + surround + join + trim);
    }

    void OnSelectCore() override
    {
        // Preserve narrow panel edges and rounded corners at Retina resolution.
        int const size = kind_ == Floor ? 4096 : 2048;
        // The etched floor is symmetric on both axes. Evaluate one
        // quadrant so doubling the texture size costs no extra samples.
        int const extent = kind_ == InlaidFloor ? size / 2 : size;
        SDL_Surface* raw = SDL_CreateRGBSurface(SDL_SWSURFACE, size, size, 32,
                                                0x000000ff, 0x0000ff00,
                                                0x00ff0000, 0xff000000);
        if (!raw)
            throw std::runtime_error("Could not allocate arena material");
        Surface surface(raw);
        for (int y = 0; y < extent; ++y)
        {
            Uint32* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(raw->pixels) + y * raw->pitch);
            for (int x = 0; x < extent; ++x)
            {
                float intensity;
                Uint8 alpha = 255;
                if (kind_ == InlaidFloor)
                    intensity = Inlay((x + .5f) * 24 * DeckRepeat / size, (y + .5f) * 24 * DeckRepeat / size);
                else if (kind_ == Floor)
                {
                    // Smoked glass with recessed joints, a polished bevel and
                    // fine etched registration marks. Circuit inlays are drawn
                    // in world space by the floor material, above this quiet grain.
                    float const tiles = 4.f, tile = 512.f;
                    float fx = float(x) * tiles / size, fy = float(y) * tiles / size;
                    int ix = int(fx), iy = int(fy);
                    float lx = (fx - ix) * tile, ly = (fy - iy) * tile;
                    float dx = std::min(lx, tile - lx), dy = std::min(ly, tile - ly);
                    float edge = std::min(dx, dy);
                    float seam = Line(edge, 1.4f);
                    float shoulder = Line(edge, 5.f);
                    float bevel = Line(std::fabs(edge - 7.f), 1.8f);
                    float stud = Line(dx, 4.f) * Line(dy, 4.f);
                    unsigned hash = unsigned(ix * 73856093) ^ unsigned(iy * 19349663);
                    hash = (hash ^ (hash >> 13)) * 1274126177u;
                    float shade = float(hash & 255u) / 255.f;
                    float grain = .5f + .5f * std::sin(lx * 1.7f + std::sin(ly * .047f));
                    float tick = Line(std::fabs(dx - 21.f), 1.2f) * Line(dy, 7.f) + Line(std::fabs(dy - 21.f), 1.2f) * Line(dx, 7.f);
                    intensity = .085f + .012f * shade + .004f * grain + .20f * seam + .025f * shoulder + .055f * bevel + .24f * stud + .11f * tick;
                }
                else if (kind_ == Trail)
                {
                    // A transparent energy sheet between two narrow optical
                    // edges. Greyscale modulation preserves every player's hue;
                    // the field adds light without painting an opaque panel.
                    float v = float(y) / (size - 1);
                    float top = std::exp(-v * 85.f);
                    float bottom = std::exp(-(1.f - v) * 60.f);
                    float shoulder = std::exp(-v * 14.f);
                    float foot = std::exp(-(1.f - v) * 5.f);
                    float edge = std::max(top, bottom);
                    intensity = .64f + .13f * shoulder + .11f * foot + .32f * edge;
                    float opacity = .28f + .16f * shoulder + .31f * foot + .69f * edge;
                    alpha = Uint8(std::min(1.f, opacity) * 255.f + .5f);
                }
                else
                {
                    // Architectural panels with a bright lower rail and a
                    // restrained second seam above it.
                    float v = float(y) / (size - 1);
                    float panel = std::fmod(float(x) * 512.f / size, 128.f);
                    float seam = Line(std::min(panel, 128.f - panel), 2.f);
                    float rail = std::fabs(v - .985f);
                    float upper = std::fabs(v - .93f);
                    intensity = .035f + .02f * v + .025f * seam + .94f * Line(rail, .0035f) + .16f * Line(rail, .016f) + .19f * Line(upper, .0025f);
                }
                Uint8 light = Uint8(std::min(1.f, intensity) * 255.f + .5f);
                if (kind_ == InlaidFloor)
                {
                    // Nearly black glass, with green-blue light in the etching.
                    // Bake both into the same mip chain to keep motion stable.
                    float const etching = std::max(0.f, intensity - .074f);
                    Uint8 const red = Uint8(.68f * light - 72.f * etching);
                    Uint8 const green = Uint8(.50f * light + 137.f * etching);
                    row[x] = SDL_MapRGBA(raw->format, red, green, Uint8(light - 51.f * etching), alpha);
                }
                else
                    row[x] = SDL_MapRGBA(raw->format, light, light, light, alpha);
            }
            if (kind_ == InlaidFloor)
            {
                std::reverse_copy(row, row + extent, row + extent);
                Uint8* reflected = static_cast<Uint8*>(raw->pixels) + (size - 1 - y) * raw->pitch;
                std::copy_n(row, size, reinterpret_cast<Uint32*>(reflected));
            }
        }
        Upload(surface);
    }
};
#endif
#endif
