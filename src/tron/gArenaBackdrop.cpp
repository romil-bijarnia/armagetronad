// Retained stadium geometry and materials. GPL version 2 or later.
#include "gArenaBackdrop.h"
#define DONTDOIT
#include "rRender.h"
#include "gLegacyView.h"
#include "rScreen.h"
#include "tConsole.h"

#ifndef DEDICATED
#include "eAdvWall.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

// A visual stadium, wholly outside the physical rim. Geometry is retained in CPU
// memory so it survives context recreation and can be used by the mirrored pass.
// Coordinates remain in world space: the caller owns all model/view transforms.
class ArenaBackdropImplementation
{
public:
    static void RenderSegment(eRimPass pass, float x1, float y1, float x2, float y2,
                              float outwardX, float outwardY,
                              float r, float g, float b,
                              bool miterStart = false, bool miterEnd = false, float seconds = 0)
    {
        Key key = {{x1, y1, x2, y2, outwardX, outwardY, r, g, b,
                    float(miterStart), float(miterEnd)}};
        for (float value : key)
            if (!std::isfinite(value))
                return;
        float dx = x2 - x1, dy = y2 - y1;
        float length = std::hypot(dx, dy);
        if (!std::isfinite(length) || length < .001f)
            return;
        // Stable stationing makes ribs and lamps meet across collinear rim splits.
        if (dx < 0 || (dx == 0 && dy < 0))
        {
            std::swap(x1, x2);
            std::swap(y1, y2);
            std::swap(miterStart, miterEnd);
            dx = -dx;
            dy = -dy;
        }
        float tx = dx / length, ty = dy / length;
        // Accept an approximate normal, but never let the architecture drift inward.
        float side = tx * outwardY - ty * outwardX;
        if (std::fabs(side) < .00001f)
            return;
        float ox = side > 0 ? -ty : ty, oy = side > 0 ? tx : -tx;
        r = Clamp(r);
        g = Clamp(g);
        b = Clamp(b);
        key = {{x1, y1, x2, y2, ox, oy, r, g, b, float(miterStart), float(miterEnd)}};
        Cache& cache = Storage();
        auto found = cache.meshes.find(key);
        if (found == cache.meshes.end())
        {
            Mesh mesh;
            Build(mesh, x1, y1, tx, ty, ox, oy, length, r, g, b, miterStart, miterEnd);
            mesh.Measure();
            cache.vertices += mesh.Count();
            found = cache.meshes.emplace(key, std::move(mesh)).first;
            // Rim tessellation and custom-map changes cannot grow the cache forever.
            // Eviction happens only when a new segment is first encountered.
            while ((cache.meshes.size() > 512 || cache.vertices > 1500000) && cache.meshes.size() > 1)
            {
                auto oldest = cache.meshes.end();
                for (auto it = cache.meshes.begin(); it != cache.meshes.end(); ++it)
                    if (it != found && (oldest == cache.meshes.end() || it->second.used < oldest->second.used))
                        oldest = it;
                cache.vertices -= oldest->second.Count();
#ifdef HAVE_GLEW
                oldest->second.Release();
#endif
                cache.meshes.erase(oldest);
            }
        }
        Mesh& mesh = found->second;
        mesh.used = ++cache.clock;
        RenderEnd();
        State state;
        gLegacyView const view;
        if (view.Outside(mesh.bounds.low, mesh.bounds.high))
            return;
        bool const buffered = mesh.Bind();
        auto draw = [&](Batch const& batch) { Draw(batch, view, buffered); };
        if (pass != eRimPass::Lighting)
        {
#ifdef HAVE_GLEW
            bool const material = !sr_fastRender && StructureMaterial::Use(x1, y1, tx, ty, ox, oy,
                                                   14.f * std::max(1.f, std::ceil(length / (14.f * 128.f))),
                                                   view.FloorReflection());
#endif
            draw(mesh.structure);
            draw(mesh.atmosphere);
#ifdef HAVE_GLEW
            if (material)
                glUseProgram(0);
#endif
            draw(mesh.lights);
            // The high and low lamps face into the arena. Only their soft
            // spill reaches the glass, not a second row of bright rectangles.
            if (!view.FloorReflection())
                draw(mesh.lamps);
            if (pass == eRimPass::Solid)
                return;
        }
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        draw(mesh.halos);
        // The tight glow belongs to the lens. Reflect only the wider,
        // indirect illumination so each bank does not form a spot on the track.
        if (!view.FloorReflection())
            draw(mesh.lensGlow);
        if (!sr_floorMirror && sr_floorDetail == rFLOOR_TEXTURE)
            draw(mesh.sheen);
        // A slow optical sweep along the lower fascia gives the stadium depth
        // in motion. It is evaluated outside the retained architectural mesh.
        if (std::isfinite(seconds))
        {
            float origin = x1 * tx + y1 * ty;
            float phase = std::fmod(seconds * 7.f, 84.f);
            float stride = 84.f * std::max(1.f, std::ceil(length / (84.f * 128.f)));
            float first = std::floor((origin - phase - 8.f) / stride) * stride + phase - origin;
            BeginQuads();
            for (float station = first; station < length; station += stride)
            {
                float a = std::max(0.f, station), z = std::min(length, station + 8.f);
                if (a >= z)
                    continue;
                glColor4f(.06f, .74f, .76f, .04f);
                glVertex3f(x1 + tx * a + ox * 3.005f, y1 + ty * a + oy * 3.005f, 3.84f);
                glVertex3f(x1 + tx * z + ox * 3.005f, y1 + ty * z + oy * 3.005f, 3.84f);
                glColor4f(.22f, .92f, .94f, .25f);
                glVertex3f(x1 + tx * z + ox * 3.005f, y1 + ty * z + oy * 3.005f, 4.01f);
                glVertex3f(x1 + tx * a + ox * 3.005f, y1 + ty * a + oy * 3.005f, 4.01f);
            }
            RenderEnd();
        }
    }

private:
    struct Point
    {
        float s, d, z;
    };
    struct Colour
    {
        float r, g, b, a;
    };
    struct Vertex
    {
        float x, y, z, r, g, b, a;
    };
    struct Bounds
    {
        std::array<float, 3> low, high;
        explicit Bounds(Vertex const& v) : low{{v.x, v.y, v.z}}, high(low) {}
        void Include(Vertex const& v)
        {
            low[0] = std::min(low[0], v.x);
            low[1] = std::min(low[1], v.y);
            low[2] = std::min(low[2], v.z);
            high[0] = std::max(high[0], v.x);
            high[1] = std::max(high[1], v.y);
            high[2] = std::max(high[2], v.z);
        }
    };
    struct Batch
    {
        std::vector<Vertex> vertices;
        // Ribs and fixtures are generated in station order. Bound contiguous
        // groups so a narrow view need not submit an entire side of the arena.
        static constexpr std::size_t groupSize = 24 * 3;
        std::vector<Bounds> groups;
        std::ptrdiff_t indexOffset = 0;
    };
    using Key = std::array<float, 11>;
    struct Mesh
    {
        Batch atmosphere, structure, lights, lamps, halos, lensGlow, sheen;
        // Measure once on construction, including the mitred corners, light
        // lobes and virtual reflections below the track.
        Bounds bounds{Vertex{}};
        void Measure()
        {
            bounds = Bounds(atmosphere.vertices.front());
            for (auto batch : {&atmosphere, &structure, &lights, &lamps, &halos, &lensGlow, &sheen})
                for (std::size_t i = 0; i < batch->vertices.size(); ++i)
                {
                    Vertex const& v = batch->vertices[i];
                    if (i % Batch::groupSize == 0)
                        batch->groups.emplace_back(v);
                    batch->groups.back().Include(v);
                    bounds.Include(v);
                }
        }

        std::uint64_t used = 0;
        std::size_t Count() const
        {
            return atmosphere.vertices.size() + structure.vertices.size() + lights.vertices.size()
                 + lamps.vertices.size() + halos.vertices.size() + lensGlow.vertices.size() + sheen.vertices.size();
        }
#ifdef HAVE_GLEW
        GLuint buffer = 0;
        bool attempted = false;
        void Release()
        {
            if (buffer)
                glDeleteBuffers(1, &buffer);
            buffer = 0;
            attempted = false;
        }
        void Upload()
        {
            // Repeated corners belong to nearby quads and light fans. Search
            // just those neighbours and share only byte-identical vertices.
            attempted = true;
            std::vector<Vertex> unique;
            std::vector<GLuint> indices;
            unique.reserve(Count() * 2 / 3);
            indices.reserve(Count());
            for (auto batch : {&atmosphere, &structure, &lights, &lamps, &halos, &lensGlow, &sheen})
            {
                batch->indexOffset = indices.size() * sizeof(GLuint);
                for (auto const& v : batch->vertices)
                {
                    auto first = unique.end() - std::min<std::size_t>(32, unique.size());
                    auto found = std::find_if(first, unique.end(), [&](Vertex const& other)
                    {
                        return std::memcmp(&v, &other, sizeof(Vertex)) == 0;
                    });
                    indices.push_back(static_cast<GLuint>(found - unique.begin()));
                    if (found == unique.end())
                        unique.push_back(v);
                }
            }
            // Store the index stream first so group offsets are byte offsets
            // from the start of this same buffer.
            GLsizeiptr const indexBytes = indices.size() * sizeof(GLuint);
            GLsizeiptr const vertexBytes = unique.size() * sizeof(Vertex);
            glGenBuffers(1, &buffer);
            if (buffer)
            {
                glBindBuffer(GL_ARRAY_BUFFER, buffer);
                glBufferData(GL_ARRAY_BUFFER, indexBytes + vertexBytes, nullptr, GL_STATIC_DRAW);
                GLint allocated = 0;
                glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &allocated);
                if (allocated == indexBytes + vertexBytes)
                {
                    glBufferSubData(GL_ARRAY_BUFFER, 0, indexBytes, indices.data());
                    glBufferSubData(GL_ARRAY_BUFFER, indexBytes, vertexBytes, unique.data());
                    return;
                }
                glDeleteBuffers(1, &buffer);
                buffer = 0;
                glBindBuffer(GL_ARRAY_BUFFER, 0);
            }
            // Keep the original client arrays usable after allocation failure.
            while (glGetError() != GL_NO_ERROR)
                ;
        }
#endif
        bool Bind()
        {
#ifdef HAVE_GLEW
            if (!GLEW_VERSION_1_5 || rDisplayList::IsRecording())
                return false;
            if (!attempted)
                Upload();
            if (buffer)
            {
                glBindBuffer(GL_ARRAY_BUFFER, buffer);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffer);
                std::size_t const start = Count() * sizeof(GLuint);
                glVertexPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<void const*>(start));
                glColorPointer(4, GL_FLOAT, sizeof(Vertex), reinterpret_cast<void const*>(start + offsetof(Vertex, r)));
                return true;
            }
#endif
            return false;
        }
    };
    struct Cache
    {
        std::map<Key, Mesh> meshes;
        std::size_t vertices = 0;
        std::uint64_t clock = 0;
    };
    struct Frame
    {
        float x, y, tx, ty, ox, oy, length;
        bool miterStart, miterEnd;
        Vertex Make(Point p, Colour c) const
        {
            float along = p.s;
            // At a true rectangular corner the adjoining profiles meet on the
            // outward 45-degree bisector. Other segment ends remain untouched.
            // Only boundary vertices move; world-stationed details use a plain
            // frame so there is no stretch or duplicate lamp population.
            if (miterStart && p.s == 0)
                along -= p.d;
            if (miterEnd && p.s == length)
                along += p.d;
            return {x + tx * along + ox * p.d, y + ty * along + oy * p.d,
                    p.z, c.r, c.g, c.b, c.a};
        }
    };

    static Cache& Storage()
    {
        static Cache cache;
#ifdef HAVE_GLEW
        static rCallbackBeforeScreenModeChange cleanup(&ReleaseVertexBuffers);
        (void)cleanup;
#endif
        return cache;
    }
#ifdef HAVE_GLEW
    static void ReleaseVertexBuffers()
    {
        for (auto& entry : Storage().meshes)
            entry.second.Release();
    }
#endif
    static float Clamp(float v) { return std::max(0.f, std::min(1.f, v)); }
    static Colour Scale(Colour c, float gain)
    {
        return {c.r * gain, c.g * gain, c.b * gain, c.a};
    }
    static void Quad(Batch& batch, Frame const& f, Point a, Point b, Point c, Point d,
                     Colour lower, Colour upper)
    {
        Vertex va = f.Make(a, lower), vb = f.Make(b, lower);
        Vertex vc = f.Make(c, upper), vd = f.Make(d, upper);
        batch.vertices.insert(batch.vertices.end(), {va, vb, vc, va, vc, vd});
    }
    static void Box(Batch& batch, Frame const& f, float s0, float s1,
                    float d0, float d1, float z0, float z1, Colour colour)
    {
        s0 = std::max(0.f, s0);
        s1 = std::min(f.length, s1);
        if (s0 >= s1)
            return;
        Colour shade = Scale(colour, .64f), top = Scale(colour, 1.28f);
        Quad(batch, f, {s0, d0, z0}, {s1, d0, z0}, {s1, d0, z1}, {s0, d0, z1}, shade, colour);
        Quad(batch, f, {s1, d1, z0}, {s0, d1, z0}, {s0, d1, z1}, {s1, d1, z1}, shade, shade);
        if (!(f.miterStart && s0 == 0))
            Quad(batch, f, {s0, d1, z0}, {s0, d0, z0}, {s0, d0, z1}, {s0, d1, z1}, shade, colour);
        if (!(f.miterEnd && s1 == f.length))
            Quad(batch, f, {s1, d0, z0}, {s1, d1, z0}, {s1, d1, z1}, {s1, d0, z1}, shade, colour);
        Quad(batch, f, {s0, d0, z1}, {s1, d0, z1}, {s1, d1, z1}, {s0, d1, z1}, top, colour);
        Quad(batch, f, {s0, d1, z0}, {s1, d1, z0}, {s1, d0, z0}, {s0, d0, z0}, shade, shade);
    }
    // An extruded cross-section: its outward-monotone upper profile gives closed
    // end caps without a polygon tessellator or assumptions about arena shape.
    static void Shell(Batch& batch, Frame const& f, std::vector<Point> const& profile, Colour colour)
    {
        for (std::size_t i = 1; i < profile.size(); ++i)
        {
            Point a = profile[i - 1], b = profile[i];
            bool rising = b.z > a.z + .01f;
            Colour face = Scale(colour, rising ? .77f : 1.24f);
            Quad(batch, f, {0, a.d, a.z}, {f.length, a.d, a.z},
                 {f.length, b.d, b.z}, {0, b.d, b.z}, Scale(face, .83f), face);
            if (b.d > a.d && (a.z > 0 || b.z > 0))
            {
                if (!f.miterStart)
                    Quad(batch, f, {0, a.d, 0}, {0, b.d, 0}, {0, b.d, b.z}, {0, a.d, a.z},
                         Scale(colour, .64f), Scale(colour, .91f));
                if (!f.miterEnd)
                    Quad(batch, f, {f.length, b.d, 0}, {f.length, a.d, 0},
                         {f.length, a.d, a.z}, {f.length, b.d, b.z},
                         Scale(colour, .64f), Scale(colour, .91f));
            }
        }
    }
    static void Beam(Batch& batch, Frame const& f, float s, float halfWidth,
                     float d0, float z0, float d1, float z1, float thickness, Colour colour)
    {
        float dd = d1 - d0, dz = z1 - z0, inverse = thickness / std::hypot(dd, dz);
        float nd = -dz * inverse, nz = dd * inverse;
        float s0 = std::max(0.f, s - halfWidth), s1 = std::min(f.length, s + halfWidth);
        if (s0 >= s1)
            return;
        Point p[] = {{0, d0 - nd, z0 - nz}, {0, d1 - nd, z1 - nz}, {0, d1 + nd, z1 + nz}, {0, d0 + nd, z0 + nz}};
        for (int i = 0; i < 4; ++i)
        {
            Point a = p[i], b = p[(i + 1) % 4];
            Quad(batch, f, {s0, a.d, a.z}, {s1, a.d, a.z}, {s1, b.d, b.z}, {s0, b.d, b.z},
                 Scale(colour, .72f), colour);
        }
        Quad(batch, f, {s0, p[0].d, p[0].z}, {s0, p[1].d, p[1].z},
             {s0, p[2].d, p[2].z}, {s0, p[3].d, p[3].z}, colour, Scale(colour, .7f));
        Quad(batch, f, {s1, p[3].d, p[3].z}, {s1, p[2].d, p[2].z},
             {s1, p[1].d, p[1].z}, {s1, p[0].d, p[0].z}, colour, Scale(colour, .7f));
    }
    // Feather the fixture lights in world space. A second, stretched lobe
    // below z=0 projects the highlights onto glass without a second scene pass.
    static void Glare(Batch& batch, Frame const& f, float s, float d, float z,
                      float width, float height, float alpha, bool diffuse = false)
    {
        // Interpolating colour as well as alpha gives a quadratic edge to
        // additive glows. Red falls off first, leaving cyan around the core.
        Colour const tint = diffuse ? Colour{.17f, .84f, .91f, alpha} : Colour{.68f, .98f, 1.f, alpha};
        Vertex const center = f.Make({s, d, z}, tint);
        Colour const clear = {.012f, .30f, .39f, 0};
        static constexpr float ring[][2] = {{1, 0}, {.71f, .71f}, {0, 1}, {-.71f, .71f},
                                            {-1, 0}, {-.71f, -.71f}, {0, -1}, {.71f, -.71f}};
        Vertex last = f.Make({s + width, d, z}, clear);
        for (int i = 1; i <= 8; ++i)
        {
            auto const& p = ring[i % 8];
            Vertex next = f.Make({s + width * p[0], d, z + height * p[1]}, clear);
            batch.vertices.insert(batch.vertices.end(), {center, last, next});
            last = next;
        }
    }

    static void Lamp(Mesh& mesh, Frame const& f, float center, float halfWidth,
                     float depth, float height, float halfHeight, float gain)
    {
        float const left = std::max(0.f, center - halfWidth);
        float const right = std::min(f.length, center + halfWidth);
        if (left >= right)
            return;
        Colour const lens = Scale({.33f, .435f, .49f, 1}, gain);
        Quad(mesh.lamps, f, {left, depth, height - halfHeight}, {right, depth, height - halfHeight},
             {right, depth, height + halfHeight}, {left, depth, height + halfHeight}, lens, lens);
    }

    static void Light(Mesh& mesh, Frame const& f, float s0, float s1,
                      float depth, float height, float thickness, Colour colour, float halo)
    {
        s0 = std::max(0.f, s0);
        s1 = std::min(f.length, s1);
        if (s0 >= s1)
            return;
        Quad(mesh.lights, f, {s0, depth, height - thickness}, {s1, depth, height - thickness},
             {s1, depth, height + thickness}, {s0, depth, height + thickness}, colour, colour);
        if (halo <= 0)
            return;
        // Feather both axes. A constant-alpha rectangle here looked like
        // duplicate lamp outlines when inspected at high resolution.
        float radius = thickness * 5;
        float along[] = {std::max(0.f, s0 - radius), s0, s1, std::min(f.length, s1 + radius)};
        float heights[] = {height - radius, height - thickness, height + thickness, height + radius};
        float weights[] = {0, 1, 1, 0};
        for (int row = 0; row < 3; ++row)
            for (int column = 0; column < 3; ++column)
            {
                if (along[column] >= along[column + 1])
                    continue;
                auto corner = [&](int x, int y)
                {
                    Colour soft = colour;
                    soft.a = halo * weights[x] * weights[y];
                    return f.Make({along[x], depth - .015f, heights[y]}, soft);
                };
                Vertex a = corner(column, row), b = corner(column + 1, row);
                Vertex c = corner(column + 1, row + 1), d = corner(column, row + 1);
                mesh.halos.vertices.insert(mesh.halos.vertices.end(), {a, b, c, a, c, d});
            }
    }
    static void Terrace(std::vector<Point>& profile, float startDepth, float startHeight,
                        float tread, float rise, int rows)
    {
        profile.push_back({0, startDepth, startHeight});
        for (int row = 0; row < rows; ++row)
        {
            float d = startDepth + row * tread, z = startHeight + row * rise;
            // Small chamfers keep the silhouette architectural rather than serrated.
            profile.push_back({0, d + .12f, z + rise * .9f});
            profile.push_back({0, d + tread - .10f, z + rise * .9f});
            profile.push_back({0, d + tread, z + rise});
        }
    }
    static void Build(Mesh& mesh, float x, float y, float tx, float ty, float ox, float oy,
                      float length, float r, float g, float b, bool miterStart, bool miterEnd)
    {
        Frame f = {x, y, tx, ty, ox, oy, length, miterStart, miterEnd};
        Frame details = {x, y, tx, ty, ox, oy, length, false, false};
        // These are visible material midtones, not emissive edge colours. The
        // shader shades the solid mass, while this baked face gradient remains
        // readable on the compatibility renderer as well.
        Colour graphite = {.020f + .007f * r, .055f + .009f * g, .073f + .011f * b, 1};
        Colour steel = {.074f + .009f * r, .171f + .010f * g, .205f + .014f * b, 1};
        Colour cyan = {.13f + .035f * r, .60f + .11f * g, .65f + .08f * b, 1};
        Colour dim = {.012f, .14f + .06f * g, .22f + .07f * b, 1};
        std::size_t bays = static_cast<std::size_t>(std::min(130.f, std::ceil(length / 14.f) + 2));
        mesh.atmosphere.vertices.reserve(18);
        mesh.structure.vertices.reserve(1536 + 248 * bays);
        mesh.lights.vertices.reserve(42 + 60 * bays);
        mesh.lamps.vertices.reserve(18 * bays);
        mesh.lensGlow.vertices.reserve(24 * bays);
        mesh.halos.vertices.reserve(162 + 252 * bays);
        mesh.sheen.vertices.reserve(48 + 126 * bays);

        // Alpha zero identifies the sky in the opaque pass. The vertex
        // gradient also works when the material shader is unavailable.
        Colour const horizon = {.052f, .14f, .17f, 0};
        Quad(mesh.atmosphere, f, {0, 39.f, 0}, {length, 39.f, 0}, {length, 39.f, 31.f}, {0, 39.f, 31.f},
             {.006f, .028f, .052f, 0}, horizon);
        Quad(mesh.atmosphere, f, {0, 39.f, 31.f}, {length, 39.f, 31.f}, {length, 39.f, 165.f}, {0, 39.f, 165.f},
             horizon, {.002f, .009f, .020f, 0});
        // A low camera looking diagonally across the arena can see past
        // the old top edge. Continue the sky without stretching the gradient.
        Colour const sky = {.002f, .009f, .020f, 0};
        Quad(mesh.atmosphere, f, {0, 39.f, 165.f}, {length, 39.f, 165.f},
             {length, 39.f, 4096.f}, {0, 39.f, 4096.f}, sky, sky);

        // At racing resolution the terrace steps and roof trusses project to
        // fractions of a pixel. Keep the three raked tiers, their rails and
        // floodlights, with baked face gradients instead of individual seats.
        if (sr_fastRender)
        {
            auto face = [&](float d, float z, float endDepth, float endZ, Colour a, Colour b)
            {
                Quad(mesh.structure, f, {0, d, z}, {length, d, z}, {length, endDepth, endZ}, {0, endDepth, endZ}, a, b);
            };
            float const depth[] = {3.1f, 13.3f, 24.3f, 28.6f};
            float const height[] = {3.95f, 9.65f, 17.05f, 26.9f};
            face(depth[0], 0, depth[0], height[0], Scale(graphite, .25f), steel);
            for (int tier = 0; tier < 4; ++tier)
            {
                float const d = depth[tier], z = height[tier];
                if (tier < 3)
                {
                    face(d, z, depth[tier+1], height[tier+1] - 1.f, Scale(graphite, .2f), graphite);
                    face(depth[tier+1], height[tier+1] - 1.f, depth[tier+1], height[tier+1], steel, graphite);
                }
                Light(mesh, f, 0, length, d - .06f, z, .34f, Scale(cyan, .62f), .22f);
                Colour const clear = {cyan.r, cyan.g, cyan.b, 0}, reflection = {cyan.r, cyan.g, cyan.b, .13f};
                Quad(mesh.sheen, f, {0, d, -z - 1}, {length, d, -z - 1}, {length, d, -z}, {0, d, -z}, clear, reflection);
                Quad(mesh.sheen, f, {0, d, -z}, {length, d, -z}, {length, d, -z + 1}, {0, d, -z + 1}, reflection, clear);
            }
            face(28.6f, 26.9f, 37.f, 27.85f, graphite, steel);
            float const spacing = 28.f * std::max(1.f, std::ceil(length / (28.f * 64.f)));
            double const origin = double(x) * tx + double(y) * ty;
            double const first = std::ceil((origin - 3.) / spacing) * spacing - origin;
            for (double station = first; station < double(length) + 3.; station += spacing)
            {
                float const s = float(station);
                Lamp(mesh, details, s, 3.f, 28.4f, 26.65f, .32f, 1.f);
                Glare(mesh.halos, details, s, 28.3f, 26.65f, 12.f, 16.f, .17f);
                Glare(mesh.sheen, details, s, 28.3f, -26.65f, 9.f, 18.f, .066f);
                Lamp(mesh, details, s, 1.6f, 3.f, 3.6f, .15f, .78f);
            }
            return;
        }

        std::vector<Point> bowl = {{0, 3.15f, 0}, {0, 3.15f, 3.45f}, {0, 5.f, 3.45f}};
        Terrace(bowl, 5.f, 3.45f, 1.35f, .94f, 6);
        bowl.push_back({0, 15.9f, 9.09f});
        Terrace(bowl, 16.f, 9.65f, 1.35f, 1.14f, 6);
        bowl.push_back({0, 26.9f, 16.49f});
        Terrace(bowl, 27.f, 17.1f, 1.4f, 1.14f, 5);
        bowl.push_back({0, 34.2f, 25.25f});
        bowl.push_back({0, 35.5f, 25.55f});
        bowl.push_back({0, 36.2f, 24.9f});
        bowl.push_back({0, 37.f, 0});
        bowl.push_back(bowl.front());
        Shell(mesh.structure, f, bowl, graphite);

        // Recessed walkways, with only the edge rail exposed to the playing field.
        float railDepth[] = {3.09f, 13.30f, 24.30f};
        float railHeight[] = {3.95f, 9.65f, 17.05f};
        for (int tier = 0; tier < 3; ++tier)
        {
            float d = railDepth[tier], z = railHeight[tier];
            // A solid fascia and recessed soffit give each tier a readable
            // thickness below its rail, instead of a luminous floating outline.
            Box(mesh.structure, f, 0, length, d + .08f, d + 1.10f, z - .64f, z + .10f, Scale(graphite, .91f));
            Box(mesh.structure, f, 0, length, d + .04f, d + .40f, z - .15f, z + .15f, steel);
            Light(mesh, f, 0, length, d, z, .13f, Scale(cyan, tier == 0 ? .76f : .42f), .12f);
            Light(mesh, f, 0, length, d + .02f, z - .19f, .012f, dim, 0);
            Colour glint = cyan, clear = cyan;
            glint.a = .15f / (1 + tier);
            clear.a = 0;
            float const radius = .75f + .53f * tier;
            Quad(mesh.sheen, f, {0, d, -z - radius}, {length, d, -z - radius},
                 {length, d, -z}, {0, d, -z}, clear, glint);
            Quad(mesh.sheen, f, {0, d, -z}, {length, d, -z},
                 {length, d, -z + radius}, {0, d, -z + radius}, glint, clear);
        }

        // The lamps scatter into the air just above the boundary. The same
        // cool gradient is visible in the glass beneath the reflected tiers.
        Colour const clearMist = {.085f, .35f, .41f, 0};
        Colour const mist = {clearMist.r, clearMist.g, clearMist.b, .14f};
        Quad(mesh.halos, f, {0, 2.9f, 0}, {length, 2.9f, 0}, {length, 2.9f, 12}, {0, 2.9f, 12}, mist, clearMist);
        Quad(mesh.sheen, f, {0, 2.9f, -32}, {length, 2.9f, -32}, {length, 2.9f, 0}, {0, 2.9f, 0}, clearMist, mist);

        // A thin swept canopy breaks the skyline without enclosing the arena.
        std::vector<Point> canopy = {{0, 28.65f, 26.9f}, {0, 28.8f, 27.3f}, {0, 36.8f, 27.85f}, {0, 38.4f, 27.55f}, {0, 38.4f, 27.20f}, {0, 35.f, 27.4f}, {0, 29.f, 26.9f}, {0, 28.65f, 26.9f}};
        // Only the canopy skin is extruded: its underside must stay open above
        // the tiers rather than acquire the bowl's ground-reaching end caps.
        for (std::size_t i = 1; i < canopy.size(); ++i)
        {
            Point a = canopy[i - 1], c = canopy[i];
            Quad(mesh.structure, f, {0, a.d, a.z}, {length, a.d, a.z}, {length, c.d, c.z}, {0, c.d, c.z},
                 Scale(steel, .62f), Scale(steel, .9f));
        }
        Box(mesh.structure, f, 0, length, 28.63f, 29.25f, 26.40f, 27.25f, Scale(steel, .90f));
        Light(mesh, f, 0, length, 28.62f, 27.04f, .16f, {.28f, .46f, .50f, 1}, .065f);

        // Keep the continuous roof trim below the brightness of the lamps.
        constexpr float crown = 33.5f;
        Light(mesh, f, 0, length, 28.44f, crown, .16f, {.34f, .51f, .56f, 1}, .075f);

        // Station spacing is fixed on ordinary maps and grows only for extreme
        // custom segments, bounding mesh size even with kilometre-long rims.
        float stride = 14.f * std::max(1.f, std::ceil(length / (14.f * 128.f)));
        float origin = x * tx + y * ty;
        // Cantilevered floodlights break up the flat roof line. Anchor them
        // to world coordinates so subdividing a long rim keeps their spacing.
        float const span = 4 * stride;
        double const tower = std::ceil((double(origin) - 3.) / span) * span - origin;
        for (double station = tower; station < double(length) + 3.; station += span)
        {
            float const s = float(station);
            float const top = crown + .25f;
            Beam(mesh.structure, details, s, .54f, 36.f, 26.f, 30.f, top, .48f, graphite);
            for (float side : {-1.f, 1.f})
            {
                float const rib = s + side * 1.22f;
                Beam(mesh.structure, details, rib, .18f, 36.f, 26.f, 30.f, top, .82f, steel);
                if (rib >= .1f && rib <= length - .1f)
                    Quad(mesh.lights, details, {rib - .09f, 35.f, 26.f}, {rib + .09f, 35.f, 26.f},
                         {rib + .09f, 29.f, top}, {rib - .09f, 29.f, top}, Scale(cyan, .2f), cyan);
            }
            Box(mesh.structure, details, s - 2.4f, s + 2.4f, 28.5f, 31.f, top - .95f, top, graphite);
            Light(mesh, details, s - 1.8f, s + 1.8f, 28.40f, top - .62f, .12f, cyan, .12f);
        }
        double first = std::ceil((double(origin) - 2.45) / stride) * stride - origin;
        for (double station = first; station < double(length) + 2.45; station += stride)
        {
            float s = float(station);
            Box(mesh.structure, details, s - .32f, s + .32f, 3.035f, 4.2f, .05f, 4.1f, steel);
            Box(mesh.structure, details, s - .20f, s + .20f, 14.2f, 15.4f, .3f, 10.7f, graphite);
            // Support the canopy at its rear instead of running bright diagonal
            // ribs across the entire bowl and its floor reflection.
            Beam(mesh.structure, details, s, .23f, 30.8f, 23.9f, 34.0f, 27.25f, .16f, graphite);
            Box(mesh.structure, details, s - .25f, s + .25f, 33.8f, 35.f, 22.5f, 27.4f, graphite);
            Light(mesh, details, s - .32f, s + .32f, 3.015f, 1.55f, .055f, Scale(cyan, .72f), 0);

            // Alternate the high and low banks. Keep the canopy lamps
            // between the towers, with a dark interval on either side.
            double const bay = std::round((origin + station) / stride);
            float const gain = .92f + .08f * std::cos(float(bay) * 1.72f);
            // A split rim can clip a lamp in two. Only one half owns its glow.
            bool const ownsGlow = (s >= 0 || miterStart) && (s < length || miterEnd);
            if (std::fmod(bay, 2.) != 0)
            {
                Box(mesh.structure, details, s - 2.45f, s + 2.45f, 28.50f, 30.f, crown - 1.58f, crown + 1.58f, graphite);
                for (float offset : {-1.54f, 0.f, 1.54f})
                    Lamp(mesh, details, s + offset, .68f, 28.39f, crown, 1.02f, gain);
                if (ownsGlow)
                {
                    Glare(mesh.halos, details, s, 28.32f, crown, 17.f, 21.f, .039f * gain, true);
                    Glare(mesh.lensGlow, details, s, 28.32f, crown, 8.8f, 11.f, .17f * gain);
                    // Shallow banks of haze pick out alternate sections of
                    // the seating, just behind the lower fascia.
                    Glare(mesh.halos, details, s, 4.5f, 10.6f, 12.f, 10.f, .035f * gain, true);
                    // With mirrors off, scatter the light over the deck
                    // without drawing a bright copy through a rider's trail.
                    Glare(mesh.sheen, details, s, 28.32f, -crown, 15.f, 27.f, .063f * gain, true);
                    // Let long, irregular pools of skylight cross the nearer
                    // panes. Their position stays tied to the lamp bank.
                    float const scatter = .5f + .5f * std::cos(float(bay) * 2.43f);
                    Glare(mesh.sheen, details, s, 28.42f, -52.f, 8.f, 46.f, .053f * gain);
                    Glare(mesh.sheen, details, s, 28.42f, -94.f - 49.f * scatter,
                          14.f + 28.f * scatter, 75.f + 46.f * scatter, .014f + .056f * scatter, true);
                }
            }
            else
            {
                Box(mesh.structure, details, s - 2.1f, s + 2.1f, 3.02f, 3.25f, 4.9f, 5.6f, graphite);
                Lamp(mesh, details, s, 1.75f, 2.995f, 5.25f, .18f, .78f * gain);
                if (ownsGlow)
                {
                    Glare(mesh.halos, details, s, 2.98f, 5.25f, 8.f, 7.f, .032f * gain, true);
                    Glare(mesh.lensGlow, details, s, 2.98f, 5.25f, 4.5f, 2.4f, .087f * gain);
                    Glare(mesh.sheen, details, s, 2.98f, -5.25f, 6.f, 11.f, .085f * gain);
                }
            }
            Light(mesh, details, s - .19f, s + .19f, 14.16f, 7.4f, .72f, Scale(cyan, .46f), .035f);
            if (s >= 0 && s < length)
                Quad(mesh.lights, details, {s - .025f, 30.79f, 23.9f}, {s + .025f, 30.79f, 23.9f},
                     {s + .025f, 33.99f, 27.2f}, {s - .025f, 33.99f, 27.2f}, Scale(dim, .65f), Scale(dim, .25f));
        }

        // Sparse aisle markers give the dark seating scale. They follow a quiet,
        // repeated arrangement and sit above the actual terrace surfaces.
        float tierDepth[] = {5.f, 16.f, 27.f};
        float tierHeight[] = {3.45f, 9.65f, 17.1f};
        float rise[] = {.94f, 1.14f, 1.14f};
        for (int tier = 0; tier < 3; ++tier)
            for (int row = 1; row < 5; row += 2)
            {
                float tread = tier == 2 ? 1.4f : 1.35f;
                float d = tierDepth[tier] + row * tread + .10f;
                float z = tierHeight[tier] + (row + .9f) * rise[tier] + .035f;
                float offset = (tier + row) % 2 ? stride * .5f : 0;
                bool const amber = tier == 1;
                float const spacing = amber ? span : 2 * stride;
                double start = std::ceil((double(origin) - offset - .14) / spacing) * spacing + offset - origin;
                for (double station = start; station < double(length) + .14; station += spacing)
                    Light(mesh, details, float(station) - .14f, float(station) + .14f, d, z, .083f,
                          amber ? Colour{.94f, .49f, .19f, 1} : Scale(cyan, .68f), 0);
            }
    }

#ifdef HAVE_GLEW
    // A small opaque material pass gives the retained stadium actual face and
    // metal response. Fixtures and halos are still drawn independently, so a
    // diffuse roof cannot accidentally become an enormous glowing light source.
    class StructureMaterial
    {
        struct Bindings
        {
            GLint frame = -1, origin = -1, spacing = -1, reflected = -1;
        };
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
            if (Program())
                glDeleteProgram(Program());
            Program() = 0;
            Failed() = false;
            Uniforms() = Bindings();
        }
        static GLuint Compile(GLenum type, char const* source)
        {
            GLuint shader = glCreateShader(type);
            glShaderSource(shader, 1, &source, NULL);
            glCompileShader(shader);
            GLint success = GL_FALSE;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
            if (!success)
            {
                char message[1024] = "";
                glGetShaderInfoLog(shader, sizeof(message) - 1, NULL, message);
                con << "Stadium material: " << message << "\n";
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
                "uniform vec4 arenaFrame;\n"
                "uniform vec2 arenaOrigin;\n"
                "uniform bool reflected;\n"
                "varying vec3 viewPosition;\n"
                "varying vec3 architecturalPosition;\n"
                "varying vec3 alongView, outwardView, upView;\n"
                "varying vec3 keyView, fillView;\n"
                "varying vec4 materialColour;\n"
                "void main() {\n"
                "    vec4 position=gl_ModelViewMatrix*gl_Vertex;\n"
                "    viewPosition=position.xyz;\n"
                "    architecturalPosition=vec3(dot(gl_Vertex.xy,arenaFrame.xy),dot(gl_Vertex.xy-arenaOrigin,arenaFrame.zw),gl_Vertex.z);\n"
                "    alongView=(gl_ModelViewMatrix*vec4(arenaFrame.xy,0.0,0.0)).xyz;\n"
                "    outwardView=(gl_ModelViewMatrix*vec4(arenaFrame.zw,0.0,0.0)).xyz;\n"
                "    upView=(gl_ModelViewMatrix*vec4(0.0,0.0,1.0,0.0)).xyz;\n"
                "    keyView=normalize((gl_ModelViewMatrix*vec4(0.36,-0.48,0.80,0.0)).xyz);\n"
                "    fillView=normalize(-outwardView+upView*0.45);\n"
                "    materialColour=gl_Color;\n"
                // The four vertical sky strips leave the zenith open in a
                // steep floor reflection. Join their top edges above the eye.
                "    gl_Position=ftransform();\n"
                "    if (reflected && gl_Color.a<0.5 && gl_Vertex.z==4096.0 && gl_ProjectionMatrix[2].w==-1.0) {\n"
                "        position=vec4(upView*gl_Vertex.z,1.0);\n"
                "        gl_Position=gl_ProjectionMatrix*position;\n"
                "    }\n"
                // The sky follows the direction of the view ray, independent
                // of the camera's position and of which rim segment owns it.
                "    if(gl_Color.a<0.5) architecturalPosition=vec3(\n"
                "        dot(position.xyz,normalize(gl_ModelViewMatrix[0].xyz)),\n"
                "        dot(position.xyz,normalize(gl_ModelViewMatrix[1].xyz)),\n"
                "        dot(position.xyz,normalize(gl_ModelViewMatrix[2].xyz)));\n"
                "    gl_ClipVertex=position;\n"
                "}\n";
            char const* fragment =
                "#version 120\n"
                "uniform float fixtureSpacing;\n"
                "varying vec3 viewPosition;\n"
                "varying vec3 architecturalPosition;\n"
                "varying vec3 alongView, outwardView, upView;\n"
                "varying vec3 keyView, fillView;\n"
                "varying vec4 materialColour;\n"
                "float seam(float coordinate,float halfWidth) {\n"
                "    float distance=abs(fract(coordinate+0.5)-0.5);\n"
                "    float footprint=max(fwidth(coordinate),0.00001);\n"
                "    return (1.0-smoothstep(halfWidth,halfWidth+footprint,distance))*halfWidth/(halfWidth+footprint);\n"
                "}\n"
                "float lamp(vec3 source,vec3 n,float reach) {\n"
                "    vec3 local=source-architecturalPosition;\n"
                "    float distance2=dot(local,local);\n"
                "    vec3 delta=alongView*local.x+outwardView*local.y+upView*local.z;\n"
                "    float diffuse=max(dot(n,normalize(delta)),0.0);\n"
                "    return diffuse/(1.0+distance2/(reach*reach))*(1.0-smoothstep(reach*1.4,reach*2.8,sqrt(distance2)));\n"
                "}\n"
                "float seatHash(vec2 p) {\n"
                "    vec3 q=fract(vec3(p.xyx)*0.1031);\n"
                "    q+=dot(q,q.yzx+33.33);\n"
                "    return fract((q.x+q.y)*q.z);\n"
                "}\n"
                "float cloud(vec2 p) {\n"
                "    vec2 i=floor(p), t=fract(p);\n"
                "    t=t*t*(3.0-2.0*t);\n"
                "    return mix(mix(seatHash(i),seatHash(i+vec2(1,0)),t.x),\n"
                "               mix(seatHash(i+vec2(0,1)),seatHash(i+vec2(1)),t.x),t.y);\n"
                "}\n"
                "vec3 overcast(vec3 ray) {\n"
                // Above this elevation haze is zero, including in the mirror.
                "    vec3 highSky=vec3(0.02,0.04,0.055)*smoothstep(0.2,0.8,ray.z);\n"
                "    if (ray.z>=0.62) return highSky;\n"
                "    vec2 p=ray.xy*(1.75/max(0.08,0.16+ray.z));\n"
                "    mat2 twist=mat2(1.74,1.13,-1.13,1.74);\n"
                "    float bank=0.53*cloud(p);\n"
                "    p=twist*p+bank; bank+=0.26*cloud(p);\n"
                "    p=twist*p; bank+=0.14*cloud(p)+0.07*cloud(twist*p);\n"
                "    float edge=bank+0.76*ray.z;\n"
                "    float haze=1.0-smoothstep(0.04,0.62,ray.z);\n"
                "    float rim=smoothstep(0.55,0.60,edge)*(1.0-smoothstep(0.60,0.74,edge));\n"
                "    vec3 sky=mix(vec3(0.012,0.036,0.055),vec3(0.08,0.18,0.20),bank*bank);\n"
                "    sky+=vec3(0.08,0.13,0.15)*(0.56*rim+0.50*smoothstep(0.56,0.66,edge));\n"
                "    return sky*haze+highSky;\n"
                "}\n"
                "void main() {\n"
                "    if (materialColour.a<0.5) {\n"
                "        gl_FragColor=vec4(overcast(normalize(architecturalPosition)),1.0);\n"
                "        return;\n"
                "    }\n"
                // Derivative normals retain the actual flat architectural faces
                // without duplicating the cached mesh or uploading normal arrays.
                "    vec3 n=normalize(cross(dFdx(viewPosition),dFdy(viewPosition)));\n"
                "    vec3 eye=normalize(-viewPosition);\n"
                "    if (dot(n,eye)<0.0) n=-n;\n"
                "    vec3 key=normalize(keyView), fill=normalize(fillView);\n"
                "    float vertical=1.0-abs(dot(n,normalize(upView)));\n"
                "    float metal=smoothstep(0.060,0.16,materialColour.g);\n"
                "    float panel=seam(architecturalPosition.x/3.5,0.004);\n"
                "    panel+=seam(architecturalPosition.z/2.4,0.005)*vertical*0.4;\n"
                "    float finish=1.0-0.15*panel;\n"
                "    float grainPhase=architecturalPosition.x*240.0+architecturalPosition.z*39.0;\n"
                "    finish+=sin(grainPhase)*(1.0-smoothstep(0.65,3.0,fwidth(grainPhase)))*0.018*metal;\n"
                "    float light=0.59+0.66*max(dot(n,key),0.0)+0.37*max(dot(n,fill),0.0);\n"
                "    vec3 body=materialColour.rgb*light*finish;\n"
                "    float keyGloss=pow(max(dot(n,normalize(eye+key)),0.0),mix(12.0,38.0,metal));\n"
                "    float fillGloss=pow(max(dot(n,normalize(eye+fill)),0.0),9.0);\n"
                "    float fresnel=pow(1.0-max(dot(n,eye),0.0),4.0);\n"
                "    body+=vec3(0.50,0.74,0.94)*keyGloss*(0.018+0.11*metal);\n"
                "    body+=vec3(0.12,0.39,0.57)*fillGloss*(0.012+0.050*metal+0.025*fresnel);\n"
                // The light pools coincide with existing lower and canopy lamps.
                // They expose recess depth without introducing extra neon objects.
                "    float pair=architecturalPosition.x/(2.0*fixtureSpacing);\n"
                "    float lowerX=floor(pair+0.5)*2.0*fixtureSpacing;\n"
                "    float upperX=(floor(pair)*2.0+1.0)*fixtureSpacing;\n"
                "    float lower=lamp(vec3(lowerX,2.995,5.25),n,5.0);\n"
                "    float upper=lamp(vec3(upperX,28.39,33.5),n,8.0);\n"
                "    body+=vec3(0.074,0.22,0.27)*(lower+upper)*mix(0.65,1.0,metal);\n"
                "    vec2 local=architecturalPosition.yz;\n"
                "    float rail=exp(-dot(local-vec2(3.09,3.95),local-vec2(3.09,3.95))*0.45);\n"
                "    rail+=exp(-dot(local-vec2(13.30,9.65),local-vec2(13.30,9.65))*0.45);\n"
                "    rail+=exp(-dot(local-vec2(24.30,17.05),local-vec2(24.30,17.05))*0.45);\n"
                "    body+=vec3(0.014,0.059,0.071)*rail;\n"
                // Fine, non-emissive seating texture gives the stands scale.
                // It converges to an average below pixel size instead of
                // becoming a flickering field of point lights.
                "    float d=architecturalPosition.y;\n"
                "    float seating=(step(5.2,d)-step(12.8,d))+(step(16.2,d)-step(23.8,d))+(step(27.2,d)-step(33.8,d));\n"
                "    seating*=step(3.4,architecturalPosition.z)*(1.0-step(24.8,architecturalPosition.z));\n"
                "    vec2 seats=vec2(architecturalPosition.x*2.4,architecturalPosition.z*2.6);\n"
                "    float footprint=max(length(fwidth(seats)),0.001);\n"
                "    float resolved=1.0-smoothstep(0.5,1.4,footprint);\n"
                "    float grain=0.075;\n"
                "    if (seating*resolved>0.0) {\n"
                "        vec2 seat=floor(seats);\n"
                "        float population=seatHash(seat);\n"
                "        vec2 offset=vec2(seatHash(seat+vec2(7.0,3.0)),seatHash(seat+vec2(2.0,9.0)))-0.5;\n"
                "        vec2 cell=fract(seats)-vec2(0.5,0.42)-offset*0.28;\n"
                "        vec2 head=(cell-vec2(0.0,0.16))*vec2(7.5,8.0);\n"
                "        vec2 shoulders=(cell+vec2(0.0,0.10))*vec2(3.9,5.0);\n"
                "        float shape=exp(-dot(head,head))*0.7+exp(-dot(shoulders,shoulders))*0.55;\n"
                "        grain=mix(0.075,shape*(0.25+0.75*population),resolved);\n"
                "    }\n"
                "    float aisle=abs(fract(architecturalPosition.x/fixtureSpacing+0.5)-0.5);\n"
                "    grain*=smoothstep(0.015,0.045,aisle);\n"
                "    body=mix(body,body*0.45+vec3(0.19,0.38,0.43)*grain,seating);\n"
                // Widen the pool down the raked stands. Light the horizontal
                // treads most strongly, leaving the risers in shadow.
                "    float reach=clamp((33.5-architecturalPosition.z)/31.5,0.0,1.0);\n"
                "    float shaft=(architecturalPosition.x-upperX)/(2.8+7.2*reach);\n"
                "    float wash=(1.0-reach)*exp(-shaft*shaft*1.45);\n"
                "    wash*=1.0-smoothstep(26.89,28.0,architecturalPosition.z);\n"
                "    body+=vec3(0.085,0.21,0.23)*wash*(1.0-0.53*vertical)*(0.45+2.0*grain);\n"
                "    float haze=smoothstep(36.0,215.0,length(viewPosition));\n"
                "    body=mix(body,vec3(0.021,0.090,0.119),0.34*haze);\n"
                "    gl_FragColor=vec4(min(body,vec3(0.65)),materialColour.a);\n"
                "}\n";
            GLuint vs = Compile(GL_VERTEX_SHADER, vertex), fs = Compile(GL_FRAGMENT_SHADER, fragment);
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
                    char message[1024] = "";
                    glGetProgramInfoLog(Program(), sizeof(message) - 1, NULL, message);
                    con << "Stadium material link: " << message << "\n";
                    glDeleteProgram(Program());
                    Program() = 0;
                }
                else
                {
                    Uniforms().frame = glGetUniformLocation(Program(), "arenaFrame");
                    Uniforms().origin = glGetUniformLocation(Program(), "arenaOrigin");
                    Uniforms().spacing = glGetUniformLocation(Program(), "fixtureSpacing");
                    Uniforms().reflected = glGetUniformLocation(Program(), "reflected");
                }
            }
            if (vs)
                glDeleteShader(vs);
            if (fs)
                glDeleteShader(fs);
            if (!Program())
            {
                Failed() = true;
                con << "Stadium material: using compatibility shading.\n";
            }
            return Program() != 0;
        }

    public:
        static bool Use(float x, float y, float tx, float ty, float ox, float oy, float spacing, bool reflected)
        {
            if (!Prepare())
                return false;
            glUseProgram(Program());
            glUniform4f(Uniforms().frame, tx, ty, ox, oy);
            glUniform2f(Uniforms().origin, x, y);
            glUniform1f(Uniforms().spacing, spacing);
            glUniform1i(Uniforms().reflected, reflected);
            return true;
        }
    };
#endif

    // Architectural colours remain usable without shaders. The caller's GL
    // state is restored after structure, fixtures, and optical halos are drawn.
    class State
    {
    public:
        State()
        {
            glGetIntegerv(GL_MATRIX_MODE, &matrixMode_);
            glMatrixMode(GL_MODELVIEW);
            glPushMatrix();
            // This is scenery outside the collision rim. Compress its vertical
            // profile into a low stadium; the playing plane and camera stay put.
            glScalef(1.f, 1.f, .58f);
            glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT |
                         GL_DEPTH_BUFFER_BIT | GL_POLYGON_BIT | GL_LIGHTING_BIT | GL_TEXTURE_BIT);
            glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
#ifdef HAVE_GLEW
            shaders_ = GLEW_VERSION_2_0;
            buffers_ = GLEW_VERSION_1_5;
            multitexture_ = GLEW_VERSION_1_3;
            if (shaders_)
            {
                glGetIntegerv(GL_CURRENT_PROGRAM, &program_);
                glUseProgram(0);
            }
            if (buffers_)
            {
                glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer_);
                glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elementBuffer_);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
            }
            if (multitexture_)
            {
                glGetIntegerv(GL_ACTIVE_TEXTURE, &texture_);
                glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &clientTexture_);
                GLint units = 1;
                glGetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
                for (GLint i = 0; i < units; ++i)
                {
                    glActiveTexture(GL_TEXTURE0 + i);
                    glClientActiveTexture(GL_TEXTURE0 + i);
                    DisableTexture();
                    glDisable(GL_TEXTURE_3D);
                    glDisable(GL_TEXTURE_CUBE_MAP);
                }
                glActiveTexture(GL_TEXTURE0);
                glClientActiveTexture(GL_TEXTURE0);
            }
            else
#endif
                DisableTexture();
            glDisable(GL_LIGHTING);
            glDisable(GL_ALPHA_TEST);
            glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);
            glDisable(GL_POLYGON_OFFSET_FILL);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glDepthMask(GL_TRUE);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            glShadeModel(GL_SMOOTH);
            glDisableClientState(GL_NORMAL_ARRAY);
            glDisableClientState(GL_INDEX_ARRAY);
            glDisableClientState(GL_EDGE_FLAG_ARRAY);
#ifdef HAVE_GLEW
            if (GLEW_VERSION_1_4)
            {
                glDisableClientState(GL_SECONDARY_COLOR_ARRAY);
                glDisableClientState(GL_FOG_COORD_ARRAY);
            }
#endif
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_COLOR_ARRAY);
        }
        ~State()
        {
            glPopClientAttrib();
            glPopAttrib();
            glMatrixMode(GL_MODELVIEW);
            glPopMatrix();
            glMatrixMode(matrixMode_);
#ifdef HAVE_GLEW
            if (buffers_)
            {
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, elementBuffer_);
                glBindBuffer(GL_ARRAY_BUFFER, arrayBuffer_);
            }
            if (shaders_)
                glUseProgram(program_);
            if (multitexture_)
            {
                glActiveTexture(texture_);
                glClientActiveTexture(clientTexture_);
            }
#endif
        }

    private:
        GLint matrixMode_ = GL_MODELVIEW;
        static void DisableTexture()
        {
            glDisable(GL_TEXTURE_1D);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_TEXTURE_GEN_S);
            glDisable(GL_TEXTURE_GEN_T);
            glDisable(GL_TEXTURE_GEN_R);
            glDisable(GL_TEXTURE_GEN_Q);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        }
#ifdef HAVE_GLEW
        GLint program_ = 0, arrayBuffer_ = 0, elementBuffer_ = 0, texture_ = GL_TEXTURE0, clientTexture_ = GL_TEXTURE0;
        bool shaders_ = false, buffers_ = false, multitexture_ = false;
#endif
    };
    static void Draw(Batch const& batch, gLegacyView const& view, bool buffered)
    {
        auto const& vertices = batch.vertices;
        if (vertices.empty())
            return;
        if (buffered)
        {
            // Coalesce neighbouring visible groups without reordering them.
            std::size_t first = 0;
            auto submit = [&](std::size_t end)
            {
                if (end > first)
                    gLegacyView::DrawTriangles(static_cast<GLsizei>(end - first), batch.indexOffset + first * sizeof(GLuint));
            };
            for (std::size_t i = 0; i < batch.groups.size(); ++i)
            {
                auto const& box = batch.groups[i];
                if (view.Outside(box.low, box.high))
                {
                    submit(i * Batch::groupSize);
                    first = (i + 1) * Batch::groupSize;
                }
            }
            submit(vertices.size());
            return;
        }
        glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &vertices.front().x);
        glColorPointer(4, GL_FLOAT, sizeof(Vertex), &vertices.front().r);
        gLegacyView::DrawTriangles(static_cast<GLsizei>(vertices.size()));
    }
};

void gArenaBackdrop::RenderSegment(eRimPass pass, float x1, float y1, float x2, float y2,
                                   float outwardX, float outwardY, float r, float g, float b,
                                   bool miterStart, bool miterEnd, float seconds)
{
    ArenaBackdropImplementation::RenderSegment(pass, x1, y1, x2, y2, outwardX, outwardY,
                                               r, g, b, miterStart, miterEnd, seconds);
}
#endif
