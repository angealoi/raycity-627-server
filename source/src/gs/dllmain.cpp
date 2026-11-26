// rc627gs.dll - GameServer.exe 627 adapter.
// DllMain only patches memory (detours, call/vtable/byte patches); nothing here calls a server function, and no
// object crosses the heap boundary. A failed required patch ends the process (bootstrap -> fatal). Work that needs
// the server's own objects (class registration) is queued for the init ring (reg.h) by the areas.
//
// This file is the list of areas and nothing else. To add one: write h_<area>.cpp with `bool install_<area>()`
// (see native627\README.md "Adding an area") and add ONE line to kAreas below.
#include <windows.h>

#include "../common/bootstrap.h"
#include "../common/log.h"
#include "gs.h"

#define RC627_MODULE "gs"
#define RC627_VERSION "0.26.0-round22"

// Imported by the patched EXE so the Windows loader pulls this DLL in before the EXE entry point.
extern "C" __declspec(dllexport) int __cdecl rc627_anchor(void) { return 0x627; }

namespace rc627 {
namespace gs {
bool install_core();     // ctx.cpp       connection context, session-end ring, clock settings
bool install_reg();      // reg.cpp       init ring [GS.hook.init], class/handler registration helpers
bool install_recv();     // h_recv.cpp    receive loop: keep receiving after a length mismatch
bool install_wire();     // h_wire.cpp    login/character/stage/car/quest bodies, NPC, stock cache, login route
bool install_play();     // h_play.cpp    play event packets
bool install_time();     // h_time.cpp    time of day, opcode selector, channel list
bool install_quest();    // h_quest.cpp   DestinationItem
bool install_mission();  // h_mission.cpp PcPartyMissionNpcState, mission accept/make/success/event bodies
bool install_car();      // h_car.cpp     acquire/gift car, PrAcquireCar, PcGetCarUpgradeInfo, OcParamCar
bool install_run();      // h_run.cpp     PcRUNApplyCount / PcRUNPrepare / PcRUNResult tails
bool install_misc();     // h_misc.cpp    PqNotifyMatchFee, classes the 627 client does not know
bool install_rune();     // h_rune.cpp    PqRemoveRuneItem
bool install_appearance();  // h_appearance.cpp  item types 126/127 as equipment
bool install_itemkinds();   // h_itemkinds.cpp   item kinds 39 and 128..130 of the KR item cache loaded
bool install_slot48();      // h_slot48.cpp      equipment cells 42..47: abilities, new character, cache 17, display cars
bool install_trade();    // h_trade.cpp   player trade: 4 request bodies, 2 notices, hash checks, open key
bool install_auction();  // h_auction.cpp auction registration: SellFee, KR fee
bool install_s4();           // h_s4.cpp          stage 4 shared: per-connection tick (timer vtable slot), DLL packet classes
bool install_hacksuspect();  // h_hacksuspect.cpp PqHackSuspect types of the 627 client
bool install_shutdown();     // h_shutdown.cpp    shutdown hours: login code 13, PcShutdownEvent / PcShutdownClose
bool install_checktitle();   // h_checktitle.cpp  PqCheckTitle list
bool install_resultcodes();  // h_resultcodes.cpp PrUseCoupon 8, PrUserLogin 14
bool install_refund();       // h_refund.cpp      match entry fee refund
bool install_upgrade();      // h_upgrade.cpp     PqCarUpgradeChange / PqUndoCarUpgrade: car upgrade change / undo
bool install_cash();         // h_cash.cpp        KR cash shop without a billing server (needs "play" for the level-up cash)
bool install_playalone();    // h_playalone.cpp   PlayAlone / crash time (needs "play" for the tick)
bool install_db();           // db.cpp            the DLL's own ODBC connection for the RAY_* procedures
bool install_bonus();        // h_bonus.cpp       bonus capsule (needs "play" for the entry / tick ring)
bool install_questauto();    // h_questauto.cpp   quest auto-completion (needs "play"; "wire" asks it for the QqReward normaliser)
bool install_systime();      // h_systime.cpp     the Center link does not set the Windows clock
bool install_security();     // h_security.cpp    handlers that trust the client: GM gate, ownership, kick-then-stop, bounds
bool install_skillparam();   // h_skillparam.cpp  parameter rows of the legend skills 707 / 708 (cache 11)
bool install_eatitem();      // h_eatitem.cpp     mission objective kind 30 (EatItemPoint): McEatItemPoint / McTeamPoint / McUpdateTime
bool install_defguard();     // h_defguard.cpp    dealer quest ids without a quest definition are skipped (no int 3 / null read)
bool install_rowowner();     // h_rowowner.cpp    requests that name a row by index only: the owner is asked from the database first
bool install_pcbang();       // h_pcbang.cpp      PC room by server rule (not the client's text), buff 605, PcUserInPcBang; popping charm notice
bool install_missiondist();  // h_missiondist.cpp mileage a mission success needs (missions without a move objective), its log format
bool install_anticheat();    // h_anticheat.cpp   TEST switch [test] anticheat=0: the server's anti-cheat checks count as passed
bool install_luckyjackpot(); // h_luckyjackpot.cpp lucky rain jackpot judge (580: never given); arbitrary rule: first roll per grade and event
bool install_vipskill();     // h_vipskill.cpp     VIP card skills 603 / 604 (charm limit 14 days, class 1: both arbitrary); one skills-in-use timer per session
bool install_invmove();      // h_invmove.cpp      PqMoveInventoryItem: saber cell 41 can be taken off, requests with serials are validated (result box -> garage stack without the target), trunk rows that are not deal goods are skipped
bool install_extcell();      // h_extcell.cpp      exterior cell lock: the fourth cell of the 627 client (glass2, equipped cell 44 = bit 8) can be opened with a key
bool install_skillresult();  // h_skillresult.cpp  PrImproveSkill result in 627 numbers (580 6..9 -> 7..10)
bool install_mailpoll();     // h_mailpoll.cpp     new mail / gift check 0x566780 every [mail] poll_ms (5 s, arbitrary) on the 500 ms session timer; 580: every 60 s only
}  // namespace gs
}  // namespace rc627

static bool apply_patches() {
    using namespace rc627;
    using namespace rc627::gs;
    static const struct {
        const char* name;
        bool (*install)();
    } kAreas[] = {
        {"core", install_core},       {"reg", install_reg},   {"recv", install_recv},
        {"wire", install_wire},       {"play", install_play}, {"time", install_time},
        {"quest", install_quest},     {"mission", install_mission},
        {"car", install_car},         {"run", install_run},   {"misc", install_misc},
        {"rune", install_rune},       {"appearance", install_appearance},
        {"itemkinds", install_itemkinds}, {"slot48", install_slot48},
        {"trade", install_trade},     {"auction", install_auction},
        {"s4", install_s4},           {"hacksuspect", install_hacksuspect}, {"shutdown", install_shutdown},
        {"checktitle", install_checktitle}, {"resultcodes", install_resultcodes}, {"refund", install_refund},
        {"upgrade", install_upgrade},
        {"db", install_db},           {"bonus", install_bonus},             {"questauto", install_questauto},
        {"cash", install_cash},       {"playalone", install_playalone},
        {"systime", install_systime}, {"security", install_security},
        {"skillparam", install_skillparam}, {"eatitem", install_eatitem},
        {"defguard", install_defguard},     {"rowowner", install_rowowner},
        {"pcbang", install_pcbang},
        {"missiondist", install_missiondist}, {"anticheat", install_anticheat},
        {"luckyjackpot", install_luckyjackpot},
        {"vipskill", install_vipskill},  // after "skillparam": that area byte-checks 0x4A8EF0, which this one detours
        {"invmove", install_invmove},
        {"extcell", install_extcell},  // after "invmove": it detours 0x480500, which the validator 0x535D70 calls
        {"skillresult", install_skillresult},
        {"mailpoll", install_mailpoll},
    };
    // Every area is tried even after a failure, so the log shows all problems at once; any failure is fatal and
    // nothing runs half patched.
    bool ok = true;
    for (const auto& area : kAreas) {
        if (!area.install()) {
            log_printf("area %s: FAILED", area.name);
            ok = false;
        }
    }
    log_dev_switches();
    return ok;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    return rc627::bootstrap(self, reason, RC627_MODULE, RC627_VERSION, apply_patches);
}
