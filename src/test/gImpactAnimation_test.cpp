// GPL-2.0-or-later.
#include "gImpactAnimation.h"
#include "doctest.h"
#include <cmath>
#include <limits>

namespace
{
using namespace gImpactAnimation;

// Sample a whole crash so changes to the launch order, mesh or individual
// lifetimes do not require updating expected poses.
template<class SamplePiece>
void CheckDebris(unsigned count, SamplePiece sample)
{
    constexpr float maxRange = 10; // Keep the burst local to the collision.
    constexpr unsigned steps = 60;
    unsigned visible = 0, settled = 0;
    bool bounded = true, vanished = true;
    float forward = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        auto previous = sample(i, 0);
        bool seen = previous.Active(), atRest = false;
        for (unsigned step = 1; step < steps; ++step)
        {
            auto const piece = sample(i, Duration * step / steps);
            if (piece.Active())
            {
                seen = true;
                bounded &= piece.height >= 0 && std::hypot(piece.along, piece.across, piece.height) < maxRange;
                if (previous.Active())
                {
                    forward += piece.along - previous.along;
                    atRest = piece.along == previous.along && piece.across == previous.across &&
                             piece.height == previous.height && piece.fade < previous.fade;
                }
            }
            previous = piece;
        }
        visible += seen;
        settled += atRest;
        vanished &= !sample(i, Duration).Active();
    }
    CHECK(visible >= 12);
    CHECK(forward > 0);
    CHECK(bounded);
    CHECK(settled > 0);
    CHECK(vanished);
}

TEST_CASE("Impact debris travels forward, settles and disappears")
{
    constexpr float speed = 20;
    SUBCASE("Body")
    {
        CheckDebris(FragmentCount, [](unsigned i, float age) { return Sample(i, age, speed); });
    }
    SUBCASE("Rims")
    {
        CheckDebris(RimFragmentCount, [](unsigned i, float age) { return SampleRim(i, age, speed, 1); });
    }
}

TEST_CASE("Rotated impact shards stay above the floor and cast fading reflections")
{
    bool touched = false, reflected = false;
    for (unsigned i = 0; i < FragmentCount; ++i)
    {
        for (unsigned step = 0; step < 60; ++step)
        {
            auto const shard = Sample(i, Duration * step / 60, 20);
            if (!shard.Active())
                continue;
            for (auto const& corner : shard.corner)
            {
                float const height = shard.height + corner.z;
                REQUIRE(height >= 0);
                touched |= height == 0;
            }
            float const image = ReflectedGlow(shard.glow, shard.height);
            if (image > 0)
            {
                reflected = true;
                CHECK(image < shard.glow);
                CHECK(ReflectedGlow(shard.glow, shard.height + 1) < image);
                CHECK(ReflectedGlow(shard.glow * .5f, shard.height) < image);
            }
        }
    }
    CHECK(touched);
    CHECK(reflected);
}

TEST_CASE("Invalid impact inputs produce no visible debris")
{
    // Test the index after delayed fragments would have launched.
    CHECK_FALSE(Sample(FragmentCount, Duration / 4, 20).Active());
    CHECK_FALSE(Sample(0, -1, 20).Active());
    CHECK_FALSE(Sample(0, std::numeric_limits<float>::quiet_NaN(), 20).Active());
    CHECK_FALSE(Sample(0, 0, std::numeric_limits<float>::infinity()).Active());
    CHECK_FALSE(SampleRim(RimFragmentCount, 0, 20, 1).Active());
    CHECK_FALSE(SampleRim(0, -1, 20, 1).Active());
    CHECK_FALSE(SampleRim(0, 0, 20, 0).Active());
    CHECK_FALSE(SampleRim(0, 0, 20, std::numeric_limits<float>::infinity()).Active());
}
} // namespace
