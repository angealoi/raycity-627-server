# SQL 계약 오류 수정본(2차)과 미설치 묶음 재대조

작성: 2026-11-25, `sql-impl`. 상태: **작성됨, 설치하지 않음, 실기 미검증.** 이번 작업에서 LocalDB에 한 일은 카탈로그·정의 조회(`sys.parameters`, `sys.columns`, `sys.sql_modules`, `OBJECT_DEFINITION`)와 `SET PARSEONLY ON` 구문 검사뿐이다. 예외 하나: 열 범위를 알기 위해 `GameDefinition`의 `RC_GetItemList`·`RC_GetCarList`·`RC_GetSkillInstanceList`에 MIN/MAX 조회를 한 번 했다(정의 테이블, 읽기만). 프로시저 실행, DML, DDL은 하지 않았다. 서버가 켜져 있어도 영향이 없다.

근거 자료: `analysis-v2\60-server627-spec\impl-plan\sql-status.md` 2.2·3·4절, `db-gap\contracts-gs-{params,columns,merged}.csv`, `db-gap\agents\contracts-agents-*.csv`, `db-gap\working-db-audit-errors.csv`(30행), `db-gap\agents\working-db-audit-agents-errors.csv`(13행), `10-server580\GameServer\db\contracts-part{1,2,3,4}.md`, `10-server580\GameServer\handler-details\handlers-part2.md`(행 160~162), `90-audit\db\errata.md`, `features\15-auction-kr-fee.md`, `features\arbitrary-rules.csv`(15-auction 4행).

## 1. 만든 파일

| 파일 | 내용 |
| --- | --- |
| `contract-fixes627b.sql` | 18개 프로시저 ALTER(GlobalAccount 6, GameDB00 8, GameDefinition 4). 이미 설치된 .sql은 건드리지 않았다. |
| `install-recovery-contract-fixes627b.py` | 위 설치기 + 다른 두 설치기가 가져다 쓰는 공용 도구(계약 CSV 대조, PARSEONLY 검사, 설치 전 정의 백업, 시험 도구). |
| `auction-salefee627.sql` + `install-recovery-auction-salefee627.py` | 경매 판매 수수료. `AuctionSellItem` 1개. |
| `native627\sql\credential627b.sql` + `install-recovery-credential627b.py` | 모든 계정의 비밀번호를 검사하는 `InitFromAS`. 새 테이블·열 없음. |
| `guild-membership627.sql`, `car-ext-rent627.sql`, `trade-personalshop627.sql` | 미설치 묶음의 출력 인자 길이 4곳 수정(5절). `gift-accept627.sql`은 변경 없음. |

설치기 공통 규칙: 기본은 **dry-run**(계약 정적 대조 + PARSEONLY + 설치된 정의 해시 비교). 설치는 `--apply --servers-stopped`가 둘 다 있어야 한다. 설치하면 DB별 한 트랜잭션에서 (1) 설치 전 정의를 `verify-20261125\pre-install-defs-b\<DB>.<프로시저>.sql`에 저장, (2) 정의 해시가 작성 때 값과 같은지 확인(다르면 중단, `--accept-changed-prior`로만 우회), (3) ALTER 후 `sys.parameters`·첫 결과셋을 계약 CSV와 대조(OUTPUT 문자열 길이 포함), (4) 서버 SQL 로그인으로 `EXECUTE AS LOGIN` 후 savepoint 안에서 시험, 롤백, (5) 커밋. 증거는 `kr-db-recovery-batches\*.json`.

dry-run 결과(`정적 확인`, 이번에 실제로 돌림): `contract-fixes627b` 18/18 계약 일치·구문 통과·설치된 정의 해시 일치, `auction-salefee627` 1/1, `credential627b` 1/1. 미설치 4묶음 구문 검사 0 오류. 그 밖의 설치기 시험(savepoint 안의 실행)은 **돌리지 않았다**.

## 2. 프로시저별 수정 (2.2절 risky 이상 + U-S2)

계약 행 표기: `GS#n`은 `contracts-gs-*.csv`의 idx, `RA#n`·`MA#n`은 에이전트 CSV의 uid, 오류표는 `working-db-audit-errors.csv`(GS)·`working-db-audit-agents-errors.csv`(AG).

| 프로시저 | DB | 계약 근거 | 달랐던 점 | 고친 방식 |
| --- | --- | --- | --- | --- |
| SetItemTransform | GameDB00 | GS#258, 오류표 | OUTPUT 둘(`@CharacterMoney`,`@Result`)이 맨 앞. 서버 bind는 맨 뒤(서수 60·61). 위치 바인딩이면 60개 전부 두 칸씩 밀림 | 선언에서 두 OUTPUT을 맨 뒤로. 본문 불변. **`RETURN @Result`는 유지**(아래 3절) |
| SetSingleItemTransform | GameDB00 | GS#254, 오류표 | 같음(37개) | 같음. 추가로 끝에 `RETURN @Result`(3절) |
| BuyEventItem | GameDB00 | GS#272, 오류표 | `@EventID,@ApplyStartTime,@ApplyEndTime`이 3~5번, `@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt`가 6~8번이었음(서버는 반대) | 헤더 순서만 계약대로. 본문 불변 |
| EnterGame | GameDB00 | GS#131, 오류표 | `@CharacterName nvarchar(50)`, 슬롯은 40 | 40으로. 본문은 설치본(`@GuildIDX=0`). `guild-membership627.sql`의 EnterGame도 40으로 고침(같은 본문+길드 조회) |
| GetCharacterPassword | GameDB00 | GS#238, 오류표 | `@Password nvarchar(100)`(실제 200바이트), 날짜 둘 `datetime` | `nvarchar(40)`, `smalldatetime`. 저장 날짜가 smalldatetime 범위 밖이면 스텁 날짜로 대체(범위 밖이면 호출이 실패하므로). 명시적 `RETURN 0` |
| SetCharacterPassword | GameDB00 | GS#239, 오류표 | 검증 실패·행 없음에서 `RETURN 1`(서버는 비0을 "DB 실패"로 처리) | 두 경로 모두 `RETURN 0` + `@Result=1`. 예기치 못한 오류만 THROW |
| SetClassRaceTournamentSchedule | GlobalAccount | RA#24, AG 오류표 | 행이 없으면 `THROW 50601`. RA는 exec 실패를 1초 간격 무한 재시도(`RA 0x00491830`) | THROW 제거, `RETURN 1`(행 없음)/`RETURN 0`. 계약에 `@Result` 인자가 없어 반환 코드만 쓴다 |
| SetClassRaceTournamentResult | GlobalAccount | RA#23, AG 오류표 | `THROW 50602` | 같음 |
| GetGuildOilSkill | GlobalAccount | MA#8, RA#35, GS 행(`GS 0x4D8A70`), AG 오류표 | 날짜 열 14·16·17이 NULL 허용 → 서버가 int 3(R5)로 실패 | 날짜는 `ISNULL`(기본 1900-01-01 = `AddGuildOilSkill`이 넣는 값; 16·17은 서로를 먼저 대체). 숫자 열도 `ISNULL(…,0)`(열 타입은 그대로) |
| GetGuildIDX2GuildName | GlobalAccount | GS#30, RA#44, MA#17, 오류표 양쪽, `90-audit\db\errata.md` 3-1 | `@GuildName`에 NULL 대입(R4) | 4절(U-S3). `@GuildName=N''`로 시작, 없으면 `RETURN 1`, 있으면 `RETURN 0` |
| AddCharacter | GlobalAccount | GS#125, 오류표 | `@CharacterMoney bigint`(계약 int), `@CharacterType`·`@InventorySize`·`@CarInventorySize` int(계약 tinyint), `@CarId` int(smallint), `@StartPos_TownCode` int(smallint), `@CarFuelQuantity`·`@StartPos_X/Y/Z` `decimal(18,6)`(계약 real, **risky**) | 계약 타입으로 선언. 본문 불변. 출처: `restore-character-creation.py`가 590 원본 머리글에 `character-creation-body.sql` 본문을 끼움 |
| GetCharacterInfo | GameDB00 | GS#58, 오류표 | 인자 42개 중 8개 위치(계약 24~26 `@AcquirePoint,@ImprovePoint,@LegendAcquirePoint`가 `@FieldSoloRaceWin..` 앞), 길이(Name 50→40, Warehouse 50→40, District 50→20, Intro 255→500, URL 50→100), 타입(`@CharacterID bigint`, smallint 5개, X/Y/Z decimal, `@Result int`) | 계약 순서·타입·길이로 재선언. 본문 값 대입은 설치본(RelaxGauge 포함) 그대로. smallint가 된 7개 열은 범위로 자름(큰 값이 호출 전체를 실패시키지 않게). `@Result`를 1로 시작(행이 없으면 NULL로 남던 것; 계약: `@Result≠0`이면 캐릭터를 만들지 않음). `RETURN 0`. 출처: 590 백업 원본 + `install-recovery-player627.py`의 RelaxGauge ALTER(`preserve_parameters`로 590 서명을 그대로 둠) |
| InitFromGS | GlobalAccount | GS#291, 오류표 | `@GsEmail` 32자(계약 40) | 40으로(benign였으나 같은 파일이라 함께). 출처: 590 원본 + `provision-testuser.py`의 시험 계정 보호 |
| SetReward_Item | GameDB00 | GS#233, 오류표 | `@Result int`(계약 tinyint) | tinyint. 출처: `restore-character-creation.py` |
| GetStockList | GameDefinition | GS#389, 오류표 **blocking** | 열 3 `StockType`이 smallint(계약 int) → 서버의 행 읽기가 이웃 열 2바이트까지 읽음 | `CONVERT(int,StockType)`. 나머지 8열은 설치본. 출처: `install-kr-stock-catalog.py`(및 `install-kr-shop-text.py`의 문구 교체) |
| GetCarDisplayName | GameDefinition | GS#388, AA#22 | 열 1 `CarID`가 int(계약 smallint) | `CONVERT(smallint,…)` 양쪽 SELECT. 출처: `install-kr-car-data.py:79` |
| GetItemList | GameDefinition | GS#15, AA#37 | 열 15개가 계약보다 넓은 정수(id bigint→int, type smallint, MaxStackCnt·Bonding·ItemGrade·ReqUserLevel·ReqCarLevel·ReqCarClass·IsRepairable tinyint, CanUse2·EnduranceMax·EnduranceDecRate·CarID·EquipID·SkillID·CharmType smallint) | 계약 타입으로 `CONVERT`. 조회한 최대값(id 627043, type 321, ReqCarLevel 200, EnduranceMax 15000, SkillID 20010 …)이 모두 범위 안. **범위 밖 값이 생기면 자르지 않고 오버플로 오류**(가시적 실패). 출처: `install-kr-shop-text.py:102` 틀 |
| GetSkillInstanceList | GameDefinition | GS#412, MA#62 | 열 1·2·11이 int(계약 smallint) | `CONVERT(smallint,…)`. 출처: `install-kr-skill-text.py:102` |

계약과 어긋난 채 두는 것(의도): `GetStockList` 등에서 계약이 정수 폭만 다른 benign 9건 중 요청 밖(`GetCarLevelTable`, `GetItemEquipOptionList`, `GetSkillList`, `GetUserLevelTable`, `SetCarLevelInfo`, `SetCharacterLevelInfo`)은 손대지 않았다.

## 3. 판단한 지점(계약 밖 또는 감사 판정과 다른 것)

1. **`SetItemTransform`의 `RETURN @Result`는 오류가 아니다 — 유지.** 감사표는 "계약 (a): RETURN 0 필수인데 0이 아닌 RETURN"이라 했으나, `handlers-part2.md` 행 160·161은 PqCookItem·PqBindItem이 `@Result`를 **읽지 않고** "exec 성공 && RETURN 0"만 성공으로 본다고 적는다(`정적 확인`). 거절된 변환을 서버에 알리는 수단은 비0 RETURN뿐이다. 이 줄을 0으로 바꾸면 거절된 요리·귀속이 성공으로 처리돼 `@CharacterMoney`가 소지금에 반영된다. 감사 행(working-db-audit.md 94·95행의 "미확인")은 "의도된 동작"으로 재분류해야 한다.
2. **`SetSingleItemTransform`에 `RETURN @Result`를 추가**(본문 로직 불변이라는 지시에서 벗어난 유일한 곳). PqLotteryItem도 `@Result`를 읽지 않으므로(행 162, 동기 경로는 "SP 실행 성공 → `PrLotteryItem` 결과 0"), 설치본은 거절돼도 클라이언트에 당첨을 알렸다. 성공 경로는 같다(`@Result=0`→`RETURN 0`). verifier가 복권 한 번과 거절 한 번을 실기로 보면 된다.
3. **`SetCharacterPassword`의 입력 `@Password`는 `nvarchar(200)` 유지.** 입력 인자 길이는 계약에 없다(서버는 문자열 길이만큼 보낸다). 40으로 줄이면 41자 이상이 조용히 잘려 저장되고, 나중에 원문과 비교하면 틀려 잠긴다. 지금처럼 `LEN>40`을 `@Result=1`로 거절하는 쪽이 안전하다. 40은 읽는 쪽(`GetCharacterPassword`의 OUT)에 적용했다.
4. **`GetCharacterInfo`의 `@Result` 초기값 1**: 계약 문서가 "0이어야 생성, ≠0이면 널 캐릭터"라고 적었고 설치본은 행이 없으면 NULL이었다(추론: NULL을 서버가 0으로 읽으면 빈 캐릭터가 만들어진다). 존재하는 캐릭터의 결과는 같다.
5. **`AddCharacter` 타입 축소**: 서버가 실제로 보내는 타입으로 맞췄다. `@CarFuelQuantity`·`@StartPos_*`가 real이 되면 INSERT 때 decimal로 암시 변환된다(본문 불변, 정밀도는 서버가 보내는 real 그대로). 설치기는 AddCharacter를 **실행해 보지 않고** 계약 형태 대조만 한다(캐릭터를 만들기 때문). 실기 때 캐릭터 생성 한 번 필요.
6. **`InitFromAS`의 `Ban`**: 설치본이 시험 계정에만 `Ban=0`을 요구하므로 같게 뒀다(일반 계정에 `Ban` 검사를 넣을지는 호출자 결정; 넣으면 한 줄).
7. **경매 수수료는 `AuctionSellItem`(KR 다단계 1단계)에서 공제**한다. 판매자 대금 메일(`MailState 3`)이 이 단계에서 만들어지고, 구매자는 `AuctionBuyItem`에서 전액을 낸다. 취소(`AuctionCancelSellStep`) 후 재예약하면 새 메일이 새 규칙으로 만들어진다. **수정 전 예약(State 4)에 이미 있는 메일은 전액 그대로**다.

## 4. U-S3 `GetGuildIDX2GuildName` — 한 본문으로 양립 가능(판정)

- GS(`0x004DC750`, 계약 c): exec 실패 → 1초 Sleep 후 무한 재시도. 성공 후 `@RETURN_VALUE`가 0일 때만 `@GuildName`을 복사해 true, 아니면 false(`contracts-part1.md` 30절, `정적 확인`).
- RA(`0x004E8830`): exec 실패 → 무한 재시도. `RET≠0`이면 "이름 없음"(`RA 0x004E88B6`, `90-audit\db\errata.md` 3-1).
- MA: 호출 지점 없음(죽은 코드).
- 두 서버 모두 **비0 RETURN을 정상 응답("이름 없음"/false)으로 해석하고, 오류만 재시도 루프로 간다.** 그래서 `RETURN 0`(있음)/`RETURN 1`(없음), 오류 없음, 이 한 본문이 양쪽에 맞는다. 감사표의 "RETURN 1 → DB 실패"는 호출 도우미 H1/H2(`0x00551270`) 계열의 규칙이고, 이 프로시저는 도우미를 거치지 않고 직접 실행되는 (c)형이라 해당 없다. 바뀐 것은 NULL 대입(R4)을 빈 문자열로 바꾼 것뿐.
- `미확인`: GS 호출자(`0x70FA80`, `0x70FCC0`, `0x714000`, `0x715390`)가 false를 받았을 때 하는 일은 읽지 않았다. 설치본도 같은 동작이었으므로 새 위험은 없다.

## 5. U-S2 출처와 U-S4 판정, 미설치 4묶음 재대조

### U-S2: 8건의 출처(위 2절 표의 "출처")

| 프로시저 | 출처(`추론`: 설치 이력 파일과 DB 정의 대조) |
| --- | --- |
| AddCharacter, SetReward_Item | `restore-character-creation.py`(590 머리글 + `character-creation-body.sql`) |
| GetCharacterInfo | 590 원본 서명 + `install-recovery-player627.py`(`preserve_parameters`) |
| InitFromGS | 590 원본 + `provision-testuser.py` |
| GetStockList | `install-kr-stock-catalog.py`, `install-kr-shop-text.py` |
| GetItemList | `install-kr-shop-text.py:102`의 `ALTER PROCEDURE dbo.{procedure} AS` 틀 |
| GetCarDisplayName | `install-kr-car-data.py:79` |
| GetSkillInstanceList | `install-kr-skill-text.py:102` |

이 파일들을 **다시 돌리면 이번 수정이 되돌아간다**(6절 "다시 돌리지 말 것").

### U-S4: 설치기 DML — 롤백됨(판정, 고치지 않음)

- `install-recovery-trade-personalshop627.py:61`(`set_money`의 `UPDATE RC_CharacterInfo SET CharacterMoney`)와 `:80`(시험 행의 `ItemIDX=InventoryItemIDX`), `install-recovery-car-ext-rent627.py:141`(시험 행의 `ItemIDX=InventoryItemIDX`)은 모두 `verify(cursor)` 안에 있다. 공용 `install()`(`install-recovered-procedures.py`)이 verify 전에 `SAVE TRANSACTION VerifyRecovery`를 하고 `finally`에서 `ROLLBACK TRANSACTION VerifyRecovery`를 하며(`정적 확인`), 두 SQL 파일의 COMMIT은 모두 `IF @Own=1`로 보호돼 중첩 호출에서 커밋하지 않는다(grep으로 무조건 COMMIT 0건 확인). 실데이터 변경이 아니라 시험 중 일시 변경이다. 단 시험이 **시험 레이서 12579·12585의 행을 트랜잭션 안에서 잠그고 바꾸므로** 서버가 꺼져 있을 때만 돌려야 한다(설치 규칙과 같음).
- 설치기 `trade-personalshop`은 savepoint 전에 새 테이블 4개를 만든다(이것은 롤백되지 않고 의도된 설치).

### 미설치 묶음 4개: 계약 CSV와 재대조

방법: SQL의 모든 프로시저 헤더를 계약 변형(GS idx별, 에이전트 uid별)과 대조(`install-recovery-contract-fixes627b.py`의 `static_check`), 결과셋은 SELECT 열 목록을 계약 열 타입과 직접 대조, RETURN은 비0 `RETURN` 문 검색.

| 파일 | 결과 |
| --- | --- |
| `gift-accept627.sql`(개정판, 6개) | 인자·열(`GetCarInventoryList` 4열, `GetInventoryItem` 11열)·RETURN 모두 일치. **변경 없음** |
| `trade-personalshop627.sql`(19개) | `GetPersonalShopInventory`의 OUT `@ShopTitle`이 100자(계약 200, 짧음, benign) → 200으로 수정. 결과셋 11열 일치. `RC627_TradeRestore`는 계약 없는 보조 |
| `guild-membership627.sql`(프로시저 17개 정의, GameDB00·GlobalAccount) | `EnterGame` `@CharacterName` 50→40, `GetGuildGroupList` `@GuildName` 50→20(길드 이름이 20자를 넘으면 서버 슬롯이 넘침) 수정. `SetIncreaseGuildMember` 두 정의는 GS#201(gameDb)·GS#202(globalDb)에 각각 일치. 결과셋 `GetGuildGroupList` 3열·`GetGuildMemberList` 12열 일치 |
| `car-ext-rent627.sql`(7개) | `GetRentCarInfo` `@CarName` 50→40 수정. `GetRentCarList` 14열 일치 |

이 4개 외 위반(THROW 사용 등)은 찾지 못했다. 단 `GetInventoryItem`·`GetRentCarInfo`·`SetCarExtState` 등은 의도적으로 THROW를 쓰며(서버가 exec 실패를 실패 응답으로 처리한다는 계약 근거가 각 파일 주석에 있음) 감사 기준과 충돌하지 않는다. `guild-membership627.sql`의 `KNOWN_PRIOR["EnterGame"]` 표지(`@GuildIDX = 0`)는 `contract-fixes627b.sql`의 EnterGame 본문에 그대로 있어, 그 설치기의 선행 정의 해시 확장이 계속 동작한다(`정적 확인`).

## 6. 설치 순서와 주의

1. `contract-fixes627b` (`python install-recovery-contract-fixes627b.py --apply --servers-stopped`; DB 3개를 GlobalAccount → GameDB00 → GameDefinition 순으로 각각 한 트랜잭션).
2. 그 뒤에 `guild-membership627`(EnterGame을 길드 조회판으로 덮음). 순서가 바뀌면 `contract-fixes627b`가 EnterGame을 `@GuildIDX=0` 판으로 되돌린다.
3. `gift-accept627`, `car-ext-rent627`, `trade-personalshop627`, `auction-salefee627`, `credential627b`는 서로 독립이다(`auction-salefee627`은 설치된 `auction-settlement627`이 전제).
4. **다시 돌리지 말 것**: `character-selection.sql`(EnterGame을 길이 50으로, GetCarList·GetRentCarList를 car-acquire 이전 판으로 되돌림), `item-transform627.sql`·`event-purchase627.sql`·`character-mgmt627.sql`·`tournament-brackets627.sql`·`guild-lookup627.sql`·`guild-fuel627.sql`(옛 서명), `auction-settlement627.sql`(수수료 되돌림), `restore-character-creation.py`(AddCharacter·SetReward_Item), `install-kr-shop-text.py`·`install-kr-stock-catalog.py`(GetItemList·GetStockList), `install-kr-car-data.py`, `install-kr-skill-text.py`, `provision-testuser.py`·`provision-korean-name-tester.py`(InitFromGS·InitFromAS를 시험 계정판으로 덮음), `native627\sql\credential627.sql`(새 테이블 `RC627_Credential`을 만드는 구판 — `credential627b`와 택일).
5. 옛 설치기 `install-recovery-event-purchases627.py:75`의 시험은 `BuyEventItem`을 **옛 인자 순서로 위치 호출**한다. 수정 후 다시 돌리면 실패한다(서버 순서가 맞다). 그 파일은 이번 범위 밖이라 두었다.
6. `install-kr-item-transform.py`는 이름 바인딩(`@CharacterMoney=@money OUTPUT,…`)으로 호출하므로 재선언의 영향이 없다.

## 7. 사용자 승인이 필요한 것과 아닌 것

| 구분 | 항목 |
| --- | --- |
| 승인 불필요(기존 프로시저 ALTER만, 테이블·열·기존 행 변화 없음) | `contract-fixes627b`, `auction-salefee627`, `gift-accept627` 개정판 |
| 승인 불필요(스키마는 그대로, 단 정책이 바뀜 — 알리고 진행 권장) | `credential627b`: 인증 없던 일반 계정이 "첫 로그인 비밀번호가 등록되고 이후 일치해야 통과"로 바뀐다. 데이터 쓰기는 `RC627_TestCredential`에 **새 행 INSERT**(일반 계정의 로그인 시), 기존 행은 수정하지 않음(test 계정 행 포함) |
| 승인 필요(새 테이블) | `trade-personalshop627`: `RC627_PersonalShop`, `RC627_PersonalShopPrice`, `RC627_TradeDone`, `RC627_TradeWait` · `guild-membership627`: `RC627_GuildGroup`, `RC627_GuildMember`, `RC627_GuildLeave`(GameDB00), `RC627_GuildDailyLog`, `RC627_GuildPlayLog`, `RC627_GuildBattleLog`(GlobalAccount) · `car-ext-rent627`: `RC627_CarExt`. (sql-status.md 3절은 GuildBattleLog·GuildPlayLog를 5개 중 일부로 적었으나 파일에 실제로 만들어지는 것은 위 6개) |
| 승인 필요(기존 행 UPDATE) | 길드 1 회원 CharacterID 11204의 `GuildGroupIDX 1→7`, `Role 1→255`, `CurGuildMember` 갱신: `guild-membership627.sql`에는 없고 `specs-20261124\guild-membership.md` 323행이 따로 적은 이전 작업. 이번에도 만들지 않았다 |
| 이름 접두 | 새 테이블은 모두 `RC627_`(구 규칙). sql-status.md 5절의 권고("2026-11-25 승인 이후 새 영속 상태는 `RAY_`")와 다르다 — 이 묶음들이 그 승인 이전 작성물이라 그대로 뒀다. 이름을 바꾸려면 호출자 결정 |

## 8. 못 고친 것 / 남은 것

- **스텁**(`AddMission`, `GetBonusTime`, `GetAuctionSellLog`, `SetAntiAddictTime`, `GetCharacterStateRename`, `GetRentCarList` 상수 본문): 기능 단계 작업이라 이번 범위 밖. `GetRentCarList`는 `car-ext-rent627.sql`(미설치)이 구현한다.
- **`BuyAuctionItem`**(단일 단계 경로)에는 판매 수수료를 넣지 않았다. KR은 다단계 경로(`90-audit\db\errata.md` 5-1)라 서버가 호출하지 않는다. 다른 국가 경로까지 같게 하려면 호출자 지시가 필요.
- **경매 설계 중 SQL 밖**: `PrBuyAuctionEntry` 결과 5 → 205(방어용), SellFee 불일치 −1, 수수료 함수 `0x004DF910` 패치(G04), 목록 종류 125·36·126~130(F15-1)은 EXE·AA 영역이다. SQL의 수령액 하한 0만 구현했다.
- **임의 규칙 표기**: 경매 판매 수수료(`arbitrary-rules.csv`에 이미 있음)와 `credential627b`의 "최초 사용 시 등록"은 SQL 머리글에 임의라고 적었다. `arbitrary-rules.csv`에는 후자를 아직 올리지 못했다(이번 허용 파일 밖) — 호출자가 `27-kr-deal-password`와 별개 행으로 추가해야 한다.
- 설치 시험이 서버 로그인으로 `GameDB00.dbo.GuildOilSkill`·`RC627_Auction` 등에 직접 INSERT한다. 그 로그인이 해당 DB에 쓰기 권한이 없으면 설치기가 시험에서 멈추고 **전체를 롤백**한다(안전하지만 설치되지 않음). 기존 설치기도 같은 방식이라 문제 없을 것으로 본다(`추론`).

## 9. verifier가 실기에서 볼 지점

| 프로시저 | 볼 것 |
| --- | --- |
| EnterGame | 캐릭터 선택이 응답 없이 끝나지 않는지(`@CharacterName` 40자). `guild-membership627` 설치 뒤에는 `@GuildIDX`가 길드 번호 |
| GetCharacterInfo | 캐릭터 목록 진입 후 레벨·위치·전적(특히 `AcquirePoint/ImprovePoint/LegendAcquirePoint`와 `FieldSoloRace*`가 바뀌어 읽히지 않는지)·소지금 |
| BuyEventItem | 이벤트 상품 구매 성공/중복 구매 거절 |
| SetItemTransform / SetSingleItemTransform | 요리·귀속·복권 각각 성공 1회, 재료를 일부러 틀리게 한 거절 1회(이제 복권도 거절을 알린다) |
| Get/SetCharacterPassword | 거래 비밀번호 설정·변경·잠금(`ErrorCount`/`LockState`) |
| GetGuildOilSkill | 길드 연료 화면(날짜 NULL 행이 있던 길드) |
| GetGuildIDX2GuildName | 존 토너먼트(GS)·존 배틀(RA)이 길드 이름을 표시 |
| SetClassRaceTournament* | 클래스 레이스 토너먼트 진행 중 RA가 멈추지 않음 |
| GetStockList / GetItemList / GetCarDisplayName / GetSkillInstanceList | 기동 시 상점·아이템·스킬 로딩(열 3 `StockType` 오염이 사라졌는지: 상점 이름이 한 글자씩 어긋나지 않는지) |
| AddCharacter / SetReward_Item | 캐릭터 생성 1회, 튜토리얼 보상 아이템 1개 |
| AuctionSellItem | 10,000 등록(수수료 300) → 구매 → 판매자 메일 8,800. 1,200 이하 가격은 0 |
| InitFromAS | testuser·testuserkr 기존 비밀번호 로그인(실기). 그 밖 계정: 첫 로그인 통과 후 틀린 비밀번호 거절. `arm-login627.py`가 `added_guard` 문구를 찾는지 |

## 10. 서버가 호출해 본 것인가

아니다. 모든 항목은 **작성됨, 실기 미검증**이다. 정적 확인된 것은 계약 CSV와의 헤더 대조, 서버 쪽 구문 검사(PARSEONLY), 설치된 정의 해시, 4개 묶음의 구문·헤더 대조뿐이다.
