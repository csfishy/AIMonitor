#pragma once
namespace pets {
// Rotation is about the nape, in degrees. Motion is sampled once per rendered
// frame so a high polling rate mouse doesn't change the weight of the pet.
struct Lift {
    LL pressed = 0, held = 0, dropped = 0, last = 0;
    float angle = 0, speed = 0, travel = 0, height = 0;
    long lastX = 0;
    bool left = false, impactPending = false;

    static constexpr int gripHeight = 95, impact = 112, duration = 384;
    bool longPress(LL now) const { return pressed && now - pressed >= 260; }
    bool landing(LL now) const { return dropped && now - dropped < duration; }
    void pick(LL now, POINT start) {
        held = last = now;
        dropped = 0;
        impactPending = false;
        lastX = start.x;
        angle = travel = height = 0;
        auto r = workArea(start);
        left = start.x > (r.left + r.right) / 2;
        speed = left ? -72.f : 72.f;
    }
    POINT follow(POINT start, POINT pointer, int dx, int dy, float z) {
        // Ease the nape under the pointer. A tiny adjustment or stationary
        // hold must not teleport the pet by the distance from click to nape.
        travel = max(travel, min(1.f, hypotf(float(dx), float(dy)) / (64 * z)));
        float f = travel * travel * (3 - 2 * travel);
        return {pointer.x + lroundf((start.x + dx - pointer.x) * (1 - f)),
                pointer.y + lroundf((start.y + dy - pointer.y) * (1 - f) + gripHeight * z * f)};
    }
    void release(LL now) {
        if (held) {
            dropped = now;
            impactPending = true;
        }
        pressed = held = 0;
    }
    void swing(LL now, long x, float z) {
        float t = clamp((now - last) * .001f, 0.f, .25f);
        last = now;
        // Exact damped spring solution. Rightward motion leaves the feet to the left.
        float c = cosf(12 * t), s = sinf(12 * t), decay = expf(-5 * t);
        float offset = (speed + 5 * angle) / 12;
        float a = decay * (angle * c + offset * s);
        speed = 12 * decay * (offset * c - angle * s) - 5 * a;
        angle = clamp(a + (x - lastX) * .23f / z, -21.f, 21.f);
        lastX = x;
    }
    float squash(LL now) const {
        if (!landing(now) || now - dropped < impact)
            return 0;
        float t = (now - dropped - impact) / float(duration - impact);
        return .12f * sinf(t * 6.283185f) * (1 - t) * (1 - t);
    }

    static int pose(LL elapsed) {
        // Two gentle alternating kicks, then paws tucked in for a short rest.
        constexpr int poses[] = {1, 0, 1, 2, 1, 0, 1, 2, 1, 1, 1};
        return poses[(elapsed / 145) % size(poses)];
    }
    void paint(Art &art, LL now, POINT at, float z, float x, float y) {
        bool carrying = held != 0;
        float progress = carrying ? min(1.f, (now - held) / 140.f) : (now - dropped) / float(impact);
        if (carrying) {
            height = 1 - powf(1 - progress, 3);
            swing(now, at.x, z);
        }
        float lift = carrying ? height : height * (1 - progress * progress);
        LL elapsed = carrying ? now - held : 0;
        float flutter = sinf(elapsed * .01083f) * (elapsed % 1595 < 1160 ? 4.f : 1.f);
        float tilt = (left ? -angle : angle) + 21 + flutter;
        float grip = y + 4 - gripHeight + 12 * (1 - lift);
        Transform side(Mat::Scale(left ? -1.f : 1.f, 1.f) * Mat::Translation(x, grip));
        {
            // The back of the neck stays underneath the pointer in every pose.
            Transform pivot(Mat::Rotation(tilt * lift));
            int frame = pose(elapsed);
            float nape = art.who ? 176.f : 184.f;
            constexpr float k = 136.f / 512;
            carried.paint(box(-nape * k, -216 * k, 136, 136), box(frame * 512.f, art.who * 512.f, 512, 512));
        }
        if (carrying && elapsed < 440) {
            float pop = elapsed / 440.f;
            float r = 5 * sinf(pop * 3.14159f);
            star(-28 - 9 * pop, -17 - 8 * pop, r);
            star(-18 - 6 * pop, -31 - 6 * pop, .72f * r, 0xfff5c0);
        }
    }
};
} // namespace pets
