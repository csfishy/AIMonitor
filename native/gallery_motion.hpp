#pragma once

namespace gallery {
enum class Purpose { Install, Preview, Trial, Update };

// One verified in-memory pack per visit. Installation explicitly promotes
// these same bytes and textures, without fetching a second copy.
struct Prepared {
    packs::Files data;
    shared_ptr<packs::Art> art;
    S hash;
    bool matches;
};

struct Showcase {
    struct Scene {
        S key;
        LL duration;
        int job = 0;
    };
    unique_ptr<pets::Pet> actor;
    vector<Scene> scenes;
    int index = 0;
    LL elapsed = 0, last = 0;
    bool paused = false;

    shared_ptr<packs::Art> art() const { return actor ? actor->art : nullptr; }
    const Scene &scene() const { return scenes.at(index); }

    void load(shared_ptr<packs::Art> pack) {
        *this = {};
        if (!pack)
            return;
        actor = make_unique<pets::Pet>();
        actor->art = pack;
        actor->e.who = pack->role == "claude" ? 1 : 0;
        actor->party = 2;
        actor->celebration = pack->variant(pack->celebrations, "party.2");
        // Interleave the pack's actual jobs with the same events as a real task.
        auto addJob = [&](int i) {
            if (i < int(pack->jobs.size())) {
                auto &key = pack->jobs[i];
                scenes.push_back({key, clamp<LL>(pack->resolve(key).duration, 3400, 7000), i});
            }
        };
        addJob(0);
        scenes.push_back({"guidance", 1900});
        addJob(1);
        scenes.push_back({"carried", 2450});
        addJob(2);
        scenes.push_back({"mini", 2850});
        addJob(3);
        scenes.push_back({"success", 3500});
        scenes.push_back({"sleep", 3950});
        for (int i = 4; i < int(pack->jobs.size()); ++i)
            addJob(i);
        last = ms();
    }
    void step(int offset, LL now) {
        if (!actor)
            return;
        int count = int(scenes.size());
        index = (index + offset + count) % count;
        elapsed = 0;
        last = now;
    }
    // Exclude time spent minimized, decoding a pack or paused.
    bool advance(LL now, bool visible) {
        LL delta = clamp<LL>(now - last, 0, 150);
        last = now;
        if (!visible || paused)
            return false;
        elapsed += delta;
        if (actor && elapsed >= scene().duration) {
            step(1, now);
            return true;
        }
        return false;
    }
    void draw(float x, float bottom, float size, bool shut) {
        auto &pet = *actor;
        auto &clip = scene();
        LL t = elapsed, now = 100000 + t;
        pet.born = 100000;
        pet.activeAt = now;
        pet.job = clip.job;
        pet.guide = clip.key == "guidance" ? pet.born : 0;
        pet.finished = clip.key == "success" ? pet.born : 0;
        pet.restKey = clip.key == "sleep" ? "preview" : "";
        pet.mini = clip.key == "mini";
        // Use the desktop pose renderer with its audio path disabled. This
        // actor has no task, notification window or entry in the live pool.
        float k = size / 128.f;
        Transform place(Mat::Scale(k, k) * Mat::Translation(x, bottom));
        if (clip.key == "carried") {
            pets::Lift grip;
            grip.held = pet.born;
            grip.last = now;
            grip.angle = 7.f * sinf(t * .004f);
            grip.paint(*pet.art, now, {}, 1, -10, -4);
        } else {
            pets::animate(pet, now, 0, pet.mini ? -24.f : 0.f, pet.mini ? 76.f : 128.f,
                          false, shut || t % 3850 >= 3730, false);
        }
    }
};
} // namespace gallery
