// Optional offscreen renderer test. GPL version 2 or later.
#include "rGL.h"
#include "rSDL.h"

#if !defined(DEDICATED) && defined(HAVE_GLEW) && SDL_VERSION_ATLEAST(2, 0, 0)
#include "ConfItemTempValue.h"
#include "MockConsole.h"
#include "doctest.h"
#include "rBloom.h"
#include "rRender.h"
#include "rScreen.h"
#include "rViewport.h"

#include <cstdlib>

namespace
{
struct BloomContext
{
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    bool video = false, initialized = false;
    int oldWidth = sr_screenWidth, oldHeight = sr_screenHeight;
    bool oldOutput = sr_glOut, oldDither = sr_dither;

    void Open()
    {
        REQUIRE(SDL_InitSubSystem(SDL_INIT_VIDEO) == 0);
        video = true;
        window = SDL_CreateWindow("Bloom test", 0, 0, 384, 256, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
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
#endif
