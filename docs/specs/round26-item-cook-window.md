# 26차 N4: "아이템 변환" 창(GeItemCookDlg)이 항상 "변환 완료/받기"로 열리는 결함 — 원인과 수정 명세

작성 2026-11-26, re-analyst. 서버·실기 미사용(정적 분석과 DB 읽기만). 표기: `정적 확인`(의사코드에서 직접 읽음) / `DB 확인`(작업 DB 조회 결과) / `추론` / `미확인` / `임의`(원본 규칙을 알 수 없어 정한 값).

## 0. 기존 문서·메모와 다른 점 (먼저 읽을 것)

| # | 기존 주장 | 이 명세의 결론 | 더 강한 근거 |
| --- | --- | --- | --- |
| D1 | `s26-notes\bind-window.md`: "118E8E0에 **셀<3** 아이템이 하나라도 있으면 state 2" | 결과 인벤토리의 **아이템 벡터가 비어 있지 않으면(셀 번호 무관)** state 2. 셀<3 조건은 결과칸 **아이콘 표시**에만 쓰인다. 그래서 12579(셀 0~2를 비운 뒤 셀 3~29에 81개 남음)도 아이콘 없이 state 2였다 | `0x00815652`: 표시 루프는 `v64<3`일 때만 칸에 그리고, 상태 분기는 `if ((v75[1]-*v75)>>6 != 0) → sub_8110FA(2)` (항목 수만 봄). 정적 확인 |
| D2 | `bind-window.md`: "118E8E0에 어떤 InventoryType이 가는지 미확인" | **PrSelectCharacter 본문 @28 객체 = 580 세션 holder[5](+0xAF4) = GetCarInventoryList의 InventoryType 3 행**. 클라는 종류 바이트를 검사하지 않고 그대로 결과 인벤토리로 쓴다 | 627 `0x00D0A87A`→`0x0059F080`→`0x0059E946`(mgr `0x118E768`의 [94] = `0x118E8E0`), 580 `0x0055B3A0`(+28 ← `session[701]`), `0x00532240`(type 3 → holder[5]). 정적 확인 |
| D3 | `native-stage26-live.md` 13행: 아이콘 3개 = "창고1(인벤토리 종류 10) 칸 0~2" | 그 아이템들은 **종류 3 컨테이너**(12585: IDX 100001993, `RC627_CharacterWarehouse`)에 있다. 12585의 종류 10(43909)은 비어 있다. 작업 DB가 종류 3을 "창고(warehouse)"로 이름 붙여 썼기 때문에 생긴 혼동 | DB 확인(§3) |
| D4 | `bind-window.md`: "PqConversionItem 송신 후 state=1" | 순서가 반대다: 변환 클릭 → 패킷을 창의 대기 슬롯(this+656)에 보관하고 **state 1(연출)** → **1.5초(0x5DC ms) 뒤** 송신 | `0x00811BA8`(sub_CA3108로 보관, `sub_8110FA(1)`), `0x008111FE`(state==1 && 경과>0x5DC && this[164]≠0 → `sub_53F41D(NetMgr, pkt)`). 정적 확인 |
| D5 | 작업 DB 주석(`warehouse-fix627.sql`, `GetCarInventoryList`): "type 3 = warehouse" | 580/627 모두 종류 3은 **변환·요리 결과(보상) 수령 전용 컨테이너**다. 창고는 종류 10~15 | 580 `PqCookItem 0x005F19B0`(보상 컨테이너가 비어 있어야 함, 1106), `PqConversionItem 0x005EF650/0x005EFE80`(실패 보상 → session+0xAF4), `PqDrawStorageItem 0x00561BB0`(창고 = +2808(종류 10)/+2828(종류 15)), `0x00535D70`(종류 3은 "꺼내기만" 가능한 등급 5), 627 클라 `0x118E8E0` 사용처가 GeItemCookDlg뿐. 정적 확인 |

## 1. 결론

580 서버와 627 클라이언트는 이 기능에서 패킷·처리기 차이가 없다(직렬화 3면 동일, `40-versions\serializer-changes.csv` same). 결함은 **DB**에 있다: 작업 DB가 종류 3 컨테이너(`RC627_CharacterWarehouse.InventoryIDX`)를 30칸짜리 일반 창고처럼 써서 시험 캐릭터 둘(12585·12579)의 그 컨테이너에 81개씩 아이템이 들어 있고, 서버는 이것을 그대로 PrSelectCharacter @28로 보내 클라가 "받기 대기"(state 2)로 판단한다. **SQL만으로 고친다**(종류 3 용량 3칸, 그 안의 아이템을 창고(종류 10~15)로 옮김). GS DLL 패치는 필요 없다.

627에서 변환이 "시간이 걸리는 작업(대기→완료→받기)"으로 바뀐 것은 **아니다**: state 1은 1.5초 클라 연출이고, 결과는 서버 응답(PcUpdateInventory)으로 즉시 결과 인벤토리에 들어온다(정적 확인 D4, §2.3).

## 2. 627 클라이언트 동작 (정적 확인 위주)

### 2.1 인벤토리 관리자와 종류 번호

관리자 객체 = `word_118E768`(`0x0059F080`의 this, `0x00D0A87A`가 넘김). dword 인덱스로 본 필드와 전역 별칭:

| 관리자 필드 | 전역 | 채우는 곳(PrSelectCharacter 본문) | 서버(580) 출처 | 종류 | 627 용도 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| [93] | `0x118E8DC` | @24 → `0x0059E8E8` | session+0xAE4 (holder[1]) | 2 | 현재 물품창(차고). 재료·받기 목적지 | 정적 확인 |
| [94] | `0x118E8E0` | @28 → `0x0059E946` | session+0xAF4 (holder[5]) | 3 | **아이템 변환 결과(수령) 인벤토리**. GeItemCookDlg만 참조(`0x0080E0EE`, `0x00810C56`, `0x00815652`) | 정적 확인 |
| [95..100] | `0x118E8E4[0..5]` | @32+4i 선택 슬롯 → `0x0059EA60`(원소 +20 종류 == i+10일 때만) | session+0xAF8..+0xB0C (holder[6..11]) | 10..15 | 창고 1~5, [5]=종류 15(PC방, `0x00BAB645` "StorageWindowPos%d") | 정적 확인 |
| [104] | — | @56 → `0x0059E78D(…,1)` | SecCarInfo(기존 문서) | — | 현재 차 정보 | 추론(Protocol.md 73행) |
| [105] | `0x118E90C` | @60 → `0x0059E9A4` | 현재 차 인벤토리 | 1(장착) | 장착 | 추론 |
| [106] | `0x118E910` | @64 → `0x0059EA02` | 현재 차 인벤토리 | 2(트렁크) | 트렁크 | 추론 |

- 이후 갱신은 `PcUpdateInventory`(처리기 `0x005A1A97`): 받은 Inventory의 +16(CarInventoryIDX)이 [93]/[94]/[105]/[106] 중 하나와 같으면 그 객체에 복사(`0x00487660`: +16 IDX, +20 종류 u8, +21 크기 u8, +24 원소 벡터(64바이트), +36), 아니면 +20 종류가 10..15면 [95+i]. 정적 확인. → 종류 3 컨테이너의 PcUpdateInventory는 IDX가 [94]와 같아 결과 인벤토리를 갱신한다.
- 클라는 @28 객체의 종류 바이트를 검사하지 않는다(`0x0059E946`은 무조건 [94]에 복사). 정적 확인.
- Inventory 원소(64바이트): +0 u64 CarInventoryItemIDX, +8 u8 셀, +16 u64 ItemIDX, +24 u32 ItemID (`0x00815652`의 비교·`0x00811BA8`의 송신 필드로 읽음). 오프셋 정적 확인, 이름은 580 계약과의 대응으로 추론.

### 2.2 창 상태 결정 (`0x00815652`, 창이 [94]·[93]을 구독하는 순간과 그 뒤 모든 갱신 때 호출)

- 구독 함수 `0x00487951`이 등록 직후 콜백을 한 번 부른다 → 창이 열릴 때 바로 상태가 정해진다. 정적 확인.
- 순서(정적 확인):
  1. 결과칸 3개를 비우고, [94] 원소 중 셀 < 3인 것만 결과칸 셀 위치에 그린다.
  2. **[94] 원소 수 ≠ 0** → 재료칸 3개 숨김·비움, +596/+660(쿡·변환 준비 플래그) 0, `button_make` 숨김, `button_get` 표시, `state = 2`("stItemBindDone" = "아이템 변환이 완료되었습니다").
  3. 원소 수 == 0: state가 1·2이면 재료 리셋(`0x008128D2`) 후 state 0. state 0이면 재료칸의 각 아이템이 [93](물품창)에 같은 IDX·셀·ItemID·ItemIDX로 아직 있는지 확인, 하나라도 없으면 리셋 후 state 0.
- state 2에서는 재료 추가 함수 `0x00812B00`이 즉시 0 반환(this[139]≠0) → 드래그·더블클릭 무반응. 정적 확인(`bind-window.md`와 같음).

관찰과의 대응: 12585 종류 3(100001993) 81개, 셀 0/1/2 = 12814×9 / 12070×4 / 20175×2 → 아이콘 3개 + state 2. 12579 종류 3(100001991) 81개, 셀 3~29만 → 아이콘 없음 + state 2. 둘 다 DB 확인, 관찰 완전 설명.

### 2.3 정상 흐름 (627 클라 기준)

| 단계 | 클라 동작 | 패킷 | 근거 | 상태 |
| --- | --- | --- | --- | --- |
| 열기 | 우부 메뉴 "아이템 변환" → GeItemCookDlg 생성 `0x0080E0EE`, 결과칸 3개의 소속 = [94]+16, 칸 번호 0..2 | 없음 | `0x0080E0EE` | 정적 확인 |
| 재료 | 물품창([93] 소속) 아이템 드래그/더블클릭 → `0x00812B00`. 캐시12 종류1 레시피 일치 → +596=1(요리), 변환 쌍 규칙 `0x0048C9D9` 0/10 → +660=1(변환) | 없음 | `bind-window.md` 재료 절 | 정적 확인 |
| 변환 클릭 | `button_make` → `0x00811BA8`: 패킷 객체를 만들어 this+656에 보관, state 1 | 없음(대기) | D4 | 정적 확인 |
| 송신 | state 1에서 1500ms 경과 → NetMgr 송신 | PqCookItem 또는 PqConversionItem | `0x008111FE` | 정적 확인 |
| 서버 처리 | 요리: 보상 → 종류 3 셀 0..2, `PcUpdateMoney`, `PcUpdateInventory`(종류 3), `PcUpdateInventory`(재료 컨테이너), `PrCookItem`. 변환 성공: `PcUpdateInventory`(원 컨테이너), `PrConversionItem{0}`. 변환 실패: 실패 보상(12903 또는 14625, 5~9개 등) → 종류 3, `PcUpdateInventory`(원), `PcUpdateInventory`(종류 3), `PrConversionItem{1}` | 서버→클라 | 580 handlers-part2 행 158/160 | 정적 확인(580) |
| 완료 | PcUpdateInventory(종류 3)로 [94]에 항목 → state 2, 결과 아이콘, `button_get`. 변환 성공처럼 [94]가 비어 있으면 [93] 갱신 콜백에서 state 1→0 리셋 | — | `0x00815652` | 정적 확인 |
| 응답 표시 | ScInventory 디스패처 `0x00ABAA22`: PrConversionItem(+20 u32) 0 → `stConversionItemSuccess`, 그 밖 → `stConversionItemFailedLowRatio`/`stConversionItemFailed`(값별 매핑은 분기 일부 미독), 끝에 GeItemCookDlg(+512) 갱신 호출. PrCookItem → 효과음만 | — | `0x00ABAA22` 1224~1360행 | 정적 확인(1/2 매핑은 미확인) |
| 받기 | `button_get` → 결과칸 i마다 [93]에서 빈 칸/겹칠 칸을 찾아 PqMoveInventoryItem(src=[94] IDX, cell i → dst=[93] IDX). 못 찾으면 `stNoInventorySlot` | PqMoveInventoryItem | `0x00811BA8` 앞부분 | 정적 확인 |
| 수령 완료 | 서버 `PcUpdateInventory`(종류 3, 비게 됨) → state 0 | — | `0x00815652` | 정적 확인 |

### 2.4 패킷 레이아웃 (580 GS read ↔ 627 클라 송신, 모두 opcode 동일)

PqCookItem `0x14A203DC` (GS 처리기 `0x005F19B0`, read `0x00448920`; 클라 송신 `0x00811BA8` +596 경로)

| 오프셋 | 필드 | 타입·폭 | 조건 | 580 | 627 클라가 넣는 값 | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| +20 | SrcCarInventoryIDX | u32 | — | session+0xAE4와 같아야 함(아니면 강제 로그아웃 1164) | 재료칸1 아이템 +528(소속 인벤토리 = [93]) | `0x00811BA8` `v151[5]` | 정적 확인 |
| +24 | 재료 그룹 | vector(u32 개수 + 32B 원소) | 재료칸 k=0..2, ItemID(+536)≠0인 동안 | 그룹 0개 → 1099 | 원소: u32 ItemID(+536), u8 셀(+532), vector<u64> 원소 +0(CarInventoryItemIDX), vector<u64> 원소 +16(ItemIDX) — 칸의 겹친 수만큼 | `0x00811BA8` k 루프 | 정적 확인(둘째 벡터의 580 용도는 미독) |
| +40 | InheritItemIDX | u64 | 레시피 출력 1개 && 재료칸1 수량 == 레시피 수량 && 두 정의 +20==1, +22 같음일 때만, 아니면 0 | ≠0이면 첫 보상이 이 아이템의 옵션·내구도 상속 | 재료칸1 첫 원소 +16/+20 | `0x00811BA8` `v151[10..11]` | 정적 확인 |

PqConversionItem `0x36080676` (GS `0x005F0830`)

| 오프셋 | 필드 | 타입·폭 | 580 | 627 | 상태 |
| --- | --- | --- | --- | --- | --- |
| +20 | CarInventoryIDX | u32 | 두 아이템이 든 컨테이너 | 재료칸1 +528 | 정적 확인 |
| +24 | ItemIDX A | u64 | 컨테이너 원소 +16으로 검색 | 재료칸1 원소 +16 (B가 외형 집합 `0x0048E7AD`이면 A/B 교환) | 정적 확인 |
| +32 | ItemIDX B | u64 | 같음 | 재료칸2 원소 +16 | 정적 확인 |

응답 PrConversionItem `0x36170677`: +20 u32 결과 0 성공 / 1 실패(실패 보상 지급) / 2 잘못된 요청. PrCookItem `0x14AB03DD`: 본문 없음(성공 때만). 정적 확인(580), 클라 수신 정적 확인.

PqMoveInventoryItem `0x4B8707B5` (GS `0x0055EC20`, 레이아웃은 `analysis-v2\10-server580\GameServer\handler-details\handlers-part1.md` 행 69): +20 vector<u64> 일련번호, +32 u32 from, +36 u8 fromSlot, +40 u32 ItemID, +44 vector<u8>, +56 u32 to, +60 u8 toSlot, +64 u32 대상 ItemID, +68 u8, +72 u32 토큰. 응답 PrMoveInventoryItem. 정적 확인.
- 종류 3 → 종류 2 이동 허용 여부: 사전 검사 `0x00535D70`에서 from == holder[5]이면 등급 5, to == holder[1](종류 2)이면 등급 2이고 `case 2: v20 ∈ {1,2,5}` → 허용. **종류 3을 목적지로 하는 이동은 거부**된다(원본 코드가 to 쪽에서도 v20에 5를 넣어 v14=0 → 0 반환). 정적 확인. 즉 580 원본도 종류 3을 "꺼내기 전용"으로 다룬다.

소켓 관련(이 창 밖, 참고): PqRemoveJewelItem `0x3BA906B5`(GS `0x005F0D30`) / 627 전용 PqRemoveRuneItem `0x354D0658`(580 처리기 없음 → `rc627gs.dll` h_rune.cpp가 이미 별칭 등록) / 응답 627 PrResetSocket `0x2367052E`(580 PrRemoveJewelItem `0x3BB906B6` → DLL remove_jewel 선택자가 이미 교체, F01). GeRemoveJewelDlg 조작은 `bind-window.md` 참조. 이 결함과 무관. 정적 확인(DLL 반영은 README 기재, 실기 미확인).

580에 처리기가 없는 627 패킷: 이 창(GeItemCookDlg)의 송신은 PqCookItem·PqConversionItem·PqMoveInventoryItem 셋뿐이고 모두 580에 있다. 소켓 쪽 PqRemoveRuneItem만 없음(이미 DLL로 처리). 정적 확인.

## 3. DB 상태 (작업 DB `RC627H231127`, 읽기만)

- `RC_CarInventoryList`(InventoryItemIDX bigint, CharacterID int, CarIDX bigint, InventoryType int) 종류 분포: 1=13,903 / 2=2,506 / 4=1 / 10=2,568 / 13=1 / 15=2. **종류 3 행은 이 표에 없고** `GetCarInventoryList`가 `RC627_CharacterWarehouse`(2,568행)에서 종류 3으로 만들어 낸다. DB 확인.
- 590 원본 복원 DB(`RC590Pristine`): `RC_CarInventoryList`에 종류 1(13,878)·2(2,488)만. 종류 3·10 행 없음(원래 운영 DB도 재구성본이라 근거로 약함). DB 확인.

| 캐릭터 | 종류 2 (GarageIDX) | 종류 3 (`RC627_CharacterWarehouse`) | 종류 10 | 그 밖 |
| --- | --- | --- | --- | --- |
| 12585 | 100001992 (36개, 셀 0~24) | **100001993: 81개, 24개 셀, 셀 0~29** | 43909: 0개 | 차 34085·36485 종류 1/2 |
| 12579 | 100001990 (70개) | **100001991: 81개, 27개 셀, 셀 3~29** | 43908: 2개(셀 0,1) | 종류 13 41334(0개), 15 43972(0개), 4 41339(CarIDX NULL, 용도 미확인) |

- 종류 3 컨테이너에 아이템이 있는 캐릭터는 **이 둘뿐**(162개). 나머지 2,566명은 비어 있음. DB 확인. 아이템의 출처는 시험 준비 시드로 추론(`s26setup2.py`가 100001991을 "창고"로 불러 옮김).
- 용량: `RC627_InventoryCapacity`가 종류 3에 `RC_CharacterInfo.InventorySize`(30)를 준다 → `GetInventoryItem`이 셀 0~29를 모두 보낸다. DB 확인.
- 캐릭터 생성(`GlobalAccount.AddCharacter`)과 `GetCarInventoryList` 지연 생성이 종류 3 행을 만든다. 580 서버는 종류 3 행이 없으면 PrSelectCharacter 조립에서 강제 로그아웃(ClientTcpCommunicator.cpp 2660, `0x0055B3A0`의 `v321[6]&&v321[7]` 검사) → 행 자체는 유지해야 한다. 정적 확인 + 기존 SQL 주석.

## 4. DB 계약 (변경 대상과 연관)

### 4.1 GetCarInventoryList (서버 래퍼 `DbSpGetCarInventoryList`, 생성자 GS `0x00542980`, 실행 `0x00532240`·`0x00534590`)
- 인자: `@CharacterID int, @CarIDX int, @Result tinyint OUTPUT`. RETURN 안 읽음. `@Result≠0` 또는 0행 → 실패.
- 결과셋 열: 1 int CarInventoryIDX(읽음), 2 tinyint InventoryType(읽음: 2→holder[1], 3→holder[5], 10..15→holder[유형-4], ≥16 __debugbreak), 3 tinyint(버림), 4 tinyint(버림). 정적 확인(contracts-part1 #68).
- 변경: 종류 3 행의 3번째 열(Capacity) 3으로(서버는 버리지만 일관성). 행·열 순서 그대로.

### 4.2 RC627_InventoryCapacity (작업 DB 내부 함수, `GetInventoryItem`·`MoveCarInventoryItem`·`RC627_GrantInventoryReward` 등이 사용)
- 변경: Pri 2(종류 3) 분기의 Capacity = **3**. `임의`(원본 값 미확인. 근거: 클라 결과칸 3개·580 요리 보상 셀 0..2·변환 실패 보상 셀 0).
- 효과: `GetInventoryItem`(서버 `0x00530F80`)이 종류 3의 셀 0..2만 보내고, `@MaxInventorySize`=3. `MoveCarInventoryItem`의 셀 범위 검사(셀 < 3)는 받기(from 셀 0..2)와 맞다. `RC627_GrantInventoryReward`(변환 실패 보상)는 셀 0..2에 겹쳐 넣고 남는 것은 버린다(기존 규칙).

### 4.3 SetItemTransform → ApplyItemTransform627 (PqCookItem, `@RwdCarInventoryIDX` = session+0xAF4)
- 현재 `@DestinationSize`는 목적지가 종류 3이면 `@GarageSize`(30). 보상 셀은 서버가 0/1/2로 정하므로 동작상 문제 없음. 일관성을 위해 종류 3이면 3으로(선택, `임의`).
- 580은 `@Result`를 읽지 않고 exec 성공 && RETURN 0으로 판정. 현재 정의가 `RETURN @Result` — 유지. 정적 확인(contracts-part3 258, handlers-part2 행 160).

### 4.4 SetItemConversion (PqConversionItem)
- `@FailRewardInventoryIDX` = 실패 때만 session+0xAF4(종류 3), 성공 때 0. 현재 정의는 `RC627_GrantInventoryReward`로 지급(셀 지정 무시). 변경 없음. 실패 보상 ItemID 12903·14625는 `GameDefinition.RC_GetItemList`에 있음. DB 확인.

## 5. 메울 위치

### 5.1 SQL (sql-impl) — 필수

설치 파일 제안: `WORK\round26-cook-container627.sql` + 설치기(기존 `install-*-fix627.py` 패턴: 백업 → 한 트랜잭션 → 재실행 시 변경 0). 서버가 내려가 있을 때만 설치.

| # | 대상 | 내용 | 상태 |
| --- | --- | --- | --- |
| S1 | `dbo.RC627_InventoryCapacity` | 종류 3(Pri 2) Capacity를 `InventorySize` 대신 상수 3. 나머지 분기·열·우선순위 그대로 | 임의(값), 필요성은 정적 확인 |
| S2 | `dbo.GetCarInventoryList` | `OwnedInventories`의 종류 3 줄 `C.InventorySize` → 3. 지연 생성(타입 10·warehouse·trunk) 로직과 결과셋 모양은 그대로. 주석의 "warehouse (type 3)"를 "변환·요리 결과 수령 컨테이너(type 3)"로 정정 | 임의(값) |
| S3 | 데이터 이동(1회) | 종류 3 컨테이너(`RC627_CharacterWarehouse.InventoryIDX`)에 있는 `RC_GetInventoryItem` 행 전부를 같은 캐릭터의 창고로 옮긴다. 규칙(`임의`): 원래 셀 번호 오름차순으로 **셀 단위**(겹친 행 묶음 유지)로, 종류 10 → 11 → … → 15 순서의 컨테이너에서 `RC627_InventoryCapacity` 용량 안의 **빈 셀** 중 가장 낮은 번호에 넣는다(`CarInventoryIDX`, `InventoryCellNo`만 UPDATE; ItemIDX·옵션·내구도 불변). 창고에 자리가 없으면 종류 2(GarageIDX)의 빈 셀, 그래도 없으면 옮기지 말고 보고(이번 데이터에서는 발생하지 않음: 12585는 24셀 → 종류 10의 빈 30셀, 12579는 27셀 → 종류 10의 빈 28셀). 이동 전 대상 162행 전체를 백업(JSON 또는 백업 표) | 임의(목적지 규칙) |
| S4 | (선택) `dbo.ApplyItemTransform627` | `@DestinationSize`/`@SourceSize`에서 목적지가 `@Warehouse`면 3 | 임의 |
| S5 | (규칙) | 이후 시드·시험 스크립트가 종류 3 IDX에 아이템을 넣지 않는다. 창고 시드는 종류 10~15 행에 넣는다 | 임의 |

자가 검증(설치기에서): 설치 뒤 `SELECT COUNT(*) FROM RC627_CharacterWarehouse W JOIN RC_GetInventoryItem I ON I.CarInventoryIDX=W.InventoryIDX AND I.CharacterID=W.CharacterID` = 0, 12585·12579의 종류 10 컨테이너 아이템 수가 이동 수만큼 늘었는지, `EXEC GetCarInventoryList 12585, 100001992, @r OUT`의 종류 3 행 Capacity=3, `EXEC GetInventoryItem 12585, 100001993, …` 0행·`@MaxInventorySize`=3.

### 5.2 GS DLL (adapter-impl) — 이 결함에는 필요 없음

- 클라가 기대하는 것(@28 = 종류 3 결과 컨테이너, PcUpdateInventory로 갱신, 받기 = PqMoveInventoryItem 종류 3→2)을 580 GS가 이미 그대로 한다. 패킷 필드 변환·새 처리기 없음. 정적 확인.
- 참고로 건드리면 안 되는 지점: `0x0055B3A0`의 @28 조립(holder[5]), `0x00532240` 종류→holder 매핑, `0x00535D70` 이동 등급 표.

## 6. 실기 확인 절차 (verifier)

전제: §5.1 설치 후 서버 7종 기동, 12585(또는 12579) 로그인, 마을 우부(158,222) "아이템 변환".

| # | 조작 | 통과 기준 | 실패 시 의미 |
| --- | --- | --- | --- |
| V1 | 창 열기 | 문구가 "재료를 올려 놓고…"(stHelpTextItemBind, state 0), 결과칸 비어 있음, `button_make` 보임·비활성, `button_get` 안 보임 | 여전히 state 2 → 다른 경로로 [94]에 항목이 들어옴: 로그인 시 PrSelectCharacter @28 객체의 원소 수와 IDX를 캡처해 비교 |
| V2 | 창고 창(종류 10) 열기 | 12585 창고1에 12814×9·12070×4·20175×2 등 옮긴 아이템이 보임 | 이동 실패 또는 용량(min(level,30)) 문제 |
| V3 | 같은 외형 2개(12579 차고 칸 1·8의 6799) 더블클릭 | 재료칸에 올라가고 `button_make` 활성 | 재료 규칙(`exteriorJewel` 설정, `0x0048C9D9`) 문제 — 이 명세 범위 밖 |
| V4 | 변환 클릭 | 1.5초 연출(state 1) 뒤 GS 수신 PqConversionItem(+20 = 차고 IDX, +24/+32 ItemIDX), 응답 PrConversionItem{0 또는 1} | 미송신이면 state 1 대기 슬롯 문제(D4) |
| V5 | (실패 롤일 때) | PcUpdateInventory(IDX = 종류 3 IDX) → state 2, 결과칸 셀 0에 실패 보상(12903 또는 14625) | — |
| V6 | 차고 빈 칸 확보 후 받기 | GS 수신 PqMoveInventoryItem(from = 종류 3 IDX, fromSlot 0, to = 차고 IDX), PrMoveInventoryItem 결과 1, 창 state 0 복귀, DB `RC_GetInventoryItem`에서 해당 행의 `CarInventoryIDX`가 차고로 바뀜 | `0x00535D70` 거부(결과 0)면 holder[5] 불일치 |
| V7 | 요리 레시피(캐시12 종류1) 재료로 변환 | PqCookItem 송신, 강제 로그아웃 없음(특히 1106), PcUpdateMoney·PcUpdateInventory(종류 3, 보상 셀 0..2)·PcUpdateInventory(차고)·PrCookItem, 창 state 2 → 받기 | 1106 = 종류 3이 비어 있지 않음, 1132/1149 = 서버 레시피 불일치(범위 밖) |
| V8 | 로그아웃·재로그인 후 다시 열기 | V1과 같음 | 받기 안 한 결과가 남아 있으면 state 2가 정상(원본 동작) |

DB 관찰: 각 단계 뒤 `SELECT * FROM RC_GetInventoryItem WHERE CarInventoryIDX IN (<종류3 IDX>)` 가 받기 전 1~3셀, 받기 후 0행.

## 7. 남은 불확실성 (영향 큰 순)

1. **종류 3 용량 3**은 원본 값이 아니다(`임의`). 원본 DB가 더 큰 용량을 썼더라도 클라는 셀 0..2만 그리므로, 3을 넘는 셀에 보상이 들어가면 화면엔 안 보이는데 state 2가 되는 지금과 같은 증상이 재발한다 → 3이 안전한 쪽. 실기 V5·V7에서 보상이 모두 셀 0..2에 들어가는지 확인.
2. 데이터 이동 목적지 규칙(종류 10 우선)은 `임의`. 사용자가 원래 "창고"로 의도한 위치와 다를 수 있다(실기 V2로 확인).
3. 요리(PqCookItem) 레시피가 클라 캐시12 종류1과 580 서버 레시피 표(`dword_9649A8`, type 1)에서 같은지 미확인 → V7에서 1132/1149/1158 강제 로그아웃이 나면 별도 과제.
4. PrConversionItem 결과값 1/2와 클라 문구(`stConversionItemFailedLowRatio`/`stConversionItemFailed`)의 대응은 분기 일부 미독(미확인). 동작에는 영향 없음.
5. PcUpdateInventory로 [94]가 갱신될 때 IDX 비교(+16)가 맞아야 한다. 종류 3 IDX가 int 범위(100001993 등)라 문제없을 것으로 추론.
6. 12579의 종류 4 행(41339, CarIDX NULL) 용도 미확인. 이 결함과 무관.

## 근거 파일
- 627 의사코드: `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz` — `0x00D0A87A`, `0x0059F080`, `0x0059E8E8`, `0x0059E946`, `0x0059EA60`, `0x005A1A97`, `0x00487660`, `0x00487951`, `0x0080E0EE`, `0x00811BA8`, `0x008111FE`, `0x008110FA`, `0x00815652`, `0x00ABAA22`, `0x00BAB645`.
- 580 GS 의사코드: `580server2\evidence\GameServer\pseudocode.ndjson.gz` — `0x0055B3A0`, `0x00532240`, `0x00535D70`, `0x005F19B0`, `0x005F0830`.
- 문서: `analysis-v2\10-server580\GameServer\handler-details\handlers-part1.md`(행 69·70), `handlers-part2.md`(§2 세션 필드, 행 158~161), `analysis-v2\10-server580\GameServer\db\contracts-part1.md`(#68), `analysis-v2\50-diff-580-627\login\packets\PrSelectCharacter.md`, `verify-20261125\s26-notes\bind-window.md`.
