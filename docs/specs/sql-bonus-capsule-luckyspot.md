# SQL: 보너스 캡슐 정의 데이터와 럭키 스팟 (작성 2026-11-25, sql-impl)

상태: **작성됨, 공유 인스턴스에 설치하지 않음, 서버·클라이언트 실기 미검증.** 공유 LocalDB `(localdb)\RC627H231127`에는 SELECT, 카탈로그 조회, `SET PARSEONLY ON`(설치기 dry-run)만 했다. 실행 검증은 사설 인스턴스 `RC627W3Scratch`(이전 작업이 만든 `RC627H231127`의 스키마·GameDefinition 데이터 복제, 캐릭터 없음)에서 했다. 서버·클라이언트는 띄우지 않았고 DROP·TRUNCATE·복원·삭제 문장은 없고, 테스트 계정·캐릭터 12579/12585는 읽지도 쓰지도 않았고, 테이블·열 구조는 바꾸지 않았고, `native627\`은 건드리지 않았다. WORK = `runtime-627-headless-20261123-112708`.

## 1. 만든 파일 (WORK)

| 파일 | 내용 |
| --- | --- |
| `bonus-capsule-luckyspot627.sql` | 데이터 INSERT/UPDATE(GameDefinition 7배치) + `dbo.RAY_GiveItemCount`(GameDB00). `-- @@DATABASE` 구분, `CREATE OR ALTER`, 다시 실행해도 안전 |
| `install-bonus-capsule-luckyspot627.py` | 설치기. 기본 dry-run. `--apply --servers-stopped`(공유 인스턴스), `--instance <이름>`(사설 인스턴스는 `--servers-stopped` 불필요), `--database` |
| `gen-luckyspot627.py` | 럭키 스팟 행을 도로 데이터에서 뽑는 생성기(근거 재현용; SQL 파일의 행은 이것의 출력). `--sql`은 VALUES 행, 인자 없으면 근거 통계 |
| `specs-20261125\sql-bonus-capsule-luckyspot.md` | 이 문서 |

`specs-20261125\bonus-capsule-contract.md`(DLL 담당 작성)가 이미 있어 그대로 따랐다. 최종 시그니처는 그 문서 2절과 같다: `dbo.RAY_GiveItemCount(@CharacterID int, @CarInventoryIDX int, @InventoryCellNo int, @ItemID int, @Count int, @Result int OUTPUT)`, RETURN 0, 결과셋 없음, `@Result` 0 = 전부 지급 / 2 = 아무것도 지급 안 됨. 그 문서가 DLL에 거는 조건(레시피 종류 3·입력 `{캡슐, 1}`이 캡슐마다 정확히 1개, 출력은 ProcessKind 3 한 그룹, 합 1..65535, 레인은 ItemID 0·Quantity 액수)을 이 SQL이 모두 만족함을 설치기가 설치 직후에 검사한다.

## 2. 추가·수정되는 행 (GameDefinition)

### 2.1 `RC_GetItemList` 추가 2행 (근거: KR 캐시 04 `data04.obj_at_ItemDefItem.csv` 행 2296·2297, 열 단위 일치를 설치기 dry-run이 검사)

| id | name | type | Buy | Sell | MaxStackCnt | Bonding | Descc | IconID | 나머지 열 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 19984 | 골드캡슐 | 16 | 0 | 0 | 10 | 0 | (빈 문자열) | 401099 | 19993 행과 같이 0/빈 문자열 |
| 19985 | 실버캡슐 | 16 | 0 | 0 | 10 | 0 | (빈 문자열) | 401098 | 〃 |

type 16은 캐시 04의 Item 클래스(GS `0x004D3E40` 분기 12–29)라 캐시에 나간다. `GetItemList`는 `RC627_KoreanItemText`에 이 id가 없으므로 `name`을 그대로 낸다.

### 2.2 `RC_GetItemList` 수정 5행 (KR 캐시 04 값으로. 설치기가 변경 전 행을 `verify-20261125\pre-install-defs-bonus\<인스턴스>.GameDefinition.RC_GetItemList.<시각>.json`에 저장, 덮어쓰지 않음)

| id | 열 | 전 | 후 | 비고 |
| --- | --- | --- | --- | --- |
| 19538 | IconID | 0 | 401096 | 명세가 지적. 이름·설명은 `RC627_KoreanItemText`가 이미 "데미지 쥬얼"로 덮으므로 원본 열의 `???`는 그대로 둠(출력에 영향 없음) |
| 5289 | MaxStackCnt | 2 | 10 | 명세가 지적(골드 캡슐이 6개를 줌) |
| 5289 | IconID | 100003 | 400266 | 〃 |
| 5289 | SellPrice | 10 | 50 | **명세 밖**: KR 캐시와 열 단위로 맞추다 발견 |
| 5289 | Bonding | 1 | 0 | **명세 밖**: 〃. 서버 로직이 이 열을 쓰는 곳은 확인하지 않았다 |
| 14670, 14671, 14672 | MaxStackCnt | 10 | 20 | **명세 밖**: 실버 풀 아이템(쥬얼 조각)인데 KR은 20. 올리기만 하므로 기존 인벤토리와 충돌 없음 |

보상 풀 32개 아이템(실버 16종 + 골드 18종, 룬 원석·황금키트 조각은 겹침, 레인 제외)과 두 캡슐, 합쳐 34개가 서버 `GetItemList` 출력에서 KR 캐시 04와 (type, Buy, Sell, MaxStackCnt, Bonding, IconID) 전부 같다. 위 6개 id가 풀 안에서 서버 값과 달랐던 전부이고, 서버에 없던 풀 아이템은 두 캡슐뿐이었다.

### 2.3 레시피 (`RC_ItemTransform` 2행, `RC627_TransformSteps` 56행)

- `RC_ItemTransform(ItemId, Unknow1, Unknow2)` = `(6615, 3, 0)`, `(6616, 3, 0)`. 
- `RC627_TransformSteps(RecipeID, Ordinal, ProcessKind, ItemID, Quantity, Weight)`: Ordinal 0 = `(1, 캡슐, 1, 0)`(골드 19984, 실버 19985), Ordinal 1.. = KR 캐시 12 `list20`의 순서 그대로 `(3, ItemID, Quantity, Weight)`. 골드 28개 출력, 실버 26개 출력. 레인은 `ItemID 0`, `Quantity = 액수`. 순서·수량은 설치기 dry-run이 `data12.csv`(키 6615/6616)와 비교한다.
- **임의 값: Weight** (KR 캐시에는 가중치가 없다). 명세 1.6의 값을 썼다. 각 풀의 합 1000. "레인이 흔하고 고가가 드물게": 레인 합 실버 490 / 골드 460(비율 0.49 / 0.46).
  - 실버: 쥬얼 조각 3종 각 40, 룬의 원석 20, 업그레이드 공구 상자 30, 황금키트 조각 30, 물약·향수 4종 각 40, 보석 6종 각 25, 레인 100:120, 500:110, 1000:100, 2500:60, 5000:50, 25000:20, 30000:15, 50000:10, 100000:4, 1000000:1.
  - 골드: 쥬얼 8종 각 15, 룬 원석×5 50, 스페셜 칩×3 40, 물약·향수 6종 각 35, 황금키트 조각×5 60, 보석 조각×6 60, 레인 600:100, 3000:100, 6000:90, 15000:60, 18000:50, 150000:25, 180000:20, 300000:10, 600000:4, 6000000:1.
- 입력 캡슐 하나를 쓰는 종류 3 레시피가 캡슐마다 정확히 1개인지(클라이언트 조건)도 설치 직후 SQL로 센다.
- 기존 `ApplyItemTransform627`(레인만 있는 단일 결과 복권용 검사)은 이 레시피를 레인 지급 경로로 받지 않는다(출력이 여럿). DLL은 이 경로를 쓰지 않는다.

### 2.4 `LuckySpotList` 추가 246행 (id 6270101–6270346, 지역 0 = kr)

- 스키마는 `(Int1 SpotID, Tinyint2 종류, Smallint3 RegionCode, Int4 TileX, Int5 TileY, Nvarchar6 "x y z")`. 설치된 `GetLuckySpotList`가 `SELECT * FROM dbo.LuckySpotList`라 프로시저는 바꾸지 않고 행만 넣는다. 자리표시 2행(id 1, 2)은 지우지 않았다(삭제 문장 금지; 그룹당 1행이라 스폰 0, 키가 현실 타일과 겹치지 않음). `lucky-spot627-local.sql`은 이것으로 대체되며, 그 파일의 가드(행 수 2)가 설치 후 실행을 막는다.
- 30개 타일: 시작점(0,0)에 모이는 (999,999), (999,1000), (1000,999), (1000,1000)을 포함한 중앙 12개 타일은 타일당 10행(스폰 floor(10×30/100)=3), 나머지 18개 타일은 7행(스폰 2). 합 72개 스폰(LuckySpotPercentage 30 기준).
  - 중앙(10행): (998,997) (998,998) (999,997) (999,998) (999,999) (999,1000) (1000,998) (1000,999) (1000,1000) (1001,1000) (1001,1001) (1002,1000)
  - 그 밖(7행): (987,1011) (988,1010) (988,1013) (989,1013) (990,1013) (991,1008) (991,1013) (991,1014) (992,1014) (993,1013) (993,1014) (994,1002) (994,1003) (994,1008) (994,1013) (994,1014) (996,995) (998,1014)
- 종류(tier 0/1/2) 분포 122/73/51. 순환 패턴을 타일 번호로 어긋나게 해 한 타일의 앞쪽 행에 여러 종류가 오게 했다. 종류별 보상(레인 액수, 럭키 레인 때 아이템)은 GS 실행 파일 안의 표(`dbl_8FDAB8`/`dword_8FDA90`, `dbl_8FDB30`/`dword_8FDB78`)이고 DB에 보상 정의는 없다. 그래서 계약상 채울 보상 열이 따로 없다(종류 값만 0..2).
- **임의 값: 타일 선택, 위치, 종류 배정, 행 수.** 원본 좌표는 어디에도 없다(590 덤프도 자리표시 2행). 규칙과 근거(생성기 `gen-luckyspot627.py` 머리글):
  - 좌표 체계: 위치 문자열 `"x y z"`는 공백 구분, x·y가 지면 평면, z가 높이. 타일 = `floor(좌표/512)+1000`(X와 Y 각각). 627 클라이언트 차량 배치점 3,688개 전부가 이 식을 만족한다(위반 0). 클라이언트 `kr` 지역의 RegionCode는 0.
  - 도로 위: 580 RaceAgent `road_kr.bin`과 627 클라이언트 `etc\traffic.jmd\road_kr.bin`을 둘 다 파싱(`analysis-v2\_work\ra-data-files\roadkr.py`)해, 길이 300 m 이상 주요 도로의 중심선 위에서 12 m 간격으로 뽑았다. 두 파일의 같은 위치 모두 중심선에서 0.5 m 안(둘의 기하가 같다). 도로 높이는 클라이언트 차량 배치점 높이와 같다(중심선 4 m 안의 1,293점에서 차이 중앙값 0.00 m).
  - 높이 = 도로 높이 + 1.3 m(이전 실기에서 클라이언트가 받아 초기화에 성공한 두 스팟이 지면 약 21.3 위 22.45·22.60이었던 것과 같은 간격).
  - 타일은 클라이언트 `kr` 필드 데이터가 있는 타일(차량 배치 CSV의 301개 타일)만; 타일 경계에서 20 m 이상 안쪽(설치기는 10 m로 재검사), 같은 타일의 점끼리 45 m 이상.
  - 독립 지지 증거: 246점 중 156점은 클라이언트 차량 배치점 60 m 안(중앙값 45 m). 나머지는 배치점이 성기게 있는 구간.
- 이전 `lucky-spot627-local.sql` 8행은 이 식으로 보면 4행이 타일 키가 틀렸다(y가 음수인데 TileY 1000; 올바른 값은 999). 그럼에도 이전 실기(`kr-lucky-visual-live\lucky-visual-server.ndjson`)에서 두 스팟이 클라이언트에 전달됐다 — 구독이 인접 타일을 넓게 잡는 것으로 보이나 `미확인`.

## 3. `dbo.RAY_GiveItemCount` (GameDB00)

- 파일 `bonus-capsule-luckyspot627.sql` 끝. `RAY_GiveItem`과 같은 방식: `BuyItem`을 한 번에 한 개씩 가격 0, Bonding 0, 내구·기간 없음으로 `@Count`번 부른다.
- **계약 밖이라 정한 지점**(전부 `bonus-capsule-contract.md`와 모순 없음):
  - 한 칸의 최대 묶음은 `GameDefinition.RC_GetItemList.MaxStackCnt`(최소 1). `@Count`가 그보다 크면 아무것도 넣지 않고 2. (명세 문구 "최소 @Count"를 "묶음 한도를 넘기지 않는다"로 해석했다. 한도를 넘겨 쌓는 일은 하지 않는다.)
  - 하나라도 실패하면 이 호출이 넣은 것을 모두 되돌린다: 호출자 트랜잭션이 없으면 자체 트랜잭션, 있으면 저장점으로 롤백. `BuyItem` 안에서 예외가 나면(그 프로시저가 자체 전체 롤백 후 `THROW`) 결과 2, 호출자 트랜잭션은 이미 없어질 수 있다(`RAY_GiveItem`과 같은 한계).
  - 인벤토리 소유 검사는 `BuyItem`이 한다(`@CarInventoryIDX`가 그 캐릭터의 창고·차량 인벤토리가 아니면 거절). 칸이 인벤토리 크기 밖이거나 다른 아이템이 있으면 거절. 없는 캐릭터·아이템, 인자 범위 밖(`@Count` 1..255, 칸 0..255, `@ItemID`>0)은 2.
  - `@Result` 값은 0 또는 2만 쓴다. 모든 경로 RETURN 0, OUTPUT은 첫 줄에서 2로 초기화.

## 4. 설치 순서

1. 서버 7종 정지(공유 인스턴스는 `--servers-stopped` 필수; GS가 기동 때 읽는다).
2. `python install-bonus-capsule-luckyspot627.py`(dry-run) → PROBLEM 없음 확인.
3. `python install-bonus-capsule-luckyspot627.py --apply --servers-stopped`. DB마다 한 트랜잭션: GameDefinition(변경 전 행 저장 → 충돌 검사 → 배치 실행 → 검사 → 커밋), GameDB00(기존 정의 저장 → `CREATE OR ALTER` → 인자 대조 → 서버 SQL 로그인으로 저장점 안 행동 검사 → 롤백 → 커밋). 어느 단계든 실패하면 그 DB는 롤백.
4. **GS(와 CS) 재기동**: GS가 기동 때 `GetItemList`·`GetItemTransform`·`GetTransformProcess`·`GetLuckySpotList`를 읽어 캐시 04·12와 스팟 목록을 다시 만든다. 캐시 해시가 바뀌므로 클라이언트는 `PqFirstPacket`에서 새 캐시를 받는다(server-side-cache.md 2.3).
5. 다른 SQL과의 순서 의존은 없다. 필요한 기존 객체는 `GameDB00.dbo.BuyItem`(14인자, 설치기가 확인)뿐이다. DLL(`h_bonus`)이 `RAY_GiveItemCount`를 부르기 전에 설치돼 있어야 한다.

## 5. 확인한 것

| 확인 | 방법 | 결과 |
| --- | --- | --- |
| 구문 | 공유 인스턴스, PARSEONLY, 8배치 | 전부 통과 |
| 파일 데이터 ↔ KR 캐시 | dry-run(DB 불필요) | 캡슐 2행 열 단위 일치; 레시피 6615(28출력)·6616(26출력)이 `data12.csv`와 순서·수량 일치; 가중치 합 1000, 모두 양수; 풀 아이템 32개 전부 KR 캐시 04에 있음 |
| 공유 인스턴스 현재 상태 | SELECT | 캡슐 2행 없음, 5개 수정 행이 KR과 다름(표 2.2), 레시피 6615/6616 없음, `LuckySpotList` 2행, `GetLuckySpotList`는 `SELECT *` |
| 럭키 스팟 규칙 | dry-run | 246행·30타일, 타일당 ≥ 7행, 위치↔타일 식 일치, 모든 타일 872..1127, 경계 ≥ 10 m, 스폰 72 |
| 설치·검사(사설 인스턴스 `RC627W3Scratch`, 두 번 실행) | `--apply --instance RC627W3Scratch` | 두 DB 모두 통과, 두 번째 실행은 변경 없음. 증거 `kr-db-recovery-batches\bonus-capsule-luckyspot-RC627W3Scratch.json` |
| 캐시 04가 새 행을 내보내는지 | 설치된 사설 인스턴스에서 `EXEC GetItemList` | 행당 정확히 1행, 34개 아이템이 KR 캐시 04와 같음, 캡슐 type 16 ∈ Item 클래스, 열 변환 오버플로 없음 |
| 캐시 12 | `EXEC GetItemTransform` / `GetTransformProcess` | 6615·6616이 종류 3으로 1번씩, 출력 목록이 KR과 같음, 누적 가중치 단조·마지막 1000, 캡슐을 입력으로 쓰는 종류 3 레시피 캡슐당 1개, 출력 아이템 전부 정의됨 |
| `GetLuckySpotList` 계약 | `base.live_shape`(계약 CSV 대조) | 열 6개 형식(int, tinyint, smallint, int, int, nvarchar) 통과; 파일 행 246개 그대로 반환; 그룹 32개(자리표시 2 포함), 스폰 72 |
| `RAY_GiveItemCount` 행동 | 설치기 저장점 검사 + 별도 자체 트랜잭션 검사(사설 인스턴스, 임시 캐릭터를 만들고 지움) | 5×19326 한 칸에 5행(ItemIDX=InventoryItemIDX, 영구); 같은 칸에 6개 더 → 5개까지 들어가다 실패해 전부 되돌려 2, 행 5개 그대로; 다른 아이템이 든 칸 2; 묶음 한도 초과 2; 5289×6 한 칸에 6행; 알 수 없는 캐릭터·인벤토리·칸 범위 밖·아이템 0·없는 아이템·개수 0/256·NULL 모두 2; 호출자 트랜잭션 안에서 호출해도 호출자의 `@@TRANCOUNT` 유지 |

실제 서버 SQL 로그인(`RC627GameLocal`)이 `GameDefinition.RC_GetItemList`를 SELECT할 수 있고 `GameDB00.RC_GetInventoryItem`에 INSERT할 수 있음은 공유 인스턴스에서 `HAS_PERMS_BY_NAME`으로 확인했다(`RAY_GiveItemCount`가 3-파트 이름으로 읽는 부분). 서버 로그인으로 프로시저를 실제 실행해 본 것은 공유 인스턴스 설치 때 설치기가 한다(사설 인스턴스에서는 `dbo`로 실행).

## 6. verifier가 실기에서 볼 지점

1. 설치·GS 재기동 후 보너스 캡슐 창을 열면 두 칸에 캡슐 아이콘과 "실버캡슐"/"골드캡슐"(명세 1.8 항 1). 클라이언트 캐시 04에 두 아이템이 들어 있다는 뜻.
2. 점수가 있을 때 캡슐 버튼을 누르면 `PqBonusCapsule`이 나가고 3초 연출에 보상 풀 아이콘이 돈다(캐시 12 레시피가 없으면 패킷이 안 나가는 것이 D1의 관찰 지점; 이제는 나가야 한다).
3. 아이템 당첨 시 `RC_GetInventoryItem`에 해당 칸 행이 수량만큼(골드: 룬 원석 5, 황금키트 조각 5, 보석 조각 6, 스페셜 칩 3 확인), `RAY_BonusCapsule.Points` 감소, `PrBonusCapsule`의 아이템·수량. 가방에 같은 칸이 차 있으면 2(가방 가득).
4. 필드(선릉역 사거리 등 시작 근처)에서 럭키 스팟: 캡처에 `PcAddLuckySpot`, 화면에 스팟이 **도로 위**에 있는지(높이 +1.3 m가 떠 보이는지), 먹으면 `GorEatLuckySpot`, 10초 뒤 재생성. GS 로그의 스팟 생성 수가 설치한 타일 구독 범위에서 기대와 맞는지.
5. 타일 구독 범위가 정말 인접 타일을 넓게 잡는지(2.4 마지막 문단).

## 7. 못 한 것, 불확실한 것

- **실기 미검증**: 서버가 이 프로시저·레시피·행을 읽어 본 적 없다. GS 재기동 후 로그의 캐시 04/12 크기, 스팟 수는 `미확인`.
- 스팟 행 중 어느 행이 먼저 스폰되는지(GS는 그룹의 앞쪽 `n`행을 고르는 것으로 읽혔으나 그룹 내부 순서는 확정 못 했다 — `미확인`). 그래서 모든 행이 도로 위·타일 내부이고 종류가 섞이게 했다.
- 클라이언트가 스팟을 그릴 때 모델·지역 조건(명세 2.7-4)은 화면 확인이 필요하다.
- 원본 좌표·가중치·행 수는 알 수 없어 위 규칙으로 정한 **임의 값**이다.
- `event.xml`의 `<luckyRainEvent>`(럭키 레인 시간대)는 이번 SQL 범위가 아니다(명세 2.5, 설정 담당).
- 공유 인스턴스 설치는 하지 않았다(실기 검증자가 서버를 쓰는 중). 설치기는 공유 인스턴스에서 `--servers-stopped` 없이는 실행되지 않는다.
- 사설 인스턴스 `RC627W3Scratch`에 이 SQL이 설치돼 있다(공유 인스턴스와 무관, 서버가 쓰지 않음). 변경 전 행 백업과 기존 정의 백업이 `verify-20261125\pre-install-defs-bonus\`에 있다(사설 인스턴스 것이다).
