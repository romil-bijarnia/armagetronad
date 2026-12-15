#include "doctest.h"
#include "gLightcycleAsset.h"
#include "gLightcycleModel.h"
#include "gLightcycleProfile.h"
#include "tDirectories.h"

#include <fstream>
#include <iterator>
#include <sstream>

TEST_CASE("Lightcycle mesh rejects malformed data without losing a loaded model")
{
    tString path = tDirectories::Data().GetReadPath("models/lightcycle-authored.bin");
    std::ifstream input(static_cast<char const*>(path), std::ios::binary);
    REQUIRE(input.good());
    std::string bytes((std::istreambuf_iterator<char>(input)), {});
    gLightcycleAsset::Asset asset;
    std::istringstream valid(bytes);
    REQUIRE(gLightcycleAsset::Load(valid, asset));
    std::size_t count = 0;
    for (auto const& group : asset.parts)
        for (auto const& part : group)
            count += part.size();
    CHECK(count == 50540 * 3);
    auto const suitCount = asset.parts[3][5].size();
    CHECK(suitCount == 7740 * 3);
    CHECK_FALSE(asset.parts[1][3].empty());
    CHECK_FALSE(asset.parts[2][3].empty());

    auto reject = [&](std::string const& candidate)
    {
        std::istringstream stream(candidate);
        CHECK_FALSE(gLightcycleAsset::Load(stream, asset));
        CHECK(asset.parts[3][5].size() == suitCount);
    };
    reject(bytes.substr(0, bytes.size() - 1));
    reject(bytes + "unexpected trailing data");
    std::string corrupt = bytes;
    corrupt[0] = '?';
    reject(corrupt);
    corrupt = bytes;
    corrupt[40] = char(0xff);
    corrupt[41] = char(0xff);
    corrupt[42] = char(0xff);
    corrupt[43] = char(0x7f);
    reject(corrupt);
    // The first coordinate becomes a quiet NaN in little-endian IEEE 754.
    corrupt = bytes;
    corrupt[44] = 0;
    corrupt[45] = 0;
    corrupt[46] = char(0xc0);
    corrupt[47] = char(0x7f);
    reject(corrupt);
}

TEST_CASE("Lightcycle detail changes keep the same parts, axles and tyre contact")
{
    gLightcycleAsset::Asset reference;
    std::size_t previous = 0;
    for (char const* name : {"models/lightcycle-authored.bin", "models/lightcycle-sport.bin",
                             "models/lightcycle-race.bin", "models/lightcycle-distant.bin"})
    {
        CAPTURE(name);
        tString path = tDirectories::Data().GetReadPath(name);
        std::ifstream input(static_cast<char const*>(path), std::ios::binary);
        gLightcycleAsset::Asset asset;
        REQUIRE(gLightcycleAsset::Load(input, asset));
        // The two spare optical components drive the bank. Hold the grips
        // and pegs still while the shoulders and helmet move into the turn.
        bool grip[2] = {}, peg[2] = {}, shoulder[2] = {};
        bool pinned = true, bounded = true, visor = false;
        bool seam = false, fabric = false;
        bool tagged = true, helmet = false, brow = false;
        float shieldLow = 2, shieldHigh = 0;
        for (int material : {0, 5, 7})
            for (auto const& v : asset.parts[3][material])
            {
                int const side = v.position[1] > 0;
                float const x = v.position[0], y = std::abs(v.position[1]), z = v.position[2];
                float const travel = v.optical[2], roll = v.optical[3];
                // The distance field must include both the light seam and
                // unlit fabric, even on the coarsest rider.
                float const distance = v.optical[1];
                bounded &= distance >= 0 && distance <= .30f;
                if (material == 5)
                {
                    seam |= distance < .001f;
                    fabric |= distance > .09f;
                }
                bounded &= travel >= 0 && travel <= .16f && std::abs(roll) < .12f;
                if ((x > 1.04f && z < 1.03f) || x < -.75f)
                    pinned &= travel == 0 && roll == 0;
                if (std::hypot(x - 1.14f, z - .88f) < .08f && std::abs(y - .71f) < .11f)
                    grip[side] = true;
                if (std::hypot(x + .936f, z - .489f) < .035f && std::abs(y - .567f) < .07f)
                    peg[side] = true;
                if (x > .32f && x < .62f && y > .26f && z > 1.4f && travel > .08f && roll < 0)
                    shoulder[side] = true;
                // The helmet is rigid and rolls opposite the shoulders.
                // Every detail level needs a distinct shield and brow.
                float const tag = v.optical[0];
                if (roll > 0)
                {
                    tagged &= travel > .14f && (tag == 1 || (tag == -1 && material == 0));
                    helmet |= material == 0 && tag == 1;
                    brow |= material == 7 && tag == 1 && x > 1.10f;
                    if (tag == -1)
                    {
                        visor = true;
                        shieldLow = std::min(shieldLow, z);
                        shieldHigh = std::max(shieldHigh, z);
                    }
                }
                else
                    tagged &= tag == 0;
            }
        CHECK(bounded);
        CHECK(pinned);
        CHECK((grip[0] && grip[1]));
        CHECK((peg[0] && peg[1]));
        CHECK((shoulder[0] && shoulder[1]));
        CHECK(tagged);
        CHECK(helmet);
        CHECK(brow);
        CHECK(visor);
        CHECK(shieldHigh - shieldLow > .14f);
        CHECK(seam);
        CHECK(fabric);
        // The helmet stays just above the back disc, with room for the
        // visor above the tank. A distant rider must keep the same tuck.
        float crown = 0, disc = 0;
        for (auto const& v : asset.parts[3][0])
            crown = std::max(crown, v.position[2]);
        for (auto const& v : asset.parts[3][7])
            if (v.position[0] < .7f)
                disc = std::max(disc, v.position[2]);
        CHECK(crown > 1.73f);
        CHECK(crown < 1.77f);
        CHECK(crown - disc > .11f);
        CHECK(crown - disc < .15f);
        std::size_t count = 0;
        for (int wheel = 0; wheel < 2; ++wheel)
        {
            if (previous)
                CHECK(asset.centres[wheel] == reference.centres[wheel]);
            auto& tread = asset.parts[wheel + 1][3];
            float const height = asset.centres[wheel][2];
            CHECK(height == doctest::Approx(gLightcycleProfile::Radii[wheel]));
            gLightcycleAsset::FitTread(tread, height);
            float radius = 0;
            for (auto const& v : tread)
                radius = std::max(radius, std::hypot(v.position[0], v.position[2]));
            CHECK(radius == doctest::Approx(height).epsilon(.00001));
            // Each lens station must be circular about the rotation axis.
            // A single min/max radius check misses a wandering centre line.
            bool concentric = true, inner = false, outer = false;
            for (auto const& v : asset.parts[wheel + 1][7])
            {
                float const r = std::hypot(v.position[0], v.position[2]) *
                                gLightcycleProfile::Radii[0] / height;
                bool const inside = std::abs(r - .436f) < .00001f;
                bool const outside = std::abs(r - .502f) < .00001f;
                inner |= inside;
                outer |= outside;
                concentric &= inside || outside || std::abs(r - .462f) < .00001f || std::abs(r - .482f) < .00001f;
            }
            CHECK(inner);
            CHECK(outer);
            CHECK(concentric);
            bool flat = true;
            for (int slot : {2, 3, 7})
            {
                auto const& part = asset.parts[wheel + 1][slot];
                for (std::size_t i = 0; i < part.size(); i += 3)
                {
                    float const finish = part[i].optical[2];
                    flat &= finish == part[i + 1].optical[2] && finish == part[i + 2].optical[2];
                    if (slot == 3)
                        flat &= finish == 3 || finish == 4;
                    else if (slot == 2)
                        flat &= finish == 1 || finish == 2 || finish == 5;
                    else
                        flat &= finish == 0;
                }
            }
            CHECK(flat);
        }
        float extent = 0;
        for (unsigned group = 0; group < asset.parts.size(); ++group)
            for (unsigned material = 0; material < asset.parts[group].size(); ++material)
            {
                auto const& part = asset.parts[group][material];
                if (previous)
                    CHECK(part.empty() == reference.parts[group][material].empty());
                count += part.size();
                // The cube used by gCycle must include every bank angle
                // and the mirrored bike. A rotating wheel can extend by
                // its full radius beyond its axle in either X or Z.
                for (auto const& v : part)
                {
                    auto const& p = v.position;
                    float x = std::abs(p[0]), y = std::abs(p[1]), z = std::abs(p[2]);
                    if (group == 1 || group == 2)
                    {
                        auto const& centre = asset.centres[group - 1];
                        float const radius = std::hypot(x, z);
                        x = std::abs(centre[0]) + radius;
                        y += std::abs(centre[1]);
                        z = std::abs(centre[2]) + radius;
                    }
                    else if (group == 3)
                    {
                        // Include the rider's lateral shift and local roll
                        // around the spine before the whole bike banks.
                        float const sine = std::abs(v.optical[3]);
                        float const height = std::abs(p[2] - 1.5f);
                        z += sine * y + .5f * sine * sine * height;
                        y += std::abs(v.optical[2]) + sine * height;
                    }
                    extent = std::max(extent, std::max(x, std::hypot(y, z)));
                }
            }
        CHECK(extent < gLightcycleModel::VisibilityRadius);
        if (previous)
            CHECK(count < previous);
        previous = count;
        reference = std::move(asset);
    }
}
