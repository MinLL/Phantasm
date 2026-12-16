// Phantasm - native self-tests: MannequinCollisionCore (the body capsules an actor view's SMP springs stay out
// of, how a bone is turned out of one, the re-hung gravity, and the step that puts them together).
//
// Author: Severause

#include "MannequinCollisionCore.h"
#include "TestHarness.h"

#include <cmath>

namespace Phantasm::Tests
{
    void RunMannequinCollisionCoreTests()
    {
        namespace MC = Phantasm::MannequinCollisionCore;
        namespace MS = Phantasm::MannequinSpringCore;
        using MS::Vec3;
        const auto near = [](float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; };
        // How far inside a capsule the bone still is at its deepest (0 or less: clear).
        const auto depth = [](const MC::Capsule& k, Vec3 origin, Vec3 tip) {
            const MC::Closest n = MC::ClosestToAxis(k, origin, tip);
            return n.r - n.dist;
        };

        // 1. The body from a skeleton
        MC::Skeleton sk;
        const auto   put = [&](int j, Vec3 p, float scale = 1.0f) { sk.j[j] = MC::JointPose{ p, scale, true }; };
        put(MC::kPelvis, { 0, 0, 68 });
        put(MC::kSpine, { 0, 0, 72 });
        put(MC::kSpine2, { 0, 0, 91 });
        put(MC::kNeck, { 0, 0, 105 });
        put(MC::kHead, { 0, 0, 112 });
        put(MC::kThighL, { -6, 0, 66 });
        put(MC::kThighR, { 6, 0, 66 });
        put(MC::kCalfL, { -7, 0, 36 });
        put(MC::kCalfR, { 7, 0, 36 });
        put(MC::kFootL, { -7, 0, 8 });
        put(MC::kFootR, { 7, 0, 8 });
        put(MC::kUpperArmL, { -13, 0, 100 });
        put(MC::kUpperArmR, { 13, 0, 100 });
        put(MC::kForearmL, { -30, 0, 100 });
        put(MC::kForearmR, { 30, 0, 100 });
        put(MC::kHandL, { -45, 0, 100 });
        put(MC::kHandR, { 45, 0, 100 });
        MC::Body body;
        MC::BuildBody(sk, body);
        Check(body.count == 14, "collision: a whole humanoid skeleton gives fourteen capsules");
        Check(near(body.c[0].ra, MC::kThighTop) && near(body.c[0].rb, MC::kKnee) && near(body.c[0].a.z, 66.0f) && near(body.c[0].b.z, 36.0f),
              "collision: the thigh runs from the hip to the knee, thinner at the knee");
        const MC::Capsule& skull = body.c[body.count - 1];
        Check(near(skull.a.z, 112.0f + MC::kHeadFrom) && near(skull.b.z, 112.0f + MC::kHeadTo) && near(skull.ra, MC::kHeadRadius),
              "collision: the skull sits past the head joint on the line from the neck");
        MC::Skeleton legless = sk;
        legless.j[MC::kCalfL].has = false;
        MC::Body fewer;
        MC::BuildBody(legless, fewer);
        Check(fewer.count == 12, "collision: a missing joint leaves out the capsules that need it");
        MC::Skeleton big = sk;
        big.j[MC::kThighL].scale = 1.5f;
        MC::Body bigBody;
        MC::BuildBody(big, bigBody);
        Check(near(bigBody.c[0].ra, MC::kThighTop * 1.5f) && near(bigBody.c[0].rb, MC::kKnee), "collision: a radius grows with its joint's scale");
        MC::Body none;
        MC::BuildBody(MC::Skeleton{}, none);
        Check(none.count == 0, "collision: a skeleton with none of the joints has no body");

        // 2. Which bones collide
        Check(MC::IsBodyBone("NPC L Breast") && MC::IsBodyBone("NPC R Butt") && MC::IsBodyBone("HDT Belly") &&
                  MC::IsBodyBone("NPC L FrontThigh") && MC::IsBodyBone("npc r rearcalf [RrClf]"),
              "collision: a breast, buttock, belly or limb jiggle bone is the body's own");
        Check(!MC::IsBodyBone("SkirtFBone01") && !MC::IsBodyBone("hdtSSEPhysics_AutoRename_Armor_0000001a Cloak 03") &&
                  !MC::IsBodyBone("Hair_L_02") && !MC::IsBodyBone("Skirt Thigh L 02"),
              "collision: a skirt, cloak or hair bone is not");

        // 3. Turning a bone out of a capsule
        MC::Body one;
        one.count = 1;
        one.c[0]  = MC::Capsule{ { -20, 0, 0 }, { 20, 0, 0 }, 5.0f, 5.0f };   // along X
        // Beside the capsule, its tip inside: turned off it the way it leans.
        Vec3       o{ 0, 9, 4 };
        Vec3       tip{ 0, 3, -2 };
        const float len = MS::Length(tip - o);
        Check(MC::CollideTip(o, tip, one) && depth(one.c[0], o, tip) < 0.05f && near(MS::Length(tip - o), len, 1e-2f) && tip.y > 3.0f,
              "collision: a tip inside a capsule is turned out of it at the bone's length");
        Vec3 clear{ 0, 12, -8 };
        Check(!MC::CollideTip({ 0, 12, 4 }, clear, one) && near(clear.y, 12.0f) && near(clear.z, -8.0f),
              "collision: a bone clear of the body is not moved");
        // Both ends outside, the middle through it.
        Vec3 across{ 0, -8, -4 };
        Check(MC::CollideTip({ 0, 6, 4.5f }, across, one) && depth(one.c[0], { 0, 6, 4.5f }, across) < 0.05f,
              "collision: a bone whose ends are outside but which passes through is turned clear");
        // Rooted in the body, and out of reach.
        Vec3 rooted{ 0, 4, 0 };
        Check(!MC::CollideTip({ 0, 1, 0 }, rooted, one), "collision: a bone rooted deep in a capsule is left alone");
        Vec3 far{ 0, 40, 0 };
        Check(!MC::CollideTip({ 0, 50, 0 }, far, one), "collision: a capsule out of the bone's reach is skipped");
        // Hanging from above straight across the axis: laid over the capsule toward its far end, on the origin's side.
        MC::Body thigh;
        thigh.count = 1;
        thigh.c[0]  = MC::Capsule{ { 0, 0, 0 }, { 0, 40, 0 }, 6.5f, 4.3f };   // a thigh raised level, hip at the origin
        const Vec3 waist{ 0, 5, 8 };
        Vec3       skirt{ 0, 5, -3 };
        Check(MC::CollideTip(waist, skirt, thigh) && skirt.z > 0.0f && skirt.y > 12.0f && depth(thigh.c[0], waist, skirt) < 0.05f &&
                  near(MS::Length(skirt - waist), 11.0f, 1e-2f),
              "collision: a bone hanging across a raised limb is laid over it, toward the knee");
        Vec3 beside{ 5.5f, 5, -3 };   // the next column over, just grazing the limb
        Check(MC::CollideTip({ 5.5f, 5, 8 }, beside, thigh) && beside.x > 5.5f && beside.z < 0.0f,
              "collision: one that only grazes it hangs on beside it");
        Vec3 nan{ std::nanf(""), 0, 0 };
        Check(!MC::CollideTip(waist, nan, thigh), "collision: a tip that is not a number is not moved");

        // 4. Gravity
        const Vec3 up = MC::HangAccel({ 0, 0, -1 }, 10.0f, 50.0f);
        Check(near(MS::Length(up), 0.0f), "gravity: an upright bone gets none");
        const Vec3 lying = MC::HangAccel({ 0, 1, 0 }, 10.0f, 50.0f);   // tipped on its back: what was down now points along +Y
        Check(lying.z < 0.0f && lying.y < 0.0f && near(lying.z, -50.0f * 10.0f * MC::kHangShare),
              "gravity: a bone tipped over is pulled from its old down toward the ground");
        // The plain spring with an acceleration: it rests where the two cancel, pressed against the cone if need be.
        const MS::SpringParams wide{ 50.0f, 6.0f, 1.2f };
        MS::SpringState        g;
        const Vec3             go{ 0, 0, 100 };
        const Vec3             gt{ 0, 10, 100 };   // a 10u bone the pose holds level
        Check(!MS::Step(g, go, gt, wide, 1.0f / 60.0f, lying) && g.tip.z < 99.0f && near(MS::Length(g.tip - go), 10.0f, 1e-2f),
              "gravity: a first step rests the tip already hanging");
        bool movingG = true;
        for (int i = 0; i < 900 && movingG; ++i) movingG = MS::Step(g, go, gt, wide, 1.0f / 60.0f, lying);
        Check(!movingG && g.tip.z < 99.0f, "gravity: the spring comes to rest hanging");
        const MS::SpringParams tight{ 50.0f, 6.0f, 0.2f };
        MS::SpringState        gc;
        MS::Step(gc, go, gt, tight, 1.0f / 60.0f, lying);
        bool movingC = true;
        for (int i = 0; i < 900 && movingC; ++i) movingC = MS::Step(gc, go, gt, tight, 1.0f / 60.0f, lying);
        const float tilt = std::acos(MS::Dot(gc.tip - go, gt - go) / 100.0f);
        Check(!movingC && tilt <= 0.2f + 1e-3f && tilt > 0.19f, "gravity: pressed against its cone it rests at the edge");

        // 5. The step
        const MS::SpringParams cloth{ 50.0f, 6.0f, 0.4f };
        // A first step with the rest tip inside the limb rests it clear (a still).
        MS::SpringState s;
        Check(!MC::Step(s, waist, { 0, 5, -3 }, cloth, 1.0f / 60.0f, {}, &thigh) && s.primed && depth(thigh.c[0], waist, s.tip) < 0.05f,
              "step: a first step rests the tip clear of the body");
        // Held there, it stays clear every frame and comes to rest.
        bool inside = false, movingS = true;
        for (int i = 0; i < 900 && movingS; ++i) {
            movingS = MC::Step(s, waist, { 0, 5, -3 }, cloth, 1.0f / 60.0f, {}, &thigh);
            inside  = inside || depth(thigh.c[0], waist, s.tip) > 0.05f;
        }
        Check(!inside && !movingS, "step: a tip held on the body never sinks in and comes to rest");
        // A limb that comes up under a hanging bone carries it along.
        MS::SpringState r;
        MC::Body        rising = thigh;
        const Vec3      hang{ 0, 6, -3 };
        bool            sank = false;
        for (int i = 0; i <= 60; ++i) {
            const float a = 1.5708f * (1.0f - static_cast<float>(i) / 60.0f);   // from hanging straight down to level
            rising.c[0].b = Vec3{ 0, 40.0f * std::cos(a), -40.0f * std::sin(a) };
            MC::Step(r, waist, hang, cloth, 1.0f / 60.0f, {}, &rising);
            sank = sank || depth(rising.c[0], waist, r.tip) > 0.05f;
        }
        Check(!sank && r.tip.z > 0.0f, "step: a limb raised under a hanging bone lifts it and never passes through");
        // Turned no further than the collision limit.
        const float turned = std::acos(std::clamp(MS::Dot(r.tip - waist, hang - waist) / (MS::Length(r.tip - waist) * MS::Length(hang - waist)), -1.0f, 1.0f));
        Check(turned <= MC::kCollideMaxAngle + 1e-3f, "step: collision turns a bone no further than its limit");
        // No body: the plain spring.
        MS::SpringState a1, a2;
        MC::Step(a1, waist, { 0, 5, -3 }, cloth, 1.0f / 60.0f, {}, nullptr);
        MS::Step(a2, waist, { 0, 5, -3 }, cloth, 1.0f / 60.0f);
        const bool m1 = MC::Step(a1, waist, { 0, 9, -2 }, cloth, 1.0f / 60.0f, {}, &none);
        const bool m2 = MS::Step(a2, waist, { 0, 9, -2 }, cloth, 1.0f / 60.0f);
        Check(m1 == m2 && near(a1.tip.y, a2.tip.y) && near(a1.tip.z, a2.tip.z), "step: without a body it is the plain spring");
    }
}
