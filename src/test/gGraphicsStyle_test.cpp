#include "doctest.h"
#include "ConfItemTempValue.h"
#include "MockConsole.h"
#include "gGraphicsStyle.h"
#include "gStuff.h"
#include "tConfiguration.h"
#include "tRecorder.h"
#include "tRecorderInternal.h"

#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifndef DEDICATED
namespace
{
class ConfigRecording : public tRecording
{
public:
    std::ostringstream stream;
private:
    std::ostream& DoGetStream() override { return stream; }
};

struct StyleFixture
{
    MockConsole quiet;
    tCurrentAccessLevel owner{tAccessLevel_Owner, true};
    int mirror = 0, camera = 0;
    REAL intensity = .5f, softness = 0;
    tString cockpit{"Anonymous/standard-0.0.1.aacockpit.xml"};
    std::vector<std::unique_ptr<tConfItemBase>> frontendSettings;
    std::vector<std::unique_ptr<ConfItemTempValueBase>> saved;

    StyleFixture()
    {
        // The unit binary omits these frontend modules. Bind their configuration
        // dependencies using the same saved/unsaved setting types as production.
        if (!Item("CAMERA_CUSTOM_MOTION"))
            frontendSettings.emplace_back(new tSettingItem<int>("CAMERA_CUSTOM_MOTION", camera));
        if (!Item("FLOOR_MIRROR"))
            frontendSettings.emplace_back(new tConfItem<int>("FLOOR_MIRROR", mirror));
        if (!Item("FLOOR_REFLECTION_SOFTNESS"))
            frontendSettings.emplace_back(new tSettingItem<REAL>("FLOOR_REFLECTION_SOFTNESS", softness));
        if (!Item("BLOOM_INTENSITY"))
            frontendSettings.emplace_back(new tSettingItem<REAL>("BLOOM_INTENSITY", intensity));
        if (!Item("COCKPIT_FILE"))
            frontendSettings.emplace_back(new tConfItem<tString>("COCKPIT_FILE", cockpit));
        for (auto const& entry : tConfItemBase::GetConfItemMap())
        {
            std::string name = entry.first.c_str();
            bool appearance = name.find("GRAPHICS_PREF_") == 0 || name == "GRAPHICS_STYLE" ||
                              name == "CAMERA_CUSTOM_MOTION" || name == "BLACKLIGHT_VISUALS" || name == "MOVIEPACK" || name == "LIGHTCYCLE_SCALE" ||
                              name == "INDIVIDUAL_PLAYER_COLORS" || name == "COCKPIT_FILE" || name == "GRID_SIZE" ||
                              name.find("FLOOR_") == 0 || name.find("RIM_WALL_") == 0 || name.find("BLOOM") == 0 ||
                              name == "UPPER_SKY" || name == "LOWER_SKY" || name == "SKY_WOBBLE" ||
                              name == "MAX_FPS" || name == "ANTIALIAS_SAMPLES" || name == "LAST_ANTIALIAS_SAMPLES" ||
                              name == "ARMAGETRON_WINDOWSIZE_W" || name == "ARMAGETRON_WINDOWSIZE_H";
            if (appearance)
                saved.emplace_back(new ConfItemTempValueBase(name.c_str()));
        }
    }
    ~StyleFixture()
    {
        tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
        saved.clear();
        tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    }
    static tConfItemBase* Item(char const* name)
    {
        return tConfItemBase::FindConfigItem(tString(name));
    }
    static void Set(char const* name, char const* value)
    {
        REQUIRE(Item(name));
        std::istringstream input(value);
        Item(name)->ReadVal(input);
    }
    static std::string Value(char const* name)
    {
        REQUIRE(Item(name));
        std::ostringstream output;
        Item(name)->WriteVal(output);
        return output.str();
    }
    static std::string Save()
    {
        std::ostringstream all;
        tConfItemBase::SaveAll(all);
        // Replay only appearance/preferences; unrelated commands may affect I/O.
        std::istringstream input(all.str());
        std::string line, result;
        while (std::getline(input, line))
        {
            std::istringstream row(line);
            std::string key;
            row >> key;
            if (key.find("GRAPHICS_") == 0 || key == "BLACKLIGHT_VISUALS" || key == "MOVIEPACK" ||
                key == "FLOOR_MIRROR" || key == "COCKPIT_FILE")
                result += line + '\n';
        }
        return result;
    }
};
} // namespace

TEST_CASE("Legacy keeps the original smooth Custom camera and Classic uses Standard")
{
    StyleFixture fixture;
    sg_SelectGraphicsStyle(0);
    sg_SelectGraphicsStyle(1);
    CHECK(fixture.Value("CAMERA_CUSTOM_MOTION") == "1");
    sg_SelectGraphicsStyle(0);
    CHECK(fixture.Value("CAMERA_CUSTOM_MOTION") == "0");
}

TEST_CASE("Legacy floor reflections are opt-in and preserve the saved mirror settings")
{
    StyleFixture fixture;
    sg_SelectGraphicsStyle(0);
    fixture.Set("FLOOR_MIRROR", "2");
    fixture.Set("FLOOR_REFLECTION_SOFTNESS", "0.45");
    sg_SelectGraphicsStyle(1);
    CHECK(fixture.Value("FLOOR_MIRROR") == "0");
    CHECK(std::stof(fixture.Value("FLOOR_REFLECTION_SOFTNESS")) == doctest::Approx(0));

    tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
    std::istringstream user("GRAPHICS_STYLE 1\nGRAPHICS_PREF_FLOOR_MIRROR 2\n"
                            "GRAPHICS_PREF_FLOOR_REFLECTION_SOFTNESS 0.25\n");
    tConfItemBase::LoadAll(user);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::User);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Defaults);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    CHECK(fixture.Value("FLOOR_MIRROR") == "2");
    CHECK(std::stof(fixture.Value("FLOOR_REFLECTION_SOFTNESS")) == doctest::Approx(.25));
}

TEST_CASE("Graphics reconciliation and repeated selection preserve customized appearance")
{
    StyleFixture fixture;
    fixture.Set("BLACKLIGHT_VISUALS", "0");
    fixture.Set("MOVIEPACK", "0");
    sg_SelectGraphicsStyle(1);
    fixture.Set("FLOOR_MIRROR", "0");
    fixture.Set("BLOOM_INTENSITY", "0.73");
    fixture.Set("COCKPIT_FILE", "Local/custom-1.0.aacockpit.xml");
    auto customized = fixture.Save();

    sg_ApplyGraphicsStyle();
    CHECK(fixture.Save() == customized);
    sg_SelectGraphicsStyle(1);
    CHECK(fixture.Save() == customized);
    sg_SelectGraphicsStyle(99);
    CHECK(fixture.Save() == customized);
}

TEST_CASE("Appearance preferences survive loading resource defaults and explicit autoexec overrides")
{
    StyleFixture fixture;
    fixture.Set("BLACKLIGHT_VISUALS", "0");
    sg_SelectGraphicsStyle(1);
    fixture.Set("FLOOR_MIRROR", "2");
    fixture.Set("BLOOM_INTENSITY", "0.73");
    fixture.Set("GRID_SIZE", "31");
    fixture.Set("COCKPIT_FILE", "Local/custom-1.0.aacockpit.xml");
    std::string saved = fixture.Save();
    REQUIRE(saved.find("GRAPHICS_PREF_BLOOM_INTENSITY") != std::string::npos);

    fixture.Set("GRAPHICS_STYLE", "-1");
    fixture.Set("FLOOR_MIRROR", "0");
    fixture.Set("BLACKLIGHT_VISUALS", "0");
    fixture.Set("BLOOM_INTENSITY", "0.5");
    fixture.Set("GRID_SIZE", "1");
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
    std::istringstream input(saved);
    tConfItemBase::LoadAll(input);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::User);
    // Texture packs set these after user.cfg in the real startup sequence.
    fixture.Set("GRID_SIZE", "1");
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Defaults);
    CHECK(fixture.Value("FLOOR_MIRROR") == "2");
    CHECK(std::stof(fixture.Value("BLOOM_INTENSITY")) == doctest::Approx(.73));
    CHECK(fixture.Value("GRID_SIZE") == "31");
    CHECK(fixture.Value("COCKPIT_FILE") == "Local/custom-1.0.aacockpit.xml");

    fixture.Set("GRAPHICS_STYLE_DEFAULT", "1");
    CHECK(std::stof(fixture.Value("BLOOM_INTENSITY")) == doctest::Approx(.73));
    fixture.Set("BLOOM_INTENSITY", "0.31");
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    CHECK(std::stof(fixture.Value("BLOOM_INTENSITY")) == doctest::Approx(.31));
    CHECK(fixture.Value("BLACKLIGHT_VISUALS") == "1");
}

TEST_CASE("Moviepack overrides survive startup until the player changes graphics style")
{
    StyleFixture fixture;
    fixture.Set("BLACKLIGHT_VISUALS", "0");
    sg_SelectGraphicsStyle(1);
    fixture.Set("MOVIEPACK", "1");
    auto load = [](std::string const& config)
    {
        tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
        std::istringstream user(config);
        tConfItemBase::LoadAll(user);
        tCallbackConfigLoad::Exec(tConfigLoadPhase::User);
        tCallbackConfigLoad::Exec(tConfigLoadPhase::Defaults);
    };
    SUBCASE("Moviepack was enabled after choosing Legacy")
    {
        auto const saved = fixture.Save();
        fixture.Set("MOVIEPACK", "0");
        load(saved);
        CHECK(fixture.Value("MOVIEPACK") == "1");
    }
    SUBCASE("Existing user config has no graphics preference copies")
    {
        load("GRAPHICS_STYLE 0\nMOVIEPACK 1\n");
        CHECK(fixture.Value("MOVIEPACK") == "1");
    }
    SUBCASE("Classic uses its default until autoexec enables Moviepack")
    {
        load("GRAPHICS_STYLE 0\n");
        CHECK(fixture.Value("MOVIEPACK") == "0");
        std::istringstream autoexec("MOVIEPACK 1\n");
        tConfItemBase::LoadAll(autoexec);
    }
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    CHECK(fixture.Value("MOVIEPACK") == "1");
    sg_SelectGraphicsStyle(sg_blacklightVisuals ? 0 : 1);
    CHECK(fixture.Value("MOVIEPACK") == "0");
}

TEST_CASE("A sparse user config inherits all unspecified preset values")
{
    StyleFixture fixture;
    sg_SelectGraphicsStyle(0);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
    std::string cockpit = "Romil/blacklight-1.0.aacockpit.xml";
    std::string userSettings = "GRAPHICS_STYLE 1\nFLOOR_MIRROR 0\n";
    SUBCASE("Querying a value does not pin it")
    {
        userSettings += "COCKPIT_FILE\n";
    }
    SUBCASE("An explicit string equal to the built-in default is an override")
    {
        cockpit = "Anonymous/standard-0.0.1.aacockpit.xml";
        userSettings += "COCKPIT_FILE " + cockpit + "\n";
    }
    std::istringstream user(userSettings);
    tConfItemBase::LoadAll(user);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::User);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Defaults);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    CHECK(fixture.Value("COCKPIT_FILE") == cockpit);
    CHECK(fixture.Value("INDIVIDUAL_PLAYER_COLORS") == "1");
    CHECK(fixture.Value("FLOOR_MIRROR") == "0"); // Explicit, even though it matched Classic.
}

TEST_CASE("Startup playback applies the saved preset and reaches the following autoexec commands")
{
    StyleFixture fixture;
    int marker = 0;
    tConfItem<int> item("TEST_GRAPHICS_AUTOEXEC", marker);
    sg_SelectGraphicsStyle(1);
    fixture.Set("FLOOR_MIRROR", "0");
    auto const userConfig = fixture.Save();
    auto load = [&]()
    {
        tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
        std::istringstream user(userConfig);
        tConfItemBase::LoadAll(user, true);
        tCallbackConfigLoad::Exec(tConfigLoadPhase::User);
        tCallbackConfigLoad::Exec(tConfigLoadPhase::Defaults);
        std::istringstream autoexec("TEST_GRAPHICS_AUTOEXEC 37\n");
        tConfItemBase::LoadAll(autoexec, true);
        tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    };

    std::string recorded;
    {
        ConfigRecording recording;
        load();
        REQUIRE(marker == 37);
        tRecorder::Record("AFTER_GRAPHICS_STARTUP");
        tRecorder::Record("END");
        recorded = recording.stream.str();
    }
    sg_SelectGraphicsStyle(0);
    marker = 0;
    {
        tRecorderImp<tPlayback, std::istringstream> playback(recorded);
        playback.InitPlayback();
        load();
        CHECK(marker == 37);
        CHECK(fixture.Value("GRAPHICS_STYLE") == "1");
        CHECK(fixture.Value("FLOOR_MIRROR") == "0");
        CHECK(tRecorder::Playback("AFTER_GRAPHICS_STARTUP"));
    }
}

#if SDL_VERSION_ATLEAST(2, 0, 0)
TEST_CASE("Recording and playback keep current and fallback multisampling local")
{
    StyleFixture fixture;
    std::string recorded;
    {
        ConfigRecording recording;
        std::istringstream settings("ANTIALIAS_SAMPLES 8\nLAST_ANTIALIAS_SAMPLES 4\n");
        tConfItemBase::LoadAll(settings, true);
        CHECK(recording.stream.str().find("ANTIALIAS_SAMPLES") == std::string::npos);
        // Older demos can carry both settings. Playback must consume and ignore them.
        tRecorder::Record("CONFIG", tString("ANTIALIAS_SAMPLES 8"));
        tRecorder::Record("CONFIG", tString("LAST_ANTIALIAS_SAMPLES 4"));
        tRecorder::Record("AFTER_DISPLAY_SETTINGS");
        tRecorder::Record("END");
        recorded = recording.stream.str();
    }
    tRecorderImp<tPlayback, std::istringstream> playback(recorded);
    playback.InitPlayback();
    std::istringstream local("ANTIALIAS_SAMPLES 2\nLAST_ANTIALIAS_SAMPLES 0\n");
    tConfItemBase::LoadAll(local, true);
    tConfItemBase::LoadPlayback();
    CHECK(fixture.Value("ANTIALIAS_SAMPLES") == "2");
    CHECK(fixture.Value("LAST_ANTIALIAS_SAMPLES") == "0");
    CHECK(tRecorder::Playback("AFTER_DISPLAY_SETTINGS"));
}
#endif

TEST_CASE("Old flat startup recordings continue past the preset and preserve nested includes")
{
    StyleFixture fixture;
    int inner = 0, outer = 0, tail = 0;
    tConfItem<int> innerItem("TEST_INNER", inner), outerItem("TEST_OUTER", outer), tailItem("TEST_TAIL", tail);
    std::string recorded;
    {
        ConfigRecording recording;
        auto command = [](char const* line) { tRecorder::Record("CONFIG", tString(line)); };
        command("BLACKLIGHT_VISUALS 1");
        command("GRAPHICS_STYLE 1");
        tRecorder::Record("INCLUDE_END"); // End of the old startup callback's implicit include.
        command("SINCLUDE outer.cfg");
        command("SINCLUDE inner.cfg");
        command("TEST_INNER 1");
        tRecorder::Record("INCLUDE_END");
        command("TEST_OUTER 2");
        tRecorder::Record("INCLUDE_END");
        command("TEST_TAIL 3");
        tRecorder::Record("AFTER_GRAPHICS_STARTUP");
        tRecorder::Record("END");
        recorded = recording.stream.str();
    }
    tRecorderImp<tPlayback, std::istringstream> playback(recorded);
    playback.InitPlayback();
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::User);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Defaults);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    CHECK(inner == 1);
    CHECK(outer == 2);
    CHECK(tail == 3);
    CHECK(tRecorder::Playback("AFTER_GRAPHICS_STARTUP"));
}

TEST_CASE("Classic remains selected across old Legacy defaults and quality is unchanged")
{
    StyleFixture fixture;
    fixture.Set("MAX_FPS", "120");
    fixture.Set("ARMAGETRON_WINDOWSIZE_W", "3024");
    fixture.Set("ARMAGETRON_WINDOWSIZE_H", "1964");
#if SDL_VERSION_ATLEAST(2, 0, 0)
    fixture.Set("ANTIALIAS_SAMPLES", "4");
#endif
    sg_SelectGraphicsStyle(0);
    fixture.Set("GRAPHICS_STYLE_DEFAULT", "1");
    CHECK(fixture.Value("BLACKLIGHT_VISUALS") == "0");
    fixture.Set("BLACKLIGHT_VISUALS", "1");
    sg_ApplyGraphicsStyle();
    CHECK(fixture.Value("BLACKLIGHT_VISUALS") == "0");
    sg_SelectGraphicsStyle(1);
    CHECK(fixture.Value("BLACKLIGHT_VISUALS") == "1");
    CHECK(fixture.Value("MAX_FPS") == "120");
    CHECK(fixture.Value("ARMAGETRON_WINDOWSIZE_W") == "3024");
    CHECK(fixture.Value("ARMAGETRON_WINDOWSIZE_H") == "1964");
#if SDL_VERSION_ATLEAST(2, 0, 0)
    CHECK(fixture.Value("ANTIALIAS_SAMPLES") == "4");
#endif
}

TEST_CASE("A fallback style adopts preference persistence without resetting a later customization")
{
    StyleFixture fixture;
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Begin);
    fixture.Set("GRAPHICS_STYLE", "-1");
    fixture.Set("BLACKLIGHT_VISUALS", "0");
    tCallbackConfigLoad::Exec(tConfigLoadPhase::User);
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Defaults);
    fixture.Set("GRAPHICS_STYLE_DEFAULT", "1");
    fixture.Set("BLOOM_INTENSITY", "0.41");
    tCallbackConfigLoad::Exec(tConfigLoadPhase::Complete);
    CHECK(fixture.Value("GRAPHICS_STYLE") == "1");
    CHECK(fixture.Save().find("GRAPHICS_PREF_BLOOM_INTENSITY") != std::string::npos);
    fixture.Set("GRAPHICS_STYLE_DEFAULT", "1");
    CHECK(std::stof(fixture.Value("BLOOM_INTENSITY")) == doctest::Approx(.41));
}
#endif
