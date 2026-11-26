# native627 3단계 실기 검증 (2026-11-25 03:03-03:44)

판정: 회귀·경매(12/24/48h 등록·구매·정산)·거래(수락 키, 해시 확정, 완료, 오해시 취소)·차량 획득·창고 비밀번호는 통과. **개인 상점 구매(PqBuyPersonalShopItem)는 실패**(서버의 DB 호출이 Result=1, 응답 99), **차량 선물(PqGiftCar)은 실패**(서버가 DB에 없는 `dbo.NW_GetCharacterName2CharacterInfo` 를 호출, 응답 2). 미션은 MrTalkNpc/MrMakeMission(627 꼬리)까지 수신·해독 확인했고 수락 이후(MrAccept, McObjectiveSuccess, MrSuccess)는 못 갔다. RUN·쥬얼·길드(소속 있는 캐릭터)·QqTalkNpc 는 미실시.

표기: 실기 확인 = 직접 서버·627 클라이언트를 띄워 봄. **클라이언트 화면(스크린샷)은 보지 못했다 — 모든 항목 "화면 미확인"**. 근거는 클라이언트 Frida 관측(rx/tx 훅), 서버·DLL 로그, DB 행. 서버 프로세스에는 Frida 0(`nf.py` 래퍼). 클라이언트 구동만 클라이언트 쪽 Frida.

## 시험 조건
- 배치(해시 확인): `server\GameServer\rc627gs.dll` 1dbb8f5c...daef, `server\Agent\Auction\rc627aa.dll` c005ca70...3d29, `rc627ra.dll` c3c3408f...70b3. 시험 뒤에도 같다. `rc627.ini` 없음(확인: `server\GameServer\*.ini` 없음).
- 서버 세트 `native-stage3-live-1`(03:03:10 기동, 03:44 `stop` 파일로 종료, `server-evidence.json` `unexpected_exits {}`, 0xC0000409 없음). 한 세트로 전 항목 수행.
- 새 .dmp 0: 시험 전 8개(`dmp-before3.txt`) = 종료 후 8개.
- 클라이언트 출력 폴더: `native-stage3-client-1`, `-auc12/24/48`, `-auc12bad`, `-auc12badtax`, `-trade1`, `-trade2`, `-shop1..6`, `-acq`, `-giftcar`, `-ware-1/-2`, `-mission1/2`, `-chat`, `-race1`, `-fmt`. 스크립트 stdout: `verify-20261125\s3\`.
- 새 하니스(모두 `verify-20261125\`): `env3.sh`, `trade3.py`, `shop3.py`, `shopdb3.py`, `giftcar3.py`, `ware3.py`, `mission3.py`, `fmt3.py`, `xe3.py`. 기존 `nf.py`, `nrun.py`, `client-run.py`, `race2.py`(+`native-stage2-race6\cmd20/21/22.py`), `verify-20261124\auction-live.py`, `acq-test.py` 재사용. 요청은 클라이언트 자신의 패킷 객체를 만들어 클라이언트의 송신 함수(0x53F41D)로 보낸다(와이어 형식은 627 클라이언트 쓰기 함수가 만든다). UI 조작이 아니다.

## 판정표

| # | 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A1 | 기동: 패치 수·실패 | 실기 | 통과 | rc627_gs.log 03:03:10 `rc627gs ready: 66 patches applied`, 실패 줄 0, `switches:` 에 신규 스위치(mission_*, acquire_car, pr_acquire_car, car_upgrade_info, ocparam_car, run_*, match_fee, block_580_only, item_level_ranges, trade_*, auction_*) 전부 1. AA `rc627aa ready: 2 patches applied`(0.2.0), RA `ready: 6 patches applied` |
| A2 | 새 .dmp 없음 | 실기 | 통과 | 8개 = 8개 |
| A3 | 로그인 2계정 | 실기 | 통과 | `native-stage3-client-1\client-result.json`(testuser) native_login_result 15.52s, ReadSelectCharacter 16.52, ReadEnterField 17.53; testuserkr 는 모든 2클라 시험(`-chat`, `-trade1`, `-auc*`)에서 로그인·필드 입장. GS 로그 `adapt login: converted 204 -> 126 bytes`, `login route ... (account 42576)`, `(account 42577)` |
| A4 | 필드 3분 유지 | 실기 | 통과 | `client-1`: held_seconds 185.3, detached false, native_client_exception 0. (장기 5분은 2차에서 확인했고 이번엔 3분) |
| A5 | 2클라 채팅 | 실기 | 통과 | `native-stage3-chat\multiplayer-verification.json`: 일반 2건·귓속말 2건 모두 submitted/received/display true (귓속말 formatted_lines 2줄 중복은 2차와 같은 알려진 현상) |
| A6 | 레이스 완주 1회 | 실기 | 통과 | `native-stage3-race1`(race2.py + cmd20/21/22, 포커스 스푸핑은 race-scn 에 포함): both_started 48.92s, 체크포인트 20개 모두 PrRaceCheckPoint 수신, a: PcRaceFinishCountDown 115.2s, PcRaceVictoryInfo 125.2, PcRaceResult 136.2; b: PcRaceVictoryInfo 107.8, PcRaceChooseReward, PcUpdateMoney, PcRaceRankResult, PcRaceResult 118.8. 양쪽 detached false. 결과 화면 렌더링은 화면 미확인 |
| A7 | 시험 중 오류 로그 | 실기 | 통과(설명 있음) | GS 로그 전수(03:03 이후, UTF-16 로그는 NUL 제거 후)에서 length mismatch / decode failed 0. ForcedLogOut 1건 = 내가 의도한 경매 Tax 500 음성 시험(B8). `db_0002.log` DB Execute failed 1건 = PqGiftCar 의 NW_ 프로시저(E3). `pshop_0001.log` DBERROR 5건 = 개인 상점 구매(D5) |
| B1 | 경매 등록 12h, 가격 10,000 | 실기 | 통과 | `auction-live.py` AUC=12,10000,300,1200: PrRegisterAuctionEntry listing 54 result 0. GS 로그 03:08:16 `auction: registration read, price 10000, 12 h, Tax 300, SellFee 1200`. 판매자 잔액 2000→1700(수수료 300 차감) |
| B2 | 경매 등록 24h / 48h | 실기 | 통과 | listing 55 / 56 result 0, 로그 03:11:00 `24 h, Tax 300, SellFee 1200`, 03:11:55 `48 h, Tax 300, SellFee 1200`. 세 기간 모두 Tax 300 (KR 수수료, 기간 무관 규칙) |
| B3 | 강제 로그아웃 13442 없음(정상 요청) | 실기 | 통과 | 정상 3회 동안 user_0001.log 에 ForcedLogOut 없음. 13442 는 B8 의 의도한 음성 시험 1건뿐(03:13:49) |
| B4 | 다른 계정 구매 | 실기 | 통과(1단계) | 3회 모두 PrBuyAuctionEntry result 0(listing 일치). 구매자 잔액 30000→20000, 아이템 6724 가 구매자(12585) 차고 100001992 칸 0 에 착지(요청한 첫 빈 칸). 클라이언트 UI 의 3단계 흐름(목록 조회→확인→구매)은 따라가지 않고 `PqBuyAuctionEntry` 한 번만 보냈다 |
| B5 | 판매 정산 메일 금액 = 가격 − 4×Tax | 실기(DB) | 통과 | 하니스가 읽은 RC627_Mail(RewardSource 102) AttachMoney = 8800 (10000 − 4×300), 3회 모두. 클라이언트가 메일 알림/목록으로 받는지는 보지 않음(미확인) |
| B6 | SellFee 불일치 거부 | 실기 | 통과 | AUC=12,10000,300,600: PrRegisterAuctionEntry result -1, 로그 `auction: registration refused (reply -1): SellFee 600, expected 1200 = 4 * Tax 300`, 클라 detached false, 판매자 잔액 불변(2000) |
| B7 | `verified` 플래그 | 실기 | 참고 | 12h 실행은 하니스가 `verified:false`(2번째 클라의 `cache_unchanged` false 때문; 등록·구매·착지·정산 값은 정상), 24h/48h 는 `verified:true`. 클라 캐시 파일 해시 점검이며 서버 기능과 무관한 것으로 보이나 원인은 조사하지 않음 |
| B8 | Tax 불일치(500) 음성 | 실기 | 통과(580 동작 그대로) | 로그 `registration with price 10000, 12 h, Tax 500 (KR fee 300) ... left to the server's own checks`, user_0001.log 03:13:49 `ClientTcpCommunicator.cpp(13442)` ForcedLogOut(nid 42576). 기대된 580 동작(DLL 설계 A3·A4) |
| C1 | 거래 신청 → 수락 → PcTradeOpen 키 | 실기 | 통과 | `native-stage3-trade1\trade-result.json`: A→B PqTrade(요청) 후 B 에 PcTrade, B 수락 후 양쪽 PcTradeOpen. 두 클라가 받은 +32 u32 키 동일 = 1523233232. GS 로그 `PqTrade read, action 1; 627 trailing u32 discarded`, `PcTradeOpen trade 1 written with open key 1523233232`(2줄 같은 N·K). 두 번째 거래도 키 1503930211 (거래마다 다름) |
| C2 | 물품·금액 올리기 | 실기 | 통과 | PqTradeMoveToTradeInventory(A 의 6724 1개) → 양쪽 PcTradeInventoryChange(seq 1); PqTradeMoney(A 50, B 20) → 양쪽 PcTradeMoney(seq 2, 3, 금액 [50,0]→[50,20]). decode/length mismatch 0, 클라이언트 수신 계속 |
| C3 | ConfirmState 해시 | 실기 | 통과(조건부) | 클라이언트 메모리 0x010CC300(`fmt3.py`)의 서식 = `%d\|%d\|ReiCty!GoGo\|%d.%d` 확인. 해시는 **하니스가** 이 서식으로 만든 MD5(클라이언트 UI 가 만든 것이 아님): `1\|3\|ReiCty!GoGo\|12579.1523233232` → e11f40a7..., B 는 `...\|12585.1523233232` → b15d3e67.... GS 로그 `confirm check, character 12579 trade 1: the client's hash must be MD5 of "1\|3\|ReiCty!GoGo\|12579.1523233232"` 와 하니스 원문이 문자 단위로 일치했고 서버가 거래를 진행했다(해시 비교 통과). 클라이언트가 실제 UI 로 보내는 해시는 보지 못함: 서식(클라 메모리)과 키 출처(PcTradeOpen)와 seq(PcTradeMoney)가 하니스와 같다는 것까지 |
| C4 | 거래 완료 | 실기 | 통과 | 양쪽 확인 후 양쪽에 PcTradeConfirmState, PcUpdateMoney(A 970, B 1030), PcUpdateInventory, PcTradeClose(사유 0). DB: A 1000→970(−50+20), B 1000→1030, 6724 가 B 차고 100001992 칸 0 으로 이동. RC_Trade 293/294, RC627_TradeDone 2행 |
| C5 | 잘못된 해시 | 실기 | 통과 | `native-stage3-trade2`(해시 0×32): 첫 확인에서 양쪽 PcTradeClose 사유 101, 금액·아이템 이동 없음, 연결 유지(detached false). 서버는 101 처리 후 거래를 닫음 |
| D1 | 개인 상점 개설·제목·품목 올리기·열기 | 실기 | 통과 | `native-stage3-shop2`: PqSetPersonalShop(0)→PrSetPersonalShop 0, PqSetPersonalShopTitle→0, PqMoveInventory2PersonalShop(칸1→상점칸0, 가격 500)→PcPersonalShopInventory+PcUpdateInventory+PrMoveInventory2PersonalShop 0, PqSetPersonalShopState(1)→0. DB: RC627_PersonalShop(12579, 41339, 상태 1), RC627_PersonalShopPrice(41339, 0, 500), 아이템이 상점 인벤토리 41339 칸 0. XE 로 본 호출: `SetPersonalShop`, `MoveCarInventoryToPersonalShopInventory(@FromCarInventoryIDX=100001990,@FromInventoryCellNo=1,@ToPersonalShopIDX=41339,@ToInventoryCellNo=0,@SellPrice=500)` Result 0 |
| D2 | 다른 클라의 상점 조회 | 실기 | 통과 | B: PqQueryPersonalShopInfo(A)→PrQueryPersonalShopInfo 0; PqSetPersonalShop(A)→PcPersonalShopInventory(12579 ...)+PrSetPersonalShop 0 |
| D3 | **개인 상점 구매** | 실기 | **실패** | 아래 "실패" D3 참조 |
| E1 | 차량 획득(PqAcquireCar → PrAcquireCar) | 실기 | 통과 | `native-stage3-acq`(acq-test.py, 획득권 16722, 스톡 17471, 차 102): GS 로그 `adapt acquire_car: converted 116 -> 70 bytes`, `car: PrAcquireCar written for 627 (X=102, result 0, flag 0)`. 클라 PrAcquireCar words [102,0,0], PcUpdateSkillPoint·PcUpdateInventory 수신, detached false. DB: RC_CarInfo 36409(CarID 102, StockID 17471, 레벨 95), RC_CarInventoryList 41340/41341, 기본 장비 아이템 3행, 획득권 소모. X 가 "이름 표시용 값"인지는 화면 미확인 |
| E2 | PrGetCarInfo 수신 무손상 | 실기 | 통과 | 시험한 모든 로그인에서 클라 rx PrGetCarInfo 1회씩, 예외 0 (`native-stage3-acq`, `-trade1`의 events-summary.json). 공유 함수 vtable 칸(0x008D7434) 무수정이 실제로 안전했다는 뜻 |
| E3 | **차량 선물(PqGiftCar)** | 실기 | **실패** | 아래 "실패" E3 참조 |
| E4 | PcGetCarUpgradeInfo | 실기 | 미실시 | 치트 경로(580)로만 발생. 하니스에서 유발하지 않음 |
| E5 | OcParamCar 48슬롯(피어 외형) | 실기 | 미실시(발생 지점 미확인) | 2클라가 같은 필드에 있었던 모든 시험(`-trade`, `-chat`, `-race1`)에서 클라이언트 디코드 예외 0, 그러나 GS 로그에 `car: OcParamCar written` 줄이 한 번도 없다 = D04 후크가 실행된 증거 없음. 명세대로 `displayCar` 이벤트가 있을 때만 쓰이는 것으로 보이며 이번에 켜지 않음. 따라서 48슬롯 쓰기 자체는 미검증 |
| F1 | 미션 MqTalkNpc(키 −1) → MrTalkNpc | 실기 | 통과 | `native-stage3-mission1/2`(mission3.py, 정의 1): 클라 rx McTeamChanged(미션 객체 9/10), MrTalkNpc 수신 |
| F2 | MrMakeMission(627 꼬리 u32×3), 팀원 원소 | 실기 | 통과(수신·해독) | GS 로그 `mission: MrMakeMission written with the 627 tail (3 x u32 0)`, `team member element written in the 627 layout`. 클라 rx MrMakeMission, McTeamChanged 수신, 예외 0, detached false. 필드 값의 의미(+12 u16, +32 u8)는 화면 미확인 |
| F3 | MqAccept → MrAccept | 실기 | 부분 / 미달 | 클라이언트가 MrTalkNpc 직후 스스로 MqMakeMission+MqAccept(+24 u8 = 0, 거절)를 보냄(txwords 로 확인: 객체 +24 = 0). GS 로그 `MqAccept converted 21 -> 17 bytes (mission 9, accept 0)`: 627→580 변환·읽기 정상. 이어 내가 보낸 accept=1 도 `converted ... accept 1` 로 변환됐지만, 미션이 이미 거절로 제거돼 MrAccept 는 나오지 않았다 |
| F4 | McObjectiveSuccess / MrSuccess | 실기 | 미실시 | F3 에서 수락 단계에 못 가서 목표 달성 단계 진입 불가 |
| F5 | QqTalkNpc → QrTalkNpc (NPC 5m) | 실기 | 미실시 | 테스트 캐릭터 위치를 NPC 곁으로 옮기는 고정(DB 위치 변경)을 하지 않음 |
| G1 | RUN 이벤트 PcRUNApplyCount | 실기 | 미실시 | 일정(`server\CenterServer\event.xml`): `Run survival`(scheduleId 101, setting survival, ApplyTime 60, maxPlayers 100) beginWeekday 0 ~ endWeekday 6, `time='0000'` = 매일 00:00 (종료일 20270331). 이번 시험 시각 03:03-03:44 에서 가장 가까운 시작은 약 20시간 뒤. 시각 조작은 하지 않음 |
| H1 | 외형 레벨 범위 | 실기 | 통과 | rc627_gs.log 03:03:11 `item_level_ranges: item ... applied (n of 26)` 26줄(`26 of 26` 마지막), rc627_aa.log 03:03:10 같은 26줄. AA 기동 정상(`ready: 2 patches`) |
| I1 | 길드 정보 조회(소속 없음) | 실기 | 통과(범위 한정) | PqGetGuildInfo(flags 3) → PrGetGuildInfo 결과 0(무소속이면 DB 호출 없이 실패 응답 = 580 설명과 일치). 로그인마다 GetCharacterID2GuildInfo 정상 실행(procstats). **설치된 길드 프로시저의 실사용(가입·정보 조회)은 테스트 캐릭터가 길드 소속이 아니라 못 했다** |
| I2 | 창고 비밀번호 설정 → 재로그인 유지 | 실기 | 통과 | `native-stage3-ware-1/-2`: PqChangeStoragePwd(새 7391)→PrChangeStoragePwd 0, DB RC627_WarehousePassword(12579) 행 생성. 재로그인 후 PqChangeStoragePwd(VerifyOld=1, old "wrong")→1(거부), (old "7391")→0(통과) = 서버가 재로그인 때 DB 에서 비밀번호를 읽어 갖고 있다. 시험 뒤 행 삭제 |
| J1 | 쥬얼 제거·강화·변환 | 실기 | 미실시 | 테스트 캐릭터 3명 인벤토리에 쥬얼 아이템 없음(정의명 '쥬얼/주얼' 검색 0건). 재료를 만들어 넣는 규칙은 불명이라 건드리지 않음 |

## 실패 상세

### D3 개인 상점 구매 (`PqBuyPersonalShopItem`)
- 재현: `AUC` 없이 `python verify-20261125\shop3.py native-stage3-live-1 <out>`(A 개설·품목 6724 가격 500·열기까지 D1 와 같고, B 가 `PqBuyPersonalShopItem`(판매자 12579, 상점칸 0, 아이템 6724, 단가 500, 수량 1, 구매자 칸 N, 상점 버전 2)). 6회 실행(`shop1..shop6`).
- 기대: PrBuyPersonalShopItem 0, 아이템이 B 에게, B 잔액 −500, 판매자에게 메일 AttachMoney 500(`BuyPersonalShopItem` 프로시저 주석).
- 실제: 버전 1 → 응답 113(버전 불일치, 상점 정보 재송신. 서버 정상 분기). 버전 2 → **응답 99**, GS `pshop_0001.log` `DBERROR(sp result = 1) : characterId 12585, BuyPersonalShopItem` (5회: 03:21:10, 03:23:16, 03:25:29, 03:26:48, 03:28:34). 이후 구매자 칸을 0, 5, 12, 29, 30 으로 바꿔도 모두 99. DB 는 변하지 않음(잔액·아이템·메일).
- 좁힌 것(실기 확인): 호출 직전 DB 상태는 `RC627_PersonalShop` 상태 1, 가격표 500, 아이템 Bonding 0·ExpireDate 2079, 구매자 잔액 2000(시험이 올림)으로 프로시저 조건을 만족. 서버가 호출한 프로시저 이름은 `dbo.BuyPersonalShopItem`(확장 이벤트 캡처: `@SellCharacterID=12579,@SellPersonalShopIDX=41339,@SellInventoryCellNo=0,@SellItemID=6724,@SellItemName=N'...` — 아이템 이름 뒤에서 캡처 문자열이 잘려 나머지 인자(`@SellItemCount, @SellPrice, @BuyCharacterID, @BuyCarInventoryIDX, @BuyInventoryCellNo`)는 **못 봤다**). 같은 상태에서 내가 인자를 `(A, 41339, 0, 6724, N'x', 1, 500, B, 구매자 차고 100001992, 칸 0)` 로 직접 호출(롤백)하면 Result 0 이다(`shopdb3.py`: 칸 0 → 0; 칸 2 → 1(버려진 변형), 차량 인벤토리 36679/36680 칸 30 → 1).
- 원인 후보(추론, 미확정): 서버가 넘기는 `@BuyCarInventoryIDX`(구매자 "차량 인벤토리")가 프로시저가 요구하는 `GarageIDX` 와 다름(프로시저는 `@BuyCarInventoryIDX <> @BuyerGarage` 면 거부), 또는 서버가 넘기는 `@SellItemCount`/`@SellPrice` 가 기대와 다름. 구매자 칸을 바꿔도 결과가 같다는 것은 칸 번호가 원인이 아님을 말한다. 확정하려면 서버 인자 캡처(이름에 포함된 문자 때문에 XE statement 가 잘림 → TDS 수준 캡처 또는 프로시저에 임시 로깅)가 필요하다. SQL 은 건드리지 않았다.
- 이전 단계 영향: 상점 개설·품목 올리기·조회는 정상이므로 구매 프로시저(`BuyPersonalShopItem`) 계약 불일치 쪽이다.

### E3 차량 선물 (`PqGiftCar`)
- 재현: `python verify-20261125\giftcar3.py native-stage3-live-1 <out> 17471`(A 가 B 의 캐릭터 이름으로 스톡 17471 선물; 해시 wstr 포함 627 본문 78바이트).
- 기대: PrGiftCar 0(또는 DB 접수), RC627_StockGift 새 행.
- 실제: PrGiftCar 결과 **2**, StockGift 행 불변(4→4). GS 로그 03:30:44 `adapt gift_car: converted 78 -> 46 bytes`(DLL 의 해시 제거 변환은 정상 동작). `db_0002.log` 03:30:44: `EXECUTE {rpc dbo.NW_GetCharacterName2CharacterInfo} @RETURN_VALUE ... @NWUserSerial @CharacterID @CharacterLevel` 직후 `DB Execute failed: -2147217900 (GlobalAccount ...)`, HRESULT 0x80040E14.
- 원인(실기 확인): GlobalAccount 에 `NW_GetCharacterName2CharacterInfo` 가 없다(`sys.procedures LIKE 'NW[_]%'` 결과는 `NW_AddGuildPlayLog` 하나뿐). 서버(KR 변형)가 받는 사람 조회에 이 이름·인자 형식(`@NWUserSerial` 포함)을 부르는데 DB 에는 `GetCharacterName2CharacterInfo(@CharacterName, @CharacterID OUT, @CharacterLevel OUT)` 만 있다. 이것은 DLL 이 아니라 **SQL 쪽 누락**이다. 같은 경로를 쓰는 `PqGiftStock` 도 같은 영향을 받을 것으로 추정(미시험).

## 하니스·시험 사고 기록
- 첫 `trade3.py` 실행은 `vl.Session` 이 `compat-login.ndjson` 을 요구해 시작 직후 실패했고, 그 전에 시험용으로 A 의 잔액 1000 과 6724(아이템 1272968)를 넣어 둔 상태였다. 해당 행을 즉시 삭제하고 잔액을 0 으로 복원했다(DB 확인).
- XE(Extended Events) 세션 `v3rpc` 를 서버 인스턴스에 잠시 만들었다가 `DROP EVENT SESSION` 으로 제거했다.
- 시험용 문자열에 끝 NUL 이 붙어 저장된 것을 관찰(`RC627_PersonalShop.ShopTitle`='verify shop\0', RC_CarInfo.NickName='vfyacq\0', RC627_WarehousePassword='7391\0'). 주입 방식(CString 길이 지정) 탓일 수도 있고 서버가 길이를 NUL 포함으로 읽는 것일 수도 있다(미조사). 영향: 창고 비밀번호를 "빈 값"으로 바꾸면 프로시저는 행을 삭제해야 하는데(설계), 서버가 `"\0"`(1글자)을 넘겨 행이 `"\0"` 로 남았다(시험 중 확인; 삭제로 정리). 실제 클라이언트의 입력이 같은 모양인지는 미확인.

## 남긴 DB 행 (삭제하지 않음; 스냅샷 `s3\snap-before.json` vs `s3\snap-after.json`)
- 차량 획득: GameDB00.RC_CarInfo 36409(CarID 102, testuser 12579), RC_CarInventoryList 41340, 41341, RC_Enchant 36409, RC_GetInventoryItem 1272978-1272980(기본 장비). 획득권(16722)은 소모.
- 개인 상점: RC627_PersonalShop(12579, 41339, 'verify shop\0', 상태 0), RC627_PersonalShopPrice(41339, 칸 0, 500), RC_CarInventoryList 41339(type 4). 상점에 올린 시험 아이템은 시험 끝에 삭제했다(`item_now`는 시험 종료 직전 위치).
- 거래: RC_Trade 293, 294, RC627_TradeDone 2행(거래 세션 1·2).
- 레이스: RC627_RacerResult 15(12585), RC_CharacterState 12585 값 1→2.
- 경매: 시험이 자체 정리(아이템·에스크로·경매·메일 삭제, 잔액 복원). 남은 경매 행 없음. (경매 번호 54, 55, 56 은 소비된 IDENTITY.)
- 잔액: 12579, 12585, 12669 모두 시험 전 값 0 으로 복원 확인. 창고 비밀번호 행은 삭제.
- 서버 로그(rc627_*.log, pshop_0001.log 등)에 이번 시험 줄이 남음.

## 정리 상태
- `native-stage3-live-1\stop` 로 서버 7종 종료, tasklist 에 서버·클라이언트·python 프로세스 0. 이전부터 떠 있던 LocalDB `sqlservr` 는 건드리지 않았다(시험 전부터 실행 중이었음).
- `rc627.ini` 없음, DLL/EXE 해시는 배치본 그대로, `native627\src\`·JS·SQL·EXE 수정 없음.

## 실행한 명령 (Git Bash; `. verify-20261125\env3.sh` 로 PYTHONPATH=frida-env + raycity-stack site-packages, PY=`C:\Program Files\Python314\python.exe`)
```
python verify-20261125\nf.py native-stage3-live-1 --with-sql-relay --keep-server
python verify-20261125\client-run.py native-stage3-live-1 native-stage3-client-1 --hold 185
AUC=12,10000,300,1200 python verify-20261125\nrun.py verify-20261124\auction-live.py native-stage3-live-1 native-stage3-auc12   (24, 48 도 같음; 음성: 12,10000,300,600 / 12,10000,500,1200)
python verify-20261125\trade3.py native-stage3-live-1 native-stage3-trade1 ; ... native-stage3-trade2 --wrong-hash
python verify-20261125\shop3.py native-stage3-live-1 native-stage3-shop1..6   (ITEM 환경변수 선택)
python verify-20261125\shopdb3.py ; xe3.py start/read/stop
python verify-20261125\nrun.py verify-20261124\acq-test.py native-stage3-live-1 native-stage3-acq 16722 17471 102
python verify-20261125\giftcar3.py native-stage3-live-1 native-stage3-giftcar 17471
python verify-20261125\ware3.py native-stage3-live-1 native-stage3-ware
python verify-20261125\mission3.py native-stage3-live-1 native-stage3-mission1 1
python verify-20261125\fmt3.py native-stage3-live-1 native-stage3-fmt
python verify-20261125\nrun.py --mod verify-live-multiplayer native-stage3-live-1 native-stage3-chat --chat
python verify-20261125\race2.py native-stage3-live-1 native-stage3-race1   (+ cmd20/21/22.py 복사, quit 파일로 종료)
touch native-stage3-live-1\stop
```

## 남은 것 / 호출자에게
1. **SQL**: `GlobalAccount.dbo.NW_GetCharacterName2CharacterInfo`(인자: `@RETURN_VALUE`, 이름, `@NWUserSerial`, `@CharacterID`, `@CharacterLevel`)를 서버가 부른다. 없어서 차량 선물(과 아마 PqGiftStock)이 거절된다.
2. **SQL/서버 인자**: `BuyPersonalShopItem` 호출 인자를 확정해야 한다(구매자 차량 인벤토리 값이 GarageIDX 인지 등). 서버 쪽 인자 로깅 없이는 위 후보까지만 좁혀졌다.
3. 거래 해시는 하니스가 계산한 것이다. 실제 클라이언트 UI 로 거래를 눌러 확인하는 시험이 남아 있다(서식·키·seq 는 같게 맞췄다).
4. 미션 수락 이후(MrAccept 등), OcParamCar 48슬롯 실행, PcGetCarUpgradeInfo, QqTalkNpc, RUN(다음 시작 00:00), 쥬얼, 길드 소속 캐릭터의 길드 프로시저는 미실시/미검증이다.
5. 화면은 하나도 확인하지 못했다(거래 창, 상점 창, 경매 확인창, 획득 화면 모두).
