# 스킬 습득 UI 경로 · 레전드 703 미송신 · 주행 스킬 발동 조건 · 파티 축복 값 대조 (627 KR)

작성 2026-11-26, `re-analyst`. 정적 분석만 했다(서버·클라 기동 없음, LocalDB `RC627H231127` 은 SELECT/읽기 전용 `EXEC Get*` 만, IDA 쓰기 없음).
주소 접두: `CL` = 627 KR 클라이언트(`627-original-analysis\executable\Raycity627KR-analysis.pe`, 의사코드 `pseudocode.ndjson.gz`), `GS` = 580 GameServer.exe.
상태: `정적 확인`(의사코드·바이트에서 직접 읽음) / `DB 확인`(SELECT) / `실기 확인`(16차 기록 인용) / `추론` / `미확인`.

## 0. 먼저 읽을 것: 기존 문서와 다른 결론

| # | 기존 서술 | 이 문서 | 근거 |
| --- | --- | --- | --- |
| 1 | `native-stage16-live.md` 결함 2 "스킬 창에서 습득/구매 버튼이 동작하지 않는다(결함 후보)" | **결함 아님.** K 키 스킬 창(`acquireSkillDlg`)은 조회 전용이고 습득 버튼이 없다. 구매는 **스킬 NPC(직업 8) 대화 → "스킬" 메뉴 → `learnSkillDlg` → 목록 선택 → `배우기`(`learnNewSkill`)** 로만 송신된다 | `CL 0x00B9EF7B`(ScSkill 이벤트 처리기)에서 `PqAcquireUserSkill`/`PqAcquireCarSkill` 송신은 컨트롤 이름 `learnNewSkill` 분기뿐, 열기 함수 `CL 0x00BA0CB2` 의 유일 호출자가 NPC 대화창 모드 10(`CL 0x008F4E51`) ← NPC 직업 8 메뉴(`CL 0x008F514D` case 8). `정적 확인` |
| 2 | `skill-inventory-and-test-matrix.md` 2.4·9.1 T10 "레이서 스킬 201–207 습득 패킷 미확인" | **습득 패킷이 없다(클라 사양).** SkillType 8 은 구매 필터·상태 함수가 모두 0 을 돌려 목록에서 빠진다. 획득은 퀘스트 보상(서버 `SetQuestReward_Skill`/`AddSkill`)뿐 | `CL 0x009D82B3`(SkillType 8 → 0), `CL 0x009D8380`(8 → 0), `CL 0x009D843B`(8 은 201 만 "퀘스트 보상 스테이터스" 한 줄로 표시). `정적 확인` |
| 3 | 같은 문서 7절 "702–705·707·708 추가 조건 `CL 0x004C1DFA`(`stCannotUseLegendSkillNow` 로 추론)", 16차 "703 은 `0x004C1DFA` 로 추정" | `0x004C1DFA` 는 **RUN(이벤트 레이스) 진행 중 검사**(안내 `stCannotUseSkillDuringRUN`)다. `stCannotUseLegendSkillNow` 는 첫 분기의 스테이지 마스크(`0x0118EC10 & 0x100`) 안내다. **703 미송신의 원인은 이 둘이 아니라 공중 대시 함수 `CL 0x006EC6DD` 가 0 을 돌려 조용히 끝나는 것**: 바퀴 하나라도 땅에 닿아 있으면(물리 `+0x2A1` ≠ 0) 실패 | 문자열 `0x0108589C`='stCannotUseSkillDuringRUN', `0x010858D0`='stCannotUseLegendSkillNow'; `CL 0x0057A453` case 0x2BF/0x2C4 → `0x006EC6DD` 반환 0 이면 안내 없이 return. `정적 확인` |
| 4 | 같은 문서 9.1 T7 "19 만이면 360 초과 380 이하, 22 보유 시 380 초과" | 속도 상한: **22 보유 → 390 km/h, 19 만 → 380 km/h, 둘 다 없음 → 360 km/h**(100 m/s). 스테이지 상한이 더 낮으면 그 값 | `CL 0x006E0F7F`: Param0/3.6 (22 = 390.0, 19 = 380.0 `DB 확인`), 없음이면 100.0. `정적 확인` |
| 5 | 16차 T11·결함 5 "파티 축복 값이 문서 기대(SP 5·쿨 30·지속 3000)와 다름" | **불일치 없음.** DB 정의 = KR 캐시(501–510 100행 전부 일치). 기대값은 강화 10단계 행이었고, 실기 값은 강화 단계 1(SP 는 2) 행이다. 각 열은 자기 강화 종류의 단계로 행을 고른다 | 6절. `DB 확인` + `CL 0x00578950` `정적 확인` |

## 1. 스킬 창의 습득/구매 (질문 1)

### 1.1 결론

- K 키 창 `acquireSkillDlg`(파일 `skill/acquireSkillDlg`, 탭: 주행 `GeSkillListDlg skillType=0` / 레이서(=유저) `skillType=1` / 차량 `GeCarSkillListDlg` / 레전드) 는 **보유·조회 전용**이다. 목록 필터가 `SkillFilter_AcquiredOnly`(`CL 0x009D843B`) 이고, ScSkill 처리기에 이 창의 습득 버튼 분기가 없다. 차량·레전드 탭 아이콘 클릭은 강화 창(`impSkillDlg`, `CL 0x00BA192D`)을 연다 → `PqImproveSkill`(16차 T19 통과). **판정: 하니스 절차 문제 + 클라 사양.** 서버 결함 아님.
- 구매 창은 `learnSkillDlg`(파일 `skill/learnSkillDlg`, 탭 3개: 유저 `skillType=1 isLearn`, 차량 `skillType=2 isLearn`, 레전드 `skillType=2 isLearn isLegend`; 버튼 `learnNewSkill` "#sb(stSkillListMenuLearn)" pos 312,463 크기 82×23; 체크박스 `acquirableOnly`). 레이아웃 원문 `627-original-analysis\resources\extracted\Data\ui\skill.jmd\learnskilldlg.xml`.
- 이 창은 **NPC 직업 8(스킬) 메뉴로만 열린다.** 클라에 다른 호출자가 없다(`정적 확인`, 직접 호출 스캔 + 의사코드 xref).

### 1.2 경로 (주소)

| 단계 | 주소 | 내용 | 상태 |
| --- | --- | --- | --- |
| NPC 메뉴 | `CL 0x008F514D` (NPC 대화창, `this+628` 의 20B 메뉴 항목 배열, 인자 = 항목 번호) | 항목의 직업 바이트 `case 8` → 대사 `stWhatDoYouWantToLearn` → `CL 0x008F4E51(this, 10)` | `정적 확인` |
| 모드 10 | `CL 0x008F4E51` | `sub_BCDF2E(L"ScSkill")` 로 ScSkill 장면을 얻어 `CL 0x00BA0CB2` 호출 | `정적 확인` |
| 창 열기 | `CL 0x00BA0CB2` `__thiscall(ScSkill*, int* out)` `ret 4` | 이미 열려 있으면 아무것도 안 함. 아니면 `skill/learnSkillDlg` 생성, 위치 키 `SkillAcquireWindowPos`(기본 416,66), 탭 값 표시 `CL 0x00B9F94E` | `정적 확인`(바이트 `C2 04 00`) |
| 목록 채우기 | `CL 0x009D9BCD` → 항목마다 `CL 0x009DA11E(type, id, level)` | `isLearn` 이면 `SkillFilter_BuySkill`(`CL 0x009D82B3`), 아니면 `SkillFilter_AcquiredOnly`. 항목 값 `+496` = `(skillId<<16) \| level` | `정적 확인` |
| 배우기 클릭 | `CL 0x00B9EF7B`(ScSkill 2차 vtable, `this` = ScSkill+0x1C), 이벤트 `dword_14B4B70`, 이름 `learnNewSkill` | `learnSkillDlg` → `skillTab` 선택 탭 번호(`+464`) → `skillList` 선택 항목 `+496`. 탭 0: `CL 0x00BA4A27(ScSkill, id, level)`; 탭 1·2: `CL 0x00BA4B58(ScSkill, id)`. 호출 직전 `ecx = [ebp-1A8h] - 1Ch`(`CL 0x00B9F2BC`) | `정적 확인` |
| 유저 스킬 송신 | `CL 0x00BA4A27` `__thiscall(this, u16 id, u16 level)` `ret 8` | **클라 검사 없음**: 즉시 `PqAcquireUserSkill{u16 id, u16 level}` 를 `0x0118E408` 로 송신. `this` 는 쓰지 않음 | `정적 확인` |
| 차량·레전드 송신 | `CL 0x00BA4B58` `__thiscall(ScSkill*, u16 id)` `ret 4` | 1.4 의 검사 후 `PqAcquireCarSkill{u16 id, u16 cost}` 송신, 응답 대기 바이트 `0x0118FBA0 = 1` | `정적 확인` |
| K 창 토글 | `CL 0x00BA0787` `__thiscall(ScSkill*)` `ret 0` | K 키 (`CL 0x00AEC3F0`) 와 ScSkill vtable 슬롯 5 가 부름 → **ScSkill 기준 포인터 확보용** | `정적 확인` |

`GeSkillAcquireDlg`(`CL 0x009DFD32`: `btAcquireSkill` → `CL 0x009E02FB` 확인창 → `…ConfirmDialog::btYes` → 같은 송신 함수) 도 있으나 생성자(`0x009DBC31`, 미디컴파일)를 부르는 코드가 없다. 627 KR UI 파일에도 이 클래스가 없다 → 쓰이지 않는 옛 경로로 본다(`추론`).

### 1.3 구매 목록에 나타나는 조건 (유저 스킬 탭, `CL 0x009DA11E` + `CL 0x009D82B3` + `CL 0x009D8380`)

| 조건 | 값 | 상태 |
| --- | --- | --- |
| 클라 스킬 정의에 있음 | `CL 0x0057900D`(정의 맵 `0x0118FA50+0x80`) | `정적 확인` |
| 레전드 여부 = 탭의 `isLegend` | id/100==7 ↔ 레전드 탭 | `정적 확인` |
| SkillType ≠ 8 | 레이서 스킬은 구매 목록에서 빠짐 | `정적 확인` |
| 인스턴스 가격(클라 80B 행 `+72`, DB `SkillPrice`) ≠ 0 | 가격 0 이면 숨김. 150–160 만 해당(`DB 확인`) | `정적 확인` |
| 요구 캐릭터 레벨(행 `+56`, DB `SkillLevel` 열) ≤ 200 | 99(주행 3·11·16 등) 도 통과하지만 가격 0 이라 숨김 | `정적 확인` |
| 정의 SkillType == 탭 skillType(1) | | `정적 확인` |
| 상태(`CL 0x009D8380(id, level)`) | 보유 레벨 v = `CL 0x0057A25E`(유저 맵 `+0x118+44` 의 레벨; 레벨 0 이면 SkillType 1 은 0 으로 취급). level ≤ v → 1(보유) / level == v+1 이고 요구 레벨 ≤ 캐릭터 레벨(`0x0118E8D8+52`) → **2(구매 가능)** / 그 밖 3. `acquirableOnly` 체크 시 2 만 표시 | `정적 확인` |
| 콘텐츠 키 | `newUserSkill` 은 정렬(요구 레벨순)만 바꿈(`CL 0x009D9BCD`). 차량 탭 항목은 `hasCarSkill`(없으면 기본 true, `CL 0x004DE596` 의 기본값 인자) 가 false 일 때만 빠짐(`CL 0x009D9429`) | `정적 확인`. 현재 `GetContentRelease` 7키(`newCarSkill`·`newUserSkill`·`hasSkillCancel` 포함, `hasCarSkill` 미전송 = true) `DB 확인` |
| 돈 | **유저 스킬은 클라가 돈을 검사하지 않는다**(`learnNewSkill` 경로). 서버 `GS 0x006529F0` → `BuyMoneySkill` 이 판정 | `정적 확인` |

### 1.4 차량·레전드 습득 조건 (`CL 0x00BA4B58`)

| 순서 | 검사 | 실패 시 | 상태 |
| --- | --- | --- | --- |
| 1 | 레전드(id/100==7)면 `CL 0x00BA4AFA`: 현재 차 `0x0118E908+128`(u16, 보호 값) ≥ 150 **그리고** 현재 차 CarID(`+24`) == `CL 0x004AD784(id)` | 안내 `stCarLevelup150Legned`, 미송신 | `정적 확인`(+128 = 차량 레벨은 안내문 기준 `추론`) |
| 2 | 레전드면 비용 = 1, 보유 포인트 = 레전드 AP(`0x0118FB68+28`); 아니면 비용 = `CL 0x005807F1`(차량 스킬 맵 크기, `추론`), 포인트 = AP(`+12`) | – | `정적 확인` |
| 3 | 이미 보유(`CL 0x00580786`, 차량 스킬 맵 `+0x118+68`) | 안내 `stLearnedSkill` "획득한 스킬입니다", 미송신 | `정적 확인`. **16차 캡처 `s16-d-racer-click-154.png` 의 "스킬 배우기 실패/획득한 스킬입니다" 가 이 분기** |
| 4 | 포인트 < 비용 또는 대기 바이트 `0x0118FBA0` ≠ 0 | `stNotEnoughAcquirePoint`, 미송신 | `정적 확인` |
| 5 | 송신 `PqAcquireCarSkill{id, cost}` | | `정적 확인` |

데이터 현황(`DB 확인`): 501–510·701–708 은 `RC_GetSkillListOwnerallUSER`(전원 보유) 에 있어 **모든 캐릭터에서 3번에 걸린다**. 시험 캐릭터 12579/12585 는 `AcquirePoint = 0`, `LegendAcquirePoint = 0`. 습득 프로시저 `BuyAPSkill`/`BuyLegendAPSkill`/`BuyMoneySkill`/`SetSkillImprove` 는 2026-11-25 21:59 에 재작성되어 있다(기존 D4–D6 해소 상태, 본문 일부 SELECT 로 확인).

### 1.5 판정과 바꿀 것

| 항목 | 판정 | 조치 |
| --- | --- | --- |
| K 창에서 154 등 클릭 무송신 | 하니스 절차 문제(클라 사양: 조회 창) | 1.6 절차로 시험 |
| 유저 스킬 150–160 구매 | 서버·데이터 정상(16차 주입 통과) | UI 경로 실기만 남음 |
| 차량 501–510 · 레전드 701–708 습득 | **데이터 정책**: 전원 보유 표 때문에 항상 "획득한 스킬" | 습득 시험이 필요하면 sql-impl: (a) 시험 전용 캐릭터를 하나 정해 `GetSkillList(@CharacterID)` 에서 전원 보유 표의 SkillType 2 를 그 캐릭터에만 빼는 예외(또는 전원 보유 표에서 501–510·701–708 을 빼고 기존 캐릭터들에 개별 보유로 이관; 백업 필수), (b) 그 캐릭터 `AcquirePoint`/`LegendAcquirePoint` ≥ 1. 레전드는 해당 레전드 차량 탑승 + 차량 레벨 150 이상 필요(클라 조건) |
| 레이서 스킬 201–207 습득 | 클라 사양(패킷 없음) | 퀘스트 보상 경로로만 시험 |

### 1.6 실기 재현 절차 (verifier)

A. 실제 UI 경로 (권장, 무수정 클라 그대로)
1. 스킬 NPC 로 이동(`DB 확인`, `GetQuestNPCJobList` JobId 8 + 슬롯·좌표 있음): 골골 박사 1005/33 (Region 4098, 68,81,-2 부근), 가제튼 1011/38 (4099, 666,310,13), 해왕 1017/78 (4100, 114,335,1), 메이밍 257 (4101, -11,83,-1). 1021 은 NPC 목록 행이 없어 나오지 않는다.
2. NPC 앞에서 Enter 로 대화 → 메뉴의 "스킬"(`stNpcJob_Skill`, 머리 위 아이콘 `skill_icon`) 클릭 → 대사 "무엇을 배우고 싶니"(`stWhatDoYouWantToLearn`) 와 함께 `learnSkillDlg` 가 열림.
3. 첫 탭(유저 스킬)에서 154 Lv1 줄 선택(구매 가능 줄만 보려면 `acquirableOnly` 체크) → 오른쪽 아래 녹색 `배우기` 버튼(창 기준 312,463, 82×23. 창 기본 위치 416,66 이면 화면 약 769,540 — 창 위치는 저장값 우선이라 캡처로 확인).
4. 기대: `PqAcquireUserSkill{154, 1}` → `PrAcquireUserSkill{0}` + `PcUpdateSkill` + 소지금 감소. 이미 산 레벨을 고르면 서버가 3 을 돌려줌(클라는 검사하지 않음).

B. 반자동 (NPC 생략, 클라 함수 호출; 클라 쪽 Frida)
```js
// 1) ScSkill 기준 포인터: K 를 한 번 눌러 0x00BA0787 의 ecx 를 잡는다
let sc = null;
Interceptor.attach(ptr('0x00BA0787'), { onEnter() { sc = this.context.ecx; } });
// 2) 구매 창 열기 (NPC 메뉴와 같은 함수)
const openLearn = new NativeFunction(ptr('0x00BA0CB2'), 'pointer', ['pointer','pointer'], 'thiscall');
const out = Memory.alloc(4); openLearn(sc, out);       // out 에는 0 이 써진다
// 3) 송신 함수를 직접 (배우기 버튼이 부르는 것과 같다)
const acqUser = new NativeFunction(ptr('0x00BA4A27'), 'uint8', ['pointer','uint16','uint16'], 'thiscall');
acqUser(sc, 154, 1);                                   // PqAcquireUserSkill{154,1}, 클라 검사 없음
const acqCar  = new NativeFunction(ptr('0x00BA4B58'), 'uint8', ['pointer','uint16'], 'thiscall');
acqCar(sc, 501);                                       // 1.4 검사 후 PqAcquireCarSkill
```
게임 스레드에서 부를 것(기존 하니스처럼 `CL 0x00B361E2` 진입 훅 안). 3) 은 패킷 주입과 등가이므로 "UI 통과" 판정에는 A 를 쓴다.

## 2. 레전드 스킬 703/705/706/708 (질문 2)

### 2.1 공통 관문 (`CL 0x0057A453`, 순서대로)

| # | 검사 | 실패 시 | 대상 | 상태 |
| --- | --- | --- | --- | --- |
| G1 | 스테이지 허용 `dword_0118EC10 & 0x100` | `stCannotUseLegendSkillNow`(시스템 안내), 미송신 | 701–708 | `정적 확인` |
| G2 | `CL 0x0056246C`(0x118FE58) 객체 `+349` 상태 == 4 | 조용히 return | 전 스킬 | `정적 확인`(의미 `미확인`) |
| G3 | 응답 대기 `*(u8*)(0x0118FA50+0x114)` == 0 | 조용히 return | 전 스킬 | `정적 확인` |
| G4 | 보유: `CL 0x0057C5EC` 또는 차량 스킬 맵 또는 SkillType 9 | 조용히 return | 전 스킬 | `정적 확인` |
| G5 | RUN 진행 중(`CL 0x004C1DFA(CL 0x00D38F08(…), 0x01188D20)`: 활성 RUN 의 8바이트 키 ≠ 빈 키) | `stCannotUseSkillDuringRUN`, 미송신 | **702–705, 707, 708**(701·706 제외) | `정적 확인` |
| G6 | SP: 현재 SP(`word_0118E7B4`, 보호 값) ≥ 강화 종류 0 단계의 SP | `stNeedMoreSP`(채팅), 미송신 | 전 스킬 | `정적 확인` |
| G7 | 정의 `+32` CarSkill ≠ 0 이면 현재 차(`0x0118E908+24`) 일치 | `stSkillNeedCar`(채팅) | 정의상 701 만(`GetCarSkill` 1행 `DB 확인`) | `정적 확인` |
| G8 | 재사용 대기: 사용 중 목록(`CL 0x00579FCE`)의 남은 시간 | `stPlzWaitMoreTime`(채팅) | 전 스킬 | `정적 확인` |
| G9 | 차량: 내 차 객체 `+26` == `CL 0x004AD784(id)` | `stSkillIsForCarOnly`(차 이름), 미송신 | 702–708 | `정적 확인` |
| G10 | 레전드칩: `LegendSkill.ItemID`(14017) 개수 ≥ `LegendSkill.ItemCount`(강화 종류 4 단계 행) | `stSkillNeedItem`(채팅), 미송신 | 701–708 | `정적 확인` |
| G11 | 스킬별 연출 함수(2.2). 실패하면 조용히 return | | 703·708·704 | `정적 확인` |
| 송신 | `*(u8*)(0x0118FA50+0x114)=1`, `PqUseSkill` | | | `정적 확인` |

### 2.2 스킬별 조건

| 스킬 | 차량 CarID | G5 RUN | 연출 함수(내 차 = `CL 0x00550041(&0x0118DA98)`) | 추가 조건 | 상태 |
| --- | --- | --- | --- | --- | --- |
| 703 공중 회전 | 2004 Zettest | 적용 | `CL 0x006EC6DD` `__thiscall(car, float AirDash.Power, int AirDash.TransTime×1000)` `ret 8` | ① `car+0x2F8`(u8) == 0, ② **물리 객체(`car+0x494`) `+0x2A1`(u8, 바퀴 접지 "하나라도") == 0 = 완전히 공중**, ③ 속력(물리 vtbl+0x80 = 속도 벡터 길이) < FLT_MAX(항상 참), ④ `car+0x294`(회전 연출 상태) == 0 — 3단 점프(15)·공중 급출발(3)·회전(701/706) 뒤 1000 ms 동안 0 이 아님. 실패하면 안내 없이 return | `정적 확인`(+0x2A1 의 "접지" 의미는 `CL 0x00E76867` 의 바퀴 루프에서 `추론`, 강함) |
| 708 공중 회전 | 2009 Pegasus | 적용 | 703 과 같은 case(0x2C4) | 703 과 같음 | `정적 확인` |
| 705 SP 회복 | 2007 Atomic | 적용 | `CL 0x006F0889(id)` | 실패 반환 없음 | `정적 확인` |
| 706 회전 | 2008 Valor | **미적용** | `CL 0x006323DE(1000, 5000, id, Whirl.Power, 1)` | 실패 반환 없음 | `정적 확인` |
| (참고) 704 파티 부스터 | 2005 | 적용 | `CL 0x006F0FCE` → `CL 0x006F0F48` | 부스터 중이면 `stAlreadyBoost`, 물리 `+628` > 0 아니면 `stShouldAccel` | `정적 확인` |

**703 이 16차에서 미송신이었던 이유(`추론`, 강함):** 지상 시도는 ②(접지)로, "점프 직후" 시도는 점프 함수를 부른 같은 틱에 바로 불러 물리 갱신(`CL 0x00E76867`) 전이라 ② 가 아직 1 이었거나, 3단 점프 뒤라 ④ 가 2 였다. 패킷도 안내도 없이 끝나는 것이 코드와 맞는다.
**판정: 하니스 절차 문제(클라 사양).** 서버·데이터 결함 아님(703 파라미터 행 AirDash.Power/TransTime 은 캐시에 있음, `data11.a.sub.csv` #64·#69).

### 2.3 서버가 받는가

| 스킬 | 580 GS `0x00655290` 분기(바이트 표 `0x00656470`, 인덱스 id−501) | DLL | 결과 |
| --- | --- | --- | --- |
| 703 | 2 (702–704 공용: 지속 0, 자기만) | – | 받음 |
| 705 | 0 (501–510 과 같은 파티 분기) | – | 받음 |
| 706 | 1 (701 과 같은 분기) | – | 받음 |
| 708 | 표 밖(기본 = `PrUseSkill` 1) | `skill_use_707_708`(`native627\src\gs\h_skillparam.cpp`, `0x655E24` 의 `sub ecx,1F5h` 대체) 가 708 → 703 | 받음(DLL 켜진 경우) |

근거: 원본 `580server\GS\GameServer.exe` 바이트 `0x00655E24: 81 E9 F5 01 00 00 … 81 BD F4 FC FF FF CD 00 00 00 / 0F 87 … / 0F B6 82 70 64 65 00 / FF 24 85 60 64 65 00`, 표값 501–510=0, 701=1, 702–704=2, 705=0, 706=1 (`정적 확인`). 서버 차량 검사(ForcedLogOut 584)는 `GetCarSkill` 이 701 만 가지므로 703/705/706/708 에는 걸리지 않는다(`DB 확인`). 레전드칩 ItemID 비교(600)는 클라가 캐시 값 14017 을 보내므로 통과(708 의 서버 파라미터 행은 DLL `skill_param_707_708` 가 추가, `정적 확인`).

### 2.4 실기 재현 절차 (703 / 708)

준비: 차 2004(708 은 2009) 탑승 로그인(장착 인벤토리 행 확인 — 16차 결함 4 참고), 레전드칩 ≥ 5, SP ≥ 100(단계 1 = 100, `DB 확인`), RUN 미참가, 일반 필드(`0x0118EC10 & 0x100` ≠ 0).
1. 점프 1회: `CL 0x006EB7FA(car)` 또는 Space. 3단 점프(15)는 쓰지 않는다(④).
2. 매 프레임(`CL 0x00B361E2` 진입 훅) 다음을 읽는다: `phys = *(u32*)(car+0x494)`, `ground = *(u8*)(phys+0x2A1)`, `rot = *(u32*)(car+0x294)`, `stun = *(u8*)(car+0x2F8)`, `wait = *(u8*)(0x0118FA50+0x114)`.
3. `ground==0 && rot==0 && stun==0 && wait==0` 인 첫 프레임에 `useSkill(ptr('0x0118FA50'), 703)`(`CL 0x0057A453`, thiscall, `ret 4`).
4. 기대: 화면에 공중 대시(`sl_quick_start` 소리), `PqUseSkill{+24=703, …, +80=14017, serials×5}` → `PrUseSkill{703,0}` + `PcRemoveInvenItem`×N + `PcUpdateSkillExecuting` + `PcUpdateSkillUsing`. 차 2009 로 708 도 같은 절차, GS 로그 "708 takes the branch of 703".
5. 대조군: 같은 절차에서 `ground==1` 인 프레임에 부르면 송신 없음 + `wait` 0 유지 → 2.2 해석 확인.
705(차 2007)·706(차 2008): 지상에서 슬롯/`useSkill` 로 충분. 705 는 2클라 파티면 파티원 `PcAffectedSkill`. 세 차량(2007·2008·2009)이 12579 차고에 없으므로 verifier 준비에 차량 지급이 필요하다(데이터).

## 3. 주행 스킬 2·3·5·11·16·19·22·20·21 (질문 3)

입력 처리 `CL 0x00B361E2`(행동 번호: 0/1 좌우, 2 ↑, 3 ↓, 5 Space, 6 Shift, 7 Z, 8 X). 공통 입력 조건: `byte_01191330 == 0`, `CL 0x00B41640(controller) == 0`(`정적 확인`, 의미 `미확인`). 모든 함수는 `__thiscall(car)` 이고 반환 = 발동 스킬 ID 또는 0. `car` = `controller+0x74`. 시각 = `*(u32*)0x011912A4`(ms). 인스턴스 Param0..3 = 클라 80B 행 `+36/+40/+44/+48` = DB `unknow5..8`(`정적 확인` `CL 0x00578950`).

| ID | 이름 | 입력 | 직접 호출 | 클라 발동 조건 | DB 값 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| 2 | 드립후 급출발 | ↑ 를 직전 ↑/↓ 눌림 후 200 ms 안에 다시(`CL 0x00B361E2` case 2) | `CL 0x006EC86B(car)` | `car+0x2F8`==0; **접지**(`phys+0x2A1`≠0); 속력(물리 vtbl+0x80) **≥ 스킬1 Param1 = 20.0**(미만이면 1 급출발); 지금 − 드리프트 끝(`car+0x4F0`) **< 스킬2 Param1×1000 = 500 ms**; 드리프트 끝 − 시작(`car+0x4EC`) **> 500 ms**; 보유; SP ≥ 15 | 2: SP 15, P0 1.0, P1 0.5 | `정적 확인`(속력 단위 m/s 는 `추론`: 문구 "70Km 이하" ≈ 20 m/s) |
| 3 | 공중 급출발 | 같은 ↑↑ | `CL 0x006EC86B(car)` | `car+0x2F8`==0; **비접지**(`phys+0x2A1`==0); `car+0x294`==0; 보유; SP ≥ 20. 성공 시 `car+0x294`=1(1000 ms) | 3: SP 20, 요구 레벨 99 | `정적 확인` |
| 5 | 공중 드리프트 | Shift 누른 채 ←/→ (`CL 0x00B3A5E0`: controller `+254` Shift, `+252/253` 방향, `+444`==0 드리프트 중 아님) | `CL 0x006EBA71(car, u8 왼쪽?)` `ret 4` | **비접지**면 5, 접지면 4; 보유; SP ≥ 10. 시작 시각 `car+0x4EC` 기록, 놓을 때 `CL 0x006EBCDB` 가 끝 시각 `car+0x4F0` 기록 | 5: SP 10 | `정적 확인` |
| 11 | 유턴 | 없음 | 없음 | 클라 코드에 11 을 검사·발동하는 곳이 없다(상수 push+보유/인스턴스 조회 스캔 결과 1·2·19·22 만, 변수형 호출 함수 목록에도 없음). UI 트리 `skillui.xml` 주석 "U턴(미구현)" | SP 10, 요구 99 | 부재 `정적 확인`, Lua `hasSkill` 류(`CL 0x0058490E`) 로의 사용은 `미확인` |
| 16 | 스텔스 | 없음 | 없음 | 11 과 같음(발동 코드 없음) | SP 30, P0 3.0 | 같음 |
| 19 / 22 | 광속 / 초광속의 영역 | 없음(패시브) | 상한 적용 `CL 0x006E0F7F` 안의 `CL 0x00E7EA5F(phys, float m/s)` | 22 보유 → 390/3.6 m/s, 아니고 19 보유 → 380/3.6, 둘 다 없음 → 100 m/s(360 km/h). 스테이지 상한(`CL 0x00C23B56` > 0)이 더 작으면 그 값 | 19: P0 380, 22: P0 390 | `정적 확인` |
| 20 / 21 | 공중 칼치기 3·4단 | 공중에서 Z/X 반복 | `CL 0x006EC1AA`/`0x006EC444` | 공중 칼치기 상태(`phys+17924`≠0 && `phys+17936`==1)에서 카운터 `car+0x86C`(0→18, 1→20, 2→21). 정의 없음 → 보유 검사 실패 → 0 | 정의·캐시 없음 | `정적 확인`. KR 원본과 같음 |

판정: 2·3·5 = **하니스 절차 문제**(조건: 2 는 속도·드리프트 시간창, 3·5 는 완전 공중). 11·16 = **클라 사양**(발동 구현 없음). 19·22 = 클라 사양(패시브, 서버 무관). 20·21 = 클라 사양/데이터(KR 도 없음). 20·21 을 쓰게 하려면 GameDefinition 에 정의·인스턴스·텍스트 행(18 복사)과 보유를 넣으면 서버 캐시 11 로 클라에 전달된다(임의 규칙, 필요 시 sql-impl; 아이콘 `skill20_*.png` 는 있음, 21 은 없음).

### 3.1 하니스가 조건을 만드는 방법

- **보호 값은 쓰지 말 것**: SP(`word_0118E7B4`)·차량 레벨 등은 `CL 0x004A4B4C`/`0x004B59CC` 로 복호·체크섬 검사하고 불일치면 `CL 0x00D6C8DE` 를 부른다. 속도 벡터도 `CL 0x004B5AB5` 보호 float. 16차에서 SP 를 못 읽은 이유도 이것(`추론`). 읽기: `new NativeFunction(ptr('0x004A4B4C'),'int',['pointer'],'thiscall')(ptr('0x0118E7B4'))`. 속력: `phys` vtbl[+0x80] 을 thiscall `double` 반환으로 호출.
- **평문 필드는 써도 된다**(`추론`: 보호 래퍼를 거치지 않음): 드리프트 시각 `car+0x4EC`/`+0x4F0`(u32 ms), 회전 상태 `car+0x294`.
- 2(드립후 급출발): 실제로 ↑ 를 눌러 속력 ≥ 20 확인 → `*(u32*)(car+0x4EC) = now−1000; *(u32*)(car+0x4F0) = now−100` → `CL 0x006EC86B(car)` → 반환 2.
- 3: 점프(7, `0x006EB7FA`) 후 `phys+0x2A1 == 0 && car+0x294 == 0` 프레임에 `0x006EC86B` → 3.
- 5: 같은 공중 프레임에 `0x006EBA71(car, 1)` → 5. 키로 할 때는 Shift+방향을 공중에서 새로 눌러야 한다(지상부터 누르고 있으면 `+444`=1 이라 다시 부르지 않음).
- 19/22: 속도 시험 대신 `CL 0x00E7EA5F` 진입 훅으로 인자 float 를 기록 → 22 보유 108.33(…/3.6), 19 만 105.56, 없음 100.0. 호출 빈도(차량 생성·스테이지 전환 때인지)는 `미확인` — 로그인·필드 이동 직후 관찰.

## 4. 파티 축복 501–510 값 대조 (질문 4)

`GameDefinition.dbo.GetSkillInstanceList`(501–510, 각 10행) 와 KR 캐시 `analysis-v2\20-client627\data-cache\cache-rows\data11.b.items.csv` 를 SP·대기·지속·Param0..3·요구 레벨·가격 9열 × 100행 비교: **불일치 0**(`DB 확인`). 703·705·706·708 도 0.

16차 관측값과의 대응(`DB 확인` + `CL 0x00578950` `정적 확인`): 클라는 열마다 자기 강화 종류의 단계로 행을 고른다(SP=종류 0, 대기=1, 지속=2, Param0..3=3..6; 강화 행이 없으면 단계 1). 501 의 `SpentSP 95` = 종류 0 단계 2(T19 강화 결과, `GetSkillImprove (12579,501,0,2)`), `Wait 300 / Affect 300 / P0 70 / P1 30` = 단계 1. 506·508 P1 6.0, 507 −1.0, 509·510 5.0 도 단계 1 값과 같다. 기존 기대값(SP 5·쿨 30·지속 3000·P0 100)은 단계 10 행이다. → **결함 아님.**

## 5. 메울 위치 (구현 담당별)

| 담당 | 내용 | 필수 여부 |
| --- | --- | --- |
| verifier | 1.6 A(NPC 경로) 로 154 Lv1 구매, 2.4 로 703, 3.1 로 2·3·5, 19/22 상한 기록 | 필수 |
| sql-impl | 차량·레전드 습득을 시험하려면 1.5 의 보유 예외 + AP/레전드 AP 부여. 705/706/708 시험용 차량 2007·2008·2009 지급(장착 인벤토리 행 포함) | 시험 시 |
| sql-impl(선택) | 20·21 정의 추가 | 선택(KR 원본에 없음) |
| adapter/DLL | 없음. 서버 쪽 수정 필요 사항 없음 | – |

## 6. 검증 관찰 지점

| 항목 | 관찰 |
| --- | --- |
| 구매 UI | NPC 메뉴 후 화면에 `learnSkillDlg`(탭 3개, `배우기` 버튼). `배우기` 클릭 → 송신 로그 `PqAcquireUserSkill 0x42AF0729 {154,1}`, DB `RC_GetSkillListOwner (154, 1)`, 소지금 −100,000 |
| 차량 습득(정책 변경 후) | `PqAcquireCarSkill 0x3A8B06A0 {501, cost}` → `PrAcquireCarSkill{…,0}`, `RC_CharacterState.AcquirePoint` −1 |
| 703 | 2.4 의 패킷·칩 감소·`SkillUsingInfo` 703 행; 대조군(접지)에서 무송신 |
| 2/3/5 | 호출 반환값 2/3/5 와 그 직전 `phys+0x2A1`, 속력, `car+0x4EC/0x4F0` 기록 |
| 19/22 | `0x00E7EA5F` 인자 |
| K 창 습득 클릭 | `CL 0x00BA4B58` 진입 훅의 반환 주소(16차 "획득한 스킬입니다" 가 어느 호출자에서 왔는지; 정적 호출자는 `CL 0x00B9F2D8`·`0x009DFE45` 둘뿐) |

## 7. 남은 불확실성 (영향 큰 순)

1. `phys+0x2A1` = "바퀴 하나라도 접지"(`CL 0x00E76867` 에서 바퀴 4개 루프 중 접지 바퀴가 있으면 1, `+0x2A0` 은 네 바퀴 모두일 때 1). 반대 의미라면 703 은 지상에서만 되는 것이 되므로, 2.4 의 대조군(접지/비접지 각각 호출)으로 바로 갈린다.
2. 16차의 "획득한 스킬입니다" 팝업 경로: 정적 호출자 둘 중 어느 것인지 미확인(6절 훅으로 확인). 결론(조회 창에는 구매 없음)에는 영향 없음.
3. NPC 직업 8 메뉴가 레벨 등으로 숨겨지는지: 메뉴 항목 구성 함수는 보지 않았다(`미확인`). 메뉴가 안 보이면 1.6 B 로 창을 연다.
4. 11·16 이 Lua 스크립트(`hasSkill` 바인딩 `CL 0x0058490E`) 로 쓰이는지 `미확인`. 쓰여도 발동 함수는 없다.
5. 속력 단위(m/s)와 20.0 의 실제 km/h 값: 문구 "70Km 이하" 로 `추론`. 3.1 에서 속력값을 함께 기록하면 갈린다.
6. G2(`0x118FE58` 객체 `+349`==4) 의 의미 `미확인`. 모든 스킬이 조용히 막히는 원인 후보로 실패 시 함께 기록.
