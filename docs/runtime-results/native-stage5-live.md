# native627 5차 실기 검증 (2026-11-25 05:10-06:00)

판정: **보너스 캡슐(B)과 필드 럭키 스팟·럭키레인(C)은 실기·화면으로 통과**, 캐시 차(E1)·강화 변경(E2, 4차 크래시 재현 안 됨)·충전 아이템 검사(E3)·회귀(A) 통과. **실패/미통과**: 차량 선물(PrGiftCar 미수신), 개인 상점 구매(여전히 99, 인자 불일치 증거 확보), 퀘스트 QqReward 직후 클라이언트 크래시, 레이스 골인 판정(RA가 하니스 골인을 거부, 경험치 미검증). 퀘스트 전 과정·미션 완료·강화 되돌리기는 미실시.

표기: 실기 확인 = 직접 서버 7종과 627 클라이언트를 띄움. 화면 = 클라이언트 안에서 D3D9 백버퍼를 덤프한 PNG(처음으로 화면을 봄). 서버 프로세스에 Frida 0. 클라이언트 쪽 Frida만 사용.

## 시험 조건
- 해시 확인(`sha256sum`): GS `rc627gs.dll` 8463d832…ed07 (WORK\server\GameServer 와 dist\pinned-0.7.0 동일), RA 157592d4…668e, AA fc781628…d2ea. `rc627.ini` 없음.
- 서버 세트 `native-stage5-live-1`(05:12 기동), `native-stage5-live-2`(05:36 기동; `event.xml` 에 상시 럭키레인 항목 임시 추가). 두 번 다 GS `ready: 80 patches applied`(캐시 차 패치 `cash_car_price(request+0x1C -> product+0x50)` 포함), RA 22, 실패 줄 0, GS 기동 중 `db_0002.log` 에 `Execute failed` 0. `.dmp` 8 → 8(변화 없음, `dmp-before5.txt`). GS `0xC0000409` 종료 없음.
- 하니스(모두 `verify-20261125\`): 기존 `nf.py`, `d4.py`(`--race-scn`, 2클라 처음부터 포커스 스푸핑), `giftcar3.py`, `shop3.py`, `trade3.py`, `nrun.py`+`auction-live.py`, `nrun.py --mod verify-live-multiplayer --chat`. **새로 만든 것**: `cap5_lib.py`(클라이언트 안 D3D9 Present 후킹으로 백버퍼 덤프; 클라이언트의 백버퍼 형식은 R5G6B5), `ui5_lib.py`(클라이언트 메인 스레드에서 UI 함수 호출: 창 찾기, 캡슐 대화상자 열기·버튼 처리, 강화 대화상자, 아이템 정의 조회), `shot5.py`·`screen5.py`(PrintWindow·화면 BitBlt: PrintWindow 는 여전히 흰 화면, `screen5.py` 는 겹친 다른 창을 찍어서 폐기·삭제함), `native-stage5-*\cmdNN.py`(d4 명령).
- **명세 정정(정적 확인+실기)**: 인벤토리 창 이름은 `L"Inventory"` 가 아니라 `ScInventory`(0x1084A04 의 wstring). `native-stage4-fixes.md` 와 캡슐 명세의 "Inventory" 로는 BCDF2E 가 0 을 반환.
- 20분 적립 시험의 점수는 서버 기동 전에 DB 에 미리 넣음(`RAY_BonusCapsule` 12579 Points 3 / EarnedToday 3; 2차 기동 전 5 / 9). DLL 메모리는 건드리지 않음.

## 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A1 | 7종 기동, 패치 수, 실패 0, 새 dmp 0, DB 실패 줄 | 실기 | 통과 | rc627_gs.log 05:12:47 `ready: 80 patches applied`, 05:36:55 동일; RA `22 patches`; dmp 8=8; db_0002.log 기동 뒤 `Execute failed` 0 |
| A2 | 로그인 2계정 → 캐릭터 선택 → 필드 입장 | 실기 | 통과 | d1: `ready 41.4`(두 클라 필드), GS 05:13:46/05:14:08 `adapt login`, `bonus: entry`; d2·d3 도 동일. 필드 화면 `shots\s5-field-a.png`, `s5-field-b.png`. ForcedLogOut 0, 4차 차 36410 의 쓰레기 장비 3행은 로그인을 막지 않았다 |
| A3 | 필드 3분 이상 유지 | 실기 | 통과 | d1 은 약 21분(05:13→05:34) 유지, detached false. 로그(db/user/main/workmanager/HACK/pshop) 에 decode failed·length mismatch 0 |
| A4 | 채팅(일반·귓속말 2클라) | 실기 | 통과 | `native-stage5-chat\multiplayer-verification.json`: 모든 항목 submitted/received/display true (예: "[Rc627Compat]의 귓속말:…" 출력 줄) |
| A5 | 레이스 완주 1회 | 실기 | **부분** | 방 생성→참가→시작→체크포인트 20+개 PrRaceCheckPoint→PcRaceFinishCountDown→PcRaceVictoryInfo→PcRaceResult 까지 양 클라 수신, 연결 유지(`native-stage5-d1\cmd30.out`, `-d3\cmd01.out`). **그러나 RaceAgent 가 하니스의 PqRaceGoalIn 을 거부**: `race_0001.log` 05:29:41 `Checkpoint mismatched(ID:Rc627Compat) - final-checkpoint:0, cur:-1`. H 참조 |
| A6 | 경매 등록·구매·정산 1회 | 실기 | 통과 | `native-stage5-auc12\auction-live-result.json`: listing 59 result 0, 구매 result 0, 잔액 [1700, 20000], 정산 메일 8800 |
| A7 | 거래 1회 | 실기 | 통과 | `native-stage5-trade1\trade-result.json`: 금액 970/1030, 6724 가 12585 로 이동, PcTradeClose, detached [false,false] |
| B1 | 클라이언트 아이템 정의 맵에 19984/19985 | 실기 | 통과 | 클라이언트 정의 조회(0x48AB7A, ecx=0x118C240) 결과 19984 → "골드캡슐"(w22=16, 아이콘 401099), 19985 → "실버캡슐"(401098); 비교용 19980/19993 존재, 99999999 없음(`native-stage5-d1\cmd08.out`) |
| B1b | 캡슐 창 그림이 "No Image" 아님 | 화면 | 통과 | `shots\s5-bonus-capsule-dialog.png`: 실버/골드 캡슐 그림과 "실버캡슐"/"골드캡슐" 이름, "캡슐 점수 : 3", 실버 활성·골드(5점) 비활성 |
| B2 | 클라이언트가 자기 UI 경로로 PqBonusCapsule 송신 | 실기 | 통과 | 캡슐 버튼 처리 0x9CAE5C(점수·빈칸 검사)→0x9CAFBF(this=대화상자, 1 또는 5) 호출 → 클라이언트 tx `PqBonusCapsule`(cmd12 `txs`), GS 로그 `PqBonusCapsule{cost 1, inventory 100001990, cell 1, item 19985}`. 캐시 12 의 레시피 6616/6615 를 클라이언트가 찾았다는 뜻(없으면 0x9CAFBF 가 0 반환). 점수 0 이면 `check=0` 으로 버튼 처리 자체가 거절됨 |
| B3 | 적립(20분) | 실기 | 통과 | 입장 05:13:47.895 → GS `bonus: interval over, character 12579: one point, 1 point(s), 4 earned` 05:33:47.895(정확히 1200초; 중간에 레이스 전환·강화·구매가 있었는데도 리셋 안 됨). 클라이언트 rx `PcUpdateBonusPoint`(points 1), 대화상자를 다시 열면 점수 1(`cmd31`), DB (12579, 1, 4) |
| B3b | 실버 열기: 보상 풀 로그 | 실기 | 통과 | `bonus: reward pool of capsule item 19985 = recipe 6616: 26 row(s) (16 item(s), 10 rain), weights add up to 1000`, 골드 `recipe 6615: 28 row(s) (18 item(s), 10 rain)` |
| B3c | 아이템 당첨(실버) | 실기+화면 | 통과 | 05:21:45 `reward item 3123 x 1 (given)`: rx 순서 PcUpdateInventory → PrBonusCapsule → PcUpdateBonusPoint, 인벤토리 +1(칸 1, 3123 사파이어), 점수 3→2(DB 2/3), 화면 `s5-bonus-capsule-result1.png`: 아이콘 "사파이어", 채팅 "[사파이어]을 얻었습니다."; 05:34:15 `13801 x 1 (given)` 도 동일 |
| B3d | 레인 당첨(실버) | 실기+화면 | 통과 | 05:22:15 `reward item 0 x 25000 (rain, paid)`, 05:22:22 `1000`: rx PcUpdateMoney→PrBonusCapsule→PcUpdateBonusPoint, DB 소지금 0→25000→26000 즉시 반영, 채팅 "25000 레인을 얻었습니다."(`s5-field-after-capsule.png`) |
| B3e | 연출 | 화면 | 통과 | `s5-bonus-capsule-anim.png`: 3초 동안 보상 아이콘("2500 레인")이 돌아간 뒤 `...-result1.png` 에서 확정 |
| B3f | 골드(5점) 열기 | 실기+화면 | 통과 | 2차 기동 전 DB 에 Points 5 를 넣음. 05:44:22 `PqBonusCapsule{cost 5, … item 19984}: result 0, reward item 14575 x 1 (given)`, 점수 5→0, 인벤토리 칸 4 에 14575, 화면 `s5-bonus-capsule-gold-result.png` "[부지 쥬얼]을 얻었습니다." |
| B3g | 점수 부족 | 실기 | 통과 | 점수 0 에서 실버·골드 클릭: 클라이언트 `check=0`, 요청 미송신 |
| B3h | 가방 가득 `{2}`, 요청 인벤토리 불일치, 04:00 초기화 | – | 미실시 | 시간·준비 부족 |
| C1 | PcAddLuckySpot 수신·개수 | 실기 | 통과 | 입장 직후(a 18.8초) `PcAddLuckySpot` 1회, 원소 12개(a, 첫 시험), 21개(b). 원소 레이아웃 id(u64)+u8+float x,y,z(예: (-27.1, 21.7, 22.7), (-305.8, 365.2, 27.5)). 클라이언트 메모리에 vtable `GoLuckySpot`(0x108BD78) 객체가 spot 좌표로 생성됨(스캔, `native-stage5-d1\cmd21.out`) |
| C2 | 스팟 먹기 → 지급 → 10초 뒤 재생성 | 실기 | 통과 | `GoqEatLuckySpot{id, 0}` 송신: PcUpdateMoney(26000→26001; 레인 1), PcDelLuckySpot 0.5초 뒤, 10.5초 뒤 PcAddLuckySpot(id+1) (elapsed 620.9 → 631.4). 로그아웃 뒤 DB 26001 확인(지급은 로그아웃 때 저장, 접속 중 DB 는 안 변함) |
| C2b | 스팟 위치로 **이동**해 먹기, 화면에서 도로 위 스팟 | – | **미실시** | 자동차 조종 입력을 줄 수 없음(PostMessage 키 무시). 먹기는 클라이언트의 송신 함수로 패킷을 보냄(서버는 첫 먹기에 거리 검사 없음). 스팟이 화면에 보이는지는 못 봄 |
| C3 | 럭키레인: PcUpdateLuckyRainEvent{1} 수신 | 실기+화면 | 통과 | `event.xml` 에 상시 항목 임시 추가 후 재기동: GS `lucky rain initial sync queued: network id 42576/42577`, 클라 rx `PcUpdateLuckyRainEvent`(on=1)가 PcUpdateTimeChange(phase 3)와 별개 패킷으로 입장 직후 도착, 화면 우하단 "BONUS TIME!!" 아이콘(`s5-rain-field-a.png`). 하늘의 비 연출은 확인 못 함(밤 장면) |
| C4 | 레인 중 스팟을 먹으면 아이템 | 실기 | 통과(확률 낮음) | 규칙(정적 확인 6E3180, 표 0x8FDB30): 종류 0/1/2 의 아이템 확률 5%/10%/15%(i=1), 0.01~1%(i=2). 종류 0 으로 11회 → 금액만. 종류 2(요청 +32 바이트를 2 로 보냄)로 8번째에 `PcUpdateInventory`, DB 12585 에 ItemID 16814("[Event]GoldRain Dice") 추가. 그 외 먹을 때마다 PcUpdateMoney. 레인 밖에서는 아이템이 안 나옴(해당 시험은 레인 상시라 못 함) |
| C5 | 낮밤 패킷과 섞이지 않음 | 실기 | **부분** | 입장 시점 한 쌍만 확인(0x40FE06EB 와 0x61B408AA 별개). 시간대 전환(주기 2시간)은 보지 못함 |
| D1 | 차량 선물 | 실기 | **실패** | `giftcar3.py … 17471`: 클라 rx `PcGiftPending`(대상 12585 = 이름 조회 성공: 3차 원인 `NW_GetCharacterName2CharacterInfo` 는 해결), 그러나 **PrGiftCar 가 15초 안에 안 옴**, `RC627_StockGift` 4→4 행(`native-stage5-gift\giftcar-result.json`). GS 로그는 `adapt gift_car: converted 78 -> 46` 뒤 아무것도 없음. 원인 추정(추론): 선물 완료를 맡는 경로(빌링 응답 대체)가 DLL 에 없음(`native-stage4-fixes.md` 1.2 에서 "선물 경로는 보지 않았다") |
| D2 | 개인 상점 구매 | 실기 | **실패** | `shop3.py`: 상점 열기·이동·조회는 응답 정상, 구매 5회 모두 PrBuyPersonalShopItem 오류(99). `RC627_PersonalShopRefusal` 마지막 행: `(7, SellCharacterID 12579, SellPersonalShopIDX 41339, SellInventoryCellNo 0, SellItemID 6724, SellItemCount **244**, SellPrice **1**, BuyCharacterID 12585, BuyCarInventoryIDX 100001992, BuyInventoryCellNo 30, Reason 'price differs from the shop price list')` — 상점 가격표는 (41339, 0, 500). **서버가 프로시저에 넘긴 인자 중 `@SellItemCount`=244, `@SellPrice`=1 은 의도한 값(1, 500)이 아님** → 인자 순서·타입(`@SellItemName` nvarchar 와 tinyint `@SellItemCount` 사이 매핑) 불일치 가능. 5행(칸 1,5,12,29,30)이 모두 같은 count 244·price 1. pshop_0001.log `DBERROR(sp result = 1)` 5줄 |
| E1 | 캐시 차 구매(요청 +28=0, +36=3, +40=10.0, +44=3, +48=1) | 실기 | 통과 | `native-stage5-d1\cmd16.out`: 잔액 5900→1400, `RAY_CashLog` LogIDX 39 금액 **-4500**(NWTID `RAY795551942001` 15자, 끝 NUL 없음), PcBuyCashPending→PrBuyCar 0→PrGetCashBalance 1400(0x578), 새 차 36416: PaintID 3,3,3, 연료 10, 인벤토리 크기 3, 장비 3행(칸 24-26) ItemID 3. GS `cash_car_price` 패치 로그. 4차의 쓰레기 ItemID 는 하니스가 칸을 안 채운 탓이라는 구현자 판정이 맞다 |
| E1b | 캐시 부족 | 실기 | 통과 | 잔액 1400 에서 구매: PrBuyCar 4, 잔액·차 수 불변, DB 실패 줄 없음, 바로 다음 구매(25092) 정상(잔액 6400→2800, 로그 -3600) |
| E2 | 강화 변경(변경권 대화상자 먼저) | 실기+화면 | 통과 | `ScInventory` 창에 `0xACFDC1(win,1)` 로 대화상자 생성(+0x240 non-null) 후 `PqCarUpgradeChange`: rx PcRemoveInvenItem, PcGetCarUpgradeInfo(notify 3), **클라이언트 예외 0**, 티켓 20099 소모. 화면 `s5-upgrade-result.png` "차량 강화 옵션변환 완료": 레드 RPM 19→18, 최고 RPM 13→14, 토크 12→11, 타이어 0.014→0.010, 연비 0.052→0.055 = DB `RC_Enchant`(34079) (19,13,1,3,.014,.052,.012,12)→(18,14,1,3,.010,.055,.012,11). 4차 크래시는 하니스 탓이라는 판정이 맞다. 참고: GS 로그는 `over 1.5 power 3.5` 로 적었으나 화면·DB 는 1.0/3.0(정수 열 저장으로 보임, 미확인) |
| E2b | 강화 되돌리기 | – | 미실시 | 되돌리기권 아이템·상품 확보 못 함 |
| E3 | 자동완료 충전: 임의 아이템 거부 | 실기 | 통과 | 11204 로 충전 요청: GS `the item is not a charge item (category 1, value 13): kept (item 11204, category 115, value 0)`, rx PcQuestAutoCompletePoint{0, 5}, PcRemoveInvenItem 없음, 아이템 행·`RAY_QuestAutoPoint`(5) 유지. (범주 1/값 13 아이템 정의가 서버에 없어 충전 성공 경로는 시험 불가) |
| F1 | 퀘스트 수락 | 실기 | 통과 | `QqStart{12001}` → rx `QrStart`(QrStartFail 아님), DB `RC627_QuestLog` (QuestLogIDX 34, QuestID 12001, State 1, CarIDX 100001990)·`RC627_QuestObjectiveLog`(28, 목표 1, 횟수 0) |
| F2 | 퀘스트 보상 | 실기 | **실패(클라이언트 크래시)** | 목표 미완료 상태에서 `QqReward{12001, 0,0,0, [], auto 0}` 송신: GS `adapt quest_reward: converted 21 -> 20`, rx `QrReward`{0x2ee1(=12001), 0, 0, …} 2회 → **직후 클라이언트 access violation** `stlport.5.1.dll 0x4537ef read 0xe09da880`(`native-stage5-d2\client-a.ndjson` elapsed 464.7, `frida_detached process-terminated`). 서버는 정상, 퀘스트 DB 상태 1 유지. 원인 미확정: QrReward 본문(QuestInfo 객체 포함 가능)이 클라이언트가 모르는 상태의 퀘스트 거절 응답일 때 문제인지, 하니스가 NPC 대화를 거치지 않아서인지 구분 못 함 |
| F3 | NPC 대화(QqTalkNpc) → 목표 → 정상 보상, 미션 수락·목표 달성·MrSuccess | – | 미실시 | 퀘스트 NPC 근접·주행 필요(입력 불가). 미션은 4차에 MrAccept 까지만 통과 |
| G1 | 돈 지급 증가 | 실기 | 부분 통과 | 캡슐 레인 SetCharacterMoney(MoneyType 12): DB 0→25000→26000 즉시 반영; 럭키 스팟 레인: 클라이언트 PcUpdateMoney 증가, 로그아웃 뒤 DB 반영(26001, 12585 은 51까지). 퀘스트·레이스 보상으로의 증가는 못 봄 |
| H1 | RaceAgent 2클라 완주 → race_exp·경험치 | 실기 | **미검증(골인 거부)** | 양 클라가 체크포인트(랩 0-3 × 1-5, 서버 응답 40개)를 보낸 뒤 PqRaceGoalIn: RA `race_exp: race #1, 0 entries, 0 with experience`, `race_0001.log` `Checkpoint mismatched … final-checkpoint:0, cur:-1`, CharacterExp 12579/12585 모두 0 그대로. d3 에서 3랩 뒤 골인을 시도했을 때도 mismatch 1줄. 골인에 필요한 체크포인트 순서(마지막 랩 번호 = 방 랩 수 L+1 규칙, 4458B0 의 `lap ≤ 이전 랩+1`)를 하니스가 못 맞춘 것으로 보이며(추론) DLL 결함 여부는 판정 불가. 골인 거부와 무관하게 FinishCountDown→VictoryInfo→Result 가 나감; 완주 못 한 쪽(b)에만 PcRaceChooseReward·PcUpdateMoney·PcRaceRankResult 가 옴(4차와 같은 양상) |

## 실행한 명령 (Git Bash, `. verify-20261125\env3.sh`)
```
python verify-20261125\nf.py native-stage5-live-1 --with-sql-relay --keep-server      (1차 시도는 SQL 중계 바인드 6초 초과로 실패, 폴더 삭제 후 재시도 성공)
python verify-20261125\d4.py native-stage5-live-1 native-stage5-d1 --race-scn         (cmd01..cmd32, 위 B·E·퀘스트 충전; cmd30 은 레이스)
python verify-20261125\nf.py native-stage5-live-2 ...                                    (event.xml 상시 럭키레인, 2차)
python verify-20261125\d4.py native-stage5-live-2 native-stage5-d2 --race-scn         (C·골드 캡슐·퀘스트)
python verify-20261125\giftcar3.py native-stage5-live-2 native-stage5-gift 17471
python verify-20261125\shop3.py native-stage5-live-2 native-stage5-shop1
python verify-20261125\trade3.py native-stage5-live-2 native-stage5-trade1
AUC=12,10000,300,1200 python verify-20261125\nrun.py verify-20261124\auction-live.py native-stage5-live-2 native-stage5-auc12
python verify-20261125\nrun.py --mod verify-live-multiplayer native-stage5-live-2 native-stage5-chat --chat
python verify-20261125\d4.py native-stage5-live-2 native-stage5-d3 --race-scn         (레이스 재시도)
```
캡처: `cap5_lib.py`(클라이언트 Frida 안, 백버퍼 R5G6B5 → PNG). 클라이언트 쪽 UI 호출: `ui5_lib.py`(메인 스레드, 0xd04c1a 후킹으로 큐 처리).

## 새로 알게 된 클라이언트 사실 (정적 확인 + 실기)
- 캡슐 대화상자 = `ScInventory` 창의 `+143*4`(0x23C) 멤버, 점수 `+130*4`, 상태 `+145*4`(0=닫힘, 1=열림, 2=연출 중), 열기 `0xACFCEF(win)`(없으면 생성 `0xACFC2B`).
- 강화 결과 창 객체는 `ScInventory` `+0x240`; `0xACFDC1(win,1)` 이 만든다(실기로 확인).

## 남긴 DB 행·변경
- 소지금: 12579·12585·12669 모두 0 으로 복원(시험 중 26003/51 등). `RAY_CashBalance` (42576) 900 으로 복원(4차 말 값). `RAY_CashLog` 추가: LogIDX 38(+5000 GRANT:3), 39(-4500 stock 5267), 40 은 부족 거절(행 없을 수 있음), 41(-3600 stock 25092), 그리고 `AddCash` +5000 2회(내가 넣음). 잔액 되돌림은 `RAY_CashBalance` 만 하고 로그 행은 지우지 않음.
- 12579: 새 차 CarIDX 36416(CarID 802, 'cashcar2', 연료 10, 크기 3) + 인벤토리 41353 와 장비 3행(1273030-32, ItemID 3). 인벤토리 새 행: 1273029(3123 칸 1), 1273034(13801 칸 3), 1273036(14575 칸 4). 구입한 11204 는 그대로. 변경권 20099 는 소모. `RC_Enchant` 34079 가 (18,14,1,3,.010,.055,.012,11) 로 변경(4차 값에서 다시 바뀜, 복원 안 함).
- 12585: 1273035(16814, 칸 0, 인벤토리 100001992). 거래·경매 시험으로 6724 ×1 이동(1273xxx 행)과 경매 정산 메일 1건.
- `RAY_BonusCapsule`: (12579, 0, 9, 20261125), (12585, 1, 1, 20261125). 시험 전에 내가 넣은 값(Points 3→5, EarnedToday 9)에서 캡슐로 소모한 상태. `RAY_PlayEventLog` 12579 17, 12585 11. `RC627_QuestLog` 34(12001, 상태 1)·`RC627_QuestObjectiveLog` 28 — 수락 상태로 남음. `RC627_PersonalShop`/`RC627_PersonalShopPrice` 행(41339, 'verify shop', 500)·`RC627_PersonalShopRefusal` 5행(번호 3-7), `RC627_TradeDone` +1, `RC627_StockGift` 변화 없음(4).
- 4차의 차 36410 과 장비 3행(쓰레기 ItemID)은 건드리지 않았다(로그인·차량 목록 문제 없음, 삭제 불필요).
- `event.xml`: 임시 항목을 넣었다가 `verify-20261125\event.xml.before-stage5` 로 복원(해시 15fc5a41…027f 와 일치).

## 정리 상태
- 서버 7종은 `native-stage5-live-1\stop`, `-live-2\stop` 로 종료, tasklist 에 서버·클라이언트·내 python 0. 이전부터 있던 LocalDB `sqlservr`, 다른 에이전트의 frida `bridge-service.py` 는 건드리지 않음. 내가 연 IDA 세션(Raycity627KR, GameServer)은 닫음.
- 새 `.dmp` 0(8=8), DLL 해시 배치본 그대로, `native627\src\`·JS·SQL·EXE·install 스크립트 수정 없음.

## 호출자에게 (우선순위)
1. **개인 상점 구매 인자 불일치(D2)**: `RC627_PersonalShopRefusal` 이 서버가 넘기는 값을 담고 있다(count 244, price 1). `BuyPersonalShopItem` 의 인자 순서(특히 `@SellItemName nvarchar` 다음 `@SellItemCount tinyint`)와 서버 호출 계약을 `contracts-gs-params.csv` 와 다시 대조할 것.
2. **QqReward 직후 클라이언트 크래시(F2)** 와 퀘스트 한 바퀴 미실시: NPC 근접 상태에서 정상 흐름으로 재시험, `QrReward` 본문(QuestInfo 포함) 정적 대조 필요.
3. **차량 선물(D1)**: `NW_GetCharacterName2CharacterInfo` 는 해결됐으나 완료 응답이 없다(PcGiftPending 뒤 정지).
4. **레이스 골인/경험치(H1)**: 하니스의 골인이 RA 에서 거부됨. 실제 주행이 없이는 `race_exp` 를 못 본다. 골인 조건(체크포인트·랩)을 정적으로 정리하거나 실제 주행 가능한 방법이 필요.
5. 럭키 스팟 보상은 로그아웃 때만 DB 에 저장된다(접속 중 DB 는 안 변함; 크래시 시 손실 가능) — 의도인지 확인.
6. 럭키레인 아이템 확률이 낮다(5~15%): 정상 동작이나 확인에는 종류 바이트를 바꾼 요청이 필요했다(580 원래 동작: 서버가 요청의 종류 바이트를 그대로 사용).
7. 미실시: 스팟으로 이동해 먹기·화면 확인, 시간대 전환과 럭키레인 패킷 혼선, 강화 되돌리기, 미션 완료(MrSuccess), 캡슐 가방 가득·04:00 초기화.
