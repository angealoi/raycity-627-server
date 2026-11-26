# 미션 전체 흐름(생성 → 수락 → 시작 → 진행 → 성공 → 보상) 정적 명세 — 10차 실기 막힘 판정

작성 2026-11-25, re-analyst. 코드·DB 변경 없음(SELECT만).
근거: 627 클라이언트 의사코드 `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz` + IDA 복사본 `ray-re\par\cl-f\Raycity627KR.pe.i64`(디스어셈블리로 `this` 확인), 580 GS 의사코드 `580server2\evidence\GameServer\pseudocode.ndjson.gz`, 분석용 PE 바이트(vtable), 실기 기록 `native-stage10-m1\client-a.ndjson`·`cmd0*.py/out`, `native-stage10-m2\client-a.ndjson`, DB `RC627H231127`.
표기: `정적 확인` = 의사코드/디스어셈블리에서 직접 읽음, `실기 기록` = 10차 로그의 바이트를 다시 읽음, `추론`, `미확인`.

## 0. 결론과 기존 문서와 다른 점 (먼저 읽을 것)

1. **ForcedClose(Mission_ExtInterface.cpp 1242)는 하니스 원인으로 확정(정적 확인 + 실기 기록).** 1242는 "경과 시간 불일치" 검사다: GS가 잰 미션 경과 시간 `S`(ms)와 MqSuccess `+32`의 클라이언트 경과 시간 `C`가 `S > C + 2000` 또는 `S + 15000 < C`이면 끊는다. 하니스는 `MqSuccess{56, 0, 0, 0}`(`cmd07.py` 7행)을 보냈다 → `C = 0`, `S ≈ 136000` → 1242. 서버 결함이 아니다.
2. **MqSuccess는 "u32 4개 불명"이 아니라 `{u32 미션 런타임 ID, f32 게이지, f32 게이지(현재), u32 경과 ms}`이다(정적 확인).** 기존 `packets\MqSuccess.md`는 필드 의미를 비워 두었다. 클라이언트 송신부는 `0x00C7CDB3`(생성)/`0x00C7CEAD`(송신), 필드 출처는 2.3.
3. **클라이언트가 MqSuccess를 스스로 보내지 않은 이유는 하니스가 클라이언트 미션 상태 기계를 건너뛴 것으로 판정(추론, 강함).** 정적으로 본 클라이언트 흐름은 "MrAccept → 미션 객체 상태 1 → 매 프레임 갱신(`0x00C7B098`)이 RideMissionAction 준비 완료를 보면 **클라이언트가 스스로 MqStart를 보내고** 상태 2(시작 시각 기록)" 다. 10차 로그에는 자체 MqStart가 없다(하니스가 주입). 상태 2가 아니면 (a) 아이템 지점 McEvent type 4가 나가지 않고(`0x00C83E0B`가 상태 2 검사 — 하니스는 가짜 `this`로 우회), (b) MqSuccess를 보내더라도 경과 시간이 `-1`(0xFFFFFFFF)이 되어 1242로 끊긴다(`0x00C7B014`). McObjectiveSuccess 처리기 자체는 상태를 보지 않으므로, 자체 MqSuccess가 0건인 직접 원인은 **"내 팀" 판정(v151) 실패 또는 이 미션 객체가 그 패킷을 받지 않은 것**이고 둘 중 무엇인지는 정적으로 가르지 못한다(5절 관찰점 V1~V3).
4. **서버(GS+DLL)가 보낸 McObjectiveSuccess 필드는 클라이언트 성공 조건을 만족한다(정적 확인 + 실기 기록).** `+28 = 2`(클라이언트 미션 `+292` 초기값 1과 다름 → 단계 진행), `+36 = 1`, `+44 = 1`, `+48 = 1`(McTeamChanged 팀 키 1과 같음), 종류 30 목표는 클라이언트에서 `+40 = 1`(성공 판정을 막지 않음). `0x494170`의 종류 30 = 1 차이는 클라이언트 성공 판정과 무관(GS 쪽 "즉시 McUpdate" 생략뿐).
5. **MqSuccess가 통과해도 6200은 GS의 "주행 거리" 검사에 걸린다(정적 확인).** GS `0x006762D0`의 마지막 분기: 미션 정의 종류(`+620`)가 4·10이 아니면 `미션 중 주행 거리 ≥ max(0.7 × 기대 거리, 300)` 이어야 성공, 아니면 "position hack suspect" 로그 + `0x66C630`(실패, McFailed). MissionList 6000·6200은 MissionType 1이다. 하니스처럼 차를 세워 두면 성공이 아니라 실패가 온다. 시험 절차에서 반드시 주행해야 한다.
6. **목적지 표식의 위치는 클라이언트 캐시가 아니라 서버가 MrMakeMission에 싣는 `MOjtParamDest +36`의 DestinationItem 객체에서 온다(정적 확인 `0x00C92AE4`).** DB의 6000 행·목적지 627200012(DestList/DestShapeList 4점/DestGroupList)는 다 있다(DB 확인). HUD가 안 보인 것은 위 3번(상태 2 미진입)으로 설명되며(추론), 서버 쪽 결함 증거는 없다.
7. **`h_eatitem.cpp:192`의 지적은 맞다(정적 확인 + 실기 기록).** 정의 미션 ID는 GS 미션 객체 `+520`(= 정의 레코드 `+0`)이고, MrMakeMission `+32`로 나간다(실기 기록: `+32 = 6200`). 바꿀 방법은 4.2.

## 1. 미션 패킷 표 (627 기준)

방향: C→S = 클라이언트 송신, S→C = GS 송신. "차이"는 580 ↔ 627 와이어 차이와 현재 DLL 처리.

| 패킷 | 방향 | 627 본문(와이어 순서) | 580과 차이·DLL | 보내는 조건 | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| MqTalkNpc 0x10C4036B | C→S | u32 +20(기본값), 8B +24 NPC 키, u32 +32 | 같음 | NPC 클릭(`0x00692C34`, NPC +16≠0) 또는 선택 대화상자(`0x009413F0`, 키 −1, +32 = 선택 항목) | `packets\MqTalkNpc.md` | 정적 확인 |
| MrTalkNpc 0x10CC036C | S→C | u32, u8, 8B, u32, u8, u32 | 같음 | MqTalkNpc 응답 | 같은 문서 | 정적 확인 |
| MqMakeMission 0x225C051E | C→S | u32 +20, 8B, u8, u32, chk, u32, u32 | 같음 | MrTalkNpc 이후 클라이언트 | 같은 문서 | 정적 확인 |
| MrMakeMission 0x2268051F | S→C | `packets\MrMakeMission.md` 1~19; **+24 8B = NPC 키, +32 = 정의 미션 ID, +40 u8 = 미션 종류(MissionType), +60 = 목표 파라미터 객체 목록** | 끝 u32×3(C11), 팀원 원소(C10) — DLL 처리 | MqMakeMission 성공 | 클라 처리기 `0x00C8BC5D`, GS `0x006721C0` `v259[8] = mission[130]`(+520) | 정적 확인, 실기 기록(+32 = 6200/6000, +40 = 1) |
| MrMakeMissionFail 0x3A5D069B | S→C | u32, u8 사유, u32, u32, wstr | +12B(C12) | 생성 실패 | 같은 문서 | 정적 확인 |
| McSetAcceptTimeout | S→C | (변경 없음) | 같음 | 수락 대기 | 클라 `0x00C8F9EC` | 정적 확인 |
| MqAccept 0x0D03030E | C→S | u32 +20, f32 +40, 8B +32, u8 +24 수락, wstr 토큰 | 순서·토큰(B04) — DLL 처리 | 수락 대화상자 확인 `0x00C8E926`(수락 1); `0x00C8EAFC`·`0x00B05439`(0) | `packets\MqAccept.md` | 정적 확인 |
| MrAccept 0x0D0A030F | S→C | u32 +20, u32 +40, u8 +32, u32 +36, f32 +28, u8 +24 | 순서(C14) — DLL 처리 | 수락 결과. 클라는 `+24≠0`이면 Mission 객체(516B, `0x00C78DAB`)를 만들고 상태 1 | 클라 `0x00C8CA4E` | 정적 확인 |
| McTeamChanged 0x213104E1 | S→C | u32 미션, {u32 팀 키, u8}, 팀원 목록(TeamMember627) | 원소 +18B(C10) — DLL 처리 | GS `0x0067B370`(팀 키 = 팀 +8 번호, u8 = 팀 +12). **클라 Mission의 팀 맵은 이 패킷으로만 채워진다**(`0x00C8D43F`→`0x00C85AD7`; MrAccept가 Premission의 맵을 비움 `0x00C85AB3`) | 정적 확인 | 정적 확인, 실기 기록(키 1, 원소 1개) |
| MqStart 0x0AAB02CC | C→S | u32 미션 런타임 ID | 같음 | **클라 Mission 갱신 `0x00C7B098` 상태 1: 행동 객체(+328)의 준비 검사(slot +24)가 참이고 소유자(+356≠0)면 송신 후 slot +40(`0x00C7AC1F`: 시작 시각 +216, 상태 2)** | 정적 확인 | 정적 확인 |
| MrStart 0x0AB102CD | S→C | u32, u32 | 같음 | 클라 `0x00C7BEA2`: **+356 = 0(비소유 파티원)일 때만** 시작 처리(slot +40). 소유자는 자체 MqStart 시점에 이미 시작 | 정적 확인 | 정적 확인 |
| McUpdate 0x0D4B0313 | S→C | u32, u8, u32×6 | 같음 | 게이지·위치 갱신 | 클라 `0x00C7CF36` | 정적 확인 |
| McEvent 0x0A1D02B2 | C→S | u32, 8B(MD5), u8 type, u32 objIdx, 8B(MD5), type별 / **type 4: +72 8B** | type 4(B03) — DLL 처리 | type 4(아이템 먹기)는 objective 이벤트 12 → `0x00C83E0B`: **Mission 상태(+88) == 2일 때만** `0x00C84AAA` | 정적 확인 | 정적 확인 |
| McEatItemPoint 0x26850563 | S→C | `packets\McEatItemPoint.md` | 627 전용 — DLL 송신 | type 4 처리 | 클라 `0x00C85DDF` | 정적 확인, 실기 기록 |
| McTeamPoint / McUpdateTime | S→C | 같은 문서 | 627 전용 — DLL 송신 | 팀 2개 이상 / 콤보 10 | | 정적 확인 |
| **McObjectiveSuccess 0x41A60724** | S→C | u32 +20 미션, u32 +24 objIdx, u32 +28 **팀 단계 번호**, f32 +32 **팀 게이지**, u8 +36 **이 팀의 달성 여부**, u32 +40 **달성한 캐릭터 ID**, u8 +44 (GS 호출 인자 a4), **u32 +48 팀 키(627)** | +48(C09) — DLL 처리 | GS `0x0066D000`: 목표 상태가 바뀐 팀 또는 달성 팀에게 팀별 1개 | 2.1 | 정적 확인, 실기 기록 |
| **MqSuccess 0x11430397** | C→S | u32 +20 미션 런타임 ID, **f32 +24 게이지(Mission +260)**, **f32 +28 현재 게이지(Mission +264 암호화 값)**, **u32 +32 경과 ms(`0x00C7B014`: 상태 2·3이면 `tick − Mission+216`, 아니면 0xFFFFFFFF)** | 같음(GS 읽기 `0x0042A420`: u32 슬롯 4개 → +20/+24/+28/+32) | 2.2의 조건 | 정적 확인 | 정적 확인 |
| MrWaitSuccess 0x231F052D | S→C | u32 | 같음 | 파티 미션 대기. 클라 상태 5 | 클라 `0x00C7D030` | 정적 확인 |
| MrSuccess 0x114B0398 | S→C | `packets\MrSuccess.md` 1~16 | 끝 목록 4개(C13) — DLL 처리(빈 목록) | GS `0x0066B2D0` 경로(MqSuccess 성공) | 클라 `0x00C7D061` | 정적 확인(본문), 미확인(보상 표시) |
| McFailed 0x0CBC02F5 | S→C | 변경 없음 | 같음 | 실패(`0x66C630`) | 클라 `0x00C7EADB` | 정적 확인, 실기 기록 |
| MqGiveUp / McTimeout / MqAcceptCancel / McAcceptFail / McSetTimeout / McPartyReward | 양방 | 변경 없음 | 같음 | | `packets\*.md` | 정적 확인 |

보상: 별도 보상 패킷은 없다. 목표 보상(금액 +16, 시간 +20, SP +24)은 `0x0066D000` 안에서, 미션 보상은 MrSuccess 송신 경로(`0x006703C0`, SetMissionReward_Item·AddMission)에서 지급(`packets\MrSuccess.md`, 추론).

## 2. 클라이언트 쪽 판정

### 2.1 McObjectiveSuccess 처리기 `0x00C7BFCD` (this = 현재 Mission, `0x00C7C075 mov ecx,[ebp+var_2EC]`로 확인)

| 순서 | 검사 | 실패 시 | 근거 | 상태 |
| --- | --- | --- | --- | --- |
| 1 | `pkt+24 < 목표 수`(Mission +280..+284) | 아무것도 안 함 | `0x00C7C00C` | 정적 확인 |
| 2 | v151 = 팀 맵(Mission +20)에서 로컬 캐릭터 ID(`dword_118E8D8+12`)를 팀원 `+0`으로 가진 팀을 찾고(`0x00C85CB2`, 호출 `0x00C7C07B`) 그 팀 키 == `pkt+48` | "내 팀" 처리 전체 건너뜀(MqSuccess 없음) | `0x00C7C080`~ | 정적 확인 |
| 3 | `pkt+36 ≠ 0`이면 팀 점수표 갱신(`0x00C86FBB(+246, +48, +28)`) | | | 정적 확인 |
| 4 (v151일 때) | `pkt+36 ≠ 0`: 목표 slot +24(`0x00C92964`: +42 == 0이면 +41 = 1) | | | 정적 확인 |
| 5 | `Mission+292 ≠ pkt+28` 이면 v152 = 1, `+292 = pkt+28`, 모든 목표 중 `+41 == 0 && +40 == 0`인 것이 있으면 v152 = 0; `+22 == 새 단계`인 목표를 활성화(slot +28) | v152 = 0 | `0x00C7C6B5`~`0x00C7C766` | 정적 확인 |
| 6 | v152 && 튜토리얼 아님 → `MqSuccess` 생성(`0x00C7CDB3`) → `+20 = Mission+80`, `+24 = Mission+260`, `+28 = float(Mission+264)`, `+32 = 0x00C7B014()`(`0x00C7CE5C`) → 송신 `0x00C7CEAD` | v152 = 0이고 상태 3·`pkt+44 == 1`이면 상태 2로 | | 정적 확인 |

- `Mission+292` 초기값 1(Mission 초기화 `0x00C79546` 끝 `v87[73] = 1`), 초기 활성 목표 = `+22 ∈ {0,1}`(정적 확인).
- 목표 `+40` (기반 init `0x00C9263D`, 파라미터 `+13` 종류별): 종류 1·2(Dest) = 0, **종류 30 = 1**, 3 = 1 … → 종류 30 목표는 단계 완료만으로 성공을 막지 않는다. 목표 `+22 = 파라미터 +14`(= MissionOJTList.param1), `+23 = +15`(DestShapeList 열) (정적 확인).
- 종류 30 목표 클래스 생성: Mission 초기화 switch `case 29`(종류−1) → `0x00C86885`(144B) (정적 확인).

**10차 McObjectiveSuccess(실기 기록, `client-a.ndjson:2545`)**: `+20 = 56, +24 = 0, +28 = 2, +32 = 375.0f, +36 = 1, +40 = 12690, +44 = 1, +48 = 1`. 직전 McTeamChanged(128.1초, `:1180`) `+24 = 1`, 팀원 1명. → 조건 1·3·4·5·6은 만족(정적 판정). 조건 2는 팀원 `+0`이 로컬 캐릭터 ID인지에 달렸다(GS 팀원 원소 `+0`의 값은 이 분석에서 확인 못 함, **미확인**).

### 2.2 클라이언트가 MqSuccess를 보내는 조건 (질문 2 답)

모두 필요(정적 확인):
1. 패킷이 현재 Mission(`stage+136`, `0x00C8D9A9`이 `+80 == 미션 ID`로 찾음)으로 전달됨.
2. `objIdx < 목표 수`.
3. 로컬 팀 찾음 + `+48 == 팀 키`.
4. `+36 ≠ 0`.
5. `+28 ≠ Mission+292`(단계 진행).
6. 모든 목표가 `+40` 또는 `+41`이 1(종류 30은 `+40 = 1`; Dest는 성공 통지로 `+41`이 서야 함).
7. 튜토리얼 스테이지 아님(`byte_119135A == 0`).
- **목적지 도착·타이머·미션 상태는 송신 여부를 막지 않는다.** 그러나 상태가 2·3이 아니면 `+32 = 0xFFFFFFFF` → GS 1242(3절). 따라서 실질 조건에 "Mission 상태 2(클라이언트 자체 MqStart 이후)"가 더해진다(정적 확인).
- 완료 모드(`+15`/`+23`, DestShapeList 열)는 클라이언트 성공 판정에 쓰이지 않는다(위 경로에서 읽지 않음, 정적 확인). 서버 `0x68BF20`·`0x68BE10`에서만 "어느 팀이 달성했나"에 쓰인다(`native-mission-kind30.md` 2.3).

### 2.3 종류 19와 30에서 `0x66D000`이 갈리는 곳과 클라이언트 기대

| 위치 | 19(Deal) | 30 | 클라이언트 영향 | 상태 |
| --- | --- | --- | --- | --- |
| `0x66D000` "즉시 McUpdate" (`slot6 결과 && 0x494170 == 0`) | McUpdate(+24 = 1) 1회 송신 | 건너뜀 | McUpdate는 게이지/시간 표시 갱신(`0x00C7CF36`). 성공 판정과 무관 | 정적 확인 |
| McObjectiveSuccess 필드 | 같음 | 같음 | 차이 없음 | 정적 확인 |
| 목표 `+40`(클라) | 19 → 0(성공 통지 필요) | 30 → 1 | 30이 더 느슨함 | 정적 확인 |
→ 종류 30 처리에 서버 수정 필요 없음.

## 3. GS `MqSuccess` 처리기 `0x006762D0`의 끊김·실패 조건 (질문 3 답, 정적 확인)

this = 미션, 팀 = 보낸 캐릭터의 팀(`0x67A8F0`), S = `sub_745290(mission+644)`(시작부터 ms), C = `pkt+32`.

| 순서 | 조건 | 결과 | 문자열 줄 |
| --- | --- | --- | --- |
| 1 | 미션 상태(+612) < 4 | ForcedClose | 1156 "Mission state corrupted(4)" |
| 2 | 상태 > 4 | 무응답 | — |
| 3 | 팀 없음 | 무응답 | — |
| 4 | 팀 +48(모든 목표 완료, `0x66C5A0`이 세움) == 0 | ForcedClose | 1179 "Unexpected mission success packet" |
| 5 | S < 3000 && 거리(+656 float) > 500 && 정의 플래그(+660 & 3) ≠ 3 | ForcedClose | 1196 "Mission duration distrust" |
| 6 | 거리 > 100 && 플래그 ≠ 3 && `C × 0.001 < 거리 / 125` (450km/h 초과) | ForcedClose | 1218 |
| 7 | **`S > C + 2000` 또는 `S + 15000 < C`** | **ForcedClose** | **1242 "ElapsedTime Mismatched"** |
| 8 | 정의 플래그 &2: 게이지 0으로 / 아니면 소유자(`charId == 팀장`)일 때 `0x6797F0(pkt+28, pkt+24)`: `|팀 게이지 − pkt+24| > 2.0` | ForcedClose | Mission_Gauge.cpp 123 |
| 9 | 팀 게이지 ≤ 0.00005 (`0x679A80`) | `0x66C630` 실패(McFailed) | — |
| 10 | 미션 종류(+620) ∈ {4, 10} 또는 주행 거리 ≥ max(0.7 × (+836), 300) | 성공: 팀 +12 = 4, `0x67B190`(McTeamChanged), `0x66B2D0`(→ MrWaitSuccess/MrSuccess) | — |
| 11 | 그 밖 | "position hack suspect" + `0x66C630` 실패(McFailed) | — |

- 10차 주입 `{56,0,0,0}`: 1·4 통과(팀 +48 = 1은 DLL 목표 성공으로 섬), 7에서 C = 0 → 1242(실기 기록 `user_0001.log` 13:58:00과 일치). **하니스 문제로 판정.**
- 팀 게이지 초기값 = 정의 `+32`(MissionList.Int2 = 750) × 0.5 = 375.0 (`0x668C40` 27~31행, McObjectiveSuccess `+32 = 375.0f`와 일치, 실기 기록).

## 4. 서버(DLL/SQL)에서 고칠 것

### 4.1 미션 흐름: 고칠 것 없음(현재 증거 기준)
McObjectiveSuccess·MrAccept·McTeamChanged·MrMakeMission의 실기 바이트가 클라이언트 기대와 맞는다. 단, V1(5절)에서 팀원 `+0`이 로컬 캐릭터 ID가 아니면 그때는 서버(`0x494590` 원소 쓰기 또는 팀원 객체 채움) 수정 대상이 된다.

### 4.2 `h_eatitem.cpp:192` 정의 미션 ID (질문 6 답)

| 항목 | 값 | 상태 |
| --- | --- | --- |
| 정의 미션 ID 위치 | GS 미션 객체 `+520` (u32) = 정의 레코드 `+0` = MissionList.MissionID. `0x00668C40`: `this+520 = *def; this+524 = def; this+624 = 런타임 ID` | 정적 확인 |
| 같은 값의 와이어 | MrMakeMission `+32` (`0x006721C0`: `v259[8] = mission[130]`) | 정적 확인, 실기 기록 6200 |
| 지금 키 | MqMakeMission `+20` = 런타임 ID(= mission `+624`, 로그의 56) | 정적 확인 |
| 권장 수정(adapter-impl) | `0x00668C40`(thiscall `this=mission, a2=런타임 ID, a3=정의`, retn 8)을 우회해 호출 동안 스레드 지역 `t_def_mission = *(uint32_t*)a3`를 두고, `hook_base_init`(이 호출 안에서 `0x6684A0`→`0x68BA80`로 불림)에서 목표 객체 → 정의 ID 표에 기록. `hook_deal_make_param`은 `g_defs->find(정의 ID 표[objective], index)` 사용. 대안: `t_make_mission`(런타임 ID)로 GS 미션 표를 찾아 `+520`을 읽기(조회 함수 위치 미확인이라 비권장) | 추론(설계), 주소는 정적 확인 |
| 영향 | `MissionEatItem.txt`가 없는 지금은 기본 정의만 쓰므로 동작 변화 없음 | 실기 기록 |

### 4.3 SQL: 없음
6000(종류 1, param1 1, DestList 627200012, DestShapeList 1)·6200(종류 30) 행과 목적지 627200012(DestList 중심 `55.05 -183.68 29.20`, DestShapeList 4점, DestGroupList 1행), MissionNpcSlotList(627100001→6000, 627100045→6200) 모두 존재(DB 확인). 목적지 표식에 필요한 것은 GS가 MOjtParamDest에 넣는 DestinationItem이며 DLL `h_quest.cpp`가 627 꼬리 u16을 처리한다.

### 4.4 목적지 표식·HUD (질문 4 답)
- 표식 위치: MiObjectiveDest init `0x00C92AE4`가 `MOjtParamDest +36`(DestinationItem 객체)을 목표 `+56`에 보관, `+40` float, `+44` u8; DestinationItem `+16..+24` = 위치(다음 목적지로 넘어갈 때 `0x00C7BFCD`가 `flt_118C0A4`에 복사), `+48/+52` 형태(`0x00E1882A`), `+60` 목록을 `dword_118C940` 표에서 조회해 이름(+72) (정적 확인). 클라이언트 쪽 목적지 캐시(ID → 위치)는 쓰지 않는다(정적 확인, 이 함수 범위).
- 키 −1(정의 ID 주입)과 NPC 경유의 차이(정적 확인): MrMakeMission `+24/+28 == −1`이면 수락 창(ScMission `0x00941266`)을 열고, NPC 키면 `0x00C8DB30` 조건에서만 만들고 NPC 객체에서 이름·아이콘(+156, +276)을 가져온다(MrAccept `0x00C8CA4E` 끝). 키 −1이면 Mission 행동 객체 `+16`(NPC)이 비어 RideMissionAction 준비 검사(`0x00C9D98A`)가 바로 참 → 다음 프레임에 자체 MqStart가 나가야 한다.
- HUD가 그려지는 정확한 상태 조건은 **미확인**(UI 함수까지 못 감). Mission 상태 2 진입(`0x00C7AC1F`: 시작 시각·사운드·"미션 시작" 문구 `0x5319F3`)이 HUD 시작 시점으로 추론.

## 5. 검증 방법 (verifier)

### 5.1 원인 가르기 관찰점 (디버거, 클라이언트 analysis/noguard 같은 주소 기준 — noguard면 주소 재확인)
- **V0 (최우선)**: MrAccept 수신 직후 Mission 객체(`stage+136`)의 상태 word `+88`과 `0x00C7B098` 적중 여부. 기대: 적중, 상태 1 → 수 프레임 안에 `0x00C7B098`의 MqStart 생성(`sub_41F796` + MqStart vtable)과 송신, 상태 2. 안 되면 Mission 갱신이 돌지 않는 것 → 하니스(수락 창 우회) 원인.
- **V1**: `0x00C7C080`의 `al`(로컬 팀 찾음)과 `[ebp-0Ch]`(팀 키) vs `pkt+48`. al = 0이면 McTeamChanged 팀원 `+0`(GS 값)과 `dword_118E8D8+12` 비교 → 서버 팀원 원소 문제.
- **V2**: `0x00C7C6B5`/`0x00C7C766` 통과 시 `Mission+292`(1이어야), v152.
- **V3**: `0x00C7CDB3`/`0x00C7CEAD` 적중 = 클라이언트 자체 MqSuccess.

### 5.2 올바른 시험 절차(하니스 없이 또는 최소 주입)
1. 미션 NPC(6000 = 슬롯 627100001, 6200 = 627100045)에 차를 대고 클라이언트 UI로 대화(자체 MqTalkNpc). 주입이 필요하면 MqTalkNpc `{+20 0, +24 NPC 키(PcAddNpc의 u64), +32 0}` — 키 −1·정의 ID 방식은 쓰지 않는다.
2. 수락 창에서 수락 버튼(자체 MqAccept, DLL 로그 `MqAccept converted … accept 1`). MqAccept 바이트 조작 금지.
3. **MqStart를 주입하지 않는다.** 클라이언트가 스스로 보내는지 본다(V0). 기대: 자체 MqStart → GS MrStart/McUpdate/McTeamChanged.
4. 6000: 목적지 627200012(55.05, −183.68, 29.20)까지 실제 주행. 6200: 실제 주행하며 꾸러미를 먹는다(자체 McEvent type 4). 어느 쪽이든 **미션 중 주행 거리 ≥ 300**(GS 성공 조건 10), 평균 450km/h 미만, 시작 3초 뒤.
5. 기대 순서: McObjectiveSuccess(+28 = 2, +36 = 1, +48 = 팀 키) → 자체 MqSuccess(+32 = 경과 ms ≈ GS 경과, +24 = 375.0f) → MrSuccess(단독이면 바로, 파티면 MrWaitSuccess 후) → 화면 결과창, DB `AddMission` 행/소지금 +1310(6000) 또는 +1530(6200) 기준(레벨 배율 적용 전).
6. 끝까지 주입해야 한다면 MqSuccess `{u32 미션 런타임 ID, f32 375.0(0x43BB8000), f32 현재 게이지(같은 값 가능), u32 GS 시작 이후 ms(+0~+2000 범위)}` — 그래도 주행 거리 300 미만이면 성공이 아니라 McFailed가 정상이다.

### 5.3 GS 로그 판독
- `ElapsedTime Mismatched` = 1242(+32 문제), `Unexpected mission success packet` = 1179(목표 미완료), `Mission gauge mismatched` = 게이지, `position hack suspect` = 주행 거리 부족(실패, 끊김 아님).

## 6. 남은 불확실성 (영향 큰 순)
1. **클라이언트가 자체 MqStart를 왜 안 보냈는가**(V0). Mission 갱신(`0x00C7B098`)을 부르는 쪽과 수락 창 우회의 관계 미확인. 실기 V0로 가른다. 자체 MqStart가 UI 경로에서도 안 나오면 MrAccept `+36/+40`(실기 값 0/0, 클라 Mission `+212`/`+256`) 의미를 다시 봐야 한다 — 시간 제한 0이 즉시 만료·대기를 만들 수 있음(추론).
2. 팀 맵 판정(V1): GS 팀원 원소 `+0` = 캐릭터 ID인지 미확인.
3. GS 미션 종류별 기대 거리(+836) 출처와 단위 미확인 — 6000·6200의 성공 최소 주행 거리가 300보다 클 수 있다.
4. HUD 표시 조건(상태·UI 함수) 미확인.
5. MqSuccess `+28`(Mission +264 암호화 float)의 GS 쪽 쓰임(`0x679CC0`)은 따라가지 않았다.
