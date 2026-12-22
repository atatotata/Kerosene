// Kerosene - developer lab: which ray endpoints reproduce HAS_ENTITY_CLEAR_LOS_TO_ENTITY (sample().losEnt), and how to
// score partial cover. Read-only: nothing about any ped, the player or the world is changed. Lab builds only.
//
// The older lab probe cast ped origin+1.6 m to player origin+1.1 m and disagreed with losEnt in 98 of 134 samples.
// If the entity origin is mid-body, that ray passes over low cover, so this probe also tries origin+0.7 m (the eye,
// if the origin is mid-body) to the player's head/chest/pelvis at +0.7/+0.35/0.0 m over a mid-body origin, plus the
// old pair for comparison. When the player crouches (sample.crouch == 1) the head/chest offsets drop to
// +0.45/+0.20 m (a guess to be checked against the rows) and the unadjusted head ray is logged as well.
// Heights above ground come from engine::world::groundZ, which probes from z=1000 and can hit a roof: a hint, raw.
// A ray "sees" when it is Clear or hits the player. Hit::None is no answer and never counts as clear or blocked.
// visAdj / visOld are the fraction of answered head/chest/pelvis rays that see (nAdj / nOld: how many answered).
// No bone ids are used: none are verified in this repo.
#include "see_probe.h"

#ifdef KEROSENE_SEE
namespace {
bool g_on = false;
bool g_once = false;
float g_interval = 0.5f;
double g_next = 0;      // next periodic sample (tick time); 0: due at once
double g_quietAt = 0;   // last "nothing to sample" line

struct Tally {
    long answered = 0;  // rays that answered while losEnt was known (0 or 1)
    long bothClear = 0, bothBlocked = 0, rayClearGameBlocked = 0, rayBlockedGameClear = 0;
};
// Ray variants, in the order they are cast below; the last is the unadjusted head ray (same ray as EyeHead
// when standing, so it is then copied, not cast again). Tallies are kept per stance, because the head/chest
// targets differ between standing and crouched; a crouch reading of -1 (native off) goes with standing.
enum Variant { EyeHead, EyeChest, EyePelvis, OldHead, OldChest, OldPelvis, OldPair, EyeHeadRaw, kVariants };
Tally g_tally[2][kVariants];  // [0]: standing (crouch -1 included); [1]: crouched

see::Csv g_csv{"rays", "pedH,meH,eyeHead,eyeChest,eyePelvis,eyeHeadRaw,oldHead,oldChest,oldPelvis,oldPair,"
                      "visAdj,visOld,visHeadRaw,nAdj,nOld,msTotal"};

bool sees(const see::Ray& r) { return r.hit == see::Hit::Clear || r.hit == see::Hit::Player; }

void tally(int v, bool crouched, const see::Ray& r, const see::Sample& s) {
    if (r.hit == see::Hit::None || s.losEnt < 0) return;  // no answer, or nothing to agree with
    Tally& t = g_tally[crouched ? 1 : 0][v];
    ++t.answered;
    const bool rayClear = sees(r), gameClear = s.losEnt == 1;
    if (rayClear && gameClear)
        ++t.bothClear;
    else if (!rayClear && !gameClear)
        ++t.bothBlocked;
    else if (rayClear)
        ++t.rayClearGameBlocked;
    else
        ++t.rayBlockedGameClear;
}

// Fraction of the answered rays that see; -1 when none answered. Also returns how many answered.
float fraction(const see::Ray& a, const see::Ray& b, const see::Ray& c, int* answered) {
    const see::Ray* rs[3] = {&a, &b, &c};
    int n = 0, seen = 0;
    for (int i = 0; i < 3; ++i) {
        if (rs[i]->hit == see::Hit::None) continue;
        ++n;
        if (sees(*rs[i])) ++seen;
    }
    *answered = n;
    return n > 0 ? float(seen) / float(n) : -1.f;
}

std::string rayField(const see::Ray& r) {
    return util::fmt("%s@%.1f#%llX", see::hitName(r.hit), r.distance, (unsigned long long)r.model);
}

engine::Vec3 above(const engine::Vec3& p, float dz) {
    engine::Vec3 q = p;
    q.z += dz;
    return q;
}

// One sample: one see::sample, then the rays from the ped (the ped is the ignored entity) to the player.
// Returns false when there was nothing to sample (no locked ped, or the player is not ready).
bool doSample(bool announce) {
    const Ped ped = see::locked();
    if (!ped.valid() || !see::playerReady()) return false;
    const see::Sample s = see::sample(ped);
    const Ped me = game::me();
    const engine::Vec3 pp = engine::entity::position(toHandle(ped));
    const engine::Vec3 mp = engine::entity::position(toHandle(me));
    const bool crouched = s.crouch == 1;
    const float headOff = crouched ? 0.45f : 0.7f;
    const float chestOff = crouched ? 0.2f : 0.35f;
    const engine::Vec3 eye = above(pp, 0.7f), old = above(pp, 1.6f);
    const engine::Vec3 tHead = above(mp, headOff), tChest = above(mp, chestOff), tPelvis = above(mp, 0.f);
    see::Ray r[kVariants];
    r[EyeHead] = see::ray(eye, tHead, ped);
    r[EyeChest] = see::ray(eye, tChest, ped);
    r[EyePelvis] = see::ray(eye, tPelvis, ped);
    r[OldHead] = see::ray(old, tHead, ped);
    r[OldChest] = see::ray(old, tChest, ped);
    r[OldPelvis] = see::ray(old, tPelvis, ped);
    r[OldPair] = see::ray(old, above(mp, 1.1f), ped);
    r[EyeHeadRaw] = crouched ? see::ray(eye, above(mp, 0.7f), ped) : r[EyeHead];
    for (int i = 0; i < kVariants; ++i) {
        if (i == EyeHeadRaw && !crouched) continue;  // standing it is the EyeHead ray again: no own tally
        tally(i, crouched, r[i], s);
    }
    int nAdj = 0, nOld = 0;
    const float visAdj = fraction(r[EyeHead], r[EyeChest], r[EyePelvis], &nAdj);
    const float visOld = fraction(r[OldHead], r[OldChest], r[OldPelvis], &nOld);
    const float visHeadRaw = r[EyeHeadRaw].hit == see::Hit::None ? -1.f : (sees(r[EyeHeadRaw]) ? 1.f : 0.f);
    double ms = 0;  // only rays actually cast: standing, EyeHeadRaw is a copy of EyeHead and kept out
    for (int i = 0; i < kVariants; ++i)
        if (i != EyeHeadRaw || crouched) ms += r[i].ms;
    float pedH = -1.f, meH = -1.f, gz = 0.f;  // -1: the ground probe gave no answer
    if (engine::world::groundZ(pp, &gz)) pedH = pp.z - gz;
    if (engine::world::groundZ(mp, &gz)) meH = mp.z - gz;
    g_csv.row(ped, s,
              util::fmt("%.2f,%.2f,%s,%s,%s,%s,%s,%s,%s,%s,%.2f,%.2f,%.2f,%d,%d,%.2f", pedH, meH,
                        rayField(r[EyeHead]).c_str(), rayField(r[EyeChest]).c_str(), rayField(r[EyePelvis]).c_str(),
                        rayField(r[EyeHeadRaw]).c_str(), rayField(r[OldHead]).c_str(), rayField(r[OldChest]).c_str(),
                        rayField(r[OldPelvis]).c_str(), rayField(r[OldPair]).c_str(), visAdj, visOld, visHeadRaw,
                        nAdj, nOld, ms));
    if (announce)
        util::log("see: rays: once: losEnt=%d eyeHead=%s eyeChest=%s eyePelvis=%s oldPair=%s visAdj=%.2f visOld=%.2f",
                  s.losEnt, rayField(r[EyeHead]).c_str(), rayField(r[EyeChest]).c_str(),
                  rayField(r[EyePelvis]).c_str(), rayField(r[OldPair]).c_str(), visAdj, visOld);
    return true;
}

const char* kNames[kVariants] = {"eyeHead", "eyeChest", "eyePelvis", "oldHead", "oldChest",
                                 "oldPelvis", "oldPair", "eyeHeadRaw"};

void logSummary() {
    const char* stanceName[2] = {"standing", "crouched"};
    for (int st = 0; st < 2; ++st) {
        bool any = false;
        for (int i = 0; i < kVariants; ++i) any = any || g_tally[st][i].answered > 0;
        if (!any) continue;  // nothing answered in this stance
        util::log("see: rays: summary vs losEnt, %s (answered, both-clear, both-blocked, ray-clear/game-blocked, ray-blocked/game-clear):",
                  stanceName[st]);
        for (int i = 0; i < kVariants; ++i) {
            if (i == EyeHeadRaw && st == 0) continue;  // standing it duplicates EyeHead: no own line
            const Tally& t = g_tally[st][i];
            util::log("see: rays: %s %s answered=%ld bothClear=%ld bothBlocked=%ld rayClearGameBlocked=%ld rayBlockedGameClear=%ld",
                      stanceName[st], kNames[i], t.answered, t.bothClear, t.bothBlocked, t.rayClearGameBlocked,
                      t.rayBlockedGameClear);
        }
    }
}

void command(const see::Args& args) {
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    if (sub == "on") {
        float v = 0.5f;
        if (args.size() > 1) {
            char* end = nullptr;
            const double d = strtod(args[1].c_str(), &end);
            if (end != args[1].c_str() && d > 0) v = float(d);
        }
        g_interval = v < 0.2f ? 0.2f : (v > 5.f ? 5.f : v);
        for (int st = 0; st < 2; ++st)
            for (int i = 0; i < kVariants; ++i) g_tally[st][i] = Tally{};
        g_on = true;
        g_next = 0;
        util::log("see: rays: on every %.2f s", g_interval);
    } else if (sub == "off") {
        if (!g_on) {
            util::log("see: rays: already off");
            return;
        }
        g_on = false;
        logSummary();
    } else if (sub == "once") {
        g_once = true;  // tick() samples; command() only sets state
    } else {
        util::log("see: rays: use on [SECONDS] | off | once");
    }
}

void tick(double now) {
    if (!g_on && !g_once) return;
    if (g_once) {
        g_once = false;
        if (!doSample(true)) util::log("see: rays: once: no locked ped, or the player is not ready");
    }
    if (!g_on || now < g_next) return;
    if (doSample(false)) {
        g_next = now + g_interval;
    } else if (now - g_quietAt >= 5.0) {
        g_quietAt = now;
        util::log("see: rays: no locked ped, or the player is not ready; waiting");
    }
}

void stop() {
    if (!g_on && !g_once) return;
    g_on = false;
    g_once = false;
    logSummary();
}

const see::Module kModule{"rays", "see rays on [SECONDS] | see rays off | see rays once", command, tick, stop};
}  // namespace
#endif
