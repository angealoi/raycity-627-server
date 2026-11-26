# SQL 설치 결과 (2026-11-25, LocalDB `(localdb)\RC627H231127`)

상태: **설치됨, 프로시저 계약 형태와 설치기 시험(롤백) 통과. 서버가 실제로 호출해 본 것은 없음(실기 미검증).** 서버는 설치 전 `tasklist`로 GameServer/CenterServer/*Agent 프로세스가 없음을 확인했다. 서버·클라이언트는 띄우지 않았고 DROP/TRUNCATE/복원 없음, `native627\src\` 미접촉.

## 묶음별 결과 (설치한 순서)

| # | 묶음 | 결과 | DB 객체 | 새 테이블 | 증거 |
|---|---|---|---|---|---|
| 1 | contract-fixes627b | 성공 | 18개 ALTER (GlobalAccount 6, GameDB00 8, GameDefinition 4) | 없음 | `kr-db-recovery-batches\contract-fixes-b.json`, 설치 전 정의 `verify-20261125\pre-install-defs-b\` |
| 2 | auction-salefee627 | 성공 | AuctionSellItem 1개 | 없음 | `auction-salefee.json` |
| 3 | gift-accept627 | 성공 | 6개 (AcceptGiftInventory 등) | 없음 | `gift-accept.json` |
| 4 | trade-personalshop627 | 성공(1차 실패 후 시험 수정, 아래) | 19개 | RC627_PersonalShop, RC627_PersonalShopPrice, RC627_TradeDone, RC627_TradeWait | `trade-personalshop.json` |
| 5 | guild-membership627 | 성공 (1번 뒤) | 17개 정의 (GameDB00 5 + GlobalAccount 12 계약 검증) | GameDB00: RC627_GuildGroup, RC627_GuildMember, RC627_GuildLeave. GlobalAccount: RC627_GuildDailyLog, RC627_GuildPlayLog, RC627_GuildBattleLog | `guild-membership*.json` |
| 6 | car-ext-rent627 | 성공(1차 실패 후 시험 수정, 아래) | 7개 | RC627_CarExt | `car-ext-rent.json` (설치 전후 RC_CarInfo/RC_Enchant/RC_CarInventoryList/RC_GetInventoryItem 행 수 불변) |
| 7 | credential627b (`native627\sql\credential627b.sql`) | 성공. 구판 credential627.sql은 설치하지 않음 | InitFromAS 1개 | 없음 | `credential627b.json` |
| 8 | 길드 기존 회원 행 이전 | **하지 않음**(아래) | | | |
| 9 | 창고 비밀번호 영구 저장 | 성공 | SetWarehousePassword, GetCharacterInfo (2개 ALTER) | GameDB00.RC627_WarehousePassword | `warehouse-password.json` |

바뀐 프로시저 합계: 18+1+6+19+17+7+1+2 (중복 제외 전 수치; 같은 프로시저를 두 번 바꾼 것은 EnterGame(1→5번)과 GetCharacterInfo(1→9번)). 새 테이블 합계: GameDB00 9개(4+3+1+1), GlobalAccount 3개.

## 설치 전 정의 백업

- 설치기 자체 백업(1, 2, 7번 및 9번의 base 경로): `WORK\verify-20261125\pre-install-defs-b\<DB>.<프로시저>.sql`.
- 3~6번과 9번의 GetCharacterInfo, 7번의 InitFromAS: `WORK\verify-20261125\pre-install-defs\<묶음>.<DB>.<프로시저>.sql`(내가 설치 직전에 `sys.sql_modules`에서 저장). 이전 단계에서 만든 `car-ext-rent627.GameDB00.GetCarExtState.sql` 한 개는 처음 잘못된 조회로 남은 것이다(정의 자체는 같다).
- 새로 만든 프로시저(백업 대상 없음)는 새 이름이라 정의 파일이 없다. 롤백하려면 해당 프로시저를 DROP하는 것이 되므로 하지 않았다.

## 설치 중 실패와 고친 것 (설치기 시험 오류, 프로시저 오류 아님)

1. **trade-personalshop627 1차 실패**: 시험 `"Two different cells shared one waiting cell"`. 원인은 시험 데이터: 앞서 대기 칸으로 옮긴 `ok_row`의 원래 칸 `c1`이 다시 비어서 `free_cells(A,1)[0]`이 `c1`을 골랐고, 같은 원래 칸이라 프로시저가 정상적으로 받아들였다. `install-recovery-trade-personalshop627.py` 228행에서 `c1`이 아닌 칸을 고르도록 수정. 1차 실패는 트랜잭션 전체 롤백(새 테이블 포함)이었고 2차에서 설치됐다. SQL 파일은 바꾸지 않았다.
2. **car-ext-rent627 1차 실패**: `"A rejected rental changed rows"`. 원인은 시험의 `snapshot = counts(cursor)`가 `ticket = item(TICKET_ITEM)`(RC_GetInventoryItem에 1행 삽입) 앞에 있어 행 수가 항상 +1이었던 것. `snapshot`을 ticket 삽입 뒤로 옮기고 실패 메시지에 행 수와 CarExt 행을 덧붙였다. SQL 파일 불변. 2차에서 설치됨.

## 자체 검증 (모두 롤백 또는 읽기 전용)

- 설치기 시험(savepoint 안에서 서버 SQL 로그인으로 실행 후 롤백): 위 묶음 전부 통과. `contract-fixes627b` 18/18 계약 일치.
- 테스트 계정 로그인 경로(모든 호출은 트랜잭션을 롤백하고 닫음, 테스트 계정 행 변화 없음):
  - `InitFromAS` testuser: 설치된 비밀번호 형식(MD5)으로 `RETURN 0`, AccountID 42576 / AccountState 5 / 날짜 열 반환. 틀린 비밀번호와 평문 형식은 출력이 비어 있다(인증 거절의 서버 해석은 `미확인`). testuserkr는 testuser의 비밀번호로 호출해 거절(출력 NULL)됨; testuserkr 자신의 비밀번호로는 호출하지 않았다.
  - `GetCharacterList` 계정 42576, 42577: 각각 1행.
  - `EnterGame` 12579, 12585: `RETURN 0`, 이름·GarageIDX·GuildIDX(0) 반환.
  - `GetCharacterInfo` 12579, 12585: `RETURN 0`, `@Result=0`, `@WarehousePassword=''`.
  - `GetStockList`: 7238행 × 9열 (계약 9열).
- 새 테이블 사용 프로시저(길드, 개인상점, 거래, 대여 차, 창고 비밀번호)는 설치기 시험이 시험 레이서(비테스트 레이서 또는 테스트 레이서의 시험 행)로 실행하고 롤백했다.

## 8번 길드 기존 회원 행 이전: 하지 않음

`guild-membership627.sql`의 설계는 "회원 테이블의 기존 행을 그대로 두고, 이미 있는 길드의 4개 그룹 행(`RC627_GuildGroup`)을 설치 때 만들되 기존 회원이 가진 그룹 번호를 그 길드의 마스터 그룹(255)으로 삼는다"이다(파일 머리글 13~14행). 설치 후 확인한 값: 길드 1의 `RC627_GuildGroup`은 `(1→255 권한 255)`, `(4→252)`, `(5→253)`, `(6→254 권한 3)`이고 회원 11204의 `IDX_GuildGroupList_Table` 행은 `(GuildIDX 1, GuildGroupIDX 1, Role 1)` 그대로다. 권한은 그룹 테이블에서 읽으므로(회원 행의 `GuildGroupRole`을 읽는 프로시저는 없음) `GuildGroupIDX 1→7`, `Role 1→255` UPDATE는 필요 없고 하면 그룹 번호가 설치된 그룹 행과 어긋난다. `CurGuildMember`도 이미 1이다. `RC627_GuildMember`에는 11204 행이 없다. 가입일이 없는 회원은 `ChkGuildJoinDate`가 32767일(추방 제한 없음), 목록은 LEFT JOIN으로 처리하므로 가입일을 지어내 넣지 않았다. `specs-20261124\guild-membership.md` 323행의 이전 작업은 그 문서가 가정한 "결정식 그룹" 설계용이고 설치된 설계와 다르다. 기존 행은 UPDATE하지 않았으므로 백업 대상도 없다. (필요하면 `RC627_GuildMember`에 11204 행을 넣어 가입일을 정할 수 있다: 호출자 결정.)

## 9번 창고 비밀번호

- 계약: `SetWarehousePassword(@CharacterID int, @WarehousePassword nvarchar IN)` GS 0x005D9BA0, 호출 0x0059B400(PqChangeStoragePwd), 결과셋 없음, RETURN은 읽지 않음, 키는 CharacterID (`contracts-gs-merged.csv` idx 222). 읽는 쪽은 별도 프로시저가 아니라 **`GetCharacterInfo`의 7번째 인자 `@WarehousePassword nvarchar(40) OUTPUT`**(idx 58, GS 0x52F0E0의 캐릭터 적재)이다. 계약 CSV에 `Warehouse` 이름의 짝 프로시저는 이 둘뿐이다(`정적 확인`: CSV 대조).
- 구현: `warehouse-password627.sql` + `install-recovery-warehouse-password627.py`. 새 테이블 `GameDB00.dbo.RC627_WarehousePassword(CharacterID int PK, WarehousePassword nvarchar(40) NOT NULL, UpdatedAt datetime)`. 열 이름은 요청의 "PasswordHash/값" 가운데 값으로 했다. 서버가 평문을 비교하므로 해시로 저장하면 돌려줄 수 없다(`추론`: 서버가 메모리의 값과 입력을 직접 비교한다는 계약 문구). `SetWarehousePassword`는 서명·결과셋 없음·RETURN(0 실행, 1 캐릭터 없음)을 그대로 두고 upsert하며, 빈 문자열이면 행을 지운다. 40자를 넘으면 40자로 자른다(읽는 쪽 길이). `GetCharacterInfo`는 `@WarehousePassword = ''` 한 곳만 `RC627_WarehousePassword` 조회(없으면 `N''`)로 바꿨고 나머지(42개 인자 순서·타입, 값 대입, `@Result`, `RETURN 0`)는 설치된 정의 그대로다.
- 시험(롤백): 행 없음→빈 값, 저장→읽기 일치(한글 포함), 재설정은 행 하나, 60자→40자, 빈 값→행 삭제, 없는 캐릭터→RETURN 1. 테스트 계정에는 쓰지 않았다(비테스트 레이서 사용). 설치 후 테이블은 비어 있다.
- 계약 밖으로 내가 정한 것: 평문 저장, 40자 절단, 빈 값 = 삭제.
- 주의: `character-mgmt627.sql`을 다시 돌리면 `SetWarehousePassword`가 저장 안 하는 옛 정의로 돌아간다. `character-selection.sql`을 다시 돌리면 `GetCharacterInfo`도 되돌아간다(`sql-contract-fixes.md` 6절의 "다시 돌리지 말 것"에 이 둘을 추가).

## 남은 문제 / verifier가 실기에서 볼 지점

- 모두 `작성됨, 실기 미검증`. 서버가 부르는 인자 형식(위치 바인딩)으로 호출하는 설치기 시험은 통과했으나 서버의 실제 호출은 없다.
- 실기 확인 지점: 길드 생성·가입·탈퇴(길드 1 마스터 11204가 마스터 권한으로 보이는지), 개인상점 열기·구매, 거래 완료, 대여 차 수령·외장 칸 열기, 경매 수수료(10,000 등록 → 수령 8,800), 선물 수락(확장 인벤토리에서 강제 로그아웃이 없는지), 창고 비밀번호 설정 후 재접속 시 잠금 유지, 캐릭터 생성 1회(AddCharacter는 설치기가 실행하지 않음), 비테스트 계정 첫 로그인 비밀번호 등록(credential627b).
- `credential627b`는 "일반 계정의 첫 로그인에서 비밀번호가 등록되는" 임의 규칙이다. `arbitrary-rules.csv`에는 아직 행이 없다(`sql-contract-fixes.md` 8절).
- 새 테이블 이름 접두는 `RC627_`로 설치됐고(작성 시점의 규칙), 2026-11-25 이후 권고인 `RAY_`와 다르다. 창고 비밀번호 테이블도 같은 접두를 따랐다.
- `RC627_GuildPlayLog`·`RC627_GuildBattleLog`·`RC627_GuildDailyLog`는 GlobalAccount에 생성됐고 비어 있다.
- 옛 설치기 `install-recovery-event-purchases627.py:75`의 시험은 BuyEventItem을 옛 인자 순서로 호출하므로 다시 돌리면 실패한다(이미 알려진 문제).

## ray-features627 / ray-cash627 설치 (2026-11-25)

### ray-features627 (성공, 이미 설치됨)
- GameDB00: 테이블 3(RAY_BonusCapsule, RAY_PlayEventLog, RAY_QuestAutoPoint), 프로시저 6. 서버 꺼진 상태에서 `--apply --servers-stopped`.

### ray-cash627 (1차 실패 -> 수정 -> 설치)
- 1차 실패 후 DB 상태: GameDB00에 RAY_Cash*, NW_BuyCashItem/Car 없음(설치기 트랜잭션 전체 롤백), 열린 트랜잭션 없음, 부분 설치 없음. 정리 불필요.
- 원인(정적 확인 + 실행 확인): `NW_BuyCashItem`의 거절 경로가 인자 없는 `ROLLBACK TRANSACTION`을 실행. 설치기는 바깥 트랜잭션 안에서 프로시저를 호출하므로 이 ROLLBACK이 바깥 트랜잭션 전체(새 테이블, 프로시저 생성, savepoint)를 되돌림. 그래서 다음 `NW_BuyCashCar`가 존재하지 않아 파라미터 0개로 읽혔고, 이어 `ROLLBACK VerifyRayCash`도 savepoint가 없어 6401로 실패. 서버가 직접 호출하는 상황(@@TRANCOUNT=0)에서는 증상이 없고, 바깥 트랜잭션이 있을 때만 드러나는 결함.
- 수정 1 (`ray-cash627.sql`, NW_BuyCashItem / NW_BuyCashCar만): 진입 시 `@Own = (@@TRANCOUNT = 0)`. 바깥 트랜잭션이 없으면 기존처럼 BEGIN/COMMIT/ROLLBACK, 있으면 `SAVE TRANSACTION`으로 savepoint를 잡고 그 savepoint까지만 롤백, COMMIT은 하지 않음. 인자·결과·RETURN 0 계약은 변경 없음(서버 호출 시 동작 동일).
- 수정 2 (`install-ray-cash627.py`): 검증 finally에서 REVERT 실패를 무시하고, 트랜잭션이 이미 없으면 진짜 원인("검증이 설치 트랜잭션을 끝냄")을 보고하며, 살아 있을 때만 savepoint 롤백. 6401이 원 예외를 가리지 않음.
- 백업: `verify-20261125/ray-cash627.sql.before-savepoint-fix`, `verify-20261125/install-ray-cash627.py.before-fix`.
- 설치: GameDB00, `--apply --servers-stopped` (설치 전 GameServer/CenterServer/Agent 프로세스 없음 확인). 테이블 2(RAY_CashBalance, RAY_CashLog), 프로시저 6(RAY_GetCashBalance, RAY_AddCash, RAY_SpendCash, RAY_GiveItem, NW_BuyCashItem, NW_BuyCashCar). 설치기 헤더 대조(63/70 인자 포함)와 롤백 시험 통과, 픽스처 행 잔존 없음. 증거: `kr-db-recovery-batches/ray-cash.json`.
- 왕복(롤백 트랜잭션, 캐릭터 14 / 계정 176 사용 후 전부 롤백, 잔존 행 0): GetCashBalance(일자 20261125) -> 잔액 500, 지급 500; AddCash 300 -> 800; SpendCash 200 -> 잔액 600, 결과 0; SpendCash 99999 -> 잔액 600, 결과 1(부족); GetCashBalance 재호출 -> 600, 지급 0.
- 상태: 작성·설치됨, SQL 직접 실행으로 확인. 실서버/클라이언트 호출은 미검증. verifier 확인 지점: 실제 구매(NW_BuyCashItem/Car가 BuyItem/BuyCar를 호출하는 성공 경로, @@TRANCOUNT=0에서의 COMMIT)는 이번에 실행하지 않았다.

## 3차 설치 (2026-11-25, wave 3)

상태: 설치됨, SQL 직접 실행으로 확인(`실기 확인` 아님: 서버가 호출한 것은 없다). 대상: LocalDB `(localdb)\RC627H231127`. 설치 전 GameServer/CenterServer/*Agent 프로세스 없음을 매 묶음 앞에서 확인(tasklist). 설치기: `install-recovery-wave3.py --apply --servers-stopped --file <묶음>`(DB마다 한 트랜잭션, 서버 SQL 로그인으로 프로시저마다 시험 호출 + 행동 시험 후 롤백, 커밋). DROP·TRUNCATE·복원 없음. 테스트 계정 데이터 변경 없음(아래 검증은 모두 롤백, `testuser` 12579 소지금 0 그대로).

### 묶음별 결과

| 순서 | 묶음 | 결과 | 설치된 프로시저 |
| --- | --- | --- | --- |
| 1 | money-types627 | 성공 | GameDB00 4 |
| - | ray-cash627 | 이전에 설치됨(건드리지 않음) | |
| 2 | worklist-new627-a | 성공(2회에 나눠), 아래 1번 | GlobalAccount 24, GameDB00 24, GameEvent 7, GameStat 1, GameCoupon 1 |
| 3 | stub-impl627 | 성공 | GlobalAccount 6, GameDefinition 11, GameDB00 21, GameEvent 4, GameStat 2 |
| 4 | worklist-new627-b | 성공 | GlobalAccount 2, GameDB00 2, GameEvent 3, GameStat 5 |
| 5 | worklist-new627-c | 1차 실패(FK) 롤백 -> 수정 -> 성공, 아래 2번 | GlobalAccount 4, GameEvent 3 |
| 6 | quest-mission-sample627 | 성공(+`GetBlockKeywordList`) | GameDefinition 5 |
| 7 | live-fixes627c | 1차 GameEvent 단계 실패 -> 수정 -> 성공, 아래 3번 | GlobalAccount 4, GameDB00 5(`NW_GetPCInventory` 포함), GameEvent 1 |

설치 뒤 전수 대조(`live_shape`): 파일 안 프로시저 139개 배치(중복 포함)가 모두 존재하고 계약 대조 문제 0. `NW_AddCashItemErrorLog` 존재 확인(GlobalAccount, 인자 8개 `@CharacterID, @NWTID, @NWSaleID, @NWCashBalance, @StockID, @Price, @Phase, @ErrorCode`). 8개 `NW_` 프로시저는 A 파일과 live-fixes 양쪽에 있어, 설치된 것은 뒤쪽(live-fixes)의 정의다(정상).

### 설치 중 실패와 고친 것

1. **worklist-new627-a / GameDB00 시험 실패**: 행동 시험이 `NW_BuyCashItem`을 "바깥에서 결제, 기록만"으로 가정했는데 공유 DB의 `NW_BuyCashItem`은 ray-cash627의 것(`RAY_CashBalance` 차감)이라 결과 3(캐시 부족). 프로시저 오류가 아니라 시험 가정 오류. `wave3_verify_worklist_new627_a.py`: `RAY_SpendCash`가 있으면 결과 0/3과 `RC_Account` 잔액 불변만 확인하도록 수정(원본 `pre-wave3-edits\...before`). GlobalAccount 24개는 그 전에 커밋됐으므로 나머지 DB는 `--database`로 따로 설치(GlobalAccount를 다시 돌리면 백업이 설치 후 정의로 덮이기 때문).
2. **worklist-new627-c / `UndoGuildSkill` 실제 결함**: 공유 DB에는 `FK_RC627_GuildSkillImprove`(guild-skills627)가 있어 스킬 행을 개선 행보다 먼저 지우면 FK 위반(사설 복제에는 FK가 없어 못 봄). 개선 행을 먼저 지우도록 순서 변경, `@IncludeSkillImprove=0`인데 개선이 남아 있으면 Result 1 거절(임의). `UndoAllGuildSkill`은 이미 올바른 순서. 원본 `pre-wave3-edits\worklist-new627-c.sql.before-fk-fix`. 1차는 DB 전체 롤백이라 부분 설치 없음.
3. **live-fixes627c / GameEvent 단계 시험 실패**: 시험 픽스처 개인상점 번호 41339가 공유 DB에 이미 있어 UNIQUE 위반(시험 데이터 충돌). 번호를 2041339로 변경(`wave3_verify_live_fixes627c.py`, 원본 `pre-wave3-edits\...before`). GlobalAccount·GameDB00은 1차에서 이미 커밋됐고 GameEvent만 `--database GameEvent`로 재설치. 2차 재실행에서 `BuyPersonalShopItem`이 "설치 후 바뀜"으로 설치기가 멈췄는데(이미 새 정의라서 정상), 그 직전에 설치기가 백업 파일을 설치 후 정의로 덮어썼다. 원본 정의는 `trade-personalshop627.sql`의 해당 배치와 해시(`688986e5...`)가 일치함을 확인해 그 배치로 백업을 복원했다(아래 백업 절). GlobalAccount `NW_*` 4개의 백업도 같은 이유로 설치 후 사본이라 이름에 `.AFTER-install-copy`를 붙였다(그 4개의 직전 정의는 A 파일 `worklist-new627-a.sql`의 같은 이름 배치).

### 새로 한 일

- **`GetBlockKeywordList`**(GameDefinition, GS#116): 설치본은 `select KeyWord from RC_BlockKeyword`(1열, `@BlockKeywordType int`, `@CountryCode nvarchar(1)`). 계약(2열 nvarchar, `@CountryCode nvarchar`, `@BlockKeywordType tinyint`)대로 `quest-mission-sample627.sql` 끝에 추가: 열 1 = `KeyWord`, 열 2 = `*`을 열 1 길이만큼 반복(**임의**: 열 2는 종류 1에서만 읽히는 치환어로 추론되고 표에 치환 열이 없다; ChatAgent는 열 2를 읽지 않고 같은 `*` 문자열을 스스로 만든다). 두 종류(2, 1) 모두 같은 목록 1395행. `@CountryCode`는 `nvarchar(16)`(계약 CSV는 길이 미지정, 잘림 방지), RETURN 0. 설치 전 정의는 `pre-install-defs-wave3\quest-mission-sample627.GameDefinition.GetBlockKeywordList.sql`와 `pre-wave3-edits\GameDefinition.GetBlockKeywordList.before.sql`. 실행 확인(롤백): 종류 2, 1 각각 2열 × 1395행.
- **`NW_GetPCInventory`**(GameDB00, GS#231): 서버는 `gameDb`(= GameDB00, 캐릭터 ID % 수)에서 부르므로 같은 DB여야 한다 -> 테이블을 옮겼다. 그 테이블은 열 `CarInventoryIDX int NULL` 하나, 1행(값 11249), 생성일 2021-12-12, 힙, 인덱스·제약·트리거·FK 없음, 참조하는 프로시저·뷰 없음(`sys.sql_expression_dependencies`와 `sys.sql_modules` 본문 검색 둘 다 0건). 우연한 `SELECT INTO` 흔적으로 보이지만(`추론`) 지우지 않고 `RC627_NW_GetPCInventory_Table`로 `sp_rename`했다(행 1 그대로 확인). 이름 변경 전 스키마·행 백업: `pre-wave3-edits\GameDB00.NW_GetPCInventory.table-backup.sql`. 이름 변경 문장은 `live-fixes627c.sql`의 GameDB00 단계에 `IF OBJECT_ID(...,'U')`로 들어 있어 다시 돌려도 안전. 프로시저(계약: `@CarIDX int, @InventoryType tinyint, @MaxInventorySize tinyint, @CurrentInventorySize tinyint, @CarInventoryIDX int OUTPUT`, 결과셋 없음, 서버는 exec 성공과 출력만 봄)는 **임의 규칙**: `RC_CarInventoryList`에서 (CarIDX, InventoryType) 행을 찾아 IDX를 돌려주고, 없으면 그 차(또는 차고 ID)의 주인이 있을 때 한 행을 만든다. 크기 인자는 저장하지 않는다(크기는 종류가 정함). 종류 0·2·3이나 `@CarIDX<=0`, 주인 없음은 0을 돌려주고 RETURN 0. 처음 버전은 `@CarIDX=0`이 `GarageIDX=0`인 캐릭터로 풀려 행을 만들어서(롤백 안에서 발견), `@CarIDX<=0` 검사를 넣고 그 프로시저만 다시 생성했다(설치기 없이 단일 배치 + `live_shape` 대조). 시험(롤백): 차 10209에 종류 12를 두 번 호출 -> 같은 IDX, 행 1개; 종류 2 -> 0, 행 없음; `@CarIDX=0` -> 0.

### 검증 (모두 롤백 트랜잭션, 테스트 계정 행 변화 없음)

- `InitFromAS`: 올바른 비밀번호 없이 형태만. testuser·testuserkr 모두 틀린 비밀번호로 `RETURN 0`, `@Result=1`, 나머지 출력 NULL(거절 응답 형태; 인증 성공 경로는 호출하지 않음).
- `GetCharacterList`: 계정 42576, 42577 각각 3열 × 1행.
- `EnterGame`: 12579 -> 이름 `Rc627Compat`, 12585 -> `한글레이서`, 둘 다 `RETURN 0`, GarageIDX(100001990 / 100001992) 반환.
- `GetCharacterInfo`: 12579, 12585 `RETURN 0`, 오류 없음, `@Result` 0.
- `GetStockList`(GameDefinition): 9열 × 7238행. `GetItemList`: 25열 × 14692행.
- `SetCharacterMoney`(캐릭터 12579, 트랜잭션 롤백, 시작 잔액 0): MoneyType 12 +7 -> 잔액 7; 143 +7 -> 14; 160 +7 -> 21; 161 +7 -> 28; 12 -5 -> 23(RETURN 0). 롤백 후 잔액 0. 소지금 변화가 모든 유형에서 적용된다.
- 설치기 시험(프로시저마다 서버 로그인으로 시험 호출, 행동 시험)은 설치된 묶음 전부 통과(`kr-db-recovery-batches\wave3-RC627H231127-*.json`. a 묶음은 DB별로 나눠 돌려서 마지막 DB 결과만 남아 있다).

### 백업 위치

- 교체된 정의(설치 직전): `WORK\verify-20261125\pre-install-defs-wave3\<묶음>.<DB>.<프로시저>.sql`(64개). 예외 3종: `live-fixes627c.GameDB00.BuyPersonalShopItem.sql`는 trade-personalshop627.sql 배치로 복원한 원본(해시 일치), `...BuyPersonalShopItem.AFTER-install-copy.sql`는 설치 후 정의, `live-fixes627c.GlobalAccount.NW_*.AFTER-install-copy.sql` 4개는 설치 후 사본.
- 수정 전 파일·테이블·해시: `WORK\verify-20261125\pre-wave3-edits\`(`quest-mission-sample627.sql.before-blockkeyword`, `live-fixes627c.sql.before-pcinventory`, `worklist-new627-c.sql.before-fk-fix`, 검증기 2개 `.before`, `wave3-prior-hashes.json`, `GameDefinition.GetBlockKeywordList.before.sql`, `GameDB00.NW_GetPCInventory.table-backup.sql`).
- 새로 만든 프로시저·테이블(`RC627_*`)은 직전 정의가 없다. 되돌리려면 DROP이 필요해 하지 않았다.

### 남은 문제 / verifier가 실기에서 볼 지점

- 모두 `작성됨, 실기 미검증`. 서버가 호출한 것은 없다. 다시 돌리지 말 것: 3차 파일이 덮은 정의를 옛 정의로 되돌리는 스크립트(`sql-wave3.md` 5절 목록) 그리고 설치기의 `--apply`를 이미 설치된 DB에 다시 실행(백업이 설치 후 정의로 덮이고 `--accept-changed-prior`가 필요)하는 것.
- `wave3-prior-hashes.json`은 설치 전 값이다. 지금 설치기를 dry-run하면 "CHANGED since recorded"가 나오는 것이 정상.
- 캐시 구매 거부 때마다 찍히던 `DB Execute failed`(`NW_AddCashItemErrorLog` 부재): 프로시저는 존재한다. 실기에서 구매 거부 후 로그가 사라졌는지 확인 필요.
- `GetBlockKeywordList` 열 2의 의미는 추론. GS 기동에서 종류 2, 1 두 번 호출이 모두 성공하는지(GS 기동 단계) 확인 필요.
- `NW_GetPCInventory`는 서버 호출 경로가 "PC방 상태 처리 추론"이라 실제 호출 여부 `미확인`.
- 시험에서 `GetCharacterInfo`의 `@ResidentialDistrict`/`@SelfIntroduce`/`@PersonalHomeURL`이 `'\x00'`으로 읽혔다(설치기 시험 호출의 출력 초기값 영향 가능성, 이번 작업과 무관한 기존 동작). 실기에서 캐릭터 정보 화면의 문자열이 깨지면 이 지점을 볼 것.
- 옛 `ray-features627`·`ray-cash627` 항목의 남은 문제는 그대로.

## 4차 설치 (2026-11-25, sql-impl)

상태: 설치됨, SQL 직접 실행으로 확인(`실기 확인` 아님: 서버가 호출한 것은 없다). 대상 LocalDB `(localdb)\RC627H231127`. 설치 전 tasklist 로 GameServer/CenterServer/*Agent 프로세스 없음 확인(설치 직전 한 번 더). DROP·TRUNCATE·복원 없음, 테스트 계정 데이터 변경 없음(로그인 경로 시험은 전부 롤백).

### 1. 개인 상점 구매 오류 99: 원인 판정 = 하니스가 필드를 바꿔 채움 (프로시저는 맞다)

- 거절 기록 `GameDB00.RC627_PersonalShopRefusal` 5행(05:47:53~05:48:05): 모두 `SellItemCount=244, SellPrice=1`, 구매자 칸만 1/5/12/29/30 로 바뀜, `BuyCarInventoryIDX=100001992`(= 구매자 12585 의 GarageIDX, 즉 이전 가설인 "차고가 아님"은 원인이 아니었다), 사유 `price differs from the shop price list`(저장 가격 500 ≠ 1).
- 서버 인자 매핑(정적 확인, GS `0x006084A0` 호출 → `0x00702DE0` 의 DB 인자 구조체 → 래퍼 `0x00703FC0`): 패킷 `+20` 판매자 ID → `@SellCharacterID`, `u8 +24` → `@SellInventoryCellNo`, `+28` → `@SellItemID`(그 정의의 이름 → `@SellItemName`), **`+32` → `@SellItemCount`(tinyint, 하위 1바이트)**, **`+36` → `@SellPrice`(int)**, `u8 +40` → `@BuyInventoryCellNo`, `+44` 상점 버전은 DB 에 가지 않고 판매자 상점 `+1056` 과 비교. 구매자 ID·구매자 차량 인벤토리는 세션 값(`sub_550CF0`, `sub_5511E0+4`). 형식이 일치한다: 개수 자리는 `char`, 가격 자리는 `int`. `specs-20261124\trade-personalshop.md` 의 패킷 표(+32 개수, +36 단가)와도 같다.
- 하니스 `shop3.py` 65행은 `u32(32, PRICE=500), u32(36, 1)` 로 **가격을 +32, 개수를 +36** 에 넣었다. 서버는 500 의 하위 바이트 0xF4 = **244** 를 개수로, 1 을 가격으로 읽었다(기록과 정확히 일치). 그래서 가격 검사(저장 500 ≠ 1)에서 모두 거절됐고 서버는 99 로 응답했다. 클라이언트 `PqBuyPersonalShopItem` 쓰기 레이아웃은 서버 읽기와 같다(레이아웃 도구: u32 u8 u32 u32 u32 u8 u32, 같음).
- 올바른 배치(구매 요청 본문): `u32@20 판매자 캐릭터 ID, u8@24 상점 칸(판매자 상점 인벤토리 칸 번호), u32@28 ItemID, u32@32 수량, u32@36 단가(개당), u8@40 구매자 칸, u32@44 상점 버전`. 하니스 수정 = `[u32(20,A), u8(24,0), u32(28,ITEM), u32(36,PRICE), u32(32,1), u8(40,cell), u32(44,ver)]`. **하니스는 고치지 않았다**(호출자 영역). 이 순서로 다시 시험하면 `Result 0` 이 기대된다(직접 호출은 이전 단계에서 같은 인자로 0).
- 프로시저 쪽: 본문 변경 없음(`live-fixes627c.sql` 판 유지). 다만 3번의 48슬롯 설치로 이 프로시저의 확장 인벤토리 용량이 48 이 되었다. 실기 시험 조건은 "수량 1, 단가 500" 으로 둘 것. 클라이언트 UI 가 단가를 `+36` 에 넣는지는 클라이언트 쓰기 지점의 값 의미까지는 보지 않았다(정적: 서버 읽기 위치와 형식만 확인) → verifier 가 UI 로 사 보고 거절 기록 표에 새 행이 생기는지 보라.
- 같은 묶음 대조: 계약 `contracts-gs-params.csv` 의 개인 상점 관련 10개 프로시저(`BuyPersonalShopItem`, `GetPersonalShopInventory`, `SetPersonalShop`, `MoveCarInventoryToPersonalShopInventory`, `MovePersonalShopInventoryToCarInventory`, `AcceptGiftPersonalShop`, `GS_/ME_/NW_/NY_BuyCashPersonalShop`)를 설치본의 `sys.parameters` 와 이름·타입 순서로 비교: 모두 같다(출력 방향은 개수·타입만 대조). 580 서버는 인자를 `pwszName`(이름)과 서수 둘 다 넘기고 SQLOLEDB 가 이름으로 대응한다고 추론(`followups\01-param-binding.md`, 실기 미결). 이번 건은 이름·위치 어느 쪽이든 값 자체가 바뀐 것이라 해당 없음.

### 2. KR 정의 데이터 맞추기 (`install-kr-definition-sync627.py --apply --servers-stopped --unlock-unhandled-types`)

- 대상 DB: `GameDefinition`(한 트랜잭션, 커밋됨). 설치 전 백업(8개 표 전체, CSV): `verify-20261125\pre-install-kr-definition-sync\RC627H231127\20261125-060519\` (RC_GetItemList 14,694 · RC_GetItemEquipOptionList 10,163 · RC627_BindEquipOptionOrder 1,973 · RC627_KoreanItemText 9,878 · RC_ItemLimitLevelList 0 · RC_ItemTransform 6,504 · RC627_TransformSteps 16,902 · RC627_StockStageItem 6,089). 결과 JSON: `verify-20261125\kr-definition-sync\` 최신 `RC627H231127-*`.
- 적용: 아이템 +388(갱신 111, 기본 텍스트만 정리 9,658), 옵션 목록 277개 재작성(삭제 8,188 → 삽입 4,133×2표), 레벨 제한 +39, 레시피 헤더 +359 / 단계 +3,612, 상점 `HasDefinition` 4건 열림(26919·26920·26921·27466). 이름·설명은 KR 문구(기본값). 590 전용 67개는 지우지 않았다(`server_only_kept 67`). 6615/6616 은 건너뜀.
- 설치기 자체 검증(커밋 전): 아이템 누락 0 · 불일치 0, 상점 서버 7,242 / KR 7,244(차이 0, 막힌 상품 25341·26494 만), 레시피 서버 6,863 = KR 6,863(누락 0·불일치 0).
- 설치 뒤 직접 실행: `GetItemList` 25열 15,082행(=15,015 + 590 전용 67), `GetStockList` 9열 7,242행, `GetItemTransform` 3열 6,863행, `GetTransformProcess` 6열 — 6615 → 29행, 6616 → 27행(보너스 캡슐 레시피 그대로, 입력 19984 / 19985), 아이템 19984 골드캡슐·19985 실버캡슐 존재(종류 16), 아이템 20752(종류 39) 존재, 상품 26921 이 `GetStockList` 에 있음. 레시피 6,863개 중 단계 0행인 것이 10개 있다(설치기 검증은 KR 와 일치로 통과; KR 캐시 자체의 빈 레시피로 추정, 개별 확인은 `미확인`).
- **주의(호출자 결정 필요)**: 지시문은 종류 39·128–130 을 받는 서버 DLL 패치가 "함께 배치된다"고 했으나 **배치된 `server\GameServer\rc627gs.dll`(05:09, sha256 8463d832...ed07)에는 `item_kind_dispatch` 문자열이 없다**(패치 없음). 패치가 든 빌드는 `native627\build\bin\rc627gs.dll`(05:55, 1,028,608 바이트)이고 배치본은 아니다(`rc627.ini` 도 없다). 나는 `native627\` 을 만지지 않았고 DLL 도 복사하지 않았다. 패치 없는 DLL 로 기동하면: 상품 26919·26920·26921·27466 이 상점에 보이지만 구매 시 GS 가 종류 39 정의를 "Unhandled item" 으로 버려 구성품 누락이 되고, 20752 등 종류 39 아이템을 가진 캐릭터는 인벤토리 적재에서 ForcedLogOut 한다(테스트 계정은 해당 아이템 없음). 기동 전에 패치 DLL 을 배치하고 `item_kind_dispatch=1` 설정을 확인할 것. 열기 전 상태로 되돌리려면 같은 백업 CSV 에서 `RC627_StockStageItem.HasDefinition` 을 복원하면 된다(복원은 호출자 지시가 있어야 함).

### 3. 48슬롯 (`install-ray-slot48-627.py --apply --servers-stopped`)

- 대상 DB: `GameDB00`. ALTER 경로는 한 번에 성공(재시도 없음). 바뀐 프로시저 8개: `AcceptGiftItem`, `BuyGuildItem`, `BuyItem`, `BuyPersonalShopItem`, `GetCarInventoryList`, `GetInventoryItem`, `RC627_GrantInventoryReward`, `SetRecoveryItem`. 설치 전 정의 백업: `verify-20261125\pre-install-defs-slot48\GameDB00.<이름>.sql`(8개).
- 확인: `THEN 44 ELSE` 를 담은 프로시저 0, `THEN 48 ELSE` 를 담은 프로시저 8. `GetCarInventoryList` 12579/차 34079 → `(36670, 확장 인벤토리 타입 1, Capacity 48, Used 3)`, `(36674, 타입 2, 3, 0)`.

### 4. 로그인 경로 시험 (롤백, 서버가 보낼 인자와 같은 형태)

| 계정/캐릭터 | GetCharacterList | EnterGame | GetCharacterInfo | GetInventoryItem(차고) | GetCarInventoryList | GetCarList |
| --- | --- | --- | --- | --- | --- | --- |
| 42576 / 12579 | 결과셋 2개(3열 1행, 2열 1행) | RC 0, 이름 Rc627Compat, Garage 100001990, 길드 0, 마지막 차 34079 | RC 0, 이름·마지막 차·차고 일치, 창고 비밀번호 '' | RC 0, 타입 2, Max 30, Cur 5, 11열 5행 | RC 0, 4열 2행 | RC 0, 10열 5행 |
| 42577 / 12585 | 같은 모양 1행 | RC 0, 한글레이서, Garage 100001992, 마지막 차 34085 | RC 0 | RC 0, Max 30, Cur 2, 11열 2행 | RC 0, 4열 2행 | RC 0, 10열 1행 |

- 확인 방식: 입력 인자는 `sys.parameters` 에서 읽고, 출력 인자는 선언해 받은 뒤 트랜잭션을 롤백. 테스트 계정 데이터는 바뀌지 않았다.

### verifier 가 실기에서 볼 지점
1. 하니스 `shop3.py` 의 +32/+36 을 바꾼 뒤 구매 `PrBuyPersonalShopItem 0`, 구매자 소지금 -500, 판매자 `RC627_Mail` AttachMoney 500, 아이템 소유자 이동. 실패하면 `RC627_PersonalShopRefusal` 새 행의 인자를 읽는다. 실제 627 UI 로 구매할 때도 같은 표를 볼 것(UI 가 개수·단가를 +32/+36 에 쓰는지의 확인).
2. 서버 기동 로그의 `Unhandled item`: 패치 DLL 이 배치되지 않았으면 종류 39·128–130(44개)에서 나온다. 배치 후 0건이어야 한다.
3. 48칸: 클라이언트의 장착 인벤토리 칸 수 표시(확장 인벤토리 Capacity 48)와 42–47 칸 사용. `OcParamCar` 48슬롯 쪽 서버 DLL 이 함께 배치돼 있는지는 이 작업 범위 밖.
4. 첫 접속에서 `PcUpdateCacheData`(캐시 04) 가 새 정의로 한 번만 생성·전송되는지, 크기가 큰 15,082 행에서 지연이 없는지.

## 5차 설치 (2026-11-25, sql-impl, `install-live-fixes627d.py --apply --servers-stopped`)

- 서버 프로세스 없음 확인(tasklist, 설치기도 같은 검사), 공유 LocalDB `RC627H231127`. 6차 실기의 F1·F2·F3 판정과 근거: `specs-20261125\sql-live-fixes-d.md`.
- 설치 전 백업: `verify-20261125\pre-install-defs-live-fixes-d\` — `RC_CarInventoryList.before.csv`(16,384행 전부), `type10-repair-targets.json`(보정 대상 2,554명·되돌리는 문장·적용 전 identity), 바뀐 프로시저 8개의 이전 정의(`live-fixes627d.<DB>.<이름>.sql`).
- 설치(DB 별 한 트랜잭션, 커밋): GlobalAccount `AddCharacter`(유형 10 행 생성), `GetCashItemAmount`(KR 상품 이름); GameDB00 `GetCarInventoryList`·`GetInventoryItem`·`SetMaxInventorySize`(유형 10, 용량 = min(레벨,30)), `GiftItem`·`SetSystemGiftItem`·`SetLoginEventGift`(상품 존재 검사를 `RC627_StockPurchasable` 로). 계약 헤더 검사·구문 검사·SQL 로그인 스모크 호출 통과(`AddCharacter`·`SetLoginEventGift`·`SetSystemGiftItem` 은 일반 인자로는 의도적으로 거절/생성하므로 스모크 대신 행동 검사).
- 일회성 보정: 차고가 있는 캐릭터 2,554명에 유형 10 행 추가(IDX 41358–43911; 테스트 캐릭터 12579→43908, 12585→43909, 12669→43910, 12687→43911). 차고 없는 캐릭터 13명은 그대로. 테스트 계정의 다른 데이터는 바뀌지 않았다.
- 설치기 행동 검사(롤백): AddCharacter 가 유형 10 행 1개 생성; 서버 순서(`SetCharacterLevelInfo` → `SetMaxInventorySize(유형 10 IDX,1,min(레벨,30))` → `GetInventoryItem` → `GetCarInventoryList`) 오류 없음, 용량 6/30/30(레벨 6/30/50); 행 삭제 뒤 차고 목록이 복구; KR 전용 상품 40개 `GiftItem` 전부 0, 없는 상품 1; `NW_GiftCashItem` 25092 → 0, 3,600 차감; `BuyRpItem` RP 7,499 → 1, 7,500 → 0.
- 설치 뒤 로그인 경로(롤백): 테스트 4명 모두 `GetCharacterList`·`EnterGame`·`GetCharacterInfo`·`GetCarInventoryList`·`GetInventoryItem`(목록의 모든 IDX)·`GetCarList` 이 RC 0. 12579 의 `GetCarInventoryList` = (100001990,2,30,7) (100001991,3,30,0) (43908,10,1,0) (41334,13,30,0). 12579 에서 서버 레벨업 순서 한 번(롤백, 레벨 1 → 6, `GetInventoryItem` 유형 10 Max 6), 롤백 뒤 레벨 1.
- F3(상품 26921): 설치한 것 없음. `0x160001` = `BuyRpItem` 의 `@Result 1`, 상품은 MoneyType 3(RP), 가격 7,500 인데 테스트 캐릭터의 RP 는 0–2,968.
- 상태: **설치됨, 서버 호출 실기 미검증.** `RC_CarInventoryList` identity 는 설치기의 롤백 시험으로 43918 까지 올라가 있다. 시험용 임시 행(`w3d*`) 남은 것 0.

## 6차 설치 (MAX 열) (2026-11-25, sql-impl, 서버 꺼짐 확인: tasklist 에 GameServer/CenterServer/*Agent/rc627server 없음)

원인: `native-stage8-live.md` — `GetRoadFightRivalNPC` 의 `COALESCE(T.Dialog, R.Nvarchar5)` 가 `ntext/MAX`(Dialog 가 `nvarchar(max)`) → GS 행 버퍼 `new`(0x00770596) 가 `bad_alloc`.

1. **수정**: `GameDefinition.dbo.GetRoadFightRivalNPC` 의 열 5 를 `CAST(COALESCE(T.Dialog, R.Nvarchar5) AS nvarchar(300)) AS Nvarchar5` 로 ALTER(다른 열·조인 그대로).
   - 폭 근거: 계약 CSV 에는 열 폭이 없다(타입·열 클래스만). 원래 `R.Nvarchar5` 는 `nvarchar(50)`(행 폭 100바이트로 보임) 인데 대사 최대 293자라 넘는다. 서버는 이 열을 `DbNvarcharCol`(wstring)로 받고 버퍼는 공급자가 보고한 열 폭(`2n+2`)으로 잡으므로(db-framework §열 버퍼) 유한 폭이면 된다 → 293 이상인 300 으로 정했다(추정: 300 은 내가 정한 값, 서버가 받는 상한은 코드로 확인하지 않음). 표 `RC627_RoadFightRivalText.Dialog` 는 그대로(`nvarchar(max)`).
   - 이전 정의 백업: `verify-20261125\pre-install-defs-maxcols\GameDefinition.GetRoadFightRivalNPC.sql`. SQL 원본 `kr-definition-sync627-world.sql`(837행)·생성기 `tools-defsync\gen_world.py` 도 같은 CAST 로 고침(수정 전 사본 `pre-install-defs-maxcols\kr-definition-sync627-world.sql.before`).
   - 재설치 일치 확인: `install-kr-definition-sync627-2.py --groups world --apply --servers-stopped --check-idempotent` 실행 → 커밋됨, 두 번째 패스 변경 0, 검증 문제 0, 새 공용 MAX 검사 통과(백업: `pre-install-kr-definition-sync-2\RC627H231127\20261125-083844`).
   - 설치 뒤 직접 실행(읽기): `EXEC dbo.GetRoadFightRivalNPC` → 4행 8열, 열 5 `nvarchar(300)`(max_length 600), 대사 길이 207/215/199/293.
2. **전수 점검**: `resultset_audit627.py`(읽기 전용) → `proc-resultset-audit.csv`. 8개 DB(GameCoupon, GameDB00, GameDefinition, GameEvent, GameReport, GameStat, GlobalAccount, Ray627TransformReference) 의 프로시저 655개 전부, 계약(GS·에이전트 열·인자 CSV)과는 (DB 역할, 이름)으로 매칭.
   - (a) MAX/LOB 첫 결과셋 열: 수정 전 1(위 프로시저), **수정 후 0**. OUTPUT 인자의 MAX/LOB: 0. 설명 실패(describe 오류): 0. 첫 결과셋만 DMV 로 볼 수 있어서 본문 텍스트에서 `max)`/`text` 를 찾은 9개를 따로 봤다(`text_mentions_max_or_text` 열): 본문을 읽어 확인: 주석·열 이름 `Text`·`HASHBYTES` 의 `varbinary(max)` 변환·입력 인자 `AddCrashDump @CrashDetail nvarchar(max)`(입력이라 서버가 길이를 정함, OUTPUT 아님)였고 결과 열 MAX 는 없다.
   - (b) 계약 열 폭: 계약 CSV 에 문자열 열 폭이 없어 "계약보다 넓음"은 판정 불가. 대신 1000자 초과 열을 뽑았다(11개): `GameDB00.GetMailList` Content 2000, `GameDefinition` `GetSkillList`(SkillDesc 2000, ShortCut 1024)·`GetSkillInstanceList`(2000×2)·`GetJunctionSpline`(2000)·`GetStringBagList`(4000×2), `GameEvent` `GetFacebook`(2000)·`GetMotorShow`(4000)·`GetMotorShowDetail`(4000)·`NW_GetDiceState`(4000), `GameStat.GetCrashDump`(4000), 참조 DB 1. 전부 유한 폭이라 `bad_alloc` 은 아니다(행당 최대 약 16KB; 행 버퍼는 한 행 분). `GetStringBagList`(4000자×2=16KB/행) 의 행 수가 많으면 총 메모리가 커지나 기존 기동 로그에서 문제가 없었다(7차 정상 기동). **바꾸지 않음**.
   - (c) 열 수: 서비스 DB 에서 계약과 다른 것 2개. `GameEvent.GetEventList`(계약 11열, 실제 2열 `Unknow1 varchar, Unknow2 varchar` — 590 본문 그대로): 서버는 11열을 읽는데 공급자 버퍼는 2열분(약 1KB)이라 범위 안이지만 열 2~11 은 쓰레기값; PqBuyStock·BonusEvent 갱신에서만 호출. `GameDB00.GetCharacterPassword`(계약 7열, 실제 결과셋 없음): 서버가 결과셋을 읽지 않는 프로시저(rowset 플래그 0)라 무해. 열 타입 불일치(서버 열 클래스와 SQL 타입이 다름) 15개(CSV `type_mismatch_vs_contract`): 대부분 SQL 이 더 넓은 정수(int 자리에 smallint/tinyint 계약; 프레임워크 규칙상 값이 범위 안이면 정상)이고, 실제 위험은 `GlobalAccount.GetFriendList` 열 3(계약 nvarchar, 실제 int; MA 의 게이트웨이 전용, 590 본문 그대로)·`GameEvent.GetEventList` 열 1(varchar). 이 둘은 이전 차수에서 알려진 항목(`gap-agents.md`)이라 이번에 바꾸지 않았다. 고칠 때는 열 수·타입을 계약대로 반환하는 본문이 필요하다.
   - Ray627TransformReference 는 서버가 쓰지 않는 참조 DB(계약 매칭 제외).
3. **설치기 공용 검사**: `wave3_common.assert_no_lob_result_columns(cursor, procs=None)`(본체는 `resultset_audit627.lob_columns`)를 만들고 커밋 직전(slot48 은 autocommit 이라 설치 직후) 호출하게 넣었다: `install-recovery-wave3.py`(→ `install-live-fixes627d.py` 가 이를 경유), `install-kr-definition-sync627.py`, `install-kr-definition-sync627-2.py`, `install-ray-cash627.py`, `install-ray-features627.py`, `install-ray-slot48-627.py`, `install-bonus-capsule-luckyspot627.py`. MAX/LOB 이 있으면 RuntimeError(롤백). 수정 전 사본: `pre-install-defs-maxcols\*.before`. 구문 확인(py_compile)만 통과, `world` 설치기는 실제 실행해 통과.
4. **로그인·정의 경로 읽기 확인**(롤백): `GetCharacterList(42576)` RC 0, 3열 1행; `GetCharacterInfo(12579)` RC 0; `GetCarList(12579)` RC 0, 10열 5행; `GetItemList` 15,082행 25열; `GetSkillList` 146행 6열; `GetDestList` 1행 9열; `GetRoadFightRivalNPC` 4행 8열. 데이터 변경 없음.
- 상태: **설치됨, 서버 기동 실기 미검증.** verifier 가 볼 지점: `rc627server` 기동 시 GS 가 `GetRoadFightRivalNPC` 이후 단계까지 가는지(`bad_alloc` 없음), 라이벌 대사 293자가 클라이언트에서 잘리지 않는지, 이 프로시저 뒤에 GS 가 부르는 다른 정의 프로시저.

## 7차 설치 (퀘스트·미션) (2026-11-25, sql-impl, 서버 꺼짐 확인: tasklist 에 GameServer/CenterServer/*Agent/rc627server 없음, 설치기도 `--servers-stopped` 로 호출)

대상: 공유 LocalDB `RC627H231127`, 데이터베이스 `GameDefinition` 만(두 설치 모두 한 트랜잭션, 커밋). 명세: `specs-20261125\sql-quest-mission-full.md`(1,445 퀘스트·55 미션), `specs-20261125\sql-quest-mission-extra.md`(목적지·종류 30 미션·구매 자격 퀘스트).

1. **퀘스트·미션 본문** (`install-quest-mission-full627.py --apply --servers-stopped --check-idempotent`): 첫 실행 10,825행 변경, 같은 트랜잭션의 두 번째 실행 0행. 퀘스트 1,435 신규 + 10 갱신(`GetQuestList` 1,446 = 1,445 + 시험 퀘스트 627042), 미션 55 신규. 설치 전 백업: `verify-20261125\pre-install-quest-mission-full61125-092442\`(표 10개 CSV + 프로시저 3개 정의). 기록: `quest-mission-full-RC627H231127-20261125-092442.json`. 정의 검사 통과, GameDB00 한 바퀴(저장점, 롤백) 무작위 퀘스트·미션 통과.
   - **설치기 공용 검사 추가**: 이 설치기에는 `assert_no_lob_result_columns` 가 없어서 넣었다(커밋 직전 호출, 수정 전 사본 없음 — 한 줄 추가). 결과 `no_lob_result_columns: 0`. 새 설치기도 같은 검사를 한다.
2. **목적지·종류 30 미션·구매 자격 퀘스트** (`install-quest-mission-extra627.py --apply --servers-stopped --check-idempotent`): 첫 실행 536행, 두 번째 0행. 먼저 같은 명령에 `--rollback-after` 로 전체 롤백 시험(공유 인스턴스, 변경 0 확인). 설치 전 백업: `verify-20261125\pre-install-quest-mission-extra61125-093731\`(표 12개 CSV). 기록: `quest-mission-extra-RC627H231127-20261125-093731.json`.
   - 새 행: `DestList` +59, `DestShapeList` +236, `RC_GetDestAreaList` +59, `DestGroupList` +59, `MissionOJTList` 59행 갱신(`param2` = 목적지 그룹 ID, `DestList` = 목적지 ID), 종류 30 미션 3개(6200~6202: 정의·목표·아이템 보상·NPC 슬롯 + 스폰 위치 627100045~47), 퀘스트 8개(900002 900004 900007 730007 900015 900018 900019 900021), 590 자리표시 목적지 1 의 모양 ID 0 → 1(조건부 UPDATE 1행).
   - 구매 자격 "퀘스트 ID" 11개(73 76 81 2001~2005 2007~2009)는 차량 ID 라서 정의하지 않았다(명세 5절).
3. **설치 뒤 직접 실행(읽기)**: `GetDestList 0` 60행 9열, `GetDestShapeList` 237행 4열, `GetDestGroupList 0` 60행 3열, `GetDestAreaList` 60행 2열, `GetMissionList` 246행 14열, `GetMissionNpcSlotList N'KR'` 70행 4열, `GetQuestList` 1,454행 19열, `GetMissionOJTList 6000` → `(0,1,1,627200012,5,0,0,1310,0,0,627200012,1)`, `6200` → `(0,30,1,0,0,0,0,1530,0,0,0,1)`.
4. **전수 점검** (`resultset_audit627.py`, 읽기): 프로시저 655개, MAX/LOB 결과 열 **0**, OUTPUT MAX/LOB 0, 열 수 불일치 2개·타입 불일치 15개·1,000자 초과 열 11개는 6차와 같다(새로 생긴 것 없음).
5. **롤백 재현**(GameDB00, 저장점): 미션 240(목적지 미션)·6200(종류 30)을 `AddMission` + 소지금 보상, 퀘스트 900002 를 `AddQuest` → `AddQuestOJT` ×2 → `SetQuestOJT` → `SetQuestState 2` → 보상 3종까지 통과, 롤백으로 흔적 없음.
6. 테스트 계정·캐릭터 데이터는 읽지도 쓰지도 않았다. 슬롯 99행은 그대로다. DROP·TRUNCATE·DELETE·복원 없음, `.bak` 접근 없음, `native627\` 미수정.
- 상태: **설치됨, 서버 호출 실기 미검증.**
- **주의(호출자 결정 필요)**: 종류 30 미션(6200~6202)은 `rc627gs.dll` 0.10.0 이상이 있어야 한다. 지금 배치된 `server\GameServer\rc627gs.dll`(08:26, 1,049,600바이트)에는 `mission_eat_item` 이 없다(0.10.0 아님); `native627\build\bin\rc627gs.dll`(09:08, 1,135,616바이트)에는 있다. 이전 DLL 로 이 미션을 시작하면 GS 가 `int 3` 으로 멈춘다. 기동 전에 새 DLL 을 배치하거나, 배치 전에는 이 3개를 시작하지 않는다.
- verifier 가 실기에서 볼 지점: 명세 `sql-quest-mission-extra.md` 8절(기동 때 `reading dest...` 이후 정지 없음, 미션 6000 의 도착 표식·판정, 그룹 0 미션 288 의 전체 추첨, 종류 30 미션, 8개 퀘스트의 시작 경로) 과 `sql-quest-mission-full.md` 9절.

## 8차 설치 (딜러 퀘스트 매달린 참조) (2026-11-25, sql-impl, 서버 꺼짐 확인: tasklist 에 GameServer/CenterServer/*Agent/rc627server 없음)

대상: 공유 LocalDB `RC627H231127`, `GameDefinition` 만(한 트랜잭션, 커밋). 설치기 `install-dealquest-fix627.py --apply --servers-stopped`(먼저 기본 dry-run 으로 롤백 시험). 명세: `specs-20261125\sql-dealquest-fix.md`.
- 원인: `DealQuestList` 143행 전부가 `RC_GetQuestList` 에 없는 퀘스트 ID → `PqTalkDealClient` 때 GS `0x6DEAD0` 이 `0x6A03B0` 조회 실패 → `__debugbreak`(0x6DEB33).
- 변경: `RC_GetQuestList` +142(4002~4820, 임의 정의), `QuestOJTList` +142(딜러 방문, 종류 14), `QuestRewardList` +426(경험치·소지금·차량 경험치), `DealQuestList` -1(580 자리표시 행 (1677,'0',0), 국가 '0' 은 서버가 안 물음).
- 백업: `verify-20261125\pre-install-dealquest-fix\20261125-132444\`(`GameDefinition.DealQuestList.csv` 143행 전체, `counts-before.json`).
- 설치 뒤: `DealQuestList` 142행 중 매달린 참조 0, 두 번째 패스 변경 0, 퀘스트 ID 중복·0 없음, 딜러 목표의 상점 존재 확인, `GetDealQuestList 1677,'kr'` → 열 1(QuestID) 4050·4047, MAX/LOB 열 0. `resultset_audit627.py` 결과는 7차와 같음.
- 상태: **설치됨, 서버 호출 실기 미검증.**

## 선물 상태 2 수용 (2026-11-25, sql-impl, 서버 꺼짐 확인: tasklist 에 GameServer/CenterServer/*Agent/rc627server 없음)

대상: 공유 LocalDB `RC627H231127`, `GameDB00` 만. 설치기 `install-giftstate-fix627.py --apply`(먼저 기본 dry-run, 두 번째 실행은 "변경 없음"). 명세·결과: `specs-20261125\sql-giftstate-fix.md`.
- 변경 프로시저 7개: `SetGiftState`(상태 0·1·2·3 수용), `GetGift`·`ChkExistGiftStockID`(상태 1·2·3 포함), `AcceptGiftItem`·`AcceptGiftInventory`·`AcceptGiftPersonalShop`·`AcceptGiftCashCar`(받을 수 있는 상태 3 → 2·3). 원본 SQL(`mail-gift-states627.sql`, `stock-gift627.sql`, `gift-accept627.sql`)도 같게 고침.
- 백업: `verify-20261125\pre-install-giftstate-fix\20261125-142205\`(바뀐 7개의 설치 전 정의).
- 설치 뒤 직접 실행(시험 선물 1행, 저장점 롤백): 3→2 ok, 2→2 ok, 2→1 ok, 1→2 상태 유지(ok), 1→3, 3→0, 상태 4 → 50673, 상태 0 인 선물이나 없는 ID → 50674, `GetGift` 가 상태 2 선물을 열 7 = 2 로 돌려줌.
- 사고와 정리: 설치기 첫 판이 시험 행을 롤백하지 않아 `RC627_StockGift` 에 `CharacterID=-999`(내가 만든 시험 행) 2개(IDX 124·125, 상태 0)가 남았다. 두 행만 삭제했고 설치기를 저장점 롤백으로 고쳐 다시 돌려 잔여 0 확인. 실데이터(12585 의 선물 12행: 상태 1 ×11, 3 ×1)는 그대로.
- 상태: **설치됨, 서버 호출 실기 미검증.**

## 타일 열 수정 + 빙고 카드 목록 필터 (2026-11-25, sql-impl, 서버 꺼짐 확인)

대상: 공유 LocalDB `RC627H231127`. `GameDefinition.RC_GetRegenPosList` 47행(627100001~047)의 unknow3/unknow4를 좌표에서 계산한 타일로 갱신(설치기 `install-tile-fix627.py --apply`, 백업 `verify-20261125\pre-install-tile-fix\20261125-171146\`, 재실행 0행). `GameDB00.GetBingoCardList`를 CardState=1만 내도록 교체(`install-bingo-delete-fix627.py --apply`, 백업 `verify-20261125\pre-install-bingo-delete-fix\20261125-171327\`, 롤백 시험 통과). 상세 `specs-20261125\sql-tile-bingo-fix.md`. 상태: **설치됨, 서버 호출 실기 미검증.** GameServer·RaceAgent 재기동 필요.

## 미션 제한 시간 S1~S5 (2026-11-25, sql-impl, 서버 꺼짐 확인)

대상: 공유 LocalDB `RC627H231127`, `GameDefinition` 만. 설치기 `install-mission-time627.py --apply`(먼저 기본 읽기 전용, 두 번째 실행 변경 0). 변경: `MissionRewardTable.smallint5` 50행(60~120 km/h), `MissionList` 63행(목적지 미션 60개 `Tinyint4=1`, 종류 30 미션 6200~6202 `Tinyint4=2`, 63개 모두 `Smallint1` 3→2). 모드 2/4 행 `Int3>0` 검사 포함. 백업 `verify-20261125\pre-install-mission-time\20261125-172248\`. 원본 SQL·생성기·manifest 해시 반영. 상세 `specs-20261125\sql-mission-time.md`. 상태: **설치됨, 서버 호출 실기 미검증.** GameServer 재기동 필요.

## 미션 제한 시간 방식 2 + 빈 미션 2~7 목표 채우기 (2026-11-25, sql-impl, 서버 꺼짐 확인)

대상: 공유 LocalDB `RC627H231127`, `GameDefinition` 만(한 트랜잭션). 설치기 `install-mission-time2-627.py --apply`(기본 읽기 전용, 두 번째 실행 변경 0). 넣은 것: `quest-mission-fill627.sql`(생성기 `tools-quest\gen_fill.py`) 54행(DestList·DestGroupList·RC_GetDestAreaList 각 6, DestShapeList 24, MissionOJTList 6, MissionList 6), 이어 MissionList 60행 `Tinyint4=2, Int3=120`. 합계 목적지 미션 66개가 방식 2. 백업 `verify-20261125\pre-install-mission-time2\20261125-191246\`(첫 시도 `...191238`은 SQL 오류로 롤백된 빈 시도). GameServer 재기동 필요. 상세 `specs-20261125\sql-mission-time2.md`.


**미션 수락 대화창 문구(수정안 A·C) - 미설치, 스크립트 준비됨 (2026-11-25).** `install-mission-dialog627.py`: 미션 2 `MissionDialog`가 `지름길 아저씨`일 때만 임의 3단락 문구로 교체(A), 미션 3~7 끝에 `

목적지까지 정해진 시간 안에 도착하세요.` 덧붙임(C, 이미 있으면 건너뜀, 열 nvarchar(200) 초과 시 중단). `
`은 백슬래시+n 두 글자. `--dry-run`은 SELECT만(서버 기동 중 실행함, 6행 모두 변경 대상, 최대 161자). 실제 설치는 인자 없이 실행하며 서버가 떠 있으면 거부하고, 실행 전 6행 원래 값을 `verify-20261125\pre-install-mission-dialog-<시각>.json`에 백업한다. 설치 후 GameServer 재기동 필요. DB에는 아직 아무것도 쓰지 않았다. 명세 `specs-20261125\mission-dialog-text.md`.


## 스킬 결함 D1~D6 수정 - 미설치, 스크립트 준비됨 (2026-11-25, sql-impl)

`install-skill-fix627.py` + `skill-fix627.sql`(명세 `specs-20261125\skill-inventory-and-test-matrix.md` 10절). 대상 공유 LocalDB `RC627H231127`의 `GameDefinition`(`GetContentRelease`: `newCarSkill`·`newUserSkill`·`hasSkillCancel` 추가, `time-change627-content.sql`·`install-kr-time-change.py` EXPECTED도 같게 고침)과 `GameDB00`(`RC_GetSkillListOwnerallUSER`에 스킬 10·13·14·22 추가·레벨 0 -> 1 전부, `BuyMoneySkill`·`BuyAPSkill`·`BuyLegendAPSkill`·`SetSkillImprove`를 계약 인자 타입·순서·출력으로 재작성). 154~160은 돈으로 구매, 603~605는 서버 합성이라 넣지 않음. 임의 규칙: AP 비용 1점, 강화 단계 상한 = 정의의 레벨 수, 강화 비용 = 2^(단계-1)과 다르면 거부.
- `--dry-run`(기본, 인자 없음)은 SELECT와 `SET PARSEONLY ON` 구문 검사만(서버 기동 중 실행함): 프로시저 5개 교체 대상, 전원 보유 표 132행 레벨 0, 추가 대상 10·13·14·22, 구문 검사 통과. 설치는 `python install-skill-fix627.py --apply`(서버 프로세스가 떠 있으면 거부, 한 트랜잭션, 설치 전 정의·표를 `verify-20261125\pre-install-skill-fix-<시각>\`에 백업, 설치 뒤 저장점 안에서 시험용 호출 후 롤백, 두 번째 패스 변경 0 확인).
- 시험: 실제 DB가 아니라 같은 스키마 열을 복사한 임시 LocalDB 인스턴스(삭제함)에서 `--apply` 전체 경로(자체 시험 포함)와 재실행 무변경을 확인. 실제 `RC627H231127`에는 아무것도 쓰지 않았다. GameServer·CenterServer 재기동 필요. 상태: **미설치, 서버 호출 실기 미검증.**


## 아이템 결함 D3·D2 수정 + 시험 캐릭터 장비 세팅 (2026-11-25, sql-impl, 서버 꺼짐 확인)

대상: 공유 LocalDB `RC627H231127`. 설치기 `install-item-fix627.py --apply` + `item-fix627.sql`(한 트랜잭션, 자체 시험은 저장점 안에서 시험 캐릭터 12690의 garage를 비웠다 채운 뒤 롤백, 두 번째 패스 변경 0). 백업(프로시저 정의 3개) `verify-20261125\pre-install-item-fix-20261125-220632\`. 행 변경은 이 설치에 없음.
- `GameDefinition.GetSkillInstanceList`: `ORDER BY SkillID, unknow1` 추가(열·타입 그대로). 580 적재기 `GS 0x00704550`은 행을 레벨 열을 색인으로 배열에 넣고(`0x007072C0` 확장, `0x00707100` 복사, 같은 레벨 반복은 int 3, 루프 뒤 레벨 수 = 배열 길이 검사) 순서와 무관한 것으로 읽힌다(정적 확인, 복사 대상 `this`가 의사코드에서 가려져 추론 포함). 정렬 전에는 146개 스킬 중 13개(151 501 506 702 802 910 1002 1005 1206~1210)가 힙 순서였다.
- `GameDB00.RC627_RollItemOptions`(신규): 서버 `GS 0x006BFCB0`의 옵션 굴림을 DB 안에서 재현 — 장비(종류 101~130)는 칸 1~3마다 후보(`GetItemEquipOptionList`와 같은 원천)에서 균등 무작위 하나, 룬(36)은 min(등급,3)개의 서로 다른 그룹에서 옵션 하나씩, 쥬얼(26, 14574~14589)은 옵션1 = 348 + 6×(ID−14574), 그 밖은 0,0,0. 난수는 `NEWID()`(서버의 세션 LCG와 분포만 같음: 임의).
- `GameDB00.RC627_GrantInventoryReward`: 지급 한 단위마다 위 굴림 값을 넣음(이전 0,0,0). 이 프로시저를 부르는 것은 `SetEnchantItem`·`SetItemConversion`의 실패 보상뿐이다. 구매·선물·보상·변환·쿠폰 프로시저는 서버가 굴려 넘긴 `@ItemOption1~3`을 그대로 저장하므로 고칠 것 없음. `BuyCar`·`AcceptItemCar`·`AcceptGiftCashCar`의 차량 기본 부품은 서버가 옵션을 보내지 않아 0,0,0 그대로(계약에 옵션 인자 없음).
- 주의: `enchant-conversion627.sql`(그리고 `ray-slot48-627.sql`)에 옛 `RC627_GrantInventoryReward` 본문이 있다. 그 스크립트를 다시 설치하면 이번 수정이 되돌려지므로 거기도 같게 고쳐야 한다(지시에 따라 건드리지 않음).
- D6(SkillID 0 부적 11개)·D7(구성원 없는 세트 4개)·D4: 변경 없음, 현황은 `specs-20261125`의 보고와 응답 참조. 설치기 `--dry-run`이 세 현황을 SELECT로 출력한다.
- 시험 캐릭터 12579·12585 장비 세팅(`verify-20261125\set_item_test_spec.py --apply`, 서버 꺼짐): 행 297개 추가, 장착 파츠 옵션 갱신. 백업 `item-test-loadout-backup-20261125-220916.json`, 내용표 `item-test-loadout.md`. 시험 뒤 되돌리지 않는다.
상태: **설치됨, 서버 호출 실기 미검증.** GameServer 재기동 필요.


## 창고 없는 캐릭터 로그인 강제 종료 수정 W1~W3 + 보석 부적 19534 연결 + 설치 SQL 동기화 (2026-11-25, sql-impl, 서버 꺼짐 확인)

명세 `specs-20261125\char610-forced-logout.md`. 대상 공유 LocalDB `RC627H231127`. 설치기 `install-warehouse-fix627.py --apply` + `warehouse-fix627.sql`(한 트랜잭션, 저장점 롤백 자체 시험, 두 번째 패스 변경 0). 백업 `verify-20261125\pre-install-warehouse-fix-20261125-221528\`(프로시저 정의, `RC627_CharacterWarehouse.csv` 5행 전부, `Sequence.csv`(100001999), 번호 0 캐릭터 13명의 `RC_CharacterInfo` 전체 행, 목록·`undo.sql`).
- W1 `GameDB00.GetCarInventoryList`: 자기 GarageIDX(>0)로 불렸고 창고 행이 없으면 `GlobalAccount.dbo.SEQ_NEXTVAL N'SEQ_INVENTORY_ID'`로 번호를 받아 `RC627_CharacterWarehouse`에 `NOT EXISTS (UPDLOCK, HOLDLOCK)`로 넣고 type 3 행으로 돌려준다. 차량 IDX·남의 차고·번호 0으로 불리면 만들지 않는다. 결과셋 열·순서·기존 행 그대로.
- W3 GarageIDX 0인 13명(76 77 731 762 764 777 804 914 11080 11157 11226 12534 12568)에게 새 차고 번호 100002000~100002012. 이 13명의 아이템 행은 어디에도 0개(CarInventoryIDX 0 행은 DB 전체 0개)라 옮길 것이 없었고, 빈 차고만 발급했다. 이어 type 10 행 13개 추가.
- W2 창고 행 2,563개 추가(GarageIDX>0 2,550명 + W3의 13명). 번호 100001999 -> 100004575 사이를 CharacterID 순서로 한 묶음 예약. 번호 겹침 검사 통과(차고·창고·`RC_CarInventoryList` 24,092개 식별자 중복 0, 새 번호와 아이템 행 CarInventoryIDX·`RC_CarInfo.CarIDX` 충돌 0).
- 자체 시험(저장점 롤백): 610 창고를 지우고 차량 IDX·남의 번호·남의 차고로 불러도 안 만들어짐, 자기 차고로 부르면 시퀀스 다음 번호로 만들어 type 2·3(·10) 반환, 두 번째 호출 동일·번호 소모 없음, `GetInventoryItem 610 <새 창고>` THROW 없음(type 3, 0행), 12579 창고 100001991 그대로, GarageIDX 0 캐릭터는 안 만들어짐. 서버 로그인 `RC627GameLocal`(GlobalAccount db_owner)로 EXECUTE AS 해서 같은 늦은 생성이 도는 것을 롤백 안에서 확인.
- 설치 뒤 상태: 창고 행 2,568 = 전체 캐릭터, 610 창고 100002608, 번호 0 캐릭터 0, 시퀀스 100004575.
- `live-fixes627d.sql`의 `GetCarInventoryList`를 같은 본문으로 맞춤(다시 설치해도 되돌리지 않음). 원래 파일은 `live-fixes627d.sql.before-warehouse-sync-20261125`.

`item-fix627.sql` / `install-item-fix627.py`에 D6b 추가: `GameDefinition.RC_GetItemList` 19534(보석 부적)의 SkillID 0 -> 1001, CharmType 0 -> 1(11339 행 값). 백업 `pre-install-item-fix-20261125-221542\RC_GetItemList-19534-11339.csv`. 두 번째 패스·재실행 변경 0. Bonding·그 밖 열은 그대로(14186·18548 같은 귀속 부적과 같은 모양).

`enchant-conversion627.sql`의 `RC627_GrantInventoryReward`를 `item-fix627.sql` 새 본문(옵션 굴림, 차량 칸 48)으로 교체하고 `RC627_RollItemOptions` 정의를 앞에 추가(원래 파일 `enchant-conversion627.sql.before-grant-sync-20261125`). `ray-slot48-627.sql`에는 프로시저 정의가 없고 설치기가 살아 있는 정의를 읽어 44->48 치환하므로 고칠 것이 없었다. 파일 본문 대 DB 현재 정의: enchant 파일의 두 프로시저, item-fix의 두 프로시저, live-fixes627d·warehouse-fix의 `GetCarInventoryList` 모두 일치(공백 정규화 비교).

상태: **설치됨, 서버 호출 실기 미검증.** 서버가 다음에 뜰 때 별도 재기동 없이 적용된다(프로시저는 호출 때 읽음).

## 2026-11-26 세이버 시험 값 수정
- `RC_GetInventoryItem` 1273143 (12579 칸 41 세이버 18937): ItemOption1~3 = 653, 641, 632 → 685376120 (0x28DA0678 = (653<<20)|(641<<10)|632), 0, 0. 이전 값은 이 줄이 백업.

## 2026-11-26 17차 뒤 설치
- `install-itemidx-fix627.py --apply`(ItemIDX 0 행 → InventoryItemIDX, 트리거 RC627_InventoryItemIDXFill; 자기 시험의 SCOPE_IDENTITY/NOCOUNT 버그 2곳 수정 후 통과), `install-itemdef-override627.py --apply`, `install-kr-time-change.py verify-20261126-content`(GetContentRelease 17키).
- 드라이버 칸 45의 시험 아이템 20247 두 행(1273053: 12669, 1273146: 12579) 삭제. 백업 `verify-20261125\pre-install-driver-slot45-rows.txt`. 원인: 운전자 T-포즈(`specs-20261125\driver-pose-standing.md`).
- 세이버 1273143 ItemOption1 685376120(0x28DA0278, 산술 오류로 둘째 그룹 640) → 685377144(0x28DA0678).
- GS DLL 0.19.0-round16 배치(이전 0.18.0은 `verify-20261125\pre-deploy-0.19.0\`).

## deal-trunk-fix627 (2026-11-26, GameDB00 on RC627H231127, servers down)
`install-deal-trunk-fix627.py --apply` first rolled back on its own test (`GetTrunkItem: deal rows present`): a test defect, not a procedure defect (the test moved/swapped rows so only 2 deal rows were left in the trunk but demanded 3). The check was changed to "the two remaining deal rows are returned"; the second run installed Move/Merge/ReplaceDealInventoryItem and GetTrunkItem and moved 59 rows (39 stacks) of non-deal items out of trunks into garage/warehouse; no row stayed behind. Backup and undo: `verify-20261125\pre-install-deal-trunk-fix-20261126-021901\`. Not verified on a real server.

## 2026-11-26 deal-shop-fix627 (install-deal-shop-fix627.py --apply, servers stopped)
- Installed: GameDefinition (GetDealShopList, GetDealShopPolList, GetDealItemList, RC627_DealItem +3 columns +9 goods) and GameDB00 (RC627_DealPurchase; BuyDealItem, SellDealItem, SetDealReward_Item, SetQuestReward_DealItem, AddDealItem, DelDealItem, AddDealClient, DelDealClient, GetDealItemList, GetDealInventory).
- Backup: verify-20261125\pre-install-deal-shop-fix-20261126-041105\ (old definitions, RC627_DealItem-before.csv, undo.sql).
- First two --apply tries rolled back (nothing installed): (1) a refusal inside BuyDealItem did ROLLBACK of the caller's whole transaction (procedure defect only visible under the self-test's outer transaction; now savepoint when @@TRANCOUNT>0); (2) AddDealClient relied on the OUTPUT starting NULL (now sets NULL first).
- Self-test (rolled back) passed all checks; the test character money edits were inside the savepoint and rolled back. Not run against a server: real-play unverified.

## 2026-11-26 quest dialog markup (install-quest-dialog-markup627.py --apply, servers stopped)
- GameDefinition.dbo.RC_GetQuestList: Nvarchar3/Nvarchar5 widened to nvarchar(400); Nvarchar3 (offer) and Nvarchar5 (reward) of all 1,596 rows are now `<d><p><t>..</t></p></d>` (ARBITRARY: row 627042 offer text = its name; empty Nvarchar4 -> "보상을 받으세요.").
- First apply rolled back: the check expected 21 columns, but dbo.GetQuestList returns 19 (contract col0..col18; the table has 21). Expectation fixed, second apply committed.
- Backup + undo: verify-20261125\pre-install-quest-dialog-markup-20261126-054003\ . GameServer restart required. Status: installed, real-client UI check (QqStart from UI, reward dialog) not done.

## 2026-11-26 inventory-range-fix627 (GameDB00, instance RC627H231127)
- `python install-inventory-range-fix627.py --apply`, servers down. Installed: function RC627_InventoryCapacity; procedures GetInventoryItem, MoveCarInventoryItem, ReplaceCarInventoryItem, OverwriteCarInventoryItem, MergeCarInventoryItem, RC627_GrantInventoryReward (CREATE OR ALTER).
- First --apply rolled back (self-test fixture 12585 had a full garage); the fixture choice now needs free cells (used racer 80). Second --apply committed, self-test passed in a rolled-back savepoint, RC_GetInventoryItem still 660 rows.
- Backup / undo: `verify-20261125\pre-install-inventory-range-20261126-063902\` (old procedure texts, out-of-range-rows.csv, undo.sql). No data changed. Not yet checked by a real client (verifier).

## 2026-11-26 09:14 round25-fix627 설치 + DLL 0.24.0 배치 (메인 세션)
- `python install-round25-fix627.py --apply`: 자체 시험 전부 통과, 커밋. 백업·되돌리기 `verify-20261125\pre-install-round25-20261126-091430\undo.sql`. D1 12행 삭제, D2 12대, D3 3대, D4 10대, VIP 상품 2개.
- DLL 배치: GS 0.24.0-round21(DEF201F2…D082) → `server\GameServer\rc627gs.dll`, MA 0.5.0-round21(C9C662CE…B995) → `server\Agent\Messenger\rc627ma.dll`. 이전 DLL(GS 0.22.0 B96A093D…, MA 0.4.0 601A87A9…)은 `verify-20261125\pre-deploy-round21-20261126\`.
- 실기 확인 없음(27차에서 확인).

## 2026-11-26 09:53 round26 SQL 3종 설치 (메인 세션, 서버 내린 상태)
- `install-round26-enchant-fix627.py --apply`: 자체 시험 통과, 커밋. SetCarEnchant(소지금 변경 없음, CarIDX upsert), GetCarEnchant, SetCharacterMoney(kind 15 잔액 부족 거절, 임의), RC_Enchant BtOverRPM/BtPower real + UX_RC_Enchant_CarIDX. 백업 `pre-install-round26-enchant-20261126-095307\`.
- `install-round26-cook-inventory-fix627.py --apply`: 자체 시험 통과, 커밋. 종류 3 용량 3(임의), 종류 3 행 162개를 창고(종류 10) 43908/43909로 이동. 백업 `pre-install-round26-cook-20261126-095308\`.
- `install-round26-repair-fix627.py --apply`: 자체 시험 통과, 커밋. RC627_RepairInventoryItem 차감액 = 클라 표시 식, NPC 1001 수리 요율 0→20(임의). 백업 `pre-install-round26-repair-20261126-095310\`. GS 재시작 필요.
- 주의: `money-types627.sql`을 이 뒤에 다시 실행하면 SetCharacterMoney의 kind 15 규칙이 사라진다.
- 실기 확인 없음(28차에서 확인).

## 2026-11-26 exteriorJewel 콘텐츠 키 추가 (메인 세션, 서버 내린 상태)
- 28차 결함 N1(변환 창에 같은 외형 2개·드릴·쥬얼을 못 올림, 클라 `0x004DE596`가 exteriorJewel=0을 읽음) 수정. `GetContentRelease`가 20키(끝에 exteriorJewel)를 돌려준다. KR·ZZ 확인.
- `time-change627-content.sql`, `skill-fix627.sql`, `install-kr-time-change.py`, `install-skill-fix627.py`의 키 목록을 20개로 맞춤. 이전 파일과 이전 정의는 `verify-20261125\pre-install-exteriorJewel-20261126\`.
- CS 재시작 필요. 실기 확인 없음(29차).

## 2026-11-26 런처 0.25.0 배치 (메인 세션)
- `native627\dist\pinned-0.25.0\rc627server.exe`(679814FB…09AC, 빌링 창 통합) → `native627\dist\launcher\rc627server.exe`. 이전 파일(3F224EAA…)은 `verify-20261125\pre-deploy-launcher-20261126\`. 실기 확인 없음(29차).

## 2026-11-26 11:15 round28-fix627 설치 (메인 세션, 서버 내린 상태)
- 첫 `--apply`는 설치 스크립트 검사 코드 오류(382행 튜플 풀기)로 롤백. 한 줄 고친 뒤 재실행해 자체 시험 통과, 커밋. 백업 `pre-install-round28-20261126-111513\`.
- GetContentRelease 49키(레이스 키 6개는 `--with-race-keys` 때만, 지금은 꺼짐), RC_CarInfo.PurchaseDate 추가·기존 13,890대 채움(임의: 계정 생성일 + 차 순번 분), GetCarList 10열 = PurchaseDate, NW_BuyCashItem 잔액 부족 Result 3→1.
- CS 재시작 필요. 실기 확인 없음(30차).

## 2026-11-26 12:09 round29 우편 SQL 설치 + GS DLL 0.26.0 배치 (메인 세션, 서버 내린 상태)
- `install-round29-mail-fix627.py --apply`: 자체 시험 통과, 커밋. GetMailList 11열 = 1, 첨부를 모두 수령한 메일은 목록에서 제외(임의). 백업 `pre-install-round29-mail-20261126-120940\`.
- GS `rc627gs.dll` 0.26.0-round22(1F7007DC…F86A) → `server\GameServer\`. 이전(0.24.0 DEF201F2…)은 `pre-deploy-round22-20261126\`. 새 패치: move_box_stack(변환 결과 "받기"), mail_poll_fast(새 메일·선물 5초 확인, 임의). 예상 패치 수 175 / anticheat=0이면 191.
- 실기 확인 없음(31차).

## 2026-11-26 round30-fix627 설치 (메인 세션, 서버 내린 상태)
- `--rehearse` 통과 후 `--apply`. SendMail(착불은 송신 시 차감 없음), MoveAttachItem2CarInventory(수령 시 수신자 차감, 부족 Result 3, 송신자 정산 메일: 임의), MoveAttachMoney2CharacterMoney, 경매·개인상점 판매대금 메일 MailType 15→2, PM_MailAutoReturn, 옵션 없는 룬 행 2개 옵션 채움. 백업은 `pre-install-round30-<시각>\`.
- `install-recovery-auction627.py`를 이 뒤에 다시 돌리면 되돌려진다.
- 실기 확인 없음(32차).

## 2026-11-26 13:11 round31 경매 시각 SQL 설치 (메인 세션, 서버 내린 상태)
- `install-round31-auction-time-fix627.py` `--rehearse` 통과 후 `--apply`. RC627_Auction.DurationHours(기본 24), SetAuctionItem이 기간 저장, GetAuctionList 7·8열 = 등록 시각·기간(이전: 마감·내구도). 백업 `pre-install-round31-20261126-131122\`.
- 실기 확인 없음.
