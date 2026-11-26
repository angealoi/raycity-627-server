# 미션 목표 종류 30(아이템 먹기) 기동 크래시 수정 명세 — GS `0x006684A0`

작성 2026-11-25, re-analyst. 대상: `native627\src\gs\h_eatitem.cpp`, `hook_table_eatitem.h`(구현은 adapter-impl/네이티브 구현자).
근거: 580 GS IDA DB 복사본(`%LOCALAPPDATA%\ray-re\db\GameServer.exe.i64` → scratchpad 복사본, idasql), `580server2\evidence\GameServer\pseudocode.ndjson.gz`, 원본 EXE 바이트(`580server\GS\GameServer.exe` = 작업 복사본 `server\GameServer\GameServer.exe`, 해당 주소 바이트 동일), 627 클라이언트 `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz`, 실행 DB `RC627H231127`(SELECT만).

## 0. 기존 문서·DLL 주석과 다른 점 (먼저 읽을 것)

1. **DLL의 `0x006870AA` 패치는 MissionOJTList 종류 30에 닿지 않는다(정적 확인).** `h_eatitem.cpp`·`hook_table_eatitem.h` 주석은 `0x00687000`을 "목표 팩터리(GetMissionOJTList 열 2 = 30)"라고 하지만, `0x00687000`은 `this = unk_96B858`(호출 `0x00673522 mov ecx, offset unk_96B858`)의 `+0x144..+0x148` 표(44바이트 원소, 레벨 차 범위 + 36바이트 목표 레코드)를 도는 **핸디캡 목표** 팩터리다. 이 표는 기동 `0x00682AC0`("reading handicap OJT / OJTLevelRatio")이 `0x006892E0`으로 **하드코딩 1행만** 넣는다: 레벨 차 (−255, −5), 종류 12(Speed). MqMakeMission(`0x006721C0` → `0x00673527`)이 레벨 차가 맞을 때 덤 목표 하나를 붙이는 용도다. DB의 종류 30이 이 표에 들어갈 길은 없다(정적 확인). 따라서 `0x6870AA` 패치는 무해하지만 죽은 코드다(지워도 되고 둬도 된다).
2. **미션 정의의 목표를 객체로 만드는 함수는 `0x006684A0` 하나다(정적 확인).** 호출자는 `0x00668C40`(미션 객체 초기화, 정의의 목표 벡터를 돎)과 `0x00668220`(덤 목표 1개)뿐이다. 실기 보고(`verify-20261125\native-stage9-live.md` 결함 1)의 진단 — "`0x6684A0` default가 int 3" — 은 맞다. 다만 보고는 경로를 "MqTalkNpc 처리기 → 0x668220"으로 적었는데, **기동 약 10초 뒤의 크래시는 GameSystem 주기 작업 `0x006DFF40`(vtable `0x008FDBA0` 슬롯, 미션 NPC 생성) → `0x00668C40` → `0x006684A0`** 경로다(아래 1.3, 정적 확인 + 실기 시점과 일치하는 추론).
3. `sql-quest-mission-extra.md`의 "목표 팩터리 `0x00688152`에서 int 3, 미션을 시작할 때만, 적재 때는 아님"은 틀렸다. `0x00688152`는 핸디캡 팩터리의 default이고, 실제로는 미션 NPC가 생성될 때(기동 직후 주기 작업) `0x00668B7D`에서 멈춘다(실기 확인 2/2, 정적 확인).

## 1. `sub_6684A0` (정적 확인)

### 1.1 형태
`int __cdecl sub_6684A0(counted_ptr* out /*arg_0*/, const uint8_t* record /*arg_4, 36바이트 목표 레코드*/)`, 끝 `0x00668BC9 retn`(cdecl, 호출자가 정리). 결과는 `*out`에 참조 1개를 가진 목표 객체(실패 시 0).

```
6684B0 8B 45 0C              mov eax, [ebp+0Ch]          ; record
6684B3 0F B6 08              movzx ecx, byte [eax]       ; kind     <- 패치 지점(9바이트)
6684B6 89 8D 54 FE FF FF     mov [ebp-1ACh], ecx
6684BC 8B 95 54 FE FF FF     mov edx, [ebp-1ACh]
6684C2 83 EA 01              sub edx, 1
6684C5 89 95 54 FE FF FF     mov [ebp-1ACh], edx
6684CB 83 BD 54 FE FF FF 1B  cmp dword [ebp-1ACh], 1Bh
6684D2 0F 87 9C 06 00 00     ja 0x668B74                 ; default
6684D8 8B 85 54 FE FF FF     mov eax, [ebp-1ACh]
6684DE 0F B6 88 10 8C 66 00  movzx ecx, byte [eax+668C10h]   ; 인덱스 표(28바이트)
6684E5 FF 24 8D CC 8B 66 00  jmp [ecx*4+668BCCh]             ; 점프 표
...
668B74 B9 01 00 00 00        mov ecx, 1      ; default, 종류 17·23·24 와 28 초과
668B79 85 C9 / 74 01
668B7D CC                    int 3           ; 실기 예외 주소
```
인덱스 표 `0x668C10`(종류−1 → 칸): `00 00 00 01 01 01 01 01 02 02 02 03 03 04 05 06 10 07 08 09 0A 0B 10 10 0C 0D 0E 0F`(28바이트, 바로 뒤 `0x668C30`은 다른 함수라 표를 늘릴 자리가 없다).

### 1.2 종류별 객체
모든 분기: `operator new(크기)` → 기반 생성자 `0x0066EA80`(MissionObjective) → vtable 대입 → **vtable 슬롯 5(+0x14) "init(record)"** 호출 → `0x00795050`으로 `*out` 대입.

| 종류 | 분기 주소 | 클래스 | vtable | 크기 | 슬롯 5 init | 슬롯 6 파라미터 객체 |
| --- | --- | --- | --- | --- | --- | --- |
| 1–3 | 0x6684EC | MiObjectiveDest | 0x8F9A20 | 0x70 | 0x68C3A0 | 0x68C6C0 |
| 4–8 | 0x6685CC | MiObjectiveThrill | 0x8F99E0 | 0x64 | 0x68C980 | 0x68CA30 |
| 9–11 | 0x668568 | MiObjectiveCollide | 0x8F9A00 | 0x6C | 0x68C800 | 0x68C890 |
| 12–13 | 0x668630 | MiObjectiveSpeed | 0x8F99C0 | 0x68 | 0x68CB10 | 0x68CBD0 |
| 14 | 0x668694 | MiObjectiveReturn | 0x8F99A0 | 0x64 | 0x68CCB0 | 0x68CCE0 |
| 15 | 0x6686F8 | MiObjectiveDrive | 0x8F9980 | 0x64 | 0x68CDB0 | 0x68CDE0 |
| 16 | 0x66875C | MiObjectivePhotoDest | 0x8F9960 | 0x70 | 0x68CEB0 | 0x68D190 |
| 18 | 0x66883C | MiObjectiveCondition | 0x8F9920 | 0x68 | 0x68D410 | 0x68D450 |
| **19 (0x13)** | **0x6688A0** | **MiObjectiveDeal** | **0x8F9900** | **0x70** | **0x68D530** | **0x68D580** |
| 20 | 0x668904 | MiObjectiveLuckyRain | 0x8F98E0 | 0x68 | 0x68D660 | 0x68D6A0 |
| 21 | 0x6687D8 | MiObjectivePhotoCar | 0x8F9940 | 0x68 | 0x68D2D0 | 0x68D320 |
| 22 | 0x668968 | MiObjectiveSkill | 0x8F98C0 | 0x64 | 0x68D780 | 0x68D7B0 |
| 25 | 0x6689CC | MiObjectiveMovChase(생성자 0x66E990) | 0x8F9A40 | 0x84 | 0x68D880 | 0x68D970 |
| 26 | 0x668A27 | MiObjectiveMovRunaway | 0x8F98A0 | 0x6C | 0x68DDF0 | 0x68DE60 |
| 27 | 0x668A8B | MiObjectiveMovSinkRun | 0x8F9880 | 0x70 | 0x68DFA0 | 0x68E010 |
| 28 | 0x668B04 | MiObjectiveMovOption | 0x8F9860 | 0x70 | 0x68E400 | 0x68E450 |
| 17, 23, 24, 0, 29 이상(30 포함) | 0x668B74 | — | — | — | — | `int 3` @ 0x668B7D |

(의사코드의 case 라벨 일부가 IDA 점프 표와 어긋나 있어, 위 표는 `switch_cases`·vtable 대입 명령으로 맞춘 것이다.)

### 1.3 0x668B7D에 이르는 경로
- **기동(실기 크래시 경로)**: GameSystem 주기 작업 `0x006DFF40`(vtable `0x008FDBA0`에서만 참조) — 미션 NPC 슬롯(`MissionNpcSlotList`)마다 `MissionNpc` 를 만들고 `0x006E06EF new(0x390)` → `0x00667D90`(Mission 생성자) → `0x006E0726 call 0x00668C40(mission, id, 정의)` → 정의의 목표 벡터(`정의+48..+52`, 36바이트 간격)를 돌며 `0x00668DFD call 0x006684A0` → 종류 30 → `0x668B7D int 3`. 6200~6202는 `MissionNpcSlotList`(627100045~47) 3행으로 슬롯에 걸려 있다(DB 확인). 그래서 플레이어 접속 없이 기동 직후 죽는다.
- **NPC 대화**: `MqTalkNpc` 처리기 `0x006E2900`(등록 `0x006DF3D7`) → 대상이 미션 NPC가 아닐 때(`+24 & +28 == -1`) `0x006E2A35 new Mission` → `0x006E2A6B call 0x00668220` → `0x0066823D call 0x00668C40` → `0x006684A0`(위와 같음) + 덤 목표 `0x00668220` 안 `0x006A0530`(어떤 표에서 확률로 다른 미션 정의의 목표 레코드 1개를 복사) → `0x006683AE call 0x006684A0`.
- MqMakeMission(`0x006721C0`)은 목표를 새로 만들지 않는다. 이미 만들어진 미션(`MissionNpc +84`)의 목표마다 슬롯 6을 불러(`0x006733DD` 부근 `call [vtbl+18h]`) 클라이언트용 파라미터 객체를 `MrMakeMission`에 싣고, 핸디캡 덤 목표만 `0x00687000`으로 만든다.

### 1.4 종류에 따라 갈리는 다른 곳(목표 객체가 만들어진 뒤)
| 위치 | 검사 | 종류 30일 때 | 상태 |
| --- | --- | --- | --- |
| `0x0068BA80` 기반 init(모든 init이 먼저 부름) | switch 1..28, default int 3 @ `0x68BD02` 영역 | DLL이 우회(`hook_base_init`, 레코드 사본의 종류를 0x13으로, 객체 +13은 30 유지) | 정적 확인(DLL 소스) |
| `0x00494170(kind)` | 1–11, 14, 16, 19–22 → 0, 나머지 → 1 | 1(Deal 19는 0) — `0x0066D000` 목표 성공에서 "즉시 시간 보상 McUpdate" 블록을 건너뛰고, `0x00679370`(팀별 누적 보상 합)에 포함 | 정적 확인, 의미는 추론 |
| `0x00677DA0` | `kind == 20` 후 LuckyRain 캐스트 | 해당 없음 | 정적 확인 |
| `0x00677FC0` | `kind == 19` 후 Deal 캐스트(거래 진행) | 해당 없음 → 거래로 우연히 진행되지 않음 | 정적 확인 |
| `0x0066A7F0`, `0x00677400` | Dest/PhotoDest/MovSinkRun/MovChase로 `_RTDynamicCast`, null 검사 있음 | Deal 객체 → null → 건너뜀 | 정적 확인 |
| `0x006721C0` `0x006733F4` | `param+13 == 10 && param+38 == 4` 이면 보상 배율 생략 | 해당 없음(배율 적용) | 정적 확인 |
| `0x00668C40` | `*record == 25` | 해당 없음 | 정적 확인 |

## 2. 627에서 종류 30

### 2.1 클라이언트 (정적 확인)
- 627 클라이언트의 미션 목표 클래스는 580의 16종 + `MiObjectiveEatItemPoint` 1종(RTTI 전수, 의사코드에서 다시 셈: MiObjective* 17개). 종류 값 30은 클라이언트가 목표 객체 `+21`의 바이트를 30과 비교한 뒤 `MiObjectiveEatItemPoint`로 캐스트하는 곳에서 읽힌다: `0x00C866C5`(미션에 종류 30 목표가 있나), `0x00C86727`(진행 `+124` / 목표 `+52` 읽기), `0x00B06ED7`(지점 목록 `+112`, 48바이트 원소, 미션 상태 `+88 == 2`일 때 지점 표시), `0x00861711`(UI `"%d / %d"` = `+124 / +52`). 생성자 `0x00C86885`(vtable 대입).
- **진행 판정은 서버가 한다.** 클라이언트는 지점 아이템을 먹으면 `McEvent{type 4, objIdx, …, +72 8B 아이템 오브젝트 ID}`를 보내고(`0x00C84AAA`, 호출 `0x00C83E0B`), 서버의 `McEatItemPoint`(0x26850563) 처리기 `0x00C85DDF`가 점수를 목표 `+124`에 반영한다. 목표 달성은 서버의 `McObjectiveSuccess`, 미션 성공은 기존 `MqSuccess`/`MrSuccess` 흐름(`analysis-v2\60-server627-spec\features\13-mission-team-eatitem-time.md` 1절, `50-diff-580-627\mission\README.md`). `PqEatItem`류(필드 럭키 스팟 `GoqEatLuckySpot` `0x006E3180`)와는 **별개 패킷**이다 — 미션 지점은 McEvent type 4로만 온다(정적 확인, 위 문서).
- 클라이언트 목표 데이터(지점 목록·목표 점수)는 서버가 `MrMakeMission`에 싣는 파라미터 객체 `MOjtParamEatItemPoint`(0x56B0081E)에서 온다. DLL이 이미 만든다(`hook_deal_make_param`, `param_write` → `eat_param_write_tail`).

### 2.2 DLL에 이미 있는 것 (정적 확인, `h_eatitem.cpp`)
- `0x0068BA80` 우회(종류 30 → 사본 0x13으로 기반 init, 객체 종류 30 유지), `0x0068D580`(MiObjectiveDeal 슬롯 6) 우회 → 종류 30이면 `MOjtParamEatItemPoint` 생성 + 목표별 상태(`g_states[objective]`) 생성, `0x006721C0`(MqMakeMission) 우회로 미션 ID를 스레드 지역에 기록, `0x00675790`(McEvent) 우회로 type 4 점수 → `McEatItemPoint`/`McTeamPoint`/`McUpdateTime` 송신 → 목표 점수 도달 시 `0x0066D000`(목표 성공). 
- **빠진 것은 `0x006684A0` 하나다.** 그래서 DLL의 종류 30 처리 전체가 Deal 클래스(슬롯 5 = `0x68D530`, 슬롯 6 = `0x68D580`)를 전제하고 있는데, 실제 생성 지점이 Deal을 만들지 않고 죽는다.

### 2.3 MissionOJTList 종류 30 행의 열 의미
레코드 배치: 기동 적재 `0x0067E950`이 행 객체(`+20`부터 8바이트 간격 열)를 36바이트 레코드로 옮긴다(정적 확인): `+0 = 열2`, `+1 = 열3`, `+2 = 열12`, `+4..+32 = 열4..11`(dword). 프로시저 `GetMissionOJTList`(작업 폴더 `quest-mission-sample627.sql` 141행)의 열 순서 = 표 열 이름.

| 표 열 | 6200/6201/6202 값 | 프로시저 열 → 레코드 | 580 서버의 사용 | 종류 30에서의 의미 | 상태 |
| --- | --- | --- | --- | --- | --- |
| MissionID | 6200/6201/6202 | 인자 | 정의 키 | — | 정적 확인 |
| seq | 0 | 열1, 읽지 않음 | ORDER BY로 목표 인덱스(객체 +12)를 정함 | 목표 인덱스 0 (McEvent objIdx, DLL 정의 조회 키) | 정적 확인 |
| taskId | 30 | 열2 → +0 | 종류 → 객체 +13 | 아이템 먹기 | 정적 확인 |
| param1 | 1 | 열3 → +1 | 객체 +14 (파라미터 객체 +14로 클라에 감, `0x68BD90`) | 미확인(종류 1에서도 1) | 정적 확인(배치)/미확인(의미) |
| param2 | 0 | 열4 → +4 | Deal init: 객체 +96(바이트) | 쓰이지 않음(종류 30은 Deal 진행 경로를 안 탐) | 정적 확인 |
| param3 | 0 | 열5 → +8 | Deal init: 객체 +100 | 위와 같음 | 정적 확인 |
| param4 | 0 | 열6 → +12 | Deal init: 객체 +104 | 위와 같음 | 정적 확인 |
| rewardGauage | 0 | 열7 → +16 | Deal init: 객체 +108 | 위와 같음 | 정적 확인 |
| rewardMoney | 1530/2520/3950 | 열8 → +20 | 기반 init: 객체 +16·+40 float(보상 값), MqMakeMission에서 레벨 비율로 조정(`0x6733F4`~`0x673424`) | 목표 보상 금액 | 정적 확인(배치), 의미 추론 |
| rewardTime | 0 | 열9 → +24 | 객체 +20 = 값×1000; 목표 성공 시 미션 시간 `+648`(v19[162])에 더함(`0x66D000`) | 시간 보너스 없음 | 정적 확인 |
| rewardSp | 0 | 열10 → +28 | 객체 +24; 목표 성공 시 `0x533B80(…, 2, 값×배율)`로 지급 | 없음 | 정적 확인(호출)/추론(SP) |
| DestList | 0 | 열11 → +32 | 객체 +28(목적지 ID, 목적지 종류에서 사용) | 없음 | 정적 확인 |
| DestShapeList | 1 | 열12 → +2 | 객체 +15 = **달성 모드**: 0 팀장만, 1 모든 팀 표시, 2 모든 멤버, 그 밖 = 먹은 사람 팀만(`0x68BF20`, `0x68BE10`) | 1. DLL은 모드 1은 그대로 두고 0·2를 성공 호출 동안 3으로 바꾼다 | 정적 확인 |

## 3. 구현안

### 권장안 (a): `0x006684A0`에서 종류 30을 MiObjectiveDeal 분기로 보낸다
`0x006870AA` 패치와 같은 기법. 종류 값을 switch 변수에 저장하는 두 명령을 스텁 호출로 바꾼다. 레코드는 그대로이므로 Deal init(`0x68D530`) → `0x68BA80`(DLL 우회)이 종류 30을 처리하고 객체 +13은 30으로 남는다.

| 항목 | 값 | 상태 |
| --- | --- | --- |
| 패치 주소 | `0x006684B3` (9바이트, 명령 경계 `0x6684B3`/`0x6684B6`/`0x6684BC`) | 정적 확인 |
| 원래 바이트 | `0F B6 08 89 8D 54 FE FF FF` (`movzx ecx, byte [eax]` / `mov [ebp-1ACh], ecx`) | 정적 확인(원본·작업 복사본 동일) |
| 새 바이트 | `E8 <rel32 = stub − 0x6684B8> 90 90 90 90` | — |
| 스텁 | `movzx ecx, byte ptr [eax]` / `cmp ecx, 30` / `jne keep` / `mov ecx, 13h` / `keep: mov dword ptr [ebp-1ACh], ecx` / `ret` | — |
| 보존 조건 | `eax` = 레코드(바꾸지 않음), `ebp` = `0x6684A0`의 프레임(스텁은 프레임을 만들지 않음), 플래그는 다음 명령(`0x6684BC mov edx, [ebp-1ACh]`)이 쓰지 않음, `ecx`는 원래도 종류 값으로 덮이고 `0x6684DE`가 다시 씀. `esp`는 `sub esp,1ECh` 아래라 `call`의 반환 주소가 지역 변수를 건드리지 않음 | 정적 확인 |
| 결과 | 종류 30 → 인덱스 18 → 표 칸 `0x668C22` = 08 → `jmp [0x668BEC]` = `0x6688A0` → `new(0x70)` MiObjectiveDeal, `call [vtbl+14h]` = `0x68D530(record)` | 정적 확인 |
| 함께 넣을 확인 | `RC627_EXPECT(kMissionObjKindLoad, 0x6684B3, 0x0F,0xB6,0x08,0x89,0x8D,0x54,0xFE,0xFF,0xFF)`, `RC627_EXPECT(kMissionObjBound, 0x6684CB, 0x83,0xBD,0x54,0xFE,0xFF,0xFF,0x1B,0x0F,0x87,0x9C,0x06,0x00,0x00)`, 점프 표 칸 `RC627_EXPECT(kMissionObjDealCase, 0x668BEC, 0xA0,0x88,0x66,0x00)`, 인덱스 표 칸 `RC627_EXPECT(kMissionObjDealIndex, 0x668C22, 0x08)` | 정적 확인(바이트) |

**설치 단위**: `install_eatitem()` 안, `0x6870AA` 패치 옆에 같은 스위치(`mission_eat_item`)로 넣는다. `0x6684B3` 패치와 `0x68BA80` 우회는 **반드시 함께**(둘 중 하나라도 실패하면 둘 다 안 넣는 편이 낫다: `0x6684B3`만 들어가면 크래시가 `0x68BA80` default로 옮겨갈 뿐이다). 스위치가 꺼진 배치에서 종류 30 행이 DB에 있으면 여전히 기동 크래시이므로, 설치 로그에 "kind 30 objective rows need mission_eat_item" 경고를 남기거나 스위치와 무관하게 이 두 지점(생성 + 기반 init)만은 항상 설치한다. 프로젝트 규칙상 스위치를 끄는 운용은 없으니 후자를 권한다(추론, 구현자 판단).

`0x6870AA` 패치: 핸디캡 표는 종류 12 고정이라 도달 불가(정적 확인). 남겨도 무해하나 주석의 "MissionOJTList의 목표 팩터리"를 "핸디캡 덤 목표 팩터리(하드코딩 종류 12, 종류 30 도달 불가)"로 고칠 것.

#### 진행·완료 경로(권장안 적용 후, DLL 기존 코드와의 연결)
1. 기동 주기 작업 `0x6DFF40` → `0x668C40` → `0x6684A0`(패치) → Deal 객체 + `0x68D530` → `0x68BA80`(DLL `hook_base_init`, 로그 `eat item: objective of kind 30 built (mode 1)`). 객체: vtable `0x8F9900`, +12 인덱스 0, +13 = 30, +15 = 1.
2. 클라이언트 MqTalkNpc → MrTalkNpc(미션 키) → MqMakeMission(`0x6721C0`, DLL `hook_make_mission`이 패킷 +20 미션 ID를 기록) → 목표마다 슬롯 6 `0x68D580`(DLL `hook_deal_make_param`) → `MOjtParamEatItemPoint` + `g_states[objective]` 생성 → `MrMakeMission`에 실림.
3. MqAccept/MqStart → 미션 상태 4(진행).
4. 클라이언트 McEvent type 4 → `0x675790`(DLL `hook_mc_event`) → **진행 카운트 증가는 여기(DLL `eat_event` → `eat_item`)** → `McEatItemPoint`(팀마다), 팀 2개 이상이면 `McTeamPoint`, 콤보 10마다 `McUpdateTime`.
5. 목표 점수 도달 → DLL이 `0x66D000(mission, conn, objective, 1)` 호출 → `McObjectiveSuccess`, 보상(+16 금액·+20 시간·+24 SP), 모든 목표 성공이면 기존 미션 성공 흐름 → `MqSuccess`(`0x6762D0`)/`MrSuccess`.
   - 종류 30은 `0x494170`에서 1이라 `0x66D000`의 "즉시 시간 보상 McUpdate" 블록을 건너뛴다(Deal 19는 탄다). 그 블록은 파라미터 객체 슬롯 6을 다시 부르는 곳이라, 건너뛰는 편이 DLL 상태 관리에도 단순하다. 627 원래 규칙은 모름(추론). 바꾸려면 `0x494170` 패치가 필요하나 권하지 않는다.

### 대안 (b): DLL에서 새 목표 클래스(MiObjectiveEatItemPoint 서버판)를 만들어 `0x6684A0` default에서 생성
- `0x668B74`(10바이트 `B9 01 00 00 00 85 C9 74 01 CC`)를 `jmp stub`으로 바꾸고, 스텁이 `[ebp+0Ch]` 레코드의 종류가 30이면 DLL 팩터리(크기 ≥ 0x70, `0x66EA80` 기반 생성자, DLL vtable = Deal vtable `0x8F9900` 8칸 복사 + 슬롯 5·6 교체)를 불러 `[ebp-2Ch]`류 지역에 넣고 `0x6688DF`(Deal 분기의 공통 꼬리: init 호출·`0x795050`) 로 합류, 아니면 원래 `int 3`.
- 장점: Deal과 객체 클래스가 갈려 RTTI로 구분 가능. 단점: `0x68D580` 우회·`0x68BA80` 우회·`hook_deal_make_param`의 종류 검사를 새 vtable로 옮겨야 하고, `_RTDynamicCast`가 DLL 클래스의 RTTI를 요구하는 곳(현재 Deal 캐스트는 `kind==19` 뒤에만 있어 해당 없음)에 위험이 생긴다. 이득이 없으므로 **채택하지 않는다**.

### 대안 (c): SQL만으로 크래시 회피(임시)
- `MissionNpcSlotList`의 6200~6202 3행(슬롯 627100045~47)을 빼면 `0x6DFF40`이 이 미션을 만들지 않는다(추론: 슬롯 행이 생성 대상). 단 `0x668220`의 덤 목표(`0x6A0530`)가 6200~6202의 목표를 복사할 수 있는지는 미확인(아래 6-2). 기능을 끄는 것이라 프로젝트 목표와 맞지 않음 — 권장안이 안 될 때만.

## 4. 같은 유형(종류 switch + default `int 3`)의 다른 크래시 후보

IDA `switch_tables` 전수에서 default 블록 12바이트 안에 `int 3`이 있는 switch(정적 확인):

| 함수 | 무엇 | 다루는 종류 | 627 전용 값이 들어올 수 있나 | 상태 |
| --- | --- | --- | --- | --- |
| `0x006684A0` | 미션 정의 목표 생성 | 1–16, 18–22, 25–28 | **30 → 크래시(이 명세)** | 실기 확인 |
| `0x0068BA80` | 미션 목표 기반 init | 같음 | 30 → DLL 우회로 해결됨 | 정적 확인 |
| `0x00687000` | 핸디캡 덤 목표 | 같음 | 표가 하드코딩 종류 12 → 없음 | 정적 확인 |
| `0x0068C980` | Thrill init 하위 switch | 4–8 | Thrill 클래스(종류 4–8)에서만 불림 → 없음 | 정적 확인 |
| `0x00696010` | `Quest` vtable `0x8FB8EC` 슬롯 5(퀘스트 목표 객체 생성) | 2–6, 8–44 (1·7·45 이상 → `int 3` @ `0x697717` 영역) | 627 클라이언트의 QuObjective* 클래스 39종 = 580 GS 39종(이름 전수 비교) → **627 전용 퀘스트 목표 종류는 없음**. DB `QuestOJTList.tinyint4`(레코드 +4 = 종류, 적재 `0x69D320` 정적 확인) 값: 1(1행), 2, 3, 5, 14, 18, 23, 24, 28, 29, 42. 종류 1 행은 QuestID 12뿐이고 12는 `RC_GetQuestList`에 없어 적재되지 않는다(목표는 퀘스트 행마다 `GetQuestOJTList`로 읽음) → 현재 데이터로는 안전 | 정적 확인 + DB 확인 |
| `0x004A8EF0` | 스킬 ID 701–1303 계열 | — | 미션·퀘스트 무관(스킬 영역은 별도 명세 `native-e19-e21-skills.md`) | 정적 확인(형태만) |
| `0x00795C60` | 값 1–5 (`this+400`) | — | 미션·퀘스트 무관 | 정적 확인(형태만) |

- 미션 목표 종류를 if 문으로 보는 곳(`0x494170`, `0x677DA0`, `0x677FC0`, `0x668C40`, `0x6733F4`)은 default가 크래시가 아니다(1.4 표).
- 한계: 점프 표가 없는 작은 switch·if 사슬 끝의 `__debugbreak`는 이 전수에 안 잡힌다. 미션 쪽 `+0Dh` 종류 읽기(`0x5F0000–0x700000`)를 훑은 범위에서는 위 외에 종류에 따른 `int 3`을 찾지 못했다(정적 확인, 범위 한정).
- 데이터 위생: QuestOJTList QuestID 12(종류 1)는 나중에 누가 퀘스트 12를 `RC_GetQuestList`에 넣으면 그 퀘스트를 가진/받는 캐릭터에서 `0x696010` 크래시가 난다(추론). sql-impl이 지우거나 종류를 바꾸는 것을 권한다(백업 후).

## 5. 검증 방법(verifier)
1. DB 그대로(종류 30 3행 있음, 현재 상태) 7종 기동 → GS 준비 후 30초 이상 생존, 새 `.dmp` 없음, `rc627_gs.log`에 `eat item: objective of kind 30 built (mode 1)`가 기동 약 10초 무렵 1~3회(미션 NPC 생성 시점). 이 로그가 안 나오면 `0x6DFF40`이 6200~6202를 아직 안 만든 것(슬롯 가중치 추첨) — 몇 분 더 관찰.
2. 6200~6202 NPC(`MissionNpcSlotList` 627100045~47 슬롯 위치)에 MqTalkNpc → `MrTalkNpc +24 = 1`; MqMakeMission → `MrMakeMission`에 `MOjtParamEatItemPoint`(0x56B0081E) 원소, GS 로그 `eat item: mission 6200 objective 0: … spot(s), target …`.
3. 수락·시작 후 지점 먹기 → 클라이언트 `McEvent type 4` 송신, 서버 `McEatItemPoint`(0x26850563) 수신, 화면 `"%d / %d"` 증가(`0x861711`), 목표 도달 시 `McObjectiveSuccess` → `MrSuccess`, 보상 금액 1530/2520/3950 기준.
4. 회귀: 종류 1·6·14 미션(6000 등)이 그대로 생성·진행(로그에 종류 30 아닌 목표는 DLL 로그가 없어야 함), `MrTalkNpc` 정상.
5. 정적 검사: 패치 후 메모리에서 `0x6684B3` = `E8 xx xx xx xx 90 90 90 90`, `tools\check_hooks.py` 통과(새 EXPECT 4개).

## 6. 남은 불확실성 (영향 큰 순)
1. **`hook_deal_make_param`의 상태 생성 조건**: 상태(`g_states`)는 MqMakeMission 처리 중(`t_in_make_mission`)에만 만들어진다. 미션 NPC가 만든 미션은 MqMakeMission에서 슬롯 6이 불리므로 맞물린다(정적 확인 `0x6733DD`). 그러나 `0x006E2900`의 "새 미션" 분기(MissionNpc가 아닌 대상)에서 만든 미션이 MqMakeMission 없이 진행되는 경로가 있다면 McEvent type 4가 `no state for this objective`로 거절된다. 실기: 3단계에서 GS 로그에 이 문구가 나오는지.
2. **`0x00668220`의 덤 목표(`0x6A0530`)** 가 어느 표에서 어떤 미션의 목표를 고르는지 미확인. 6200~6202의 목표가 다른 미션의 덤 목표로 복사되면(권장안으로 크래시는 없음) DLL 정의 조회가 (다른 미션 ID, 마지막 인덱스)로 되어 기본 정의(40지점, 300점)가 쓰인다. 실기: 다른 미션의 `MrMakeMission`에 `MOjtParamEatItemPoint`가 섞이는지.
3. 종류 30의 `0x494170` = 1 취급(즉시 시간 보상 생략, 팀별 누적 보상 포함)이 627 원래 규칙과 같은지 모름(추론). rewardTime이 0이라 현재 데이터에서는 차이가 보상 계산 시점뿐.
4. `param1 = 1`(객체 +14)의 종류 30에서의 의미 미확인. 클라이언트는 파라미터 객체 +14로 받는다.
5. 대안 (c)의 "슬롯 행을 빼면 6DFF40이 만들지 않는다"는 추론(슬롯 → 정의 조회 순서만 읽음).
