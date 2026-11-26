# SQL 3차 작성 (wave 3): 소지금 유형, 스텁 구현, 미작성 프로시저, 퀘스트·미션 표본

작성: 2026-11-25. 상태: **작성됨, 설치하지 않음, 실기 미검증.** 서버가 호출해 본 것은 없다. 공유 LocalDB `(localdb)\RC627H231127`에는 SELECT, 카탈로그 조회, `SET PARSEONLY ON` 구문 검사만 했다(설치기 dry-run 포함). 그 인스턴스에 DDL·DML·`--apply`는 하지 않았다. 서버·클라이언트는 띄우지 않았고 DROP·TRUNCATE·복원은 없으며, 테스트 계정(testuser, testuserkr)과 캐릭터 12579·12585 데이터는 읽지도 쓰지도 않았다. `native627\`은 건드리지 않았다.

실행 검증은 **별도 사설 LocalDB 인스턴스**에서 했다. `RC627W3Scratch`와 `RC627W3Fresh`는 `RC627H231127`의 스키마(테이블·PK·기본값·뷰·함수·프로시저, 호환성 수준 100/100/100/140/140/100)와 GameDefinition 데이터를 복제한 것이다(복제 도구는 임시 폴더의 스크립트, 데이터 파일도 임시 폴더). 이 두 인스턴스는 공유 인스턴스와 무관하며 지워도 된다(`sqllocaldb delete`는 하지 않았다). 거기서 확인한 것은 "구문·이름 해석·시험 호출이 통과한다"이지 "서버가 정상 동작한다"가 아니다. 복제에는 사용자 정의 테이블 형식 2개(`RC627_TransformMaterials/Products`)와 일부 오래된 프로시저가 빠져 있어 이 둘에 의존하는 `SetItemTransform`·`SetSingleItemTransform`은 시험하지 않았다(이번 파일은 건드리지 않음).

## 1. 만든 파일 (모두 `WORK` = `runtime-627-headless-20261123-112708`)

| 파일 | 내용 |
| --- | --- |
| `money-types627.sql` | `SetCharacterMoney`(모든 MoneyType), `SetCharacterMileage`·`SetCarMileage`(bigint), `SetCharacterStartPos`(real). GameDB00 4개 |
| `worklist-new627-a.sql` | 캐시 상점 AS/GS/ME/NW/NY, 랜덤 캡슐 구매, 발행사 로그인, 쿠폰 정보, 소소한 GameDB00/GameStat. 59개 + 보조 프로시저(작성: 포크 A, 아래 4절) |
| `stub-impl627.sql` | 스텁 42개 구현(Login/LogOut, 딜 계열, 능력치 포인트, 캡슐 보상, 쿠폰 사용, 경매 복구, 보고서 갱신 등) |
| `worklist-new627-b.sql` | GM 감사 보고서, 트랙 랭킹 초기화, 호출 경로 없는 3개 |
| `worklist-new627-c.sql` | 길드 스킬 되돌리기 3개, 페이스북 3개, 잠금 사용자 목록 |
| `quest-mission-sample627.sql` | 퀘스트 10개·미션 5개 표본(데이터) + 계약 형식이 틀린 정의 프로시저 4개 |
| `live-fixes627c.sql` | 실기 실패 2건 수정(9절): 없던 `NW_` 프로시저 8개 + `BuyPersonalShopItem` 재작성 |
| `install-recovery-wave3.py` | 위 7개를 한 번에 다루는 설치기(기본 dry-run). 보조: `wave3_common.py`, `wave3_verify_<파일>.py` 7개(행동 시험), `wave3-prior-hashes.json`(교체될 정의의 설치 전 해시) |

"파일마다 설치기"가 아니라 설치기 하나가 여섯 파일을 다룬다(`--file <이름>`으로 하나씩 가능). 기존 설치기(`install-recovery-contract-fixes627b.py`)의 계약 대조·시험 도구를 그대로 가져다 쓴다.

### 설치기 규칙
- 기본은 dry-run: 모든 프로시저 머리글을 계약 CSV(GS·에이전트·CenterServer 세 종류)와 대조, 모든 배치를 PARSEONLY로 구문 검사, 설치된 정의의 해시를 `wave3-prior-hashes.json`과 비교. 실제 결과: **129개 프로시저 전부 계약 일치·구문 통과, 설치 전 해시 일치(교체 54개, 신규 75개)**.
- 설치는 `--apply --servers-stopped`(공유 인스턴스). DB마다 한 트랜잭션: 교체될 정의를 `verify-20261125\pre-install-defs-wave3\<파일>.<DB>.<프로시저>.sql`에 저장 → 해시 확인 → 파일 순서대로 배치 실행(`CREATE OR ALTER`, 표는 `IF OBJECT_ID ... IS NULL`) → 설치된 프로시저를 계약과 대조(`sys.parameters`·첫 결과셋) → savepoint 안에서 서버 SQL 로그인으로 프로시저마다 시험 호출(계약 인자 순서, 필요한 RETURN 0, NULL OUTPUT 없음, 결과 열 수) + 파일의 행동 시험 → 롤백 → 커밋. 오류는 DB 전체 롤백.
- 파괴적인 `ResetTrackRanking`은 공유 인스턴스에서 시험 호출하지 않고, 그 행동 시험도 `RC627_CharacterTrack`에 행이 이미 있으면 건너뛴다.
- `--instance <이름>`으로 다른 LocalDB 인스턴스에 같은 절차를 돌릴 수 있다(내가 시험에 쓴 방식). 이번에 **하지 않은 것: 공유 인스턴스 `--apply`**.

### 설치 순서
`money-types627` → (`ray-cash627.sql`, 다른 에이전트 파일·자기 설치기) → `worklist-new627-a` → `stub-impl627` → `worklist-new627-b` → `worklist-new627-c` → `quest-mission-sample627` → `live-fixes627c`(설치기 기본 순서; ray-cash627은 이 설치기의 목록에 없다). `live-fixes627c`는 `GameDB00.RAY_SpendCash`가 있어야 하며 없으면 설치기가 거절한다. `live-fixes627c`는 A 파일의 같은 이름 `NW_` 프로시저(캐시를 차감하지 않고 기록만 하던 판)를 덮으므로 반드시 A보다 뒤에 둔다. 순서가 중요한 이유: `stub-impl627`의 `SetCapsuleReward_Item`·`ChkExistRandomCapsuleReward`·`SetUseCoupon`이 A 파일이 만드는 `GameEvent.RC627_CapsuleReward`, `GameCoupon.RC627_CouponUse` 등을 읽는다(처음 `stub`을 먼저 돌리자 시험 호출이 이 때문에 실패했고, 순서를 바꿔 해결). 실패해도 DB 단위로 롤백된다.

## 2. 소지금 MoneyType (작업 1)

- 설치된 `GameDB00.SetCharacterMoney`는 590 백업과 같은 글이며 `@MoneyType = 12`일 때만 잔액을 바꾸고 나머지는 현재 잔액만 돌려준다(`정적 확인`: `sys.sql_modules`의 정의와 `RC590Pristine`의 정의를 직접 읽음).
- 서버 쪽 계약(`contracts-part1.md` 74절, `handlers-part1/2.md`): `UserInfo::updateMoney`(GS `0x00533B80` → `0x0052E9B0`)가 호출하며, `@MoneyAmount`는 부호 있는 변화량, `@RetCharacterMoney`는 서버가 세션(CharacterInfo+48)에 되돌려 저장하는 잔액, RETURN 0 필수(아니면 ForcedLogOut 4188 등). `@MoneyType`은 사유 코드다. 핸들러에서 수집한 값: 3(빙고 보상 +), 4(메모리 누적분 일괄 반영, PqLeaveField 등), 5(주유 −), 8(창고 인출 수수료 −), 9(−Amount), 12(익스트림), 15, 142(매치 참가비 −), 143(매치 환불 +, `features\05-match-refund.md`, 임의), 161(627 추가). `native-module-interface.md`는 "기존 3,4,5,8,9,15,142 사용 중"이라고 적는다. 이 지점은 정적 확인이지만 호출 경로 전체를 실행한 것은 아니다.
- 구현: 모든 유형이 변화량을 적용한다. **임의 규칙**: 잔액을 0 ~ 2147483647로 자른다(열이 int), 없는 캐릭터는 `@RetCharacterMoney=0`, RETURN 0(설치본도 0). 시험(사설 인스턴스): 3·4·5·8·9·12·15·142·143·161 각각 잔액이 증감, 하한 0, 상한 2147483647, 알 수 없는 캐릭터.
- 같은 모양("일부 유형만 처리") 점검: GameDB00·GlobalAccount·GameEvent·GameStat·GameDefinition의 `Set*`/`Add*` 정의 전체에서 `@...Type|Source|Kind|Reason = <숫자>` 분기를 찾았다. 해당하는 것은 `SetCharacterMoney` 하나뿐(나머지는 `AddSkill`, `SetGuildOilTax`(UpdateSource 151/152, 정상 분기), `AddGuildMember`, `AddDiceCount`, `AddMotorShowRecommendLog`로 모두 의도된 분기). `SetCharacterRP`, `SetCharacterLevelInfo`, `SetCarLevelInfo`는 모든 값에서 변화량을 적용한다(경험치 문제 없음). 같이 고친 것은 형식 문제 3건: `SetCharacterMileage`·`SetCarMileage`의 `@...Mileage`가 int여서 큰 변화량에 산술 오버플로(계약 bigint), `SetCharacterStartPos`의 좌표가 int여서 소수가 잘려 저장됨(계약 real; 열은 decimal(18,6)).
- 마일리지는 이제 0 미만으로 내려가지 않는다(임의). `SetCharacterRP`의 `AccumulatedRP`(양수일 때 누적 여부)는 계약에 없어 그대로 둠.

## 3. 파일별 프로시저와 근거

계약 행 표기: `GS#n` = `contracts-gs-*.csv`의 idx, `RA#/MA#/AA#n` = 에이전트 uid, `CS#n` = `10-server580\CenterServer\db-contracts.csv`의 행 번호. 590 열은 `RC590Pristine`에서 같은 이름이 있는지와 본문이 스텁인지(DML·FROM이 없음)를 본 것: 590 원본에 실제 로직이 있는 것은 소지금·마일리지 계열뿐이어서 나머지는 "590 원본 따름"이 아니라 계약 형태 + 임의 규칙이다. "Installed now"는 현재 공유 DB에 같은 이름이 있어 정의가 교체되는지를 뜻한다.

### money-types627.sql

| DB | Procedure | Contract rows | Installed now | 590 backup | Notes |
| --- | --- | --- | --- | --- | --- |
| GameDB00 | `SetCharacterMoney` | GS#74 | replaces a definition | has logic | |
| GameDB00 | `SetCharacterMileage` | GS#69 | replaces a definition | has logic | |
| GameDB00 | `SetCarMileage` | GS#77 | replaces a definition | has logic | |
| GameDB00 | `SetCharacterStartPos` | GS#71 | replaces a definition | has logic | |

### worklist-new627-a.sql

| DB | Procedure | Contract rows | Installed now | 590 backup | Notes |
| --- | --- | --- | --- | --- | --- |
| GlobalAccount | `RC627_CashSpend` | helper (no contract row) | new | absent | |
| GlobalAccount | `RC627_CashRecord` | helper (no contract row) | new | absent | |
| GlobalAccount | `RC627_PublisherResolve` | helper (no contract row) | new | absent | |
| GlobalAccount | `AS_GetCashBalance` | GS#281 | replaces a definition | has logic | |
| GlobalAccount | `GS_GetCashBalance` | GS#293 | new | absent | |
| GlobalAccount | `ME_GetCashBalance` | GS#302 | new | absent | |
| GlobalAccount | `NY_GetCashBalance` | GS#312 | new | absent | |
| GlobalAccount | `ChkExistCashItemStockID` | GS#274 | new | absent | |
| GlobalAccount | `NW_AddCashItemErrorLog` | GS#37 CS#9 | new | absent | |
| GlobalAccount | `AS_BuyCashCharacterName` | GS#286 | new | absent | |
| GlobalAccount | `GS_BuyCashCharacterName` | GS#297 | new | absent | |
| GlobalAccount | `ME_BuyCashCharacterName` | GS#308 | new | absent | |
| GlobalAccount | `NW_BuyCashCharacterName` | GS#252 | new | absent | |
| GlobalAccount | `NY_BuyCashCharacterName` | GS#318 | new | absent | |
| GlobalAccount | `AddAccount` | GS#121 | new | absent | |
| GlobalAccount | `InitFromLocal` | GS#120 | new | absent | |
| GlobalAccount | `InitFromPmang` | GS#119 | new | absent | |
| GlobalAccount | `InitFromME` | GS#301 | new | absent | |
| GlobalAccount | `InitFrom9You` | GS#311 | new | absent | |
| GlobalAccount | `GS_GetLockState` | GS#292 | new | absent | |
| GlobalAccount | `GetAccountID2NWUserSerial` | GS#242 | new | absent | |
| GlobalAccount | `NW_GetCharacterName2CharacterInfo` | GS#136 | new | absent | |
| GlobalAccount | `NW_SetFriendCharacterName` | GS#253 | new | absent | |
| GlobalAccount | `GetNWFriendList` | GS#139 | new | absent | |
| GameDB00 | `AddRoadFightLog` | GS#152 | new | absent | |
| GameDB00 | `RC627_CashCharge` | helper (no contract row) | new | absent | |
| GameDB00 | `RC627_CashBalanceOf` | helper (no contract row) | new | absent | |
| GameDB00 | `RC627_GrantCashItem` | helper (no contract row) | new | absent | |
| GameDB00 | `GS_BuyCashItem` | GS#296 | new | absent | |
| GameDB00 | `GS_BuyCashPersonalShop` | GS#295 | new | absent | |
| GameDB00 | `GS_BuyCashInventory` | GS#294 | new | absent | |
| GameDB00 | `GS_BuyCashCar` | GS#298 | new | absent | |
| GameDB00 | `ME_BuyCashItem` | GS#305 | new | absent | |
| GameDB00 | `ME_BuyCashPersonalShop` | GS#304 | new | absent | |
| GameDB00 | `ME_BuyCashInventory` | GS#303 | new | absent | |
| GameDB00 | `ME_BuyCashCar` | GS#306 | new | absent | |
| GameDB00 | `NW_BuyCashPersonalShop` | GS#270 | new | absent | |
| GameDB00 | `NW_BuyCashInventory` | GS#220 | new | absent | |
| GameDB00 | `NY_BuyCashItem` | GS#315 | new | absent | |
| GameDB00 | `NY_BuyCashPersonalShop` | GS#314 | new | absent | |
| GameDB00 | `NY_BuyCashInventory` | GS#313 | new | absent | |
| GameDB00 | `NY_BuyCashCar` | GS#316 | new | absent | |
| GameDB00 | `AS_GiftCashItem` | GS#288 | new | absent | |
| GameDB00 | `GS_GiftCashItem` | GS#299 | new | absent | |
| GameDB00 | `ME_GiftCashItem` | GS#309 | new | absent | |
| GameDB00 | `NW_GiftCashItem` | GS#276 | new | absent | |
| GameDB00 | `NY_GiftCashItem` | GS#319 | new | absent | |
| GameDB00 | `AS_BuyCashInventory` | GS#282 | replaces a definition | stub | |
| GameEvent | `AS_BuyRandomCapsule` | GS#285 | new | absent | |
| GameEvent | `GS_BuyRandomCapsule` | GS#290 | new | absent | |
| GameEvent | `ME_BuyRandomCapsule` | GS#307 | new | absent | |
| GameEvent | `NW_BuyRandomCapsule` | GS#326 | new | absent | |
| GameEvent | `NY_BuyRandomCapsule` | GS#317 | new | absent | |
| GameEvent | `BuyRainRandomCapsule` | GS#324 | new | absent | |
| GameEvent | `BuyRPRandomCapsule` | GS#325 | new | absent | |
| GameStat | `ChkFirstInstall` | GS#134 | new | absent | |
| GameCoupon | `GetIssueCouponIDXCouponInfo` | GS#374 | new | absent | |

New tables: `GlobalAccount.dbo.RC627_CashLog`, `GlobalAccount.dbo.RC627_CashErrorLog`, `GlobalAccount.dbo.RC627_PublisherAccount`, `GameDB00.dbo.RC627_RoadFightLog`, `GameEvent.dbo.RC627_CapsuleMachine`, `GameEvent.dbo.RC627_CapsuleReward`, `GameStat.dbo.RC627_FirstInstall`, `GameCoupon.dbo.RC627_Coupon`, `GameCoupon.dbo.RC627_CouponReward`, `GameCoupon.dbo.RC627_CouponUse`

### stub-impl627.sql

| DB | Procedure | Contract rows | Installed now | 590 backup | Notes |
| --- | --- | --- | --- | --- | --- |
| GlobalAccount | `Login` | GS#122 | replaces a definition | stub | |
| GlobalAccount | `LogOut` | GS#111 GS#280 GS#289 GS#300 GS#310 | replaces a definition | stub | |
| GlobalAccount | `SetAntiAddictTime` | GS#260 | replaces a definition | absent | |
| GlobalAccount | `GetBonusTime` | GS#1, RA#33 | replaces a definition | stub | |
| GlobalAccount | `GetIPList` | CS#4 | replaces a definition | stub | |
| GlobalAccount | `RecoveryGuildPointDecrease` | RA#29 | replaces a definition | stub | |
| GameDefinition | `GetCarSkill` | GS#413, MA#63 | replaces a definition | stub | |
| GameDefinition | `GetCountryRelease` | GS#47 | replaces a definition | stub | |
| GameDefinition | `GetDealItemList` | GS#400, GS#83 | replaces a definition | stub | |
| GameDefinition | `GetDealItemReward` | GS#401 | replaces a definition | stub | |
| GameDefinition | `GetDealSellItemList` | GS#398 | replaces a definition | stub | |
| GameDefinition | `GetDealShopList` | GS#396 | replaces a definition | stub | |
| GameDefinition | `GetDealShopPolList` | GS#397 | replaces a definition | stub | |
| GameDefinition | `GetOJTLevelRatioList` | GS#348 | replaces a definition | stub | |
| GameDefinition | `GetJunctionList` | RA#9 | replaces a definition | stub | |
| GameDefinition | `GetJunctionChainList` | RA#11 | replaces a definition | stub | |
| GameDefinition | `GetJunctionSpline` | RA#10 | replaces a definition | stub | |
| GameDB00 | `RC627_AddAbilityPoint` | helper (no contract row) | new | absent | |
| GameDB00 | `AddAbilityPoint` | GS#337 | replaces a definition | stub | |
| GameDB00 | `AddAbilityPointFromQuest` | GS#156 | replaces a definition | stub | |
| GameDB00 | `AddMission` | GS#151 | replaces a definition | stub | |
| GameDB00 | `SetTutorialLog` | GS#342 | replaces a definition | stub | |
| GameDB00 | `SetGameOption_Tip` | GS#81 | replaces a definition | stub | |
| GameDB00 | `SetInventoryErrorState` | GS#148 | replaces a definition | stub | |
| GameDB00 | `LeaveGame` | GS#117 | replaces a definition | stub | |
| GameDB00 | `GetCharacterStateRename` | GS#130 | replaces a definition | absent | |
| GameDB00 | `ChkExistCarID` | GS#277 | replaces a definition | stub | |
| GameDB00 | `DelExpireRentCar` | GS#138 | replaces a definition | stub | |
| GameDB00 | `GetDealClientList` | GS#82 | replaces a definition | stub | |
| GameDB00 | `SetQuestReward_DealClient` | GS#155 | replaces a definition | stub | |
| GameDB00 | `GetDealItemList` | GS#400, GS#83 | replaces a definition | stub | |
| GameDB00 | `GetDealInventory` | GS#137 | replaces a definition | stub | |
| GameDB00 | `AddSkillUsingWithMoney` | GS#99 | replaces a definition | stub | |
| GameDB00 | `ChkExistRandomCapsuleReward` | GS#322 | replaces a definition | stub | |
| GameDB00 | `SetCapsuleReward_Item` | GS#323 | replaces a definition | stub | |
| GameDB00 | `GetAuctionSellLog` | AA#11 | replaces a definition | stub | |
| GameDB00 | `GetAuctionBuyLog` | AA#12 | replaces a definition | stub | |
| GameDB00 | `SetUseCoupon` | GS#375 | replaces a definition | stub | |
| GameEvent | `GetRandomCapsuleRewardList` | GS#321 | replaces a definition | stub | |
| GameEvent | `DelRandomCapsuleReward` | GS#320 | replaces a definition | stub | |
| GameEvent | `GetRandomCapsuleCount` | CS#3, GS#10 | replaces a definition | stub | |
| GameEvent | `InitRandomCapsuleMachine` | GS#8 CS#1 | replaces a definition | stub | |
| GameStat | `UpdateGameDayReport` | CS#12 | replaces a definition | stub | |
| GameStat | `UpdateGameSummaryReport` | CS#13 | replaces a definition | stub | |

New tables: `GlobalAccount.dbo.RC627_AccountSession`, `GlobalAccount.dbo.RC627_AntiAddict`, `GlobalAccount.dbo.RC627_BonusTime`, `GlobalAccount.dbo.RC627_ICafeIP`, `GameDefinition.dbo.RC627_DealItem`, `GameDefinition.dbo.RC627_OJTLevelRatio`, `GameDefinition.dbo.RC627_Junction`, `GameDefinition.dbo.RC627_JunctionChain`, `GameDefinition.dbo.RC627_JunctionSpline`, `GameDB00.dbo.RC627_MissionLog`, `GameDB00.dbo.RC627_TutorialLog`, `GameDB00.dbo.RC627_ConnLog`, `GameDB00.dbo.RC627_GameOption`, `GameDB00.dbo.RC627_InventoryError`, `GameDB00.dbo.RC627_RenameRequired`, `GameDB00.dbo.RC627_DealClient`, `GameDB00.dbo.RC627_DealInventory`, `GameStat.dbo.RC627_GameDayReport`, `GameStat.dbo.RC627_GameSummaryReport`

### worklist-new627-b.sql

| DB | Procedure | Contract rows | Installed now | 590 backup | Notes |
| --- | --- | --- | --- | --- | --- |
| GlobalAccount | `GetCashChargeAmount` | GS#246 | new | absent | |
| GlobalAccount | `GetCashItemAmount` | GS#245 | new | absent | |
| GameDB00 | `SetApplyEventFromItem` | GS#178 | new | absent | |
| GameDB00 | `SetItemTransformExpireDate` | GS#259 | new | absent | |
| GameEvent | `GetCouponRewardAmount` | GS#247 | new | absent | |
| GameEvent | `ResetTrackRanking` | RA#31 | new | absent | |
| GameEvent | `SetEventReset` | GS#180 | new | absent | |
| GameStat | `GetGameConcurrentUser` | GS#244 | new | absent | |
| GameStat | `GetGameDayReport` | GS#250 | new | absent | |
| GameStat | `GetDayReport` | GS#249 | new | absent | |
| GameStat | `GetGameSummaryReport` | GS#251 | new | absent | |
| GameStat | `RSP_DW_GetRaycityLog` | GS#243 | new | absent | |

New tables: `GlobalAccount.dbo.RC627_CashCharge`, `GameEvent.dbo.RC627_CharacterTrackArchive`, `GameEvent.dbo.RC627_EventApplicationArchive`, `GameStat.dbo.RC627_GameDayReport`, `GameStat.dbo.RC627_GameSummaryReport`

### worklist-new627-c.sql

| DB | Procedure | Contract rows | Installed now | 590 backup | Notes |
| --- | --- | --- | --- | --- | --- |
| GlobalAccount | `GS_GetLockUserList` | CS#6 | new | absent | |
| GlobalAccount | `UndoGuildSkill` | MA#54 | new | absent | |
| GlobalAccount | `UndoAllGuildSkill` | MA#53 | new | absent | |
| GlobalAccount | `UndoGuildSkillImprove` | MA#55 | new | absent | |
| GameEvent | `AddFacebook` | MA#65 | new | absent | |
| GameEvent | `GetFacebook` | MA#67 | new | absent | |
| GameEvent | `SetFacebook` | MA#66 | new | absent | |

New tables: `GameEvent.dbo.RC627_Facebook`

### quest-mission-sample627.sql

| DB | Procedure | Contract rows | Installed now | 590 backup | Notes |
| --- | --- | --- | --- | --- | --- |
| GameDefinition | `GetNpcResList` | GS#6, RA#52 | replaces a definition | has logic | |
| GameDefinition | `GetQuestNPCSlotList` | GS#368 | replaces a definition | has logic | |
| GameDefinition | `GetMissionOJTList` | GS#346 | replaces a definition | has logic | |
| GameDefinition | `GetAreaList` | GS#353 | replaces a definition | has logic | |

### live-fixes627c.sql

| DB | Procedure | Contract rows | Installed now | 590 backup | Notes |
| --- | --- | --- | --- | --- | --- |
| GlobalAccount | `NW_GetCharacterName2CharacterInfo` | GS#136 | new | absent | |
| GlobalAccount | `NW_AddCashItemErrorLog` | GS#37 CS#9 | new | absent | |
| GlobalAccount | `NW_SetFriendCharacterName` | GS#253 | new | absent | |
| GlobalAccount | `NW_BuyCashCharacterName` | GS#252 | new | absent | |
| GameDB00 | `BuyPersonalShopItem` | GS#410 | replaces a definition | absent | |
| GameDB00 | `NW_BuyCashPersonalShop` | GS#270 | new | absent | |
| GameDB00 | `NW_BuyCashInventory` | GS#220 | new | absent | |
| GameDB00 | `NW_GiftCashItem` | GS#276 | new | absent | |
| GameEvent | `NW_BuyRandomCapsule` | GS#326 | new | absent | |

New tables: `GlobalAccount.dbo.RC627_CashErrorLog`, `GameDB00.dbo.RC627_PersonalShopRefusal`, `GameEvent.dbo.RC627_CapsuleMachine`, `GameEvent.dbo.RC627_CapsuleReward`

## 4. 작업 2·3·4의 판단과 임의 규칙

### 4.1 스텁 구현 (stub-impl627.sql)
요청한 5개: `AddMission`(→ `RC627_MissionLog`), `GetBonusTime`(→ `RC627_BonusTime`, 시드 없음: 진행 중 보너스 이벤트가 없다는 뜻), `GetAuctionSellLog`·`GetAuctionBuyLog`(경매 3단계 복구), `SetAntiAddictTime`(→ `RC627_AntiAddict`), `GetCharacterStateRename`(→ `RC627_RenameRequired`, 있으면 255). worklist의 `rewrite-stub` 행은 `NW_GetPCInventory` 외 전부 포함. 쿠폰 결과 8과 `PrLotteryItem` 5의 프로시저 쪽 계약:

- **쿠폰 결과 8**: `SetUseCoupon`은 같은 계정이 같은 발행 번호(`@IssueCouponIDX`)를 이미 썼으면 `@Result=8`, 소지금 변화 없음, RETURN 0을 돌려준다. 사용 기록은 `GameCoupon.RC627_CouponUse`(A 파일). 계약상 서버는 `@Result≠0`을 2로 번역한다(`GS 0x0059DA80`): 8을 클라이언트의 `stCouponExceedNumber`로 바꾸려면 EXE 쪽 매핑 한 곳이 필요하다(`features\24-coupon-8.md` F24-1, 이 작업 밖). 시험: 첫 사용은 돈·아이템 지급, 두 번째는 8·무변화. 차량 보상은 설치된 `BuyCar`(가격 0)를 쓰고 이 경로는 시험하지 않았다.
- **`PrLotteryItem` 5(빈 칸 없음)**: 프로시저 쪽에 할 일이 없다. `PqLotteryItem`은 `SetSingleItemTransform`의 `@Result`를 읽지 않고(exec 성공 + RETURN 0만 성공, `handlers-part2.md` 행 162), 보상 칸은 서버가 미리 골라 인자(`@_00_RwdInventoryCellNo` 등)로 넘기므로 DB가 "빈 칸 없음"을 판단할 수 없다. 5는 서버가 칸을 못 찾을 때 EXE가 보내야 하는 값이다(패치 영역). 설치된 `SetSingleItemTransform`은 거절하면 RETURN ≠ 0이어서 클라이언트에 실패(1)로 간다. 이번에 이 프로시저는 바꾸지 않았다.
- 능력치 포인트 유형 1/2/3의 의미는 문서에도 없다(`unresolved-part4.md`). 임의로 1=AcquirePoint, 2=ImprovePoint, 3=LegendAcquirePoint(`RC_CharacterState` 열)로 정했다. 틀리면 `RC627_AddAbilityPoint` 한 곳만 고치면 된다.
- `DelExpireRentCar`는 만료된 렌트 차(`RC627_CarExt.RentCarExpireDate ≤ 지금`)를 지운다(차, 차 인벤토리 목록·아이템, 확장 행). 만료 전이면 `@Result=1`로 아무것도 안 한다. 서버가 만료 처리 때 호출하는 프로시저라서 런타임에 지우는 문장이 있다. 테스트 캐릭터의 렌트 차가 만료되면 지워진다는 뜻이므로 시험 계정 보호가 필요하면 말해 달라.

### 4.2 새로 만든 프로시저
- A 파일(포크가 작성, 내가 정독·재실행 확인): 캐시 구매는 `RC_Account.CashBalance`를 잔액으로 쓴다(새 `RC627_CashBalance` 표를 만들지 않음: `InitFromAS`·`AS_GetCashBalance`가 같은 값을 보고하게 하려고), 구매 기록 `RC627_CashLog`, 오류 기록 `RC627_CashErrorLog`, 발행사 계정 매핑 `RC627_PublisherAccount`, 로드파이트 기록 `RC627_RoadFightLog`, 첫 설치 `RC627_FirstInstall`, 캡슐 기계·보상 `RC627_CapsuleMachine`/`RC627_CapsuleReward`, 쿠폰 `RC627_Coupon`·`RC627_CouponReward`·`RC627_CouponUse`(GameCoupon에 새 표 3개, 시험용 쿠폰 2건 시드). 아이템·차 지급은 설치된 `BuyItem`·`BuyCar`를 가격 0으로 부른다.
- 서버 기동 때 호출되어 실패하면 멈추는 정의 프로시저(`startup-definition-procs.csv`)는 이번 목록 안에서 모두 처리됐다: `GetCarSkill`, `GetCountryRelease`, `GetDeal*`(5), `GetOJTLevelRatioList`, `GetJunction*`(3, RA), `GetBonusTime`·`GetIPList`(CS), 그리고 D 파일의 네 프로시저(`GetNpcResList`, `GetQuestNPCSlotList`, `GetMissionOJTList`, `GetAreaList`).
- **데이터가 없어 비어 있는 목록(스텁이 아니라 데이터 기반)**: `GetJunctionList/ChainList/Spline`(교차점 정의가 없다. 표 3개만 만들고 시드 없음: FieldTrackMaker가 0행을 받는다), `GetIPList`(PC방 IP 없음), `GetBonusTime`(진행 중 이벤트 없음), 보고서 표(UpdateGame*Report가 채운다). "빈 결과 스텁 금지" 지시와 충돌하는 부분이라 알린다: 원본 데이터가 없어서 임의로 채우지 않았고, 채우는 방법(표에 행 삽입)만 열어 두었다. 교차점은 임의 좌표를 넣으면 필드 트랙이 잘못 만들어질 수 있어 시드하지 않았다(`미확인`: 0행에서 FieldTrackMaker가 정상 기동하는지는 RA 기동 때 verifier가 확인).
- 딜(Deal) 계열: 정의 표(`RC_GetDealShopList` 등)에 상점 1677 행이 있어 그 위에 `RC627_DealItem`(상점 1677이 파는 3개 품목 시드)을 얹었다. 열 의미(가격 계수 4개, 열 4·5, 열 6~8 문자열)는 계약에 없어 임의다.
- **만들지 못한 것: `NW_GetPCInventory`(GS#231, GameDB00).** GameDB00에 같은 이름의 **테이블** `dbo.NW_GetPCInventory`(1행)가 있어 프로시저를 만들 수 없다. 서버가 `{rpc dbo.NW_GetPCInventory}`로 부르는 것은 PC방 상태 처리 경로(`GS 0x0055B3A0`, 0x005A9610, 발행사 NW 전용)이고 실패하면 그 처리만 건너뛴다(추론). 이 테이블을 이름 변경·삭제하는 것은 기존 스키마 변경이라 호출자 결정이 필요하다. (`SetClearErrorInventory`, `SetRentCarLevelInfo`는 `trade-personalshop627.sql`, `car-ext-rent627.sql`에 이미 있어 이번 목록에서 제외.)
- 호출되지 않는 코드(db-gap 판정 `dead`): `GetDayReport`, `GetNWFriendList`, `SetApplyEventFromItem`, `SetEventReset`, `SetItemTransformExpireDate`, `GetRandomCapsuleCount`(GS#10)는 계약 형태대로 구현했지만 서버가 부르지 않으므로 실기에서 볼 것이 없다.

### 4.3 퀘스트·미션 표본 (quest-mission-sample627.sql)
퀘스트 10개(NPC 2·7·28, 캐시 `data16`), 미션 5개(`data21` 키), 한 바퀴(수락 → 목표 → 보상)는 사설 인스턴스에서 설치된 `AddQuest`·`AddQuestOJT`·`SetQuestOJT`·`SetQuestState`·`SetQuestReward_Item`을 실제로 돌려 확인했다(소지금·경험치가 오르고 아이템 지급 RETURN 0). 모든 이름·본문·보상은 임의(D10). 정의 프로시저 4개의 열 형식을 계약대로 고쳤다. 상세 ID 목록과 가정은 파일 머리글.
`미확인`: 627 클라이언트가 이 정의를 어떻게 표시하는지, 목표 유형 5(NPC 대화)가 실제로 완료되는지, 대화문 열 순서. 590 DB의 NPC ID(1000대)와 캐시 NPC ID는 서로 다른 ID 공간이다(D11 캐시 교체 때 정리 필요).

### 4.4 임의 규칙 (`features\arbitrary-rules.csv`에 올릴 것: 이 파일은 허용 범위 밖이라 올리지 않았다)
1. 소지금: 모든 MoneyType은 부호 있는 변화량; 0~2147483647로 자름; 마일리지도 0 미만 금지.
2. 계정 세션: Login이 `RC_Account.Session=1`, LogOut이 0(`RC627_AccountSession`에 기록).
3. 중독 방지 시간: 계정별 `RC627_AntiAddict`.
4. 보너스 시간: 표 `RC627_BonusTime`, 열 9~13은 배율×1000. PC방 IP: `RC627_ICafeIP`.
5. `GetCountryRelease`: 최대 레벨 50, 차량 200, 길드 수 0/0(590 값).
6. 능력치 포인트 유형 1/2/3 = Acquire/Improve/Legend.
7. 딜 시스템 표 3개와 상점 1677 시드, OJT 레벨 배율 전부 100.
8. 개명 강제 플래그 `RC627_RenameRequired`(GM이 넣음).
9. 경매 복구: 예약(State 4/5)이 `@MaxDate`보다 오래되면 반환, `GetAuctionBuyLog`가 4는 되돌리고 5는 완료.
10. 쿠폰: 계정당 발행 번호별 1회(`@Result=8`), 시험 쿠폰 2건.
11. 일·요약 보고서: `Rc_GameConcurrentUser` 표본에서 계산(`RC627_GameDayReport`/`RC627_GameSummaryReport`).
12. 캐시 모델(A 파일): 잔액=`RC_Account.CashBalance`, 구매 결과 코드 0/1/2/3, 개명 결과 1/2/3, 일회성 상품(인벤토리 확장·개인 상점), 발행사(ME·9You·Pmang) 암호 없는 로그인(계정은 첫 사용 때 `ME_<id>`로 생성), 캡슐 기계 1(레인 1,000 40% / 10,000 30% / 아이템 11948 20% / 11949 10%), 시험 쿠폰.
13. 트랙 랭킹 초기화·이벤트 초기화는 지우지 않고 보관 표로 옮김; 이벤트 신청 제한; 길드 스킬 되돌리기 규칙(서버가 보낸 GP를 환급); 잠금 사용자 = `Ban<>0 AND Session=1`; 페이스북 30일 만료.
14. 퀘스트·미션 표본의 이름·목표·보상(D에서 열거한 9항목, 파일 머리글).

## 5. 새 테이블 요약과 되돌림 주의

모든 새 테이블은 `RC627_`로 시작하며 `IF OBJECT_ID ... IS NULL`로만 만든다. 목록은 3절 각 파일 아래의 "New tables"이고, 설치 시 `RC627_`가 아닌 기존 테이블은 **변경하지 않는다**(기존 열 추가·변경 없음). 이미 있는 테이블에 행을 넣는 곳은 두 군데: D 파일(GameDefinition의 퀘스트·미션·NPC 정의 표에 `WHERE NOT EXISTS` 삽입)과 A 파일의 시드(캡슐 기계 1, 쿠폰 2건, 모두 `RC627_` 표). 기존 행의 UPDATE/DELETE는 설치 시 없다. 런타임 DELETE가 있는 프로시저: `DelExpireRentCar`, `ResetTrackRanking`(보관 후 삭제), `SetEventReset`(보관 후 삭제), `UndoGuildSkill*`, `SetItemTransformExpireDate`(원료 소모).

되돌림:
- 교체되는 54개 프로시저의 설치 전 정의는 설치기가 `verify-20261125\pre-install-defs-wave3\`에 저장한다(공유 인스턴스 설치 때만). 신규 75개와 새 테이블을 되돌리려면 DROP이 필요하다(하지 않았다).
- **다시 돌리지 말 것**: 이번에 교체되는 프로시저를 옛 정의로 되돌리는 스크립트 — `character-selection.sql`(GetCharacterInfo 등은 이미 contract-fixes로 덮였음), `provision-testuser.py`(InitFromGS/AS), `restore-character-creation.py`, 그리고 이번 파일들이 덮는 정의의 원 설치 파일(예: `quest627-*.sql`에서 `GetNpcResList` 등 4개, 해당 프로시저를 만들던 스텁 SQL 전반). 이번 파일은 다시 돌려도 안전하다(`CREATE OR ALTER`, 표는 존재 확인).
- `AS_BuyCashInventory`·`AS_GetCashBalance`·`InitFromAS` 관련 잔액: A 파일이 `RC_Account.CashBalance`를 직접 줄이므로 로그인 응답의 잔액과 같은 값이다.
- 서버 SQL 로그인이 `GameEvent`·`GameCoupon`·`GlobalAccount`를 다른 DB에서 3-파트 이름으로 읽고 쓴다(`SetUseCoupon`, `SetCapsuleReward_Item`, `ChkExistRandomCapsuleReward`, 캐시 구매의 GlobalAccount 보조 프로시저). 공유 인스턴스의 서버 로그인에 이 접근 권한이 없으면 설치기 시험이 `EXECUTE AS LOGIN` 단계에서 멈추고 DB 전체가 롤백된다(안전하지만 설치되지 않음). 사설 인스턴스는 `dbo`로 시험했으므로 이 권한 문제는 **미확인**이다.

## 6. 시험 결과 (사설 인스턴스, 정적 확인 + 시험 호출)
- dry-run(공유 인스턴스, SELECT·PARSEONLY): 129 / 129 계약 일치·구문 통과, 설치 전 해시 일치(54), 신규(75).
- `RC627W3Fresh`(깨끗한 복제)에 6개 파일을 기본 순서로 `--apply`: 전부 통과(프로시저별 시험 호출 + 행동 시험), 이어서 같은 명령을 다시 실행해 재실행 안전 확인. 증거: `kr-db-recovery-batches\wave3-RC627W3Fresh-all.json`.
- 행동 시험 범위: 소지금 유형 10종·한계값, 로그인·로그아웃·중독 방지, 길드 GP 환급, 딜 정의·소지품, 능력치 포인트, 렌트 차 만료 삭제, 유료 스킬(돈 부족 시 오류), 캡슐 보상 지급(아이템·레인), 쿠폰(돈·아이템·두 번째 8), 경매 예약 복구, 보고서, 캐시 구매·선물·캡슐·로그인(A), 길드 스킬 되돌리기, 페이스북, 이벤트·랭킹 초기화, 퀘스트 한 바퀴(D).
- **서버가 호출한 것은 없다**: 모든 항목이 "작성됨, 실기 미검증".

## 7. verifier가 실기에서 볼 지점
| 프로시저 | 볼 것 |
| --- | --- |
| SetCharacterMoney | 필드 퇴장·주유·창고 인출·빙고 보상·매치 참가비에서 소지금이 DB에 반영되고 재접속 후 같은지; PqLeaveField가 ForcedLogOut 4188 없이 끝나는지 |
| GetCountryRelease | 레벨 50, 차량 200 표시(`newUserLevelTable`·`newCarLevelTable`이 켜져 있어야 함) |
| Login / LogOut / LeaveGame | 접속·종료 후 `RC_Account.Session`, `RC627_AccountSession`, `RC627_ConnLog` 행 |
| 기동 정의 프로시저 | GS·RA·MA·AA가 기동 단계(Deal, Junction 0행 포함)에서 멈추지 않는지(`GetJunctionList` 0행 → FieldTrackMaker) |
| SetUseCoupon | 쿠폰 1회 사용 지급, 두 번째 사용에서 어떤 메시지가 나오는지(EXE 매핑 전에는 "내부 오류" 문구) |
| 랜덤 캡슐(A+stub) | 구매 → 보상 목록 → 수령 → 재접속 후 중복 지급 없음 |
| 캐시 구매(AS 경로) | 잔액 차감, 아이템·차 지급, 잔액 부족 응답; 서버가 구매 보류(`PcBuyCashPending`)에서 풀리는지(EXE 고리 필요: feature 26) |
| 경매 복구 | RA·AA가 1시간 주기로 `GetAuctionSellLog` → `GetAuctionBuyLog`를 부를 때 예약이 되돌아가는지 |
| 퀘스트·미션 표본 | 시작 마을 NPC에서 퀘스트 목록·수락·보상, 미션 목록; 표시 형식 |
| 서버 로그인 권한 | 위 5절의 3-파트 이름 접근 |

## 8. 실기 실패 2건 수정 (live-fixes627c.sql, 우선 처리)

근거: `verify-20261125
ative-stage3-live.md` D3·E3. 상태: 작성됨, 설치 안 함. 사설 인스턴스에서 설치 + 행동 시험 통과(`kr-db-recovery-batches\wave3-RC627W3Scratch-live-fixes627c.json`, `wave3-RC627W3Fresh-all.json`).

**1) 차량 선물 응답 2: `NW_GetCharacterName2CharacterInfo` 없음.** GlobalAccount에 계약(GS#136: `@CharacterName` IN, `@NWUserSerial int`, `@CharacterID int`, `@CharacterLevel smallint` OUT)대로 만들었다. KR 발행사에는 별도 사용자 번호가 없어 `NWUserSerial = AccountID`(임의). 이름이 없으면 셋 다 0(서버가 거절). `PqGiftStock`도 같은 경로를 쓴다고 추정(미시험).
DB에 없던 `NW_` 프로시저 전수(계약 CSV의 `NW_*` 13개 중 `sys.objects` 대조): `NW_AddCashItemErrorLog`, `NW_BuyCashCharacterName`, `NW_BuyCashInventory`, `NW_BuyCashPersonalShop`, `NW_BuyRandomCapsule`, `NW_GetCharacterName2CharacterInfo`, `NW_GiftCashItem`, `NW_SetFriendCharacterName`, `NW_GetPCInventory`(+ `NW_BuyCashItem`·`NW_BuyCashCar`는 ray-cash627.sql). 있는 것: `NW_AddGuildPlayLog`, `NW_GetDiceState`. **`NW_GetPCInventory`는 만들지 못했다**(같은 이름의 테이블이 있음, 4.2).
캐시 차감은 `ray-cash627.sql`의 `GameDB00.dbo.RAY_SpendCash`(계정별 `RAY_CashBalance`)를 쓴다. 결과 코드는 그 파일과 같게: 0 완료, 3 캐시 부족, 1 그 밖의 거절(개명은 서버 매핑대로 1 이름 사용 중 / 2 캐시 부족 / 3 잘못된 이름·없는 캐릭터, 캡슐은 1 부족(서버 10) / 2 그 밖(서버 9)). 원자성: 캐시 차감과 지급이 한 트랜잭션(거절하면 차감도 롤백). 인벤토리 확장·개인 상점 상품은 캐릭터당 한 번(임의). 선물은 설치된 `GiftItem`을 가격 0으로 부른다.

**2) 개인 상점 구매 응답 99: `BuyPersonalShopItem`.** 계약(GS#410, `contracts-part4.md` 410절)과 선언·본문을 대조했다. 선언은 계약과 일치(인자 12개 순서·타입·OUTPUT 위치). 서버 인자 값은 확장 이벤트가 `@SellItemName`에서 잘려 보지 못했으므로 아래는 `추론`이다. 설치본의 거절 조건 중 "구매자 칸 번호와 무관하게 항상 거절되고, 같은 상태에서 구매자 `GarageIDX`를 넘기면 성공"과 맞는 것은 하나뿐이다: `@BuyCarInventoryIDX <> 구매자 GarageIDX` → Result 1. 계약은 이 인자를 "구매자 차량 인벤토리"(구매자가 열어 둔 인벤토리: 차량 인벤토리, 확장 인벤토리, 창고 또는 차고)라고 적고 `BuyItem`은 같은 값을 그렇게 받아들인다. 수정: 대상 인벤토리의 크기를 `BuyItem`과 같은 방식으로 구한다(차고·창고 = 캐릭터 인벤토리 크기, 확장 인벤토리 = 44, 차량 인벤토리 = 그 차의 `CarInventorySize`; 구매자의 것이 아니면 거절). 나머지 본문은 설치본 그대로. 사설 시험: 차고 ID와 차량 인벤토리 ID로 구매 성공(아이템 이동, 판매자 메일), 구매자 것이 아닌 인벤토리·범위 밖 칸은 Result 1.
**거절 기록**: 모든 거절은 `GameDB00.RC627_PersonalShopRefusal`(인자 전부 + 거절 이유 문구)에 한 행을 남긴다. 위 추정이 틀려 다시 99가 나면 그 표의 `Reason`이 어느 조건인지 알려 준다(예: `price differs from the shop price list`, `target inventory is not an inventory of the buyer`). 이 표는 새 `RC627_` 표이며 프로시저 본문에서만 쓴다.
`verifier`가 볼 지점: 같은 시험(`shop3.py`)을 다시 돌려 PrBuyPersonalShopItem 0, 구매자 아이템·잔액 −500, 판매자 메일 500; 실패하면 `RC627_PersonalShopRefusal`의 마지막 행.
설치: `python install-recovery-wave3.py --file live-fixes627c`(dry-run), 서버가 꺼진 뒤 `--apply --servers-stopped`; ray-cash627.sql이 먼저 설치되어 있어야 한다(설치기가 확인). 되돌림: `BuyPersonalShopItem`의 설치 전 정의는 설치기가 `verify-20261125\pre-install-defs-wave3\`에 저장; 새 `NW_` 프로시저와 표는 DROP 필요(하지 않음).

## 9. 못 한 것, 남은 것
- 프로시저: `NW_GetPCInventory`(위 4.2) 1개. 그 밖의 'new'·'rewrite-stub' 행은 모두 어떤 WORK .sql에 정의가 있다(작업 끝에 db-gap 두 worklist를 WORK 전체 .sql과 대조: 미충족 1개). 이번 범위 밖으로 남긴 것: P0 '고침' 행 중 `GetBlockKeywordList`(결과 열 1개, 계약 2개 nvarchar; 서버 기동 때 부름 — 같은 방식으로 한 줄 고치면 된다. 작성하지 않았다).
- 서버 EXE 쪽이 필요한 것(이 작업 밖): 쿠폰 8 매핑(`GS 0x0059DA80`), 로또 5(빈 칸 없음), 캐시 구매 보류 완결 고리(feature 26 F26-1~5), 경매 SellFee 불일치 등(`sql-contract-fixes.md` 8절).
- 소지금 이외 `SetCharacterRP`의 누적 RP 규칙은 계약에 없어 손대지 않았다.
- 옛 설치기 `install-recovery-event-purchases627.py:75`의 알려진 문제는 그대로.
