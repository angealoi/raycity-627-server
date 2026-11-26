# native627 2단계 실기 검증 (2026-11-25 02:05-02:56)

판정: 대부분 통과. 패치본 서버 EXE 7종 + rc627gs 0.3.0 / rc627aa 0.1.0 / rc627ra 0.1.0(서버에 Frida 0)만으로 627 클라이언트가 로그인 -> 필드 -> 5분 유지 -> 시간대 전환 -> 2클라 채팅·주행 -> 레이스 완주·결과 패킷 수신까지 갔다. 경매 등록은 미구현 영역으로 실패(강제 로그아웃 없음, 패킷만 버려짐). 마을(Town) 왕복은 서버 응답만 확인하고 실제 장면 전환은 못 봤다. 새 .dmp 0, 서버 종료 코드 정상(`unexpected_exits {}` 2회).

표기: 실기 확인 = 직접 서버·627 클라이언트를 띄워 봄. 클라이언트 화면(스크린샷)은 보지 않았다. 근거는 클라이언트 Frida 관측(rx/tx 훅), 서버·DLL 로그, DB 행.

## 시험 조건
- 서버 프로세스에 Frida 주입 0. `verify-20261125\nf.py`(1차 작성, Frida 외형 로더 우회)로 기동. 배치본 그대로: `server\GameServer\rc627gs.dll` c19416dc...1345, `server\Agent\Auction\rc627aa.dll` e1336af8...c45f, `server\Agent\Race\rc627ra.dll` c3c3408f...70b3, `server\GameServer\GameServer.exe` 7e8ab364... (분기표 패치본). `GameServer-tp` 복사본 미사용.
- rc627.ini: 기본 시험은 없음. D 항목만 `[time] cycle=60,20,40,20` ini 로 서버를 다시 띄웠고 끝나서 삭제(확인: `server\GameServer\*.ini` 없음).
- 서버 세트 1: `native-stage2-live-1`(02:06 기동, 02:48 종료), 세트 2(시간 시험·신규 계정): `native-stage2-live-2`(02:50-02:56).
- 클라이언트 구동은 클라이언트 쪽 Frida만. 실패한 시도를 포함한 모든 클라이언트 출력은 `native-stage2-client-*`, `-chat`, `-drive3`, `-race1..6`, `-newacct*`, `-newchar` 아래 `client-*.ndjson`.

## 판정표

| # | 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A1 | 7종 기동, 첫 패킷 확인 | 실기 | 통과 | `native-stage2-live-1\server-readiness.json`, `srv1.out` "GameServer first packet verified" |
| A2 | rc627_gs.log 패치 적용·실패 0 | 실기 | 통과 | `server\GameServer\log\rc627_gs.log` 02:06:31 "rc627gs ready: 31 patches applied", 모든 줄 `detour ok`/`patch ok`/`call-replace ok`, 실패 줄 0. switches 줄 전부 1(play_event_db=0은 기본) |
| A3 | AA / RA 로그 | 실기 | 통과 | `rc627_aa.log` 02:06:31 "ready: 1 patches applied"(item_type_dispatch @0x0047271D); `rc627_ra.log` "ready: 6 patches applied" |
| A4 | 새 .dmp 없음 | 실기 | 통과 | 시작 전 목록 `dmp-before2.txt`(8개)와 종료 후 `find server -name *.dmp` 동일 |
| A5 | 초기화 고리 클래스 등록 로그 | 실기 | 통과 | rc627_gs.log 02:06:39 "init ring: 1 entry", "reg: class 'PqRemoveRuneItem' registered, opcode 0x354D0658, factory 0x0044A000", "reg: handler 0x005F0D30 registered...", "init ring: remove_rune done". 룬 제거 요청 처리 자체는 시험 안 함 |
| A6 | 스톡 캐시 기록 로그 | 실기 | 통과 | "stock cache: StockCarDef written with 48 equipment slots" 3줄(02:06:39) |
| B1 | 로그인 testuser | 실기 | 통과 | 클라 `native_login_result success true`(15.5s), ReadSelectCharacter 16.0s, ReadEnterField 17.0s (`native-stage2-client-2\client-a.ndjson`). GS 로그 02:07:08 "adapt login: converted 204 -> 126 bytes", "login route: wrapper called, password route 0x627240 returned (account 42576)", "login route: PcDynamicP2PFreqPacket queued". DB: Login, GetCharacterList, EnterGame, GetCharacterInfo 실행(procstats) |
| B2 | 로그인 testuserkr | 실기 | 통과 | `native-stage2-chat\client-b.ndjson` native_login_result true, 같은 방식 account 42577 |
| B3 | P2P 패킷 0x5C7D0830 클라 수신 | 실기 | 통과 | `native-stage2-race6\client-a.ndjson` 15.678s `rx PcDynamicP2PFreqPacket` words [30,22,18,15,12,9,6,4,3,3,2,2,2,2,2,1,1,1,1,1,5,4,3,2,...] (로그인 직후). 클라이언트 내부 반영(+0x7A0)은 읽지 않음 |
| B4 | `length mismatch` / `decode packet[...] failed` | 실기 | 통과(의도 외 2건 설명 있음) | 로그인·필드·채팅·주행·메일·선물 중 0건. 있는 것: (a) 경매 등록 요청 때 `recv: length mismatch opcode 0x644308EB, 33 bytes` (미구현 영역, 아래 H3·I), (b) 내가 하니스에서 `PqRaceCheckPoint` 를 GS 직결(0x53F41D)로 보낸 실수 때문에 workmanager_0001.log 02:41:18 `decode packet[327f0624] failed` + 연결 종료. 클라이언트는 이 패킷을 `0x53CE4A`(릴레이 송신)로 보낸다(정적: 0x0C0B314, 0x552A83). 서버 결함 아님 |
| C1 | 입장 후 로그인 화면 복귀 없음, 5분 유지 | 실기 | 통과 | `native-stage2-client-2`: 필드 입장 17.0s 이후 330.0s 유지, `detached false`(마지막 detach 는 하니스 종료), tcp_samples ESTABLISHED 마지막(345s). GS 로그 mismatch/decode/ForcedLogOut 0 |
| C2 | PqUpdatePlayEvent 처리(끊김 없음) | 실기 | 통과 | 클라 `playevent_fn` PcPlayEventLog 17.16s, PqUpdatePlayEvent/PrUpdatePlayEvent 18.07s, 이후 유지. GS 로그 "play event: help key event recorded in memory". 1차의 `decode packet[3b6606bc] failed` 없음 |
| C3 | PcAddNpc 뒤 연결 유지 | 실기 | 통과 | race 시험 클라 rx `PcAddNpc` 62.0s(필드 복귀 직후) 이후 연결·이동 유지; `native-stage2-client-2` 330s 유지 중 필드 NPC 수신 포함(PcEventNpcList 주기 수신) |
| C4 | 마을<->필드 PqChangeStage 왕복 | 실기 | 부분 | 서버 응답은 확인: 클라 내부 갱신 함수(0x7247BD)에 목적지 주입(stage-scn.js)으로 PqChangeStage(Field,TownGameStage)/(Field,Field) 를 보내면 같은 ms 에 ReadChangeStage 수신, GS "adapt change_stage: converted 130 -> 62 bytes", 3회(`client-run` 02:07:09/30/55), 연결 유지(client-3 90s, client-4 100s). 실제 마을 장면 로딩·PqEnterField 왕복은 못 봄(주입은 서버 응답만 일으키고 클라가 장면을 바꾸지 않음, 1차·20261124 와 같은 한계). 필드<->로비<->레이스 장면 전환은 실제로 왕복됨(PcChangeStage + PrEnterField, race 시험 49~61s) |
| C5 | (관찰) 주입 시험 중 177초 뒤 이탈 | 실기 | 미확인 | `native-stage2-client-1`: Town·Field->Field 주입 2건 뒤 필드 입장 177s 지점(193.9s)에 클라가 스스로 WriteLeaveField x2 + LobbyGameStage 요청, 이어 FieldGameStage/WriteEnterField 에 서버 응답 없음, 약 12s 뒤 재접속·로그인 실패(PrGetServerList). 서버 로그(rc627_gs, user, workmanager, db_0002)에 해당 시각 오류·강제 로그아웃·mismatch 줄 없음; DB 는 02:10:08 Lobby 진입(GetRecentIDX, GetServiceItem)까지 실행. 같은 서버에서 주입 없이 330s 유지(C1)되고, 주입(Town 15s/Field 35s)만으로 100s 는 유지 -> 주입이 만든 클라 상태 때문인지 서버 때문인지 판정 못 함. 재현 못 함 |
| D1 | 로그인 응답 시간 바이트 | 실기 | 통과 | 클라 ReadUserLogin time_phase 1(client-5 15.8s), ApplyTimeEnvironment phase 1 |
| D2 | 채널 목록 timeEnvironment | 실기 | 통과 | GS "channel time: phase 1, list 192 -> 211 bytes"; 클라 CreateChannelTimeIcon phase 1 (17.1s) |
| D3 | PcUpdateTimeChange 수신 | 실기 | 통과 | ini `cycle=60,20,40,20`, GS 로그 "time cycle ... day=60 sunset=20 night=40 sunrise=20". 클라 ReadTimeChange phase 1(16.2s) -> 2(42.1s) -> 3(62.3s) -> 4(102.1s) -> 1(122.0s), ApplyTimeEnvironment transition true. 간격 20/40/20 가 설정과 일치. GS "time change queued: phase 2/3/4/1" 02:51:40~02:53:00. 기본 주기(4200/600/1800/600초)는 시험하지 않음 |
| E1 | 스톡 캐시(캐시 08) 수신·해석 | 실기 | 부분 | 클라 로그인마다 ReadStockCarDef 196건(entry/exit 392) 예외 없음, native_client_exception 0. 캐시 파일 자체의 내용·해시 비교와 상점 화면 데이터는 못 봄(기존 verify-kr-stock-cache.py 는 서버에 Frida 를 붙여 사용 불가) |
| F1 | 2클라 채팅(일반+귓속말, 한글) | 실기 | 통과 | `native-stage2-chat\multiplayer-verification.json`: 4건 모두 submitted/received/display true, formatted_lines(일반 1, 귓속말 2 — 20261124 와 같은 알려진 중복) |
| F2 | 2클라 주행(서로 보이는지, 피어 GO 수신) | 실기 | 통과 | `native-stage2-drive3\drive2-result.json`: a->b, b->a 양방향 confirmed true, remote_packet_types GopCarStatus, moving_positions_matched 28/28, 32/32, 최대 오차 0.68/0.80. 방법: 이 세션은 DirectInput 키보드가 있어 기존 하니스의 주행 주입이 안 걸려 `drive-kb.js`로 0x52BE69 뒤에 같은 주입기를 호출. `verify-live-multiplayer.main` 의 TCP 동등 검사는 netstat 잡음으로 흔들려(overlap 1.5s) `drive2.py` 로 그 검사만 뺌 |
| G1 | 방 생성->시작 | 실기 | 통과 | `native-stage2-race6`: enter, make, join, track(25), ready, start 모두 accepted, both_started 48.7s, 양쪽 PrRaceStart/PcRaceStartCountDown. RA 생존, 트랙 25 는 RA track@kr.xml 에 있음(길이 1242m, ccnt 5, 4바퀴 설정). RA 가 방 시작에서 죽지 않음, 새 dmp 0 |
| G2 | 강퇴 구분 | 실기 | 통과(조사 완료) | 포커스 없는 쪽이 GO 시점(PcRaceStartCountDown +12s)에 스스로 PqChangeStage(FieldGameStage) 를 송신해 필드로 돌아감. 서버가 보낸 강퇴 패킷은 없음(그 시점 rx 는 PrTimeSync/UdpEcho 뿐, 전 패킷 로깅 `native-stage2-race4`). 클라 함수 0x0C27141(레이스 장면 갱신)에 "stKickedOutRace" 경로(비활성 판정 -> 이탈)가 있음(정적, IDA). **우회**: 클라이언트 Frida 로 user32 GetForegroundWindow/GetActiveWindow/GetFocus 를 자기 메인 창 핸들 반환으로 교체(`race-trace.js`). 이 우회로 두 클라 모두 GO 이후 이탈 없이 남음(race5/6). WM_ACTIVATEAPP 차단은 필요 없었음 |
| G3 | 체크포인트·완주 | 실기 | 통과 | 완주 흉내: 클라이언트 자신의 송신 경로 `0x53CE4A(this=0x118E408, packet, 빈 문자열)` 로 PqRaceCheckPoint(lap 0..3, cp 1..5, 서버 elapsed 2.7s 부터 3s 간격, 이후 2s 간격)와 PqRaceGoalIn 을 주입(`race2.py`, `cmd20/21/22.py`). 모든 체크포인트에 PrRaceCheckPoint(cid, lap, cp, elapsed) 수신, hack suspect 없음. 클라 구조는 0x0C0B314(정적)에서 읽은 것: lap byte@+108, cp@+72(증가 후 송신), 기록 ms@+28 |
| G4 | PcRaceVictoryInfo / PcRaceResult 수신 | 실기 | 통과 | 완주한 a: PcRaceFinishCountDown 179.2s, PcRaceVictoryInfo 189.2s, PcRaceResult 200.3s(+11s), 이어 PqEnterVirtualField, 210.6s 에 클라가 스스로 PqChangeStage(Field) 로 복귀. 미완주 b(5바퀴 중 3바퀴): PcRaceVictoryInfo 171.6s, PcRaceChooseReward, PcUpdateMoney, PcUpdateOverralRaceResult, PcRaceRankResult, PcRaceResult 182.6s 수신 후 193s 복귀. 클라 예외 0. 결과 화면 렌더링은 화면으로 보지 않았다(미확인). 이 방은 UI 기본값으로 만들어져 방+470 != 0 이었던 것으로 보인다(PcRaceChooseReward 가 나옴). 방+470 == 0 인 방은 시험하지 못해 그 경우의 PcRaceResult 부재(NOTES.md 우려)는 미검증 |
| G5 | 레이스 DB | 실기 | 통과 | procstats: SetRaceResult 1회, SetCharacterTrack 1회, GetRaceState 02:45:55. RC627_RacerResult 행 추가(CharacterID 12585 rank 65535/2 등, 아래 DB). RA 로그 "race_result: record #3/#4 character=12585 rank=65535 appended_u16=2"(C19 변환 실행) |
| H1 | 우편 발송 | 실기 | 통과 | `native-stage2-mail`: 레인만 PrSendMail 0(잔액 1000->900), 아이템 첨부 0(PcUpdateInventory), 없는 수신자 1, 일반 메일 0, 잔액 초과 3. DB RC627_Mail 54/55/56 |
| H2 | 우편 수령 | 실기 | 통과 | `native-stage2-mailclaim`: 아이템 메일 55 PqMoveAttachItem 결과 0 후 재요청 결과 1(이미 수령), 금액 메일 54 수령 PcUpdateMoney 100; DB 아이템 6724 가 수신자 차고 cell 7 에 착지, ItemClaimed/MoneyClaimed true |
| H3 | 선물 수락 일반(1404) | 실기 | 통과 | `native-stage2-gift\gift-result.json` PrAcceptGift [0,65], 재수락 [1,65], RC_GetInventoryItem 새 행 |
| H4 | 선물 확장 인벤토리(4700) | 실기 | 통과(이전 실패 해소) | PrAcceptGift [0,66], detached false, user/workmanager/db_0002 로그에 ForcedLogOut·50033 오류 0, RC_CarInventoryList 새 행(type 13). 이전(20261124) 실패 재현 안 됨 |
| H5 | 선물 개인상점(4579)·현금차(2924) | 실기 | 통과 | PrAcceptGift [0,67]; PrAcceptGiftCar [0,68], 재수락 [1,68]; RC_CarInfo 새 행(CarIDX 36407), GlobalAccount.RC_GetServiceItem 새 행 |
| H6 | 경매 등록(12h)·구매 | 실기 | 실패 = 미구현 영역 | `native-stage2-auc12` (AUC=12,500,300,0, `auction-live.py`): 클라 `native_auction_requested register result 1` 뒤 PrRegisterAuctionEntry 없음. GS rc627_gs.log 02:33:53 `recv: length mismatch opcode 0x644308EB, 33 bytes (with opcode), network id 42576: packet dropped, connection keeps receiving`. 강제 로그아웃·연결 종료·크래시 없음(클라 detached false, user_0001 에 하니스 종료의 AbnormalClose 만). 구매 단계 미진입. 하니스가 시험용 아이템·경매 행·잔액을 스스로 복원함 |
| I | length mismatch 뒤 수신 지속 | 실기 | 통과 | `native-stage2-lenmm` (lenmm.py): 같은 연결에서 PqGetShortcut 응답 -> PqRegisterAuctionEntry(33바이트, mismatch) -> PqGetShortcut 응답 수신 -> mismatch 한 번 더 -> PqGetShortcut 응답 수신. 연결 유지, GS 로그 02:34:52, 02:34:54 mismatch 2줄 |
| J1 | 신규 계정 첫 로그인(자격 등록) | 실기 | 통과 | 계정 nativetest1(AccountID 42578)을 내가 RC_Account 에 INSERT. 첫 로그인(`native-stage2-newacct`) native_login_result true, RC627_TestCredential 행 생성(KrSalt 16, KrVerifier 32 바이트). 같은 비밀번호로 재로그인 성공(newacct2/3) |
| J2 | 캐릭터 생성(PqNewCharacter 주입) | 실기 | 통과(최소 본문) | `native-stage2-newchar`: 이름 NatTest1, 타입 2, 차 803 "Thousand", 장비 48칸 0 으로 PqNewCharacter 주입(UI 가 아님) -> PrNewCharacter result 0, charType 2. DB RC_CharacterInfo 12669, RC_CarInfo 36408. 장비 부품 없이 만들어 정상 캐릭터는 아님 |
| J3 | 새 캐릭터로 선택->필드 입장 | 실기 | 통과 | `native-stage2-newacct3`: choose_native_character 16.7s, ReadSelectCharacter, ReadEnterField 17.6s |
| K | 서버 종료 | 실기 | 통과 | stop 파일로 종료 2회, `unexpected_exits {}`, 0xC0000409 없음. 종료 확인: 서버 7종·클라이언트 프로세스 0 |

## 실패·부분 항목의 원인
1. 경매 등록(H6): 확정(실기). 627 요청이 33바이트이고 GS 580 읽기가 맞지 않아 DLL 의 수신 루프(0x762122 스텁)가 버림. 네이티브 변환이 없는 영역이라 예상된 결과이며 서버는 계속 수신한다.
2. C4/C5 마을 왕복: 실제 장면 전환을 일으키지 못한 시험 도구 한계(추론). C5 의 177초 이탈은 주입 시험에서만 1회 보였고 재현 못 함.
3. G2 강퇴: 서버 결함이 아니라 클라이언트의 비활성 이탈(정적 + 패킷 관찰). 우회 방법은 위와 같다. 서버 쪽에서 PcRaceHackSuspect 등 강퇴 패킷은 관찰되지 않았다.

## 실행한 명령 (Git Bash, PYTHONPATH 에 frida-env, raycity-stack site-packages, 인터프리터 `C:\Program Files\Python314\python.exe`)
```
python verify-20261125\nf.py native-stage2-live-1 --with-sql-relay --keep-server
python verify-20261125\client-run.py native-stage2-live-1 native-stage2-client-2 --hold 330           # C1,C2
ST1=20 ST2=45 ... client-run.py ... native-stage2-client-1 --hold 330 --stage                         # C4,C5
python verify-20261125\nrun.py --mod verify-live-multiplayer native-stage2-live-1 native-stage2-chat --chat
python verify-20261125\drive2.py native-stage2-live-1 native-stage2-drive3
python verify-20261125\race2.py native-stage2-live-1 native-stage2-race6   (+ cmd20/21/22.py 를 폴더에 넣어 실행)
python verify-20261125\nrun.py verify-20261124\mail-test.py / verify-20261125\mail-claim2.py / verify-20261124\gift-test.py ...
AUC=12,500,300,0 python verify-20261125\nrun.py verify-20261124\auction-live.py native-stage2-live-1 native-stage2-auc12
python verify-20261125\nrun.py verify-20261125\lenmm.py native-stage2-live-1 native-stage2-lenmm
(ini [time] cycle=60,20,40,20) python verify-20261125\nf.py native-stage2-live-2 ...; client-run.py ... native-stage2-client-5 --hold 160
python verify-20261125\newacct.py / newchar.py native-stage2-live-2 ...
```
새 도구(모두 verify-20261125): nrun.py(기존 시험 스크립트에서 compat-login 요구를 대체), drive2.py, drive-kb.js, race2.py, race-trace.js(포커스 우회·디버그), lenmm.py, mail-claim2.py, newacct.py, newchar.py, s2\q.py·rl.py(조회·로그 판독), s2\*.out. 저장소의 JS/SQL/DLL/EXE 는 수정하지 않음. `race2.py` 가 이전의 `race-hold.py` 와 달리 RaceAgent 에 Frida 를 붙이지 않는다.

## 남긴 DB 행 (모두 시험 결과; 초기화·삭제는 하지 않음)
- 스냅샷 대조: `s2\snap-before-H.json` vs `s2\snap-after-H.json`.
- RC627_Mail 54, 55, 56 (testuser 가 testuserkr 에게; 54, 55 수령됨).
- 아이템 6724 1개: testuserkr 차고(100001992) cell 7 (RC_GetInventoryItem 1272954; 메일 수령 결과).
- RC627_StockGift 65, 66, 67, 68(전부 수락 상태 1), 1404 아이템(1272955), 확장 인벤토리 RC_CarInventoryList 41334~41336, 현금차 RC_CarInfo 36407(vfycar8)+RC_Enchant+아이템 1272956~58, GlobalAccount.RC_GetServiceItem 1행(11565, 90일) — 모두 testuser(12579).
- RC627_RacerResult 1행(CharacterID 12585), GameEvent.RC627_CharacterTrack(12585, 트랙 25), RC_CharacterState 12585 값 1개 변경(0->1).
- 잔액: mail-test 가 testuser 를 0->1000 으로 올려 900 이 되고 testuserkr 은 100 이 됐다가, 시험 끝에 둘 다 0 으로 되돌림(UPDATE 2행).
- 신규: GlobalAccount.RC_Account 42578 `nativetest1`(내가 INSERT, Email nativetest1@example.invalid), RC627_TestCredential 42578, GameDB00.RC_CharacterInfo 12669 `NatTest1` + RC_CarInfo 36408(차 803) + 부속 행. 비밀번호 파일은 `s2\cred-nativetest1\local-login-password.txt`.
- 경매 시험(auction-live.py)은 자체 정리함(아이템·에스크로·경매·메일 삭제, 잔액 복원) — 실패해서 행이 안 만들어졌다.
- 서버 로그 파일(rc627_*.log, 게임 로그)에 이번 시험 줄이 추가됨.

## 정리 상태
- 서버 7종·클라이언트·릴레이 모두 종료 확인(tasklist 0). LocalDB 인스턴스 RC627H231127(1차 때 내가 시작)과 sqlservr 는 그대로 둠.
- `server\GameServer\rc627.ini` 삭제 확인. `server\` 의 DLL/EXE 해시는 배치본 그대로(rc627gs c19416dc, GameServer.exe 7e8ab364).
- `sql-pipe.txt` 는 이번에는 바꾸지 않았다(1차에 갱신된 값이 유효했음).

## 남은 것 / 호출자에게
1. 경매 등록 변환(0x644308EB 33바이트)과 거래·차량 획득·미션 변환은 네이티브에 없다 — 경매는 실패 확인.
2. 마을 장면 전환(실제 로딩·PqEnterField)과 C5 의 177초 이탈은 판정 못 함.
3. 방+470 == 0 인 레이스 방의 결과 화면, 결과 화면 실제 렌더링, 기본 시간 주기(70/10/30/10분), 캐시 08 내용·상점 화면은 미검증.
4. 하니스 한계: 레이스 완주는 클라이언트 자신의 송신 함수로 패킷을 주입한 것이고 포커스 우회는 클라 Frida 로 했다. 주행 시험은 키보드 있는 세션을 위해 별도 주입이 필요했다.
