// Deterministic presentation sampling; never consumes simulation randomness.
// GPL-2.0-or-later.
#ifndef ARMAGETRON_IMPACT_ANIMATION_H
#define ARMAGETRON_IMPACT_ANIMATION_H
#include <algorithm>
#include <cmath>

namespace gImpactAnimation
{
constexpr unsigned FragmentCount = 360;
constexpr unsigned RimFragmentCount = 48;
constexpr float Duration = 1.9f;
inline float Hash(unsigned value)
{
    value = (value ^ (value >> 16)) * 0x7feb352du;
    value = (value ^ (value >> 15)) * 0x846ca68bu;
    return float((value ^ (value >> 16)) & 65535u) / 65535.f;
}
struct Fragment
{
    struct Point
    { float x, y, z; };
    Point corner[5] = {};
    float along = 0, across = 0, height = 0, spin = 0, fade = 0, glow = 0;
    bool Active() const { return fade > 0; }
};

// Only broken inlays light the glass. Their short, bright reflection
// follows the same tip as the visible shard, including through a bounce.
inline float ReflectedGlow(float glow, float height)
{
    float const heat = std::max(0.f, glow - .38f);
    return .78f * heat / (1.f + .58f * height * height);
}

// Solve the fall and one damped rebound from age alone. The same sample
// drives the main and reflected views, including when a replay seeks.
struct Flight
{
    float height;
    float motionTime;
};

inline Flight Fall(float start, float velocity, float time)
{
    constexpr float gravity = 9.6f;
    constexpr float restitution = .28f;
    start = std::max(0.f, start);
    float const landingSpeed = std::sqrt(velocity * velocity + 2 * gravity * start);
    float const landing = (velocity + landingSpeed) / gravity;
    if (time < landing)
        return {std::max(0.f, start + time * (velocity - .5f * gravity * time)), time};

    float const rebound = landingSpeed * restitution;
    float const elapsed = std::min(time - landing, 2 * rebound / gravity);
    // The clock for translation and rotation stops at the second landing.
    // Opacity still follows the actual age of the fragment.
    return {std::max(0.f, elapsed * (rebound - .5f * gravity * elapsed)), landing + elapsed * restitution};
}

inline Fragment Sample(unsigned index, float age, float speed)
{
    Fragment f;
    if (index >= FragmentCount || !std::isfinite(age) || age < 0 || age >= Duration || !std::isfinite(speed))
        return f;
    float h = Hash(index * 7 + 1), j = Hash(index * 7 + 2), k = Hash(index * 7 + 3);
    float life = .90f + .95f * Hash(index * 7 + 4);
    bool fine = index >= 112;
    float delay = index < 24 ? 0.f : .015f + .065f * h;
    if (fine)
        delay += .04f + .06f * k;
    life = std::min(life, Duration - delay);
    float t = age - delay;
    if (t < 0 || t >= life)
        return f;
    speed = std::max(0.f, std::min(70.f, speed));
    // Separate lift from the initial height, so the shell spreads into a
    // plume and the smallest chips rise through the larger pieces.
    float const lift = Hash(index * 7 + 7);
    Flight const flight = Fall(.15f + .95f * k, 1.15f + (fine ? 4.8f : 3.15f) * lift, t);
    float launch = 1 - std::exp(-flight.motionTime * 3.2f);
    // A finite impulse carries the incoming momentum, then drag slows it.
    // Pieces begin across the bike's volume behind the point of contact.
    // Draw the impulse independently of the starting position. Reusing h
    // makes every piece converge on one plane halfway through the burst.
    float impulse = Hash(index * 7 + 6);
    f.along = -.25f - 1.55f * h + launch * (speed * .085f + 2.5f * (impulse - .35f));
    f.across = (j - .5f) * .70f + (j - .5f) * launch * (3.2f + speed * .022f);
    f.fade = 1 - t / life;
    float const grain = Hash(index * 7 + 5);
    // Keep the contact point fixed while the settled shard fades.
    float const length = index < 18 ? .095f + .068f * grain : fine ? .012f + .036f * grain
                                                                 : .045f + .061f * grain;
    float const width = length * (.22f + .58f * Hash(index + 3401));
    float const thickness = length * (.095f + .23f * Hash(index + 4109));
    // Each flake has three broken edges and a shallow bevel on both sides.
    // Keeping the two peaks inside the triangle makes all six faces convex.
    float const tip = Hash(index + 5219) * 1.4f - .7f;
    float const notch = Hash(index + 6217) * .7f - .35f;
    f.corner[0] = {-length, -width, 0};
    f.corner[1] = {length, notch * width, 0};
    f.corner[2] = {tip * length, width, 0};
    f.corner[3] = {tip * length / 3, notch * width / 3, thickness};
    f.corner[4] = {tip * length / 3, notch * width / 3, -.68f * thickness};
    f.spin = index * 2.3999632f + flight.motionTime * (2.5f + 11.f * j);
    float const roll = 6.2831853f * grain + flight.motionTime * (3.f + 13.f * impulse);
    float const cs = std::cos(f.spin), sn = std::sin(f.spin);
    float const cr = std::cos(roll), sr = std::sin(roll);
    float bottom = 0;
    for (auto& v : f.corner)
    {
        float const across = v.y * cr - v.z * sr;
        v = {v.x * cs - across * sn, v.x * sn + across * cs, v.y * sr + v.z * cr};
        bottom = std::min(bottom, v.z);
    }
    f.height = flight.height - bottom;
    // Broken inlays cool more slowly than the unlit shell. The last few
    // sparks lose their light continuously even after their first bounce.
    float const heat = Hash(index + 7717);
    f.glow = (.09f + .91f * heat * (.58f + .42f * heat)) * std::min(1.f, 2.3f * f.fade);
    return f;
}

// Recognizable fragments retain the two wheel silhouettes at contact, then
// separate and tumble before the finer debris finishes dissolving. Coordinates
// use the same authored axles, emitter radius and -1.5 origin as the bike mesh.
struct RimFragment
{
    float along = 0, across = 0, height = 0, radius = 0, angle = 0, pitch = 0, roll = 0, fade = 0;
    bool Active() const { return fade > 0; }
};
inline RimFragment SampleRim(unsigned index, float age, float speed, float modelScale)
{
    RimFragment f;
    if (index >= RimFragmentCount || !std::isfinite(age) || age < 0 || age >= Duration ||
        !std::isfinite(speed) || !std::isfinite(modelScale) || modelScale <= 0)
        return f;
    unsigned sector = index % 12, ring = index / 12;
    bool front = ring >= 2;
    float side = ring % 2 ? 1.f : -1.f;
    float h = Hash(index * 11 + 1103), j = Hash(index * 11 + 1105), k = Hash(index * 11 + 1109);
    float delay = (front ? 0.f : .055f) + .035f * h;
    float t = std::max(0.f, age - delay);
    float life = .62f + .36f * j;
    if (t >= life)
        return f;
    speed = std::max(0.f, std::min(70.f, speed));
    f.angle = (sector + .5f) * (6.2831853f / 12.f);
    f.radius = .607f * modelScale;
    Flight const flight = Fall(.72f * modelScale + f.radius * std::sin(f.angle), 1.1f + 2.1f * k, t);
    float launch = 1 - std::exp(-flight.motionTime * 4.f);
    f.along = ((front ? 1.55f : -1.45f) - 1.5f) * modelScale + f.radius * std::cos(f.angle) + launch * (speed * .055f + .9f * (h - .25f));
    f.across = side * .446f * modelScale + launch * (side * (.35f + .60f * j) + .25f * (h - .5f));
    f.height = std::max(.035f, flight.height);
    f.pitch = flight.motionTime * launch * (2.f + 7.f * j) * (h > .5f ? 1.f : -1.f);
    f.roll = flight.motionTime * launch * (2.f + 6.f * k) * side;
    f.fade = 1 - t / life;
    return f;
}
} // namespace gImpactAnimation
#endif
