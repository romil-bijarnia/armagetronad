// Optional offscreen renderer test. GPL version 2 or later.
#include "rGL.h"
#include "rSDL.h"

#if !defined(DEDICATED) && defined(HAVE_GLEW) && SDL_VERSION_ATLEAST(2, 0, 0)
#include "ConfItemTempValue.h"
#include "MockConsole.h"
#include "doctest.h"
#include "eAdvWall.h"
#include "gArenaBackdrop.h"
#include "gLegacyView.h"
#include "rBloom.h"
#include "rRender.h"
#include "rScreen.h"
#include "rViewport.h"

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
    int const left = Red(164, 173), right = Red(219, 173);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    rim(eRimPass::Solid, 14, 28);
    rim(eRimPass::Solid, 0, 14);
    CHECK(Red(164, 173) + 12 < left);
    CHECK(Red(219, 173) + 12 < right);
    rim(eRimPass::Lighting, 14, 28);
    rim(eRimPass::Lighting, 0, 14);
    CHECK(std::abs(Red(164, 173) - left) <= 2);
    CHECK(std::abs(Red(219, 173) - right) <= 2);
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
    CHECK(Red(192, 155) > 150);
    CHECK(draw() == initial);
    rCallbackBeforeScreenModeChange::Exec();
    CHECK(draw() == initial);
    glDeleteBuffers(2, buffers);
}

#endif
