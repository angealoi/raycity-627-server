# 17차 실기 결함 해석: 인벤토리 이동 결과 0, 스킬 취소권 실패, 클라가 송신하지 않는 아이템

작성 2026-11-26. 정적 분석과 DB SELECT만 했다(서버·클라 기동 없음, DB 쓰기 없음, IDA 쓰기 없음).
주소: `GS` = 원본 580 `GameServer.exe`(`native627\backup-original\GameServer\GameServer.exe`, ImageBase 0x400000), `CL627` = `Raycity627KR-analysis.pe` 의사코드.
표기: `정적 확인`(의사코드·바이트·프로시저 본문·DB 행을 직접 읽음) / `로그 확인`(서버가 남긴 로그 줄) / `추론` / `미확인`.

## 0. 먼저 읽을 것 (기존 문서와 다른 점)

1. **트렁크(InventoryType 2)는 일반 보관함이 아니라 580의 "딜(무역) 트렁크"다.** 서버는 차량의 종류 2 인벤토리를 세션 `+2856`(검사 함수 안 코드 3)에 넣고, 이 인벤토리는 트렁크끼리만 옮길 수 있으며(`GS 0x00535D70`), 이동은 `MoveDealInventoryItem`/`MergeDealInventoryItem`/`ReplaceDealInventoryItem`로, 적재는 `GetTrunkItem`(딜 상품 = 아이템 종류 3이 아니면 `__debugbreak`)으로 한다. `item-inventory-and-test-matrix.md` 9절이 트렁크를 장비 보관·장착 출발지로 쓴 것은 틀렸다(그 문서는 근거 없이 "2 = 트렁크"만 적었다). 근거: `GS 0x00534590` l.150-178(종류 1 → 세션 슬롯 17, 종류 2 → 슬롯 18), `GS 0x00531D90` l.128-138, 627 문자열 `stTrunkFullNoMoreBuy`("트렁크가 가득 차서 더 이상 구입할 수 없습니다"), `stCantOpenTrunkInTown`.
2. 실패 1의 "트렁크 출발 7회"는 프로시저 결함(딜 프로시저가 IDENTITY 열을 UPDATE → DB 오류)이 직접 원인이고, 그것을 고쳐도 580 규칙상 트렁크 → 장착/차고는 거절된다(설계).
3. 칸 41(세이버) 해제 실패는 `GS 0x00535D70`의 **칸 41 하드코딩 거절**이다. 48칸 패치(`h_slot48.cpp`)의 누락이 아니다. 칸 42 실패는 목적지가 창고였기 때문(장착 → 창고는 580 규칙상 불가)이고, 칸 42 → 차고는 시험하지 않았다.
4. 스킬 취소권 12579 실패는 시험 시각(00:54:28)에 그 행의 `ItemIDX`가 0이었던 데이터 문제다(수정은 00:55:41). 프로시저는 맞다.

## 1. `PqMoveInventoryItem` 결과 0

### 1.1 처리기 구조 (`GS 0x0055EC20`, 정적 확인)

본문(`handlers-part1.md` 행 69와 같음): `+20 vector<u64> 일련번호`, `+32 u32 from`, `+36 u8 fromCell`, `+40 u32 itemId`, `+44 vector<u8> 귀속`, `+56 u32 to`, `+60 u8 toCell`, `+64 u32 대상 itemId`, `+68 u8`, `+72 u32 토큰`. 응답 `PrMoveInventoryItem{from, to, itemId, 토큰, u8 결과}`(결과 = 응답 5번째 워드 하위 바이트, 1 성공).

| 경로 | 조건 | 검사 | DB |
| --- | --- | --- | --- |
| A | 일련번호 0개 | `0x00535D70` 거짓 → 0. 이어서 아이템 종류(정의 `+22`) == **101**(페인트)일 때만 칸 39/40 규칙 | from == 트렁크(`v28[714]` = 세션 `+2856`)면 `MoveDealInventoryItem`/`ReplaceDealInventoryItem`, 아니면 `0x00539C10`(`MoveCarInventoryItem`/`ReplaceCarInventoryItem`) |
| B | 종류 101 && from ≠ 장착 && to == 장착 | **사전 검사 없음** | `OverwriteCarInventoryItem` |
| C | 그 밖(일련번호 있음) | **사전 검사 없음** | from == 트렁크면 `MergeDealInventoryItem`, 아니면 `0x00539810` → `MergeCarInventoryItem`(일련번호로만 이동) |

DB 성공 판정 `GS 0x00551270`: exec 성공 && `@RETURN_VALUE == 0`(정적 확인). 앞의 `+22 == 101` 은 "장비 분류"가 아니라 종류 101(페인트, 칸 39·40)이다 — `0x0047FC90`이 `+22`를 칸 종류표(`0x0047F990`)와 같다고 비교하므로(정적 확인). `handlers-part1.md`의 "장비 분류(101)" 설명은 틀렸다.

### 1.2 사전 검증 `GS 0x00535D70` (정적 확인, 바이트 확인)

`this` = 세션 `+0xAE0`(`v28 + 696`). 인벤토리 코드: `this[1]`(+2788) = 2(**차고**, 실기 값 100001992와 성공 조합으로 대응), `this[17]`(+2852) = 1(**장착**), `this[18]`(+2856) = 3(**트렁크**), `this[5]`(+2804) = 5, `this[6..11]` = 4(**창고**). 어디에도 없으면 0 → 거절.

| 목적지 | 허용 출발지 | 추가 조건 |
| --- | --- | --- |
| 1 장착 | 1, 2 | `0x0047FC90`(정의 종류 == 칸 종류, 차종·레벨), `0x00480500`(칸 36/37/38 열림 비트 & 차량 `+84`), 차량 `+24 != 3` |
| 2 차고 | 1, 2, 5 | 대상 아이템이 있으면(교체) 출발이 1일 때 대상이 fromCell에 맞아야 함 |
| 3 트렁크 | **3만** | – |
| 4 창고 | 2, 4 | – |
| 5 | 불가(버그) | `0x00535E57 C6 45 FB 05`가 목적지 코드(`[ebp-1Dh]`) 대신 출발 코드(`[ebp-5]`)에 5를 쓴다 → 목적지 코드 0 → 항상 거절 |
| (공통) | 출발 == 장착 && fromCell == **41** → 거절 | `0x00535EAA movzx eax,byte[ebp+0Ch] / cmp eax,29h / 0x00535EB1 jnz(75 07) / xor al,al / jmp ret` |

### 1.3 실패·성공 조합 판정

| 조합(시험) | 경로 | 거절 지점 | 판정 | 근거 |
| --- | --- | --- | --- | --- |
| 트렁크 → 장착 42/43/45/1(일련번호 1개) | C(종류 126/127/128/105 ≠ 101) | `MergeDealInventoryItem` exec 실패 | **프로시저 결함** + 580 규칙상으로도 무의미 | 로그 확인 `server\GameServer\log\db_0003.log` 20261126-001230~011633: `DB Execute failed: -2147217900` + `EXECUTE {rpc dbo.MergeDealInventoryItem} @RETURN_VALUE 1273496 36680 0 19204 36679 42 1 @Result` 외 6건 |
| 트렁크 → 트렁크(TR3 → TR0), 트렁크 → 차고 6(일련번호) | C | 같음 | 프로시저 결함 | 같은 로그 011612, 011705 |
| 트렁크 → 차고/장착(일련번호 0개) | A | `0x00535D70` 목적지 2·1은 출발 3 불허 | 580 규칙(설계) | 정적 확인 |
| 장착 41 → 차고/트렁크/창고 | A | 칸 41 거절(`0x00535EB1`) | **580 규칙, 627과 불일치**(1.4) | 정적 확인 |
| 장착 42 → 창고, 장착 → 창고 일반 | A | 목적지 4는 출발 1 불허 | 580 규칙(설계) | 정적 확인 |
| 장착 0 → 트렁크 0 | A | 목적지 3은 출발 3만 | 580 규칙 | 정적 확인 |
| garage·창고 → 트렁크, 장착 1 → 트렁크 3(일련번호) | C(from ≠ 트렁크) | 검사 없음 → `MergeCarInventoryItem` 성공 | **서버 구멍**(장비가 딜 트렁크로 들어감) | 정적 확인 |
| garage 14 → 장착 42(일련번호 1273496, 그 행은 실제로 트렁크 0에 있었음) | C | 검사 없음, 프로시저가 일련번호만 보고 이동 | 서버·프로시저 구멍(출발 칸 불일치를 안 봄) | `native-stage17-c1\cmd03.out` + `MergeCarInventoryItem` 본문 |
| garage → 장착, 장착 0/1/21/44 → garage(일련번호 0개) | A | 통과 | – | 정적 확인 |

- `MoveDealInventoryItem`·`MergeDealInventoryItem` 본문: `UPDATE RC_GetInventoryItem SET InventoryItemIDX = @ToCarInventoryIDX ... WHERE InventoryItemIDX = @FromCarInventoryIDX` — `InventoryItemIDX`는 IDENTITY(`sys.columns.is_identity = 1`)라 SQL 오류 8102로 항상 실패한다(정적 확인 + DB 조회). `ReplaceDealInventoryItem`은 "Not recovered" 스텁(`@Result = 1`). `GetTrunkItem`은 `SELECT * FROM RC_TrunkItem`(0행, `@InventoryType = 3`, `@MaxInventorySize = 6` 고정)이라 서버 메모리의 트렁크는 늘 비어 있다(정적 확인).
- 48칸 패치(`h_slot48.cpp`, `h_appearance.cpp` `equip_cell_type`) 누락 여부: 해제 방향은 `0x00535D70`의 목적지 2(출발 1)로 칸 종류표를 보지 않는다 → 칸 42–47 해제에 추가 패치는 필요 없다(정적 확인). 실패는 칸 41 하드코딩과 창고 목적지 때문.

### 1.4 627 클라이언트가 실제로 보내는 형태 (정적 확인)

- 더블클릭 장착·해제 `CL627 0x00AC9E8F`, 끌어 놓기 `CL627 0x00AC33D6`: `PqMoveInventoryItem` 객체를 만들고 `+32/+36/+40`(출발 인벤토리·칸·아이템), `+56/+60/+64/+68`(목적 인벤토리·칸·대상 아이템·귀속)만 채운다. **일련번호 벡터 `+20`은 비어 있다** → 서버 경로 A. 하니스의 일련번호 포함 송신(경로 B/C)은 UI와 다르고, 사전 검증을 건너뛴다.
- 일련번호를 채우는 송신기(`CL627 0x00C58D2D`, `+72 = 1`)는 묶음(겹친 행) 이동이다(추론: 여러 일련번호를 넣는 반복문).
- 클라 검사 `CL627 0x00ACA421`: 목적지가 장착 칸이면 칸 종류 == 아이템 종류(`0x00CBCB39`)와 내구 ≥ 100(일부 종류)만 본다. **칸 41 해제 금지가 없다.** 627에서 `PqSaverRelease`/`PrSaverRelease`가 삭제됐고 `stSaverReleaseSucceed`를 참조하는 코드가 없다(의사코드 전수 검색 0건). → 627 서버는 칸 41을 일반 이동으로 해제하게 했다(`추론`, 강함).
- 트렁크 창 끌기 제한(딜 상품만 허용)이 클라에 있는지는 끝까지 읽지 않았다(`미확인`). 서버 규칙(출발·목적 모두 트렁크일 때만 허용)은 정적 확인.

### 1.5 수정안

**DLL(adapter-impl, 새 영역 또는 `slot48`에 추가)**

| id | 주소 | 원본 | 바꿀 값 | 이유 | 상태 |
| --- | --- | --- | --- | --- | --- |
| kMoveSaverCell | `0x00535EB1` | `75 07`(jnz) | `EB 07`(jmp) | 장착 칸 41 출발 거절 제거(627 클라가 해제를 일반 이동으로 보냄) | 바이트 정적 확인, 효과 추론 |
| kMoveDest5Fix (선택) | `0x00535E5A` | `FB` | `E3` | 목적지 코드 5 버그. `this[5]`(+2804) 인벤토리의 정체가 `미확인`이라 기본은 끔 | 정적 확인 |
| kMoveSerialGate (권고) | `0x0055EC20` 디투어 | – | 일련번호가 있는 요청(경로 B/C)도 원본 `0x00535D70`(thiscall ecx = 세션+0xAE0, 스택 6개)으로 검사하고 거짓이면 결과 0 응답(원본 `PrMoveInventoryItem` 생성 경로를 쓰거나 패킷 해제 후 DLL이 `{from,to,item,token,0}` 송신). 장비가 딜 트렁크로 들어가는 구멍과 출발 칸 불일치 이동을 막음 | 추론(규칙 임의) |

`0x00535D70` 호출 규약: thiscall(ecx = 세션+0xAE0), 스택 인자 6개(from, fromCell(u8), itemId, to, toCell(u8), target), `ret 18h`(`0x00536115`, 바이트 정적 확인), 반환 al.

**SQL(sql-impl, GameDB00)** — 트렁크 = 딜 트렁크로 복구:

- `MoveDealInventoryItem(@FromCarInventoryIDX int, @FromInventoryCellNo int, @FromItemID int, @ToCarInventoryIDX int, @ToInventoryCellNo int, @Bonding int, @Result int OUT)`: 출발 칸 행의 `CarInventoryIDX/InventoryCellNo`를 목적지로, 목적지 칸에 있던 행은 출발로(스왑). `InventoryItemIDX`는 건드리지 않는다. RETURN 0, `@Result` 0 성공. 서버는 `@Result`를 읽지 않음(정적 확인: 경로 A 비교체는 exec 성공만 봄).
- `MergeDealInventoryItem(@FromDealInventoryItemIDX int(서버는 bigint 바인딩), @FromCarInventoryIDX, @FromInventoryCellNo, @FromItemID, @ToCarInventoryIDX, @ToInventoryCellNo, @MaxStackCnt, @Result OUT)`: `InventoryItemIDX = @FromDealInventoryItemIDX AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo`인 행만 목적지로. 0행이면 `@Result = 1`(서버: ≠0 → 로그 `DbSpMergeDealInventoryItem Error` + `SetInventoryErrorState`, 결과 0).
- `ReplaceDealInventoryItem`: 스텁 대신 Move와 같은 스왑(출발 행의 ItemID = `@FromItemID`, 목적 행의 ItemID = `@ToItemID` 확인), `@Result` 0/1.
- `GetTrunkItem(@CarInventoryIDX int, @InventoryType OUT, @MaxInventorySize OUT, @CurrentInventorySize OUT)`: 결과셋 열 순서 `bigint InventoryItemIDX`(서버가 칸 +0과 +16에 둘 다 씀), `tinyint InventoryCellNo`, `int ItemID`, `int`(+52, 의미 미확인 → 0). **`GameDefinition.dbo.RC_GetItemList.Type = 3`인 행만** 돌려줄 것 — 서버가 종류 3이 아니면 `__debugbreak`(`GS 0x00531D90` l.128-138, 정적 확인). 출력: `@InventoryType = 2`(`GetInventoryItem`과 같게, 추론), `@MaxInventorySize = RC_CarInfo.CarInventorySize`(트렁크 = `RC_CarInventoryList.CarIDX` → `RC_CarInfo`).
- 설치 순서 주의: 아래 데이터 정리 전에 `GetTrunkItem`만 바꾸면 종류 3 필터가 없을 경우 GS가 진입 때 죽는다.

**데이터(sql-impl, 서버 정지 상태, 백업 후)**

현재 트렁크 행(DB 조회): 12585 `36680` = 11740, 11154 ×2(칸 0), 19798(1), 20247(2), 21119(3); 12579 `36674` = 8664(0), 8684(1), 8704(2) — **전부 종류 ≠ 3**. 각 캐릭터 차고(`GarageIDX` 100001992 / 100001990)의 빈 칸으로 옮긴다(`UPDATE ... SET CarInventoryIDX = 차고, InventoryCellNo = 빈칸`). 세트 1(8664·8684·8704) 시험은 차고 출발로 다시 한다.

**하니스(verifier)**: 장착·해제는 UI와 같이 일련번호 0개(경로 A)로 보낸다. 트렁크는 딜 상품(종류 3, 예 3490) 시험에만 쓴다.

## 2. 스킬 취소권 12028 → `PrUndoAllCarSkill{1}`

- 처리기 `GS 0x006537A0`(정적 확인): 패킷 `+24 u64 일련번호`, `+32 u32`, `+36/+38/+40 u16` = 서버 계산값 `0x004A8870`(스킬 수 − 1), `0x004A88C0`(전설 스킬 수), `0x004A89A0`(개선 합)과 같아야 함(다르면 ForcedLogOut). 아이템 종류(+22) ≠ 18 → ForcedLogOut. `UndoAllSkill(@CharacterID, @CarInventoryItemIDX=일련번호, @SkillType=2, 세 값, @SourceItemIDX = 인벤토리 항목 +16(= GetInventoryItem 3열 ItemIDX), @SourceItemID, @Result OUT, Ret×3 OUT)`. exec 성공 && RETURN 0 && `@Result == 0` → 결과 0(성공), 아니면 1.
- 프로시저(DB 본문, 정적 확인): `@SourceItemIDX <= 0` → `@Result = 1` 즉시 반환. 그 뒤 `RC627_RefundSkill` Mode 0: 소유 스킬(`RC_GetSkillListOwner.unknow1 > 0`)이 하나도 없으면 1.
- **12579 판정 = 데이터**: 시험 `native-stage17-e1\cmd07.out` 시각 00:54:28, 그 행(1273302~1273304)의 `ItemIDX = 0` 수정 백업 `s17\itemidx-fix-backup-12579.txt` 시각 00:55:41(행 146~148에 세 행이 있음) → `@SourceItemIDX = 0` → `Result = 1`. 지금은 `ItemIDX = InventoryItemIDX`(DB 조회)이고 스킬 8행 모두 `unknow1 > 0`, 아이템 종류 18 확인 → 재시험하면 성공해야 한다(`추론`).
- **12585 판정 = 정상 거절**: 소유 스킬 0행 → Mode 0 조건 거짓 → 1. 627 원본 규칙(스킬 없을 때 실패 문구)인지는 `미확인`이나 클라 문구 "스킬을 삭제하지 못했습니다"와 모순은 없다.
- 수정: 코드·프로시저 변경 없음. 12579로 재시험(관찰: `PrUndoAllCarSkill{0}`, `RC_GetSkillListOwner` 12579 0행, `RC_CharacterState` 12579 AcquirePoint 등 = 이전값 + 패킷 세 값, 12028 2행으로 감소).

## 3. 클라가 아무 패킷도 보내지 않은 아이템

| 아이템 | 627 사용 경로(주소) | 조건 | 판정 | 서버 쪽 |
| --- | --- | --- | --- | --- |
| 13961 외형 열쇠(종류 23) | 차량 정보 창 외형2 탭의 **잠긴 칸 클릭** `CL627 0x00ABE752` l.783-880: 칸 잠금 비트(`0x00488D35(칸)`)가 차량 외형 상태(`dword_118E908+204`)에 이미 있으면 다른 동작, 없으면 인벤토리(`dword_118E8DC`)에서 종류 23 행을 찾아 확인창 `stUseExtKeyConfirm` → `useExteriorOpenConfirmDialog::btYes`(l.297-345)에서 칸 번호가 가장 작은 종류 23 행을 골라 `PqOpenExteriorCell`(48바이트 객체) 송신 | 그 행의 `InventoryItemIDX`(+0)와 **`ItemIDX`(+16)가 모두 0이 아니어야** 송신(l.341 `v235 != 0 && v234 != 0`). 외형2 탭 자체는 `Exterior2Open`, 칸 36–38은 `Exterior2Key`도 필요(`carinfo-window-slots.md`) | **클라 사양**(더블클릭은 원래 송신 없음). 이번에 켠 키로 풀릴 것(`추론`) | 580 `PqOpenExteriorCell` `0x005AB7A0` 있음. 단 서버 이동 검사는 외형2 칸 27–35 열림을 안 본다(칸 36–38만 `0x00480500` 비트) → 열쇠 없이 장착되는 관찰 5와 일치 |
| 11154/11160 확성기(종류 7·8) | **채팅 창의 마이크 종류 선택**(`ChangeMicType`) → `ShoutText` 입력 → `shoutConfirmDialog::btOk` → `CL627 0x00500F92`가 `PqConfirmUseItemMic` 송신(`CL627 0x00A73AC7` l.97-174, l.253-360) | 마이크 종류 목록(`dword_11A81C0 >= 2`)이 있어야 선택 가능. 목록을 채우는 곳은 `미확인`(보유 확성기에서 만든다고 추론) | **클라 사양**(더블클릭 경로 없음). 콘텐츠 키와의 관계 `미확인` | 580 `PqConfirmUseItemMic` `0x0059A630` → `PcUseItemMic` `0x0059ACE0` 있음 |
| 19060 세이버 충전기, 19062 세이버 제거기 | **없음**. `PqSaverClean`/`PqSaverRelease` 패킷이 627에서 삭제됐고 `stSaverCleanAllSucceed`·`stSaverReleaseSucceed` 참조 0건(의사코드 전수 검색) | – | **클라 사양: 627에서 쓸 수 없는 아이템**. `Saver` 키는 칸 41 생성·툴팁·HUD·경매 분류·d1 적재만 바꾼다(`carinfo-window-slots.md` 6절) → 이 아이템을 살리지 않음 | DLL로 구현할 처리기 없음(받을 패킷이 없다). 세이버 해제는 1.5의 `kMoveSaverCell`로 일반 이동에 맡긴다. 세이버 에너지 정산(`GS 0x005B58F0`, `PcUpdateEndurance`)은 그대로 |

`GetContentRelease`에 켠 키 중 이 세 항목과 직접 관계된 것은 `Exterior2Open`·`Exterior2Key`(외형 열쇠)뿐이다(정적 확인 범위 안). VIP 카드 20071/20072는 이번 범위 밖(`native-round16-vip-skills.md`).

## 4. 실기 검증 지점

1. 데이터 정리·SQL 설치 후 GS 기동·12585 진입: GS 죽지 않음(`__debugbreak` 없음), db 로그에 `GetTrunkItem` 오류 없음.
2. UI 더블클릭으로 칸 41 세이버 해제(DLL 패치 후): `PqMoveInventoryItem`의 `+20` 개수 0, `PrMoveInventoryItem` 결과 1, DB 세이버 행 차고로 이동, GS 로그 `slot48: car abilities recalculated`.
3. 장착 → 창고 UI 끌기: 결과 0이 유지되는지(580 규칙 유지 확인) — 627 클라가 이 조작을 허용하는지도 함께 기록.
4. 딜러에서 딜 상품 구입(`PqDealBuyItem`) → 트렁크에 보이고, 트렁크 안에서 칸 이동(경로 A, `MoveDealInventoryItem`) 결과 1.
5. `kMoveSerialGate` 적용 시: 하니스로 일련번호 포함 차고 → 트렁크 송신 → 결과 0, 차고 ↔ 창고 묶음 이동(경로 C)은 결과 1 유지.
6. 12579 스킬 취소권(2절 관찰 항목).
7. 외형 열쇠: 차량 정보(Y) 외형2 탭 잠긴 칸 클릭 → 확인창 → `PqOpenExteriorCell` 송신, `PrOpenExteriorCell{0}`, `PcUpdateCarExtState`, 열쇠 −1.
8. 확성기: 채팅 창 마이크 종류 선택 UI가 보이는지, 입력 후 `PqConfirmUseItemMic` 송신.

## 5. 남은 불확실성 (영향 큰 순)

1. 627 트렁크가 정말 딜 전용인지: 서버·문자열 근거는 강하나 627 클라 트렁크 창의 끌기 제한을 끝까지 읽지 않았다. 틀리면(627이 트렁크를 일반 보관함으로 바꿨다면) `0x00535D70` 목적지 3 규칙과 `GetTrunkItem` 종류 3 검사(`0x00531D90`)를 모두 바꿔야 한다. 관찰: 627 클라에서 장비를 트렁크 창에 끌어 놓을 때 송신되는지.
2. 진입 시 클라가 받는 트렁크 내용의 출처(`GetTrunkItem` 경로 vs `GetInventoryItem` 경로): `@InventoryType` 2/3 중 어느 값이 맞는지 `미확인`.
3. `kMoveSerialGate`의 거절 응답 생성 방법(원본 처리기의 응답 객체 경로 재사용 여부)은 구현 때 바이트로 확인.
4. 확성기 마이크 종류 목록을 채우는 조건(콘텐츠 키·보유 아이템) `미확인`.
5. 세션 `+2804`(코드 5) 인벤토리의 정체 `미확인`.

## 6. 추가 확인 (2026-11-26, 627 클라 쪽)

정적 분석만 했다(서버·클라 기동 없음, DB·IDA 쓰기 없음). 주소는 `CL627` 의사코드, `GS`는 원본 580 GameServer.exe(바이트는 `native627\backup-original\GameServer\GameServer.exe`에서 직접 읽음). 590 대조는 `analysis-v2\50-diff-580-627\client-590-vs-627\function-map.csv`.

### 6.0 정정·보강 요약

- 5절 1번(트렁크 성격)은 **해소: 627도 딜 전용**이다. 서버 규칙(`GS 0x00535D70` 목적지 3 ← 출발 3만)과 `GetTrunkItem` 종류 3 검사(`GS 0x00531D90`)는 **바꾸지 않는다**.
- 1.4의 "끌어 놓기 `CL627 0x00AC33D6`은 일련번호 벡터가 비어 있다"는 **보통 끌기에 한해 맞다**. 출발이 장착 칸이고 목적이 빈 garage 칸이며 출발 칸 플래그 `+563`(끌기 시작 때 `(a5 & 4)` = Shift 끌기, `CL627 0x007F1058`)과 `+682`(칸에 서로 다른 아이템이 섞였거나 겹침 수 초과, `CL627 0x007F1CC0`)가 모두 켜진 경우에는 일련번호를 채운다(`CL627 0x00AC33D6` l.751-873). 같은 칸 위로 놓기·Shift 분할도 일련번호를 채운다(l.888-1021). 장착 칸 해제의 보통 조작(더블클릭·보통 끌기)은 일련번호 0개 → 경로 A. `정적 확인`.
- 1.4가 말한 "더블클릭 장착·해제 `0x00AC9E8F`"에서 해제 목적지는 **garage의 첫 빈 칸**(`CL627 0x007F53A0` → `0x007F53B5(item=0)`)이다. `정적 확인`.
- 데이터 점 하나: 590 원본 DB(`analysis-v2\30-db590\sql\GameDB00\dbo.GetTrunkItem.sql`)의 `GetTrunkItem`은 `@InventoryType = 3`, `@MaxInventorySize = 6`, `@CurrentInventorySize = 3`을 상수로 넣는 스텁이다. 1.5가 적은 `@InventoryType = 2`(추론)와 다르다. 스텁이라 근거가 약하므로 결론을 뒤집지는 않고, 5절 2번(`미확인`)에 이 값을 후보로 더한다.

### 6.1 트렁크(InventoryType 2) = 딜 트렁크 (판정: `정적 확인`)

| 항목 | 627 클라 동작 | 근거 주소 | 상태 |
| --- | --- | --- | --- |
| 창 생성 위치 | `GeTrunkInventory`(568바이트, ctor `0x0080173A`)는 **ScDeal(딜러 대화) 장면 안에서만** 만든다(`0x00A7F9B6`, 장면 `this[12]`에 보관). 칸 수 = 차종 정의 `+641*4`, 사용 가능 칸 = 인벤토리 객체 `+21`, 나머지는 `lock` 칸 | `0x00A7F9B6`, `0x0080173A` l.158-381 | 정적 확인 |
| 필드 단축키 | 단축키 종류 28(트렁크)은 ScDeal이 없으면 `stCantOpenTrunkInTown`("마을에서는 트렁크가 열리지 않습니다")만 띄운다 | `0x00C2C2B6`(단축키 처리, `ScDeal` 조회 후 문자열) | 정적 확인 |
| 창의 버튼·모드 | 트렁크 창에는 `sell_button` 하나. 판매 모드(`+556`)에서 칸 선택 → 판매 버튼 → `PqDealSellItem`(`0x00D1A3F3`) | `0x00802704`, `0x0080286F`, `0x00A7CAC3` 끝부분, 모드 전환 `0x00A7D711` case 2/3 | 정적 확인 |
| 넣는 길 | 구입 버튼: 같은 아이템의 덜 찬 칸 → 빈 칸 순으로 트렁크 칸을 골라 `PqDealBuyItem(딜러, 아이템, 트렁크 인벤토리, 칸)`. 칸이 없으면 `stTrunkFullNoMoreBuy`. 딜러 진열칸(`GeStockSlot`)을 트렁크 칸으로 끌어도 같은 `PqDealBuyItem` | `0x00A7CAC3`(`0x00803864` 칸 선택, `0x00D1A2FD` 송신), `0x00A7D566` | 정적 확인 |
| 트렁크 칸에 놓기 | ScDeal의 놓기 처리기 `0x00A7D144`: 놓인 곳이 트렁크 칸(`0x008037E0`)이면 `PqMoveInventoryItem{from=출발 칸의 인벤토리, to=트렁크}`(같은 아이템·같은 인벤토리면 일련번호 채움 = 트렁크 안 합치기). 트렁크 칸이 아니고 딜러 창(`this+52`) 위면 `PqDealSellItem` | `0x00A7D144`, `send-sites.csv` 행 370 | 정적 확인 |
| UI 이벤트 전달 | 끌기·놓기 이벤트(`dword_11A7A58`/`dword_11A7A5C`, `0x007F1058` l.64/166)는 **끌린 칸의 부모 사슬**로만 올라간다(`0x00EA3562`: 각 노드 `+332` 처리기, `+156` 부모) | `0x00EA3562` | 정적 확인 |
| 트렁크 → garage/장착/창고 | 트렁크 칸은 ScDeal의 자식이라 놓기가 `0x00A7D144`로만 간다. 거기서 목적지는 트렁크 칸과 딜러 창뿐 → **송신 없음** | 위 두 줄 | 정적 확인(부모가 ScDeal이라는 것은 생성 위치에서 추론, 강함) |
| garage/장착 → 트렁크 | garage·차량정보 창 칸의 놓기는 인벤토리 장면 처리기 `0x00AC33D6`으로 가고, 이 처리기의 목적지 탐색은 garage 창(`+128`, `0x007F531C`)·차량정보 창(`+152`, `0x00877BBB`)·창고·거래·상점·경매·우편 등뿐 — 트렁크 칸을 찾지 않는다 → **송신 없음** | `0x00AC33D6` l.299-434 | 정적 확인(이 칸들의 부모 사슬에 ScDeal이 없다는 것은 `추론`) |
| 아이템 종류 검사 | 트렁크 쪽 코드에는 종류 검사가 없다. 넣는 길이 딜러 구입뿐이라 필요 없는 구조 | 위 함수들 | 정적 확인 |
| 590 대비 | `0x0080173A`·`0x00802704`·`0x00A7CAC3`·`0x00A7D144`·`0x00ACA421` 모두 `changed-offset-only`(구조체 4바이트 밀림만) → 580 짝 클라와 같은 동작 | `function-map.csv` | 정적 확인 |

**판정**: 627의 트렁크는 일반 보관함이 아니라 580과 같은 딜 트렁크다(구입 → 트렁크 → 판매, 트렁크 안 이동). 0절 1번 결론을 유지한다.

**서버 수정안**: `GS 0x00535D70` 목적지 3 규칙과 `GS 0x00531D90`의 종류 3 `__debugbreak`은 **그대로 둔다**. 트렁크로 장비가 들어가는 길은 UI에 없고 일련번호 포함 요청(경로 B/C)에서만 생기므로 1.5의 `kMoveSerialGate`를 권고에서 **필수**로 올린다(조작된 요청이 들어오면 다음 진입 때 `GetTrunkItem` → `__debugbreak`로 GS가 죽는다). `GetTrunkItem`의 종류 3 필터와 기존 트렁크 행 정리(1.5 데이터 절)도 그대로 필요하다. 원본 627 서버가 다른 규칙을 썼을 가능성은 클라 쪽 근거로는 없다(`추론`).

### 6.2 세이버(칸 41) 해제

| 항목 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 전용 패킷 | `PqSaverRelease`/`PrSaverRelease`/`PqSaverClean`/`PrSaverClean`은 627 RTTI·문자열에 없다. `stSaverReleaseConfirm`("장착중인 세이버를 해제하시겠습니까?")·`stSaverReleaseSucceed`·`stSaverClean*`는 데이터(StringBag)에만 있고 EXE 의사코드 참조 0건 | `strings.json`·`msvc-rtti.json` 검색, 의사코드 전수 검색, `packet-evolution.md` l.49 | 정적 확인 |
| 해제 조작 | 더블클릭(`0x00AC9E8F`): 장착 칸이면 garage 첫 빈 칸을 목적지로 `PqMoveInventoryItem{+32 장착 인벤토리, +36 41, +40 세이버, +56 garage, +60 빈 칸, +64 0, +68 귀속}`, 일련번호 0개. 끌기(`0x00AC33D6`): 같은 객체, 목적지는 놓은 garage 칸. 둘 다 `0x00ACA421` 검사 후 `0x00AC7874`로 보냄 | 위 주소 | 정적 확인 |
| `0x00ACA421`(해제 방향) | 목적이 장착 칸이 아니면 검사 없음. garage 칸에 다른 아이템이 있으면(교체) 그 아이템이 칸 41 종류에 맞고(`0x00CBCB39`) 내구 ≥ 100(일부 종류, `0x0048E8D4`)이어야 함 | `0x00ACA421` | 정적 확인 |
| `0x00AC7874` 막는 조건 | 출발·목적 중 하나가 장착 인벤토리(`dword_118E90C+16`)일 때 **모든 장착 칸에 공통**: ① 크로스레이스 중(`stCannotChangeEquipDuringCrRace`) ② 대전 방(`+400`) 중 — 세이버 모드 방이면 `stCannotChangeEquipDuringSaver`, 아니면 `stCannotChangeEquipDuringGuildBattle` ③ 특정 장면에서 속도 > 27.78 m/s(100 km/h) `stCanNotPartWithRun` ④ 렌터카(차량 종류 3) 장착 칸으로/에서 이동 금지. **칸 41 전용 조건, 다크시티 조건, 룬 장착 여부 조건은 없다** | `0x00AC7874` l.15-260, 596 이후 | 정적 확인 |
| 그 밖 | garage → 장착 방향에서 종류 101(페인트, 칸 39/40)·126(언더네온, 조건부) 확인창. 해제 방향과 무관 | `0x00AC7874` 후반 | 정적 확인 |

**판정**: 627 클라는 칸 41 해제를 일반 `PqMoveInventoryItem`(경로 A)으로 보낸다. 1.4의 결론을 `추론`에서 **`정적 확인`(클라 송신 쪽)**으로 올린다. 627 서버가 이를 허용했다는 것은 여전히 `추론`(강함: 클라가 다른 수단을 갖고 있지 않고 확인창도 없다).

**서버 패치 확인**: `GS 0x00535EA1` 바이트 `0F B6 55 FB 83 FA 01 75 10 0F B6 45 0C 83 F8 29 75 07 32 C0 E9 58 02 00 00` = `movzx edx,[ebp-5](출발 코드) / cmp edx,1 / jnz / movzx eax,[ebp+0Ch](fromCell) / cmp eax,29h / jnz +7 / xor al,al / jmp 반환`. `0x00535EB1` `75 07` → `EB 07`은 맞다(`정적 확인`). 패치 뒤에도 목적지 규칙이 남으므로 칸 41 → 창고·트렁크는 계속 거절된다(목적지 2 = garage만 열림).

**해제 때 서버가 더 할 일**:
- 580의 `PqSaverRelease`(`GS 0x005B67B0`)는 **세이버 제거기**(정의 `+22 == 38`, 값 41)를 소비(`SetItemUsing` 사용 수 5)하고 세이버를 garage 빈 칸으로 옮긴 뒤 `PcUpdateInventory`를 차량 2대분 보냈다(`handlers-part3.md` 행 225). 627 클라는 제거기 일련번호를 보낼 수단이 없으므로 627 해제는 **무료**로 둔다(`추론`, 원본 규칙 확인 불가 → 프로젝트 규칙으로 결정). 제거기 19062는 3절대로 쓸모없는 아이템으로 남는다.
- 서버 코드에서 칸 41을 직접 보는 곳은 `0x00535D70`(이동 검사), `0x005B5BD0`(세이버 충전, 정의 125·37·칸 41), `0x005B67B0`(해제) 세 곳뿐이다(580 GS 의사코드 `== 41` 전수 검색). 세이버 효과를 캐시하는 별도 상태는 찾지 못했다 → 일반 이동 경로의 능력치 재계산(DLL `slot48`의 `car abilities recalculated`)으로 충분하다고 본다(`추론`).
- 룬(`ItemDefSaverRune`)은 세이버 아이템의 부착물이다. 이동은 `CarInventoryIDX/InventoryCellNo`만 바꾸고 일련번호는 그대로라 부착 관계는 유지된다. 클라에 "룬이 있으면 해제 금지" 조건은 없다(`정적 확인`). 해제 뒤 룬 옵션이 차량 능력치에서 빠지는지는 위 재계산이 처리하는지 실기로 볼 것(`미확인`).

### 6.3 칸 42(언더네온)·43·45·46·47 해제, 장착 → 창고

| 조작 | 627 클라 | 580 서버(패치 전) | 판정 |
| --- | --- | --- | --- |
| 칸 42/43/45/46/47 → garage(더블클릭·끌기) | 허용, 일련번호 0개, 칸별 예외 없음(6.2의 공통 조건만) | 경로 A, 목적지 2 ← 출발 1 허용, 칸 종류표 안 봄 | **정상(결함 아님)** `정적 확인`. 0절 3번이 "칸 42 → 차고는 시험하지 않았다"고 한 부분은 정적으로는 성공해야 한다 |
| 칸 41 → garage | 허용 | 거절(하드코딩) | **결함** → `0x00535EB1` 패치 |
| 장착 칸 → 창고 | **송신 없음**. 창고 놓기 처리기 `0x00BAA9E6`은 출발이 garage(`dword_118E8DC+16`)이거나 같은 창고일 때만 패킷을 만든다. 더블클릭 해제는 창고가 열려 있어도 garage 빈 칸으로 간다 | 거절(목적지 4 ← 출발 2·4) | **양쪽 일치, 결함 아님** `정적 확인`. 17차의 "장착 42 → 창고" 실패는 하니스가 UI에 없는 요청을 보낸 것 |
| 장착 칸 → 트렁크 | 송신 없음(6.1) | 거절 | 일치 |
| 트렁크 → garage/장착/창고 | 송신 없음(6.1) | 거절 | 일치 |

### 6.4 실기 관찰 지점 (verifier)

1. ScDeal에서 garage 아이템을 트렁크 칸 위로 끌기, 트렁크 아이템을 garage 창 위로 끌기: **둘 다 패킷이 나가지 않아야** 한다(6.1 판정의 부모 사슬 추론 확인). 나가면 6.1을 재검토.
2. 딜러 구입 → `PqDealBuyItem`의 인벤토리 = 트렁크 인벤토리 번호, 칸 = 빈 칸.
3. 칸 41 더블클릭(패치 후): `PqMoveInventoryItem` `+32` 장착, `+36` 41, `+56` garage, `+64` 0, 일련번호 0개 → `PrMoveInventoryItem` 결과 1, 세이버 행 garage로, 룬 부착 행(`RC_GetInventoryItem` 부착 정보) 그대로, 차량 능력치에서 세이버·룬 옵션이 빠지는지(차량정보 창 수치).
4. 칸 42·43·45·46·47 더블클릭 해제: 패치와 무관하게 결과 1.
5. 장착 칸을 창고 창 위로 끌기: 패킷 없음.
6. 세이버 모드 방·크로스레이스 중 해제 시도: 클라가 문구만 띄우고 송신하지 않음.

### 6.5 남은 불확실성 (영향 큰 순)

1. 627 원본 서버가 세이버 해제에 비용(제거기 소비 등)을 물렸는지: 클라 근거 없음 → 무료로 결정(`추론`).
2. garage·차량정보 창 칸의 부모 사슬에 ScDeal이 없다는 점(garage → 트렁크 송신 없음): 생성 위치로 추론. 틀려도 서버가 목적지 3 규칙으로 거절하므로 피해는 결과 0뿐.
3. 해제 뒤 세이버 룬 옵션 제거가 일반 재계산에 포함되는지 `미확인`(관찰 3).
4. `GetTrunkItem @InventoryType` 2와 3 중 어느 것이 맞는지(590 스텁은 3) `미확인`.
