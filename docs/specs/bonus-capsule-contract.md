# 보너스 캡슐: DLL ↔ SQL 계약 메모 (DLL 담당 작성, 2026-11-25)

명세 `bonus-capsule-and-lucky-rain.md` 1.6 의 계약을 **그대로** 쓴다. 새 프로시저·새 인자는 없다. 아래는 DLL 구현이 그 계약에 거는 조건이다(SQL 담당 확인용).

## 1. 보상 풀은 DLL 이 DB 에서 읽지 않는다 — 서버 메모리의 레시피를 읽는다

- DLL 은 `GetTransformProcess` 를 부르지 않는다(DLL 의 ODBC 연결은 게임 DB 이고 `GetTransformProcess` 는 GameDefinition 이다). 대신 580 서버가 기동 때 `GetItemTransform` + `GetTransformProcess` 로 적재해 둔 레시피 맵(아이템 매니저 `0x9649A8` +0x78, 캐시 12 를 만드는 바로 그 맵)을 첫 요청 때 읽는다. 따라서 **SQL-2 (`RC_ItemTransform` / `RC627_TransformSteps`) 가 유일한 출처**이고, 추가로 만들 프로시저는 없다.
- DLL 이 레시피를 고르는 조건: 종류(`GetItemTransform` c1) = 3 **이고** 첫 입력(ProcessKind < 3 인 첫 행)이 `{캡슐 ItemID(19985 / 19984), 수량 ≤ 1}`. 이런 레시피가 **정확히 1개**여야 한다(0개·2개 이상이면 `PrBonusCapsule{1}`, 점수 미차감).
- 출력 행: **전부 ProcessKind 3 한 그룹**으로 넣는다(명세대로). 그룹이 여럿이면 DLL 은 첫 그룹(행 순서상 먼저 나온 ProcessKind)만 쓴다.
- Weight(c6 smallint): 서버가 그룹 안에서 u16 로 누적한다. 그룹 합계는 1..65535, 행마다 0 이상(0 이면 절대 안 뽑힘). 명세의 합 1000 그대로면 된다.
- 레인 행: `ItemID 0, Quantity = 액수`(Quantity 0 은 오류로 보고 `PrBonusCapsule{1}`). 아이템 행: `Quantity ≥ 1`.
- 반영 시점: GS 재시작(명세와 같음).

## 2. `dbo.RAY_GiveItemCount` (명세 SQL-3 그대로)

- 호출: `{? = call dbo.RAY_GiveItemCount(?,?,?,?,?,?)}` — `@CharacterID int, @CarInventoryIDX int, @InventoryCellNo int, @ItemID int, @Count int, @Result int OUTPUT`. 전부 int 로 바인드한다(`db.h` 는 int 만 다룬다).
- DLL 의 해석: 호출이 실행되고 `@Result = 0` → 지급됨. `@Result ≠ 0` → 자리 없음으로 보고 `PrBonusCapsule{2}`(점수 미차감). 호출 자체가 실패·시간 초과(3초) → `PrBonusCapsule{1}`(점수 미차감).
- **전부 아니면 전무**여야 한다(명세: 한 트랜잭션, 하나라도 실패하면 롤백). DLL 은 `@Result ≠ 0` 이면 아무것도 지급되지 않았다고 가정한다.
- `@CarInventoryIDX` 는 DLL 이 미리 "요청의 인벤토리 = 연결의 현재 인벤토리(+0xAE4)" 를 확인한 값이다. `@CharacterID` 와의 소유 관계 검사는 프로시저(또는 `BuyItem`) 쪽에 있으면 더 좋다.
- 결과 셋은 읽지 않는다(있어도 무시).

## 3. `RAY_GetBonusCapsule` / `RAY_SetBonusCapsule` — 변경 없음, 의미만 하나 바뀜

- 인자·열은 그대로다. DLL 규칙이 바뀌었다: **캡슐 날짜(04:00 기준 yyyymmdd)가 바뀌면 점수도 0 이 된다**(창 규칙 ④ "캡슐 점수는 매일 새벽 4시에 초기화"). 전에는 당일 획득 수만 0 으로 했다.
- 실기에서 점수를 직접 넣어 시험할 때는 `Points` 와 함께 `DayKey` 를 **오늘의 캡슐 날짜**로, `EarnedToday ≥ Points` 로 넣어야 한다(날짜가 다르면 입장 때 0 으로 초기화된다). `Points` 는 10 을 넘으면 10 으로 읽는다.
