// GPL-2.0-or-later.
#include "gImpactAnimation.h"
#include "doctest.h"
#include <cmath>
#include <limits>

namespace
{
using namespace gImpactAnimation;

TEST_CASE("A crash carries debris forward, then it settles and disappears")
{
    unsigned visible = 0, settled = 0;
    float travel = 0, fastTravel = 0;
    for (unsigned i = 0; i < FragmentCount; ++i)
    {
        auto const start = Sample(i, .2f, 20);
        auto const later = Sample(i, .6f, 20);
        if (start.Active() && later.Active())
        {
            ++visible;
            travel += later.along - start.along;
            fastTravel += Sample(i, .6f, 60).along - Sample(i, .2f, 60).along;
        }
        auto const a = Sample(i, 1.1f, 20), b = Sample(i, 1.2f, 20);
        if (a.Active() && b.Active() && a.spin == b.spin && a.along == b.along)
        {
            ++settled;
            CHECK(b.height < .25f);
            CHECK(b.fade < a.fade);
        }
        for (float age = 0; age < Duration; age += .05f)
        {
            auto const f = Sample(i, age, 60);
            if (!f.Active())
                continue;
            CHECK(f.height >= 0);
            CHECK(f.height < 4);
            CHECK(std::hypot(f.along, f.across) < 10);
        }
        CHECK_FALSE(Sample(i, Duration, 20).Active());
    }
    CHECK(visible >= 32);
    CHECK(travel > 0);
    CHECK(fastTravel > travel);
    CHECK(settled > 0);
}

TEST_CASE("The shell retains depth as the fragments spread")
{
    for (float age : {.48f, .56f, .64f})
    {
        float low = 10, high = -10;
        for (unsigned i = 0; i < FragmentCount; ++i)
        {
            auto const f = Sample(i, age, 20);
            if (f.Active())
            {
                low = std::min(low, f.along);
                high = std::max(high, f.along);
            }
        }
        CHECK(high - low > 1.5f);
    }
}

TEST_CASE("Tumbling shards stay above the glass and retain glowing cuts after the flash")
{
    unsigned glowing = 0, dark = 0, fine = 0, large = 0;
    for (unsigned i = 0; i < FragmentCount; ++i)
    {
        for (float t : {.05f, .3f, .65f, 1.2f, 1.7f})
        {
            auto const shard = Sample(i, t, 20);
            if (!shard.Active())
                continue;
            auto const reflected = Sample(i, t, 20);
            float extent = 0;
            for (unsigned j = 0; j < 5; ++j)
            {
                auto const& v = shard.corner[j];
                CHECK(shard.height + v.z >= 0);
                CHECK(v.x == reflected.corner[j].x);
                CHECK(v.z == reflected.corner[j].z);
                extent = std::max(extent, std::hypot(v.x, std::hypot(v.y, v.z)));
            }
            CHECK(extent < .25f);
            CHECK(shard.glow >= 0);
            CHECK(shard.glow <= 1);
            auto const image = ReflectedGlow(shard.glow, shard.height);
            CHECK(image >= 0);
            CHECK(image <= shard.glow * .5f);
            if (shard.glow > .6f)
            {
                CHECK(image > ReflectedGlow(shard.glow, shard.height + .25f));
                CHECK(image > ReflectedGlow(shard.glow - .15f, shard.height));
            }
            if (t == .65f)
            {
                glowing += shard.glow > .5f;
                dark += shard.glow < .2f;
                fine += extent < .05f;
                large += extent > .08f;
            }
        }
    }
    CHECK(glowing > 0);
    CHECK(dark > 0);
    CHECK(fine > large);
    CHECK(large > 0);
}

TEST_CASE("Wheel fragments separate on impact and sample identically for reflections")
{
    unsigned moving = 0;
    for (unsigned i = 0; i < RimFragmentCount; ++i)
    {
        auto const start = SampleRim(i, 0, 20, 1);
        auto const main = SampleRim(i, .3f, 20, 1);
        auto const mirror = SampleRim(i, .3f, 20, 1);
        if (start.Active() && main.Active() && main.along > start.along)
            ++moving;
        CHECK(main.height >= 0);
        CHECK(main.along == mirror.along);
        CHECK(main.pitch == mirror.pitch);
        CHECK_FALSE(SampleRim(i, Duration, 20, 1).Active());
    }
    CHECK(moving >= 8);
}

TEST_CASE("Invalid impact samples are invisible")
{
    CHECK_FALSE(Sample(FragmentCount, .2f, 20).Active());
    CHECK_FALSE(Sample(0, -.1f, 20).Active());
    CHECK_FALSE(Sample(0, std::numeric_limits<float>::quiet_NaN(), 20).Active());
    CHECK_FALSE(Sample(0, .2f, std::numeric_limits<float>::infinity()).Active());
    CHECK_FALSE(SampleRim(RimFragmentCount, .2f, 20, .7f).Active());
    CHECK_FALSE(SampleRim(0, .2f, 20, 0).Active());
    CHECK_FALSE(SampleRim(0, -.01f, 20, .7f).Active());
    CHECK_FALSE(SampleRim(0, .2f, 20, std::numeric_limits<float>::infinity()).Active());
}
} // namespace
