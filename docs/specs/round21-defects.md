# 21차 실기 결함·이상 명세 (round21-defects)

작성 2026-11-26. 근거 = `verify-20261125/native-stage21-live.md`의 "새 결함"·"이상" 절, `native-stage21-*` 이벤트, DB SELECT, 580 GS 의사코드(`analysis-v2/_work/audit-packets-1/gs_plain.ndjson`)와 `580server/GS/GameServer.exe`의 rizin 디스어셈블, 627 KR 클라 의사코드(`analysis-v2/_work/cl-core-net/pc_plain.ndjson`). 실기·DB 쓰기·IDA 쓰기는 하지 않았다.
표기: **정적 확인**(의사코드·디스어셈블에서 직접 읽음) / **실기 확인**(21차 이벤트·화면) / **DB 확인**(SELECT) / **추론** / **미확인**.

## 0. 기존 문서와 다른 결론 (먼저 읽을 것)
1. **구입 한도 창은 5일이 아니라 5분이다.** `contracts-part2.md` 137절과 `sql-deal-shop-fix.md`는 `GetDealInventory @BasicDate`를 "현재 - 5일"이라고 적었다. 디스어셈블로 보면 `0x73AE30`의 인자는 (일, 시, 분, 초/4)이고(`*this = a5/4 + 15*a4 + 900*a3 + 21600*a2`, 단위 4초, 하루 21600), 호출부는 `push 0; push 5; push 0; push 0`이다(`0x55D605`, `0x6E57DE`). 즉 a4(분) = 5다. 근거는 바이트를 직접 읽은 쪽이 더 강하다(정적 확인). 그래서 4번 이상은 결함이 아니라 580 원래 동작이다.
2. **딜러 계약이 없는 이유는 580 설계 누락이 아니라, 우리가 임의로 만든 딜 퀘스트 정의(`sql-dealquest-fix.md`)에 보상 종류 5와 6이 빠졌기 때문이다.** 580의 정상 경로는 딜 퀘스트 보상 종류 5(거래처 계약)와 6(거래 아이템 계약)뿐이다(GM 치트는 제외).
3. **외형 열쇠 문제의 원인은 비트 의미가 아니라 칸 수다.** 비트 의미(1 = 열림)는 같다. 580은 칸 3개, 627은 칸 4개이고, 21차에 누른 칸은 627에만 있는 칸 44(glass2)였다.

---

## 1. (높음) 트렁크 이동 칸 범위 검사 없음 → 클라 로그인 크래시

### 결론
580 GS는 트렁크 안 이동에서 칸 범위를 보지 않는다(정적 확인). 그러므로 범위 검사는 프로시저(Move/Replace/Merge)가 해야 한다. 우리 max 값(`CarInventorySize` = 3)은 맞다(추론). 틀린 것은 프로시저에 검사가 없다는 점이다.

### 580 GS가 하는 것
| 지점 | 내용 | 상태 |
| --- | --- | --- |
| `0x535D70` 이동 검사기 | 인벤토리 코드는 garage 2, equipped 1, trunk 3, box 5, storage 4다(세션 `+0xAE0` 배열의 [1], [17], [18], [5], [6..11]). 출발 코드와 목적 코드가 둘 다 3이면 `case 3`에서 `LABEL_65`로 가고, target≠0이면 `result = 1`이 된다. 칸 번호는 장착 칸(코드 1)일 때만 `0x47FC90`이 본다. **트렁크 칸 상한 검사는 없다** | 정적 확인 |
| `0x55EC20` PqMoveInventoryItem | 출발이 트렁크(`v28[714]` = 세션 +0xB28)이고 목적 칸에 아이템이 있으면(+64≠0) `ReplaceDealInventoryItem`, 없으면 `MoveDealInventoryItem`을 부른다. 요청의 +60 u8 칸을 그대로 넘긴다. 칸을 `+21`(MaxInventorySize)과 비교하는 코드는 없다. 이어서 `0x531D90`으로 트렁크를 다시 읽는다 | 정적 확인 |
| `0x531D90` 트렁크 적재 | `GetTrunkItem` OUT → Inventory 객체 +20 = @InventoryType, +21 = @MaxInventorySize. @CurrentInventorySize는 읽지 않는다. 행의 칸 번호를 +21과 비교하지 않는다 | 정적 확인 |
| 627 클라 Inventory 읽기 `0x487859` | u32 +16, u8 +20(종류), **u8 +21(최대 칸)**, 벡터 +24. 590과 같다 | 정적 확인 |
| 크래시 위치 `0x43218B` | `0x432122`는 28바이트 원소 벡터의 reserve다. 이 함수를 부르는 곳은 `0x430EB1` → `0x42F28B` = `PcEventNpcList` 읽기뿐이다. 즉 크래시 지점 자체는 트렁크와 상관없다. 크래시 주소가 매번 달랐고(0x1, 0x43218B, 0xEA3758, 0xF93252E8) 쓰기 대상이 실수 값(0x41900000)이었다. 범위 밖 칸(5 ≥ 3)을 클라가 칸 배열에 쓰면서 힙을 깨뜨리고, 그 뒤에 할당된 객체가 터지는 것으로 본다 | 추론 |

트렁크 크기의 출처: GameDefinition에는 트렁크 크기 열이 없다(DB 확인: `INFORMATION_SCHEMA`에 `%Inven%`, `%Trunk%` 열 0개). 크기는 클라가 보내는 차량 생성·구입 패킷에서 오고(`AddCharacter` pkt+36, `AcceptGiftCashCar` +40, `NY_BuyCashCar` 패킷 +0x24; analysis-v2 handlers-part1·part2, contracts-part4 316절), `RC_CarInfo.CarInventorySize`에 저장된다. 이 값의 분포는 3이 13,885대, 7이 1대, 0이 3대다(DB 확인). 21차 화면의 트렁크 창(열린 3칸 + 잠긴 3칸)은 +21 = 3과 맞는다(추론).

### 메울 위치: SQL (`deal-trunk-fix627.sql`)
세 프로시저 모두 계약은 그대로 둔다. 바꿀 것은 거절 조건 하나다.
- 공통 크기 조회. To 인벤토리가 트렁크라면(`InventoryType = 2`):
  `SELECT @size = V.CarInventorySize FROM RC_CarInventoryList L JOIN RC_CarInfo V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID WHERE L.InventoryItemIDX = @ToCarInventoryIDX AND L.InventoryType = 2`
  `IF @size IS NULL OR @ToInventoryCellNo >= @size OR @FromInventoryCellNo >= @size` 이면 거절한다. 출발 칸도 검사하는 이유는 Replace·Move가 스왑이라 목적 칸의 내용이 출발 칸으로 가기 때문이다.
- 거절 반환 규칙은 기존 명세를 따른다.
  - Move·Replace: `@Result = 1`, `RETURN 1`. GS가 응답 0을 보내고 DB는 바뀌지 않는다.
  - Merge: `@Result = 1`, `RETURN 0`. GS가 `@Result`를 읽는다.
- 방어(`GetTrunkItem`): 행 SELECT와 `@CurrentInventorySize` 집계에 `AND G.InventoryCellNo < @MaxInventorySize`를 더한다. `@MaxInventorySize`가 0이면 행 0개다. 범위 밖 행은 DB에 남지만 GS와 클라에는 가지 않는다.
  - 이렇게 숨긴 칸으로는 구입이 거절되므로(`BuyDealItem`의 `@InventoryCellNo >= @size`) 칸 충돌은 생기지 않는다.
  - 설치 스크립트가 범위 밖 행을 세어 출력한다(현재 0행, DB 확인).
- `BuyDealItem`과 `SetDealReward_Item`에는 같은 검사가 이미 있다(`deal-shop-fix627.sql` l.145, l.240). 바꿀 것 없음.
- 어댑터·DLL: 할 것 없다. GS는 트렁크 크기를 객체로만 들고 있고, 검사를 넣으려면 DB를 다시 조회해야 하므로 프로시저 쪽이 맞다.

### 검증
1. 12579 트렁크 36674(크기 3)에서 `PqMoveInventoryItem{from = 트렁크 칸 1, to = 트렁크 칸 5}`를 주입한다.
   기대: `PrMoveInventoryItem` 결과 0(실패), DB 칸 불변, 재로그인 정상.
2. 칸 2 → 칸 0 교체(정상 범위)는 계속 통과해야 한다.
3. 칸 5 행을 직접 INSERT한 뒤 로그인한다.
   기대: GS·클라 모두 정상(GetTrunkItem이 숨김). 시험 뒤 행은 삭제한다.

---

## 2. (중간) 딜러 계약을 만드는 정상 경로가 없음

### 580 경로 (정적 확인)
| 경로 | 주소 | 내용 |
| --- | --- | --- |
| 퀘스트 보상 종류 **5** | `0x569B90`. 보상 종류 바이트에서 1을 빼서 switch하므로 case 4가 종류 5다 | `SetQuestReward_DealClient(@CharacterID, @DealClientID = 보상 +4 DWORD, @DealClientIDX OUT)`. 성공(exec 성공 && RETURN 0)하고 `0x536590` 재적재까지 성공하면 `PcDealClientContract{+20 = DealClientID}`를 보낸다. 실패하면 로그 "SetQuestReward_DealClient failed in onQuestComplete" |
| 퀘스트 보상 종류 **6** | 같은 함수의 case 5 | `SetQuestReward_DealItem(@ItemID = 보상 +4)` → `PcDealItemContract` |
| GM 치트 | `0x58E2A0` case 9 / 0x0A | `AddDealClient` / `AddDealItem` (일반 플레이어 경로 아님) |
| 첫 대화·레벨 조건 | `0x6E4270` PqTalkDealClient | 계약을 만들지 않는다. +36 = `0x6DEAA0` → `0x52E850`(계약 맵에 딜러가 있는가), +37 = `0x6DEAD0` = 그 딜러의 딜 퀘스트 중 `0x6AB5F0` 조건(레벨, 차량 레벨, 선행 퀘스트, 반복)을 통과하는 것이 하나라도 있는가. **+37은 계약과 무관하다** |

따라서 580의 흐름은 다음과 같다(추론, 코드 구조에서): 계약 없는 딜러와 대화 → 딜 퀘스트를 받음(+37) → 완료 → 보상 5·6으로 그 딜러와 상품을 계약 → 상점(+36) 열림.

보상 행 형식: `GetQuestRewardList` 행은 (int1 순번, tinyint2 종류, int3 값, int4, tinyint5)이다. 보상 +4 DWORD가 int3이라는 근거는 21차 4009 종류 3 int3 = 440이 실제 `PcUpdateMoney` +440으로 온 것이다(DB 확인 + 실기 확인). 열과 오프셋의 대응을 적재 코드에서 직접 읽지는 않았다.

### 보상 종류 5·6이 없는 이유 (DB 확인)
- `QuestRewardList` 종류별 행 수: 1이 1,596, 2가 1,595, 3이 1,595, 4가 481이다. 5와 6은 0이다.
- 딜 퀘스트 142개(4002~4820)는 `sql-dealquest-fix.md`가 **임의로 생성**했고 보상은 1·3·2뿐이다(예: 4009 = 경험치 25, Rain 440, 차량 경험치 12).
- KR 클라 캐시 `data02.post`에는 상점 → 퀘스트 ID 목록만 있고 퀘스트 내용과 보상은 없다(`sql-dealquest-fix.md`, `cache-catalog.md` 02). 그래서 원본 보상 데이터는 없다(미확인이 아니라 "없음").

### OUT 인자 초기값
- GS는 `@DealClientIDX`를 `DbIntOut`(`0x763A80`, 방향 플래그 1)으로 만들고 값을 넣지 않는다. 출력 전용 RPC 인자이므로 SQL Server가 받는 입력값은 NULL로 본다(추론, OLE DB 출력 전용 인자의 일반 동작). 그래서 GS 경로에서는 현재 `IF @DealClientIDX IS NULL`이 동작할 것이다.
- 다만 sqlcmd·하니스에서 0으로 부르면 행이 안 생기는 것은 실기에서 확인됐다. 입력값에 기대지 않게 고친다.

### 메울 위치: SQL과 정의 데이터 (새 파일 `deal-contract-reward627.sql` 권장)
1. `SetQuestReward_DealClient` 본문을 `AddDealClient`와 같게 바꾼다.
   - 첫 줄에 `SET @DealClientIDX = NULL;`을 둔다.
   - 정의에 없는 딜러면 거절한다: `IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetDealShopList WHERE DealShopID = @DealClientID) RETURN 1;`
   - 나머지는 멱등 INSERT, RETURN 0.
2. 정의 데이터: **임의 규칙, 원본 없음.** 각 딜러(72곳)의 딜 퀘스트 중 `QuestID`가 가장 작은 것 하나에 보상 행을 덧붙인다.
   - `(QuestID, 4, 5, DealShopID, 0, 0)` = 그 딜러와 거래처 계약.
   - 그 딜러가 파는 상품 3개(`RC_GetDealSellItemList`, DB 확인: 모든 상점이 3개)마다 `(QuestID, 5..7, 6, DealSellItem, 0, 0)` = 상품 계약.
   - 그 퀘스트의 레벨 조건은 가장 낮게 둔다: `RC_GetQuestList`의 최소 레벨을 1, 차량 레벨을 1로.
   - 멱등: `NOT EXISTS` 검사. 백업: 바꾸는 퀘스트의 `QuestRewardList`·`RC_GetQuestList` 행.
3. 시험 데이터: 12579의 기존 계약 4행은 그대로 둔다. 새 캐릭터로 흐름을 시험한다.
4. 의존성: 이 경로는 **딜 퀘스트를 UI로 수락할 수 있어야 동작한다.** 21차에서 계약 없는 딜러의 대화가 빈 창에서 멈춘 것과 퀘스트 줄 선택이 멈춘 것(6번)이 남아 있으면, 일반 플레이어는 여전히 시작하지 못한다.

### 검증
1. 계약 0인 새 캐릭터로 딜러 1748과 대화한다.
   기대: `PrTalkDealClient` +36 = 0, +37 = 1 → `PqGetDealQuest` → 퀘스트 목록.
2. 최하 퀘스트를 수락·완료(대상 상점 방문) → `QqReward`.
   기대: `PcDealClientContract{1748}`과 `PcDealItemContract` 3건, DB `RC627_DealClient` 1행, `RC627_DealInventory` 3행.
3. 다시 대화하면 +36 = 1, "거래하기" 메뉴가 보이고 상품 잠금 아이콘이 없다.
4. 미확인: 627 클라가 퀘스트 보상 표시에서 종류 5·6을 어떻게 그리는지(수락 창의 보상 목록). 화면에서 볼 것.

---

## 3. 외형 열쇠 13961이 소모되지 않고 칸이 안 열림

### 결론
627은 외형 칸이 4개(비트 1/2/4/8)이고 580 GS는 3개(1/2/4)만 안다. 누른 "글래스" 칸은 627 전용 칸 44(glass2)였다. GS가 칸 코드를 비트로 바꾸지 못해 결과 2를 보냈고, 클라는 결과 2에 아무 메시지도 띄우지 않는다. 비트 의미(1 = 열림)와 순서는 같다. 서버가 보내는 잠금 값 형식도 같다(u8).

| 필드·함수 | 580 | 627 | 근거 | 상태 |
| --- | --- | --- | --- | --- |
| 칸 → 비트 | '$'(36) → 1, '%'(37) → 2, '&'(38) → 4, 그 밖 0 | 같은 표에 ','(44) → 8 추가 | GS `0x480500`, 클라 `0x488D35` | 정적 확인 |
| `PqOpenExteriorCell` | u64 +24, u64 +32, u32 +40, **u8 +44 칸** | 같음 | layouts-server/client627.jsonl | 정적 확인 |
| `PrOpenExteriorCell` | u8 +20 결과, u8 +21 | 같음 | 같음 | 정적 확인 |
| `PcUpdateCarExtState` | u32 +20 차량, u8 +24 상태 | 같음 | 같음 | 정적 확인 |
| GS 처리기 `0x5AB7A0` | 비트 0 → 결과 2(`SetCarExtState` 안 부름, 열쇠 유지). 차량 +84에 비트가 이미 있음 → 결과 1. 0 = 성공 | — | GS | 정적 확인 |
| 클라 결과 처리 `0xABE344` | — | 0 = `stUseExtKeySucc`, 1 = `stUseExtKeyAlreadyOpen`, 3 = `stUseExtKeyInvalidItem`, 2·4는 메시지 없음 | 클라 | 정적 확인 |
| 클라 클릭 `0xABE752` | — | 칸 비트 & 현재 차량 +204가 ≠0이면 보내기 전에 스스로 "이미 열림"을 띄운다 | 클라 | 정적 확인 |
| DB `RC627_CarExt` 34079 | 7 | 627 기준으로는 glass2(8)가 잠김 → 클라의 잠금 표시가 맞다 | DB | DB 확인 |
| `SetCarExtState` 설치본 | `(@CarExtState & ~7) <> 0`이면 `THROW 50810`(`car-ext-rent627.sql` l.145) → GS를 고쳐도 결과 4 | — | DB | DB 확인 |

새 캐릭터 기본값: 행이 없으면 0(전부 잠김)이다. 열쇠 아이템이 있는 설계와 맞으므로 유지한다(추론). 21차 응답의 실제 결과 바이트(2인지 4인지)는 미확인이지만, 둘 다 메시지가 없으므로 수정안은 같다.

### 메울 위치
- **DLL** (`h_appearance.cpp` 또는 새 `h_extcell.cpp`): GS `0x480500`(cdecl `char f(char cell)`, 호출처는 `0x5AB7A0`과 `0x535D70` 둘뿐)을 대체해 `44 → 8`을 더한다. 나머지는 그대로다.
  - 효과 1: 열쇠 사용이 성공 경로(`SetCarExtState`, 차량 +84 갱신, `PcUpdateCarExtState`, 열쇠 제거)를 탄다.
  - 효과 2: `0x535D70`의 장착 검사 `v11 == 0 || (v11 & car+84)`가 칸 44에도 적용된다. 잠긴 glass2에 장착할 수 없게 되며, 이것이 627 규칙과 같다(추론).
  - 바이트 시작 확인은 `55 8B EC`류 프롤로그를 훅 표 `RC627_EXPECT`로 고정한다(설치 전에 실제 바이트를 읽어 적을 것).
- **SQL**: `SetCarExtState`의 검사를 `& ~15`로 넓힌다. `RC627_CarExt` 주석을 "bits 1/2/4/8 = cells 36/37/38/44"로 고친다. `GetCarExtState`는 바꾸지 않는다.
- 시험 세팅: `set_max_spec.py`의 "전부 열림"을 7에서 15로 바꾼다(하니스). 34079는 7 그대로 두고 열쇠 시험에 쓴다.

### 검증
1. 34079(7)에서 glass2 칸 클릭 → 예.
   기대: `PrOpenExteriorCell` 결과 0, `PcUpdateCarExtState{34079, 15}`, 열쇠 행 삭제, 화면에 성공 메시지와 칸 열림.
2. 같은 칸을 다시 클릭하면 클라가 보내지 않고 "이미 열림"을 띄운다.
3. 상태 7인 다른 차의 잠긴 glass2에 아이템을 끌어다 놓으면 이동이 거절된다(로그 `refused`).

---

## 4. 구입 한도 20개가 재로그인으로 초기화되는 듯함 → 580 동작(창 5분), 결함 아님

### 정적 확인
- 로그인 `0x55B3A0`. 호출 지점은 `0x55D5DF` 생성자, `0x55D605` 날짜 계산이다.
  - `@BasicDate = 지금 − 0x73AE30(0일, 0시, 5분, 0초)`.
  - 행마다 `session+0x9B0` 맵에 넣는다(`0x55D7F7` `add ecx, 0x9B0`): `[열1 DealShopID(+0x18 열 객체)][열2 날짜(+0x20)] ← 열0 ItemID(+0x14)`. 함수는 `0x5E1A10` → `0x5E1B70` → `0x69CDB0`다.
- 구입 `0x6E5300`:
  - 같은 맵 `session+0x9B0`에서 딜러(요청 +20)를 찾는다.
  - 가장 오래된 날짜 노드부터 `노드 < 지금 − 5분`(`0x73BE20`, `0x6E57FB` → `0x73C040`)이면 지운다.
  - 남은 노드에서 같은 ItemID 수만큼 20에서 뺀다.
  - 성공하면 `[딜러][지금]`에 ItemID를 넣는다(`0x6E5BD4`).
  - 응답은 `PrDealBuyItem{+20 결과, +24 아이템, +28 남은 수, +32 가격}`이다.
- 날짜 형식은 (u16 일, u16 4초 단위; 하루 21600)이다(`0x73BF10`, `0x73C270`).

### 실기·DB 대조
- `GetDealInventory`는 매 로그인 호출되고 오류가 없다(`db_0003.log` Profile 04:22~04:52, 오류 열 0).
- 3490@1748 구입 이력은 04:19(5건)이고, 재로그인 뒤 구입은 04:33이다(DB 확인). 14분 차이라 5분 창 밖이므로 남은 수 19가 맞다.
- 같은 세션에서 18, 17, 16, 15로 줄어든 것은 5분 안이었기 때문이다.
- 결론: 우리 프로시저(`GetDealInventory`가 GS의 `@BasicDate`로 거름)와 GS의 맵 키는 맞고, 580 규칙 그대로 동작한다.

### 메울 위치
- 580 규칙을 따른다면: 할 것 없다. `sql-deal-shop-fix.md`와 `contracts-part2.md` 137절의 "5일" 표기만 "5분"으로 고친다(문서).
- 627 KR 규칙이 5일이라는 근거(클라 문구 등)가 나오면: DLL 바이트 패치 두 곳으로 분 → 일로 바꾼다. 원래 바이트 `6A 00 6A 05 6A 00 6A 00`을 `6A 00 6A 00 6A 00 6A 05`로 바꾼다.
  - `0x55D605`(로그인 @BasicDate)
  - `0x6E57DE`(구입 시 정리)
  - 두 곳은 반드시 같이 바꾼다. 현재 627 문구는 확인하지 못했다(미확인). 21차 보고서의 "20/5일"은 시험자 표기로 본다.
- 툴팁 "구매가 0"(이상 2)은 이 경로와 무관하다. 미확인으로 남긴다.

### 검증
1. 같은 딜러·아이템을 3개 구입하고, 2분 안에 재로그인해 1개를 구입한다. 기대: 남은 수 16.
2. 6분 뒤 재로그인해 1개를 구입한다. 기대: 19.

---

## 5. 차 34079 레벨 200 → 1/38

### 결론
시드 값(레벨 200, 경험치 0)이 경험치표와 어긋나 있었고, 그 상태에서 **경험치 0을 지급받자** GS가 레벨을 다시 계산해 1로 내렸다. 하니스의 직접 쓰기는 아니다.

| 근거 | 내용 | 상태 |
| --- | --- | --- |
| A1 `client-a.ndjson` 22290행(524.52 s) | 딜러 1748(=3490의 원점, 거리 0)에서 판매한 직후 `PcUpdateCarExp{레벨 1, 경험치 0}`. 13 s 뒤(537.6 s)가 결함 1의 크래시다 | 실기 확인 |
| GS `0x534E20` | `a4 ≠ 0 \|\| sub_534DD0() \|\| a2 <= 0`일 때만 다시 계산한다. `a2 <= 0`이면 `while (lv >= 1 && 표(lv) > exp) --lv`로 내린 뒤 `SetCarLevelInfo`에 증가분(−199)을 넘긴다. 최고 레벨(`word_96C8D8` = 200)에서 양의 경험치를 받으면 바로 `return 1`이고 DB를 쓰지 않는다. 재현이 안 된 이유가 이것이다 | 정적 확인 |
| GS `0x6E60A0` 판매 | 차량 경험치 = `((int)(km × 계수[3]) + (int)계수[4]) × 배율`. 0인지 보지 않고 `0x534E20(a2 = 값, a4 = 0)`을 부른다. 계수는 `RC627_DealItem`의 0.5/0.9(임의값)라 거리 0이면 0이다 | 정적 확인(계수 열 대응은 추론) |
| 표 | `RC_CarLevelTable` 레벨 L = L×100(200 → 20000). `GetCarLevelTable`은 레벨 1만 0으로 준다 | DB 확인 |
| 38 | 레벨 1이 된 뒤(A6~A11) 받은 미션 +11·+8과 딜 퀘스트 차량 경험치의 합. 표(2) = 200 > 38이라 1에 머문다 | 추론 |
| 같은 위험 | `CarLevel > 1 AND CarExp < 표`인 차가 13,839대, 캐릭터 2,497명이다(예: 레벨 150, 경험치 1) | DB 확인 |

### 메울 위치
- **SQL(데이터, 근본 수정)**: 백업(CarIDX, CarLevel, CarExp)을 남긴 뒤 다음을 실행한다.
  `UPDATE C SET CarExp = T.LevelExp FROM RC_CarInfo C JOIN GameDefinition.dbo.RC_CarLevelTable T ON T.CarLevel = C.CarLevel WHERE C.CarLevel > 1 AND C.CarExp < T.LevelExp`
  - 하니스 `set_max_spec.py`(53행)는 `CarExp`를 표(200) = 20000으로 쓰게 고친다.
  - 캐릭터 레벨·경험치(레벨 50, 경험치 0 시드)에도 같은 구조(`0x532B70`)가 있는지는 미확인이다. sql-impl이 같은 쿼리로 캐릭터 표와 대조할 것.
- **정의 데이터(보조)**: 거리 0 판매의 차량 경험치가 1 이상이 되도록 `RC627_DealItem`의 계수[4]에 해당하는 열을 1.0 이상으로 둔다(임의). 열 대응이 추론이므로 실기로 확인한다.
- **DLL(선택, 580과 다름)**: `0x534E20` 들머리에서 `a2 == 0 && a4 == 0`이면 `return 1`. 데이터를 고치면 필요 없다. 넣는다면 임의 규칙으로 표시한다.

### 검증
레벨 200, 경험치 20000인 차로 딜러 원점에서 판매한다. 기대: `PcUpdateCarExp`가 오더라도 레벨 200 유지, DB 불변.

---

## 6. 딜러 대화에서 퀘스트 줄 선택이 멈춤

### 결론
퀘스트 줄을 고를 때 클라는 **아무 패킷도 보내지 않는다.** 서버 응답을 기다리며 멈춘 것이 아니다(실기 확인: A10에서 줄 선택 125.74 s부터 주입 167.89 s까지 클라 송신 0건, `native-stage21-A10/client-a.ndjson` 1183~1337행).

대화 상태 머신(`0xB5C762`)은 다음 순서로 진행한다(정적 확인).
1. 상태 2: `0xD19E43` → `PqTalkDealClient{u32 딜러}`.
2. 응답 처리기 `0xD1A5E8`: +36 → `118CCC4`, +37 → `118CCC5`, +40 대화 ID → `118CCF0`.
3. 상태 3: `0xB5F4B7`에서 대화를 띄운다. +37 = 1이면 상태 4, +36 = 1이면 상태 6(거래 창).
4. 상태 4: `0xD1A0FF` → `PqGetDealQuest{u32 딜러}` → `PrGetDealQuest`(`0xD1A7B5`)가 +268 목록을 채운다.
5. `0xB59FDB`가 메뉴를 만든다(퀘스트 항목은 `sub_8F6AF2`, "거래하기"는 `sub_8F7573`). 이후 상태 5.

`PqGetDealQuest` → `PrGetDealQuest`는 A7·A8·A10에서 즉시 돌아왔다(실기 확인).

### 원인 후보 (추론)
메뉴 항목 클릭 콜백(대화 위젯 `mgr[13]`)은 끝까지 읽지 못했다.
- 퀘스트 텍스트 함수 `0xB5E6BB`는 상태 0에서만 동작하는데 메뉴는 상태 5다.
- 가장 유력한 원인은 `PrGetDealQuest`의 `QuestInfo` 내용이다. `QuestInfo`는 627에서 바뀐 객체이고 DLL `quest_info` 훅이 끝에 u16을 붙인다. 이 내용의 퀘스트 ID·대화 ID로 클라 퀘스트 정의(`sub_CA975E`/`sub_CA84B3`)를 찾지 못하는 경우다. 딜 퀘스트 142개는 서버 쪽에서 임의로 만든 정의라 클라 캐시에 대화 텍스트가 없을 수 있다(`sql-dealquest-fix.md`).

### 넘길 것
- 명세 확정 전에 re-analyst가 할 일: 메뉴 항목 콜백(`sub_8F6AF2`로 넣은 항목의 핸들러)과 그 안의 퀘스트 정의 조회를 읽는다.
- verifier가 실기에서 볼 것:
  1. 줄 클릭 시 `0xB5C762` 인자의 변화.
  2. `PrGetDealQuest` 원시 바이트를 627 `QuestInfo` 읽기와 필드 단위로 대조.
  3. 같은 딜 퀘스트 ID를 일반 퀘스트 NPC 흐름(`QrTalkNpc` `0xB5E9EF`)으로 열었을 때 텍스트가 나오는지(클라 정의 유무 판별).
- 그때까지는 `QqStart` 주입으로 딜 퀘스트를 검증한다. 2번 수정안(보상 종류 5·6)은 이 문제가 풀려야 일반 플레이어에게 의미가 있다.

---

## 남은 불확실성 (영향이 큰 순서)
1. 6번 클릭 콜백 미해석. 2번의 일반 플레이어 경로가 여기에 걸려 있다.
2. 1번 크래시의 정확한 쓰기 지점(클라가 +21 크기 배열에 칸 번호로 쓰는 곳). 수정안은 범위 밖 행을 만들지 않고 보내지 않는 것이므로 결과는 같다. 실기 관찰: 수정 뒤 칸 5 주입 → 크래시 0.
3. 4번 627 KR의 의도(5분 대 5일). 클라 문구를 확인하면 갈린다.
4. 5번 판매 경험치 계수 열 대응(`v122[3]`, `v122[4]` ↔ `RC627_DealItem` 열).
5. 2번 OUT 인자의 실제 입력값(NULL로 추론). 수정안은 입력값에 의존하지 않는다.
