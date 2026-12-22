// Kerosene - developer lab: "see cost" probe. See see_probe.h. Lab builds only.
//
// How many hostiles can a later addon check in one tick without stutter? Addon callbacks warn above 5 ms in
// one tick, so that is the reference budget. One benchmark, in steps: an idle baseline (no work), then 1, 4,
// 8 and 12 peds, each with 3 rays per ped and then with 3 rays + one see::sample per ped, and finally the
// same 12 peds staggered 2 per frame. Every step does all its work in one frame (the worst case) for 120
// measured frames after 10 warm-up frames; only measured frames are recorded. A step that ran on fewer distinct
// peds than its label (minDistinct < peds) is written with its real count and excluded from the conclusion.
// Durations are util::now()
// (QueryPerformanceCounter): the work's own ms per frame, the ms see::ray reports per ray, and
// frame-to-frame times, so the baseline shows what a pause or an alt-tab does to them. Read-only: nothing
// is set on any ped, the player or the world.
#include "see_probe.h"
#include <algorithm>
#include <vector>

#ifdef KEROSENE_SEE
namespace {
// One step of the benchmark. The staggered step is the last one and does 2 peds a frame instead of all 12.
struct Step {
    int peds;          // ped slots worked per frame (12 for the staggered step)
    bool sample;       // also one see::sample per ped
    bool staggered;
    int perFrame;      // ped slots per frame: peds, or 2 when staggered
};
constexpr int kWarmup = 10, kFrames = 120;
constexpr double kFrameAbortMs = 25.0, kMeanAbortMs = 12.0;  // safety: past these a step is aborted
const Step kSteps[] = {
    {0, false, false, 0},     // idle baseline: no work
    {1, false, false, 1}, {1, true, false, 1},
    {4, false, false, 4}, {4, true, false, 4},
    {8, false, false, 8}, {8, true, false, 8},
    {12, false, false, 12}, {12, true, false, 12},
    {12, true, true, 2},
};
constexpr int kStepCount = int(sizeof(kSteps) / sizeof(kSteps[0]));

struct Stats {  // work ms per measured frame; reset by counters only, buffers stay bounded by them
    double work[kFrames] = {};
    double ray[kFrames * 36] = {};  // 12 peds x 3 rays, the most a frame does
    double frame[kFrames] = {};     // frame-to-frame ms over measured frames
    int frames = 0, rays = 0, framesSeen = 0, none = 0, warmupLeft = -1, cursor = 0, minDistinct = -1;
    double lastTick = 0;
};
struct Row {  // one finished step, kept for the compact table at the end
    int peds = 0, distinct = 0, frames = 0;
    bool sample = false, staggered = false, aborted = false, partial = false;
    double workMean = 0, workP50 = 0, workP95 = 0, workMax = 0, rayMean = 0, rayMax = 0, frameMean = 0, frameP95 = 0, frameMax = 0;
};
std::vector<Ped> g_subjects;  // chosen once at the start, nearest first; dead and gone ones are dropped each frame
std::vector<Row> g_rows;
see::Csv g_csv("cost", "stepPeds,distinctPeds,layout,frames,workMeanMs,workP50Ms,workP95Ms,workMaxMs,rayMeanMs,rayMaxMs,"
                       "frameMeanMs,frameP95Ms,frameMaxMs,noneRays,aborted,partial");
bool g_running = false, g_skipRays = false, g_skipSample = false;  // a layout aborted at a smaller step
bool g_endRequested = false;                                       // set on the worker fiber, acted on by tick()
const char* g_endWhy = "";
int g_step = 0;
Stats g_st;

void resetStats() {  // counters only: no big temporary on the fiber stack, buffers are bounded by the counters
    g_st.frames = g_st.rays = g_st.framesSeen = g_st.none = 0;
    g_st.warmupLeft = -1;
    g_st.cursor = 0;
    g_st.minDistinct = -1;
    g_st.lastTick = 0;
}
double mean(const double* v, int n) {
    double s = 0;
    for (int i = 0; i < n; i++) s += v[i];
    return n ? s / n : 0.0;
}
double pct(const double* v, int n, double p) {  // nearest rank, v sorted
    if (!n) return 0.0;
    int i = int(p * n);
    if (i >= n) i = n - 1;
    return v[i];
}
engine::Vec3 raised(const Ped& ped, float z) {
    const engine::Vec3 p = engine::entity::position(toHandle(ped));
    return {p.x, p.y, p.z + z};
}
bool alive(const Ped& ped) { return toHandle(ped).valid() && see::eligible(ped); }

// Work one ped slot: 3 rays from the ped (origin + 0.7) to the player at origin +0.7/+0.35/0.0 (head, chest,
// pelvis for a mid-body origin), plus a sample in that layout. `slot` indexes the subjects round-robin.
// Ray costs and no-answer rays are recorded only in measured frames (`record`).
bool workPed(int slot, bool sample, Stats& st, bool record) {
    if (g_subjects.empty()) return false;
    const Ped ped = g_subjects[size_t(slot) % g_subjects.size()];
    if (!alive(ped)) return false;
    const Ped me = game::me();
    const engine::Vec3 from = raised(ped, 0.7f);
    const float zs[] = {0.7f, 0.35f, 0.0f};
    for (float z : zs) {
        const see::Ray r = see::ray(from, raised(me, z), ped);
        if (record) {
            if (st.rays < int(sizeof(st.ray) / sizeof(st.ray[0]))) st.ray[st.rays++] = r.ms;
            if (r.hit == see::Hit::None) st.none++;
        }
    }
    if (sample) see::sample(ped);
    return true;
}

// The one summary, printed exactly once when a run ends (also for a partial last step).
void finishRun(const char* why) {
    g_running = false;
    g_endRequested = false;
    util::log("see: cost: %s (%zu steps)", why, g_rows.size());
    const double limits[] = {2.0, 5.0};
    int best[2][2] = {{-1, -1}, {-1, -1}};  // [limit][rays, rays+sample]: largest peds with p95 under it
    double stagP95 = -1;
    int available = 0;  // the most distinct peds any finished step actually ran on
    for (const Row& r : g_rows) {
        if (r.distinct > available) available = r.distinct;
        if (r.aborted || r.partial || r.distinct < r.peds) continue;  // only full, fully-staffed steps count as results
        if (r.staggered) {
            stagP95 = r.workP95;
            continue;
        }
        if (r.peds == 0) continue;
        for (int li = 0; li < 2; li++)
            if (r.workP95 < limits[li] && r.peds > best[li][r.sample ? 1 : 0]) best[li][r.sample ? 1 : 0] = r.peds;
    }
    util::log("see: cost: %d distinct peds were available; steps that ran on fewer than their label are excluded above and marked (real count) in the table", available);
    char stag[24] = "-";
    if (stagP95 >= 0) snprintf(stag, sizeof(stag), "%.3f ms", stagP95);
    util::log("see: cost: conclusion: largest peds with p95 under 2 ms: rays %d, rays+sample %d; under 5 ms: "
              "rays %d, rays+sample %d; staggered 12 peds at 2/frame p95 %s",
              best[0][0], best[0][1], best[1][0], best[1][1], stag);
    util::log("see: cost: %-22s %-12s %-20s %s", "peds (real count)", "rays p95", "rays+sample p95", "staggered p95");
    for (int peds : {1, 4, 8, 12}) {
        char label[32] = "-", rays[24] = "-", sample[24] = "-", stag2[24] = "-";
        for (const Row& r : g_rows) {
            if (r.peds != peds) continue;
            if (r.distinct < r.peds) {  // ran short: show the real count, not the nominal one, and no value
                snprintf(label, sizeof(label), "%d (real %d)", peds, r.distinct);
                continue;
            }
            if (r.aborted || r.partial) continue;
            char* dst = r.staggered ? stag2 : (r.sample ? sample : rays);
            snprintf(dst, 24, "%.3f ms", r.workP95);
            snprintf(label, sizeof(label), "%d", peds);
        }
        util::log("see: cost: %-22s %-12s %-20s %s", label, rays, sample, stag2);
    }
}
bool finishStep(bool aborted, bool partial);

// End the run from tick() (the UI fiber): write the current step out if it has measured frames, then summarize.
void endRun(const char* why) {
    if (!g_running) return;
    if (g_st.frames > 0) finishStep(false, true);  // a partial step: written, but not a full result
    finishRun(why);
}
// Write one step's row and advance; returns true when no step is left. Never ends the run itself.
bool finishStep(bool aborted, bool partial) {
    const Step& s = kSteps[g_step];
    std::sort(g_st.work, g_st.work + g_st.frames);
    std::sort(g_st.ray, g_st.ray + g_st.rays);
    std::sort(g_st.frame, g_st.frame + g_st.framesSeen);
    Row r;
    r.peds = s.peds;
    r.distinct = std::min(s.peds, g_st.minDistinct >= 0 ? g_st.minDistinct : int(g_subjects.size()));  // never more than the step works
    r.frames = g_st.frames;
    r.sample = s.sample;
    r.staggered = s.staggered;
    r.aborted = aborted;
    r.partial = partial;
    r.workMean = mean(g_st.work, g_st.frames);
    r.workP50 = pct(g_st.work, g_st.frames, 0.50);
    r.workP95 = pct(g_st.work, g_st.frames, 0.95);
    r.workMax = g_st.frames ? g_st.work[g_st.frames - 1] : 0.0;
    r.rayMean = mean(g_st.ray, g_st.rays);
    r.rayMax = g_st.rays ? g_st.ray[g_st.rays - 1] : 0.0;
    r.frameMean = mean(g_st.frame, g_st.framesSeen);
    r.frameP95 = pct(g_st.frame, g_st.framesSeen, 0.95);
    r.frameMax = g_st.framesSeen ? g_st.frame[g_st.framesSeen - 1] : 0.0;
    g_rows.push_back(r);
    // The row names the nearest subject (the player when there is none) with a default sample: this step
    // measured many peds, one sample would say nothing. Writing happens here, in no measured frame.
    const Ped ped = g_subjects.empty() ? game::me() : g_subjects[0];
    const char* layout = s.staggered ? "staggered" : (s.sample ? "rays+sample" : "rays");
    char values[512];
    snprintf(values, sizeof(values),
             "%d,%d,%s,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%d,%d,%d", r.peds, r.distinct, layout, r.frames,
             r.workMean, r.workP50, r.workP95, r.workMax, r.rayMean, r.rayMax, r.frameMean, r.frameP95, r.frameMax, g_st.none,
             aborted ? 1 : 0, partial ? 1 : 0);
    g_csv.row(ped, see::Sample{}, values);
    util::log("see: cost: step %s peds:%d distinct:%d frames:%d work mean %.3f p50 %.3f p95 %.3f max %.3f ms; ray mean %.3f max %.3f ms; "
              "frame mean %.2f p95 %.2f max %.2f ms; none:%d%s%s%s",
              layout, r.peds, r.distinct, r.frames, r.workMean, r.workP50, r.workP95, r.workMax, r.rayMean, r.rayMax, r.frameMean,
              r.frameP95, r.frameMax, g_st.none, aborted ? " ABORTED" : "", partial ? " PARTIAL" : "",
              r.distinct < r.peds ? " SHORT (excluded from the conclusion)" : "");
    if (aborted && !s.staggered) {
        if (s.sample)
            g_skipSample = true;
        else
            g_skipRays = true;
    }
    resetStats();
    g_step++;
    while (g_step < kStepCount) {
        const Step& s2 = kSteps[g_step];
        if (s2.staggered || !(s2.sample ? g_skipSample : g_skipRays)) break;  // larger steps of that layout are skipped
        g_step++;
    }
    return g_step >= kStepCount;
}

void command(const see::Args& args) {
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    if (sub == "run") {
        if (g_running) {
            util::log("see: cost: a run is already going (see cost cancel)");
            return;
        }
        g_running = true;
        g_endRequested = false;
        g_skipRays = g_skipSample = false;
        g_rows.clear();
        g_subjects.clear();
        g_step = 0;
        resetStats();
    } else if (sub == "cancel") {
        if (g_running && !g_endRequested) {
            g_endRequested = true;  // tick() ends the run on the UI fiber, next frame
            g_endWhy = "cancelled";
        } else if (!g_running)
            util::log("see: cost: nothing running");
    } else
        util::log("see: cost: use run | cancel");
}
void stop() {  // worker fiber: only flag it; tick() does the ending
    if (g_running && !g_endRequested) {
        g_endRequested = true;
        g_endWhy = "stopped";
    }
}
void tick(double now) {
    if (!g_running) return;
    if (g_endRequested) {
        endRun(g_endWhy);
        return;
    }
    const Step& s = kSteps[g_step];
    // Drop subjects that died or streamed out, outside the timed part, so the slots below only
    // round-robin over live ones and a step never silently does fewer rays than its label.
    g_subjects.erase(std::remove_if(g_subjects.begin(), g_subjects.end(), [](const Ped& p) { return !alive(p); }),
                     g_subjects.end());
    if (s.peds > 0 && g_subjects.empty()) {
        if (g_st.warmupLeft < 0) {  // first frame of the step: pick the subjects once, nearest first within 100 m
            for (const engine::Handle& h : engine::world::nearbyPeds(100.f, 64))
                if (see::eligible(toEntity(h))) g_subjects.push_back(toEntity(h));
            util::log("see: cost: %d living peds within 100 m", int(g_subjects.size()));
            if (g_subjects.empty()) {
                endRun("no subjects");
                return;
            }
        } else {
            endRun("no subjects remain");
            return;
        }
    }
    if (!see::playerReady()) {
        endRun("player down");
        return;
    }
    if (g_st.warmupLeft < 0) {  // first frame of a step: warm-up frames follow, unmeasured
        g_st.warmupLeft = kWarmup;
        g_st.lastTick = now;
    }
    const int live = int(g_subjects.size());  // the lowest distinct count of the step is what the row records
    if (g_st.minDistinct < 0 || live < g_st.minDistinct) g_st.minDistinct = live;
    const bool measuring = g_st.warmupLeft == 0;
    const double t0 = util::now();
    for (int i = 0; i < s.perFrame; i++) {
        const int slot = s.staggered ? (g_st.cursor + i) % s.peds : i;
        workPed(slot, s.sample, g_st, measuring);
    }
    if (s.staggered) g_st.cursor = (g_st.cursor + s.perFrame) % s.peds;
    const double workMs = (util::now() - t0) * 1000.0;
    if (workMs > kFrameAbortMs) {  // safety, warm-up frames included; the slow frame belongs in the row
        g_st.work[g_st.frames++] = workMs;
        if (finishStep(true, false)) finishRun("done");
        return;
    }
    if (g_st.warmupLeft > 0) {
        g_st.warmupLeft--;
        g_st.lastTick = now;
        return;
    }
    if (g_st.framesSeen < kFrames) {  // frame-to-frame, from the first measured frame on
        const double frameMs = (now - g_st.lastTick) * 1000.0;
        if (frameMs >= 0) g_st.frame[g_st.framesSeen] = frameMs;
    }
    g_st.lastTick = now;
    g_st.framesSeen++;
    g_st.work[g_st.frames++] = workMs;  // stored before any abort check, so an aborted step keeps its slow frame
    bool abort = false;
    if (g_st.frames == 20) {  // the first 20 measured frames decide
        double sum = 0;
        for (int i = 0; i < g_st.frames; i++) sum += g_st.work[i];
        abort = sum / 20.0 > kMeanAbortMs;
    }
    if (abort) {
        if (finishStep(true, false)) finishRun("done");
        return;
    }
    if (g_st.frames >= kFrames && finishStep(false, false)) finishRun("done");
}
const see::Module kModule{"cost", "see cost run|cancel  ray cost per ped per frame, in steps", command, tick, stop};
}  // namespace
#endif
