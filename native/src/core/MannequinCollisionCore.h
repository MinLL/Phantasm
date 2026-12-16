#pragma once

// Phantasm - MannequinCollisionCore: keeps the actor view's SMP springs (MannequinSpringCore) out of the body and
// lets them hang, engine-free (native/build.ps1 -Tests). The view cannot run SMP's collision meshes, so the body is
// a few tapered capsules between the drawn skeleton's joints (BuildBody), and a spring's tip that ends up inside one
// is turned out of it about the bone's own position (CollideTip). Gravity is the difference between down now and
// down as the bone's authored shape carries it (HangAccel): a piece hangs as it was made while its bone is upright
// and falls toward the ground as the pose tips it over. Humanoid skeletons only: a skeleton without the joints
// named here gets no capsule, and its springs move as before.
//
// Author: Severause

#include "MannequinSpringCore.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace Phantasm::MannequinCollisionCore
{
    namespace MS = MannequinSpringCore;
    using MS::Vec3;

    // ── The body ──

    /// A capsule whose radius runs from ra at a to rb at b.
    struct Capsule
    {
        Vec3  a, b;
        float ra = 0.0f, rb = 0.0f;
    };

    inline constexpr int kMaxCapsules = 16;

    struct Body
    {
        Capsule c[kMaxCapsules];
        int     count = 0;
    };

    enum Joint : int
    {
        kPelvis, kSpine, kSpine2, kNeck, kHead,
        kThighL, kThighR, kCalfL, kCalfR, kFootL, kFootR,
        kUpperArmL, kUpperArmR, kForearmL, kForearmR, kHandL, kHandR,
        kJointCount
    };

    /// The skeleton nodes the joints are read from, by Joint.
    inline constexpr std::string_view kJointNames[kJointCount] = {
        "NPC Pelvis [Pelv]",    "NPC Spine [Spn0]",     "NPC Spine2 [Spn2]",   "NPC Neck [Neck]",     "NPC Head [Head]",
        "NPC L Thigh [LThg]",   "NPC R Thigh [RThg]",   "NPC L Calf [LClf]",   "NPC R Calf [RClf]",   "NPC L Foot [Lft ]",
        "NPC R Foot [Rft ]",    "NPC L UpperArm [LUar]", "NPC R UpperArm [RUar]", "NPC L Forearm [LLar]", "NPC R Forearm [RLar]",
        "NPC L Hand [LHnd]",    "NPC R Hand [RHnd]",
    };

    struct JointPose
    {
        Vec3  p;
        float scale = 1.0f;    ///< the node's world scale: the radii grow with it
        bool  has   = false;
    };

    struct Skeleton
    {
        JointPose j[kJointCount];
    };

    // Radii in game units at scale 1, on the lean side of a body: a bone pushed out to them lies on or just under
    // the skin, so a piece that already clears the body is not moved.
    inline constexpr float kThighTop = 6.5f, kKnee = 4.3f, kAnkle = 2.8f;
    inline constexpr float kHip = 6.5f, kWaist = 6.5f, kChest = 7.0f, kShoulder = 5.5f;
    inline constexpr float kNeckRadius = 3.2f, kHeadRadius = 4.8f;
    inline constexpr float kUpperArm = 3.6f, kElbow = 3.0f, kWrist = 2.2f;
    /// The skull, along the line from the neck through the head joint: from kHeadFrom to kHeadTo past the joint.
    inline constexpr float kHeadFrom = 2.5f, kHeadTo = 6.0f;

    /// The body's capsules from the joints the skeleton has; a capsule missing a joint is left out.
    inline void BuildBody(const Skeleton& sk, Body& out) noexcept
    {
        out.count      = 0;
        const auto add = [&](int a, int b, float ra, float rb) {
            const JointPose& ja = sk.j[a];
            const JointPose& jb = sk.j[b];
            if (!ja.has || !jb.has || out.count >= kMaxCapsules) return;
            out.c[out.count++] = Capsule{ ja.p, jb.p, ra * ja.scale, rb * jb.scale };
        };
        add(kThighL, kCalfL, kThighTop, kKnee);
        add(kThighR, kCalfR, kThighTop, kKnee);
        add(kCalfL, kFootL, kKnee, kAnkle);
        add(kCalfR, kFootR, kKnee, kAnkle);
        add(kThighL, kThighR, kHip, kHip);
        add(kSpine, kSpine2, kWaist, kChest);
        add(kSpine2, kNeck, kChest, kNeckRadius);
        add(kUpperArmL, kUpperArmR, kShoulder, kShoulder);
        add(kNeck, kHead, kNeckRadius, kNeckRadius);
        add(kUpperArmL, kForearmL, kUpperArm, kElbow);
        add(kUpperArmR, kForearmR, kUpperArm, kElbow);
        add(kForearmL, kHandL, kElbow, kWrist);
        add(kForearmR, kHandR, kElbow, kWrist);
        const JointPose& neck = sk.j[kNeck];
        const JointPose& head = sk.j[kHead];
        if (neck.has && head.has && out.count < kMaxCapsules) {
            const Vec3  up = head.p - neck.p;
            const float l  = MS::Length(up);
            if (l > 1e-3f) {
                const Vec3  u = up * (1.0f / l);
                const float s = head.scale;
                out.c[out.count++] = Capsule{ head.p + u * (kHeadFrom * s), head.p + u * (kHeadTo * s), kHeadRadius * s, kHeadRadius * s };
            }
        }
    }

    // ── Which bones collide ──

    /// A bone that is part of the body itself (a breast, belly or buttock an SMP body simulates): it lives inside
    /// the capsules and is never pushed out of them. Any case.
    inline bool IsBodyBone(std::string_view name) noexcept
    {
        const auto has = [&](std::string_view word) {
            if (word.size() > name.size()) return false;
            for (std::size_t i = 0; i + word.size() <= name.size(); ++i) {
                std::size_t k = 0;
                while (k < word.size()) {
                    const char c = name[i + k];
                    if (((c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c) != word[k]) break;
                    ++k;
                }
                if (k == word.size()) return true;
            }
            return false;
        };
        for (std::string_view w : { "breast", "butt", "belly", "pussy", "clit", "vagina", "labia", "anus", "genital", "scrot", "schlong" }) {
            if (has(w)) return true;
        }
        // The skeleton's own jiggle bones on a limb (NPC L FrontThigh, NPC R RearCalf), not a skirt bone named for one.
        return has("npc ") && (has("thigh") || has("calf"));
    }

    // ── Collision ──

    /// A bone whose own position is nearer a capsule's axis than this share of its radius is rooted in the body
    /// there (a collar bone, a strap): that capsule leaves it alone.
    inline constexpr float kRootedInside = 0.6f;
    /// Collision may turn a bone this far from its rest direction (radians), past the cone its constraint gives: a
    /// skirt over a raised thigh turns about a right angle.
    inline constexpr float kCollideMaxAngle = 1.4f;
    /// A bone hanging from outside a capsule that passes nearer its axis than this share of the radius is laid along
    /// the capsule; a shallower pass is turned off it sideways (hair behind a shoulder).
    inline constexpr float kLaidOverDepth = 0.7f;
    /// The share of its speed a tip keeps while it slides on the body, per step.
    inline constexpr float kSlideKeep = 0.8f;

    struct Nearest
    {
        Vec3  c;             ///< the nearest point of the capsule's axis
        Vec3  d;             ///< from c to the point
        float dist = 0.0f;   ///< |d|
        float r    = 0.0f;   ///< the capsule's radius at c
        float t    = 0.0f;   ///< where c lies on the axis, 0 at a to 1 at b
    };

    inline Nearest NearestOn(const Capsule& k, Vec3 p) noexcept
    {
        Nearest     n;
        const Vec3  ab = k.b - k.a;
        const float l2 = MS::Dot(ab, ab);
        n.t    = l2 > 1e-8f ? std::clamp(MS::Dot(p - k.a, ab) / l2, 0.0f, 1.0f) : 0.0f;
        n.c    = k.a + ab * n.t;
        n.r    = k.ra + (k.rb - k.ra) * n.t;
        n.d    = p - n.c;
        n.dist = MS::Length(n.d);
        return n;
    }

    /// The nearest points of the bone (origin to tip) and a capsule's axis: f along the bone, t along the axis.
    struct Closest
    {
        Vec3  onBone, onAxis;
        float f = 0.0f, t = 0.0f;
        float dist = 0.0f;
        float r    = 0.0f;   ///< the capsule's radius at onAxis
    };

    inline Closest ClosestToAxis(const Capsule& k, Vec3 origin, Vec3 tip) noexcept
    {
        const Vec3  d1 = tip - origin, d2 = k.b - k.a, w = origin - k.a;
        const float a = MS::Dot(d1, d1), e = MS::Dot(d2, d2), fw = MS::Dot(d2, w);
        float       s = 0.0f, t = 0.0f;
        if (a <= 1e-8f && e <= 1e-8f) {
        } else if (a <= 1e-8f) {
            t = std::clamp(fw / e, 0.0f, 1.0f);
        } else {
            const float c = MS::Dot(d1, w);
            if (e <= 1e-8f) {
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else {
                const float b = MS::Dot(d1, d2), den = a * e - b * b;
                s = den > 1e-8f ? std::clamp((b * fw - c * e) / den, 0.0f, 1.0f) : 0.0f;
                t = (b * s + fw) / e;
                if (t < 0.0f) {
                    t = 0.0f;
                    s = std::clamp(-c / a, 0.0f, 1.0f);
                } else if (t > 1.0f) {
                    t = 1.0f;
                    s = std::clamp((b - c) / a, 0.0f, 1.0f);
                }
            }
        }
        Closest out;
        out.f      = s;
        out.t      = t;
        out.onBone = origin + d1 * s;
        out.onAxis = k.a + d2 * t;
        out.dist   = MS::Length(out.onBone - out.onAxis);
        out.r      = k.ra + (k.rb - k.ra) * t;
        return out;
    }

    /// Turns the bone (origin to tip, its length kept) about its origin until no part of it is inside a capsule.
    /// A bone that passes a capsule is turned off it the way it leans. One that hangs from outside the capsule
    /// across its axis (a skirt's bone over a raised thigh) is laid along the capsule on its origin's side, toward
    /// the capsule's far end, so a piece hanging from above a limb lies over it and is not parted around it.
    /// Returns whether the tip was moved.
    inline bool CollideTip(Vec3 origin, Vec3& tip, const Body& body) noexcept
    {
        const float len = MS::Length(tip - origin);
        if (!(len > 1e-4f) || !std::isfinite(len)) return false;
        bool hit = false;
        for (int iter = 0; iter < 3; ++iter) {
            bool any = false;
            for (int ci = 0; ci < body.count; ++ci) {
                const Capsule& k = body.c[ci];
                const Nearest  o = NearestOn(k, origin);
                if (o.dist > len + (std::max)(k.ra, k.rb)) continue;   // out of the bone's reach
                if (o.dist < o.r * kRootedInside) continue;
                const Closest n = ClosestToAxis(k, origin, tip);
                if (n.dist >= n.r - 1e-3f) continue;
                if (n.f * len < 0.25f) continue;   // inside at its own origin: turning it cannot clear it
                const bool sided = o.dist >= o.r && o.t > 0.0f && o.t < 1.0f;
                const Vec3 side  = sided ? o.d * (1.0f / o.dist) : Vec3{};
                Vec3       dir   = n.dist > 1e-3f ? (n.onBone - n.onAxis) * (1.0f / n.dist) : Vec3{};
                Vec3       to;
                if (sided && n.dist < n.r * kLaidOverDepth && MS::Dot(dir, side) < 0.3f && MS::Dot(tip - o.c, side) < o.r) {
                    // Laid along the capsule: its tip as far above the axis as the capsule is thick.
                    Vec3        along = k.b - k.a;
                    const float la    = MS::Length(along);
                    if (!(la > 1e-4f)) continue;
                    along            = along * ((o.t < 0.5f ? 1.0f : -1.0f) / la);
                    const float sink = std::clamp((o.dist - o.r) / len, 0.0f, 1.0f);
                    to               = along * std::sqrt(1.0f - sink * sink) - side * sink;
                } else {
                    if (MS::Dot(dir, dir) < 0.5f) continue;   // through the axis with no side to leave by
                    to = n.onAxis + dir * n.r - origin;
                }
                const float lt = MS::Length(to);
                if (!(lt > 1e-6f) || !std::isfinite(lt)) continue;
                tip = origin + to * (len / lt);
                any = hit = true;
            }
            if (!any) break;
        }
        return hit;
    }

    // ── Gravity ──

    /// How much of the turn toward the ground a piece takes: all of it would drop a lying figure's clothes through
    /// the floor the view does not have.
    inline constexpr float kHangShare = 0.6f;

    /// The acceleration that re-hangs a bone of length len: `authoredDown` is the unit direction that was down
    /// when the piece was made, as the bone's rest carries it now. Zero while the bone is upright; a bone tipped
    /// over settles turned toward the ground by kHangShare of the tilt (before its cone and the body stop it).
    inline Vec3 HangAccel(Vec3 authoredDown, float len, float stiffness) noexcept
    {
        const Vec3 a = (Vec3{ 0.0f, 0.0f, -1.0f } - authoredDown) * (stiffness * len * kHangShare);
        return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z) ? a : Vec3{};
    }

    // ── The step ──

    /// MannequinSpringCore::Step, then the body: a tip inside a capsule is turned out of it (at most
    /// kCollideMaxAngle from rest, or the spring's own cone when that is wider) and loses its speed into the body.
    /// A step that rests the spring rests it clear of the body. `body` null or empty: the plain step. Returns
    /// whether the spring is still moving; a tip lying still on the body is at rest.
    inline bool Step(MS::SpringState& s, Vec3 origin, Vec3 target, MS::SpringParams p, float dt, Vec3 accel, const Body* body) noexcept
    {
        const bool reset  = MS::Resets(s, p, dt);
        const Vec3 before = s.tip;
        const bool moving = MS::Step(s, origin, target, p, dt, accel);
        if (!body || body->count <= 0) return moving;
        const Vec3 free = s.tip;
        if (!CollideTip(origin, s.tip, *body)) return moving;
        s.tip = origin + MS::ClampToCone(s.tip - origin, target - origin, (std::max)(p.maxAngle, kCollideMaxAngle));
        if (!std::isfinite(s.tip.x) || !std::isfinite(s.tip.y) || !std::isfinite(s.tip.z)) {
            s.tip = free;
            return moving;
        }
        if (reset) return false;
        const Vec3  push = s.tip - free;
        const float lp   = MS::Length(push);
        if (lp > 1e-6f) {
            const Vec3  n  = push * (1.0f / lp);
            const float vn = MS::Dot(s.vel, n);
            if (vn < 0.0f) s.vel = s.vel - n * vn;
        }
        s.vel = s.vel * kSlideKeep;
        if (MS::Length(s.tip - before) < MS::kHeldStill) {
            s.vel = {};
            return false;
        }
        return true;
    }
}
