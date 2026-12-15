// Optional offscreen renderer test. GPL version 2 or later.
#include "rGL.h"
#include "rSDL.h"

#if !defined(DEDICATED) && defined(HAVE_GLEW) && SDL_VERSION_ATLEAST(2, 0, 0)
#include "ConfItemTempValue.h"
#include "MockConsole.h"
#include "doctest.h"
#include "eAdvWall.h"
#include "gArenaBackdrop.h"
#include "gLightcycleMaterial.h"
#include "gLightcycleEffects.h"
#include "gLightwallMaterial.h"
#include "gLegacyView.h"
#include "rBloom.h"
#include "rFixedFrame.h"
#include "rRender.h"
#include "rScreen.h"
#include "rViewport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace
{
struct BloomContext
{
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    bool video = false, initialized = false;
    int oldWidth = sr_screenWidth, oldHeight = sr_screenHeight;
    bool oldOutput = sr_glOut, oldDither = sr_dither;
    SDL_Window* oldWindow = sr_screen;
    int oldRenderHeight = sr_renderHeight;
    REAL oldAspect = currentScreensetting.aspect;

    void Open(int width = 384, int height = 256)
    {
        REQUIRE(SDL_InitSubSystem(SDL_INIT_VIDEO) == 0);
        video = true;
        window = SDL_CreateWindow("Bloom test", 0, 0, width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        REQUIRE(window);
        context = SDL_GL_CreateContext(window);
        REQUIRE(context);
        REQUIRE(glewInit() == GLEW_OK);
        REQUIRE(GLEW_VERSION_2_0);
        REQUIRE(GLEW_EXT_framebuffer_object);
        REQUIRE(renderer == nullptr);
        SDL_GL_GetDrawableSize(window, &sr_screenWidth, &sr_screenHeight);
        sr_glOut = true;
        sr_dither = false;
        sr_glRendererInit();
        initialized = true;
    }

    ~BloomContext()
    {
        if (initialized)
        {
            rCallbackBeforeScreenModeChange::Exec();
            sr_RendererCleanup();
        }
        sr_screen = oldWindow;
        sr_renderHeight = oldRenderHeight;
        currentScreensetting.aspect = oldAspect;
        sr_glOut = oldOutput;
        sr_screenWidth = oldWidth;
        sr_screenHeight = oldHeight;
        sr_dither = oldDither;
        if (context)
            SDL_GL_DeleteContext(context);
        if (window)
            SDL_DestroyWindow(window);
        if (video)
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
};

int Red(int x, int y)
{
    GLubyte rgba[4];
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return rgba[0];
}

// A smooth wash can vary in brightness. Repeated narrow peaks across
// the sheet create false rails. Measure the sharpest change of slope
// inside a column of RGBA pixels, excluding the actual edges.
int InteriorPeak(GLubyte const* pixels, int rows)
{
    int sharpest = 0;
    for (int row = 1; row < rows - 1; ++row)
    {
        int const i = 4 * row;
        sharpest = std::max(sharpest, std::abs(pixels[i - 4] - 2 * pixels[i] + pixels[i + 4]));
    }
    return sharpest;
}
}

TEST_CASE("Bloom cannot cross viewport edges and the vignette is local" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    ConfItemTempValue<bool> bloom("BLOOM");
    ConfItemTempValue<REAL> vignette("BLOOM_VIGNETTE");
    bloom.SetValue(true);
    vignette.SetValue(.8f);

    int const w = sr_screenWidth, h = sr_screenHeight;
    rViewport left(0, .5, .5, .5), right(.5, .5, .5, .5);
    int const y = 3 * h / 4;
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(w / 2 - 8, h / 2, 8, h / 2);
    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);

    // Both views share the window, but never a blur kernel.
    glViewport(2, 3, 17, 19);
    sr_Bloom(left);
    sr_Bloom(right);
    CHECK(Red(w / 2 - 2, y) > 0);
    CHECK(Red(w / 2, y) == 0);
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    CHECK(viewport[0] == 2);
    CHECK(viewport[1] == 3);
    CHECK(viewport[2] == 17);
    CHECK(viewport[3] == 19);
    CHECK(glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE);

    glDisable(GL_SCISSOR_TEST);
    glClearColor(.25f, .25f, .25f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    int const gray = Red(w / 2, y);
    sr_Bloom(right);
    CHECK(Red(w / 2, y) < gray);           // inner edge of the right view
    CHECK(Red(3 * w / 4, y) == gray);      // its centre
    CHECK(Red(w / 2 - 1, y) == gray);      // neighbouring view untouched
    CHECK(Red(3 * w / 4, h / 2 - 1) == gray);
    CHECK(glGetError() == GL_NO_ERROR);
}

#if SDL_VERSION_ATLEAST(2,0,1)
TEST_CASE("Fixed target returns to direct rendering when the drawable matches" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open(384, 216);
    sr_screen = context.window;
    int const w = sr_screenWidth, h = sr_screenHeight;
    REQUIRE(w == h * 16 / 9);

    // A mismatched target needs the offscreen pass. Returning to native
    // size must release it and leave the back buffer ready to swap.
    sr_renderHeight = h * 2;
    sr_GetDrawableSize();
    GLint scaled = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &scaled);
    REQUIRE(scaled != 0);
    sr_renderHeight = h;
    sr_GetDrawableSize();
    CHECK_FALSE(glIsFramebuffer(scaled));
    CHECK(sr_screenWidth == w);
    CHECK(sr_screenHeight == h);
    GLint target = -1;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
    REQUIRE(target == 0);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    sr_PresentFrame();
    CHECK(Red(0, 0) == 255);
    CHECK(Red(w - 1, h - 1) == 255);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Fixed target bloom reuses full frames and leaves other views and depth intact" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    sr_screen = context.window;
    sr_renderHeight = 432;
    sr_GetDrawableSize();
    ConfItemTempValue<bool> bloom("BLOOM");
    bloom.SetValue(true);
    ConfItemTempValue<REAL> vignette("BLOOM_VIGNETTE");
    vignette.SetValue(0);
    rViewport full(0, 0, 1, 1), left(0, 0, .5, 1);

    auto colour = []()
    {
        GLint id = 0;
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                               GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &id);
        return static_cast<GLuint>(id);
    };
    auto paint = [](float red)
    {
        glClearDepth(.375);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor(200, 200, 220, 60);
        glClearColor(red, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
    };

    GLuint const first = colour();
    paint(1);
    sr_Bloom(full);
    GLuint const second = colour();
    CHECK(first != second);
    CHECK(Red(199, 230) > 0);
    CHECK(Red(240, 230) == 255);
    GLfloat depth = 0;
    glReadPixels(240, 230, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
    CHECK(depth == doctest::Approx(.375f));
    paint(.25f);
    int const dim = Red(400, 230);
    sr_Bloom(full);
    CHECK(colour() == first);
    CHECK(Red(400, 230) == dim);
    CHECK(Red(199, 230) == 0);
    paint(1);
    sr_Bloom(left);
    CHECK(colour() == first);
    CHECK(Red(400, 230) == 255);
    CHECK(Red(421, 230) == 0);
    rCallbackBeforeScreenModeChange::Exec();
    CHECK_FALSE(glIsTexture(first));
    CHECK_FALSE(glIsTexture(second));
    CHECK(glGetError() == GL_NO_ERROR);
}

#if defined(GLEW_VERSION_4_3) && defined(GLEW_ARB_pipeline_statistics_query)
TEST_CASE("4K glow preserves image bindings and matches the framebuffer filters" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    if (!GLEW_VERSION_4_3 || !GLEW_ARB_pipeline_statistics_query)
        return;

    struct Device
    {
        tString const vendor = gl_vendor, name = gl_renderer;
        ~Device()
        {
            gl_vendor = vendor;
            gl_renderer = name;
        }
    } saved;
    gl_vendor = "Mesa";
    gl_renderer = "Apple M3 Max (G15C B2)";
    sr_screen = context.window;
    sr_renderHeight = 2160;
    sr_GetDrawableSize();
    REQUIRE(sr_screenWidth == 3840);
    REQUIRE(sr_screenHeight == 2160);
    ConfItemTempValue<bool> bloom("BLOOM");
    bloom.SetValue(true);
    rViewport full(0, 0, 1, 1);

    GLuint sentinel = 0, query = 0;
    glGenTextures(1, &sentinel);
    glBindTexture(GL_TEXTURE_2D, sentinel);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 4, 4);
    glGenQueries(1, &query);
    auto sample = [&](GLuint binding)
    {
        glDisable(GL_SCISSOR_TEST);
        glClearColor(.01f, .02f, .04f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor(1903, 1053, 5, 37);
        glClearColor(.07f, .89f, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        glBindImageTexture(0, binding, binding ? 0 : 2, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
        GLint level = 0;
        glGetIntegeri_v(GL_IMAGE_BINDING_LEVEL, 0, &level);
        glBeginQuery(GL_COMPUTE_SHADER_INVOCATIONS_ARB, query);
        sr_Bloom(full);
        glEndQuery(GL_COMPUTE_SHADER_INVOCATIONS_ARB);
        GLuint invocations = 0;
        glGetQueryObjectuiv(query, GL_QUERY_RESULT, &invocations);
        CHECK((invocations > 0) == (binding == 0));
        GLint current = 0;
        glGetIntegeri_v(GL_IMAGE_BINDING_NAME, 0, &current);
        CHECK(static_cast<GLuint>(current) == binding);
        glGetIntegeri_v(GL_IMAGE_BINDING_LEVEL, 0, &current);
        CHECK(current == level);
        glGetIntegeri_v(GL_IMAGE_BINDING_ACCESS, 0, &current);
        CHECK(current == GL_READ_ONLY);
        glGetIntegeri_v(GL_IMAGE_BINDING_FORMAT, 0, &current);
        CHECK(current == GL_RGBA8);
        std::vector<GLubyte> pixels(256 * 128 * 4);
        glReadPixels(1776, 1000, 256, 128, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        CHECK(glGetError() == GL_NO_ERROR);
        return pixels;
    };

    auto const original = sample(sentinel);
    auto const updated = sample(0);
    int difference = 0;
    for (std::size_t i = 0; i < updated.size(); ++i)
        difference = std::max(difference, std::abs(int(original[i]) - int(updated[i])));
    // Independent interpolation on the software GL test driver can round
    // either way at an 8-bit boundary.
    CHECK(difference <= 1);
    CHECK(sample(sentinel) == original);
    glDeleteQueries(1, &query);
    glDeleteTextures(1, &sentinel);
}
#endif

TEST_CASE("Fixed target floor reads the full reflection and preserves uncovered rows" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    sr_screen = context.window;
    sr_renderHeight = 432;
    sr_GetDrawableSize();
    int const w = sr_screenWidth, h = sr_screenHeight;
    int const top = h * 2 / 3;
    GLint full[] = {0, 0, w, h};
    GLint half[] = {0, 0, w / 2, h};
    glClearColor(.25f, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, top, w, h - top);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    int const quarter = Red(0, top - 1);
    GLuint scene = 0;
    glGenTextures(1, &scene);
    glBindTexture(GL_TEXTURE_2D, scene);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    CHECK_FALSE(sr_ExchangeFixedColour(scene, half, top));
    CHECK_FALSE(sr_ExchangeFixedColour(scene, full, 0));
    REQUIRE(sr_ExchangeFixedColour(scene, full, top));
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, w, top);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    CHECK(Red(0, top - 1) == 0);
    CHECK(Red(0, top) == 255);
    CHECK(Red(w - 1, h - 1) == 255);

    // The shader needs neighbours on both sides of the boundary, including
    // texels from rows that have already been overwritten in the destination.
    GLint target = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
    GLuint reader = 0;
    glGenFramebuffers(1, &reader);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, reader);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene, 0);
    CHECK(Red(w - 1, top - 1) == quarter);
    CHECK(Red(w - 1, top) == 255);
    CHECK_FALSE(sr_ExchangeFixedColour(scene, full, top));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
    glDeleteFramebuffers(1, &reader);
    glDeleteTextures(1, &scene);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Fixed target preserves aspect and restores the drawing surface" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    sr_screen = context.window;
    int const w = sr_screenWidth, h = sr_screenHeight;
    SUBCASE("Full HD") { sr_renderHeight = 1080; }
    SUBCASE("Ultra HD") { sr_renderHeight = 2160; }
    sr_GetDrawableSize();
    REQUIRE(sr_screenWidth == sr_renderHeight * 16 / 9);
    REQUIRE(sr_screenHeight == sr_renderHeight);
    CHECK(currentScreensetting.aspect == 1);
    GLint target = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
    REQUIRE(target != 0);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    CHECK(Red(sr_screenWidth - 1, sr_screenHeight - 1) == 255);

    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 1, 1);
    sr_PresentFrame();
    GLint rebound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &rebound);
    CHECK(rebound == target);
    CHECK(glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    CHECK(Red(w / 2, h / 2) == 255);
    CHECK(Red(w / 2, 0) == 0);
    CHECK(Red(w / 2, h - 1) == 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
    rCallbackBeforeScreenModeChange::Exec();
    CHECK(glIsFramebuffer(target) == GL_FALSE);
    sr_renderHeight = 0;
    sr_GetDrawableSize();
    CHECK(sr_screenWidth == w);
    CHECK(sr_screenHeight == h);
    CHECK(glGetError() == GL_NO_ERROR);
}
#endif

TEST_CASE("Legacy view retains silhouette samples and mirrored winding")
{
    using Pixel = gLegacyView::Pixel;
    auto const covers = gLegacyView::CanCoverPixel;
    // Integer points are sample centres. Neither a box between columns
    // nor a diagonal wholly beyond the single candidate covers a pixel.
    CHECK_FALSE(covers({.1f, -3}, {.9f, 3}, {.5f, -2}, 0));
    CHECK_FALSE(covers({-3, .2f}, {3, .3f}, {0, .5f}, 0));
    CHECK_FALSE(covers({-.1f, .8f}, {.8f, -.1f}, {.8f, .8f}, 0));
    CHECK(covers({.01f, -.4f}, {.04f, .4f}, {.15f, .1f}, 0));
    Pixel const a = {-2, -1}, b = {2, -1}, c = {0, 2};
    CHECK(covers(a, b, c, 1));
    CHECK_FALSE(covers(a, c, b, 1));
    CHECK(covers(a, c, b, -1));
    CHECK_FALSE(covers(a, b, c, -1));
    CHECK(covers(a, c, b, 0));

    // A sliver touching the origin must survive at any rotation, even
    // if the hardware rounds its vertices to opposite sides of the edge.
    bool intact = true;
    for (int i = 0; i < 128; ++i)
    {
        float const x = std::cos(i * .05f), y = std::sin(i * .05f);
        Pixel const first = {-x, -y}, last = {x, y}, tip = {-.01f * y, .01f * x};
        intact &= covers(first, last, tip, 1) && covers(last, first, tip, -1);
    }
    CHECK(intact);
}

TEST_CASE("Legacy bike projection keeps pixel centres, rider lean and near-plane fallback")
{
    // A full vector and a partial group, including opposite sides of the axle.
    gLegacyView::Position const points[] = {
        {-1, 0, 0}, {0, 1, 1}, {1, -1, 2}, {2, 2, -2}, {0, 1, 1.5f}, {-1, 0, 0}
    };
    gLegacyView::Pose weights[6] = {};
    weights[4] = {.5f, 1};
    float matrix[] = {1,0,0,0, 0,1,0,0, 0,0,0,-1, 0,0,0,4};
    gLegacyView::Pixel screen[6];
    auto project = [&](float lean)
    {
        return gLegacyView::Project(points, weights, 6, lean, matrix, 120, 60, screen);
    };
    REQUIRE(project(0));
    for (int i = 0; i < 6; ++i)
    {
        float const depth = 4 - points[i].z;
        CHECK(screen[i].x == doctest::Approx(59.5f + 60 * points[i].x / depth));
        CHECK(screen[i].y == doctest::Approx(29.5f + 30 * points[i].y / depth));
    }
    REQUIRE(project(.5f));
    CHECK(screen[4].y == doctest::Approx(29.5f + 30 * 1.125f / 2.f));
    CHECK(screen[5].x == screen[0].x);
    matrix[15] = 2.5f;
    CHECK_FALSE(project(0));
    matrix[15] = 2.75f;
    CHECK_FALSE(project(1));
}

TEST_CASE("Legacy bike batches preserve scalar pixel coverage and index order")
{
    using Pixel = gLegacyView::Pixel;
    std::vector<Pixel> points;
    std::vector<GLuint> indices;
    auto add = [&](Pixel a, Pixel b, Pixel c)
    {
        GLuint const start = static_cast<GLuint>(points.size());
        points.insert(points.end(), {c, a, b});
        indices.insert(indices.end(), {start + 1, start + 2, start});
    };
    for (int i = 0; i < 256; ++i)
    {
        // Alternate visible triangles, subpixel misses, reversed winding
        // and fragile silhouettes through all four lanes.
        float const x = std::cos(i * .05f), y = std::sin(i * .05f);
        Pixel const first = {-x, -y}, last = {x, y}, tip = {-.01f * y, .01f * x};
        add(first, last, tip);
        add({.1f, -3}, {.9f, 3}, {.5f, -2});
        add({-.1f, .8f}, {.8f, -.1f}, {.8f, .8f});
        add(last, first, tip);
        add({-2, -1}, {2, -1}, {0, 2});
        add({0, 2}, {2, -1}, {-2, -1});
        add({x, y}, {y, x}, {.51f * x, .51f * y});
    }
    for (int winding : {-1, 0, 1})
    {
        for (int tail = 0; tail < 4; ++tail)
        {
            GLsizei const count = static_cast<GLsizei>(indices.size()) - 3 * tail;
            std::vector<GLuint> expected, output(count + 1, ~0u);
            for (int i = 0; i < count; i += 3)
            {
                GLuint const a = indices[i], b = indices[i + 1], c = indices[i + 2];
                if (gLegacyView::CanCoverPixel(points[a], points[b], points[c], winding))
                    expected.insert(expected.end(), {a, b, c});
            }
            auto const used = gLegacyView::FilterTriangles(points.data(), indices.data(), count, winding, output.data());
            REQUIRE(used == static_cast<GLsizei>(expected.size()));
            CHECK(output.back() == ~0u);
            output.resize(used);
            CHECK(output == expected);
        }
    }
}

TEST_CASE("Legacy view preserves the last triangle across G15C submissions" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glClearColor(0, 0, 0, 1);
    glColor3f(1, 0, 0);

    // Only the last triangle covers the centre. All paths must advance
    // beyond the first submission, including a nonzero offset in the EBO.
    constexpr GLsizei count = 3 * 8193;
    std::vector<GLfloat> vertices(2 * (count - 3), 0);
    vertices.insert(vertices.end(), {-1, -1, 1, -1, 0, 1});
    glVertexPointer(2, GL_FLOAT, 0, vertices.data());
    glEnableClientState(GL_VERTEX_ARRAY);
    std::vector<GLuint> indices(count + 1);
    for (GLuint i = 0; i < count; ++i)
        indices[i + 1] = i;

    // Exercise the G15C workaround even on a software OpenGL test host.
    tString const vendor = gl_vendor, device = gl_renderer;
    gl_vendor = "Mesa";
    gl_renderer = "Apple M3 Max (G15C B2)";
    glClear(GL_COLOR_BUFFER_BIT);
    gLegacyView::DrawTriangles(count);
    int const arrayResult = Red(32, 32);
    glClear(GL_COLOR_BUFFER_BIT);
    gLegacyView::DrawTriangles(count, 0, indices.data() + 1);
    int const clientResult = Red(32, 32);
    glClear(GL_COLOR_BUFFER_BIT);
    GLuint buffer = 0;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);
    gLegacyView::DrawTriangles(count, sizeof(GLuint));
    int const indexedResult = Red(32, 32);
    glDeleteBuffers(1, &buffer);
    glDisableClientState(GL_VERTEX_ARRAY);
    gl_vendor = vendor;
    gl_renderer = device;
    CHECK(arrayResult == 255);
    CHECK(clientResult == 255);
    CHECK(indexedResult == 255);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view keeps partially visible objects in either pass" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 256, 256);
    ProjMatrix();
    glLoadIdentity();
    glFrustum(-1, 1, -1, 1, 1, 100);
    ModelMatrix();
    glLoadIdentity();
    glTranslatef(0, 0, -10);
    gLegacyView const normal;
    CHECK_FALSE(normal.Outside({-1, -1, -1}, {1, 1, 1}));
    CHECK_FALSE(normal.Outside({9, -1, 0}, {12, 1, 1}));
    CHECK(normal.Outside({12, -1, 0}, {14, 1, 1}));
    CHECK(normal.Outside({-1, -1, 12}, {1, 1, 13}));
    CHECK(normal.Small(18));
    CHECK_FALSE(normal.Small(10));
    glScalef(1, 1, -1);
    gLegacyView const mirror;
    CHECK_FALSE(mirror.Outside({-1, -1, 12}, {1, 1, 13}));
    CHECK(mirror.Outside({-1, -1, -13}, {1, 1, -12}));
    glViewport(0, 0, 128, 128);
    CHECK(gLegacyView().Small(10));
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view preserves both halves of a light spanning a rim split" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 384, 256);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(0, 28, 0, 32, 0, 80);
    ModelMatrix();
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0);
    glClearColor(0, 0, 0, 1);
    auto rim = [](eRimPass pass, float start, float end)
    {
        gArenaBackdrop::RenderSegment(pass, start, 0, end, 0, 0, 1, .3f, .72f, 1);
    };
    // The floodlight at x=14 lands exactly on the split. Its halo must
    // survive on both sides even when the owner is drawn first.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    rim(eRimPass::Complete, 0, 28);
    int const left = Red(174, 166), right = Red(209, 166);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    rim(eRimPass::Solid, 14, 28);
    rim(eRimPass::Solid, 0, 14);
    CHECK(Red(174, 166) + 12 < left);
    CHECK(Red(209, 166) + 12 < right);
    rim(eRimPass::Lighting, 14, 28);
    rim(eRimPass::Lighting, 0, 14);
    CHECK(std::abs(Red(174, 166) - left) <= 2);
    CHECK(std::abs(Red(209, 166) - right) <= 2);

    // A low camera facing the far corner can see above the stadium.
    // Keep sky coverage there in the main view and its floor image.
    ProjMatrix();
    glLoadIdentity();
    glOrtho(0, 28, 120, 330, 0, 80);
    ModelMatrix();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    rim(eRimPass::Solid, 0, 28);
    CHECK(Red(192, 16) > 0);
    CHECK(Red(192, 224) > 0);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy floor reflects a continuous sky directly under a high camera" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 256, 256);
    ProjMatrix();
    glLoadIdentity();
    glFrustum(-.5, .5, -.5, .5, 1, 10000);
    ModelMatrix();
    glLoadIdentity();
    glTranslatef(0, 0, -145);
    glScalef(1, 1, -1);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // The rim renderer joins both ends of every side at a square corner.
    for (int side : {-1, 1})
    {
        float const edge = side * 150.f;
        gArenaBackdrop::RenderSegment(eRimPass::Solid, -150, edge, 150, edge, 0, side, .3f, .72f, 1, true, true);
        gArenaBackdrop::RenderSegment(eRimPass::Solid, edge, -150, edge, 150, side, 0, .3f, .72f, 1, true, true);
    }
    // The sky is uniform at this elevation. Previously the near-vertical
    // rays missed all four sides of the stadium and saw the clear colour.
    int const sky = Red(176, 128);
    REQUIRE(sky > 0);
    for (int x : {108, 124, 128, 132, 148})
        CHECK(std::abs(Red(x, 128) - sky) <= 1);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view keeps stadium lamp faces out of the floor reflection" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 384, 256);
    glClearColor(0, 0, 0, 1);

    // Sample the same cached rim directly and upside down through the glass.
    // Keep the reflected sky, but don't repeat the bright panel of either bank.
    int const savedMirror = sr_floorMirror;
    sr_floorMirror = rMIRROR_WALLS;
    auto draw = [](bool reflected)
    {
        ProjMatrix();
        glLoadIdentity();
        glOrtho(-7, 21, reflected ? -32 : 0, reflected ? 0 : 32, 0, 80);
        ModelMatrix();
        glLoadIdentity();
        glRotatef(-90, 1, 0, 0);
        if (reflected)
            glScalef(1, 1, -1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        for (auto pass : {eRimPass::Solid, eRimPass::Lighting})
            gArenaBackdrop::RenderSegment(pass, -7, 0, 21, 0, 0, 1, .3f, .72f, 1);
        auto row = [=](int y) { return reflected ? 255 - y : y; };
        return std::array<int, 3>{{Red(288, row(157)), Red(96, row(24)), Red(192, row(234))}};
    };
    auto const direct = draw(false);
    auto const reflection = draw(true);
    auto const repeated = draw(false);
    sr_floorMirror = savedMirror;

    for (int bank : {0, 1})
    {
        INFO("Lamp bank " << bank);
        CHECK(direct[bank] > 60);
        CHECK(direct[bank] < 135);
        CHECK(4 * reflection[bank] < direct[bank]);
    }
    CHECK(direct[2] > 0);
    CHECK(std::abs(reflection[2] - direct[2]) <= 2);
    CHECK(repeated == direct);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view rebuilds stadium buffers and preserves the caller's bindings" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 384, 256);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(0, 28, 0, 32, 0, 80);
    ModelMatrix();
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0);
    GLuint buffers[2] = {};
    glGenBuffers(2, buffers);
    auto draw = [&]()
    {
        glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        // A long segment extends well past both sides of the viewport.
        gArenaBackdrop::RenderSegment(eRimPass::Complete, -300, 0, 300, 0, 0, 1, .3f, .72f, 1);
        GLint array = 0, indices = 0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array);
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &indices);
        CHECK(GLuint(array) == buffers[0]);
        CHECK(GLuint(indices) == buffers[1]);
        std::vector<GLubyte> pixels(384 * 256 * 4);
        glReadPixels(0, 0, 384, 256, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        CHECK(glGetError() == GL_NO_ERROR);
        return pixels;
    };
    auto const initial = draw();
    // At the compressed stadium height the lamp at x = 14 is on row 155.
    CHECK(Red(192, 155) > Red(192, 173) + 60);
    CHECK(Red(192, 155) < 135);
    CHECK(draw() == initial);
    rCallbackBeforeScreenModeChange::Exec();
    CHECK(draw() == initial);
    glDeleteBuffers(2, buffers);
}

TEST_CASE("Legacy ribbon rails write depth and preserve player colour" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glClearColor(0, 0, 1, 1);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    // Put the tyre centre at (0, 0, .5) and sample the same line as a
    // settled wall, a fading wall and a new section crossing the tyre.
    gLightwallMaterial::Scope material;
    material.Bind(0, 30, -.8f, 0, 1, 0, 1, .8f, .5f);
    REQUIRE(gLightwallMaterial::IsActive());
    struct Sample
    {
        GLubyte rgba[4];
        GLfloat depth;
    };
    auto rail = [](float along, float alpha, bool mirror)
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ModelMatrix();
        glLoadIdentity();
        glRotatef(-90, 1, 0, 0);
        if (mirror)
            glScalef(1, 1, -1);

        // Centre the red filament on pixel row 48 (row 15 in the mirror).
        float const height = 16.5f / 32;
        BeginLines();
        glColor4f(1, 0, 0, alpha);
        glTexCoord4f(along, 0, -1, height);
        glVertex3f(-.75f, 0, height);
        glVertex3f(.75f, 0, height);
        RenderEnd();
        Sample sample;
        int const y = mirror ? 15 : 48;
        glReadPixels(32, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, sample.rgba);
        glReadPixels(32, y, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &sample.depth);
        return sample;
    };

    Sample const visible = rail(0, 1, false);
    CHECK(visible.depth == doctest::Approx(.5).epsilon(.001));
    CHECK(visible.rgba[0] > 220);
    CHECK(visible.rgba[1] == 0);
    CHECK(visible.rgba[2] > 0);
    CHECK(std::abs(visible.rgba[0] + visible.rgba[2] - 255) <= 2);
    Sample const reflected = rail(0, 1, true);
    CHECK(reflected.rgba[0] > 0);
    CHECK(reflected.rgba[0] < visible.rgba[0]);
    Sample const fading = rail(0, .5f, false);
    CHECK(std::abs(2 * fading.rgba[0] - visible.rgba[0]) <= 2);
    Sample const invisible = rail(0, 0, false);
    CHECK(invisible.rgba[0] == 0);
    CHECK(invisible.depth == 1);
    Sample const clipped = rail(30, 1, false);
    CHECK(clipped.rgba[0] == 0);
    CHECK(clipped.depth == 1);

    // Sample a resolved red sheet over blue, then over black. The edges must
    // retain their bright cores and the interior must transmit the background.
    auto sheet = [](float background, int y, float r = 1, float g = 0, float b = 0)
    {
        glClearColor(0, 0, background, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BeginQuads();
        glColor4f(r, g, b, 1);
        glTexCoord4f(0, 1, 0, .875f);
        glVertex3f(-.75f, 0, 0);
        glTexCoord4f(1, 1, 0, .875f);
        glVertex3f(.75f, 0, 0);
        glTexCoord4f(1, 0, 0, .875f);
        glVertex3f(.75f, 0, .875f);
        glTexCoord4f(0, 0, 0, .875f);
        glVertex3f(-.75f, 0, .875f);
        RenderEnd();
        Sample sample = {};
        glReadPixels(32, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, sample.rgba);
        return sample;
    };
    Sample const middle = sheet(0, 46);
    Sample const through = sheet(1, 46);
    CHECK(middle.rgba[0] > 40);
    CHECK(middle.rgba[1] < 10);
    CHECK(through.rgba[0] == middle.rgba[0]);
    CHECK(through.rgba[2] > 145);
    CHECK(through.rgba[2] < 255);
    CHECK(sheet(0, 59).rgba[0] > middle.rgba[0]);
    CHECK(sheet(0, 32).rgba[0] > middle.rgba[0]);

    // Both lips stay bright without losing hue to a broad white highlight.
    for (int y : {32, 59})
    {
        Sample const cyan = sheet(0, y, 1.f / 15, 13.f / 15, 1);
        Sample const amber = sheet(0, y, 1, .4f, 0);
        CHECK(cyan.rgba[2] > 200);
        CHECK(cyan.rgba[1] > 3 * cyan.rgba[0]);
        CHECK(amber.rgba[0] > 200);
        CHECK(amber.rgba[0] > 1.4f * amber.rgba[1]);
        CHECK(amber.rgba[1] > 3 * amber.rgba[2]);
    }

    // The hot band is set in from the foot. It has a brighter core with
    // coloured edges, even when the whole wall is only 28 pixels tall.
    for (bool warm : {false, true})
    {
        auto ribbon = [&](int row)
        {
            return warm ? sheet(0, row, 1, .4f, 0) : sheet(0, row, 1.f / 15, 13.f / 15, 1);
        };
        int const weak = warm ? 2 : 0;
        int const strong = warm ? 0 : 2;
        auto const foot = ribbon(32), filament = ribbon(33), field = ribbon(40);
        CHECK(filament.rgba[weak] > foot.rgba[weak] + 70);
        CHECK(filament.rgba[strong] > 225);
        CHECK(filament.rgba[strong] > filament.rgba[weak] + 12);
        CHECK(field.rgba[weak] < 60);
    }

    // Track a column as the current crosses it. Only the illumination
    // moves. The collision edges stay at exactly the same pixel rows.
    auto column = [&](int x)
    {
        sheet(0, 46);
        std::vector<GLubyte> pixels(30 * 4);
        glReadPixels(x, 31, 1, 30, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        CHECK(InteriorPeak(pixels.data() + 5 * 4, 20) < 10);
        CHECK(pixels.front() == 0);
        CHECK(pixels[4] > 200);
        CHECK(pixels[28 * 4] > 200);
        CHECK(pixels[29 * 4] == 0);
        return pixels;
    };
    auto const first = column(32);
    gLightwallMaterial::Scope later;
    later.Bind(.8f, 30, -.8f, 0, 1, 0, 1, .8f, .5f);
    auto const second = column(32);
    int change = 0;
    for (int row = 5; row < 25; ++row)
        change += std::abs(first[4 * row] - second[4 * row]);
    CHECK(change > 60);
    column(12);
    column(52);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy ribbon flares at the tread without relighting an older crossing" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 192, 192);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ModelMatrix();
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0);

    auto draw = [](float head)
    {
        gLightwallMaterial::Scope wall;
        wall.Bind(0, head, .75f, 0, 1, 0, 1, .8f, .5f);
        REQUIRE(gLightwallMaterial::IsActive());
        BeginQuads();
        glColor4f(.06f, .85f, 1, 1);
        glTexCoord4f(0, 1, 0, .875f);
        glVertex3f(-.75f, 0, 0);
        glTexCoord4f(1, 1, 0, .875f);
        glVertex3f(.75f, 0, 0);
        glTexCoord4f(1, 0, 0, .875f);
        glVertex3f(.75f, 0, .875f);
        glTexCoord4f(0, 0, 0, .875f);
        glVertex3f(-.75f, 0, .875f);
        RenderEnd();
    };

    // Keep the sheet and wheel at the same world positions. Only the
    // distance travelled along the trail distinguishes an old crossing.
    draw(30);
    int const oldFoot = Red(158, 109), oldMiddle = Red(158, 138);
    draw(1);
    CHECK(Red(158, 109) > oldFoot + 80);
    CHECK(Red(158, 109) > Red(45, 109) + 60);
    CHECK(std::abs(Red(158, 138) - oldMiddle) < 10);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy ribbon rails remain luminous with distance and occlude the far side" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 256, 256);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0, 0, 0, 1);
    ProjMatrix();
    glLoadIdentity();
    ModelMatrix();
    glLoadIdentity();
    glTranslatef(0, .5f / 128, 0);
    glRotatef(-90, 1, 0, 0);
    gLightwallMaterial::Scope material;
    material.Bind(0, 30, -5, 0, 1, 0, 1);
    REQUIRE(gLightwallMaterial::IsActive());

    // Hold the lower rail on a pixel centre. Vary the wall's apparent
    // height in 1080p reference pixels while testing both team colours.
    for (bool amber : {false, true})
    {
        auto rail = [&](float pixels)
        {
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            BeginLines();
            glColor4f(amber ? 1.f : .067f, amber ? .4f : .867f, amber ? 0.f : 1.f, 1);
            glTexCoord4f(0, 1, -1, pixels / 540);
            glVertex3f(-.75f, 0, 0);
            glVertex3f(.75f, 0, 0);
            RenderEnd();
            GLubyte colour[4] = {};
            GLfloat depth = 1;
            glReadPixels(128, 128, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, colour);
            glReadPixels(128, 128, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
            CHECK(depth == doctest::Approx(.5).epsilon(.001));
            return int(colour[amber ? 0 : 2]);
        };
        int const far = rail(6), middle = rail(26), close = rail(62);
        CHECK(far > 180);
        CHECK(far < middle);
        CHECK(middle == close);
        CHECK(close > 220);
    }
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy ribbon bends only the current viewport and reuses the opaque pass" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open(512, 256);
    if (!GLEW_VERSION_3_0)
        return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    ModelMatrix();
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0);
    GLuint previous = 0;
    glGenTextures(1, &previous);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, previous);
    glActiveTexture(GL_TEXTURE0);
    // A green view beside a blue view, with a black stripe in the blue one.
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(256, 0, 256, 256);
    glEnable(GL_SCISSOR_TEST);
    glScissor(256, 0, 256, 256);
    glClearColor(0, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(256, 188, 256, 4);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(256, 0, 256, 256);

    auto sheet = [](int x, float seconds)
    {
        gLightwallMaterial::Scope material;
        material.Bind(seconds, 30, -5, 0, 1, 0, 1, .8f, .5f, 0, true);
        REQUIRE(gLightwallMaterial::IsActive());
        CHECK(glIsEnabled(GL_SCISSOR_TEST));
        // Remove the original after capture. Any green or blue in a red
        // membrane must now come from the shared scene texture.
        glClear(GL_COLOR_BUFFER_BIT);
        BeginQuads();
        glColor4f(1, 0, 0, 1);
        glTexCoord4f(0, 1, 0, 1);
        glVertex3f(-1, 0, 0);
        glTexCoord4f(1, 1, 0, 1);
        glVertex3f(1, 0, 0);
        glTexCoord4f(1, 0, 0, 1);
        glVertex3f(1, 0, 1);
        glTexCoord4f(0, 0, 0, 1);
        glVertex3f(-1, 0, 1);
        RenderEnd();
        std::vector<GLubyte> pixels(128 * 4);
        glReadPixels(x, 128, 1, 128, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    };
    gLightwallMaterial::BeginView();
    auto const right = sheet(256, 0);
    CHECK(right[4 * 45 + 2] > 55);
    CHECK(right[4 * 45 + 1] == 0);
    CHECK(right == sheet(256, 0));
    // The captured stripe stays fixed, but its image through the moving
    // sheet must shift. A simple translucent tint would leave it in place.
    auto const later = sheet(256, .8f);
    auto stripe = [](std::vector<GLubyte> const& pixels)
    {
        float weighted = 0, total = 0;
        for (int i = 54; i < 70; ++i)
        {
            float const darkness = std::max(0, 60 - int(pixels[4 * i + 2]));
            weighted += i * darkness;
            total += darkness;
        }
        REQUIRE(total > 40);
        return weighted / total;
    };
    CHECK(std::abs(stripe(right) - stripe(later)) > .15f);
    glActiveTexture(GL_TEXTURE1);
    GLint id = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &id);
    CHECK(GLuint(id) == previous);
    glActiveTexture(GL_TEXTURE0);
    glViewport(0, 0, 256, 256);
    glScissor(0, 0, 256, 256);
    gLightwallMaterial::BeginView();
    auto const left = sheet(255, .8f);
    CHECK(left[4 * 45 + 1] > 55);
    CHECK(left[4 * 45 + 2] == 0);
    glDisable(GL_SCISSOR_TEST);
    glDeleteTextures(1, &previous);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy ribbon colours carry through to the wheel lights" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    ModelMatrix();
    glLoadIdentity();

    // Draw the outer face of an emissive ring. Pixel 52 is 0.041 units
    // outside its centre line, still well inside the 0.10 half-width.
    auto wheel = [](float r, float g, float b, GLubyte* rgba, int x = 52)
    {
        gLightcycleMaterial::Scope material(r, g, b, -1.45f, 1.55f, .65f, .62f);
        REQUIRE(material.IsActive());
        GLfloat const emissive[4] = {1, 1, 1, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emissive);
        glMultiTexCoord3f(GL_TEXTURE1, 1, .60f, .10f);
        BeginQuads();
        glVertex3f(-.9f, .4f, 0);
        glVertex3f(.9f, .4f, 0);
        glVertex3f(.9f, .9f, 0);
        glVertex3f(-.9f, .9f, 0);
        RenderEnd();
        glReadPixels(x, 52, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    };
    GLubyte cyan[4] = {}, amber[4] = {};
    wheel(1.f / 15, 13.f / 15, 1, cyan);
    wheel(1, .4f, 0, amber);
    CHECK(cyan[2] > 200);
    CHECK(cyan[1] > 3 * cyan[0]);
    CHECK(amber[0] > 200);
    CHECK(amber[0] > 1.4f * amber[1]);
    CHECK(amber[1] > 3 * amber[2]);
    GLubyte centre[4] = {};
    wheel(1.f / 15, 13.f / 15, 1, centre, 51);
    CHECK(centre[0] > cyan[0] + 80);
    CHECK(centre[2] > centre[0]);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view confines the hot vent light to the side of the body" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 128, 128);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ModelMatrix();
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0);
    gLightcycleMaterial::Scope material(.06f, .85f, 1, -1.45f, 1.55f, .65f, .62f);
    REQUIRE(material.IsActive());
    GLfloat const emissive[] = {1, 1, 1, 1};
    auto panel = [](GLfloat const* light)
    {
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, light);
        glMultiTexCoord3f(GL_TEXTURE1, 1, 0, 0);
        glMultiTexCoord1f(GL_TEXTURE3, 0);
        BeginQuads();
        glVertex3f(-.7f, .18f, .45f);
        glVertex3f(.7f, .18f, .45f);
        glVertex3f(.7f, .18f, .95f);
        glVertex3f(-.7f, .18f, .95f);
        RenderEnd();
    };
    panel(emissive);
    // Sample the weak channel. The vent has a white core while nearby
    // inlays on the same panel retain the player's cyan.
    CHECK(Red(80, 110) > Red(40, 110) + 90);
    CHECK(Red(80, 110) > Red(80, 95) + 90);

    // From above the metal lip occludes the recessed emitters. Their
    // light should still show between the ribs on the cover.
    GLfloat const dark[] = {0, 0, 0, 1};
    panel(dark);
    CHECK(Red(80, 110) > Red(80, 107) + 60);
    CHECK(Red(80, 110) > Red(40, 110) + 60);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view keeps a crisp trim edge and stable subpixel brightness" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    ModelMatrix();
    glLoadIdentity();
    glTranslatef(0, 0, -.8f);
    gLightcycleMaterial::Scope material(1, .4f, 0, -1.45f, 1.55f, .65f, .62f);
    REQUIRE(material.IsActive());
    GLfloat const black[] = {0, 0, 0, 1};
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, black);
    glMultiTexCoord3f(GL_TEXTURE1, 3, 0, 0);
    // A shell seam is .024 model units across. Move its centre by
    // half a pixel while keeping the geometry and illumination fixed.
    auto sample = [](float unitsPerPixel, float centre)
    {
        BeginQuads();
        glNormal3f(0, 0, 1);
        glTexCoord4f(0, 0, 1, -centre * unitsPerPixel);
        glVertex3f(-1, -1, 0);
        glTexCoord4f(0, 0, 1, (64 - centre) * unitsPerPixel);
        glVertex3f(1, -1, 0);
        glVertex3f(1, 1, 0);
        glTexCoord4f(0, 0, 1, -centre * unitsPerPixel);
        glVertex3f(-1, 1, 0);
        RenderEnd();
    };
    sample(.006f, 32);
    CHECK(Red(30, 32) > 225);
    CHECK(Red(29, 32) < 75);
    CHECK(Red(33, 32) > 225);
    CHECK(Red(34, 32) < 75);

    sample(.04f, 32.5f);
    int const background = Red(30, 32);
    int const centred = Red(32, 32) - background;
    sample(.04f, 32);
    int const split = Red(31, 32) + Red(32, 32) - 2 * background;
    CHECK(centred > 105);
    CHECK(centred < 185);
    CHECK(std::abs(centred - split) <= 4);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view reflects passing riders on the facing side of the fairing" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    ModelMatrix();
    glLoadIdentity();
    glTranslatef(0, 0, -.8f);
    glMultiTexCoord1f(GL_TEXTURE1, 1);
    glMultiTexCoord4f(GL_TEXTURE2, .32f, 0, .84f, 0);

    // This patch reflects towards +X. A bike passing on that side
    // should light it without changing the surface's own colour.
    auto panel = [](float x)
    {
        gLightcycleMaterial::Bounce spill;
        spill.Add(x, 0, 1, .4f, 0);
        gLightcycleMaterial::Scope material(0, .8f, 1, -1.45f, 1.55f, .65f, .62f,
                                            0, 0, 1, nullptr, false, 0, 0, spill);
        REQUIRE(material.IsActive());
        BeginQuads();
        glNormal3f(.7071f, 0, .7071f);
        glVertex3f(-.4f, -.4f, 0);
        glVertex3f(.4f, -.4f, 0);
        glVertex3f(.4f, .4f, 0);
        glVertex3f(-.4f, .4f, 0);
        RenderEnd();
        return Red(32, 32);
    };
    int const nearSide = panel(2);
    int const farSide = panel(-2);
    CHECK(nearSide > farSide + 12);
    CHECK(panel(8) < nearSide);
    CHECK(panel(12) == farSide);
    CHECK(panel(30) == farSide);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view keeps the track ahead clear of projected headlight cones" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 360, 120);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(-8, 22, -5, 5, -5, 5);
    ModelMatrix();
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glClearColor(0, 0, 0, 1);
    for (bool small : {false, true})
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        gLightcycleEffects::GroundLight(1, .4f, 0, 1, small, small, 60, small ? .3f : 0.f);
        // The coloured light pool remains beside the front wheel. Beyond
        // the contact lighting, even a banked bike must leave the road clear.
        CHECK(Red(114, 69) > 0);
        std::vector<GLubyte> road(192 * 120 * 3);
        glReadPixels(168, 0, 192, 120, GL_RGB, GL_UNSIGNED_BYTE, road.data());
        CHECK(*std::max_element(road.begin(), road.end()) == 0);
    }
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view keeps the fixed headlamps separate from team lights" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(1.5, 2.5, -.5, .5, -2, 2);
    ModelMatrix();
    glLoadIdentity();
    gLightcycleMaterial::Scope material(1, .4f, 0, -1.45f, 1.55f, .65f, .62f);
    REQUIRE(material.IsActive());
    GLfloat const emissive[4] = {1, 1, 1, 1};
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emissive);
    // The same patch is first a fixed nose panel, then a rotating wheel.
    for (bool wheel : {false, true})
    {
        glMultiTexCoord3f(GL_TEXTURE1, 1, .6f, wheel ? .1f : 0.f);
        BeginQuads();
        glVertex3f(1.5f, -.5f, .64f);
        glVertex3f(2.5f, -.5f, .64f);
        glVertex3f(2.5f, .5f, .64f);
        glVertex3f(1.5f, .5f, .64f);
        RenderEnd();
        for (int y : {14, 32, 49})
        {
            GLubyte pixel[4] = {};
            glReadPixels(38, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
            if (wheel || y == 32)
            {
                CHECK(pixel[0] > 220);
                CHECK(pixel[2] < 10);
            }
            else
            {
                CHECK(pixel[0] > 160);
                CHECK(pixel[1] > 200);
                CHECK(pixel[2] > 230);
            }
        }
    }
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy view banks the rider while keeping contact points pinned" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glClearColor(0, 0, 0, 1);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(-.64, .64, -.64, .64, -4, 4);
    ModelMatrix();
    glLoadIdentity();
    GLfloat world[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, world);
    GLfloat const emissive[4] = {1, 1, 1, 1};
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emissive);
    for (float bank : {-.42f, .42f})
    {
        // Centre the spine at pixel 32 after applying the bike's bank.
        glLoadIdentity();
        glTranslatef(0, 1.5f * std::sin(bank), -3);
        glRotatef(bank * 57.29578f, 1, 0, 0);
        gLightcycleMaterial::Scope material(1, .4f, 0, -1.45f, 1.55f, .65f, .62f, 0, 0, 1, world);
        REQUIRE(material.IsActive());
        glMultiTexCoord3f(GL_TEXTURE1, 1, 0, 0);
        glMultiTexCoord1f(GL_TEXTURE3, 2);
        for (bool pinned : {true, false})
        {
            glClear(GL_COLOR_BUFFER_BIT);
            glMultiTexCoord4f(GL_TEXTURE0, 0, 0, pinned ? 0 : .154f, pinned ? 0 : .108f);
            BeginQuads();
            glVertex3f(-.2f, -.04f, 1.5f);
            glVertex3f(.2f, -.04f, 1.5f);
            glVertex3f(.2f, .04f, 1.5f);
            glVertex3f(-.2f, .04f, 1.5f);
            RenderEnd();
            int const shifted = bank > 0 ? 25 : 39;
            CHECK(Red(32, pinned ? 32 : shifted) > 200);
            CHECK(Red(32, pinned ? shifted : 32) == 0);
        }
    }
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy ribbon reflection follows the floor mode on every draw" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 64, 64);
    glClearColor(0, 0, 0, 1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    ModelMatrix();
    glLoadIdentity();
    glRotatef(-90, 1, 0, 0);
    int const oldMirror = sr_floorMirror, oldDetail = sr_floorDetail;
    auto draw = [](int detail, int mirror, float seconds = 0, bool reflection = true)
    {
        sr_floorMirror = mirror;
        sr_floorDetail = detail;
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        gLightwallMaterial::Scope material;
        material.Bind(seconds, 30, -.8f, 0, 1, 0, 1);
        CHECK(gLightwallMaterial::IsActive());
        float const layer = reflection ? -3.f : 0.f;
        float const top = reflection ? -.875f : .875f;
        BeginQuads();
        glColor4f(1, 0, 0, 1);
        glTexCoord4f(0, 1, layer, .875f);
        glVertex3f(-.75f, 0, 0);
        glTexCoord4f(1, 1, layer, .875f);
        glVertex3f(.75f, 0, 0);
        glTexCoord4f(1, 0, layer, .875f);
        glVertex3f(.75f, 0, top);
        glTexCoord4f(0, 0, layer, .875f);
        glVertex3f(-.75f, 0, top);
        RenderEnd();
    };
    draw(rFLOOR_TEXTURE, rMIRROR_OFF);
    int const surface = Red(32, 31);
    // The reflected light should fade smoothly, even at the brighter
    // parts of the moving sheet. Exclude the two edge falloffs.
    for (int x : {12, 32, 52})
    {
        GLubyte pixels[18 * 4] = {};
        glReadPixels(x, 9, 1, 18, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        CHECK(InteriorPeak(pixels, 18) < 8);
    }
    CHECK(surface > Red(32, 18));
    CHECK(Red(32, 18) > 0);
    draw(rFLOOR_TEXTURE, rMIRROR_ALL);
    CHECK(Red(32, 31) == 0);
    draw(rFLOOR_GRID, rMIRROR_OFF);
    CHECK(Red(32, 31) == 0);
    draw(rFLOOR_TEXTURE, rMIRROR_OFF);
    CHECK(Red(32, 31) == surface);

    // At side-view size, light should move between different heights,
    // not just brighten the entire column. The floor must follow both.
    glViewport(0, 0, 192, 192);
    auto interior = [&](float seconds, bool reflection)
    {
        draw(rFLOOR_TEXTURE, rMIRROR_OFF, seconds, reflection);
        // Middle two thirds of the 84-pixel wall, mirrored about y=96.
        std::vector<GLubyte> pixels(56 * 4);
        glReadPixels(96, reflection ? 26 : 110, 1, 56, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        return pixels;
    };
    auto const early = interior(0, false), late = interior(.8f, false);
    auto const earlyImage = interior(0, true), lateImage = interior(.8f, true);
    int brighter = 0, dimmer = 0;
    for (int row = 0; row < 56; ++row)
    {
        int const change = late[4 * row] - early[4 * row];
        int const mirrorRow = 4 * (55 - row);
        int const reflected = lateImage[mirrorRow] - earlyImage[mirrorRow];
        if (std::abs(change) > 10)
            CHECK(change * reflected > 0);
        brighter = std::max(brighter, change);
        dimmer = std::max(dimmer, -change);
    }
    CHECK(brighter > 10);
    CHECK(dimmer > 10);
    sr_floorMirror = oldMirror;
    sr_floorDetail = oldDetail;
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy wheel lips catch a narrower highlight than the satin barrel" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 65, 65);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(-1, 1, -1, 1, 1, 10);
    ModelMatrix();
    glLoadIdentity();
    GLfloat const key[] = {-1, 0, 0, 0};
    glLightfv(GL_LIGHT0, GL_POSITION, key);
    glTranslatef(0, 0, -8);
    gLightcycleMaterial::Scope material(0, .8f, 1, -1.45f, 1.55f, .65f, .62f);
    REQUIRE(material.IsActive());
    glMultiTexCoord3f(GL_TEXTURE1, 1, .47f, .033f);
    glMultiTexCoord4f(GL_TEXTURE2, .36f, .86f, .10f, 0);
    // Compare the same point as it sweeps through the overhead strip.
    auto patch = [](float finish, float elevation)
    {
        float const nz = std::sqrt((1 + elevation) * .5f);
        glTexCoord4f(0, 0, finish, 0);
        BeginQuads();
        glNormal3f(std::sqrt(1 - nz * nz), 0, nz);
        glVertex3f(-.4f, -.4f, 0);
        glVertex3f(.4f, -.4f, 0);
        glVertex3f(.4f, .4f, 0);
        glVertex3f(-.4f, .4f, 0);
        RenderEnd();
        return Red(32, 32);
    };
    int const lip = patch(2, .835f);
    int const satin = patch(1, .835f);
    CHECK(lip > satin + 30);
    CHECK(lip - patch(2, .91f) > satin - patch(1, .91f));
    CHECK(patch(5, .835f) < satin);
    // Perspective interpolation can perturb a constant finish identifier.
    CHECK(std::abs(patch(1.00001f, .835f) - satin) <= 1);
    CHECK(std::abs(patch(4.99999f, .835f) - patch(5, .835f)) <= 1);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy helmet reflects the canopy without lighting the same patch of suit" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 65, 65);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(-1, 1, -1, 1, 1, 10);
    ModelMatrix();
    glLoadIdentity();
    glTranslatef(0, 0, -5);
    gLightcycleMaterial::Scope material(.06f, .85f, 1, -1.45f, 1.55f, .65f, .62f);
    REQUIRE(material.IsActive());
    glMultiTexCoord3f(GL_TEXTURE1, 3, 0, 0);
    glMultiTexCoord1f(GL_TEXTURE3, 2);
    GLfloat const dark[] = {0, 0, 0, 1};
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, dark);
    auto sample = [](float part, float elevation)
    {
        float const z = std::sqrt(.5f * (1 + elevation));
        glTexCoord4f(part, .24f, 0, 0);
        BeginQuads();
        glNormal3f(std::sqrt(1 - z * z), 0, z);
        glVertex3f(-.4f, -.4f, 0);
        glVertex3f(.4f, -.4f, 0);
        glVertex3f(.4f, .4f, 0);
        glVertex3f(-.4f, .4f, 0);
        RenderEnd();
        return Red(32, 32);
    };
    CHECK(sample(1, .74f) > sample(0, .74f) + 25);
    CHECK(sample(1, .74f) > sample(1, .35f) + 25);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Legacy black fairings catch a broad reflection between the canopy strips" *
          doctest::skip(!std::getenv("ARMAGETRON_TEST_GL")))
{
    MockConsole quiet;
    BloomContext context;
    context.Open();
    glViewport(0, 0, 65, 65);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ProjMatrix();
    glLoadIdentity();
    glOrtho(-1, 1, -1, 1, 1, 10);
    ModelMatrix();
    glLoadIdentity();
    GLfloat const key[] = {-1, 0, 0, 0};
    glLightfv(GL_LIGHT0, GL_POSITION, key);
    glTranslatef(0, 0, -8);
    GLfloat const black[] = {0, 0, 0, 1};
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, black);
    glMultiTexCoord1f(GL_TEXTURE1, 3);
    glMultiTexCoord4f(GL_TEXTURE2, .32f, 0, .84f, 0);

    // Rotate the arena around a fixed patch. At this elevation both
    // directions miss the narrow lamps and the directional key light.
    auto panel = [](float angle, float rider)
    {
        float const c = std::cos(angle), s = std::sin(angle);
        float const world[] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        gLightcycleMaterial::Scope material(0, .8f, 1, -1.45f, 1.55f, .65f, .62f,
                                            0, 0, 1, world, false, 9, 10);
        REQUIRE(material.IsActive());
        glMultiTexCoord1f(GL_TEXTURE3, rider);
        BeginQuads();
        glNormal3f(.565685f, 0, .824621f);
        glVertex3f(-.5f, -.5f, 0);
        glVertex3f(.5f, -.5f, 0);
        glVertex3f(.5f, .5f, 0);
        glVertex3f(-.5f, .5f, 0);
        RenderEnd();
        return Red(32, 32);
    };
    int const dark = panel(0, 0);
    int const lit = panel(.7854f, 0);
    CHECK(lit > dark + 12);
    CHECK(lit < 75);
    CHECK(panel(.70f, 0) > dark + 8);
    CHECK(std::abs(panel(.7854f, 1) - panel(0, 1)) <= 2);
    CHECK(glGetError() == GL_NO_ERROR);
}
#endif
