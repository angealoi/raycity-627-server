# 보너스 캡슐("유나의 보너스캡슐")과 럭키 레인/럭키 스팟 — 정적 해석 명세

작성 2026-11-25, re-analyst. 실기 실행 없음. 상태 표기: `정적 확인`(의사코드·디스어셈블리·DB SELECT에서 직접 읽음) / `로그 확인`(이미 있던 GS DLL 로그 `WORK\server\GameServer\log\rc627_gs.log`를 읽음, 새로 돌리지 않음) / `추론` / `미확인`.
주소: `CL` = 627 KR 클라이언트(`par\cl-f`), `GS` = 580 GameServer(`par\gs-h`, `580server2\evidence\GameServer`). WORK = `runtime-627-headless-20261123-112708`.

## 0. 기존 문서와 다른 결론 (먼저 읽을 것)

| # | 기존 서술 | 이번 결론 | 더 강한 근거 |
|---|---|---|---|
| D1 | `02-bonus-capsule.md` 3·4절: "보상은 서버 임의 표(레인만), 클라이언트 0x0048B9BF 보상표는 연출용" | **클라이언트는 캡슐 버튼을 누를 때 캐시 12(아이템 변환)에서 종류 3, 입력 `[{캡슐ID,1}]`인 레시피를 정확히 1개 찾지 못하면 `PqBonusCapsule`을 아예 보내지 않는다.** 레시피의 출력 목록이 곧 원본 보상 풀이다(KR 캐시 6616=실버, 6615=골드). 현재 서버 DB에는 이 레시피가 없으므로 지금 구현(h_bonus)은 점수가 있어도 요청을 한 번도 받지 못한다. | CL `0x009CAFBF` → `0x0048B9BF(dword_118C240, 3, [{id,1}], out)`; `out` 개수 ≠1이면 `return 0`(송신 경로 `0x009C9E26`→`0x009CB223`에 도달 안 함). 정적 확인 |
| D2 | `PcUpdateBonusPoint.md` 등: 그림 칸 언급 없음 | 그림 두 칸은 **클라이언트 고정 ID 19985/19984**를 아이템 정의 맵(캐시 04)에서 찾아 아이콘을 그린다. 서버 DB에 두 아이템 정의가 없어 캐시 04에 빠졌고, 조회 실패 → `icon_noimage`. | CL `0x009C7109`(상수 대입), `0x009CA20E`, `0x00CBC946`; DB SELECT. 정적 확인 |
| D3 | `cache-to-proc.md`·contracts 383: `GetTransformProcess` 6열 = "smallint(누적 확률)" | 행의 값은 **개별 가중치**이고, GS가 같은 ProcessKind 그룹 안에서 직접 누적한다(`push(prev_last + w)`). | GS `0x006C1ED0`(`v40 = *(_WORD*)(v13-2) + v55`). 정적 확인 |
| D4 | `GetLuckySpotList` 계약(contracts 405): 6열 = `"x,y,z" 좌표` | 구분자는 **공백**(iswspace)이어야 한다. 쉼표면 x만 읽히고 y·z는 기본값. | GS `0x007464E0`→`0x007462E0`→`0x0073EC50`(`iswspace`). 정적 확인 |
| D5 | `37-event-xml-sections.md`: 럭키 레인 = `luckyRainEvent` 시간대 | 맞다. 다만 **필드의 럭키 스팟 생성은 럭키 레인과 무관**하게 `LuckySpotList` + `config.xml slaveNote/LuckySpot/LuckySpotPercentage`로 돈다. 럭키 레인은 (1) 클라이언트 날씨를 비(2)로 바꾸고 (2) 스팟을 먹었을 때 보상을 레인→아이템 표로 바꾼다. | GS `0x006F20E0`, `0x006DFF40`, `0x006E3180`, CL `0x00572B10`. 정적 확인 |

---

# 과제 1. 유나의 보너스 캡슐

## 1.1 결론

- **"No Image" 원인(정적 확인)**: 대화상자가 그림 칸에 넣는 아이템 ID는 서버가 보내는 값이 아니라 클라이언트 상수 19985(실버캡슐)·19984(골드캡슐)이다. 이 ID로 아이템 정의 맵(`dword_118C240`, 캐시 04로 채워짐)을 찾고, 없으면 `icon_noimage`를 그린다. 서버 `GameDefinition.dbo.RC_GetItemList`에 19984·19985 행이 없어(SELECT 0행, `cache04-vs-db.csv`도 `kr_only`) GS가 만든 캐시 04에 두 아이템이 없다.
- **고칠 것**: (SQL) 두 아이템 정의 행 추가 + 캡슐 레시피 2개(6615·6616, 종류 3) 추가. (DLL) 보상을 레시피 출력(아이템 포함)에서 가중 추첨하고 아이템이면 지급 + 인벤토리 재전송, `PrBonusCapsule{0, inv, cell, itemId, count}`.
- **점수 0**: 패킷 해석 오류가 아니라 적립 전이다(로그 확인). 2026-11-25 03:50~04:29 사이 캐릭터 12579/12585는 20분이 지나기 전에 매번 채널을 다시 들어가(`bonus: entry …` 18회, `interval over` 0회) 적립 기준 시각이 매번 초기화됐다. 규칙("채널 변경 시 리셋")대로 동작한 것이다. DLL이 보내는 `PcUpdateBonusPoint` 본문은 클라이언트 읽기와 필드 단위로 일치한다(1.3).

## 1.2 그림 칸이 이미지를 얻는 경로 (정적 확인)

| 단계 | 내용 | 근거 |
|---|---|---|
| 생성 | `GeBonusCapsuleDlg` 생성자가 `this+0x218(=dword[134]) = 19985`, `this+0x228(=dword[138]) = 19984` 상수 대입 | CL `0x009C7109` 끝부분 |
| 표시(열 때마다) | `0x009CA70F` → `0x009CA20E(1,1)`: 두 슬롯 위젯(`+131`, `+135`)에 `{itemId=상수}` 아이템 인스턴스를 넣고(`0x007F1E16`), 같은 ID로 정의 조회 `0x0048AB7A`(맵 `dword_118C240`, 해시 `0x00D5E5F0`, 키 u32 itemId). 찾으면 이름 라벨(`+133`/`+137`)에 정의 +16(이름 wstr)을 씀 | CL `0x009CA20E`, `0x0048AB7A`, `0x00851B0B`(`return dword_118C240`) |
| 아이콘 | 슬롯 위젯 → `0x00CBC946(itemId)`: 정의 없음 → `L"icon_noimage"`. 정의 +20(u8 종류 선택) 0 → `0x00CBB9C1(정의+56 u32 아이콘 ID)`, 1 → 장비 아이콘(`+22,+76,+78`), 2 → `+60`, 그 외 → noimage | CL `0x00CBC946` |
| 맵의 출처 | `PrFirstPacket` 처리 `0x00D09564`가 `0x00D09B3B..0x00D09B81`에서 `unk_118C240`을 초기화하고 `0x00CBF49D`(캐시 04 로더, this=`0x118C230`)를 부른다 | CL `0x00D09564` 디스어셈블리. 맵=캐시 04는 `추론`(로더 this와 맵 주소가 0x10 차이; 필드 배치 +20/+56이 캐시 04 `ItemDef`/`ItemDefItem`과 일치) |

캐시 04에 필요한 행(KR 캐시 덤프 `20-client627\data-cache\cache-rows\data04.obj_at_ItemDefItem.csv`, 정적 확인):

| id | 이름 | 클래스 | b20(종류선택) | w22(type) | d28 Buy | d32 Sell | b36 MaxStack | b52 Bonding | s40 설명 | d56 IconID |
|---|---|---|---|---|---|---|---|---|---|---|
| 19984 | 골드캡슐 | ItemDefItem | 0 | 16 | 0 | 0 | 10 | 0 | (빈 문자열) | 401099 |
| 19985 | 실버캡슐 | ItemDefItem | 0 | 16 | 0 | 0 | 10 | 0 | (빈 문자열) | 401098 |

DB 열 대응(19980·19993 두 행에서 KR 캐시와 DB를 대조, 정적 확인): `type`=w22, `BuyPrice`=d28, `SellPrice`=d32, `MaxStackCnt`=b36, `Bonding`=b52, `Descc`=s40, `IconID`=d56.

## 1.3 패킷 레이아웃 (627 전용, 580에는 클래스·처리기 없음)

### PcUpdateBonusPoint 0x41E60727 (GS→C), 9바이트

| 필드 | 타입·폭 | 조건 | 580 | 627 | 근거 | 상태 |
|---|---|---|---|---|---|---|
| points | u8 | 항상 | 없음 | UserManager `+3988`(`dword_118F6FC`). 대화상자는 **열 때** `0x009CA70F`에서 복사(`this+130`) → "캡슐 점수 : %d", ≠0 실버 활성, ≥5 골드 활성 | CL read `0x0043088B`, 처리 `0x005B4D36` | 정적 확인 |
| active | u8 | 항상 | 없음 | `+3992` | 같음 | 정적 확인 |
| stamp | u16,u16 | 항상 | 없음 | `+3996`, mode≠2일 때만 갱신 | `0x0040FA8A` | 정적 확인(의미 미확인) |
| intervalSec | u16 | 항상 | 없음 | `+4000` | `0x0043088B` | 정적 확인 |
| mode | u8 | 항상 | 없음 | points≠0일 때 0 → "캡슐점수 1 획득", 1 → (새−이전) 획득, 그 외 무표시 | `0x005B4D36` | 정적 확인 |

DLL `wire_bonus.h bonus_point_write`: u8,u8,u16,u16,u16,u8 — 일치(정적 확인). 입장 시 `{0, active, stamp, 1200, 0}` → (points≠0이면) `{points, …, 2}` 순서도 클라이언트 처리와 맞다.

### PqBonusCapsule 0x28AE0595 (C→GS), 10바이트

| 필드 | 타입·폭 | 627 | 근거 | 상태 |
|---|---|---|---|---|
| cost | u8 | 1(실버) / 5(골드). `0x009CB223`: 대화상자 `+132==+140`(실버 쪽 위젯)이면 1 | CL `0x009CB223` | 정적 확인 |
| inventory | u32 | `dword_118E8DC`(인벤토리 객체)+16 | 같음 | 정적 확인(의미: CarInventoryIDX, 추론 — PlayAlone `PqPlayAlonePickItem`과 같은 출처, DLL `h_playalone` give가 이미 이 값을 CarInventoryIDX로 씀) |
| cell | u8 | `0x004881A8`이 돌려준 첫 빈 칸. 빈 칸 없으면 송신 안 함 | 같음 | 정적 확인 |
| capsuleItemId | u32 | 실버 19985 / 골드 19984 | 같음 | 정적 확인 |

**송신 전 클라이언트 조건(전부 정적 확인)**: (1) `0x009CAE5C(cost)`: 빈 칸 있음(없으면 `stNotEnoughtInventorySlot`) && 대화상자 점수(열 때 복사한 값) ≥ cost. (2) 상태 `+145==1`. (3) `0x009CAFBF`: 캐시 12에서 종류 3·입력 `[{capsuleId,1}]` 레시피가 **정확히 1개**. 아니면 0을 돌려주고 끝(버튼은 이미 비활성으로 바뀐 뒤 — 다시 열어야 복구, `추론`). (4) 레시피 출력 목록을 대화상자 `+568`로 복사하고 3초 동안 출력 원소를 무작위로 돌려 보여준 뒤(`0x009C9E26`, `0xBB8 / 출력개수` — **출력이 0개면 0으로 나눔**) `0x009CB223`이 송신, `+145=3`.

### PrBonusCapsule 0x28BB0596 (GS→C), 14바이트

| 필드 | 타입·폭 | 627 | 근거 | 상태 |
|---|---|---|---|---|
| result | u8 | 0 성공, 1 `stPrBonusCapsuleError`, 2 `stPrLotteryItemFull`, 3 `stPrLotteryItemCancle`, 그 외 무표시 | CL `0x009CB406` | 정적 확인 |
| (inv 반향) | u32 | 읽지 않음 | 같음 | 정적 확인 |
| (cell 반향) | u8 | 읽지 않음 | 같음 | 정적 확인 |
| itemId | u32 | ≠0: 결과 슬롯에 아이템 `count`번 넣고 정의 이름으로 `[%s]`(count≤1) 또는 `[%s]x%d`, 채팅 `stLotteryResult`("%s을 얻었습니다") | 같음 | 정적 확인 |
| count | u32 | itemId≠0: 개수. itemId==0 && ≠0: 레인 문구(`off_1081ABC` 서식, 기존 문서상 `stSomeRain` "%d 레인") | 같음 | 정적 확인(문구 키 이름은 기존 문서 인용) |

`+145==3`일 때만 처리, 끝에 `+145=1`. 인벤토리·소지금은 이 패킷이 바꾸지 않는다(정적 확인) → 아이템은 `PcUpdateInventory`, 레인은 `PcUpdateMoney`로 별도 반영.

## 1.4 원본 보상 풀 (KR 캐시 12, `data12.csv`, 정적 확인)

| 레시피 key | 종류(f0) | 입력 | 출력 `[ItemID, 수량]` (ItemID 0 = 레인 액수) |
|---|---|---|---|
| 6616 (실버) | 3 | `[[19985,1]]` | 14670×1, 14671×1, 14672×1, 19326×1, 11813×1, 19072×1, 12640×1, 13800×1, 12641×1, 13801×1, 3126×1, 3124×1, 5673×1, 3123×1, 3122×1, 5672×1, 레인 100, 500, 1000, 2500, 5000, 25000, 30000, 50000, 100000, 1000000 |
| 6615 (골드) | 3 | `[[19984,1]]` | 14578, 14575, 19538, 14577, 14581, 14579, 14580, 14576 (각 ×1), 19326×5, 18067×3, 12805×1, 13802×1, 12806×1, 13803×1, 12807×1, 13804×1, 19072×5, 5289×6, 레인 600, 3000, 6000, 15000, 18000, 150000, 180000, 300000, 600000, 6000000 |

캐시에는 가중치가 없다(클라이언트 형식 `list<{u32,u32}>`). 서버 `GetTransformProcess` 6열(Weight)은 KR 원본을 알 수 없으므로 아래 1.6의 값은 **임의**다.

## 1.5 보상 아이템 ID 표 (KR 캐시 04 이름 검색 + 서버 DB SELECT)

| 창 문구 | ID | KR 이름 | KR 클래스 / type | 서버 DB(`RC_GetItemList`) | 비고 |
|---|---|---|---|---|---|
| 쥬얼 조각 | 14670 / 14671 / 14672 (/ 14673, 19727) | 알파/베타/감마(/델타/세타) 쥬얼 조각 | Item / 2 | 14670–14673 있음(영문명), **19727 아이콘 0** | 실버 레시피는 14670–14672만 |
| 룬의 원석 | 19326 | 룬의 원석 | Item / 2 | 있음 | 골드는 ×5 |
| 황금 키트 조각 | 19072 | 차량 강화 황금키트 조각 | Item / 1 | 있음 | 골드는 ×5 |
| 업그레이드 공구 상자 | 11813 | 업그레이드 공구 상자 | Enchant / 11 | 있음 | |
| 보석(실버) | 3122 다이아몬드, 3123 사파이어, 3124 루비, 3126 에메랄드, 5672 토파즈, 5673 크리스탈 | 〃 | Item / 2 | 있음 | 레시피 6616 출력으로 확정 |
| 물약 | 12640 E급, 12641 D급 (실버) / 12805 C급, 12806 B급, 12807 A급 (골드) 만족도 물약 | 〃 | Charm / 10 | 있음 | |
| 향수 | 13800 E급, 13801 D급 (실버) / 13802 C급, 13803 B급, 13804 A급 (골드) 만족도 향수 | 〃 | Charm / 10 | 있음 | |
| 쥬얼(골드) | 14575–14581, 19538 | 부지/토크/만족도/부오/최대SP/최속/부파 쥬얼, 데미지 쥬얼 | Item / 26 | 14575–14581 있음(영문명), **19538 이름 "???", IconID 0**(KR 401096) | |
| 스페셜 칩 | 18067 | 스페셜 칩 | Item / 1 | 있음 | 골드 ×3 (조각 18068은 레시피에 없음) |
| 보석조각 | 5289 | 보석 조각 | Item / 2 | 있음, **MaxStackCnt 2, IconID 100003**(KR 10, 400266) | 골드 ×6 — 서버 MaxStack 2면 한 칸에 6개 불가 |
| 캡슐 자체 | 19984 / 19985 | 골드캡슐 / 실버캡슐 | Item / 16 | **없음** | 그림 칸 원인 |

## 1.6 DB 계약

### (SQL-1) 아이템 정의 2행 — `GameDefinition.dbo.RC_GetItemList` 데이터 추가(스키마 변경 없음)
19993 행을 틀로 복사하고 다음만 바꾼다: `id`, `name`, `type=16`, `BuyPrice=0`, `SellPrice=0`, `MaxStackCnt=10`, `Bonding=0`, `Descc=N''`, `IconID`(19984→401099, 19985→401098). 나머지 열은 19993과 같게(전부 0/빈값, 정적 확인). `GetItemList`는 `RC627_KoreanItemText`를 LEFT JOIN하므로 `name`에 한글을 직접 넣거나 그 표에 넣는다.
덤으로 고치면 좋은 것(그림·이름 표시): 19538 `IconID=401096`·이름 "데미지 쥬얼", 5289 `MaxStackCnt=10`·`IconID=400266`(KR 값). `정적 확인`(값) / 고칠지 여부는 판단.

### (SQL-2) 캡슐 레시피 — `RC_ItemTransform` + `RC627_TransformSteps` 데이터 추가
- GS 계약(정적 확인, GS `0x006C1ED0`): `GetItemTransform` → `(c0 int 키, c1 tinyint 종류, c2 int)`; 행마다 `GetTransformProcess @ItemTransformID` → 6열 중 c3 tinyint ProcessKind, c4 int ItemID, c5 int Quantity, c6 smallint Weight만 읽음(c1·c2 버림). ProcessKind <3 → 입력, ≥3 → 출력(같은 kind끼리 한 그룹, Weight를 누적). 출력은 `{ItemID, Quantity}` 그대로 캐시 12로 나간다.
- 넣을 값: `RC_ItemTransform(ItemId, Unknow1, Unknow2)` = `(6615, 3, 0)`, `(6616, 3, 0)` (`Id`는 identity). `RC627_TransformSteps`: 각 레시피 Ordinal 0 = `(ProcessKind 1, ItemID 캡슐, Quantity 1, Weight 0)`, Ordinal 1.. = 1.4 출력 순서 그대로 `(ProcessKind 3, ItemID, Quantity, Weight)`. 레인은 `ItemID 0, Quantity=액수`(기존 2502·3170 행과 같은 방식, 정적 확인).
- Weight(**임의**, 합 1000; 기존 DLL 레인 기대값과 비슷하게):
  - 실버 6616: 쥬얼 조각 3종 각 40, 룬의 원석 20, 공구 상자 30, 황금키트 조각 30, 물약·향수 4종 각 40, 보석 6종 각 25, 레인 100:120, 500:110, 1000:100, 2500:60, 5000:50, 25000:20, 30000:15, 50000:10, 100000:4, 1000000:1 → 합 120+30+30+20+160+150+490 = 1000.
  - 골드 6615: 쥬얼 8종 각 15, 룬 원석×5 50, 스페셜 칩×3 40, 물약·향수 6종 각 35, 황금키트 조각×5 60, 보석 조각×6 60, 레인 600:120, 3000:100, 6000:90, 15000:60, 18000:50, 150000:25, 180000:20, 300000:10, 600000:4, 6000000:1 → 합 120+50+40+210+60+60+480 = 1020이므로 레인 600을 100으로 낮춰 1000.
- 반영 시점: GS 기동 때 캐시를 만든다(`0x006C1ED0` 상위 = 기동, contracts 383). **설치 후 GS 재시작 필요**. 캐시 해시가 바뀌므로 클라이언트는 `PqFirstPacket`에서 새 캐시를 받는다(server-side-cache.md 2.3, 정적 확인).

### (SQL-3) 수량 지급 프로시저 — 새 프로시저 `dbo.RAY_GiveItemCount` (GameDB, 스키마 변경 없음)
- 이유: 기존 `RAY_GiveItem`은 `BuyItem`을 `@MaxStackCnt=1`로 1번 부른다(정적 확인). `BuyItem`은 한 칸에 같은 아이템 행을 `@MaxStackCnt`개까지 쌓는다(행 1개=1개, 정적 확인).
- 인자: `@CharacterID int, @CarInventoryIDX int, @InventoryCellNo int, @ItemID int, @Count int, @Result int OUTPUT`. 본문: 한 트랜잭션에서 `BuyItem @CharacterID, @CarInventoryIDX, @Cell, @MaxStack, 0, @ItemID, 0,0,0,0,0,0, @Money OUT, @Given OUT`을 `@Count`번(`@MaxStack = GameDefinition의 MaxStackCnt`, 최소 `@Count`), 하나라도 실패하면 롤백하고 `@Result=2`, 전부 성공 `@Result=0`. `RETURN 0`.
- DLL은 `RAY_GiveItem`과 같은 방식(`db::make_call`, 출력 1개, `r.value[5]==0` 성공)으로 부른다.

## 1.7 메울 위치

**SQL (sql-impl)**: SQL-1, SQL-2, SQL-3. 서버가 떠 있는 동안 설치 금지(CLAUDE.md).

**DLL (adapter-impl, `native627\src\gs\h_bonus.cpp`, `wire_bonus.h`, `..\codec\bonus_codec.h`)**:
1. 보상 표를 1.4/1.6의 레시피와 같은 내용으로 바꾼다(아이템 포함). 출처를 하나로 하려면 기동 시 `GetTransformProcess`를 6615/6616으로 직접 불러 표를 만든다(권장, DB 계약은 위). 대안: 같은 값을 `bonus_codec.h` 상수로 둔다.
2. 추첨: `r = rand_s % 합계`, 누적표에서 첫 `r < w[i]`(GS 추첨 `0x005F7B40`과 같은 규칙, handlers-part 행 162 인용).
3. 아이템 당첨: `RAY_GiveItemCount(character, rq.inventory, rq.cell, item, qty)` → 실패 시 점수 차감 없이 `PrBonusCapsule{2, inv, cell, 0, 0}`(가방 가득). 성공 → 점수 차감·저장 → `[GS.invReload]`(`0x0055E950`, thiscall(ecx=conn, &out, inventoryIdx) retn 8 — `hook_table_playalone.h` 기존 항목) → `PrBonusCapsule{0, inv, cell, item, qty}` → `PcUpdateBonusPoint{…, mode 2}`.
4. 레인 당첨: 지금처럼 `[GS.money]`(`kBonusMoney`) 후 `PrBonusCapsule{0, inv, cell, 0, rain}`.
5. 검사 유지: cost∈{1,5}, `item == (cost==1 ? 19985 : 19984)`, 점수 ≥ cost. 응답은 모든 경로에서 1번(대화상자가 `+145==3`에서 기다림).
후킹할 580 함수: 새 후킹 없음(이미 쓰는 `kBonusMoney`, `kInventoryReload`, 핸들러 등록만).

## 1.8 검증 방법 (verifier)
1. SQL-1/2 설치·GS 재시작 후 대화상자를 열면 두 칸에 캡슐 아이콘과 이름 "실버캡슐"/"골드캡슐"이 보인다(화면).
2. 20분 이상 채널 이동 없이 접속 → 채팅 "캡슐점수 1 획득", GS 로그 `bonus: interval over`. 대화상자를 **다시 열어야** 점수가 갱신될 수 있음(1.3 points 행).
3. 실버 클릭 → 3초 연출(보상 풀 아이콘이 돌아감) → 캡처 `PqBonusCapsule` = `01 <u32 inv> <u8 cell> 11 4E 00 00`. 레시피가 없으면 이 패킷이 **나오지 않는 것**이 D1의 관찰 지점.
4. 아이템 당첨 시 `PcUpdateInventory`와 채팅 "[아이템]을 얻었습니다", DB `RC_GetInventoryItem`에 해당 cell 행 qty개, `RAY_BonusCapsule.Points` 감소.

## 1.9 남은 불확실성 (영향 큰 순)
1. 캡슐 레시피가 캐시 12에 들어간 뒤 클라이언트 `0x0048B9BF`의 비교(`입력 수 ≥ 레시피 수`, 종류 3)를 통과하는지 — 실기에서 연출 시작 여부로 판정.
2. 원본 가중치·보상 확률(임의).
3. `inventory` 필드가 CarInventoryIDX라는 해석(PlayAlone와 같은 출처라는 점만 확인).
4. 대화상자가 열린 상태에서 `PcUpdateBonusPoint`가 오면 점수 표시가 갱신되는지(`ScInventory 0x00ACFD4E` 미독).
5. 서버 아이템 정의의 영문 이름(14575 등)은 결과 문구에 그대로 나온다 — 한글화는 `RC627_KoreanItemText` 범위.

---

# 과제 2. 필드에 럭키 레인이 없다

## 2.1 결론
- **럭키 레인(정적 확인 + 파일 확인)**: GS는 CS가 전파한 `event.xml`의 `<luckyRainEvent>` 자식들의 시간 조건 중 하나라도 맞으면 전역 플래그(`BonusEventSystem+0x120` = `byte_96C068`)를 1로 하고 `PcUpdateLuckyRainEvent{1}`를 브로드캐스트한다. 작업본 `WORK\server\CenterServer\event.xml`에 `<luckyRainEvent>` 섹션이 **없다** → 플래그가 영원히 0.
- **럭키 스팟(정적 확인 + DB SELECT)**: 필드의 스팟은 `GetLuckySpotList` 행을 타일 그룹으로 묶고 그룹마다 `floor(행수 × LuckySpotPercentage / 100) − 현재 수`만큼 생성한다. 설치된 `GetLuckySpotList`는 `SELECT * FROM LuckySpotList`이고 표에는 자리표시 2행 `(1,1,1,1,1,'1')`, `(2,2,…,'2')`뿐이다. 타일 좌표 1·2는 유효 범위(872 기준) 밖이고, 그룹당 1행이라 `floor(1×30/100)=0` → **한 개도 생성되지 않는다.**
- **DLL 간섭(정적 확인)**: 없음. 시각 변경 패킷은 같은 1바이트 클래스를 빌리지만 +16에 0x40FE06EB를 넣고, 진짜 럭키 레인 패킷은 GS가 +16=0으로 만든다(`0x004F2EC0`, `0x00447180`). 선택기는 +16==0x40FE06EB일 때만 opcode를 바꾼다. N18 초기 동기화는 진짜 플래그 주소(`0x96BF48+288`=`0x96C068`)를 읽고 stamp 0으로 보내므로 원본과 같은 패킷이다. 단 선택기 설치 실패 시 위험(2.6-3).

## 2.2 클라이언트(627) 쪽

| 패킷 | 처리 | 조건 | 근거 | 상태 |
|---|---|---|---|---|
| `PcUpdateLuckyRainEvent` 0x61B408AA `{u8 on}` | `0x00572B10`: `sub_5A5DCB(on ? 2 : 0)`(환경 객체 +185 = 날씨 모드, 하위 객체에 전달), `+164 = on` | 앱 초기화 때 라우팅 표에 등록, 항상 수신 | CL `0x00572B10`, `0x005A5DCB`, handlers.csv | 정적 확인(2=비 효과는 추론) |
| `PcUpdateTimeChange` 0x40FE06EB `{u8 phase}` | `0x00573AB4`: 1..4이고 바뀌었을 때 `0x00607073`(시간대 환경 프리셋) | 같음 | CL `0x00573AB4` | 정적 확인. 날씨 +185를 건드리지 않음(`0x00607073` 본문에 없음, 하위 호출은 미독) |
| `PcAddLuckySpot` 0x267D056A `vec{u64,u32,u32,u32,u8}` | 원소마다 48B 필드 객체(종류 10) 생성 → 필드 객체 관리자 `dword_118C578`에 추가 | `kConnected` 이후, 럭키 레인 플래그와 무관 | CL `0x00D0844D`의 `dword_11872DC` 분기(원소 6dword 보폭) | 정적 확인(분기=PcAddLuckySpot 대응은 원소 크기로 추론) |
| `PcDelLuckySpot` 0x26FC0576 | `0x0067C1C4(id lo, id hi)` | 같음 | 같음 | 정적 확인 |
| `GoqEatLuckySpot`/`GorEatLuckySpot` | 와이어 590=627 | — | `GoLuckySpot.md` | 정적 확인(기존 문서) |

클라이언트 캐시·설정 키: **럭키 스팟용 캐시 없음**(20개 캐시 목록에 없음, cache-catalog.md). `GetContentRelease` 등 설정 키 의존은 찾지 못함(`미확인`: 검색 범위는 위 처리기들).

## 2.3 580 GS 쪽 발생 경로 (정적 확인)

**럭키 레인 플래그**
- 로드: `event.xml` → `0x004F50A0`가 `L"luckyRainEvent"` 섹션을 `0x004F54F0`에 넘김 → 자식 요소마다 `name` 속성 + COND(`0x004A35A0`: `beginDate`, `endDate`, `beginHour`(기본 −1), `endHour`(기본 1000), `beginWeekday`(−1), `endWeekday`(1000), `strideDay`(0)). 요소 이름은 무엇이든 됨(모든 자식 순회).
- 검사: `BonusEventSystem` 틱 `0x004F2750`(vslot0, `byte_964257` 초기화 후) → `0x004F3190` → `0x004F2EC0`: 항목 중 하나라도 `0x004A3BA0(cond, now)`가 참이면 1. COND 참 조건: 날짜 범위 && `beginHour ≤ 현재 시 ≤ endHour` && 요일 범위 && (`strideDay==0` || 일수 % strideDay == 0).
- 변경 시: 0→1이면 `this+289..291=0`(럭키 레인 보상 카운터 추정), `this+288 = on`, `PcUpdateLuckyRainEvent{on}`(new 0x18, +12=+16=0)를 `0x00513CD0`(조건부 전체 브로드캐스트)로 송신.
- 효과: `GoqEatLuckySpot` 처리 `0x006E3180`이 `byte_96C068`(=플래그)을 보고, 켜져 있으면 스팟 종류별 아이템 표(`dbl_8FDB30`/`dword_8FDB78`)에서 아이템 + `stLuckyRainItemBroadcastMsg` 방송, 꺼져 있으면 레인 지급(`dbl_8FDAB8`/`dword_8FDA90`, `bonusEvent.luckyRainBonus` 배율 `0x00500550`).

**럭키 스팟**
- 로드(기동): `0x006F1C00` `GetLuckySpotList`(gameDefDb). 열: c1 int SpotID, c2 tinyint 종류(보상 표 색인, 0..2), c3 smallint RegionCode, c4 int TileX, c5 int TileY, c6 nvarchar "x y z"(공백 구분, D4). 그룹 키 = `(TileX−872) | (TileY−872)<<8 | RegionCode<<16`(8비트씩, 범위 밖이면 다른 비트와 겹침).
- 생성(GameSystem 스레드 `0x006DFF40`, 주기 미확인): `0x006F20E0` — 그룹마다 `n = floor(그룹 행수 × LuckySpotPercentage / 100) − 현재 활성 수`만큼 후보 → `0x006F2330(키, ID, 10000)`(먹힌 뒤 10초 재생성 대기) → `GameLuckySpot{+8 u64 오브젝트ID, +16 SpotID, +20 그룹키, +24 SP여부 = (rand%100 < LuckySPPercentage), +28 위치}` → 그 타일 구독자(`0x006921B0(byte_96B9F0, 키)` → `0x0068FF70`)의 대기열.
- 송신: 연결 타이머 `0x00566870`(vslot5) → `0x00664CA0` → `0x00666930`이 대기열을 `PcDelLuckySpot`(최대 128)·`PcAddLuckySpot`(최대 64)으로 보낸다.
- 설정: CS `config.xml <slaveNote><LuckySpot><LuckySpotPercentage>`(GS ConfigSystem `0x96C578+0xB0`, 게터 `0x005076D0`), `<LuckySPPercentage>`(+0xB4). 기본 10/10(config.xml.md 1절).

## 2.4 작업본 상태와 원인 판정

| 항목 | 현재 값 | 판정 | 근거 |
|---|---|---|---|
| `CenterServer\event.xml` `<luckyRainEvent>` | 없음 | 럭키 레인 플래그 0 고정 → `PcUpdateLuckyRainEvent{1}` 송신 없음 | 파일 읽음, GS `0x004F54F0` |
| `CenterServer\config.xml` `LuckySpotPercentage` | 30 | 정상 | 파일 읽음 |
| 〃 `LuckySpPercentage`(소문자 p) | 30 | GS가 읽는 키는 `LuckySPPercentage` → 기본 10 사용. 기능엔 지장 없음 | config.xml.md 49행 |
| `GameDefinition.dbo.GetLuckySpotList` | `SELECT * FROM dbo.LuckySpotList` | 자리표시 2행 → 타일 범위 밖, 그룹당 1행 → 생성 0 | DB SELECT |
| `WORK\lucky-spot627-local.sql` | 미설치. `GetLuckySpotList`를 VALUES 8행으로 교체(RegionCode 0, 타일 (999,1000)·(1000,999)에 4행씩, 종류 0..2, 좌표 공백 구분) | 그룹당 4행 → `floor(4×30/100)=1` → 타일마다 스팟 1개. 좌표 형식·범위는 계약에 맞음. 그 타일이 실제 도로인지는 `미확인`(스크립트 주석 주장만 있음) | 파일 읽음 |
| DLL `h_time.cpp` | 시각 패킷 차용, N18 동기화 | 진짜 럭키 레인을 가로채지 않음(2.1) | `h_time.cpp` 44–81, 92–108행 |

## 2.5 고칠 것

**설정(CenterServer `event.xml`, adapter-impl 또는 설정 담당)** — `<eventNote>` 안에 추가(시간은 **임의**: 매일 20:00–20:59, 그리고 확인용 상시 항목 하나를 주석으로):
```xml
<luckyRainEvent>
    <event name='LuckyRainEvening' beginDate='20070101' endDate='20790601' beginHour='20' endHour='20' beginWeekday='0' endWeekday='6' />
    <!-- 실기 확인용 상시: <event name='LuckyRainAlways' beginDate='20070101' endDate='20790601' /> -->
</luckyRainEvent>
```
날짜 형식은 같은 COND를 쓰는 `dropEvent`의 기존 값(`'20110120'`)을 따랐다(`추론`: `0x004A31F0` 해석기 미독). `bonusEvent`의 `luckyRainBonus`는 레인 보상 배율(기본 1.0)이라 선택.

**DB(sql-impl)** — `GetLuckySpotList`를 실제 좌표로 교체. 최소 안: `WORK\lucky-spot627-local.sql` 설치(서버 정지 중). 확장 안(임의): 주요 마을 도로 타일마다 4~10행. 원본 KR 좌표는 어디에도 없다(590 덤프도 자리표시 2행, `30-db590\definition-dump\GameDefinition.LuckySpotList.csv`). 규칙: 그룹(타일)당 행수 ≥ `ceil(100/LuckySpotPercentage)`(30%면 4), TileX·TileY ∈ [872, 1127], 종류 0..2, 좌표 `"x y z"`.

**DLL** — 필수 변경 없음. 권장(2.6-3 대비): `install_time`에서 `call_replace(opcode_selector)`가 실패하면 시각 패킷 타이머도 끄기(지금은 `g_sel_time = time_change`가 설치 성공과 무관하게 참 → 선택기 없이 시각 패킷이 `PcUpdateLuckyRainEvent{phase}`로 나가 클라이언트에 비가 내리게 됨).

## 2.6 검증 방법 (verifier)
1. event.xml 수정·CS/GS 재기동 후 20:00(또는 상시 항목) → GS→C 캡처에 opcode 0x61B408AA 본문 `01`, 화면에 비. N18: 레인 중 새로 접속한 연결에 GS 로그 `lucky rain initial sync queued`.
2. lucky-spot 설치·GS 재시작 → 해당 타일 근처에서 캡처 `PcAddLuckySpot`(0x267D056A), 화면에 스팟. 먹으면 `GorEatLuckySpot`, 10초 뒤 재생성.
3. 레인 중 스팟을 먹으면 아이템 + `stLuckyRainItemBroadcastMsg`, 레인 밖이면 레인 지급.
4. 시각 패킷이 비를 일으키지 않는지: 레인 시간대 밖에서 시간대가 바뀔 때 0x40FE06EB만 나가고 0x61B408AA가 없어야 함.

## 2.7 남은 불확실성 (영향 큰 순)
1. 스팟 좌표·타일이 실제 도로 위인지(원본 데이터 없음, 임의).
2. `0x004F2750` 틱 주기와 `0x006DFF40` 생성 주기(정적으로 미확정) — 반영까지 걸리는 시간만 영향.
3. COND 날짜 해석기 `0x004A31F0`의 형식(YYYYMMDD 추정).
4. 클라이언트에서 스팟 표시가 지역/타일 구독 외에 다른 조건(모델 리소스, 종류 값)에 걸리는지 — 화면 확인 필요.
