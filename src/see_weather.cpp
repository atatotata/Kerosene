// Kerosene - developer lab: line-of-sight probe 4, weather. Lab builds only. See see_probe.h.
//
// Learn whether the game already reduces ped sight in rain, fog or darkness, so a later addon does not apply it
// twice. This probe is read-only: it never changes the weather or the time (the trainer's menu does that).
//   see weather on [SECONDS]   every SECONDS (default 2, 1..30) survey up to 12 peds within 100 m
//   see weather off            stop and log the summary
// GET_RAIN_LEVEL stays 0 even in heavy rain, so this goes by the weather type hashes (the common weatherPrev /
// weatherNext columns). Seeing range varies by ped (72 m and 108 m seen on two models), so the summary groups
// by ped model: comparisons are only within one model.
//
// The rows carry the raw weather hashes (the common weatherPrev / weatherNext columns); the name table in
// weather.cpp is file-local there, so no names are reachable from here. Night is a named assumption: hour >= 21
// or < 6. The player's inside/outside is read once per survey through engine::world::inside, whose natives are
// fault-guarded in the engine adapter (see engine.h), so it is safe on this fiber; -1 means no probe answered.
#include "see_probe.h"

#ifdef KEROSENE_SEE
#include <algorithm>

namespace {
constexpr int kMaxPeds = 12;      // surveyed per interval
constexpr float kRadius = 100.f;  // ...within this, metres
constexpr int kPerFrame = 4;      // most sampled in one frame, so a survey costs no frame
constexpr size_t kMaxGroups = 200;  // summary groups kept
constexpr size_t kLogged = 40;      // largest groups logged at the end

bool g_on = false;
double g_interval = 2.0;    // seconds between surveys
double g_next = 0;          // next survey
std::vector<Entity> g_todo;  // this survey's peds, sampled kPerFrame a frame
size_t g_at = 0;
int g_inside = -1;          // the player's inside/outside at this survey's start: -1 unknown, 0 out, 1 in

see::Csv g_csv("weather", "night,inside,locked,event,interval");

struct Seen { int combatMe = 0, canSee = -1; };
std::map<uint64_t, Seen> g_seen;  // by handle key, pruned to this survey's peds each survey

struct RangeGroup { std::string model; uint32_t prev, next; int night; long n = 0; float lo = 0, hi = 0; double sum = 0; };
struct EventGroup { uint32_t prev, next; int night; std::string kind; long n = 0; float lo = 0, hi = 0; double sum = 0; };
std::vector<RangeGroup> g_ranges;
std::vector<EventGroup> g_events;

uint32_t g_prev = 0, g_nextW = 0;  // last weather pair logged
int g_night = -1;                  // last night flag logged, -1: none yet
long g_rows = 0;

bool nightOf(int hour) { return hour >= 21 || hour < 6; }  // the assumption above

uint64_t keyOf(const Entity& e) {
    const engine::Handle h = toHandle(e);
    return (h.a << 32) ^ h.b;
}

std::string modelName(const Entity& e) {
    const models::Model* m = models::find(models::PEDS, engine::entity::model(toHandle(e)));
    return m ? m->name : "-";
}

void rangeAdd(const std::string& model, uint32_t prev, uint32_t next, int night, float v) {
    if (v < 0.f) return;  // no reading: nothing to group
    for (RangeGroup& g : g_ranges)
        if (g.model == model && g.prev == prev && g.next == next && g.night == night) {
            if (g.n == 0 || v < g.lo) g.lo = v;
            if (g.n == 0 || v > g.hi) g.hi = v;
            ++g.n;
            g.sum += v;
            return;
        }
    if (g_ranges.size() < kMaxGroups) g_ranges.push_back({model, prev, next, night, 1, v, v, v});
}

void eventAdd(uint32_t prev, uint32_t next, int night, const std::string& kind, float v) {
    if (v < 0.f) return;
    for (EventGroup& g : g_events)
        if (g.prev == prev && g.next == next && g.night == night && g.kind == kind) {
            if (g.n == 0 || v < g.lo) g.lo = v;
            if (g.n == 0 || v > g.hi) g.hi = v;
            ++g.n;
            g.sum += v;
            return;
        }
    if (g_events.size() < kMaxGroups) g_events.push_back({prev, next, night, kind, 1, v, v, v});
}

void summary() {
    util::log("see: weather: off: %ld rows surveyed", g_rows);
    std::sort(g_ranges.begin(), g_ranges.end(), [](const RangeGroup& a, const RangeGroup& b) { return a.n > b.n; });
    const size_t shownR = std::min(g_ranges.size(), kLogged);
    for (size_t i = 0; i < shownR; ++i) {
        const RangeGroup& g = g_ranges[i];
        util::log("see: weather: seeing range %s prev %08X -> %08X night %d: n %ld, min %.1f, mean %.1f, max %.1f m", g.model.c_str(),
                  g.prev, g.next, g.night, g.n, g.lo, g.sum / double(g.n), g.hi);
    }
    util::log("see: weather: seeing range: %d of %d groups shown", int(shownR), int(g_ranges.size()));
    std::sort(g_events.begin(), g_events.end(), [](const EventGroup& a, const EventGroup& b) { return a.n > b.n; });
    const size_t shownE = std::min(g_events.size(), kLogged);
    for (size_t i = 0; i < shownE; ++i) {
        const EventGroup& g = g_events[i];
        util::log("see: weather: detection %s prev %08X -> %08X night %d: n %ld, min %.1f, mean %.1f, max %.1f m", g.kind.c_str(),
                  g.prev, g.next, g.night, g.n, g.lo, g.sum / double(g.n), g.hi);
    }
    util::log("see: weather: detection: %d of %d groups shown", int(shownE), int(g_events.size()));
}

void surveyPed(const Entity& ped, bool lockedPed) {
    const see::Sample s = see::sample(ped);
    const int night = nightOf(s.hour) ? 1 : 0;
    if (s.weatherPrev != g_prev || s.weatherNext != g_nextW || night != g_night) {
        util::log("see: weather: %08X -> %08X, night %d (hour %d)", s.weatherPrev, s.weatherNext, night, s.hour);
        g_prev = s.weatherPrev;
        g_nextW = s.weatherNext;
        g_night = night;
    }
    const std::string model = modelName(ped);
    rangeAdd(model, s.weatherPrev, s.weatherNext, night, s.seeingRange);
    const uint64_t key = keyOf(ped);
    const auto it = g_seen.find(key);
    // Two different turns: the ped starting on the player (combat) and the combat see-check passing (see). A
    // first sighting is neither: no earlier reading to turn from.
    const bool combatTurn = it != g_seen.end() && it->second.combatMe == 0 && s.combatMe != 0;
    const bool seeTurn = it != g_seen.end() && it->second.canSee == 0 && s.canSee == 1;
    const char* eventKind = combatTurn && seeTurn ? "combat+see" : combatTurn ? "combat" : seeTurn ? "see" : "-";
    g_seen[key] = {s.combatMe, s.canSee};
    if (combatTurn || seeTurn) {
        eventAdd(s.weatherPrev, s.weatherNext, night, eventKind, s.dist);
        util::log("see: weather: %s ped %llX:%llX model %s weather %08X->%08X night %d dist %.2f m (interval %.1f s)",
                  eventKind, (unsigned long long)ped.a, (unsigned long long)ped.b, model.c_str(), s.weatherPrev,
                  s.weatherNext, night, s.dist, g_interval);
    }
    g_csv.row(ped, s, util::fmt("%d,%d,%d,%s,%.1f", night, g_inside, lockedPed ? 1 : 0, eventKind, g_interval));
    ++g_rows;
}

void startSurvey(double now) {
    g_todo.clear();
    g_at = 0;
    g_next = now + g_interval;
    if (!see::playerReady()) return;  // try again next interval
    for (const engine::Handle& h : engine::world::nearbyPeds(kRadius, kMaxPeds + 8)) {  // nearest first
        const Entity e = toEntity(h);
        if (!see::eligible(e)) continue;
        g_todo.push_back(e);
        if (g_todo.size() >= size_t(kMaxPeds)) break;
    }
    const Ped lk = see::locked();
    if (toHandle(lk).valid() && see::eligible(lk)) {
        bool there = false;
        for (const Entity& e : g_todo)
            if (toHandle(e) == toHandle(lk)) {
                there = true;
                break;
            }
        if (!there) g_todo.push_back(lk);
    }
    engine::world::Inside in;
    const bool positive = engine::world::inside(&in);  // once per survey; fault-guarded in the adapter
    g_inside = !in.nativeAnswered && !in.roofKnown ? -1 : (positive ? 1 : 0);  // -1: no probe answered, not "outside"
    std::map<uint64_t, Seen> keep;                   // prune the remembered handles to this survey's peds
    for (const Entity& e : g_todo) {
        const auto it = g_seen.find(keyOf(e));
        if (it != g_seen.end()) keep.emplace(it->first, it->second);
    }
    g_seen.swap(keep);
}

void tick(double now) {
    if (!g_on) return;  // off: back at once
    if (g_todo.empty() && now >= g_next) startSurvey(now);
    int done = 0;
    while (g_at < g_todo.size() && done < kPerFrame) {
        const Entity p = g_todo[g_at++];
        ++done;
        if (!see::eligible(p)) continue;  // died or gone since the survey started
        const engine::Handle lh = toHandle(see::locked());
        surveyPed(p, lh.valid() && lh == toHandle(p));
    }
    if (g_at >= g_todo.size()) g_todo.clear();
}

void stop() {
    if (!g_on) return;
    g_on = false;
    g_todo.clear();
    g_at = 0;
    summary();
    g_csv.flush();
}

void command(const see::Args& args) {
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    if (sub == "off") {
        stop();
        return;
    }
    if (sub != "on") {
        util::log("see: weather: use on [SECONDS] | off");
        return;
    }
    double sec = 2.0;
    if (args.size() > 1) {
        const double v = strtod(args[1].c_str(), nullptr);
        if (v > 0) sec = v;
    }
    g_interval = std::min(30.0, std::max(1.0, sec));
    g_ranges.clear();  // a fresh run: groups, remembered handles and the change log start over
    g_events.clear();
    g_seen.clear();
    g_rows = 0;
    g_prev = g_nextW = 0;
    g_night = -1;
    g_inside = -1;
    g_todo.clear();
    g_at = 0;
    g_next = 0;  // first survey on the next tick
    g_on = true;
    util::log("see: weather: on every %.1f s, up to %d peds within %.0f m", g_interval, kMaxPeds, double(kRadius));
}

const see::Module kModule{"weather", "see weather on [SECONDS] | see weather off", command, tick, stop};
}  // namespace
#endif
