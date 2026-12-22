// Kerosene - developer lab: the shared part of the line-of-sight probes. See see_probe.h. Lab builds only.
//
// lab.run commands:
//   see lock auto | see lock aim | see unlock   the ped every probe studies
//   see mark LABEL          label the rows from now on (open, wall, bush...)
//   see marks A B C...      a list of labels that the mark key steps through, so you needn't leave the game
//   see markkey VK          that key's virtual-key code (0x6B is numpad +; 0: off, the default)
//   see status | see help   what is locked and marked; every probe's usage
//   see stop                every probe off, and anything a probe changed put back
#include "see_probe.h"

#ifdef KEROSENE_SEE
namespace see {
namespace {
std::vector<const Module*>& modules() {
    static std::vector<const Module*> m;  // inside a function: the probes register before main, in any order
    return m;
}
std::vector<Csv*>& csvs() {
    static std::vector<Csv*> c;
    return c;
}
std::vector<uint64_t> g_faulted;
Ped g_locked;
std::string g_lockedModel;  // the locked ped's model name, read at lock time: it outlives the ped, so a row can keep it after it is gone
bool g_auto = true, g_used = false;  // used: a probe command came in, so the lock is worth looking for
double g_nextLock = 0, g_nextFlush = 0;
std::string g_mark = "-";
std::vector<std::string> g_marks;
size_t g_markAt = 0;
int g_markKey = 0;
bool g_markDown = false;

std::string clean(std::string s) {  // a label must not break the CSV
    for (char& c : s)
        if (c == ',' || c == '"' || c == '\r' || c == '\n') c = '_';
    return s.empty() ? "-" : s;
}
void setMark(const std::string& s) {
    g_mark = clean(s);
    util::log("see: mark %s", g_mark.c_str());
}
std::string modelName(const Entity& e) {
    const engine::Handle h = toHandle(e);
    if (!h.valid() || !engine::entity::exists(h)) return "-";  // never ask the game about a ped that is not there
    const models::Model* m = models::find(models::PEDS, engine::entity::model(h));
    return m ? m->name : "-";
}
// The ped column's model for a row: the cached name for the locked ped itself (read while it existed, so the row
// keeps its model once it is gone), else a live read when the ped is still there, else "-".
std::string pedModel(const Ped& ped) {
    if (toHandle(ped).valid() && toHandle(ped) == toHandle(g_locked) && !g_lockedModel.empty()) return g_lockedModel;
    return modelName(ped);
}
void lockTo(const Ped& p, const char* how) {
    g_locked = p;
    g_lockedModel = modelName(p);  // read now, while the ped exists
    util::log("see: locked %llX:%llX %s (%s)", (unsigned long long)p.a, (unsigned long long)p.b, modelName(p).c_str(), how);
}
void findLock() {
    const engine::Handle me = toHandle(game::me());
    for (const engine::Handle& h : engine::world::nearbyPeds(150.f, 64)) {  // nearest first
        const Entity e = toEntity(h);
        if (!eligible(e) || !engine::ped::inCombatWith(h, me)) continue;
        lockTo(e, "nearest fighting you");
        return;
    }
}
uint32_t weather(uint64_t id, const char* name) {
    uint32_t v = 0;
    call(id, name, &v);
    return v;
}
}  // namespace

Module::Module(const char* n, const char* u, void (*c)(const Args&), void (*t)(double), void (*s)())
    : name(n), usage(u), command(c), tick(t), stop(s) {
    modules().push_back(this);
}

bool usable(uint64_t id) {
    if (!game::nativeOk(id)) return false;
    for (uint64_t f : g_faulted)
        if (f == id) return false;
    return true;
}
void fault(uint64_t id, const char* name) {
    for (uint64_t f : g_faulted)
        if (f == id) return;
    g_faulted.push_back(id);
    util::log("see: native %016llX (%s) faulted; it is off for the rest of the session", (unsigned long long)id, name);
}

const char* hitName(Hit h) {
    switch (h) {
        case Hit::Clear: return "clear";
        case Hit::World: return "world";
        case Hit::Player: return "player";
        case Hit::Ped: return "ped";
        case Hit::Vehicle: return "vehicle";
        case Hit::Object: return "object";
        default: return "none";
    }
}

Ray ray(const engine::Vec3& from, const engine::Vec3& to, const Entity& ignore, int flags, int options) {
    Ray r;
    if (!usable(0xAEF704E212175383ull)) return r;  // the result native is off: never start a shape test whose answer can't be read
    const double t0 = util::now();
    int h = 0;
    if (!call(0x5CE1AA79C886F927ull, "START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", &h, toVector3(from), toVector3(to), flags,
              ignore, options) ||
        h <= 0)
        return r;  // no handle: never ask for its result
    // Four 16-byte cells that must be 16-byte aligned, as in engine_vicehook.cpp's losProbeCore.
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    uint32_t status = 0;
    const bool ok = call(0xAEF704E212175383ull, "GET_SHAPE_TEST_RESULT", &status, h, &hit[0], &end[0], &normal[0], &ent[0], BOOL(FALSE));
    r.ms = (util::now() - t0) * 1000.0;
    if (!ok || status != 2) return r;
    if (!(hit[0] & 0xFF)) {
        r.hit = Hit::Clear;
        return r;
    }
    std::memcpy(&r.at, end, sizeof(r.at));
    r.distance = engine::dist(from, r.at);
    r.hit = Hit::World;
    const engine::Handle eh{ent[0], ent[1]};
    const Entity e = toEntity(eh);
    if (eh.valid() && game::exists(e)) {
        r.entity = eh;
        r.model = game::modelOf(e);
        if (eh == toHandle(game::me())) r.hit = Hit::Player;
        else if (game::isPed(e)) r.hit = Hit::Ped;
        else if (game::modelIsVehicle(r.model)) r.hit = Hit::Vehicle;
        else r.hit = Hit::Object;
    }
    return r;
}

bool playerReady() {
    const engine::Handle me = toHandle(game::me());
    return me.valid() && engine::entity::exists(me) && !engine::entity::isDead(me);
}
bool eligible(const Entity& ped) {
    const engine::Handle h = toHandle(ped);
    return h.valid() && h != toHandle(game::me()) && engine::entity::exists(h) && !engine::entity::isDead(h) &&
           !engine::ped::isKilled(h) && !bodyguards::isBodyguard(ped);
}
// Asking for the lock is what a probe does when it needs one: it turns the idle search back on (see lock auto does
// too), so a probe started after "see stop" still gets a locked ped. An aim lock is never taken over by this.
void lockedWanted() { g_used = true; }
Ped locked() {
    lockedWanted();
    if (toHandle(g_locked).valid() && !eligible(g_locked)) {
        util::log("see: the locked ped died or is gone");
        g_locked = Ped{};
        g_lockedModel.clear();
    }
    return g_locked;
}

PlayerInfo playerInfo() {
    PlayerInfo p;
    const Ped me = game::me();
    const engine::Handle mh = toHandle(me);
    int i = 0;
    if (call(0x294D59B6750719B8ull, "GET_PED_CROUCH_MOVEMENT", &i, me, me)) p.crouch = i != 0;  // the SDK declares two entity cells
    p.speed = engine::entity::speed(mh);
    p.weatherPrev = weather(0x4358CD16B414BD51ull, "GET_PREV_WEATHER_TYPE_HASH_NAME");
    p.weatherNext = weather(0x09D5557CAEFDE2C9ull, "GET_NEXT_WEATHER_TYPE_HASH_NAME");
    engine::world::clock(&p.hour, &p.minute);
    return p;
}

Sample sample(const Ped& ped) {
    Sample s;
    const Ped me = game::me();
    const engine::Handle ph = toHandle(ped), mh = toHandle(me);
    s.dist = engine::dist(engine::entity::position(ph), engine::entity::position(mh));
    BOOL b = FALSE;
    if (call(0x9EF2F8DE152BD21Cull, "CAN_PED_IN_COMBAT_SEE_TARGET", &b, ped, me)) s.canSee = b != FALSE;
    if (call(0xD2DC5E5303200848ull, "HAS_ENTITY_CLEAR_LOS_TO_ENTITY", &b, ped, me, BOOL(FALSE), BOOL(FALSE))) s.losEnt = b != FALSE;
    uint32_t c = 0;
    if (call(0x7D27C5CF626B8C34ull, "CAN_PED_SEE_PED_CACHED", &c, ped, me)) s.cached = c;
    s.inCombat = engine::ped::inCombatWith(ph, engine::Handle{});
    s.combatMe = engine::ped::inCombatWith(ph, mh);
    if (call(0xADB747C08A7C562Cull, "IS_PED_INVESTIGATING", &b, ped)) s.investigating = b != FALSE;
    float f = -1.f;
    if (call(0x9D606DF3D4562840ull, "_GET_PED_SEEING_RANGE", &f, ped)) s.seeingRange = f;
    const PlayerInfo pi = playerInfo();
    s.crouch = pi.crouch;
    s.speed = pi.speed;
    s.weatherPrev = pi.weatherPrev;
    s.weatherNext = pi.weatherNext;
    s.hour = pi.hour;
    s.minute = pi.minute;
    return s;
}

const std::string& mark() { return g_mark; }

Csv::Csv(const char* name, const char* columns) : name_(name), columns_(columns) { csvs().push_back(this); }
void Csv::row(const Ped& ped, const Sample& s, const std::string& values) {
    if (failed_) return;
    if (!file_) {
        CreateDirectoryW((util::dataDir() + L"lab").c_str(), nullptr);
        const std::wstring path = util::dataDir() + L"lab\\see_" + util::toWide(name_) + L".csv";
        const std::string want = "session,time,mark,ped,model,dist,canSee,losEnt,cached,inCombat,combatMe,investigating,seeingRange,crouch,"
                                 "speed,weatherPrev,weatherNext,clock," +
                                 columns_;
        bool fresh = !util::fileExists(path);
        if (!fresh) {
            // An existing file whose first line is not this header: rename it aside (timestamp suffix) and start a
            // new one, so rows are never appended under a header they don't match. If the rename fails, don't write.
            FILE* probe = _wfopen(path.c_str(), L"r");
            std::string existing;
            if (probe) {
                char first[4096];
                if (fgets(first, sizeof(first), probe)) existing = first;
                fclose(probe);
                existing = existing.substr(0, existing.find_first_of("\r\n"));
            }
            if (existing != want) {
                const std::wstring aside = path + L".old-" + std::to_wstring((long long)time(nullptr));
                if (_wrename(path.c_str(), aside.c_str()) != 0) {
                    util::log("see: see_%s.csv has a different header and could not be renamed aside; its rows are dropped", name_.c_str());
                    failed_ = true;
                    return;
                }
                util::log("see: see_%s.csv had a different header; renamed aside and started a new file", name_.c_str());
                fresh = true;
            }
        }
        file_ = _wfsopen(path.c_str(), L"a", _SH_DENYWR);  // shared for reading: the file can be looked at while you play
        if (!file_) {
            failed_ = true;
            util::log("see: can't write see_%s.csv; its rows are dropped", name_.c_str());
            return;
        }
        if (fresh)
            fprintf(file_, "%s\n", want.c_str());
    }
    static const unsigned long long session = [] {  // when this session began: rows of different runs never mix
        SYSTEMTIME t;
        GetLocalTime(&t);
        return ((((t.wYear * 100ull + t.wMonth) * 100 + t.wDay) * 100 + t.wHour) * 100 + t.wMinute) * 100 + t.wSecond;
    }();
    fprintf(file_, "%llu,%.3f,%s,%llX:%llX,%s,%.2f,%d,%d,%lld,%d,%d,%d,%.1f,%d,%.2f,%08X,%08X,%02d:%02d,%s\n", session, util::now(),
            g_mark.c_str(), (unsigned long long)ped.a, (unsigned long long)ped.b, pedModel(ped).c_str(), s.dist, s.canSee, s.losEnt,
            (long long)s.cached, s.inCombat, s.combatMe, s.investigating, s.seeingRange, s.crouch, s.speed, s.weatherPrev, s.weatherNext,
            s.hour, s.minute, values.c_str());
}
void Csv::flush() {
    if (file_) fflush(file_);
}

void command(const Args& args) {
    g_used = true;
    const std::string sub = args.empty() ? "help" : util::lower(args[0]);
    const std::string a1 = args.size() > 1 ? args[1] : std::string();
    if (sub == "lock" && util::lower(a1) == "aim") {
        engine::Handle t = engine::world::aimedPed();
        if (!t.valid()) t = engine::world::recentAimedPed(10.0);  // lab.run is read up to 3 s late, and you alt-tabbed
        if (!t.valid() || !eligible(toEntity(t))) {
            util::log("see: lock aim: no living ped aimed at in the last 10 s");
            return;
        }
        g_auto = false;
        lockTo(toEntity(t), "aimed at");
    } else if (sub == "lock") {
        g_used = true;  // asking for the lock: the idle search runs again (so it still works after see stop)
        g_auto = true;
        g_locked = Ped{};
        g_lockedModel.clear();
        g_nextLock = 0;
        util::log("see: lock auto: the nearest ped fighting you");
    } else if (sub == "unlock") {
        g_auto = false;
        g_locked = Ped{};
        g_lockedModel.clear();
        util::log("see: unlocked");
    } else if (sub == "mark") {
        setMark(a1);
    } else if (sub == "marks") {
        g_marks.assign(args.begin() + 1, args.end());
        g_markAt = 0;
        if (!g_marks.empty()) setMark(g_marks[0]);
    } else if (sub == "markkey") {
        g_markKey = int(strtol(a1.c_str(), nullptr, 0)) & 0xFF;
        util::log("see: mark key 0x%02X", g_markKey);
    } else if (sub == "stop") {
        for (const Module* m : modules())
            if (m->stop) m->stop();
        for (Csv* c : csvs()) c->flush();
        g_auto = false;  // the idle lock search stops, so see stop leaves the idle cost at zero...
        g_used = false;  // ...until see lock auto or a probe that needs a lock asks again (locked() turns it back on)
        util::log("see: every probe stopped");
    } else if (sub == "status") {
        const Ped p = locked();
        util::log("see: mark %s, lock %s, ped %llX:%llX, faulted natives %d", g_mark.c_str(), g_auto ? "auto" : "by hand",
                  (unsigned long long)p.a, (unsigned long long)p.b, int(g_faulted.size()));
    } else {
        for (const Module* m : modules())
            if (sub == m->name) {
                m->command(Args(args.begin() + 1, args.end()));
                return;
            }
        util::log("lab: see: use probe on [RADIUS] | probe off | nearest | target | lock auto|aim | unlock | mark LABEL | marks A B... | "
                  "markkey VK | status | stop");
        for (const Module* m : modules()) util::log("lab: see: %s", m->usage);
    }
}

void tick(double now) {
    if (!g_used) return;
    if (g_markKey && !g_marks.empty()) {
        const bool down = (GetAsyncKeyState(g_markKey) & 0x8000) != 0;
        if (down && !g_markDown) {
            g_markAt = (g_markAt + 1) % g_marks.size();
            setMark(g_marks[g_markAt]);
        }
        g_markDown = down;
    }
    const bool ready = playerReady();
    if (ready && g_auto && now >= g_nextLock && !toHandle(locked()).valid()) {
        g_nextLock = now + 0.5;
        findLock();
    }
    for (const Module* m : modules())
        if (m->tick) m->tick(now);  // also while you're dead: a probe may have something to put back
    if (now >= g_nextFlush) {
        g_nextFlush = now + 2.0;
        for (Csv* c : csvs()) c->flush();
    }
}
}  // namespace see
#endif
