# native627 4단계 실기 검증 (2026-11-25 03:49-05:00)

판정: 회귀(A)는 통과(7종 기동, 로그인, 필드 310초 유지, 2클라 채팅, 레이스 완주, 경매 등록·구매·정산, 거래)했고 플레이 이벤트·PqCheckTitle·보너스 입장 패킷·퀘스트 충전·캐시 상점 아이템 구매·핵 의심 신고는 통과했다. **실패/결함**: (1) 캐시 차 구매는 차는 지급되나 캐시가 0 차감(`RAY_CashLog` 금액 0), 새 차의 기본 장비 3행 ItemID 가 쓰레기값(1153630216); (2) 차량 강화 변경은 서버 쪽 처리·DB 변경이 되나 **클라이언트가 PcGetCarUpgradeInfo(notify 3) 수신 직후 access violation(0xEA3657, this==NULL)**; (3) PlayAlone 은 도달 불가 — 티켓 아이템(20752 등)이 서버 아이템 정의(GetItemList)에 없고 DB 에 넣으면 캐릭터 선택에서 ForcedLogOut(2660), 캐시 상품 26921 은 서버에 없음(PrBuyStock 0x20001). 화면은 한 장도 못 봤다(클라이언트 창 캡처가 흰 화면).

표기: 실기 확인 = 직접 서버·627 클라이언트를 띄움. 근거는 클라이언트 Frida 관측(rx/tx), 서버·DLL 로그, DB 행. 서버 프로세스에는 Frida 0(`nf.py`). 화면: 전 항목 "화면 미확인"(`shots\s4-test.png` 는 흰 창).

## 시험 조건
- 배치 해시 확인: rc627gs.dll ea13008a…9276, rc627ra.dll 157592d4…668e, rc627aa.dll 288385e4…1a12. rc627.ini 없음.
- 서버 세트 `native-stage4-live-1`(03:49:38 기동). 새 .dmp 없음(`dmp-before4.txt` 8개 = 종료 후 8개).
- 하니스(모두 `verify-20261125\`): `d4.py`(명령 파일 루프형, 1~2클라, 포커스 스푸핑, `--mission` 은 클라이언트의 MqAccept 거절 바이트를 1로 바꿈 — 클라이언트 쪽 Frida), `snap4.py`, `qq.py`, `xe5.py`(XE 캡처), `s4\`(stdout). 클라이언트 출력: `native-stage4-client-1`, `-d1`..`-d8`, `-auc12`, `-trade1`, `-chat`.
- 요청은 클라이언트 자신의 패킷 객체를 클라이언트 송신 함수로 보낸 것(UI 조작 아님). 필드 배치는 627 클라이언트 쓰기 함수(IDA)와 580 서버 읽기 함수에서 읽음.

## 판정표

| # | 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A1 | 7종 기동, 패치 수·실패 | 실기 | 통과 | rc627_gs.log 03:50:09 `ready: 79 patches applied`, 실패 줄 0; RA `ready: 22 patches applied`, `init ring: 4 entries`·클래스 6·처리기 1; AA item_level_ranges 26/26. GS 초기화 고리 `init ring: 10 entries`: play_event(클래스 3+처리기), remove_rune, shutdown, check_title, match_refund, car_upgrade_change, db, bonus_capsule(클래스 3+처리기), quest_autocomplete(클래스 4+처리기 2), play_alone(클래스 8+처리기 4) 전부 `registered`/`done`. 7개 PID `server-readiness.json` |
| A2 | 새 dmp 없음 | 실기 | 통과 | 8 = 8 |
| A3 | DLL 자체 DB 연결 | 실기 | 통과 | 03:50:17 `db: worker started; 1 game DB(s)…`, `db: connected, game DB 0, DRIVER={SQL Server};SERVER=tcp:127.0.0.1,14330…`, `db: the database is reachable`. 이후 `RAY_PlayEventLog`, `RAY_QuestAutoPoint`, `RAY_CashBalance/Log` 에 행 생성 |
| A4 | 로그인 2계정 | 실기 | 통과 | `native-stage4-client-1\client-result.json` login 15.52s, ReadSelectCharacter 16.52, ReadEnterField 17.52; testuserkr 는 d1/chat/trade/auction 에서 로그인·필드 |
| A5 | 필드 5분 유지, PqUpdatePlayEvent 처리, decode failed 0 | 실기 | 통과 | held_seconds 310.4, detached false, native_client_exception 0. GS 로그 `play event: PqUpdatePlayEvent{1} … answered with PrUpdatePlayEvent`. 전 로그(db/user/workmanager/pshop/main/HACK) 03:50 이후 decode failed·length mismatch 0 |
| A6 | 2클라 채팅 | 실기 | 통과 | `native-stage4-chat\multiplayer-verification.json`: 일반 2·귓속말 모두 submitted/received/display true |
| A7 | 2클라 주행(서로 보임) | 실기 | 부분 | d1 에서 서로 PcAddPeer·PrUdpPeerEcho 수신, 양쪽 필드 유지(약 11분). 좌표 일치 검사는 안 돌림 |
| A8 | 레이스 완주 1회 | 실기 | 통과 | d1(`cmd12-15`): 방 생성→시작 5.0s, 체크포인트 20개 PrRaceCheckPoint, a: PcRaceFinishCountDown·PcRaceVictoryInfo(629.0)·PcRaceResult(640.0); b: PcRaceVictoryInfo·PcRaceChooseReward·PcUpdateMoney·PcRaceRankResult·PcRaceResult. 양쪽 detached false |
| A9 | 경매 등록 1회 | 실기 | 통과 | `native-stage4-auc12`: listing 57 result 0, 구매 result 0, 잔액 [1700, 20000], 정산 메일 8800 |
| A10 | 거래 1회 | 실기 | 통과 | `native-stage4-trade1\trade-result.json`: 양쪽 PcTradeOpen 키 1925426697, 금액 970/1030, 6724 가 B 에게 이동, detached false(해시는 하니스 계산) |
| B1 | PqCheckTitle 송신·수신 | 실기 | 통과 | GS 로그 `check title: 2 title(s) sent, network id 42576 character 12579`(로그인 후 약 1.5s); 클라 rx `PqCheckTitle`(d1 a 17.0s, b 21.8s); 연결 유지. 클라이언트의 응답 송신(tx)은 없음(제목 일치 없음 — 창 제목 목록 미설정) |
| C1 | PcPlayEventLog / PrUpdatePlayEvent 수신, DB 행 | 실기 | 통과 | d1 a rx `PcPlayEventLog` 17.1s, `PrUpdatePlayEvent` 18.1s(words[0]=1); `RAY_PlayEventLog` (12579, 1, 1) 생성, 재로그인 후 GS `PcPlayEventLog sent … 1 entry (database)` |
| D1 | 보너스 캡슐 입장 패킷 | 실기 | 통과(1개) | 점수 0 이라 PcUpdateBonusPoint 1개 수신(words[0]=0x100 → 점수 0, active 1; word2 0x4b0 = 간격 1200). 점수 ≠0 일 때의 2번째 패킷은 시험 못 함 |
| D2 | 적립(1200초)·캡슐 열기·`RAY_BonusCapsule` 행 | 실기 | 통과 | 입장 04:29:49 → GS 04:50:00 `bonus: interval over … one point, 1 point(s), 1 earned`; 클라 rx PcUpdateBonusPoint words[0]=0x101(점수 1); DB (12579,1,1,20261125). `PqBonusCapsule{cost 1, inv 100001990, cell 3, item 19985}` → GS `result 0, rain 100000`, rx PcUpdateMoney·PrBonusCapsule(result 0)·PcUpdateBonusPoint, DB 점수 0, 소지금 +100000. 적립이 정확히 1200초 뒤 첫 패킷 때 나옴. 화면 문구 미확인 |
| E1 | 퀘스트 충전 요청 | 실기 | 통과 | `PqQuestAutoCompletePointAdd{a=11204,b=c=인벤토리 인덱스}` → rx PcRemoveInvenItem, PcQuestAutoCompletePoint{kind 1, 5}; DB `RAY_QuestAutoPoint` (12579, 5); GS `charged (item 11204, category 115)`. **어떤 아이템이든 충전됨**(종류 검사 없음 — 구현자가 적은 알려진 구멍). b/c 가 클라이언트 UI 가 보내는 값과 같은지는 미확인(하니스가 둘 다 인덱스로 보냄) |
| E2 | 자동완료 대화 | 실기 | 통과(서버 쪽) | `QqTalkNpcAutoComplete{0, quest 627042}` → GS `dialog sent`, 클라 연결·예외 없음(QrTalkNpcAutoComplete 창 표시는 화면 미확인); 없는 퀘스트 99999999 → `refused`, rx PcQuestAutoCompletePoint{0,5} |
| E3 | QqReward autoComplete=1 이 버려지지 않음 | 실기 | 부분 | 627 본문(+48 u8=1) 송신 → GS `adapt quest_reward: converted 21 -> 20 bytes`(변환됨, 이전 단계는 버림). 진행 중 퀘스트가 없어 보상·점수 −1 경로(`quest state 0 -> 2`)는 못 봄 → 미검증 |
| F1 | 캐시 잔액 조회 = DB | 실기 | 통과 | PqGetCashBalance → PrGetCashBalance 500, DB `RAY_CashBalance` 500, 로그 `daily cash 500 granted`, `RAY_CashLog` GRANT:1 +500 |
| F2 | 캐시 상품 구매(PqBuyStock, 7일 페인트 2991, 500) | 실기 | 통과 | 요청 본문: +20 StockID, +32 인벤토리 idx, 목록 [ItemID, **목적 칸**] 1개(580 처리기 0x6109D0 이 목록 개수·ItemID 일치를 검사, 칸은 두 번째 dword — 처음 칸 0(점유)으로 보내 0x1C0001 거부됨). 올바른 요청: PcBuyCashPending → PcUpdateInventory → PrBuyStock 0 → PrGetCashBalance 0(잔액 통지), DB 잔액 500→0, `RAY_CashLog` −500(stock 2991), 인벤토리 칸 1 에 11204(만료 +7일). GS `completed as RAY…: granted` |
| F3 | 잔액 부족 + 바로 다음 구매 | 실기 | 통과 | 잔액 0 에서 구매 → PrBuyStock 0x10(16), 잔액 불변. 이어 캐시 5000 추가(`RAY_AddCash`) 후 바로 다음 구매 → 정상 처리(잔액 4500, 아이템 2개). 거부(0x1C0001, 0x10) 직후 다음 구매도 매번 처리됨 = 보류 요청이 남지 않음 |
| F4 | 캐시 차 구매 | 실기 | **실패(결함)** | `PqBuyCar{stock 5267(+24 key 5267), name}` → GS `adapt buy_car: converted 45 -> 41`, `granted`, PrBuyCar 0, 차 CarIDX 36410(CarID 802 xtube) 생성. **그러나 `RAY_CashLog` 행 금액 0, 잔액 4500 불변**(가격 4500 이어야 함). 또 새 차 인벤토리 41342 의 기본 장비 3행(칸 24-26, InventoryItemIDX 1272987-89) ItemID = 1153630216(쓰레기; 기존 차 41340 은 ItemID 3). 원인: 서버가 `NW_BuyCashCar` 에 넘긴 @Price 가 0(서버 차 상품표에 가격 없음으로 추정 — 추론)이고, 장비 값은 SQL/서버 인자 매핑 미확인 |
| F5 | 서버 로그 오류 | 실기 | 참고 | `db_0002.log`: 거부된 구매마다 `DB Execute failed … GlobalAccount`(= `dbo.NW_AddCashItemErrorLog` 없음), 서버는 무시하고 계속(연결·다음 구매 정상) |
| F6 | PlayAlone 티켓 상품 26921(크래쉬 타임 Easy, MoneyType 3) | 실기 | 실패(데이터) | PqBuyStock → PrBuyStock 0x20001(상품 없음). 서버 상점표에 없음 |
| G1 | PlayAlone 시작→충돌→종료 | 실기 | **미실시(도달 불가)** | 티켓 20752/20766/20767/20875 가 `GameDefinition.GetItemList` 에 없다(type 39 항목 없음). DB 인벤토리에 20752 를 넣은 캐릭터는 **캐릭터 선택 때 ForcedLogOut ClientTcpCommunicator.cpp(2660)**(user_0001.log 04:27:22 nid 42577; forced-logout-lines.csv 146행 = 0x55C645, 선택 직후 장비 조회 null). A 에게 3개(20752, 20099, 12030)를 넣었을 때 04:11/04:13/04:15 도 같은 증상 → 20752 제거 후 정상(20099·12030 은 정의가 있어 단독 원인 아님; 20752 단독으로 B 에서 재현). 티켓 없이는 DLL 의 PlayAlone 처리기를 실행할 수 없음 |
| H1 | 차량 강화 변경 | 실기 | 부분(서버 통과, **클라이언트 크래시**) | 티켓 20099(캐시 상품 25092, 3600 → 잔액 900 확인) 구매, 현재 차 34079 에 RC_Enchant 레벨 3 행 추가 후 `PqCarUpgradeChange`(본문 없음) → GS `upgrade: … level 3 -> 3 … ticket 20099 deleted; PcGetCarUpgradeInfo sent`, 클라 rx PcRemoveInvenItem, PcGetCarUpgradeInfo(notify 3). DB 값 (5,5,5,5,.5,.5,.5,5) → (19,13,1,3,.014,.052,.012,12), 티켓 소모. **직후 클라이언트 access violation**: `native_client_exception access-violation Raycity.exe 0xea3657 read 0x14c`(함수 0xEA364D 의 `this+83*4`, this==NULL; native-stage4-d5\client-a.ndjson 98.68s). 처리기 0x5B196B(notify 3 → 0xBCDF2E/0xACFDC1 UI 갱신) 경로로 추정. 하니스에서 인벤토리 창을 열지 않은 상태라 UI 객체 부재가 원인일 수 있음 — **구분 못 함(추론)**. 서버 프로세스는 정상 |
| H2 | 강화 되돌리기 | 실기 | 미실시 | 되돌리기권(범주 18 값 10) 상품·아이템을 얻지 못함(12030 은 DB 삽입 가능하나 위 ForcedLogOut 위험으로 보류) |
| I1 | 핵 의심 신고 종류 1·4·6 | 실기 | 통과 | `PqHackSuspect{1,4,6}`(+99) 후 연결 유지; GS `hack suspect: type 1/4/6 report 1 of this connection … recorded, session goes on`; user_0001.log `[Hack]` 1건 |
| I2 | 룬 제거 | 실기 | 미실시 | 룬 아이템·소켓 재료 없음 |
| J1 | 셧다운 | 실기 | 미실시 | 시각 의존. 출생년 판정 로그 없음(로그인 거절 때만 기록) |
| J2 | 매치 환불 | 실기 | 미실시 | 매치 신청 경로 미구성 |
| K1 | 일반 레이스 완주 뒤 race_exp·경험치 | 실기 | 미확정 | RA 로그 `race_exp: race #1, 1 entries, 0 with experience`; CharacterExp 12579/12585 모두 0 불변, 레벨 1. 하니스 레이스는 A 만 GoalIn 을 흉내냄(B 는 미완주, `race_result: character=12585 rank=65535`) — 경험치 규칙이 실제 완주 데이터에서 도는지 판정 불가 |
| K2 | 체크포인트 SP | 실기 | 통과 | RA `room_sp: #1..#5 character 12579 first through lap 0 checkpoint N: PcRoomIncreaseSp 10`; 클라 rx PcRoomIncreaseSp [10] |
| K3 | 매치·보상 선택 창 | 실기 | 미실시 | 매치 참가 경로 없음 |
| K4 | 보상 선택 꺼진 방(방+470==0) | 실기 | 미실시 | 하니스 방 만들기에 그 옵션 없음 |
| L1 | MqAccept(accept=1) → MrAccept | 실기 | 통과 | 클라이언트가 자동 송신하는 MqAccept 의 거절 바이트를 클라 쪽 Frida 로 1 로 바꿈(`mqaccept_forced_1`). GS `MqAccept converted 21 -> 17 bytes (mission 9, accept 1)`, `MrAccept written in the 627 field order`; 클라 rx MrAccept, McTeamChanged, MrMakeMission, MrTalkNpc, 예외 0 |
| L2 | McObjectiveSuccess → MrSuccess | 실기 | 미실시 | 미션 1("위기의 아가씨")은 주행으로 목표 달성 — 패킷 주입으로 못 만듦 |
| L3 | QqTalkNpc → QrTalkNpc | 실기 | 미실시 | NPC 5m 이내 위치 고정을 하지 않음 |


## 하니스·시험 사고 기록
- DB 로 만든 `RAY_BonusCapsule` 점수 3 은 무시됨: GS 로그 `bonus: entry … 0 point(s) … (memory)` — 같은 프로세스가 이미 메모리에 값을 가진 캐릭터는 DB 를 다시 읽지 않는다(재기동 전까지 DB 직접 수정이 반영되지 않음. 설계상 문제인지는 판단 보류).
- 두 번째 이후 로그인에서 `ForcedLogOut(2660)` 이 보이는 경우는 (a) 위 20752 원인 (b) 이전 하니스 세션을 강제 종료한 뒤 같은 계정 재로그인 시 옛 세션 정리로 추정되는 1건(04:11:19, 이어서 로그인 성공까지 약 70초 지연). 이 둘을 구분해 기록: 원인 확정은 20752 건(B 에서 단독 재현)만.
- d6 의 `cmd04.py`(B 클라 추가 로그인)는 실행이 멈춰(원인 불명) 드라이버·클라이언트를 내가 종료함. DB 는 B 쪽 변경 전 상태.
- NWTID 에 끝 NUL 이 붙어 저장됨(`RAY_CashLog.NWTID` = 'RAY795547001005\x00'); XE 캡처 문장이 NWTID 에서 잘림(같은 이유).

## 남긴 DB 행·변경 (삭제하지 않음, 복원 여부 표기)
- 소지금: 12579·12585·12669 모두 0 으로 복원 확인(시험 중 1,000,000 으로 올림, 보너스 캡슐로 +100000 은 복원에 포함).
- `RAY_CashBalance` (42576, 4500 ...), `RAY_CashLog` GRANT:1 +500, 구매 −500(2991) ×2, GRANT:3 +5000(내가 `RAY_AddCash` 로 추가), 차 구매 0 행, 3600(25092) 행. 잔액은 시험 뒤 원래 값(행 없음)으로 되돌리지 않음.
- `RAY_PlayEventLog` (12579, 1, N), `RAY_QuestAutoPoint` (12579, 5), `RAY_BonusCapsule` (12579, 3, 0, 20261125)(내가 넣은 행; DLL 이 안 읽음).
- 12579 인벤토리: 11204 ×1(칸 2, 만료 2026-12-02; 칸 1 은 충전으로 소모), 새 차 CarIDX 36410(CarID 802, 이름 'cashcar1\0', 장비 3행 쓰레기 ItemID), 인벤토리 41342. 20099 는 강화 변경으로 소모. 차 34079 `RC_Enchant` 행(레벨 3, 변경 후 값)은 내가 넣음.
- 경매: 시험이 자체 정리, 경매 번호 57 소비. 거래: RC_Trade 2행 + `RC627_TradeDone`. 레이스: `RC627_RacerResult` 행 추가.
- 20752(B 인벤토리 1272997)는 삭제함. A 에 넣었던 20752/20099/12030(1272990-92)는 삭제함.
- XE 세션 `v3rpc` 는 `xe5.py stop` 으로 제거.

## 정리 상태
- `native-stage4-live-1\stop` 로 서버 7종 종료, tasklist 에 서버·클라이언트·python 0. 내가 띄운 것만 종료(d7 드라이버·클라이언트 2개, d6 드라이버·클라이언트는 강제 종료). 이전부터 있던 LocalDB sqlservr 는 건드리지 않음. 새 dmp 0, DLL 해시 배치본 그대로, rc627.ini 없음, native627\src·JS·SQL·EXE 수정 없음.
- 캐시 잔액 `RAY_CashBalance` (42576, 900) 남아 있음(원래 행 없음).

## 호출자에게 (우선순위)
1. 캐시 차 구매가 0 캐시로 지급됨 + 새 차 기본 장비 ItemID 쓰레기(F4): `NW_BuyCashCar` 의 @Price·장비 인자 매핑, 서버 차 상품표 가격.
2. PcGetCarUpgradeInfo notify 3 수신 직후 클라이언트 크래시(H1): 실제 UI(인벤토리 창 열림) 상태에서 재시험 필요 — 하니스 한계인지 DLL 패킷 결함인지 미확정.
3. PlayAlone: 티켓 아이템(type 39, 20752 등)이 GetItemList 에 없고 서버가 그 아이템이 든 캐릭터를 로그인시키지 못함(ForcedLogOut 2660). 아이템 정의 추가 또는 DLL 쪽 대응 필요. 상점 26921 도 서버에 없음.
4. 캐시 상점 구매 요청 본문의 목록 둘째 dword 가 목적 칸(F2) — 클라이언트 UI 가 같은 값을 보내는지 확인 필요. 퀘스트 충전은 아이템 종류 검사 없음.
5. K1 경험치, L2/L3, H2, I2, J, 매치, 보상 선택 없는 방은 미실시(사유는 표).
