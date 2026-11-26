# native627 - rc627gs 0.3.0 (stages 1-2 and structure for parallel work), rc627aa 0.1.0, rc627ra

Source state 2026-11-25: rc627gs 0.15.0-round12 and rc627ra 0.5.0 (round 12: TEST switch `[test] anticheat=0|1` in rc627.ini of GameServer and RaceAgent, default 1 = nothing patched; 0 = the servers' position / distance / speed / time / file hash checks count as passed (GS area `anticheat`, 16 skip sites + 2 rules of the DLL; RA `h_anticheat.cpp`, 4 skip sites; thunks of `src\common\skipsite.h`); new GS area `missiondist` (mileage a mission success needs, 0x676DEC, switches `mission_mileage_rule` / `mission_mileage_log`); `specs-20261125\native-round12-anticheat-switch.md`; `dist\gs\rc627.ini.test` / `dist\ra\rc627.ini.test`; the GS DLL is NOT copied to `dist\gs`, not run as a server). Before it: rc627gs 0.14.2-round11c in `build\bin` (0.14.1-round11b + round 11c: the bomb of an eat item mission is sent with NEGATIVE points (spot +36 and McEatItemPoint +56; the client picks its penalty font by the sign), built-in types bomb `i % 5 == 2` / box 4, 10, 19, 25, 34, 44, bombs 0.80 m beside the lane centre; `specs-20261125\native-round11c-fixes.md`; the DLL is NOT copied to `dist\gs` (the regenerated `dist\gs\MissionEatItem.txt` is there), not run as a server). Before it: 0.14.1-round11b (0.14.0-round11 + round 11b: the time limit of an eat item mission in area `eatitem` (McTimeout handler 0x677230 and accept time 0x66CA70 detoured, switch `mission_eat_time`); `specs-20261125\native-round11b-fixes.md`; NOT copied to `dist\gs`, not run as a server). Before it: 0.14.0-round11 (0.13.1-round10b + round 11: new area `pcbang` (PC room by server rule instead of the client's text, buff entry of skill 605, PcUserInPcBang, MrSuccess popping charm notice); `specs-20261125\native-round11-fixes.md`; NOT copied to `dist\gs`, not run as a server). Before it: 0.13.0-round10 (0.12.0-round9 + round 10: the eat item definition is looked up by the mission DEFINITION id (mission initialiser 0x668C40 detoured), new area `rowowner` (six row-index requests ask the database for the row's owner first; needs `RAY_RowOwner`, `..\install-ownership627.py`, written but NOT installed); `specs-20261125\native-round10-fixes.md`; NOT copied to `dist\gs`, not run as a server). Before it: 0.12.0-round9 (0.11.0-round8 + the round 9 fixes: mission objective kind 30 where the objectives of a definition are built (0x6684B3, start-up crash), dealer quest ids without a definition skipped (area `defguard`), eat item state made when missing; `specs-20261125\native-round9-fixes.md`; NOT copied to `dist\gs`, not run as a server). Before it: 0.11.0-round8 (0.10.0-e19-e21 + the round 8 fixes: deal password family and two auction requests behind the owner gate, use of the skills 707 / 708, skill class lookup; `specs-20261125\native-round8-fixes.md`; NOT copied to `dist\gs`, not run as a server; `dist\pinned-0.10.0` is the build before it). The table below lists every area of the source.

See DESIGN.md for the plan and RESUME.md for the current state. This folder holds: the PE import patcher, the
common C++ library (hook / log / ini / bootstrap), `rc627gs.dll` (below), `rc627aa.dll`, `rc627ra.dll` (its own
build: build_ra.cmd), the codecs with golden tests, and the three patched EXEs. `WORK\server\` holds the DLL
0.2.1 that the live verification of 2026-11-25 ran (`dist\pinned-0.2.1\`); 0.3.0 is in `dist\gs\` and has not
been run as a server (formal boot and live tests belong to the verifier).
Status words: static = read in IDA pseudocode/bytes, unit = unit/golden test, live = not done.

## rc627gs.dll 0.3.0 - what it does

One row per development switch. All are on by default and the server is meant to run without an `rc627.ini`.

| area (file) | switch | hooks / patches (580 GameServer.exe addresses) | original |
| --- | --- | --- | --- |
| core (ctx.cpp) | - | connection context: recv 0x761AE0, send 0x7626A0, TLS current connection; session-end ring: 0x551930, dtor 0x550670; game clock settings | login627-server.js registerConnection |
| reg (reg.cpp) | - | init ring [GS.hook.init]: `call 0x523E10` at 0x4EA989 replaced; class registrar 0x739090 (object 0x9622E4), handler registration 0x6FABB0 (group 0x96C9CC), packet allocation (0x733088, 0x733E20) | native-module-interface.md 2, 3 |
| recv (h_recv.cpp) | recv_resume | receive loop 0x761AE0, tail of the "length mismatch" branch at 0x762122: for client connections the packet is released, a large body buffer freed and the next receive armed (0x7622A3); one log line per mismatch with opcode and length. Server links keep the 580 behaviour (they stop receiving) | specs-20261125\login-route-and-recvloop.md 4.2 |
| wire (h_wire.cpp) | login_wire | PqUserLogin 0x41D250, PqNewCharacter 0x41F160 via adapt_incoming. PqNewCharacter: the conversion gives the 580 reader the first 42 equipment slots; with the area `slot48` the six ids of the slots 42..47 are stored behind them in the (enlarged) packet object for the handler's starter item loop | login627-server.js, login627-codec.js (the JS refuses non-zero 42..47: deliberate difference, N04) |
| | perf_log | PcPerfomanceLog statistics reader 0x476670: two more u32 read and discarded (627 sends 112 bytes, 580 reads 104) | none (A03) |
| | change_stage, buy_car, quest_reward | PqChangeStage 0x43B630, PqBuyCar 0x43F080, QqReward 0x433260 | login627-server.js |
| | login_time, quest_info | PrUserLogin 0x41E1E0: success -> time u8; QuestInfo 0x49F960: trailing u16 0 | same |
| | npc | PcAddNpc 0x417740 + 0x415DE0: 6 bytes before each job list | npc627-server.js |
| | stock_cache | StockCarDef::Write 0x4AC6C0 replaced: 48 equipment slots | cache627-stock.py (offline) |
| | login_route | vtable 0x8EA9A4 slot 27 (0x8EAA10) 0x554B20 -> wrapper -> 0x627240, then PcDynamicP2PFreqPacket to the same connection (0x50DFA0, 0x439070, 0x7625A0, 0x401CE0) as 0x554B20 does. Session fields +2710..2712 / +2308 are not written (KR local branch state) | login627-server.js; specs-20261125\login-route-and-recvloop.md 2.5 |
| play (h_play.cpp) | play_event | init ring: classes PqUpdatePlayEvent 0x3B6606BC, PrUpdatePlayEvent 0x3B7606BD, PcPlayEventLog 0x27B5056D (derived from the::Packet 0x8D4AF8, `ray_packet.h`) and a handler in the client main group: known event + level in range -> count (RAY_AddPlayEventLog) and PrUpdatePlayEvent; the request is released on every path. Detours 0x440E30 (field entry writer) and 0x552830 (onPacket): "character entered" (history: RAY_GetPlayEventLog -> PcPlayEventLog) and a 1 s tick, also used by bonus / questauto (`h_play.h`). 0x4024D0 / 0x739560 / 0x40F280 are no longer hooked. Required for staying in the field; not run live in this form | features\08-play-event.md; specs-20261125\native-stage4-db-play-bonus-questauto.md |
| time (h_time.cpp) | time_change | timer 0x566870 (id 6101) queues PcUpdateTimeChange 0x40FE06EB; opcode selector at the call 0x40289D | time-change627-server.js, -wire.js |
| | remove_jewel | selector: PrRemoveJewelItem (vtable 0x8DB194) 0x3BB906B6 -> 0x2367052E | packets627-wire.js |
| | channel_time | PrGetServerList writer 0x418210 + MemBlock writer 0x7356A0: timeEnvironment=<phase>, server zlib 0x8A8580/0x8A8630 | time_change627_wire.py |
| quest (h_quest.cpp) | destination_item | the::DestinationItem writer 0x775A30: trailing u16 0 (patch list D03) | packets627-wire.js destination_item627 |
| | destination_item_read | the reader 0x7758B0 (vftable 0x910024 slot 1) detoured: after the 580 reader, for a client connection (`in_conn()`) and the class's own vftable, the 627 trailing u16 is taken off the stream when it is there (the stream's own "can read" test) and dropped, so a client packet whose object slot carries a DestinationItem does not end in "length mismatch". Static + unit + image test, not run live | none; specs-20261125\native-security-and-recv.md |
| mission (h_mission.cpp) | party_npc_state | PcPartyMissionNpcState element writer 0x422EA0: u32 0 + 6 bytes 0 per element (C18) | none |
| | mission_accept | MqAccept read 0x429030 via adapt_incoming: 627 field order, token removed (B04); MrAccept write 0x4292A0 replaced for clients: 627 field order (C14) | packets627-wire.js (not verified live) |
| | mission_make | MrMakeMission write 0x4232C0: 3 x u32 0 appended (C11); team member element 0x494590 replaced for clients: 627 layout, +18 bytes, the 580 u8 +12 sent as the 627 u16 +12 (C10, audit layout; the JS put it in the last u8); MrMakeMissionFail vtable slot 0x8D7B98 -> DLL writer: shared 0x45F1A0 + u32 0, u32 0, empty string (C12) | same |
| | mission_success | McObjectiveSuccess write 0x4296C0: team u32 appended, remembered per packet by the detour of the team sender 0x66DD80 (thiscall, TWO arguments) (C09; the JS sent 0); MrSuccess write 0x429E60: 4 empty lists appended (C13) | same |
| | mission_event | McEvent read 0x42A5F0: for type 4 the 8 more bytes of 627 are read (kept beside the packet object); write 0x42A7D0: the same 8 bytes for type 4 (B03) | none |
| car (h_car.cpp) | acquire_car | PqAcquireCar 0x43F3A0, PqGiftCar 0x43F7F0 via adapt_incoming: the 627 digest string removed (B10, B12); the car id of the request (u16 +60) is remembered per connection | packets627-wire.js (acquire verified live with Frida) |
| | pr_acquire_car | PrAcquireCar vtable slot 0x8D9DB0 -> DLL writer: u32 X (= car id of the request), then the shared 0x45F1A0 body, then the car name (CString +28) with 0x4028E0 (C02). The shared writer (24 classes) is not detoured | same |
| | car_upgrade_info | PcGetCarUpgradeInfo vtable slot 0x8D7460 -> DLL writer: u8 notifyType 0, then the shared 0x41E690 (PrGetCarInfo keeps it) (C01) | none |
| | ocparam_car | OcParamCar::Write 0x456F30 replaced for clients: 48 equipment slots = 24 bytes after the 168 at +28 (the ids the area `slot48` kept for a display car of the event XML, else 0; with options in those cells the option list is re-packed over 144 entries), 6 zero bytes after the 42 at +704 (D04; sent inside PcUpdateDisplayCar) | none |
| run (h_run.cpp) | run_apply_count, run_prepare, run_result | PcRUNApplyCount 0x45C6D0 + u32 (3 for a night RUN of this server, else 0), PcRUNPrepare 0x45BB60 + u8 (night flag), PcRUNResult 0x45C1A0 + u8 0, u8 0 (C05, C07, C08). Only for client connections, so the copy that travels through the Center keeps 16 bytes and the reader 0x45C640 is unchanged (C06 not needed; the night kind is therefore known only on the server that started the RUN) | none |
| | night_run | night RUN (E21; ARBITRARY rules, `wire_run.h`). `call 0x7366C0` at 0x6ED958 (the `<EventName>` read of the RUN start 0x6EC980) -> stub: a name that starts with "Night" marks the run id (manager +480); optional `[run] night_hours`. Detour of the round time-limit check 0x4CF470 (thiscall, NO argument): in a round of a night RUN nobody is put out for a missed destination and 2 s before the last limit every player still in is passed with the server's 0x4CF6E0 (thiscall, FOUR arguments; player +33 set for the call). Static + unit + image test, not run live. Needs a RUN setting with `<EventName>Night...</EventName>` in the CenterServer event.xml (sample: `specs-20261125\native-e19-e21-skills.md`) | features\12-night-run.md |
| misc (h_misc.cpp) | match_fee | PqNotifyMatchFee read 0x40B3A0: the trailing u8 of the 627 reply read and dropped (B14, GS side) | none |
| | block_580_only | `call 0x762DF0` at 0x762609 (queue push inside the enqueue 0x7625A0) replaced by a class filter: the 12 classes of patch list F02 (not in the 627 registry) are released instead of queued to client connections | none |
| rune (h_rune.cpp) | remove_rune | init ring: class "PqRemoveRuneItem" (0x354D0658) registered with the EXE's PqRemoveJewelItem factory 0x44A000; its handler is a DLL wrapper that runs the EXE handler 0x5F0D30 in rune mode; the handler's socket check call 0x5F125F (-> 0x486550, which refuses every rune item) is replaced: in rune mode item kind 125, sockets 0..2 = the three option dwords, removed socket = 1 (E11; arbitrary rule) | features\07-rune-remove-reset-socket.md |
| s4 (h_s4.cpp, s4.h) | - | shared by the stage 4 areas below: ClientTcpCommunicator vtable slot 5 0x8EA9B8 (timer 0x566870) -> tick wrapper (about 1 s per logged-in connection, then 0x566870); DLL packet classes derived from the::Packet; forced log-out 0x5A8960 | native-module-interface.md 3, 5 |
| hacksuspect (h_hacksuspect.cpp) | hack_suspect | PqHackSuspect handler 0x5827A0 detoured + its forced log-out call 0x582D19 replaced: types 2 / 3 and the third type 5 in 10 minutes end the session (line 8920), every other type is recorded (G02; arbitrary rule) | features\18-hack-suspect.md |
| shutdown (h_shutdown.cpp) | shutdown | classes PcShutdownEvent / PcShutdownClose (+ handler); login: `mov [ebp-204h],eax` at 0x555D99 -> `call stub / nop` (route result filter), failure reply call 0x555DB8 replaced: restricted account inside 00:00..06:00 -> PrUserLogin{0, 13}; tick: kind 1 notice 23:50, kind 2 at 00:00, forced log-out 90001 after 15 s (E14; birth year = session +0xC46; arbitrary policy) | features\09-shutdown.md |
| checktitle (h_checktitle.cpp) | check_title | class PqCheckTitle; tick: sent once per selected character; list built in or CheckTitleList.xml (UTF-16LE) next to the EXE | features\11-check-title.md |
| resultcodes (h_resultcodes.cpp) | coupon_exceed | SetUseCoupon result mapper 0x59DA80 detoured: 8 -> PrUseCoupon 8 | features\34-new-result-codes.md, 24 |
| | login_charlist_fail | calls 0x556E8F (-> 0x567720) and 0x567788 (-> 0x764300) replaced: GetCharacterList not executed -> PrUserLogin{0, 14} | features\34, 09 |
| refund (h_refund.cpp) | match_refund | classes PcMatchCancelduetoTimeoverandNeedtoRefund / PqAskRefundFee (+ handler) / PrAskRefundFee; PqNotifyMatchFee handler 0x5AE020 detoured (match id), its money call 0x5AE454 (-> 0x533B80) replaced (ledger); Center relay 0x51CFB0 detoured (race result = fee used); tick: cancel packet after 15 min; refund with 0x533B80 type 143; waiting fees given back at session end. Ledger in memory (E12; arbitrary rules) | features\05-match-refund.md |
| upgrade (h_upgrade.cpp) | car_upgrade_change | classes PqCarUpgradeChange / PqUndoCarUpgrade (+ handlers). The current car (connection +0xB20) and the first ticket in its inventory (item category 1 / value 99 = change, 18 / 10 = undo): car loaded from the DB (0x52FBF0), values rolled again for the levels 2..L / middle values for 2..L-1 (level definitions 0x6C58B0, class 0x6BF980), SetCarEnchant through the server's wrapper (0x5D8160 / 0x551300 / 0x5D8B10, money 0), memory 0x53EA80, ticket deleted (0x55EB60 / 0x5396C0), PcGetCarUpgradeInfo with notifyType 3 / 2 (announced to the writer of the area "car" through `h_upgrade.h`). The 627 client handles notifyType 3 only after its own item use has made the result dialog (client 0xACFDC1 with 1; Inventory window +0x240) - a request sent without that crashes the client. No hook, only calls (E09 / E10; arbitrary rules) | features\06-car-upgrade-change-undo.md; specs-20261125\native-stage4-cash-playalone-upgrade.md |
| appearance (h_appearance.cpp) | item_type_dispatch | item loader switch table 0x4D5C10 +125/+126: 07 07 -> 05 05 (types 126/127 load as equipment) | kr-appearance-loader.py enable |
| | equip_cell_type | 0x47F990 replaced: cells 42 / 43 -> types 126 / 127; cells 44..47 -> 102 / 128 / 129 / 130 (the 627 client's cell table 0x01077F08). Only the move check 0x535D70 -> 0x47FC90 uses it; the server's 42 entry car arrays still ignore cells >= 42 (feature 20) | kr-appearance-loader.py enableslots (42 / 43); 44..47: specs-20261125\native-item-kinds.md |
| | item_level_ranges | item definition loader's map insert call 0x4D5B1F (-> 0x6B5F50, thiscall 2 args) replaced: the 26 bind-recipe items get their level limits (definition +44..+51). Rows: `src\gs\appearance_ranges.inc`, generated by `tools\gen_appearance_ranges.py` (run by hand; `--check` compares) | kr-appearance-loader.py enableranges |
| itemkinds (h_itemkinds.cpp) | item_kind_dispatch | the same index table 0x4D5C10: kind 39 (0x4D5C36) 07 -> 00 (ItemDefItem: PlayAlone tickets), kinds 128..130 (0x4D5C8F..91) 07 -> 05 (ItemDefEquip). The loader's dispatch 0x4D482B..0x4D48BB, its jump table and the two case bodies are byte-checked first. With item_type_dispatch every kind of the KR item cache (77 kinds, 15,015 definitions; `wire_itemkinds.h`) is built with the class the KR cache holds (H01). Static + image test (the dispatch is executed for every kind), not run live | features\21-item-kinds.md; specs-20261125\native-item-kinds.md |
| slot48 (h_slot48.cpp, wire_slot48.h, codec\slot48_codec.cpp) | slot48_stats | equipment cells 42..47 (feature 20). Equipped parts are rows of the car's equipment inventory and keep their cell down to the database, so no new storage. Ability recalculation: detour 0x5A80E0 (thiscall, ONE argument; remembers the inventory), its `call 0x6C32B0` at 0x5A82DE replaced (thiscall, FOUR arguments: 48 wide id / option arrays = the caller's 42 + the cells 42..47 of the inventory, cell 44 left out as in the 627 client's set collector), loop bounds 2Ah -> 30h at 0x6C32DE, 0x4844B1, 0x4845F6 (0x6C32B0 and the set collector 0x484470 have one caller each). Effect: set bonuses see the parts of 42..47; option values still count below cell 27 only (580 rule) | specs-20261125\native-slot48.md (no prototype) |
| | slot48_newchar | PqNewCharacter factory 0x41F0A6 `push 0D4h` -> `0ECh`, handler loop bound 0x55931F 2Ah -> 30h: the starter items of the cells 42..47 the client sent are created like those of 0..41 (same allowed-item lookup 0x5079E0). Needs `login_wire` | same (B02 full form) |
| | slot48_default_equip | CarDefaultEquip loader 0x6C2973 `push 2Ah` -> `30h`: cache 17 has 48 cells like the KR cache (H02) | same |
| | slot48_display_car | event XML display cars 0x4F6270: `no <= 42` -> `no < 42` (0x4F6F4C `7E` -> `7C`, G09), the `jmp next` at 0x4F6F4E -> DLL stub that keeps <item no="42..47"> beside the object, the packer call 0x4F6FA5 (-> 0x455560) replaced to file them; read by `ocparam_car` | same |
| trade (h_trade.cpp) | trade_requests | vtable slot 1 of PqTrade 0x8D9790 and PqTradeConfirmState 0x8D9924 -> wrappers (580 reader, then the 627 u32); PqTradeMoney 0x8D98D0 -> the EXE's u32 reader 0x415330; PqTradeMoveToTradeInventory reader: wstr read at 0x438409 removed (B06..B09) | trade627-server.js (never verified live) |
| | trade_nonce | PcTradeMoney 0x438A93, PcTradeInventoryChange 0x4387B5: `FF D0` -> `58 90` (C03, C04) | same |
| | trade_hash | Move 0x598B5C / Money 0x598D1D `74` -> `EB` (627 sends no hash). ConfirmState is VERIFIED: 0x598E07 `mov` -> `lea`, format call 0x598E36 replaced: text "%d\|%d\|ReiCty!GoGo\|%d.%d" with the open key; PcTradeOpen vtable slot 2 0x8D97F8 -> wrapper that stores the key at +32. Key = keyed mix of the trade id with a per-process random secret, 1..0x7FFFFFFF (arbitrary rule, feature 16) | features\16-trade-hash.md (the JS switched the check off) |
| auction (h_auction.cpp) | auction_register | PqRegisterAuctionEntry vtable slot 1 0x8E1F90 -> wrapper: 580 reader 0x4E09D0 + u32 SellFee. SellFee != 4 * Tax (or missing) -> the packet's price is set above the handler's limit, so the handler's own branch answers result -1 and the connection stays (arbitrary rule, feature 15) | auction627-server.js (the JS only logged SellFee) |
| | auction_kr_tax | fee function 0x4DF910: bytes 0x4DF93A `04` and 0x4DF943 `02` -> `01`: fee = max(price / 100, 300) for 12 / 24 / 48 h (G04). The 580 fee for 24 / 48 h is no longer accepted | auction627-server.js (accepted both) |
| db (db.cpp) | ray_db | no hook. The DLL's own ODBC connection for the RAY_* procedures (`ray-features627.sql`): one worker thread, bounded waits, write-behind, reconnect. Connection data = the server's game DB connector (0x964054 / 0x964058, the::DbConnector BSTRs +112 / +164 / +216 / +268), read from memory; started in the init ring | native-module-interface.md 4 |
| bonus (h_bonus.cpp) | bonus_capsule | init ring: PqBonusCapsule 0x28AE0595 (+ handler), PrBonusCapsule 0x28BB0596, PcUpdateBonusPoint 0x41E60727. One point per 1200 s per connection, 10 per day, points reset at 04:00. Reward = one row of the capsule's recipe (kind 3, input 19985 / 19984; read from the server's recipe map, item manager 0x9649A8 +0x78, no hook) drawn by weight like the 580 lottery (0x5F7B40): rain paid with [GS.money] 0x533B80 (MoneyType 12), an item through RAY_GiveItemCount + inventory reload 0x55E950. RAY_BonusCapsule. Weights are arbitrary (database) | specs-20261125\bonus-capsule-and-lucky-rain.md, native-bonus-capsule-items.md |
| questauto (h_questauto.cpp) | quest_autocomplete | init ring: PqQuestAutoCompletePointAdd 0x96450AB8 (+ handler: only the charge item = definition category 1 / value 13 as the client checks at 0x7F5525; deleted with 0x55EB60 / 0x5396C0, +5 points), PcQuestAutoCompletePoint 0x760709A1, QqTalkNpcAutoComplete 0x58A90841 (+ handler), QrTalkNpcAutoComplete 0x58BD0842. Detour of the QqReward handler 0x698070 (thiscall, TWO arguments): autoComplete = 1 costs one point and treats open objectives as done; the QqReward body adapter of `wire` accepts the flag (N07). RAY_QuestAutoPoint | features\03-quest-autocomplete.md |
| cash (h_cash.cpp) | cash_shop | detours of the PqBuyStock 0x60BD10 and PqBuyCar 0x60D820 handlers: a purchase the 580 handler left pending (connection +0xE94, PcBuyCashPending sent) is completed at once with the server's own 0x617670 (thiscall, TWO arguments: CStringW* purchase id "RAY" + 12 digits made with 0x462DE0, sale id), whatever it answers nothing stays pending (0x795050), then PrGetCashBalance (0x608D60). vtable slot 28 0x8EAA14 (0x608D50 "return 0") -> balance from RAY_GetCashBalance (daily cash). Level-up cash on the tick of `h_play.h` (RAY_AddCash). Patch 0x61555C (9 bytes, publisher slot 21): the @Price of NW_BuyCashCar comes from the product definition (+0x50) instead of the price field of the client's PqBuyCar. SQL `ray-cash627.sql`: RAY_CashBalance / RAY_CashLog in the game DB and the two procedures the server itself calls, NW_BuyCashItem / NW_BuyCashCar (were missing) (I13, I14, D15; arbitrary rules) | features\26-kr-cash-shop.md; specs-20261125\native-stage4-cash-playalone-upgrade.md |
| | cash_gift | detours of the PqGiftStock 0x622FD0 and PqGiftCar 0x623900 handlers (thiscall, ONE argument) + the two `call 0x7625A0` that send PcGiftPending (0x62381E in slot 22, 0x624057 in slot 23) replaced by a filter. A gift of a CASH product (item shop product +76 == 2, looked up with 0x4A9EC0 on 0x964C60) is given as soon as the server has found the receiver: PcGiftPending is not sent and the server's own 0x6253A0 (thiscall, THREE arguments: CStringW* purchase id, sale id, receiver; what the billing server's PqSlaveGift ran) gives it through slot 24 = NW_GiftCashItem (`live-fixes627c.sql`) and sends PrGiftStock / PrGiftCar; then the balance. Reason: the 627 client answers PcGiftPending for a cash product by opening the launcher's billing window and, without it, with PqGiftCancel. Game money gifts are untouched (PcGiftPending -> the client's PcGiftConfirm -> 0x624420). Also: a PqGiftStock with an unknown stock id is answered PrGiftStock{2} by the DLL, because the 580 handler reads that product without a null test (0x6230E7). Arbitrary rule; static + unit, not run live | specs-20261125\native-round5-fixes.md |
| systime (h_systime.cpp) | system_time | the two `call [SetSystemTime]` of the Center link (PrCenterHello handler 0x51FDEE, PcCenterTimeSync handler 0x51FF46; import slot 0x8D20AC, called from these two places only) -> `58 31 C0 40 90 90` (argument popped, eax = 1): the server does not set the Windows clock (I01, D8). The same bytes as rc627ra / ta / ma / ca | none; specs-20261125\native-round5-fixes.md |
| security (h_security.cpp, wire_security.h) | quest_dead_flag | PqQuestDead 0x55B1F0: `mov byte [0x96BD4C],1` (0x55B221) stores 0. The flag made every later session end allocate 40 MB that is never freed (reader 0x5527B5); the PrQuestDead answer is unchanged (G10) | none; specs-20261125\native-security-and-recv.md |
| | gm_gate | PqUserKick 0x599FD0, PcCheatUnlock 0x5B3140, PcCheatRelease 0x5B31C0, PcCheatReleaseUnlockwithCP 0x5B3240, PcCheatChangeLockedDuration 0x5B3320, PcCheatSendEmail 0x5B33C0, PcMakeGeQuestNpcDialog 0x5A7F60 detoured (all thiscall, ONE argument): without the GM bit (AccountState & 0x20 at connection +0xA64, the test of the 580 PqCheatCode handler 0x58E2C6) the request is released and nothing else happens. The 627 client builds all seven only in its cheat console (G11, G12, G13; decision D6 recommended variant, the user has not ruled on D6) | same |
| | deal_pwd_owner | PcDealPwdChange 0x5B1980 detoured: packet +20 must be the session's character (+0xAA4), else the request is dropped (G15). Round 8 (PcDealPwdCreate made a password row for another character in the live test): the same gate on PqChkDealPwdforSetting 0x5B0FD0, PcDealPwdCreate 0x5B12A0, PrDealPwdVerify 0x5B13D0, PqDealPwdVerifytoChange 0x5B1640, PqDealPwdRelease 0x5B1BC0, PqDealPwdUnLock 0x5B1E60, PqDealPwdCpQuery 0x5B2020, PcDealPwdCpSendAuthcode 0x5B22E0, PqDealPwdCpVerifyAuthcode 0x5B2BD0 (all thiscall, ONE argument). Not gated: PqDealPwdEmailVerifyAuthcode 0x5B2ED0 (compares itself), PcDealPwdGetLock 0x5B3640 (does not read the request). Static + unit + image test, not run live | same; specs-20261125\native-round8-fixes.md |
| | auction_owner | PqCancelAuctionEntry 0x5A2440 (+20 = seller, goes to CancelAuctionItem as @CharacterID) and PqBuyAuctionEntry 0x59FCD0 (+32 = buyer, goes to AuctionBuyItem; 8 displaced bytes, the trampoline resumes at `call __chkstk`) detoured: the id must be the session's character, else the request is dropped. Static + unit + image test, not run live | specs-20261125\native-round8-fixes.md |
| | cheat_sql | PqCheatCode 0x58E2A0 detoured (8 displaced bytes; the trampoline resumes at the handler's `call __chkstk`): command 0x20 of a GM (three fixed `update CharacterState ...` texts sent through sp_executesql) is dropped (I12) | same |
| | logout_return | PqStorageAccess 0x59B190 / PqChangeStoragePwd 0x59B400 (no user info: lines 12648 / 12667) and PqGetAuditReport 0x5E5300 (wrong key: CTC_Audit line 164) detoured: the handler's own forced log-out is made by the DLL with the handler's file and line and the 580 body does not run (580: it went on, through a null pointer or into the reports). PqUseClassRacePointItem needs nothing (each forced log-out is followed by a jump to the function end) (G17) | same |
| | bingo_limit | PqUseBingoCardItem 0x574C13 `cmp edx,0Ah` -> `cmp edx,14h`: 20 cards as the 627 client (G01) | same |
| | decode_guard | OcParamMovCar reader 0x4563E0 (slot index >= 42 ends the read) and OcParamCar reader 0x456BB0 (run past 126 dwords leaves the loop): three mid-function detours, the same code and patch as rc627ta / rc627ra (G07, G08) | same |
| playalone (h_playalone.cpp) | play_alone | init ring: the eight PlayAlone classes (PqPlayAloneStart 0x34520654 ... PrPlayAlonePickItem 0x48CB075D) and four handlers. Ticket (category 39, value = group) deleted with 0x55EB60 / 0x5396C0; hits authenticated with md5("ghswkshfrldlswmdzhem\|token"); end on the tick of `h_play.h` or PqPlayAloneStop{1}: rain 0x533B80 (MoneyType 12), experience 0x532B70 / 0x534E20, PcPlayAloneFinish; reward items through RAY_GiveItem, then inventory reload 0x55E950. Group definitions built in (`src\codec\playalone_codec.cpp`). State in memory (E; arbitrary rules) | features\01-playalone-crashtime.md; same report |
| skillparam (h_skillparam.cpp) | skill_param_707_708 | `call 0x707DB0` at 0x70585D (cache 11 builder inside the skill definition loader 0x704550; thiscall, THREE arguments) replaced: the parameter rows of the legend skills 707 / 708 (the rows of the KR cache: 707 = rows of 702, 708 = rows of 703) are filed with the loader's own functions (map find 0x661A80, row push 0x4A9590, wide string 0x462DE0 / 0x41DA20), then the builder runs. The EXE's table is hard coded for 701..706; SkillParamText.xml only replaces five label texts and adds no row, so no file is needed. Static + unit + image test, not run live | features\23-skills-707-708.md; specs-20261125\native-e19-e21-skills.md |
| | skill_use_707_708 | PqUseSkill handler 0x655290: `sub ecx,1F5h` at 0x655E24 (in front of the switch on the skill id, byte table 0x656470 with 206 entries for 501..706) -> `call stub / nop`: 707 takes the branch of 702, 708 the branch of 703 (580: default branch = PrUseSkill result 1 even with the charm items). The id in the request and in the answers stays 707 / 708. Needs the rows of `skill_param_707_708` (the handler finds `LegendSkill.ItemID` / `ItemCount` by key in them) and the character must own the skill (database, see the report). Static + unit + image test, not run live | specs-20261125\native-round8-fixes.md |
| | skill_class_unknown | skill class lookup 0x4A8EF0 (cdecl, called by the PqUnuseSkill handler at 0x6565D0 and the PqUseCharmItem handler at 0x657B0C): the `int 3` of its "id in none of the hard coded ranges" tail (0x4A9124) -> nop, so such a skill (707, 708, 154..160, 603..605, charm skills above 2005) is class 0 instead of stopping the server. Static + unit + image test (the real function executed), not run live | same |
| eatitem (h_eatitem.cpp, wire_eatitem.h) | mission_eat_item, mission_eat_time | Round 11b, `mission_eat_time` (ARBITRARY rules, `specs-20261125\native-round11b-fixes.md`): McTimeout handler 0x677230 detoured (thiscall, retn 8): a mission with a kind 30 objective is not given to the 580 body; under the mission lock the sender's team is failed with the server's own 0x66C630 (connection, 0, 0, copy of the empty string 0x9622FC) when the mission runs (state 4), the team is playing (state <= 3) and has not achieved every objective (team +30h); the request is released. The same failure from the McEvent type 4 path when the item arrives later than limit (+648) + 5 s after the start (+644) on the server clock; McUpdateTime +5000 also raises +648 of a timed mission (mode 1 / 2 / 4). Accept time 0x66CA70 detoured (thiscall, no argument): an eat item mission whose distance +656 is 0 gets the 2D length of its route(s) (6200: 2107 m, 6201: 2005 m, 6202: 1963 m; `MissionEatItem.txt` blocks count). Static + unit + image test (both detours entered on the real image, failure call with fakes of 0x66E0E0 / 0x41B9F0 / 0x66C630), not run live. Before round 11b: mission objective kind 30 "eat item point" (E19; ARBITRARY rules). Init ring: MOjtParamEatItemPoint 0x56B0081E (derived from the EXE's MOjtParamBase 0x8DEDF8), McEatItemPoint 0x26850563, McTeamPoint 0x18550441, McUpdateTime 0x1D6104A2. Server side of kind 30 (round 9): 9 bytes at 0x6684B3 of 0x6684A0, which builds the objectives of a mission definition -> `call stub` (kind 30 is built as a MiObjectiveDeal; without it the kind 30 rows of MissionOJTList ended the server in `int 3` 0x668B7D ten seconds after the start), base initialiser 0x68BA80 detoured (kind 30 runs on a copy of the record with kind 13h; both switches end in int 3 for unknown kinds). These two are one unit and are installed even with `mission_eat_item=0`. The same patch at 0x6870AA of the HANDICAP factory 0x687000 is kept but has no effect (that factory only sees its hard coded kind 12 row), MiObjectiveDeal's parameter object maker 0x68D580 detoured (kind 30 -> the DLL's object with spots / target / style), MqMakeMission handler 0x6721C0 detoured (run-time mission id), mission initialiser 0x668C40 detoured (round 10; thiscall, TWO arguments: the definition id = first dword of the definition record = mission +520 is noted for every kind 30 objective built inside it, and that id, not the run-time id of MqMakeMission, is the key of `MissionEatItem.txt`). Game: McEvent handler 0x675790 detoured (thiscall, TWO arguments): type 4 on a kind 30 objective -> score, McEatItemPoint per team (0x66DD80), McTeamPoint / McUpdateTime to all (0x66DBE0), at the target the server's own objective success 0x66D000 (thiscall, THREE arguments). Definitions: built in (40 spots, target 300) or `MissionEatItem.txt` next to the EXE (`dist\gs-data\MissionEatItem.sample.txt`). A parameter object made outside MqMakeMission and a McEvent type 4 for an objective without state both make the state (round 9) instead of refusing. Needs `mission_event` (the 8 byte id of McEvent type 4) and a mission whose GetMissionOJTList row has kind 30 (missions 6200..6202). Static + unit + image test, not run live | features\13-mission-team-eatitem-time.md; specs-20261125\native-e19-e21-skills.md |
| rowowner (h_rowowner.cpp, wire_rowowner.h) | row_owner, row_owner_enforce | round 10: requests that name a database row by its index only and whose procedure has no owner condition. PqSetMailState 0x589380, PqGetAttachItem 0x5895A0 (+20 MailIDX), PqSetGiftState 0x58DC60 (+20 GiftIDX), PqDelShortcut 0x59BD20 (+20), PqDeleteBingoCard 0x576B00 (+20), PqSetCarName 0x59BF60 (+24 u64 item) detoured (all thiscall(connection, packet) retn 4): the DLL asks `RAY_RowOwner(@Kind, @RowIDX, @Owner OUTPUT)` through its own connection (area `db`, at most 800 ms); the row of another character = the request is released without an answer (`security: <packet> #n dropped`), own row / no such row = the handler runs, no answer from the database (away, time-out, procedure not installed) = the handler runs (`not checked`). PqSetCarName only logs (`would-drop`). `row_owner_enforce=0` makes every gate log only. The procedure is `..\install-ownership627.py` (NOT installed: until then nothing is checked). Static + unit + image test (pass-through without a database), not run live | specs-20261125\native-round10-fixes.md |
| defguard (h_defguard.cpp, wire_defguard.h) | - | round 9, no switch: a quest id in a dealer NPC's quest list (vector at object +70h) without a quest definition (lookup 0x6A03B0 returns null) is skipped with one warning line per id. 0x6DEAD0 "has this dealer a quest" (caller 0x6E446A in the handler 0x6E4270): 7 bytes at 0x6DEB2D (`cmp / jne / int 3`) -> `jmp stub`, continue at 0x6DEAFC. Handler 0x6E4C80 "the quests of a dealer": 8 bytes at 0x6E4DC4 (definition read without a test) -> `jmp stub`, continue at 0x6E4D94. Static + unit + image test (the real 0x6DEAD0 executed), not run live | specs-20261125\native-round9-fixes.md |
| pcbang (h_pcbang.cpp, wire_pcbang.h) | pcbang, popping_notice | round 11. `pcbang`: PqUserLogin handler 0x555940, 29 bytes at 0x555A41 (`client PC room text != "_"`) -> `jmp stub`: a session is a PC room (session +940h) when its login id (packet +14h) is in rc627.ini `[pcbang] logins=` (read at every login) or, unchanged, when the CenterServer finds the address in pcbangadv.xml. Refresh of the skills in use 0x656930: 13 bytes at 0x656A21 -> `jmp stub` (the tick loop does not write skill 605 to the database, like 601 / 602), 32 bytes at 0x656D14 -> `jmp stub` (PC room without iCafe grade: synthetic entry of skill 605, only when the skill definitions have a row for it and `skill_class_unknown` is on). Character entry: `call 0x656930` at 0x55D5C9 replaced, a PC room session is first sent PcUserInPcBang{1, `[pcbang] minutes`, default 1440} (vftable 0x8DB384, 1Ch bytes). `popping_notice`: MrSuccess sender 0x6703C0, immediates 0x67059F 01 -> 00 and 0x670932 00 -> 01: +69 is 1 only when the popping charm (skill 1006) is in use and no experience charm share is paid. Rules are arbitrary (no 627 server to read). Static + unit + image test (the real fragments of 0x555940, 0x656930 and 0x6703C0 executed), not run live. Needs `dist\cs\pcbangadv.xml` in `server\CenterServer\` for the ratios | specs-20261125\native-round11-fixes.md |

`rc627aa.dll` 0.3.0 (AuctionAgent): the same table patches at 0x4726A0 (+125/+126 switch `item_type_dispatch`; +38 and
+127..+129 switch `item_kind_dispatch`, after its copy of the dispatch 0x4712BB and jump table 0x472680 is byte-checked) and the
same level limits at its loader's insert call 0x4725AF (-> 0x41F580; switch `item_level_ranges`, rows shared with
rc627gs through `src\gs\wire_appearance_ranges.h`). Trade / auction / level limits: built and unit / image tested
only, not run live (`specs-20261125\native-stage3-trade-auction.md`).
Source 0.4.0 (in `build\bin`, NOT yet in `dist\aa`) adds two switches: `system_time` (the three `call [SetSystemTime]`
0x4023FD / 0x40242A / 0x402536 of the Center link -> `58 31 C0 40 90 90`; I06, D8) and `car_equip_48` (CarEquip reader
0x467C50, cdecl(serializer, CarEquip*), replaced: the equipment cells 42..47 the 627 client sends in PqMotorShowQueryExt /
PqMotorShowRegister are read and not stored instead of ending the list, so the connection keeps receiving; B15 first
step, `src\aa\wire_carequip.h`). The 676 byte structure, the writer 0x467D60 and the display XML loop 0x42FB60 still
have 42 cells (list of what full support needs: `specs-20261125\native-round5-fixes.md`). Tests: `tests\gs_tests_aa.cpp`,
`gs_tests_systime.cpp` (in gs_tests.exe) and `tests\aa_image_test.cpp` (the DLL on the mapped AuctionAgent image; built
and run by hand, see the top of the file: it is not in build.cmd yet).

Source 0.5.0 (in `build\bin`, NOT in `dist\aa`) adds, through the code the other agents use (`src\ta\agent.cpp`, included
from `src\aa\dllmain.cpp` because build.cmd compiles rc627aa.dll from that one file; sites in `src\aa\hook_table_aa.h`,
checked against the EXE by `tests\gs_tests_aa_agent.cpp`): `destination` (the::DestinationItem writer 0x5BAEC0 / reader
0x5BAD40: the 627 trailing u16 for game clients; D06) and `recv_resume` (receive loop 0x5DA200: the tail of the "length
mismatch" branch 0x5DA842 drops the packet of a game client and arms the next receive).

Receive side of the agents (2026-11-25, `specs-20261125\native-security-and-recv.md`): the transport receive loop is the
same code in all seven EXEs (0x7EC bytes, same instructions at the same offsets as GameServer 0x761AE0). rc627ta / ma / ca
0.2.0, rc627ra 0.4.0 and rc627aa 0.5.0 detour it for a per-thread "connection being read" (`in_conn()`), carry the
rc627gs "recv" patch (switch `recv_resume`: game clients keep receiving after a length mismatch, server links keep the
580 behaviour) and read the DestinationItem tail from game clients (under the existing switch `destination`). Built
and unit / image tested only.

Game time: `[time] cycle=day,sunset,night,sunrise` in seconds, default 4200,600,1800,600 (70/10/30/10 minutes, the
values of `features\arbitrary-rules.csv`), on the server's LOCAL clock, so the day phase starts at local 00:00. The
Frida prototype used 1500,300,1500,300 on UTC; the two do not agree, do not run them side by side for time.

The switches are for isolating a problem while developing; they are not a way to configure the server (project rule:
no feature is turned off by configuration). The shipped state is "no rc627.ini". The DLL logs one `switches:` line
and a `switches: WARNING` line when a default-on switch is off. Comments in the ini must be on their own line.

Every address and the bytes expected there are in `src\gs\hook_table_<area>.h`; the DLL refuses to start (exit code
0x627) when any expected byte differs. `tools\check_hooks.py` checks all `hook_table*.h` against
`patched\GameServer.exe`; run with an interpreter that has capstone (the pe-review venv) it also decodes every
displaced prologue: whole instructions, no relative branch (`build.cmd test` uses `py -3`, which has no capstone, and
skips that step with a message).

## Adding an area (read this before you add code to rc627gs)

Several people add features at the same time. To stay out of each other's files, a feature area owns its files and
touches exactly one shared line.

1. Pick a short area name `<area>` that is not in the table above. Create only new files:
   - `src\gs\hook_table_<area>.h`: `#include "hook_table.h"`, then one `RC627_HOOK` / `RC627_EXPECT` per line inside
     `namespace rc627::gs`. Rules are at the top of `hook_table.h`. An id may exist in one table only; a site that
     another area already lists is used by including that area's table read-only, or moved to `hook_table_core.h`
     by the integrator.
   - `src\gs\h_<area>.cpp`: the hooks, and `bool install_<area>()` in `namespace rc627::gs`. It runs in DllMain:
     only `expect(...)`, `detour(...)`, `call_replace`, `patch_bytes`/`patch_u32`, `reg::at_init(...)`,
     `at_session_end(...)`. Return false when anything failed (the server then ends with 0x627).
   - `src\gs\wire_<area>.h` (+ `wire_<area>.cpp` if needed): everything that can be tested without the server: byte
     transforms and code that only touches serializer objects, with the server's functions passed in as pointers.
     No `<windows.h>`. Pure body transforms may instead go to `src\codec\<x>_codec.cpp`.
   - `tests\gs_tests_<area>.cpp`: `#include "gs_test.h"` and `RC627_TEST(name) { ... CHECK(...); }`. Tests register
     themselves. Use `rc627_test_exe_bytes(va, n, out)` to pin the bytes of the original EXE your hook relies on
     (argument count: the caller's pushes and `add esp,N`, or the callee's `ret N`).
2. Switches: `if (dev_switch(L"<name>")) { ... }` inside `install_<area>()`, one per independently removable piece,
   default on. They are development switches only (see above). Add a line to `dist\gs\rc627.ini.sample`.
3. The one shared edit: in `src\gs\dllmain.cpp` add the declaration and one `{"<area>", install_<area>}` entry.
   Do not edit `gs.h`, other areas' files, `build.cmd` or `tools\check_hooks.py`: the build takes `src\gs\*.cpp`,
   `src\codec\*.cpp`, `tests\gs_tests*.cpp` + `src\gs\wire*.cpp` by wildcard, and the checker reads every
   `hook_table*.h`.
4. Calling conventions: a `thiscall(ecx, N args) retn 4N` function is hooked as
   `int __fastcall hook(void* self, void* edx, <N args>)`; a cdecl one with exactly its number of stack arguments.
   Read `ret N` and the caller's pushes in the disassembly; do not take the count from a JS prototype (0.2.1 crashed
   on a one-argument hook for the two-argument 0x4024D0).
5. Peer of a packet: bodies are serialised inside the send loop of the connection they go to and parsed inside its
   receive loop; `is_client(out_conn())` / `is_client(in_conn())` tell whether that is a 627 client. Other servers
   keep the 580 layout.
6. New packet classes, handlers, anything that needs the server's own objects: not in DllMain. Queue a function with
   `reg::at_init` and use the helpers in `reg.h` (alias of an EXE class, derived class, handler convention, heap
   rules). `h_rune.cpp` is the smallest example.
7. Per-connection state: register a cleanup with `at_session_end` (it may be called twice per connection).
8. Before handing over: `build.cmd test` must pass (golden, gs_tests, gs_image_test, check_hooks), and
   `python tools\check_hooks.py` with the pe-review interpreter must report the prologue decode. If your hook can be
   driven on the mapped image, add a case to `tests\gs_image_test.cpp` (integrator's file: ask, or hand over a patch).

`sql\credential627.sql` (written, NOT installed): RC627_Credential (salt + verifier per account), InitFromAS revision,
RC627_SetPassword, RC627_CreateAccount, migration of the test accounts. Details at the top of the file.

## Layout

```
tools\pe_add_import.py   add one DLL import to a 32-bit PE; --verify mode
tools\make_patched.py    builds patched\*.exe from WORK\server\ (read only) + patched\hashes.json
tools\smoke.ps1          loader-level smoke (no config => process ends by itself; kills after 5 s)
src\common\              hook.* log.* ini.* bootstrap.*
src\gs\                  rc627gs.dll: dllmain (list of areas), gs.h, common, ctx (core), reg + wire_reg, h_<area>.cpp,
                         hook_table.h (macros) + hook_table_<area>.h (addresses + expected bytes), wire*.h/.cpp (testable parts)
src\ra\                  rc627ra.dll (own build: build_ra.cmd);  src\aa\dllmain.cpp  rc627aa.dll (item type table patch)
src\codec\               login_codec.* clock_codec.* channel_codec.*  pure C++ (no Win32)
sql\credential627.sql    credentials for the password login (written, not installed)
dist\gs\                 rc627gs.dll + rc627.ini.sample;  dist\aa\ rc627aa.dll (deployment copies, from build\bin);
dist\pinned-0.2.1\       the DLL the live verification of 2026-11-25 ran (do not touch)
tools\check_hooks.py     src\gs\hook_table*.h vs patched\GameServer.exe;  tools\peview.py: read a PE by virtual address
tests\                   hook_tests.cpp fatal_test.cpp codec_tests.cpp gs_tests.cpp + gs_tests_<area>.cpp (gs_test.h)
                         gs_image_host.cpp + gs_image_test.cpp (the built DLL on the mapped GameServer image)
                         golden\gen_golden.js golden\cases.tsv
                         golden\gen_native_overrides.py golden\cases_native.tsv (where the native codec differs from the JS on purpose)
build.cmd                x86 /MT /EHa build, outputs build\bin, intermediates build\obj
patched\                 patched EXEs + hashes.json
smoke\                   smoke-run folders (disposable)
```

## Build

```
cd native627
build.cmd            :: DLLs + test executables
build.cmd test       :: also runs fatal_test, hook_tests, codec_tests (golden), gs_tests, gs_image_test, check_hooks
```

Uses `C:\Users\sadisty\Downloads\DEV\TOOLS\msvc\setup_x86.bat` (cl 14.44, x86), `/MT /O2 /EHa /W4 /Zi`.
Outputs: `build\bin\rc627gs.dll`, `rc627ra.dll`, `rc627aa.dll`, `hook_tests.exe`, `fatal_test.exe`, `codec_tests.exe`.

## Create the patched EXEs (never touches the originals)

```
python tools\make_patched.py [--force]
```

Reads `..\server\GameServer\GameServer.exe`, `..\server\Agent\Race\RaceAgent.exe`,
`..\server\Agent\Auction\AuctionAgent.exe`, requires their sha256 to equal the known original builds, writes
`patched\<name>.exe` and `patched\hashes.json`. Single file by hand:

```
python tools\pe_add_import.py <in.exe> <out.exe> --dll rc627gs.dll --func rc627_anchor --expect-sha256 <hex>
python tools\pe_add_import.py --verify <orig.exe> <patched.exe> --dll rc627gs.dll --func rc627_anchor
```

The patch: new section `.rc627` (RW) holding a copy of the descriptor table + one new descriptor, ILT/IAT, names;
header fields NumberOfSections, SizeOfInitializedData, SizeOfImage, CheckSum, DataDirectory[1] and one new section
header change. Old descriptors and IAT slots keep their addresses. Output path must not exist.

## Deploy (next stage, not done now)

Put `patched\<name>.exe` renamed to the original name and `rc627<xx>.dll` in the same folder as the EXE (the DLL must be
next to the EXE; if it is missing the EXE fails to start with STATUS_DLL_NOT_FOUND 0xC0000135).
Logs: `<exe folder>\log\rc627_<gs|ra|aa>.log` (UTF-8). Optional `rc627.ini` next to the EXE (`[features]`).

## Revert

The originals are never modified. To go back, run the original EXE (copy from `raycity-627-server\server\...` or
`580server\...`, sha256 in `patched\hashes.json`) and delete/ignore the DLL. For a patched file in place, simply
replace it with the original copy.

## Tests

- `gs_image_host.exe <original GameServer.exe> <rc627gs.dll>` (run by `build.cmd test`): maps the original EXE's
  sections at their own addresses in a process at ImageBase 0x400000 and loads the DLL, so DllMain applies every
  patch to the real bytes; then runs real server code through the hooks: frame decoder 0x4024D0 (both arguments),
  the receive loop's mismatch tail (client: released once + re-armed; other: original tail), the login route with
  the real P2P getter / factory / enqueue / release (one 0x154 allocation, one free by the EXE's destructor), the
  equipment cell lookup. Its DLL log is `build\bin\log\rc627_gs.log`. Not covered: the init ring's registration
  (needs the server's STLport maps) and adapters inside a real receive/send loop: those are live checks.
- `gs_tests.exe` is built from `tests\gs_tests*.cpp`; the area files hold the tests of recv, login route (P2P
  reference counting), quest/mission tails, registration records, clock defaults, appearance and the EXE bytes that
  fix calling conventions.

- `build.cmd test` - hook detour/trampoline/expected-byte rejection/call replace/data patch/ini, bootstrap fatal path,
  2267 golden cases (login/newchar/stage/buycar/quest bodies, game clock, channel list attribute; 2 of the JS
  expectations replaced and 4 cases added by `cases_native.tsv`), `gs_tests.exe` (adapt_incoming outcomes incl. a
  throwing reader, PqNewCharacter with non-zero slots 42..47, the PcPerfomanceLog statistics tail, append bytes, NPC
  6 bytes, StockCarDef write against a fake serializer) and `tools\check_hooks.py`.
- `gs_tests.exe <original GameServer.exe>` (what `build.cmd test` runs) also copies the bytes of the statistics reader
  0x476670 out of the EXE file and executes them against the fake stream, plain (consumes 104 bytes) and under the
  DLL's detour (consumes 112, same field values). The function is straight-line code that only calls through the
  stream's vtable, so this needs no server process.
- `cases_native.tsv` (generator `tests\golden\gen_native_overrides.py`, reads `cases.tsv`): golden cases where the
  native codec deliberately differs from the JS prototype. `codec_tests.exe --override` replaces the JS expectation
  of the same fn/case and appends the rest; an override that equals the JS expectation is an error. Today: newchar
  `ext-first-nonzero` / `ext-last-nonzero` (JS: unsupported, native: ok with the first 42 slots) plus 4 added cases.
  `login627-codec.js` and `cases.tsv` are not modified.
- Regenerate goldens: `node tests\golden\gen_golden.js` (login/newchar/stage/buycar/quest codec and the clock; reads the
  work-folder JS unmodified) and `py -3 tests\golden\gen_golden_channel.py` (channel list; runs
  `time_change627_wire.encode_channel_time`). Only the payload transform of the channel list is compared; the zlib
  container is done by the server's own zlib at run time and is not covered by a test.
- Not testable without the server process: the hook glue itself (TLS context, vtable calls through the real
  serializer, the server's DB/zlib functions). Those are the verifier's points, see the final report of the stage.
- Import-table independent check: `rizin -q -c iij patched\X.exe` vs the original; Windows `MapFileAndCheckSumW`
  for the checksum.
