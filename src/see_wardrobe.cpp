// Kerosene - developer lab: wardrobe probe. Lab builds only. See see_probe.h.
//
// Question: what does the character's game wardrobe really hold (the child records under the character node's wardrobe
// item), what does the game change while you buy / equip / use things, and can ONE owned record be taken back out
// through the game's own removal code? Wardrobe "Add All to Wardrobe" added thousands of catalog items to the
// character's inventory, so story missions that want a piece of clothing acquired see it as already owned. There is no
// removal path in the trainer yet.
//
//   see wardrobe dump [ITEM]        read-only snapshot for the current player ped's character: totals (records, distinct
//                                   items, worn), then the records matching ITEM (hash with or without 0x, or a catalog
//                                   name), or with no ITEM: totals, the first 15 records, the items with more than one
//                                   record, and the native counts for the first 3 distinct items. Writes see_wardrobe.csv.
//   see wardrobe watch on [SECONDS] read-only watcher (default 1.0 s, clamped 0.2..10), reads the records every
//   see wardrobe watch off         interval (one walk in flight, next walk due one interval after it completed) and logs
//                                   only changes with a timestamp: added, removed, worn 0->1 / 1->0, qty X->Y, slot
//                                   changed (and item changed); summary on watch off / stop.
//   see wardrobe remove ITEM yes    EXPERIMENTAL: remove ONE owned record of ITEM through the game's own removal code.
//                                   Needs the literal third argument yes. Refuses unless the player is alive/ready, no
//                                   mission is running (weatherfix::missionNow), ITEM isn't a body item or the wardrobe
//                                   itself, and it has an unworn record with quantity 1; takes the first such record.
//                                   Reads the records again ~0.5 s later and says removed OK / still present.
//                                   Writes see_wardrobetest.csv.
//   see wardrobe status             what the probe is doing now.
//
// How records are read: the same traversal wardrobe.cpp load() makes (inventory -> character node 0x4F31C2D3 ->
// wardrobe 0x350BCC77 in slot 0x3DABBFA7 -> child records), duplicated here with the framework's SEH-guarded
// see::call and the same bounds (root climb up to 8, then 64 / 256 / 8192 children; wardrobe.cpp keeps 64 root
// children, 256 per character node and 8192 per wardrobe). Record: +0x00 GUID (16 bytes), +0x10 item, +0x14 parent
// GUID, +0x24 slot, +0x28 worn byte, +0x30 quantity (u32), +0x38 child count. The character is picked as wardrobe.cpp
// does: VI_GET_PERSCHAR_CHARACTER_HASH (0xD058819F Lucia, else Jason), with the body item (0x28B9713F male /
// 0xF31883A7 female) as backup.
//
// The traversal is incremental: one small state machine (Walk), one walk in flight at a time. It resolves the ped,
// inventory id, character hash and wardrobe GUID roots, then walks root children -> character nodes -> wardrobe nodes
// -> record children, spending at most kPollBudget (112, adjustable) guarded native reads per tick() frame on the UI
// fiber and keeping its place between frames. A 2,750-record wardrobe therefore takes ~25+ frames (about 1 s at
// 30 fps) instead of one 60+ ms frame; nothing ever runs a full walk inside one frame. When a walk completes it
// yields the same Snap as before and the owner (dump, watch poll, remove pre-read, remove verify) goes on exactly as
// a synchronous snapshot used to. The player-ready check is at the start of the walk and the ped handle is recorded
// there: a walk whose ped changed or is gone mid-walk aborts (logged) with a failed snapshot. Watch schedules its next
// walk one interval after the previous walk COMPLETED (a slow walk never piles up); a dump, remove or verify asked
// for while another walk is in flight waits for that walk to finish first (dump / remove background reads; a remove
// stays Pending until its walk is done, and the verify read starts only after kVerifyDelay). The work runs in tick()
// on the UI fiber, only when a command has asked for it (dump pending, watch timer due, remove pending or verify
// timer due); nothing runs by itself and there are no waits anywhere.
//
// The removal (static RE on build 1.0.2.1, from another lane; research/weapons/NOTES.md): the game's
// _REMOVE_WEAPON_FROM_PED_BY_GUID native (0x6E7EEB7AAE3C48EA) is a thin wrapper over the generic internal removal
// 0x04AA4F90 -> 0x0114A4C0 (remove by instance GUID through the pooled transaction path). It has no weapon/clothing
// type check and takes the ped, a pointer to the 16-byte instance GUID and a reason tag. The call shape is the one
// proven in weapons.cpp clearGhosts() (lines 191-223): alignas(16) uint64_t g[4] = {guid[0], guid[1], 0, 0};
// (ped, g, 0x8F86DE4F, the reason the game's own removes pass). Whether the deep apply accepts clothing is not verified
// yet: the record gone from a fresh traversal says yes; a refused / no-op status with the record still present says no.
// The earlier idea of MakeChange with a negative amount through wallet.cpp addItems' builder is NOT used: static RE
// found MakeChange only ever gets positive amounts from game callers.
//
// CSV files (see::Csv; the common columns session,time,mark,ped,model,... come first, so "time" is the common time
// column and "ped" is the player ped):
//   see_wardrobe.csv      one row per owned record of a dump (filtered: the matching records; no filter: all records,
//                         capped at 8192 rows). Own columns: char (character label), guid1, guid2, item, itemName,
//                         slot, slotName ("wardrobe" for 3DABBFA7, "-" otherwise: the repo has no clothing slot-name
//                         table), worn, qty, childCount, totalRecords.
//   see_wardrobetest.csv  one row per remove attempt. Own columns: item, itemName, guid1, guid2, slot, amount
//                         (records targeted: 1; the GUID removal takes no amount), txResult (the int status
//                         _REMOVE_WEAPON_FROM_PED_BY_GUID returned, or "-" when it wasn't available), beforeCount,
//                         afterCount (_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, item, FALSE) before / after;
//                         "n/a" when the native didn't answer), beforeTotal, afterTotal (wardrobe record totals),
//                         recordGone (1 / 0 / -1), outcome ("removed OK" only when the GUID is gone, "still present"
//                         otherwise, "fault, not verified" when the native faulted, "unverified" when the records
//                         couldn't be read back), faultNote.
#include "see_probe.h"

#ifdef KEROSENE_SEE
#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {
// ---- inventory / wardrobe natives: the exact ids wardrobe.cpp and inventory.cpp use ----
constexpr uint64_t kGetInventoryId = 0x5C09919CEC2DCB5Dull;  // _INVENTORY_GET_INVENTORY_ID_FROM_PED(ped) -> int
constexpr uint64_t kGuidFromItem = 0xE7A37576779202C1ull;    // _INVENTORY_GET_GUID_FROM_ITEMID(inv, parent*, item, slot, out*) -> BOOL
constexpr uint64_t kGetItem = 0x3B546F7668FF1710ull;         // _INVENTORY_GET_INVENTORY_ITEM(inv, guid*, out*, BOOL) -> BOOL
constexpr uint64_t kGetChild = 0xD4C7C4BB3265B7A0ull;        // _INVENTORY_GET_INVENTORY_ITEM_CHILD(inv, guid*, index, out*) -> BOOL
constexpr uint64_t kCountWithItem = 0x0368842118780FA2ull;   // _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, item, BOOL) -> int
constexpr uint64_t kCharHash = 0xE14D40F7F7B2B95Dull;        // VI_GET_PERSCHAR_CHARACTER_HASH(ped) -> int
constexpr uint32_t kCharacterItem = 0x4F31C2D3u, kWardrobeItem = 0x350BCC77u, kWardrobeSlot = 0x3DABBFA7u;
constexpr uint32_t kMale = 0x28B9713Fu, kFemale = 0xF31883A7u;  // the body items; wardrobe.cpp's kJason 0x072B3FF4, kLucia 0xD058819F
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr int kClimbMax = 8;              // wardrobe.cpp load(): the climb from the wardrobe to the root
constexpr uint32_t kMaxRootKids = 64;     // wardrobe.cpp load(): root children looked at
constexpr uint32_t kMaxCharKids = 256;    // wardrobe.cpp load(): character node children looked at
constexpr uint32_t kMaxWardrobeKids = 8192;  // wardrobe.cpp load(): wardrobe records looked at
constexpr int kPollBudget = 112;  // one incremental walk: guarded native reads spent per tick() frame (adjustable)
constexpr size_t kDumpFirstRecords = 15;  // dump with no filter: records listed in full
constexpr int kDumpCountItems = 3;        // dump with no filter: distinct items that get native count queries
constexpr size_t kMaxLogMatches = 256;    // dump with a filter: matching records listed in the log
constexpr int kCsvCap = 8192;             // rows written to see_wardrobe.csv per dump
constexpr double kMinWatch = 0.2, kMaxWatch = 10.0, kDefaultWatch = 1.0;
constexpr double kWarnEvery = 5.0;        // seconds: repeated identical warning lines are rate-limited to one per this

// ---- the experimental removal: RE result from another lane (static RE on 1.0.2.1, research/weapons/NOTES.md) ----
// _REMOVE_WEAPON_FROM_PED_BY_GUID (0x6E7EEB7AAE3C48EA) -> generic internal removal 0x04AA4F90 -> 0x0114A4C0 (remove
// by instance GUID through the pooled transaction path); no weapon/clothing type check; 15 callers, all count=1.
// Call shape copied from weapons.cpp clearGhosts() (lines 191-223): the ped, the 16-byte GUID of the record (its
// bytes from +0x00, zero-padded to 16 bytes in a uint64_t[4]), the reason 0x8F86DE4F. What the returned int means
// (status 0 = accepted?) is not known yet; it is logged and written to the CSV.
constexpr uint64_t kRemoveByGuid = 0x6E7EEB7AAE3C48EAull;  // _REMOVE_WEAPON_FROM_PED_BY_GUID(ped, GUID*, reason) -> int
constexpr uint32_t kRemoveReason = 0x8F86DE4Fu;            // the reason the game's own removes pass (weapons.cpp kRemoveReason)
constexpr uint32_t kRemoveRecords = 1;                     // exactly one record per command (the CSV "amount" column)
constexpr double kVerifyDelay = 0.5;                       // seconds after the call before the records are read again

constexpr int kNoAnswer = INT_MIN;  // a guarded native that didn't answer

struct Rec {
    uint64_t guid[2] = {0, 0};
    uint32_t item = 0, slot = 0, qty = 0, kids = 0;
    bool worn = false;
};

enum class RemoveState { None, Pending, Verifying };

// ---- state ----
bool g_watch = false;
double g_watchInterval = kDefaultWatch;
double g_watchNext = 0;  // next poll; 0: on the next tick
bool g_watchSeeded = false;
long g_polls = 0, g_adds = 0, g_removes = 0, g_changes = 0;
int g_seedTotal = 0, g_lastTotal = 0;

struct WatchRec { uint32_t item = 0, slot = 0, qty = 0, kids = 0; bool worn = false; };
std::map<std::pair<uint64_t, uint64_t>, WatchRec> g_prev;

struct Throttle { double last = 0; int suppressed = 0; };
std::map<std::string, Throttle> g_throttle;

bool g_dumpPending = false;
uint32_t g_dumpItem = 0;  // 0: no filter
std::string g_dumpName;

RemoveState g_removeState = RemoveState::None;
uint32_t g_removeItem = 0;
std::string g_removeLabel;
bool g_removeFaulted = false;  // a call faulted: remove is off for the rest of the session
double g_removeVerifyAt = 0;

// What the records said before the removal call, kept for the verification row.
struct Before {
    Ped ped{};
    uint32_t item = 0, slot = 0, qty = 0;
    uint64_t guid[2] = {0, 0};
    std::string itemName, tx;
    int total = 0;
    int countFalse = kNoAnswer, countTrue = kNoAnswer;
};
Before g_before;

// Own CSV columns; values written in this exact order. "time" and "ped" are the common Csv columns.
see::Csv g_csv("wardrobe", "char,guid1,guid2,item,itemName,slot,slotName,worn,qty,childCount,totalRecords");
see::Csv g_testCsv("wardrobetest", "item,itemName,guid1,guid2,slot,amount,txResult,beforeCount,afterCount,beforeTotal,afterTotal,"
                                   "recordGone,outcome,faultNote");

// ---- small helpers ----
uint32_t u32at(const uint8_t* b, int off) {
    uint32_t v = 0;
    memcpy(&v, b + off, 4);
    return v;
}

std::string csvSafe(const std::string& s) {
    std::string o = s;
    for (char& c : o)
        if (c == ',' || c == '\r' || c == '\n') c = ';';
    return o;
}

std::string optInt(int v) { return v == kNoAnswer ? std::string("n/a") : util::fmt("%d", v); }

// Name from the wardrobe catalog (covers the extras too), else the item list's catalog, else "Item XXXXXXXX".
std::string itemName(uint32_t item) {
    if (item == kMale) return "Body (male)";
    if (item == kFemale) return "Body (female)";
    std::string n = wardrobe::itemLabel(item);
    if (n.empty()) n = items::label(item);
    if (n.empty()) n = util::fmt("Item %08X", item);
    return n;
}

// No clothing slot-name table exists in the repo (a clothing record's slot is the item type's slot hash); only the
// wardrobe's own slot has a known name here. "" when unknown.
std::string slotLabel(uint32_t slot) {
    if (slot == kWardrobeSlot) return "wardrobe";
    return std::string();
}

std::string slotText(uint32_t slot) {
    const std::string n = slotLabel(slot);
    return n.empty() ? util::fmt("%08X", slot) : util::fmt("%08X (%s)", slot, n.c_str());
}

// true: skip this line (the same key was logged less than `every` seconds ago); false: log it, *suffix notes how
// many identical lines were suppressed since the last one.
bool throttled(const std::string& key, double now, double every, std::string* suffix) {
    Throttle& t = g_throttle[key];
    if (t.last > 0 && now >= t.last && now - t.last < every) {
        ++t.suppressed;
        return true;
    }
    *suffix = t.suppressed > 0 ? util::fmt(" (%d identical line(s) suppressed)", t.suppressed) : std::string();
    t.last = now;
    t.suppressed = 0;
    return false;
}

// ---- guarded natives (see::call: SEH, and a faulted native is off for the session) ----
// 1 the game says yes, 0 the game says no, -1 the native is unavailable or faulted.
template <class... A>
int invYes(uint64_t id, const char* name, A... a) {
    BOOL ok = FALSE;
    if (!see::call(id, name, &ok, a...)) return -1;
    return ok != FALSE ? 1 : 0;
}

// The record native's output buffer is the 128 bytes wardrobe.cpp's Rec uses. The GUID is passed zero-padded to 32 bytes.
int getRecord(int inv, const uint64_t g[2], uint8_t* out) {
    alignas(16) uint64_t gg[4] = {g[0], g[1], 0, 0};
    return invYes(kGetItem, "INVENTORY_GET_INVENTORY_ITEM", inv, gg, out, FALSE);
}

int getChild(int inv, const uint64_t g[2], uint32_t i, uint8_t* out) {
    alignas(16) uint64_t gg[4] = {g[0], g[1], 0, 0};
    return invYes(kGetChild, "_INVENTORY_GET_INVENTORY_ITEM_CHILD", inv, gg, int(i), out);
}

struct Counts {
    int countFalse = kNoAnswer;  // _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, item, FALSE)
    int countTrue = kNoAnswer;   // ... (inv, item, TRUE)
    bool guidCallOk = false;     // the call itself went through
    bool guidOk = false;         // its BOOL answer
    uint64_t guid[2] = {0, 0};
};

Counts nativeCounts(int inv, uint32_t item, uint32_t slot) {
    Counts c;
    if (!see::call(kCountWithItem, "_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID", &c.countFalse, inv, item, BOOL(FALSE)))
        c.countFalse = kNoAnswer;
    if (!see::call(kCountWithItem, "_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID", &c.countTrue, inv, item, BOOL(TRUE)))
        c.countTrue = kNoAnswer;
    alignas(16) uint64_t zero[4] = {}, g[4] = {};
    BOOL ok = FALSE;
    if (see::call(kGuidFromItem, "INVENTORY_GET_GUID_FROM_ITEMID", &ok, inv, zero, item, slot, g)) {
        c.guidCallOk = true;
        c.guidOk = ok != FALSE;
        c.guid[0] = g[0], c.guid[1] = g[1];
    }
    return c;
}

std::string countsText(const Counts& c, uint32_t slot) {
    std::string g;
    if (!c.guidCallOk) g = "n/a (native off)";
    else if (c.guidOk) g = util::fmt("ok guid %016llX%016llX", (unsigned long long)c.guid[0], (unsigned long long)c.guid[1]);
    else g = "false";
    return util::fmt("COUNT_WITH_ITEMID(FALSE)=%s (TRUE)=%s; GUID_FROM_ITEMID(item, slot %08X)=%s", optInt(c.countFalse).c_str(),
                     optInt(c.countTrue).c_str(), slot, g.c_str());
}

// ---- the snapshot: the load() traversal of wardrobe.cpp, guarded, spread over frames as one incremental walk ----
struct Snap {
    bool ok = false;
    bool faulted = false;
    std::string why;
    Ped ped{};
    int inv = -1;
    uint32_t charHash = 0;
    std::string label;  // "Jason", "Lucia", or with the body item as the backup, or "unknown"
    int bodyMale = -1;
    uint32_t characterSlot = 0;
    uint64_t charGuid[2] = {0, 0}, wardrobeGuid[2] = {0, 0};
    int characterNodes = 0, wardrobes = 0;
    std::vector<Rec> recs;
};

enum class WalkOwner { None, Watch, Dump, Remove, Verify };
enum class WStage { Init, Inventory, CharHash, GuidLookup, Climb, RootRead, RootKids, CharKids, WardrobeKids, Finish, Done };

struct Candidate {
    uint32_t slot = 0;
    int bodyMale = -1;
    uint64_t charGuid[2] = {0, 0}, wardrobeGuid[2] = {0, 0};
    std::vector<Rec> recs;
};

// One walk in flight (at most). Every stage that reads spends one of the frame's kPollBudget guarded native reads;
// Init, Finish and the "done with this node" transitions cost none. The traversal order, bounds and the resulting
// Snap are exactly those of the single-call snapshot this used to be.
struct Walk {
    bool active = false;
    WalkOwner owner = WalkOwner::None;
    uint32_t filter = 0;  // dump: the ITEM filter the request carried (0: no filter)
    std::string filterName;
    WStage stage = WStage::Init;
    Snap snap;
    Ped ped{};
    uint64_t cur[2] = {0, 0};  // the node whose children are being read
    int climbUp = 0;
    uint32_t rootKids = 0, rootIdx = 0;
    Candidate cand;
    std::vector<Candidate> cands;
    uint32_t cKids = 0, cIdx = 0;
    uint64_t wguid[2] = {0, 0};
    uint32_t wKids = 0, wIdx = 0;
    alignas(16) uint8_t buf[128] = {}, cbuf[128] = {}, wbuf[128] = {}, ebuf[128] = {};
};
Walk g_walk;

// The owners' completion handlers (defined below with dump, watch and remove).
void completeDump(double now, uint32_t filter, const std::string& filterName, const Snap& s);
void completeWatch(double now, const Snap& s);
void completeRemoveRequest(double now, const Snap& s);
void completeVerify(double now, const Snap& s);
void stopWatch(bool announce);

void walkFail(bool faulted, const std::string& why) {
    g_walk.snap.ok = false;
    g_walk.snap.faulted = faulted;
    g_walk.snap.why = why;
    g_walk.stage = WStage::Done;
}

// One step: a transition that needs no native, or one guarded native read (used++). Leaves the stage unchanged
// only when the frame's budget is spent.
void walkStep(int& used) {
    Walk& w = g_walk;
    Snap& out = w.snap;
    switch (w.stage) {
    case WStage::Init: {
        const Ped me = game::me();
        w.ped = me;  // the ped this walk reads; a walk whose ped changes or is gone aborts
        out.ped = me;
        if (!game::exists(me)) {
            walkFail(false, "the player ped doesn't exist");
            return;
        }
        w.stage = WStage::Inventory;
        return;
    }
    case WStage::Inventory: {
        if (used >= kPollBudget) return;
        ++used;
        int inv = -1;
        if (!see::call(kGetInventoryId, "_INVENTORY_GET_INVENTORY_ID_FROM_PED", &inv, w.ped)) {
            walkFail(true, "_INVENTORY_GET_INVENTORY_ID_FROM_PED is unavailable or faulted");
            return;
        }
        out.inv = inv;
        if (inv == 0 || inv == -1) {
            walkFail(false, util::fmt("no story-character inventory (inventory id %d): the ped you are isn't Jason or Lucia?", inv));
            return;
        }
        w.stage = WStage::CharHash;
        return;
    }
    case WStage::CharHash: {
        if (used >= kPollBudget) return;
        ++used;
        int ch = 0;
        if (see::call(kCharHash, "VI_GET_PERSCHAR_CHARACTER_HASH", &ch, w.ped)) out.charHash = uint32_t(ch);
        // A hash that didn't answer only costs the label: the body item below still tells Jason from Lucia.
        w.stage = WStage::GuidLookup;
        return;
    }
    case WStage::GuidLookup: {
        if (used >= kPollBudget) return;
        ++used;
        alignas(16) uint64_t zero[4] = {}, g[4] = {};
        BOOL ok = FALSE;
        if (!see::call(kGuidFromItem, "INVENTORY_GET_GUID_FROM_ITEMID", &ok, out.inv, zero, kWardrobeItem, kWardrobeSlot, g)) {
            walkFail(true, "INVENTORY_GET_GUID_FROM_ITEMID is unavailable or faulted");
            return;
        }
        if (!ok) {
            walkFail(false, "no wardrobe (0x350BCC77 in slot 0x3DABBFA7) in this character's inventory");
            return;
        }
        w.cur[0] = g[0], w.cur[1] = g[1];
        w.climbUp = 0;
        w.stage = WStage::Climb;
        return;
    }
    case WStage::Climb: {  // climb from the wardrobe to the root, as load() does: up to kClimbMax record reads
        if (used >= kPollBudget) return;
        ++used;
        const int r = getRecord(out.inv, w.cur, w.buf);
        if (r < 0) {
            walkFail(true, "INVENTORY_GET_INVENTORY_ITEM is unavailable or faulted");
            return;
        }
        if (r == 0) { w.stage = WStage::RootRead; return; }
        uint64_t parent[2] = {};
        memcpy(parent, w.buf + 0x14, 16);
        ++w.climbUp;
        if (!(parent[0] | parent[1])) { w.stage = WStage::RootRead; return; }
        w.cur[0] = parent[0], w.cur[1] = parent[1];
        if (w.climbUp >= kClimbMax) w.stage = WStage::RootRead;
        return;
    }
    case WStage::RootRead: {
        if (used >= kPollBudget) return;
        ++used;
        const int rootRead = getRecord(out.inv, w.cur, w.buf);
        if (rootRead <= 0) {
            walkFail(rootRead < 0, rootRead < 0 ? "INVENTORY_GET_INVENTORY_ITEM is unavailable or faulted" : "the inventory root record couldn't be read");
            return;
        }
        w.rootKids = std::min<uint32_t>(u32at(w.buf, 0x38), kMaxRootKids);
        w.rootIdx = 0;
        w.stage = WStage::RootKids;
        return;
    }
    case WStage::RootKids: {
        if (w.rootIdx >= w.rootKids) { w.stage = WStage::Finish; return; }
        if (used >= kPollBudget) return;
        ++used;
        const int cr = getChild(out.inv, w.cur, w.rootIdx, w.cbuf);
        if (cr < 0) {
            walkFail(true, "_INVENTORY_GET_INVENTORY_ITEM_CHILD is unavailable or faulted");
            return;
        }
        if (cr == 0 || u32at(w.cbuf, 0x10) != kCharacterItem) { ++w.rootIdx; return; }
        ++out.characterNodes;
        w.cand = Candidate{};
        w.cand.slot = u32at(w.cbuf, 0x24);
        memcpy(w.cand.charGuid, w.cbuf, 16);
        w.cKids = std::min<uint32_t>(u32at(w.cbuf, 0x38), kMaxCharKids);
        w.cIdx = 0;
        w.stage = WStage::CharKids;
        return;
    }
    case WStage::CharKids: {
        if (w.cIdx >= w.cKids) {  // this character node is done
            w.cands.push_back(std::move(w.cand));
            w.cand = Candidate{};
            ++w.rootIdx;
            w.stage = WStage::RootKids;
            return;
        }
        if (used >= kPollBudget) return;
        ++used;
        const int wr = getChild(out.inv, w.cand.charGuid, w.cIdx, w.wbuf);
        if (wr < 0) {
            walkFail(true, "_INVENTORY_GET_INVENTORY_ITEM_CHILD is unavailable or faulted");
            return;
        }
        if (wr == 0 || u32at(w.wbuf, 0x10) != kWardrobeItem) { ++w.cIdx; return; }
        ++out.wardrobes;
        memcpy(w.wguid, w.wbuf, 16);
        if (!(w.cand.wardrobeGuid[0] | w.cand.wardrobeGuid[1])) {
            w.cand.wardrobeGuid[0] = w.wguid[0];
            w.cand.wardrobeGuid[1] = w.wguid[1];
        }
        w.wKids = std::min<uint32_t>(u32at(w.wbuf, 0x38), kMaxWardrobeKids);
        w.wIdx = 0;
        w.stage = WStage::WardrobeKids;
        return;
    }
    case WStage::WardrobeKids: {
        if (w.wIdx >= w.wKids) {  // this wardrobe is done
            ++w.cIdx;
            w.stage = WStage::CharKids;
            return;
        }
        if (used >= kPollBudget) return;
        ++used;
        const int er = getChild(out.inv, w.wguid, w.wIdx, w.ebuf);
        if (er < 0) {
            walkFail(true, "_INVENTORY_GET_INVENTORY_ITEM_CHILD is unavailable or faulted");
            return;
        }
        if (er == 0) { ++w.wIdx; return; }
        Rec rec;
        memcpy(rec.guid, w.ebuf, 16);
        rec.item = u32at(w.ebuf, 0x10);
        rec.slot = u32at(w.ebuf, 0x24);
        rec.worn = w.ebuf[0x28] != 0;
        rec.qty = u32at(w.ebuf, 0x30);
        rec.kids = u32at(w.ebuf, 0x38);
        if (rec.item == kMale) w.cand.bodyMale = 1;
        else if (rec.item == kFemale) w.cand.bodyMale = 0;
        w.cand.recs.push_back(rec);
        ++w.wIdx;
        return;
    }
    case WStage::Finish: {
        if (w.cands.empty()) {
            walkFail(false, "the inventory root has no character node (0x4F31C2D3)");
            return;
        }
        // The character the ped is: hash first (Lucia 0xD058819F, else Jason), body item as the backup, first otherwise.
        const int wantMale = out.charHash == kLucia ? 0 : 1;
        size_t pick = 0;
        for (size_t k = 0; k < w.cands.size(); ++k)
            if (w.cands[k].bodyMale == wantMale) { pick = k; break; }
        Candidate& c = w.cands[pick];
        out.characterSlot = c.slot;
        out.bodyMale = c.bodyMale;
        memcpy(out.charGuid, c.charGuid, 16);
        memcpy(out.wardrobeGuid, c.wardrobeGuid, 16);
        out.recs = std::move(c.recs);
        if (out.charHash == kLucia) out.label = "Lucia";
        else if (out.charHash == kJason) out.label = "Jason";
        else if (c.bodyMale == 1) out.label = "Jason (body item)";
        else if (c.bodyMale == 0) out.label = "Lucia (body item)";
        else out.label = "unknown";
        out.ok = true;
        w.stage = WStage::Done;
        return;
    }
    case WStage::Done:
        return;
    }
}

void cancelWalk() { g_walk = Walk{}; }

void startWalk(WalkOwner owner) {
    g_walk = Walk{};
    g_walk.active = true;
    g_walk.owner = owner;
    g_walk.stage = WStage::Init;
}

void completeWalk(double now) {
    const WalkOwner owner = g_walk.owner;
    g_walk.active = false;
    g_walk.owner = WalkOwner::None;
    const Snap s = std::move(g_walk.snap);
    const uint32_t filter = g_walk.filter;
    const std::string filterName = g_walk.filterName;
    g_walk = Walk{};  // the next walk starts from a clean machine; the owner handlers never start one themselves
    switch (owner) {
    case WalkOwner::Dump: completeDump(now, filter, filterName, s); break;
    case WalkOwner::Remove: completeRemoveRequest(now, s); break;
    case WalkOwner::Verify: completeVerify(now, s); break;
    case WalkOwner::Watch: completeWatch(now, s); break;
    default: break;
    }
}

// Advances the walk in flight by at most kPollBudget guarded native reads this frame, then hands a completed
// result to its owner. A walk whose player ped changed or is gone mid-walk is aborted first (logged).
void advanceWalk(double now) {
    if (!g_walk.active) return;
    if (g_walk.stage != WStage::Init && g_walk.stage != WStage::Done) {
        const Ped me = game::me();
        if (me != g_walk.ped || !game::exists(g_walk.ped)) {
            util::log("see: wardrobe: walk: aborted: the player ped changed or is gone mid-walk (%016llX%016llX -> %016llX%016llX)",
                      (unsigned long long)g_walk.ped.a, (unsigned long long)g_walk.ped.b, (unsigned long long)me.a, (unsigned long long)me.b);
            walkFail(false, "the player ped changed or is gone mid-walk");
        }
    }
    int used = 0;
    while (g_walk.active && g_walk.stage != WStage::Done && used < kPollBudget) walkStep(used);
    if (g_walk.active && g_walk.stage == WStage::Done) completeWalk(now);
}

// ---- ITEM arguments: hex with or without 0x, or a catalog name ----
struct ItemQuery {
    bool ok = false;
    uint32_t hash = 0;
    std::string label, error;
};

ItemQuery resolveItem(const std::string& text) {
    ItemQuery q;
    const std::string t = util::trim(text);
    if (t.empty()) {
        q.error = "empty ITEM";
        return q;
    }
    std::string h = t;
    bool hex = true;
    if (h.size() > 2 && h[0] == '0' && (h[1] == 'x' || h[1] == 'X')) h = h.substr(2);
    if (h.empty() || h.size() > 8) hex = false;
    for (char c : h)
        if (!std::isxdigit(static_cast<unsigned char>(c))) {
            hex = false;
            break;
        }
    if (hex) {
        const unsigned long v = strtoul(h.c_str(), nullptr, 16);
        if (v == 0 || v > 0xFFFFFFFFul) {
            q.error = "hex ITEM must be a nonzero 32-bit hash";
            return q;
        }
        q.hash = uint32_t(v);
        q.label = itemName(q.hash);
        q.ok = true;
        return q;
    }
    // A catalog name: the wardrobe catalog first (wardrobe::findItems covers the catalog and the extras), then the
    // item list's names; exactly one distinct hash is needed.
    std::vector<std::pair<uint32_t, std::string>> found = wardrobe::findItems(t, 8);
    for (const auto& m : items::findItems(t, 8)) {
        bool dup = false;
        for (const auto& f : found)
            if (f.first == m.first) { dup = true; break; }
        if (!dup) found.push_back(m);
    }
    if (found.empty()) {
        q.error = util::fmt("no catalog item matches \"%s\" (pass the item hash)", t.c_str());
        return q;
    }
    if (found.size() > 1) {
        std::string names;
        for (size_t i = 0; i < found.size() && i < 5; ++i)
            names += (i ? "; " : "") + util::fmt("%08X %s", found[i].first, found[i].second.c_str());
        q.error = util::fmt("\"%s\" is ambiguous (%d items: %s%s); pass the item hash", t.c_str(), int(found.size()), names.c_str(),
                            found.size() > 5 ? "; ..." : "");
        return q;
    }
    q.hash = found[0].first;
    q.ok = q.hash != 0;
    if (!q.ok) q.error = "the catalog match has a zero hash";
    else q.label = itemName(q.hash);
    return q;
}

// ---- logging helpers ----
void logRecord(const char* tag, size_t idx, const Rec& r) {
    util::log("see: wardrobe: %s[%d] guid %016llX%016llX item %08X (%s) slot %s worn %d qty %u children %u", tag, int(idx),
              (unsigned long long)r.guid[0], (unsigned long long)r.guid[1], r.item, itemName(r.item).c_str(), slotText(r.slot).c_str(),
              r.worn ? 1 : 0, r.qty, r.kids);
}

// What the CSV's common Sample columns hold for the player's own rows: the player-only readings, no ped sampled
// against itself (the same fields see_lights uses when nothing is locked).
see::Sample playerSample() {
    see::Sample s;
    if (!see::playerReady()) return s;
    const see::PlayerInfo pi = see::playerInfo();
    s.crouch = pi.crouch;
    s.speed = pi.speed;
    s.weatherPrev = pi.weatherPrev;
    s.weatherNext = pi.weatherNext;
    s.hour = pi.hour;
    s.minute = pi.minute;
    return s;
}

// ---- dump ----
// Runs when the dump's walk completes: same totals, log lines and CSV rows as the synchronous dump; `filter` /
// `filterName` are the ITEM the dump was queued with.
void completeDump(double now, uint32_t filter, const std::string& filterName, const Snap& s) {
    if (!s.ok) {
        util::log("see: wardrobe: dump %.3f: failed: %s%s", now, s.why.c_str(),
                  s.faulted ? " (a native faulted and is off for the session)" : "");
        return;
    }
    const int total = int(s.recs.size());
    std::map<uint32_t, int> perItem;
    int worn = 0;
    for (const Rec& r : s.recs) {
        ++perItem[r.item];
        if (r.worn) ++worn;
    }
    util::log("see: wardrobe: dump %.3f: %s, character slot %08X, inv %d: %d record(s), %d distinct item(s), %d worn; %d character node(s), %d wardrobe node(s)",
              now, s.label.c_str(), s.characterSlot, s.inv, total, int(perItem.size()), worn, s.characterNodes, s.wardrobes);
    const see::Sample sample = playerSample();
    std::vector<size_t> rows;  // indexes into s.recs: the records this dump writes to the CSV
    if (filter) {
        for (size_t k = 0; k < s.recs.size(); ++k)
            if (s.recs[k].item == filter) rows.push_back(k);
        util::log("see: wardrobe: item %08X (%s): %d record(s) in %s's wardrobe", filter, filterName.c_str(), int(rows.size()), s.label.c_str());
        for (size_t i = 0; i < rows.size() && i < kMaxLogMatches; ++i) logRecord("match", rows[i], s.recs[rows[i]]);
        if (rows.size() > kMaxLogMatches) util::log("see: wardrobe: ... and %d more matching record(s); see see_wardrobe.csv", int(rows.size() - kMaxLogMatches));
        // The GUID lookup needs a slot: the first matching record's, else 0 (whatever the game does with 0).
        const uint32_t slot = rows.empty() ? 0u : s.recs[rows[0]].slot;
        const Counts c = nativeCounts(s.inv, filter, slot);
        util::log("see: wardrobe: item %08X native: %s", filter, countsText(c, slot).c_str());
    } else {
        const size_t firstLog = std::min<size_t>(s.recs.size(), kDumpFirstRecords);
        for (size_t k = 0; k < firstLog; ++k) logRecord("rec", k, s.recs[k]);
        if (s.recs.size() > firstLog)
            util::log("see: wardrobe: ... first %d of %d record(s) logged; see_wardrobe.csv has every record", int(firstLog), total);
        // Items with more than one record, most records first.
        std::vector<std::pair<int, uint32_t>> many;
        for (const auto& kv : perItem)
            if (kv.second > 1) many.push_back({kv.second, kv.first});
        std::sort(many.begin(), many.end(), [](const std::pair<int, uint32_t>& a, const std::pair<int, uint32_t>& b) {
            return a.first != b.first ? a.first > b.first : a.second < b.second;
        });
        if (many.empty()) {
            util::log("see: wardrobe: no item has more than one record");
        } else {
            std::string acc;
            for (size_t i = 0; i < many.size(); ++i) {
                acc += (acc.empty() ? "" : "; ") + util::fmt("%d x %08X (%s)", many[i].first, many[i].second, itemName(many[i].second).c_str());
                if (acc.size() > 200 || i + 1 == many.size()) {
                    util::log("see: wardrobe: items with more than one record: %s%s", acc.c_str(),
                              i + 1 < many.size() ? util::fmt(" ... +%d more", int(many.size() - i - 1)).c_str() : "");
                    acc.clear();
                    if (i + 1 < many.size() && i > 60) break;
                }
            }
        }
        // The native counts for the first 3 distinct owned items, in record order.
        std::vector<uint32_t> first;
        for (const Rec& r : s.recs) {
            if (first.size() >= size_t(kDumpCountItems)) break;
            if (std::find(first.begin(), first.end(), r.item) == first.end()) first.push_back(r.item);
        }
        for (uint32_t item : first) {
            uint32_t slot = 0;
            for (const Rec& r : s.recs)
                if (r.item == item) { slot = r.slot; break; }
            const Counts c = nativeCounts(s.inv, item, slot);
            util::log("see: wardrobe: item %08X (%s) native: %s", item, itemName(item).c_str(), countsText(c, slot).c_str());
        }
        rows.resize(s.recs.size());
        for (size_t k = 0; k < rows.size(); ++k) rows[k] = k;
    }
    const int cap = std::min<int>(int(rows.size()), kCsvCap);
    for (int i = 0; i < cap; ++i) {
        const Rec& r = s.recs[rows[size_t(i)]];
        const std::string sl = slotLabel(r.slot);
        g_csv.row(s.ped, sample, util::fmt("%s,%016llX,%016llX,%08X,%s,%08X,%s,%d,%u,%u,%d", csvSafe(s.label).c_str(),
                                           (unsigned long long)r.guid[0], (unsigned long long)r.guid[1], r.item,
                                           csvSafe(itemName(r.item)).c_str(), r.slot, csvSafe(sl.empty() ? std::string("-") : sl).c_str(),
                                           r.worn ? 1 : 0, r.qty, r.kids, total));
    }
    if (int(rows.size()) > cap) util::log("see: wardrobe: dump: CSV capped at %d of %d row(s)", cap, int(rows.size()));
    util::log("see: wardrobe: dump: %d CSV row(s) written to see_wardrobe.csv", cap);
}

// ---- watch ----
void stopWatch(bool announce) {
    if (!g_watch) {
        if (announce) util::log("see: wardrobe: watch is not on");
        return;
    }
    if (g_walk.active && g_walk.owner == WalkOwner::Watch) cancelWalk();  // a walk in flight is dropped with the watch
    g_watch = false;
    g_prev.clear();
    g_watchSeeded = false;
    util::log("see: wardrobe: watch off: %ld poll(s); %d record(s) at the start, %d when it stopped; %ld added, %ld removed, %ld changed",
              g_polls, g_seedTotal, g_lastTotal, g_adds, g_removes, g_changes);
}

// Runs when a watch walk completes: the next walk is due one interval after this completion (a slow walk never
// piles up), then the same baseline / diff logging as the synchronous poll.
void completeWatch(double now, const Snap& s) {
    g_watchNext = now + g_watchInterval;
    if (!s.ok) {
        std::string extra;
        if (!throttled("watch:fail:" + s.why, now, kWarnEvery, &extra))
            util::log("see: wardrobe: watch %.3f: no snapshot: %s%s%s", now, s.why.c_str(),
                      s.faulted ? " (a native faulted and is off for the session)" : "", extra.c_str());
        if (s.faulted) {
            util::log("see: wardrobe: watch: stopping because a native faulted");
            stopWatch(false);
        }
        return;
    }
    ++g_polls;
    std::map<std::pair<uint64_t, uint64_t>, WatchRec> cur;
    for (const Rec& r : s.recs) cur[{r.guid[0], r.guid[1]}] = WatchRec{r.item, r.slot, r.qty, r.kids, r.worn};
    const int total = int(s.recs.size());
    if (!g_watchSeeded) {
        g_watchSeeded = true;
        g_seedTotal = g_lastTotal = total;
        g_prev.swap(cur);
        util::log("see: wardrobe: watch %.3f: baseline: %d record(s) in %s's wardrobe (character slot %08X, inv %d), polling every %.1f s",
                  now, total, s.label.c_str(), s.characterSlot, s.inv, g_watchInterval);
        return;
    }
    int adds = 0, rems = 0, chg = 0;
    for (const auto& kv : cur) {
        const uint64_t g0 = kv.first.first, g1 = kv.first.second;
        const WatchRec& r = kv.second;
        const auto it = g_prev.find(kv.first);
        if (it == g_prev.end()) {
            util::log("see: wardrobe: watch %.3f: added guid %016llX%016llX item %08X (%s) slot %s worn %d qty %u", now,
                      (unsigned long long)g0, (unsigned long long)g1, r.item, itemName(r.item).c_str(), slotText(r.slot).c_str(),
                      r.worn ? 1 : 0, r.qty);
            ++adds;
            continue;
        }
        const WatchRec& o = it->second;
        if (o.item != r.item) {
            util::log("see: wardrobe: watch %.3f: item changed guid %016llX%016llX %08X (%s) -> %08X (%s)", now,
                      (unsigned long long)g0, (unsigned long long)g1, o.item, itemName(o.item).c_str(), r.item, itemName(r.item).c_str());
            ++chg;
        }
        if (o.slot != r.slot) {
            util::log("see: wardrobe: watch %.3f: slot changed guid %016llX%016llX item %08X (%s) %s -> %s", now,
                      (unsigned long long)g0, (unsigned long long)g1, r.item, itemName(r.item).c_str(), slotText(o.slot).c_str(),
                      slotText(r.slot).c_str());
            ++chg;
        }
        if (o.worn != r.worn) {
            util::log("see: wardrobe: watch %.3f: worn %d->%d guid %016llX%016llX item %08X (%s)", now, o.worn ? 1 : 0, r.worn ? 1 : 0,
                      (unsigned long long)g0, (unsigned long long)g1, r.item, itemName(r.item).c_str());
            ++chg;
        }
        if (o.qty != r.qty) {
            util::log("see: wardrobe: watch %.3f: qty %u->%u guid %016llX%016llX item %08X (%s)", now, o.qty, r.qty,
                      (unsigned long long)g0, (unsigned long long)g1, r.item, itemName(r.item).c_str());
            ++chg;
        }
    }
    for (const auto& kv : g_prev) {
        if (cur.find(kv.first) != cur.end()) continue;
        const WatchRec& o = kv.second;
        util::log("see: wardrobe: watch %.3f: removed guid %016llX%016llX item %08X (%s) (last seen: slot %s worn %d qty %u)", now,
                  (unsigned long long)kv.first.first, (unsigned long long)kv.first.second, o.item, itemName(o.item).c_str(),
                  slotText(o.slot).c_str(), o.worn ? 1 : 0, o.qty);
        ++rems;
    }
    g_adds += adds;
    g_removes += rems;
    g_changes += chg;
    if (adds || rems || chg)
        util::log("see: wardrobe: watch %.3f: total %d record(s) (was %d): +%d added, -%d removed, %d changed this poll", now, total,
                  g_lastTotal, adds, rems, chg);
    g_lastTotal = total;
    g_prev.swap(cur);
}

// ---- remove: the experimental single-record removal through _REMOVE_WEAPON_FROM_PED_BY_GUID ----
void writeTestRow(const Before& b, const std::string& txResult, const std::string& afterCount, const std::string& afterTotal,
                  const std::string& recordGone, const char* outcome, const std::string& faultNote) {
    const see::Sample sm = playerSample();
    g_testCsv.row(b.ped, sm, util::fmt("%08X,%s,%016llX,%016llX,%08X,%u,%s,%s,%s,%s,%s,%s,%s,%s", b.item,
                                       csvSafe(b.itemName).c_str(), (unsigned long long)b.guid[0], (unsigned long long)b.guid[1],
                                       b.slot, kRemoveRecords, csvSafe(txResult).c_str(), optInt(b.countFalse).c_str(),
                                       csvSafe(afterCount).c_str(), std::to_string(b.total).c_str(), csvSafe(afterTotal).c_str(),
                                       csvSafe(recordGone).c_str(), csvSafe(outcome).c_str(), csvSafe(faultNote).c_str()));
}

// The remove asks for a walk after these refusal checks (no snapshot needed); the remove stays Pending while the
// walk reads the records, and completeRemoveRequest() below runs the pick and the call on the finished snapshot.
void startRemoveRequest(double now) {
    const uint32_t item = g_removeItem;
    const std::string name = g_removeLabel;
    if (g_removeFaulted) {
        g_removeState = RemoveState::None;
        util::log("see: wardrobe: remove: refused: a call faulted earlier this session; remove is off until restart");
        return;
    }
    if (!see::playerReady()) {
        g_removeState = RemoveState::None;
        util::log("see: wardrobe: remove: refused: the player ped isn't alive/ready");
        return;
    }
    if (item == kMale || item == kFemale) {
        g_removeState = RemoveState::None;
        util::log("see: wardrobe: remove: refused: %08X (%s) is a body/base item", item, name.c_str());
        return;
    }
    if (item == kWardrobeItem) {
        g_removeState = RemoveState::None;
        util::log("see: wardrobe: remove: refused: %08X is the wardrobe item itself", item);
        return;
    }
    const int mission = weatherfix::missionNow();
    if (mission == 1) {
        g_removeState = RemoveState::None;
        util::log("see: wardrobe: remove: refused: a mission or activity is running (weatherfix::missionNow() = 1)");
        return;
    }
    if (mission < 0)
        util::log("see: wardrobe: remove: note: whether a mission runs can't be checked on this build (weatherfix::missionNow() = %d); continuing",
                  mission);
    startWalk(WalkOwner::Remove);
}

// Runs when the remove's walk completes. Every refusal returns with the remove state back to None, as before.
void completeRemoveRequest(double now, const Snap& s) {
    g_removeState = RemoveState::None;
    const uint32_t item = g_removeItem;
    const std::string name = g_removeLabel;
    if (!s.ok) {
        util::log("see: wardrobe: remove: refused: %s%s", s.why.c_str(), s.faulted ? " (a native faulted and is off for the session)" : "");
        return;
    }
    std::vector<size_t> match, worn;
    for (size_t k = 0; k < s.recs.size(); ++k)
        if (s.recs[k].item == item) {
            match.push_back(k);
            if (s.recs[k].worn) worn.push_back(k);
        }
    if (match.empty()) {
        util::log("see: wardrobe: remove: refused: no owned wardrobe record has item %08X (%s) (%d record(s) read in %s's wardrobe, character slot %08X, inv %d)",
                  item, name.c_str(), int(s.recs.size()), s.label.c_str(), s.characterSlot, s.inv);
        return;
    }
    // The target: the first unworn matching record with quantity 1 (one piece; a stack is left alone).
    bool havePick = false;
    size_t pickIdx = 0;
    for (size_t k : match)
        if (!s.recs[k].worn && s.recs[k].qty == 1) { pickIdx = k; havePick = true; break; }
    if (!havePick) {
        if (worn.size() == match.size()) {
            util::log("see: wardrobe: remove: refused: all %d record(s) of %08X (%s) are worn; take it off first (nothing here changes worn or quantity)",
                      int(match.size()), item, name.c_str());
        } else {
            std::string qtys;
            for (size_t k : match)
                if (!s.recs[k].worn) qtys += (qtys.empty() ? "" : ",") + std::to_string(s.recs[k].qty);
            util::log("see: wardrobe: remove: refused: %08X (%s) has %d unworn record(s) but none with quantity 1 (qty %s); a single piece is required",
                      item, name.c_str(), int(match.size() - worn.size()), qtys.c_str());
        }
        return;
    }
    const Rec& rec = s.recs[pickIdx];
    const Counts before = nativeCounts(s.inv, item, rec.slot);
    util::log("see: wardrobe: remove: before: item %08X (%s) guid %016llX%016llX slot %s worn %d qty %u children %u; %d record(s) of this item (%d worn, %d unworn); %d record(s) in %s's wardrobe (character slot %08X, inv %d); native: %s",
              item, name.c_str(), (unsigned long long)rec.guid[0], (unsigned long long)rec.guid[1], slotText(rec.slot).c_str(),
              rec.worn ? 1 : 0, rec.qty, rec.kids, int(match.size()), int(worn.size()), int(match.size() - worn.size()),
              int(s.recs.size()), s.label.c_str(), s.characterSlot, s.inv, countsText(before, rec.slot).c_str());
    g_before = Before{};
    g_before.ped = s.ped;
    g_before.item = item;
    g_before.itemName = name;
    g_before.guid[0] = rec.guid[0], g_before.guid[1] = rec.guid[1];
    g_before.slot = rec.slot;
    g_before.qty = rec.qty;
    g_before.total = int(s.recs.size());
    g_before.countFalse = before.countFalse;
    g_before.countTrue = before.countTrue;
    // The proven call shape (weapons.cpp clearGhosts): the ped, the 16-byte GUID zero-padded in a uint64_t[4], the
    // reason; guarded here by see::call (SEH; a fault marks the native off for the session).
    alignas(16) uint64_t g[4] = {rec.guid[0], rec.guid[1], 0, 0};
    int status = 0;
    if (!see::call(kRemoveByGuid, "_REMOVE_WEAPON_FROM_PED_BY_GUID", &status, s.ped, g, kRemoveReason)) {
        g_removeFaulted = true;
        const std::string note = "_REMOVE_WEAPON_FROM_PED_BY_GUID is unavailable or faulted (marked off for the session)";
        util::log("see: wardrobe: remove: %s; not retrying, remove is off for the rest of the session", note.c_str());
        writeTestRow(g_before, "-", "n/a", "-1", "-1", "fault, not verified", note);
        return;
    }
    g_before.tx = util::fmt("%d", status);
    util::log("see: wardrobe: remove: _REMOVE_WEAPON_FROM_PED_BY_GUID(ped, %016llX%016llX, reason %08X) -> %d (0x%08X); reading the records again in %.0f ms",
              (unsigned long long)rec.guid[0], (unsigned long long)rec.guid[1], kRemoveReason, status, uint32_t(status), kVerifyDelay * 1000.0);
    g_removeVerifyAt = now + kVerifyDelay;
    g_removeState = RemoveState::Verifying;
}

// Runs when the verify walk completes (started kVerifyDelay after the call): same log line and CSV row as before.
void completeVerify(double now, const Snap& s) {
    g_removeState = RemoveState::None;
    const Before b = g_before;
    if (!s.ok) {
        util::log("see: wardrobe: remove: after %.0f ms (status %s): verification couldn't read the wardrobe: %s%s", kVerifyDelay * 1000.0,
                  b.tx.c_str(), s.why.c_str(), s.faulted ? " (a native faulted and is off for the session)" : "");
        writeTestRow(b, b.tx, "n/a", "-1", "-1", "unverified", s.why);
        return;
    }
    bool found = false;
    size_t at = 0;
    for (size_t k = 0; k < s.recs.size(); ++k)
        if (s.recs[k].guid[0] == b.guid[0] && s.recs[k].guid[1] == b.guid[1]) { found = true; at = k; break; }
    const Counts after = nativeCounts(s.inv, b.item, b.slot);
    const int afterTotal = int(s.recs.size());
    const bool gone = !found;
    const char* outcome = gone ? "removed OK" : "still present";
    util::log("see: wardrobe: remove: after %.0f ms (status %s): guid %016llX%016llX item %08X (%s): %s; native count(FALSE) %s -> %s (TRUE %s -> %s); wardrobe total %d -> %d; outcome: %s",
              kVerifyDelay * 1000.0, b.tx.c_str(), (unsigned long long)b.guid[0], (unsigned long long)b.guid[1], b.item, b.itemName.c_str(),
              found ? util::fmt("still present at index %d", int(at)).c_str() : "GUID gone", optInt(b.countFalse).c_str(),
              optInt(after.countFalse).c_str(), optInt(b.countTrue).c_str(), optInt(after.countTrue).c_str(), b.total, afterTotal, outcome);
    if (found) {
        logRecord("still", at, s.recs[at]);
    } else {
        for (size_t k = 0; k < s.recs.size(); ++k)
            if (s.recs[k].item == b.item) logRecord("left", k, s.recs[k]);
    }
    writeTestRow(b, b.tx, optInt(after.countFalse), std::to_string(afterTotal), gone ? "1" : "0", outcome, "");
}

// ---- module entry points ----
// Starts the next walk when none is in flight: dump first, then a pending remove (refusal checks then walk), a due
// verify read, and finally a due watch poll. A request that arrives while another walk is in flight simply waits
// for that walk to finish; the walk in flight gets at most kPollBudget native reads this tick.
void startNextWalk(double now) {
    if (g_walk.active) return;
    if (g_dumpPending) {
        g_dumpPending = false;
        startWalk(WalkOwner::Dump);
        g_walk.filter = g_dumpItem;
        g_walk.filterName = g_dumpName;
        return;
    }
    if (g_removeState == RemoveState::Pending) {
        startRemoveRequest(now);
        return;
    }
    if (g_removeState == RemoveState::Verifying && now >= g_removeVerifyAt) {
        startWalk(WalkOwner::Verify);
        return;
    }
    if (g_watch && now >= g_watchNext) {
        if (!see::playerReady()) {
            std::string extra;
            if (!throttled("watch:player", now, kWarnEvery, &extra))
                util::log("see: wardrobe: watch %.3f: waiting: the player ped isn't alive/ready%s", now, extra.c_str());
            g_watchNext = now + g_watchInterval;
            return;
        }
        startWalk(WalkOwner::Watch);
    }
}

void tick(double now) {
    if (!g_walk.active) startNextWalk(now);
    if (g_walk.active) advanceWalk(now);
}

void stop() {
    const WalkOwner inFlight = g_walk.active ? g_walk.owner : WalkOwner::None;
    cancelWalk();  // a walk in flight is dropped here; the per-owner messages below say what was lost
    if (g_removeState == RemoveState::Pending) {
        util::log("see: wardrobe: stop: pending remove of %08X (%s) cancelled before it ran", g_removeItem, g_removeLabel.c_str());
        g_removeState = RemoveState::None;
    } else if (g_removeState == RemoveState::Verifying) {
        util::log("see: wardrobe: stop: pending verification of the removal of %08X (%s) cancelled (the call already went out, status %s)",
                  g_removeItem, g_removeLabel.c_str(), g_before.tx.c_str());
        g_removeState = RemoveState::None;
    }
    if (g_dumpPending) {
        g_dumpPending = false;
        util::log("see: wardrobe: stop: pending dump cancelled");
    }
    if (inFlight == WalkOwner::Dump) util::log("see: wardrobe: stop: a dump walk was cancelled before it completed (no CSV rows written)");
    stopWatch(false);
    g_csv.flush();
    g_testCsv.flush();
}

void commandStatus() {
    std::string dp = "none";
    if (g_dumpPending) dp = util::fmt("pending %08X (%s)", g_dumpItem, g_dumpName.c_str());
    else if (g_walk.active && g_walk.owner == WalkOwner::Dump)
        dp = util::fmt("running %08X (%s)", g_walk.filter, g_walk.filterName.c_str());
    std::string rm = "none";
    if (g_removeState == RemoveState::Pending) rm = util::fmt("pending %08X (%s), runs on the next tick", g_removeItem, g_removeLabel.c_str());
    else if (g_removeState == RemoveState::Verifying)
        rm = util::fmt("verifying the removal of %08X (%s) at %.3f", g_removeItem, g_removeLabel.c_str(), g_removeVerifyAt);
    util::log("see: wardrobe: status: watch %s (every %.1f s; polls %ld, added %ld, removed %ld, changed %ld; %d record(s) at start, %d last); dump %s; remove %s; remove off after a fault: %s",
              g_watch ? "on" : "off", g_watchInterval, g_polls, g_adds, g_removes, g_changes, g_seedTotal, g_lastTotal, dp.c_str(),
              rm.c_str(), g_removeFaulted ? "yes" : "no");
}

void command(const see::Args& args) {
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    const std::string a1 = args.size() > 1 ? args[1] : std::string();
    const std::string a2 = args.size() > 2 ? args[2] : std::string();
    if (sub == "dump") {
        uint32_t item = 0;
        std::string name;
        if (!a1.empty()) {
            const ItemQuery q = resolveItem(a1);
            if (!q.ok) {
                util::log("see: wardrobe: dump: %s", q.error.c_str());
                return;
            }
            item = q.hash;
            name = q.label;
        }
        g_dumpPending = true;
        g_dumpItem = item;
        g_dumpName = name;
        if (item)
            util::log("see: wardrobe: dump queued: records of %08X (%s); CSV rows for the matching records", item, name.c_str());
        else
            util::log("see: wardrobe: dump queued: all records (totals, first 15 records, items with more than one record, native counts for the first %d items); full CSV", kDumpCountItems);
        return;
    }
    if (sub == "watch") {
        const std::string w = util::lower(a1);
        if (w == "on") {
            double sec = kDefaultWatch;
            if (!a2.empty()) {
                char* end = nullptr;
                const double v = strtod(a2.c_str(), &end);
                if (end == a2.c_str() || v <= 0) {
                    util::log("see: wardrobe: watch on: \"%s\" is not a number of seconds; use watch on [SECONDS]", a2.c_str());
                    return;
                }
                sec = v;
            }
            g_watchInterval = std::min(kMaxWatch, std::max(kMinWatch, sec));
            if (g_walk.active && g_walk.owner == WalkOwner::Watch) cancelWalk();  // restart from a fresh baseline
            g_watch = true;
            g_watchNext = 0;  // first poll on the next tick
            g_prev.clear();
            g_watchSeeded = false;
            g_polls = 0, g_adds = 0, g_removes = 0, g_changes = 0, g_seedTotal = 0, g_lastTotal = 0;
            g_throttle.clear();
            util::log("see: wardrobe: watch on every %.1f s (read-only): logs added / removed / worn / qty / slot changes", g_watchInterval);
            return;
        }
        if (w == "off") {
            stopWatch(true);
            return;
        }
        util::log("see: wardrobe: use watch on [SECONDS] | watch off");
        return;
    }
    if (sub == "remove") {
        if (a2 != "yes") {
            util::log("see: wardrobe: remove: refused: needs the literal third argument yes (use see wardrobe remove ITEM yes); nothing done");
            return;
        }
        const ItemQuery q = resolveItem(a1);
        if (!q.ok) {
            util::log("see: wardrobe: remove: refused: %s", q.error.c_str());
            return;
        }
        if (g_removeFaulted) {
            util::log("see: wardrobe: remove: refused: %08X (%s): a call faulted earlier this session; remove is off until restart",
                      q.hash, q.label.c_str());
            return;
        }
        if (g_removeState != RemoveState::None) {
            util::log("see: wardrobe: remove: refused: %08X (%s): another remove is %s", q.hash, q.label.c_str(),
                      g_removeState == RemoveState::Pending ? "already queued" : "being verified");
            return;
        }
        g_removeItem = q.hash;
        g_removeLabel = q.label;
        g_removeState = RemoveState::Pending;
        util::log("see: wardrobe: remove: queued: experimental GUID removal of one owned %08X (%s) record; the guard rails and the call run on the next tick",
                  q.hash, q.label.c_str());
        return;
    }
    if (sub == "status") {
        commandStatus();
        return;
    }
    util::log("see: wardrobe: use dump [ITEM] | watch on [SECONDS] | watch off | remove ITEM yes | status");
}

const see::Module kModule{"wardrobe", "see wardrobe dump [ITEM] | watch on [SECONDS] | watch off | remove ITEM yes | status", command, tick, stop};
}  // namespace
#endif
