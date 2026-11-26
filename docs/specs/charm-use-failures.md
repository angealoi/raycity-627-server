# 부적 사용 실패 4건 해석 (16차 실기 C절 후속)

작성 2026-11-26, re-analyst. 정적 분석만(서버·클라 기동 없음, DB는 SELECT만, IDA 쓰기 없음).
근거: GS = `580server\GS\GameServer.exe` + `580server2\evidence\GameServer\pseudocode.ndjson.gz`(rizin 디스어셈블리로 분기 재확인),
CL = `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz`, DB = LocalDB `RC627H231127`(2026-11-26 조회),
실기 로그 = `native-stage16-a1\client-a.ndjson`(cmd45 구간).

## 0. 결론 (기존 문서와 다른 점을 먼저)

| # | 관찰 | 판정 | 원인 한 줄 | 상태 |
| --- | --- | --- | --- | --- |
| a | 12579에서 11339·11670(그리고 11561) 무응답 | **데이터 결함** | 인벤토리 행의 `ItemIDX`(GetInventoryItem 3열 → 서버 항목 +16)가 0이면 GS 소유 확인 `0x005AD530`이 "+16 == 0인 첫 항목"에서 멈추고 거짓을 돌려 `PqUseCharmItem`이 **응답 없이 return**. 12579 차고(100001990)는 칸 8부터 91행이 전부 `ItemIDX = 0`이라 칸 8의 첫 12814 행 말고는 아무 아이템도 통과 못 한다 | 정적 확인(분기) + DB 확인(행) / 실기 결과와 일치(추론) |
| b | 20071/20072 더블클릭 시 송신 없음 | **설정 데이터 결함 + 서버 결함 2건** | CL `0x007F5525`가 스킬 603/604면 설정 키 `VIPSystem`(기본 false)을 보고 꺼져 있으면 조용히 return. 켜도 GS가 지속 604800 s를 100시간 상한에 걸어 `PcItemCannotUse{8}`로 거절한다 | 정적 확인 |
| c | 11561 무응답 뒤 `PcUpdateSkillUsing` 17건 일괄 도착 | **580 원본 동작(서버 설계) + 하니스 해석 문제** | 일괄 도착분은 부적 응답이 아니라 **사용 중 스킬 만료 타이머**가 쌓여 한꺼번에 터진 것. `0x00656930`이 부를 때마다 타이머를 중복 등록(제거 없음). 그 사이의 `PqUseCharmItem` 5건은 (a)로 무응답 | 정적 확인 + 실기 로그 확인 |
| d | 19534 미시험 / SkillID 0 부적 11종 | **클라 사양** | KR 캐시 원본에서 19534는 SkillID 0·CharmType 0(사용 불가 11종 중 하나). SkillID 0 부적은 **클라가 송신 자체를 안 한다**(CL `0x007F5525`). `kr-definition-sync627-items.sql`을 다시 돌리면 19534가 0/0으로 되돌아간다 | 정적 확인 |

기존 문서 정정:
- `item-inventory-and-test-matrix.md` 5.1절 마지막 행·9절 D6("SkillID 0 부적은 서버가 응답 없이 끝남, UI 멈춤 우려")은 근거가 약하다. 클라가 `def+60 == 0`이면 송신 전에 return하므로(CL `0x007F5525` 1580행대, `*(_WORD*)(def+60) == 0 → return`) 서버 분기는 도달하지 않는다. → 클라 사양, 조치 불필요.
- 같은 문서 5.2절 1항의 "무응답 반환" 목록에 **소유 확인 `0x005AD500` 실패**가 빠져 있다(analysis-v2 `handlers-part3.md` 행 247에는 있음). 이번 (a)의 원인이 그것이다.
- `analysis-v2\...\contracts-part1.md` #66의 3열 "+16:+20 (의미 미확인)"은 `ItemIDX`이고, `0x005AD530`의 두 번째 검색 키, 종류 30 경로(`v201`)의 DB `@ItemIDX` 인자로 쓰인다 — 정적 확인.

---

## 1. `PqUseCharmItem` 처리기와 무응답 경로 (질문 1)

### 1.1 패킷 레이아웃 — 580과 627 동일

| 필드 | 타입·폭 | 조건 | 580 GS 읽기 | 627 CL 쓰기 | 근거 주소 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| +20 ItemID | u32 | 항상 | `sub_483610(a2+20)`로 정의 조회 | 항목 레코드 +24 | GS `0x006578B0` 583행, CL `0x00BA711B`(`v63[5]`) ← `0x007F5525` 1664행 | 확인 |
| +24 InventoryItemIDX | u64 | 항상 | `v237[6..7]` → 소유 확인 `0x005AD500` | 항목 레코드 +0 | 같음(`v63[6..7]`) | 확인 |
| +32 CarInventoryIDX | u32 | 항상 | 종류 30 인벤토리 조회, 종류 10 소모 `0x005396C0`, `PcItemUseBonus_Rain` | `v130[140]+16`(현재 인벤토리 IDX) | 같음(`v63[8]`) | 확인 |

### 1.2 처리 순서와 return 경로 (GS `0x006578B0`)

| 순서 | 검사 | 실패 시 | 근거 | 상태 |
| --- | --- | --- | --- | --- |
| 1 | 정의 → `ItemDefCharm` 동적 캐스트(`0x00661940`) | **무응답** | 585행 | 확인 |
| 2 | 스킬 정의 존재 `0x00706340(def+60)` | **무응답** | 601행 | 확인 |
| 3 | `def+62(CharmType) != 0` | **무응답** | 622행 | 확인 |
| 4 | 소유 확인 `0x005AD500(IDX lo, hi, 0,0,out)` → `0x005AD530` | 거짓이면 **무응답**(레벨 범위 밖만 `PcItemCannotUse{1|2}`) | 642행, 아래 1.3 | 확인 |
| 5 | `0x00656930(this,0,0)` — 사용 중 목록 갱신 + **`PcUpdateSkillUsing` 1회 송신** | (반환값 무시) | 662행 | 확인 |
| 6 | 같은 SkillID 사용 중이면 인스턴스 값 4개 비교(새 것 큼 → 교체, 작음 → 7, 같음 → 시간 합산), 1303은 항상 교체 | — | 674–699행 | 확인 |
| 7 | `합산 ms = 남은시간 + 1000 × 인스턴스 +8(초)` > `0x15752A00`(360,000,000 = 100 h) | `PcItemCannotUse{8, SkillID}` | 714–767행, 디스어셈블리 `0x00657CF7 cmp [ebp-10h],15752A00h` | 확인 |
| 8 | 사용 중인데 분류 `0x004A8EF0(skill) == 0` | `{6}` | 773행 | 확인 |
| 8' | 사용 중인데 기존이 더 강함 | `{7}` | 827행 | 확인 |
| 9 | 종류 30: 인벤토리 객체 없음 → ForcedLogOut 1179 / 항목 +16(ItemIDX) == 0 → `{3}` / 내구도 0 → `{4}` / DB 실패 → `{5}` | 응답 있음 | 882–1215행 | 확인 |
| 10 | 사용 중이면 `SetSkillUsingCancel` + `PcUnsetSkill{u16}` | — | 1219행 | 확인 |
| 11a | 종류 10 && `def+64 != 0`: `AddSkillUsingWithMoney`(`0x0053C6F0`) 실패 → 로그만(레벨 0x10000 필터) **무응답**. 성공 → `PcItemUseBonus_Rain` + `PcChatMsg(stReceivedBonusRain)` | 1246–1390행 | 확인 |
| 11b | 그 밖: `0x0053C980`(AddSkillUsing / WithItem, 종류 30이면 아이템 유지) 실패 → 로그만 **무응답** | 1393, 1478–1521행 | 확인 |
| 12 | 성공: 스킬 2001–2005면 `PcUpdateSkillExecuting`; `0x00656930(this, skill, 0)` → **`PcUpdateSkillUsing`**; 종류 10이면 `0x005396C0`(소모, 실기에서 `PcRemoveInvenItem`) + `0x00604260` | — | 1403–1476행 | 확인 |

정상 사용의 응답은 `PcUpdateSkillUsing` 2회(5단계 + 12단계) + 소모 패킷이다. **5단계의 `PcUpdateSkillUsing`조차 오지 않았다면 1~4단계에서 끝난 것**이다(정적 확인). 11339·11670 시도(실기 tx 2210.6 / 2213.4 / 2216.2 / 2218.9 / 2250.8)에는 어떤 즉시 rx도 없었다(로그 확인).

### 1.3 소유 확인 `0x005AD530`의 결함 조건 — 정적 확인(디스어셈블리 `0x005AD697`–`0x005AD789`)

```
for item in 현재 인벤토리(session+0xAE4, GetInventoryItem 결과 순서 = ORDER BY InventoryCellNo):
    for i < 1:
        if item.+0 == 요청IDX(lo, hi는 0과 비교)  -> break
        if item.+16 == 두번째키[i](=0, a3가 0을 가리킴) -> break      ; ItemIDX == 0 이면 여기서 멈춤
    else: continue                                                   ; 둘 다 아니면 다음 항목
    if 요청IDX != 0 and item.+0 != 요청IDX -> return false           ; 0x005AD789: 무응답의 원인
    레벨 범위 검사(실패 시 PcItemCannotUse{1|2}) ...
```

`item.+16`은 `GetInventoryItem` 결과 3열 `ItemIDX`다(DB 확인: 프로시저 본문 `SELECT InventoryItemIDX, InventoryCellNo, ItemIDX, ItemID, …`). 원본 데이터에서 `ItemIDX`는 0이 아니어야 하는 값이다(작업 DB 683행 중 373행이 `ItemIDX = InventoryItemIDX`, "다른 값"은 0행).

### 1.4 DB 근거 — 정의 행은 정상, 인벤토리 행이 원인

정의(GameDefinition, `RC_GetItemList` ⋈ `RC_GetSkillInstanceList`): 11339 = 종류 10, SkillID 1001, CharmType 1, 인스턴스(1001,1) 지속 3600 s, 값 150/2/10/0. 11670 = 1003, 1, (1003,1) 3600 s, 값 0/0/0/0. 12814·11561·12068·14889와 같은 구조 → 1~3단계 통과(정적 확인 + DB 확인).

인벤토리(GameDB00 `RC_GetInventoryItem`, `ItemIDX = 0` 행):

| 캐릭터 | 인벤토리 | 행 / 0 행 | 비고 |
| --- | --- | --- | --- |
| 12579 | 100001990(차고, GarageIDX) | 110 / 91 | 0 행은 칸 8(12814 9행, IDX 1273156–1273164)부터 시작. 11561 칸 11, 11339 칸 16(1273213–), 11670 칸 17, 20071 칸 18, 20072 칸 19 |
| 12579 | 100001991 / 36670 / 36674 | 88/88, 25/15, 3/3 | |
| 12585 | 100001992 | 79 / 79 | |
| 91, 10982, 11038, 11083, 11131 | 각 1~16행 | | 이전 시드 |
| 12669 | 100001994 | 26 / 0 | `s16charms.sql`이 `ItemIDX = InventoryItemIDX`로 넣음 → 모든 부적이 통과(12814·11561·12068·14889 실기 통과와 일치) |

12579에서는 칸 순서상 첫 0 행(칸 8의 12814 첫 행)만 소유 확인을 통과한다. 12814가 12579에서도 동작한 것, 11339·11670·11561이 무응답인 것 모두 이 규칙으로 설명된다(추론: 서버 메모리 순서 = DB 반환 순서, `0x00530F80`이 행 i → 칸 i로 적재 — contracts #66 "행 i → 64바이트 칸 i").

0 행의 출처: 1273137–1273433(12579·12585)은 테스트 장비 시드. 현행 `verify-20261125\set_item_test_spec.py` 121행은 삽입 뒤 `SET ItemIDX = InventoryItemIDX`를 하므로 그 이전 판이나 다른 시드가 넣은 것으로 보인다(추론). 프로시저 쪽: `RC_GetInventoryItem`에 INSERT하는 GameDB00 모듈은 모두 삽입 직후 `ItemIDX = InventoryItemIDX`로 갱신한다(DB 확인: BuyItem·AcceptGiftItem·RC627_GrantInventoryReward 등 22개; 갱신이 없는 18개 모듈에는 INSERT가 없음).

영향 범위: `0x005AD530`은 부적 말고도 이벤트 아이템, 복권(`PqLotteryItem`), 퀘스트 시작 아이템, 핸들러 200(`+24` 두 번째 키) 등 여러 사용 경로가 같이 쓴다(analysis-v2 `handlers-part1/2.md`). **12579·12585로 한 아이템 사용 실기 결과는 전부 이 결함에 오염됐을 수 있다**(추론).

### 1.5 메울 위치 (질문 1 수정안)

SQL(`sql-impl`, 서버 정지 중 설치):

1. 백업: `SELECT * INTO dbo.RC627_Bak_InvItemIDX0_20261126 FROM dbo.RC_GetInventoryItem WHERE ItemIDX = 0 OR ItemIDX IS NULL`(현재 310행).
2. 복구: `UPDATE dbo.RC_GetInventoryItem SET ItemIDX = InventoryItemIDX WHERE ItemIDX = 0 OR ItemIDX IS NULL`.
3. 재발 방지: `RC_GetInventoryItem`에 `AFTER INSERT` 트리거 `UPDATE T SET ItemIDX = T.InventoryItemIDX FROM dbo.RC_GetInventoryItem T JOIN inserted I ON I.InventoryItemIDX = T.InventoryItemIDX WHERE T.ItemIDX = 0 OR T.ItemIDX IS NULL`. 설치 전 확인: 이 표를 대상으로 `OUTPUT … `을 **INTO 없이** 쓰는 모듈이 없어야 한다(트리거가 있으면 SQL 오류 334). 현행 OUTPUT 사용처(AcceptGiftItem, AcceptGiftCashCar, ApplyItemTransform627, BuyCar, AcceptItemCar, RC627_InitializeEquippedPaint)는 모두 `OUTPUT … INTO @표`(DB 확인). 트리거를 피하려면 3을 생략하고 시드 스크립트 규칙(삽입 뒤 같은 갱신)만 지켜도 된다.
4. `GetInventoryItem`은 바꾸지 않는다. `COALESCE(NULLIF(ItemIDX,0), InventoryItemIDX)`로 덮으면 종류 30·`@ItemIDX`를 받는 프로시저가 `ItemIDX` 열로 행을 찾지 못하므로 2번 복구가 먼저다.

DLL: 필요 없음. (원본 서버의 소유 확인 규칙 자체는 원본 데이터에서 정상 동작한다.)

임의 값: 없음(원본 데이터 규칙 `ItemIDX = InventoryItemIDX`를 따름 — 작업 DB 다수 행 기준, 추론).

---

## 2. VIP 카드 20071/20072 (질문 2)

### 2.1 클라 사용 분기 — 정적 확인

| 단계 | 주소 | 조건 | 결과 |
| --- | --- | --- | --- |
| 더블클릭 디스패처 | CL `0x007F5525` | `switch(--def+22)`: 종류 10은 `case 9` → `LABEL_225`, 종류 30은 `case 30`(같은 코드) | 1547, 2142행 |
| 공통 | 같은 함수 | 인벤토리 없음 / `0x007F2636` 거짓 / **`def+60(SkillID) == 0`** / 차 상태 `0x0048522A(+349) == 4` → 송신 없이 return | 1551–1620행 |
| **VIP** | 같은 함수 1626–1648행 | SkillID 603 또는 604면 설정 키 `"VIPSystem"`(`0x004DE596`, 기본값 0)을 읽어 **false면 송신 없이 return**(메시지도 없음) | 관찰 "툴팁만"과 일치 |
| 중복 확인 | CL `0x00BA6E02` | 603/604: 603이나 604 중 하나라도 사용 중이면 확인창 `stPromptForceUseSameCharm`(`charmUse`) 뒤 송신. 그 밖: 같은 스킬 사용 중이면 `0x00584988`(2001–2005·2101·2200·2300·2400이 아니면 참) → 확인창, 아니면 채팅 메시지(`off_1088098`, `stAlreadyUsingSameItemType` 추론) | |
| 송신 | CL `0x00BA711B` | 10001–10010: 조용히 return. 2001–2005·2101: 미션 중이 아니면 `stOnlyMission`. 2200: CR 레이스 아니면 `stOnlyCrRace`. 2300·2400: 상태 4이거나 `0x004C1DFA`/`0x006F0FCE` 조건에서 return. 1006: 1002·1003·1005 사용 중도 PC방(`0x005AFADA`)도 아니면 `stNoEffectPoppingExpCharm`. 나머지 → `PqUseCharmItem` | |

전용 패킷·창: 없음. VIP 카드도 `PqUseCharmItem` 하나로 쓴다(정적 확인: 603/604 분기는 같은 `0x00BA6E02` 호출로 합류). 상점 쪽 VIP UI는 `CL 0x00C3C99C`(같은 키, 미확인).

현재 키 값: `GameDefinition.dbo.GetContentRelease`가 돌려주는 행은 `timeChange, hasLegendSystem, newUserLevelTable, newCarLevelTable, newCarSkill, newUserSkill, hasSkillCancel`뿐이다(DB 확인) → `VIPSystem` 없음 → 클라 기본값 false(analysis-v2 `settings\README.md` 0절: 서버 맵이 설정 맵을 통째로 교체).

KR 캐시상 사용 가능 여부: KR 캐시 `data04.obj_at_ItemDefCharm.csv`에서 20071 = (종류 10, SkillID 603, CharmType 1), 20072 = (10, 604, 1). DB와 일치. 원래 사용 불가 아이템이 아니다 — 스위치만 꺼져 있다(정적 확인).

### 2.2 서버 쪽 — 키를 켜면 생기는 문제

DB: 인스턴스 (603,1) = 지속 604800 s, 값 50/50/10/0; (604,1) = 604800 s, 200/200/15/0. 스킬 텍스트 603 "VIP Card(1Day)" `Buff_vip_1`, 604 "VIP Card(7Day)" `Buff_vip_2`(DB 확인).

| 문제 | 근거 | 상태 |
| --- | --- | --- |
| 첫 사용부터 `604800 × 1000 = 604,800,000 ms > 360,000,000` → **`PcItemCannotUse{8, 603|604}`** | GS `0x00657CF7` | 정적 확인 |
| 분류 `0x004A8EF0(603|604)` = 0(DLL `skill_class_unknown`이 int 3을 nop) → 이미 사용 중일 때 클라 확인창을 거쳐 다시 보내면 `{6}`, `PqUnuseSkill`도 결과 3(취소 불가) | GS `0x006578B0` 773행, `native627\src\gs\h_skillparam.cpp` | 정적 확인 |
| 효과: GS·RA에 603/604 참조 없음(`buff-effect-accuracy.md` 4.4). 클라가 RPM 값(인스턴스 값)만 적용 | 기존 문서 | 추론 |

### 2.3 메울 위치

SQL(`sql-impl`):
- `GetContentRelease`의 VALUES 목록에 `(N'VIPSystem', 7)` 추가(값 `'true'`). 부작용: 상점 VIP UI(`CL 0x00C3C99C`)가 열린다 — 보내는 요청은 미확인(analysis-v2 `settings\unresolved.md` U2).
- (임의, 선택) 603 인스턴스 `unknow3 = unknow4 = 86400`(이름 "1Day"·텍스트 "1일권"에 맞춤). 604는 7일을 유지한다.

DLL(`adapter-impl`, 작업 복사본 GS):
- **상한 조건 교체** `0x00657CF7`(`81 7D F0 00 2A 75 15` = `cmp dword [ebp-10h],15752A00h`, 다음 `0x00657CFE jbe 0x657E5F`): 스텁에서 `skill = word [ebp-20h]`(v238)이 603·604이면 상한 1,209,600,000 ms(14일, **임의**), 아니면 원래 360,000,000으로 비교. 상위 dword 검사(`0x00657CF5 jnz`)는 그대로.
- **분류**: `0x004A8EF0` 진입 훅 — 인자 603·604면 `al = 1` 반환(임의: "중첩 가능" 분류. 같은 카드 재사용 → 값이 같으므로 시간 합산, 1일 카드 사용 중 7일 카드는 다른 SkillID라 공존). 나머지는 원래 경로.

---

## 3. 지연·일괄 `PcUpdateSkillUsing` (질문 3)

### 3.1 서버가 보내는 시점 — 정적 확인

`PcUpdateSkillUsing`(GS 클래스 `0x004376E0`, 본문 = 사용 중 목록 48바이트 항목 + 서버 틱)은 `0x00656930`만 만든다. 호출자: `PqUseCharmItem`(2회), `PqUseSkill`류 `0x00654E10`, `PqUnuseSkill` 경로, 입장 `0x0055B3A0`, `0x00551930`, `0x0058E2A0`(치트·기타), **세션 타이머 10000 처리기 `0x00566870`(`case 0x2710: sub_656930(0,0)`)**.

`0x00656930`은 목록이 비어 있지 않으면 매번 `sub_7657F0(10000, min(남은시간 최솟값, 300000) + 1000, 1)`로 타이머를 **새로 등록**한다(호출 지점 `0x00656FE7`). 등록 함수 `0x007684D0`은 같은 이벤트의 기존 타이머를 찾거나 지우지 않는다(노드를 세션 목록에 push만). 그래서:
- 호출 N번 → 타이머 N개. 각 타이머는 같은 "가장 빨리 끝나는 스킬의 만료 + 1 s" 근처로 수렴한다.
- 타이머가 터지면 `0x00656930`이 다시 불려 타이머를 하나씩 다시 등록 → 개수가 줄지 않고 다른 호출이 있을 때마다 늘어난다.

### 3.2 실기 로그 대조 — 로그 확인

| 수신 시각 | 건수 | 서버 틱(`+32`) | 목록 내용 | 해석 |
| --- | --- | --- | --- | --- |
| 2185.38 | 13 | 전부 `0x07499EDA` | 2항목 | 같은 ms에 서버가 만든 13개 = 쌓인 타이머의 동시 만료 |
| 2226.61–62 | 13 | 전부 `0x074A3FEB` | 1항목(스킬 510, 300 s) | 다른 스킬 1개가 만료된 순간 |
| 2267.85 | 14 | `0x074AE0FA`–`FB` | 1항목(501) | 510의 시작 틱 `0x07464932` + 300,000 ≈ `0x074ADD12` + 1 s 직후 = 510 만료 |

그 사이 클라 주 루프는 0.3 s 간격 이벤트와 다른 rx(`PrPartyRoomList`, `PcTimeSync_GS`)를 계속 처리했다 → 클라 정지가 아니다. 일괄분 어디에도 1001·1002·1003 항목이 없다 → **부적 응답의 지연 도착이 아니다**. "11561 한 번 무응답"은 2절이 아니라 1절(12579 `ItemIDX = 0`)의 결과다.

### 3.3 판정과 수정

- 판정: 580 원본 동작(서버 설계 결함). 기능 영향 없음, 비용은 일괄마다 `SetSkillUsingRemainTick`(`0x0053CD00`)이 (타이머 수 × 사용 중 스킬 수)번 DB 호출되는 것. 하니스는 일괄 `PcUpdateSkillUsing`을 부적 응답으로 세지 말 것(하니스 해석 문제).
- 수정(선택, DLL, 우선순위 낮음): `0x00656FE7 call 0x007657F0`을 스텁으로 바꿔, 세션별 "대기 중인 10000 타이머의 만료 틱"을 기억하고 **이미 대기 중인 타이머의 만료가 새 만료보다 이르거나 같으면 등록을 건너뛴다**. 기록은 `0x00566870`의 `case 0x2710` 진입 때 `now ≥ 기록`이면 지운다. 세션 해제 때도 지운다. 스텁은 `ecx = [ebp-314h]`(세션), 스택 인자 3개(10000, 지연, 1)를 원래 함수에 그대로 넘긴다.

---

## 4. 부적 전수 표 (질문 4)

`PqUseCharmItem` 대상 = 종류 10·30 정의 150개(DB = KR 캐시, 차이는 19534 하나). 응답 공통: 성공 = `PcUpdateSkillUsing`(사용 전 목록) → [교체면 `PcUnsetSkill`] → [2001–2005면 `PcUpdateSkillExecuting`] → `PcUpdateSkillUsing`(새 항목: SkillID, Param0 = 인스턴스 값1, 지속 = 인스턴스 지속) → 소모(`PcRemoveInvenItem`). `SkillUsingInfo` 행: SkillID, AffectTime = 지속, Param0 = 값1. 툴팁 제목 = `RC627_SkillText.Name`, 아이콘 = `Icon`(DB 확인), 본문 문구는 실기 4종(1002·1004·1005·1006)에서 "제목 / 효과 Param0% / 오른클릭시 취소 가능 / 남은시간"(`native-stage16-live.md` C절) — 나머지 스킬의 본문 형식은 미확인.

| SkillID | 아이템(CharmType) | Param0 / 지속 | 툴팁 제목·아이콘 | 클라 사전 조건 | 기대 응답 | 비고 |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 11544, 11566, 11568, 13224, 13225, 19919(0); 11671, 11673, 11674, 11708(1) | – | – | **송신 없음** | 없음 | 클라 사양(KR 캐시 원본 SkillID 0) |
| 603 | 20071(1) | 50 / 604800 s | VIP Card(1Day) `Buff_vip_1` | `VIPSystem` true 필요 | 지금: 송신 없음. 키만 켜면 `PcItemCannotUse{8,603}`. 2.3 적용 뒤 성공 | |
| 604 | 20072(1) | 200 / 604800 s | VIP Card(7Day) `Buff_vip_2` | 같음 | 같음(`{8,604}`) | |
| 1001 | 11339, 14186, 18548, 19534(1) | 150 / 3600 | 보석부적 `buff_icon_jewel` | – | 성공 | 19534는 임의 연결(4.2) |
| 1002 | 11561, 12099, 14183, 18549(1); 11543, 14314, 15351, 18546(2); 13939(3); 19790, 19791(4) | 150 / 200 / 200(10800 s) / 250 | 차경험치부적 `buff_icon_carexpup` | – | 성공. 낮은 등급을 쓴 상태에서 높은 등급 → 교체, 반대 → `{7}` | 실기 11561 통과 |
| 1003 | 11670, 14051(1) | 0 / 3600 | [구]PC방부적 `buff_icon_pcbang` | – | 성공 + CS로 PC방 스킬 통지(`0x0051F680`) | |
| 1004 | 12068, 18524(1) | 200 / 3600 | 레인 2배 부적 `buff_icon_rainup` | – | 성공 | 실기 통과 |
| 1005 | 12814, 14185, 18547(1); 12070, 16060(2); 13940(3, 10800 s); 13674, 18528(4); 18663(5); 20175(6) | 150/200/150/120/130/250 | 유저경험치부적 `buff_icon_userup` | – | 성공 | 실기 12814 통과 |
| 1006 | 14889, 18527(1); 14890, 19758(2) | 110 / 130 | 뻥튀기 부적 `buff_icon_up` | 1002·1003·1005 중 하나 사용 중 또는 PC방 | 조건 불만족: 송신 없이 `stNoEffectPoppingExpCharm` | 실기 14889 통과 |
| 1101 / 1102 / 1103 | 12266 / 12267 / 12268(1) | 50 / 3600 | RP 맑은 정신 / RP 고도의 집중력 / 부스터 보호제 | – | 성공 | |
| 1203 / 1205 | 11567 / 11672(1) | 0, 25 / 3600 | 룩센왁스 / 타이어보호제 | – | 성공 | |
| 1206 / 1207 / 1208 / 1209 | 12770·20172 / 12771·20171 / 12772·14187·14626·20174 / 12773·20173 | 150·250 / 150·250 / 10·20 / 100·200, 3600 | Power Plus / Max Plus / Nano Wax / Mag Booster | – | 성공 | |
| 1210 | 13071–13078, 14322–14324, 18526(1–8), 15181(9), 19330(10) | 50…400, 150, 50 / 600 | 터빈 기폭제 `buff_icon_rpmup_red` | – | 성공. 15181·19330은 `unknow6`(2,300,000 / 100,000) ≠ 0 → 11a 경로: `PcItemUseBonus_Rain` + 채팅 `stReceivedBonusRain` | `unknow6` = 정의 +64는 추론 |
| 1211 | 13079–13086, 14319–14321, 18525(1–8), 15182(9), 18270(10), 19309(11) | 50…400, 150–300 / 600 | 제트 기폭제 `buff_icon_rpmup_max` | – | 성공. 15182·18270·19309는 11a 경로(4,250,000 / 7,000,000 / 9,460,000) | 같음 |
| 1212 | 12813(1) | 80 / 3600 | 부스터 프로텍터 | – | 성공 | |
| 1301 / 1302 | 11733 / 11858(1) | 50 / 150, 3600 | 농심부적 / 육개장부적 | – | 성공 | |
| 1303 | 11941, 11952–11955, 16664, 13221–13223, 13226–13228, 13262, 13381, 16816–16820, 17942(1–19) | 값 = 변신 차량 ID, 600/3600 | 차변신 `buff_icon_transform` | – | 성공, 재사용은 항상 교체 | |
| 2001–2005 | 12640, 12641, 12805, 12806, 12807·18530(1) | 400…1000 / 60 | E급 만족도 … `buff_icon_mgauge_*` | 미션 중(`stOnlyMission`) | 성공 + `PcUpdateSkillExecuting`. 사용 중 재사용은 채팅 거절(클라) | |
| 2101 | 13800–13804, 18529(1–5) | 6…14 / 60 | 만족도 향수 | 미션 중 | 성공 | |
| 2200 | 14526(1) | 50 / 15 | 업다운 캡슐 `buff_icon_SP` | CR 레이스 중(`stOnlyCrRace`) | 성공 | |
| 2300 | 15522–15525(1–4) | 1…4 / 180 | 니트로 `buff_icon_redfire` | 레이스 조건(추론) | 성공 | |
| 2400(종류 30) | 15526(1) | 905 / 600 | 파티 부스터 `buff_icon_blackboxred` | 레이스 조건(추론) | 종류 30: 아이템 유지·내구도 감소, `ItemIDX` 0이면 `{3}` | |
| 10001–10010 | 12488–12497(1) | 60 / 3600 | [사용불가] 축복 | **송신 없음**(`0x00BA711B` 첫 검사) | 없음 | 클라 사양 |
| 20001–20010 | 18974–18983(1) | 60 / 3600 | 고도의 집중력 등 | – | 성공 | |

시험 전제: 시험 캐릭터의 해당 아이템 행이 `ItemIDX <> 0`이어야 한다(1.5 적용 전에는 12669만 유효).

### 4.2 19534와 정의 동기화 스크립트 — 정적 확인

- KR 캐시 원본: 19534 = `ItemDefCharm`, w60(SkillID) 0, w62(CharmType) 0, b52(Bonding) 1, 이름 "보석 부적", 설명 "귀속"(`analysis-v2\20-client627\data-cache\cache-rows\data04.obj_at_ItemDefCharm.csv` 212행). 원본 627 KR에서는 사용 불가 아이템이었다.
- 현재 DB: SkillID 1001, CharmType 1(임의 연결). 서버가 캐시 04를 DB에서 만들므로 클라도 1001로 보고 송신한다(추론).
- `kr-definition-sync627-items.sql` 2단계: `ItemDefCharm` 클래스는 w60/w62를 싣고 있어 `#KrItem.SkillID = 0`(NULL 아님) → 61–80행 비교에서 차이로 잡히고 104–117행 `SkillID = ISNULL(K.SkillID, S.SkillID)`로 **0/0으로 되돌린다**.
- 수정안(`sql-impl`): GameDefinition에 `dbo.RC627_ItemDefOverride(id int PRIMARY KEY, SkillID smallint NULL, CharmType smallint NULL, Reason nvarchar(200))`를 만들고 `(19534, 1001, 1, N'임의: 귀속 보석 부적을 1001 lv1로 연결 2026-11-25')`을 넣는다. 동기화 SQL 2단계의 `#ItemChanged` 계산과 UPDATE에서 `SkillID`/`CharmType`은 `COALESCE(O.SkillID, K.SkillID)`, `COALESCE(O.CharmType, K.CharmType)`(O = 이 표 LEFT JOIN)를 쓰게 고친다. 같은 방식으로 이후의 임의 정의 변경도 이 표에 모은다.
- SkillID 0인 나머지 10종: 원본 사양대로 두는 것을 권한다(이름이 "(사용불가)", "사용안함", "새아이템", 명절 음식). 살리려면 같은 표에 임의 SkillID를 넣으면 되지만 근거 문구가 없다.

---

## 5. 검증 방법 (verifier)

1. (a) 1.5 설치 후 12579 재접속: 11339 → tx `PqUseCharmItem` 직후 rx `PcUpdateSkillUsing` 2건(두 번째에 SkillID 1001, Param0 150), `PcRemoveInvenItem`; `SkillUsingInfo`에 (12579, 1001, 3600, 150) 행; 버프 칸 `buff_icon_jewel`. 11670도 같은 방식(1003, Param0 0). 설치 전 대조: `SELECT COUNT(*) FROM RC_GetInventoryItem WHERE ItemIDX=0` = 310 → 0.
2. (b) `VIPSystem` 추가만 한 상태: 20071 더블클릭 → tx `PqUseCharmItem`, rx `PcItemCannotUse`(+20 = 8, +24 = 603). 2.3 DLL 적용 뒤: `PcUpdateSkillUsing`에 603, `SkillUsingInfo` AffectTime 604800(또는 임의 86400), 버프 칸 `Buff_vip_1`. 다시 더블클릭 → 확인창 `stPromptForceUseSameCharm` → 확인 → 남은 시간 합산.
3. (c) 부적 사용 시 rx 응답은 tx 직후(같은 초)인지, 일괄 도착분의 서버 틱이 한 값인지 기록. 3.3 DLL을 넣으면 같은 만료 순간의 `PcUpdateSkillUsing`은 1건이어야 한다.
4. (d) 4절 표를 12669(또는 1.5 적용 후 12579)로 전수 실행. SkillID 0·10001–10010 아이템은 tx가 없어야 정상.

## 6. 남은 불확실성 (영향 큰 순)

1. 서버 메모리의 인벤토리 순서가 DB 반환 순서와 같다는 것(추론). 다르더라도 1.5 복구로 조건 자체가 사라지므로 수정안은 유효하다. 실기: 복구 전 12579에서 칸 8의 다른 12814 행 IDX를 보내면 무응답인지.
2. `VIPSystem`을 켰을 때 상점 UI가 보내는 요청(미확인, U2). 실기: 키를 켠 뒤 상점 열기 + GS 로그 `decode packet failed`.
3. `def+64 = unknow6`(11a 경로 대상 아이템)은 이름("…상자")과 값 크기로 한 추론. 실기: 15181 사용 시 `PcItemUseBonus_Rain` 수신 여부.
4. 603/604의 실제 효과(RPM)가 클라에서만 적용되는지와 툴팁 본문(미확인).
5. 2300·2400의 클라 사전 조건(`0x004C1DFA`, `0x006F0FCE`)의 의미(추론: 레이스 상태).
