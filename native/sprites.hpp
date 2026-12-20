#pragma once
enum Sound {
    Flight,
    Return,
    Guidance,
    HelperPop,
    Original,
    Desktop,
    Machine,
    Sweep,
    Write,
    Water,
    Bake,
    Carry,
    Completed,
    Hop,
    Sway,
    Shuffle,
    Pickup1,
    Pickup2,
    Pickup3,
    Pickup4,
    Pickup5,
    SoundCount
};
struct Audio {
    int priority = 0, nextPickup = Pickup1;
    int pickupCue() {
        int cue = nextPickup;
        nextPickup = cue == Pickup5 ? Pickup1 : cue + 1;
        return cue;
    }
    LL until = 0, workAt = 0;
    void stop() {
        if (priority)
            PlaySoundW(nullptr, nullptr, 0);
        priority = 0;
        until = workAt = 0;
    }
    shared_ptr<S> playing;
    // The review desk runs this on a worker. Synchronous playback confirms
    // completion and keeps one sample from interrupting another.
    static bool audition(const S &wave) {
        return !testing && !wave.empty() &&
               PlaySoundW(reinterpret_cast<LPCWSTR>(wave.data()), nullptr,
                          SND_MEMORY | SND_SYNC | SND_NODEFAULT | SND_NOSTOP);
    }
    void play(int cue, shared_ptr<S> data = {}, int sample = -1) {
        if (!pref.sound || !pref.pets || testing)
            return;
        LL now = ms();
        bool pickup = cue >= Pickup1 && cue <= Pickup5;
        int p = cue == Completed ? 5 : (cue <= Guidance || pickup) ? 4 : cue == HelperPop ? 3 : cue >= Hop ? 2 : 1;
        if (p == 1 && now < workAt)
            return;
        // A quick drop can land before the 156 ms press sound has finished.
        if (!pickup && now < until && p <= priority && !(cue == Return && priority == 5 && until - now < 620))
            return;
        Resource r =
            data ? Resource{(BYTE *)data->data(), DWORD(data->size())} : res(201 + (sample < 0 ? cue : sample));
        if (!PlaySoundW((LPCWSTR)r.data, nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT))
            return;
        playing = move(data);
        priority = p;
        until = now + (r.size - 44) / 48;
        if (p == 1)
            workAt = now + 6500 + rnd(3000);
    }
} audio;
void star(float x, float y, float r, Color c = 0xffdf7a, float a = 1) {
    poly({{x, y - r * 1.4f},
          {x + r * .28f, y - r * .28f},
          {x + r, y},
          {x + r * .28f, y + r * .28f},
          {x, y + r * 1.4f},
          {x - r * .28f, y + r * .28f},
          {x - r, y},
          {x - r * .28f, y - r * .28f}},
         c, a);
}
void heart(float x, float y, float r, unsigned color = 0xff86a8) {
    dot(x - r * .43f, y - r * .22f, r * .57f, color);
    dot(x + r * .43f, y - r * .22f, r * .57f, color);
    poly({{x - r * .95f, y}, {x + r * .95f, y}, {x, y + r}}, color);
    dot(x - r * .55f, y - r * .4f, r * .14f, 0xffffff);
}
void plane(float x, float y, float angle = 0) {
    Transform m(Mat::Rotation(angle, {x, y}));
    poly({{x - 16, y - 8}, {x + 17, y - 7}, {x - 1, y + 12}, {x - 5, y + 1}}, 0xfff6da);
    poly({{x - 5, y + 1}, {x + 17, y - 7}, {x - 6, y + 10}}, 0xffca88);
}
void mist(int who, float x, float y, float r, float t) {
    for (int i = 0; i < 10; i++) {
        float k = i * 2.4f + t * 1.8f * (i % 2 ? 1 : -1);
        float d = r * (.16f + .048f * i);
        dot(x + cosf(k) * d, y + sinf(k) * d * .8f, r * (.52f + .14f * sinf(i + t * 5)), who ? 0xffd29e : 0xa9fbe9,
            .35f);
    }
    for (int i = 0; i < 7; i++)
        star(x + cosf(2.4f * i + t) * r, y + sinf(2.4f * i + t) * r, 2 + abs(sinf(t * 5 + i)) * 2, 0xfffbe5);
}
#include "pack_art.hpp"
#include "pack_store.hpp"
