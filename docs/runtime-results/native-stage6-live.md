# native627 6차 실기 검증 (2026-11-25 06:31-07:40)

판정: **레이스 정상 완주(B)는 통과**(양 클라 골인 인정, PrRaceGoalIn, 경험치, 보상 선택 화면). 그러나 **레벨이 오르는 모든 경로(레이스 경험치, 퀘스트 보상 직후 재적재)에서 GS 가 ForcedLogOut** 한다(3회 재현 + 대조 실험으로 원인 확정: DB 에 차고 유형 10 인벤토리 행이 없다). 캐시 선물은 KR 전용 상품(전체의 약 2/3)에서 실패(SQL `GiftItem` 의 상품 검사). 상품 26921 구매 실패(원인 미확정). 나머지(기동·회귀·TA/MA/CA 패치본·경매·거래·개인 상점·되돌리기·싱글플레이·48칸 로그인)는 통과. 미실시 항목은 표에 이유를 적었다.

표기: 실기 확인 = 직접 서버 7종과 627 클라이언트를 띄움. 화면 = 클라이언트 안 D3D9 백버퍼 덤프(`verify-20261125\shots\s6-*.png`). 서버 프로세스에 Frida 0. 클라이언트 쪽 Frida 만 사용(포커스 스푸핑 포함).

## 시험 조건
- 배치: `WORK\server` 의 DLL/EXE 해시가 `native627\dist\pinned-0.8.0\` 와 일치(GS `45e987c7…`, AA `0a799a09…`, RA `4ff0bef0…`, TA `45d0a67c…`/EXE `5e5cd6f6…`, MA `2d55db39…`/`b329e8c0…`, CA `bb802f0e…`/`9c5024e2…`, CS 원본 `108d5075…`). `rc627.ini` 없음. `channel.xml` 은 채널 3 이 든 파일 그대로(변경 안 함).
- 서버 세트 1개: `native-stage6-live-1`(06:32:36 기동, 07:40 종료). 첫 기동 시도(06:31:22)는 LocalDB 인스턴스 `RC627H231127` 가 **중지 상태**여서 SQL 중계가 `WinError 2` 로 실패(`GameServer did not emit its first packet`)했다. 환경 문제이며 결함이 아니다. `sqllocaldb start RC627H231127` 로 내가 시작하고 `setpipe.py` 로 `sql-pipe.txt` 를 새 파이프(`LOCALDB#C590DF11`)로 바꿨다(이전 값은 `verify-20261125\sql-pipe.txt.before-s6`). 첫 시도의 폴더·프로세스는 정리됨.
- 하니스(모두 `verify-20261125\`): `nf.py`(서버 기동), `d4.py`·**새 `d5.py`**(`D5_A=nativetest1` 로 a 계정 교체)·**새 `d6.py`**(d5 + 빈 `vec` 를 0/0/0 으로 씀), `s6cmds\*.py`(명령 파일), `s6q.py`·`s6add.py`·`s6items.py`·`s6it2.py`·`s6stock.py`(DB 조회·아이템 추가), `s6newchar.py`, 기존 `nrun.py`·`trade3.py`·`auction-live.py`·`cap5_lib.py`·`ui5_lib.py`.

## 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A1 | 7종 기동, 패치 수, 실패 0, 새 dmp 0 | 실기 | 통과 | GS `0.8.0-stage7 ready: 101 patches`, AA 0.4.0 `11`, RA 0.3.0 `23`, TA 0.1.0 `11`, MA 0.1.0 `8`, CA 0.1.0 `7`(`server\*\log\rc627_*.log` 06:32:36), `FAIL` 줄 0. `.dmp` 8 → 8(`dmp-before6.txt` 와 동일). GS 로그 `item_kind_dispatch: … 0 of the 77 kinds … still unhandled`. GS 0xC0000409 종료 없음. `Unhandled item` 0 |
| A2 | TA·MA·CA 패치본이 CS hello 를 통과하고 연결 유지 | 실기 | 통과 | CS 2081 에 CA/AA/MA/TA/RA 5연결 ESTABLISHED(netstat), 클라 rx `PrLoginAgent` 5개씩(`native-stage6-d1\cmd01.out`). 서버 기동(06:32)부터 종료(07:40)까지 약 68분 유지, 프로세스 종료 없음 |
| A3 | 로그인 2계정 + `nativetest1`, 필드 | 실기+화면 | 통과 | `ready 40.7`(d1), `adapt login` 06:34:51/06:35:13, 화면 `s6-field-a.png`·`s6-field-b.png`·`s6-nativetest1-field.png` |
| A4 | 필드 5분 | 실기 | 통과 | d1 클라 06:34:53 입장 → 06:40:04 확인 `detached false`(cmd04b), 이후 여러 세션 모두 5분 이상(d8 07:12-07:19). `decode failed`/`length mismatch` 새 줄 0(02:3x 의 옛 3줄뿐) |
| A5 | 채팅(일반·귓속말, CA/MA 경유) | 실기 | 통과 | `native-stage6-chat\multiplayer-verification.json`: 4항목 모두 submitted/received/display true(예 `[Rc627Compat]님의 귓속말:…`) |
| A6 | 친구 목록 | 실기 | 부분 | 로그인 때 MA 가 보내는 `PcFriendFirst` 수신(양 클라, `cmd01.out` rx 목록). 클라이언트가 `PqAddFriend` 등을 MA 로 보내는 경로는 하니스에 없어 미실시 |
| A7 | 교통 차량(TA) 수신 | 실기 | 통과 | 클라이언트 안 읽기 훅 카운터(`GopAICarMove` 0x4779D5, `GopDelObject` 0x477CCC): b 클라 06:40 에 `move 269 / del 80`, a 클라 `244 / 63`(`native-stage6-d1\cmd04b.out`). 화면에서 차량은 못 봄(`s6-e-b-field.png` 우하단 검은 차량 1대는 보임) |
| A8 | 경매 1회 | 실기 | 통과 | `native-stage6-auc\auction-live-result.json`: 등록 listing 60 result 0, 구매 result 0, 잔액 [1700, 20000] |
| A9 | 거래 1회 | 실기 | 통과 | `native-stage6-trade\trade-result.json`: 금액 970/1030, 6724 가 12585 로 이동, PcTradeClose, detached [false,false] |
| A10 | 보너스 캡슐 창·럭키 스팟 수신 | 실기+화면 | 통과 | 화면 `s6-bonus-capsule-dialog.png`("캡슐 점수 : 0", 실버/골드 그림·이름). 클라 아이템 정의 19984 "골드캡슐"·19985 "실버캡슐"(`cmd04.out`). `PcAddLuckySpot` 양 클라 1회씩 수신. 캡슐 열기·럭키 스팟 먹기·럭키레인은 이번에 다시 하지 않음 |
| A11 | 캐릭터 생성 1회(48슬롯 후 0–41 생성) | 실기+DB | 통과 | `s6newchar.py`: nativetest1 에 PqNewCharacter(칸 0 만) → GS `adapt new_character: converted 244 -> 220 bytes` 07:26:28, 클라 rx `PrNewCharacter`, DB 새 캐릭터 12687 `NatTest2`(차량 36417, 인벤토리 41355/41356). **새 캐릭터에도 유형 10 인벤토리 행은 없다(F1)** |
| A12 | 관리자 권한에서 OS 시각 불변 | – | **미실시** | 이 세션은 관리자가 아니다(`net session` 거부). 비관리자에서는 `SetSystemTime` 이 어차피 실패하므로 시험이 무의미. 참고: 시작 21:31:21Z → 종료 22:38:42Z 로 실제 경과(67분)와 같음 |
| B1 | 올바른 주입 완주: 골인 인정 | 실기 | 통과 | 방장 `laps_request [4]`(d3 이후 이벤트) = N, 랩 0..4 × cp 1..5 + 랩 전환 시 (lap,0) 먼저, 29회/클라. RA `rc627_ra.log` 06:42:49 `goal_in: #1 character 12579 accepted (goal lap 5; last checkpoint was lap 4 checkpoint 5)`, 06:42:50 `#2 … accepted`, 06:48:01/02 `#3/#4 accepted`, 07:29/07:37 동일. `race_0001.log` 에 새 `Checkpoint mismatched` 없음(06:37 의 의도된 틀린 시험 2줄뿐). 양 클라 rx `PrRaceGoalIn`{cid, 기록, 순위 1/2}(`native-stage6-d2\cmd01.out`) |
| B2 | 틀린 주입(랩 N 생략) 진단 | 실기 | 통과 | 06:37:50 `goal_in: REFUSED #1 character 12579: the goal is lap 5 and needs an accepted checkpoint of lap 4 first, the last accepted one is lap 0 checkpoint 5` 와 `race_0001.log` 06:37:50 `Checkpoint mismatched … cur:-1` 이 같은 시각(`native-stage6-d1\cmd05.out`). 이때 `race_exp: race #1, 0 entries (0 finished)` |
| B3 | race_exp, 경험치·레인 | 실기+DB | 통과(레인 제외) | `race_exp: race #2, 2 entries (2 finished), 2 with experience`(06:42:50). 클라 rx `PcUpdateExp`, DB `CharacterExp` 12579 0→636, 12585 0→624(레벨 6), 차량 경험치 +424/+416(`PcUpdateCarExp`, 화면 `s6-race3-after-a.png` "Car Level Up!! 레이서 경험치 +636, 차량 경험치 +424"). 레인(소지금)은 변하지 않음: `PcUpdateMoney` 첫 값 0, DB 0 (채널 0 의 `moneyPerKm` 때문인지 미확인) |
| B4 | 결과 화면·보상 선택 | 화면 | 통과(선택 켜진 방) | `s6-race3-result-a1.png`: "보상선택!! 4초" 상자 3개; `s6-race3-after-a.png` 로비 복귀 후 경험치 문구. 로그 순서 PrRaceGoalIn → PcRaceFinishCountDown → PcRaceVictoryInfo → PcRaceChooseReward → PcUpdateMoney → PcUpdateExp → PcRaceRankResult → PcRaceResult(양쪽). 선택 꺼진 방은 방 생성 함수 인자를 몰라 **미실시** |
| B5 | **레벨업이 걸리는 완주 후 세션** | 실기 | **실패** | 아래 F1. 레벨 1→6 이 되는 완주 3회(d2 06:42:58, d12 07:29:01, d13 07:37:13 의 12585) 모두 직후 `ForcedLogOut`. 레벨 50(상한)에서는 같은 완주가 문제없음(d3) |
| C1 | 차량 선물(캐시) | 실기+DB | **부분: KR 전용 상품 실패** | 상품 5267: `PrGiftCar 2`, DB 변화 0(`native-stage6-d4\cmd01.out` G1). 상품 2940(580 상품표에도 있는 캐시 차): `PrGiftCar 0`, 캐시 -5900(`RAY_CashLog` 49), `RC627_StockGift` 74, `PcGiftPending` 없음, 잔액 통지 PrGetCashBalance(G1b, `cmd02.out`). 원인 F2 |
| C2 | 아이템 선물(캐시) | 실기+DB | **부분: KR 전용 상품 실패** | 상품 25092: `PrGiftStock 2`, DB 0. 상품 2737: `PrGiftStock 0`, -4500(로그 50, 51), 선물 행 75·76. 잔액 부족: `PrGiftStock 6`, 바로 다음 선물 정상(G5b/G6b) |
| C3 | 아이템 선물(게임머니) | 실기+DB | 통과 | 상품 1404: rx `PcGiftPending`(대상 12585 = 0x3129) → `PcGiftConfirm{12585}` 직접 송신 → `PrGiftStock 0`, `PcUpdateMoney` 99,994,000(1억-6000), 선물 행 72 |
| C4 | 없는 상품 선물 | 실기 | 통과 | `PqGiftStock{99999999}` → `PrGiftStock 2`, GS 로그 `no product with stock id 99999999`, 서버 생존 |
| C5 | 개인 상점 구매(올바른 필드 배치) | 실기+DB | 통과 | `[u32@20 판매자, u8@24 칸, u32@28 ItemID, u32@32 수량 1, u32@36 단가 500, u8@40 구매자 칸, u32@44 버전 2]` → `PrBuyPersonalShopItem 0`, `PcUpdateMoney` 1500(2000-500), 아이템 6724 가 12585 칸 1 로 이동, 판매자 `RC627_Mail` 66 `개인상점 판매대금` AttachMoney 500, `RC627_PersonalShopRefusal` 새 행 0(`native-stage6-d5\cmd01.out`). 주의: **구매자 소지금은 로그인 전에 DB 에 넣어야 한다**(GS 가 메모리에 캐시; 로그인 뒤 DB 를 바꾸면 결과 109 = 금액 부족, 거절 행 없음 — 내 첫 시도가 이렇게 실패함, d4 `cmd03/04`). 클라이언트 UI 구매 버튼 경로가 같은 배치를 쓰는지는 **미확인**(송신 함수 `0xBC4C92` 의 인자 출처를 읽지 못함) |
| C6 | 퀘스트 보상 크래시(추정) 확정/기각 | 실기 | 추정을 지지(직접 재현은 안 함) | 빈 벡터를 0/0/0 으로 쓰는 `d6.py` 로 5차와 같은 `QqReward{12001,…,[], auto 0}` 송신: rx `QrReward`{result 2}, 클라이언트 **5분 43초 생존**(d8 07:13:21 → 07:19:04, `cmd05.out`). 5차의 non-null 형태를 다시 보내 크래시를 재현하지는 않았다 |
| C7 | 퀘스트 한 바퀴(수락→목표→보상) | 실기+DB | 부분 통과 | 수락은 5차 상태(12001, 상태 1). 목표는 NPC 주행 없이 **자동완료 경로**로: `QqTalkNpcAutoComplete{7,12001}` → `QrTalkNpcAutoComplete`; `QqReward{12001, +24 0, +28 -1, +32 100001990, vec [6], +36… auto 1}` → GS `quest auto: … quest state 0 -> 2: rewarded, one point taken` 07:13:56, rx `QrReward` result 0, DB 상태 2, 점수 5→4, 아이템 3125 가 칸 6 에 생김, `PcUpdateCarExp` 차량 레벨 11→12, `PcUpdateSkillPoint`, `PcUpdateInventory`. 보상 행 유형 1(300)은 소지금·경험치에 반영 안 보임(레벨 50 상한이라 경험치 무변, 소지금 0→0 — 표본 정의의 "유형 1 = 레인"이 서버의 유형 번호와 다를 수 있음, 미확인). NPC 근접·QqTalkNpc 경로는 **미실시** |
| C8 | QqReward 필드 의미(하니스 오류 판정) | 실기+정적 | 확인 | `+32` 를 0 으로 보내면 GS 가 `GetInventoryItem(12579, 0)` → `DbSpGetInventoryItem Error - characterId[12579], CarInventoryIDX[0]` → ForcedLogOut(`ClientTcpCommunicator.cpp(5047)`, 07:02:11, 07:04:00). `+32 = 100001990`(차고 인벤토리)이면 정상. 정적 확인(re-analyst 보고, 내가 주소는 다시 안 봄): +24 다음 퀘스트, +28 선택 보상(-1 없음), +32 인벤토리 IDX, +36 빈 칸 번호 목록(유형 4·9 보상마다 1개) — **빈 vec 로 보내면 아이템 보상 퀘스트는 `QrReward{2}`** (07:13:28). 서버 결함 아님, 하니스 값 |
| C9 | 미션 수락→목표→MrSuccess | 실기 | 부분 | `MqTalkNpc` → `McTeamChanged`·`MrTalkNpc`·`MrMakeMission`, `--mission` 으로 클라이언트 `MqAccept` 를 1 로 바꿔 `MrAccept`(미션 10, GS `MqAccept converted 21 -> 17 bytes (mission 10, accept 1)`, `native-stage6-d9\cmd02.out`). `MqStart`·`MqSuccess{시간,500,0}` 주입은 무응답(목표 달성은 주행·거리 검증, 패킷 주입으로 못 만듦). **MrSuccess 미검증** |
| C10 | 강화 되돌리기 | 실기+화면+DB | 통과 | 티켓은 정의 범주 18·`GetItemList` 9열(`unknow6`=클라 정의 +24) 값 10 인 **20079 `차량강화 초기화권(사용안함)`** 하나뿐(12030 등은 MaxStackCnt 가 10 일 뿐 값이 달라 GS 가 `no ticket (category 18, value 10)` 로 무시, 07:14:18). 20079 를 차고에 넣고 로그인 → 다이얼로그 `0xACFDC1(win,1)` → `PqUndoCarUpgrade`: GS `level 3 -> 2, red 9 max 7 torque 5 … ticket 20079 deleted; PcGetCarUpgradeInfo sent`(07:20:27), rx `PcRemoveInvenItem`·`PcGetCarUpgradeInfo`(notify 2), 클라 예외 0, DB `RC_Enchant` 34079 (18,14,1,3,.01,.055,.012,11) → (9,7,0,1,.006,0,.006,5)(시험 뒤 원래 값으로 복원), 화면 `s6-undo-result.png` "차량강화 단계를 초기화 하였습니다" |
| D1 | 20752 보유 캐릭터 로그인 | 실기+화면 | 통과 | nativetest1(12669)에 20752 + 6부품 추가 후 로그인: ForcedLogOut 2660 없음(`user_0001.log` 에 해당 시각 줄 없음), 클라 정의 20752 = "크래쉬 타임 Easy"(w22=39, 아이콘 401136; `native-stage6-d1\cmd04.out`), 화면 `s6-nativetest1-field.png` |
| D2 | 싱글플레이 시작·집계·종료 | 실기+DB | 통과 | GS `playalone: PqPlayAloneStart{ctx 0, item index 1273049} character 12669: started (item 20752, category 39, group 1)` 07:22:50, 티켓 소모(`PcRemoveInvenItem`), `PrPlayAloneStart 0`, `PqHitPlayAloneBoss` 1회 집계(total 8000, `PrHitPlayAloneBoss`), 종료 07:23:06 `finished: 1 hit(s), 8000 rain, 100 / 50 experience`, rx `PcUpdateMoney`·`PcUpdateExp`·`PcUpdateCarExp`·`PcPlayAloneFinish`, DB 소지금 +8000. 2·3번째 hit 은 인증 불일치(내 하니스의 토큰 이어받기 탓, 서버 로그 `authentication does not match the token`) |
| D3 | 캐시 상품 26921 구매 | 실기 | **실패** | `PqBuyStock{26921,…,vec[(20752,칸0)]}` → `PrBuyStock 0x160001`(07:23, 07:24). 조건: 캐시 100000(`RAY_CashBalance` 42578), 소지금 1억, 마일리지 100000(**로그인 전에 설정**). 같은 세션에서 25092(캐시 상품) 구매는 정상(`PcBuyCashPending`→`PrBuyStock 0`, 캐시 100000→96400, 20099 칸 0). 26921 = `MoneyType 3`, `ReleaseType 2`, `ShopCode 10001`, `BasePrice 7500`(`RC627_StockPurchasable`). 0x16 의 의미·MoneyType 3 처리 경로는 못 읽음 |
| E1 | 칸 42–47 부품 로그인 로드·능력치 재계산 | 실기 | 통과(DB 직접 장착) | `PqMoveInventoryItem` 의 요청 배치를 알 수 없어(CSV 상 12바이트 항목 구조체 가정뿐) **요청 대신 DB 에 직접** 차 36408 의 장비 인벤토리 41337 칸 42–47 에 19204/19798/6353/20247/20750/20508 을 넣고 로그인: GS `slot48: car abilities recalculated with 6 part(s) in the cells 42..47 (ids 19204 19798 6353 20247 20750 20508)` 07:22:08, **재로그인 07:24:22 에도 동일**, ForcedLogOut 없음, 클라 예외 0 |
| E2 | `PrMoveInventoryItem` 결과·`PcUpdateInventory`·해제 | – | **미실시** | 위 이유(요청 배치 미확정) |
| E3 | 두 번째 클라에서 표시 | 실기+화면 | 부분 | b 클라(`한글레이서`)가 a 클라(`NatTest1`)를 `PcAddPeer`·`PcUserSubInfo` 로 받고 미니맵에 표시(`s6-e-b-field.png`), 클라 예외·디코드 오류 0, 두 클라 연결 유지. 부품이 차량에 그려지는지는 못 봄 |
| E4 | AA: 칸 42–47 장착 차량의 경매/모터쇼 등록 후 AA 수신 지속 | – | **미실시** | 모터쇼·차량 경매 요청의 배치를 구하지 못함(하니스 없음). AA 는 시험 내내 살아 있었고(경매 1회 통과) 칸 42–47 차량 패킷은 보내 보지 않음 |
| F1 | MA 치트 차단 `cheat_block` | – | 미실시 | 클라이언트 → MA 로 `PqCheatCode` 를 보내는 하니스 경로 없음 |
| F2 | 룬 제거, 매치 참가(보상 선택 패킷) | – | 미실시 | 재료·방 시나리오 준비 안 함 |

## 새 결함 (우선순위 순)

### F1. 레벨업 → ForcedLogOut (심각; 모든 완주·퀘스트 보상 뒤 세션 종료)
- 재현: 레벨 1 캐릭터로 정상 완주(B1 절차) → 약 9초 뒤 보상 지급·`PcUpdateExp`(레벨 6) 직후 양쪽 ForcedLogOut. 3회(06:42:58 d2, 07:29:01 d12 — 둘 다 PqSelectCar 를 먼저 보낸 뒤에도 —, 07:37:13 d13 의 12585).
- 로그: `user_0001.log` `[ForcedLogOut] UserInfo.cpp(937) … cid=12579`, `db_0002.log` `EXECUTE {rpc dbo.SetMaxInventorySize} @RETURN_VALUE 0 1 6` 과 `EXECUTE {rpc dbo.GetInventoryItem} @RETURN_VALUE 12579 0 …`(둘 다 `Execute failed 0x80040E14`), `workmanager_0001.log` `SetMaxInventorySize Execution Failed - characterId[12579]`. GS 가 `@CarInventoryIDX = UserInfo+24 = 0` 으로 부른다.
- **원인(실기 확인 + 정적 확인)**: `UserInfo+24` 는 로그인 때 `GetCarInventoryList(캐릭터, GarageIDX)` 결과 중 **유형 10** 행의 IDX 를 받는 칸(re-analyst 정적 확인: GS `0x532240` 의 유형→칸 표, 레벨업 경로 `0x532B70`·`0x5333F0` 은 0 검사 없이 `0x534400`·`0x530F80` 호출). 설치된 DB 는 12579 의 차고에 유형 2·3·13 만 돌려주고 **유형 10 이 없다**(내가 직접 `GetCarInventoryList 12579, 100001990` 실행: (100001990,2),(100001991,3),(41334,13)). **대조 실험(실기)**: `RC_CarInventoryList` 에 12579 용 유형 10 행(IDX 41357)을 임시로 넣고 같은 레벨 1→6 완주를 하자, 12579 는 `SetMaxInventorySize(41357,1,6)` 호출 뒤에도 **끊기지 않았고** 행이 없는 12585 만 07:37:13 ForcedLogOut(d13 `cmd02.out`: a 는 159초까지 수신 계속, b 는 `PcFirstAccept` 로 로그인 화면 복귀). 그 행은 시험 뒤 삭제했다.
- 2차 결함: `SetMaxInventorySize` 는 `WHERE GarageIDX=@CarInventoryIDX` 라서 유형 10 IDX(41357)를 받으면 THROW 50652 로 실패한다(대조 실험 로그의 `@RETURN_VALUE 41357 1 6` 실패 줄). 크기가 `min(레벨,30)` 으로 불리는데 현재 프로시저는 이미 칸이 있으면 줄이지 않는다는 점은 이번에 다루지 않음. 새 캐릭터(NatTest2 12687)도 유형 10 행이 없다 → 모든 캐릭터가 첫 레벨업에서 끊긴다.
- 부작용(관찰): 레벨업마다 캐시 보너스가 붙는다(`RAY_CashLog` 53 `+2000` = 레벨 2..6 의 ×100 합). 의도된 규칙이면 정상.

### F2. 캐시 선물이 KR 전용 상품에서 실패 (SQL)
- `GiftItem`(설치본)이 `GameDefinition.dbo.RC_GetStockList`(580 상품표, 12,303행)에 StockID 가 있는지 검사하는데, KR 상품은 `RC627_StockPurchasable`(7,242행; 그중 **4,885개가 RC_GetStockList 에 없음**)에 있다. `NW_GiftCashItem` 이 Result 1 → 서버가 `PrGiftCar/PrGiftStock 2`.
- 재현(롤백 트랜잭션): `exec NW_GiftCashItem 12585,50,12579,N'x',12345,N'RAYTEST000000001',1,95500,25092,3600,'2026-11-25 07:00',@r out` → `@r = 1`; 같은 호출에 상품 1404 → `0`. 5267(차), 25092(아이템) 실패, 2940(차)·2737(아이템) 성공.
- DLL(`cash_gift`)은 정상: 성공 경로에서 PcGiftPending 없이 즉시 지급, 잔액 부족 6, 보류 안 남음.

### F3. 상품 26921 구매 거절 (원인 미확정)
- D3 참조. 캐시·소지금·마일리지를 충분히 줘도 `PrBuyStock 0x160001`. 25092 는 성공하므로 캐시 경로는 정상. 26921 은 `MoneyType 3`·`ReleaseType 2`(다른 상품은 1). 5차 SQL 보고서(4차 설치 절)는 "상점에 보이고 구매가 성공하는지" 를 확인 지점으로 두었다.

### 관찰(결함 확정 아님)
- 클라이언트 화면 좌상단 레벨 아이콘이 레벨 50 캐릭터에서 **45** 로 보인다(`s6-race3-after-a.png`, `s6-undo-result.png`). `PcUpdateExp` 의 레벨 값은 0x32(50). 클라이언트 표시 규칙(아이콘 단계 등)일 수 있으나 확인 못 함.
- 첫 번째 완주 주입(06:37)은 `laps_request` 이벤트를 읽기 전에 시작해 N=0 으로 갔고, 그 덕에 B2(진단 훅) 시험이 되었다. 이후 N=4 는 이벤트(`laps_request [4]`)에서 읽었다. `setTrack` 직접 호출에서도 서버의 방 +433 값은 같다(RA 로그 `goal lap 5`).
- `PcUpdateMoney` 첫 값(소지금)은 레이스 뒤에도 0 이다. 완주 보상 레인이 0 인 이유는 미확인(`channel.xml` 의 `moneyPerKm` 또는 보상 규칙).

## 실행한 명령 (Git Bash, `. verify-20261125\env3.sh`, 작업 폴더 `WORK`)
```
sqllocaldb start RC627H231127 ; python verify-20261125\setpipe.py LOCALDB#C590DF11
python verify-20261125\nf.py native-stage6-live-1 --with-sql-relay --keep-server
python verify-20261125\d4.py native-stage6-live-1 native-stage6-d1 --race-scn      # A, 틀린 완주(N=0)
python verify-20261125\d4.py … native-stage6-d2 --race-scn   (cmd01 = s6cmds\race2.py, N=4)  # B, 레벨업 kick
python verify-20261125\d4.py … native-stage6-d3 --race-scn   (cmd01 = s6cmds\race3.py)         # B, 레벨 50, 화면
python verify-20261125\nrun.py --mod verify-live-multiplayer native-stage6-live-1 native-stage6-chat --chat
AUC=12,10000,300,1200 python verify-20261125\nrun.py verify-20261124\auction-live.py native-stage6-live-1 native-stage6-auc
python verify-20261125\trade3.py native-stage6-live-1 native-stage6-trade
python verify-20261125\d5.py … native-stage6-d4 --race-scn   (cmd01/02 = 선물, cmd03/04 = 상점 시도)
python verify-20261125\d4.py … native-stage6-d5 --race-scn   (cmd01 = s6cmds\shop2.py)         # 상점 구매 통과
python verify-20261125\d6.py … native-stage6-d6/d7/d8        (퀘스트 시도; d8 cmd01/02 통과)
python verify-20261125\d6.py … native-stage6-d9 --race-scn --mission  (cmd01 되돌리기, cmd02 미션)
D5_A=nativetest1 python verify-20261125\d6.py … native-stage6-d10 --one --race-scn            # 싱글플레이
D5_A=nativetest1 python verify-20261125\d6.py … native-stage6-d11 --race-scn                  # 26921, 48칸
python verify-20261125\s6newchar.py native-stage6-live-1 native-stage6-newchar
python verify-20261125\d6.py … native-stage6-d12 / d13 --race-scn                               # F1 재현·대조
touch native-stage6-live-1\stop   # 서버 종료
```
d4 계열의 명령 파일은 각 `native-stage6-dN\cmdNN.py`(출력 `cmdNN.out`), 재사용 사본은 `verify-20261125\s6cmds\`.

## 화면 캡처 (`verify-20261125\shots\`)
`s6-field-a.png`, `s6-field-b.png`, `s6-nativetest1-field.png`, `s6-bonus-capsule-dialog.png`, `s6-race3-result-a0..a3.png`·`b0..b3.png`(보상 선택 4초), `s6-race3-after-a.png`·`-b.png`(로비 + 경험치 문구), `s6-race2-*`·`s6-race4-*`·`s6-race5-*`(레벨업 세션: 결과 시점 캡처는 이미 로그인 화면), `s6-undo-dialog.png`, `s6-undo-result.png`, `s6-e-a-field.png`, `s6-e-b-field.png`. (`s6-race-result-*` 는 06:37 의 틀린 주입 뒤: 로그인 화면.)

## 남긴 DB 행·변경 (모두 LocalDB `RC627H231127`)
복원한 것: 12579·12585 소지금 0·레벨 1·경험치 0(시작 값 12579/12585 모두 0/1/0), 12669 소지금 0·경험치 0·마일리지 0, `RAY_CashBalance` 42576 = 900, 12579 의 `RC_Enchant` 34079 = 원래 값(되돌리기 시험 뒤), 대조 실험용 `RC_CarInventoryList` 41357 삭제, `RAY_CashBalance` 42578 행(내가 넣음) 삭제.
남은 것:
- `RC627_StockGift` 72(상품 1404, 받는 사람 12585), 74(2940), 75·76(2737), 모두 보낸 사람 12579 — 미수령 선물.
- `RAY_CashLog` 49(-5900, 2940), 50·51(-4500, 2737), 52(-3600, 계정 42578 의 25092), 53(+2000 레벨업 보너스). 로그 행은 지우지 않았다. 계정 42576 의 `RAY_CashBalance` 는 900 으로 되돌림.
- 12579: 퀘스트 `RC627_QuestLog` 34(12001) 상태 1 → **2**(보상 수령), `RAY_QuestAutoPoint` 5 → **4**, 인벤토리 새 행 1273045(12030 칸 5), 1273047(3125 칸 6; 퀘스트 보상). 12030 은 내가 넣은 시험 아이템. `RC_CharacterInfo` 차량 경험치·차량 레벨(34079: 레벨 8→12 정도, `CarLevel`/`CarExp`)은 되돌리지 않음.
- 12669(NatTest1): 장비 인벤토리 41337 칸 42–47 에 19204/19798/6353/20247/20750/20508(행 1273050–1273055), 차고 칸 0 에 20099(1273056, 25092 구매분), 20752 는 싱글플레이로 소모. 경험치 0 복원. `RAY_CashLog` 52.
- 12687 `NatTest2`(nativetest1 계정의 새 캐릭터, 차량 36417, 인벤토리 41355/41356).
- 개인 상점: `RC627_PersonalShop` (12579, 41339, 'verify shop', 상태 0), 가격표 행은 비어 있음, 판매자 `RC627_Mail` 66(AttachMoney 500). 구매한 6724 는 시험 스크립트가 삭제.
- 레이스·퀘스트·싱글플레이 보상으로 12579/12585/12669 의 `CharacterMileage`(주행 거리)는 12579 24661, 12585 1471 로 남음(시험 전 값과 비교하지 않음 — 시험 전 기록 안 함).
- 차량 36408(12669)의 `RC_CarInfo`·`RC_Enchant` 는 건드리지 않음. `RAY_PlayEventLog`·`RAY_BonusCapsule` 는 이번 시험에서 보너스 적립이 20분 미만이라 변화 없음(12579 점수 0, 12585 점수 1 그대로).
- 레벨 50 시험을 위해 12579/12585 를 레벨 50·경험치 5000 으로 올렸다가 위처럼 1/0 으로 되돌림.

## 정리 상태
- 서버 7종: `native-stage6-live-1\stop` 로 종료, tasklist 에 서버·클라이언트·내 python 0. 이전부터 있던 frida `bridge-service.py` 2개(PID 27288, 1172)는 건드리지 않음.
- **내가 시작한 LocalDB 인스턴스 `RC627H231127`(sqlservr PID 30628 등)는 켜 둔 채**다(시험 시작 때 중지 상태였음). 유휴 시 자동 종료된다. `sql-pipe.txt` 는 새 파이프 값으로 바뀐 상태.
- 새 `.dmp` 0(8 → 8). DLL·EXE 해시 배치본 그대로, `rc627.ini` 없음. `native627\src\`·JS·SQL·EXE·설치 스크립트 수정 없음. 시험 시 임시로 바꾼 설정 파일 없음.
- 하위 에이전트 2개(re-analyst, 정적 읽기만)를 썼다: QqReward 필드 의미와 `UserInfo+24` 의 출처. 그 보고는 증거가 아니므로 표에 "정적 확인(보고)"로 표시했고, DB 쪽 사실(유형 10 행 없음, 대조 실험)은 내가 직접 실행해 확인했다.

## 호출자에게 (우선순위)
1. **F1**: 차고(GarageIDX)에 딸린 유형 10 인벤토리를 모든 캐릭터에 만들고(기존 캐릭터 보충 + `AddCharacter`/새 캐릭터 경로), `GetCarInventoryList`·`GetInventoryItem`·`SetMaxInventorySize` 가 유형 10 을 일관되게 다루게 할 것(`SetMaxInventorySize` 의 `WHERE GarageIDX=` 가 유형 10 IDX 를 못 찾음, 유형 10 의 최대 크기 = min(레벨,30) 저장 위치 결정). 기존 테스트 계정 데이터를 바꾸는 일이라 사용자 확인이 필요하다. GS 쪽 0 검사 패치는 보조안.
2. **F2**: `GiftItem` 의 상품 존재 검사를 `RC627_StockPurchasable` 로(또는 둘 다) 바꿀 것.
3. **F3**: 26921(MoneyType 3) 구매 경로 조사. 같은 종류 상품 26919·26920·27466 도 같을 가능성.
4. 개인 상점·퀘스트 보상 시험은 하니스 값(소지금은 로그인 전에, QqReward +32=차고 IDX + 칸 번호 목록)이 맞아야 한다 — 서버 결함이 아니다.
5. 미실시: 보상 선택이 꺼진 방, 장착/해제 요청(`PqMoveInventoryItem` 배치), AA 칸 42–47 차량 등록, MA 치트 차단, 룬 제거, 매치, 미션 MrSuccess, NPC 주행 퀘스트, 클라이언트 UI 상점 구매 배치 확인, 관리자 권한 시계 시험.
