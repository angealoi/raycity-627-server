# rc627ra.dll 0.3.0 — RaceAgent 와이어 변환 + 627 기능 (5단계)

표기: `정적 확인` = 원본 EXE 바이트(capstone) 또는 IDA 의사코드에서 직접 읽음, `단위 확인` = 서버 프로세스 없이 실행한 시험, `실기 확인` = 627 클라이언트로 봄, `추론`, `미확인`.

**실기 상태**: 0.1.0(와이어 변환 5종)은 2클라 레이스 완주·PcRaceVictoryInfo·PcRaceResult 수신까지 실기 통과(`verify-20261125\native-stage2-live.md` G1–G5). **0.2.0에서 더한 것은 전부 실기를 돌리지 않았다.** 아래 "한다"는 말은 코드가 그렇게 짜여 있고 단위 시험이 통과한다는 뜻이다. `WORK\server\`에는 배치하지 않았다(산출물 `dist\ra\rc627ra.dll`, 배치는 통합 담당).

## 0. 0.3.0 (2026-11-25) — 골인 거부 판정, 진단, H05

명세·근거 전문: `WORK\specs-20261125\native-ra-goalin.md`. **0.3.0은 실기를 돌리지 않았고 `WORK\server\`에 배치하지 않았다**(배치본은 0.2.0).

- **골인 거부(`Checkpoint mismatched … final-checkpoint:0, cur:-1`)는 DLL 탓이 아니라 하니스 탓이다.** 같은 줄이 0.1.0 때(02:45:37, 03:40:37)도 났다(`실기 확인`, `race_0001.log`). 따라서 아래 "실기 상태"의 0.1.0 "완주"는 RA가 골인을 인정한 완주가 아니다. 골인 처리기 `0x00446C60`은 골인을 `0x004458B0(방, cid, lap = 방+433 + 1, cp 0, &이전cp)`로 검증하고, 그 함수의 랩 규칙은 `lap <= 항목 랩 + 1`이다(`정적 확인`). 5차 실기의 방+433은 4(클라이언트가 보낸 `laps_request [4]`)였는데 하니스는 랩 0–3만 보냈다. 랩 0..방+433을 전부 보내야 한다.
- **580 원래 동작**: `0x004458B0`은 결과 항목을 방+496에서 빼낸 뒤 통과했을 때만 다시 넣는다. 거부된 체크포인트·골인은 그 레이서의 결과 항목을 지운다(순위·보상 없음). 골인 처리기는 거부해도 멤버를 완주 상태로 바꾸고 레이스를 끝낸다. `race_exp … 0 entries`는 이것 때문이고 경험치 훅의 순회는 맞다(`정적 확인`).
- 0.3.0 변경:

| 항목 | 지점 | 내용 |
| --- | --- | --- |
| 골인 진단 로그 | `0x00446D09` `E8 A2 EB FF FF`(`call 0x004458B0`) 호출 대상 교체, 스위치 없음 | 인자·반환 그대로. `goal_in: #n character C accepted (…)` / `goal_in: REFUSED … needs an accepted checkpoint of lap L first, the last accepted one is lap X checkpoint Y …` |
| `race_exp` 로그 | `h_result.cpp` | `N entries (M finished), K with experience` |
| H05 OcParamMovCar | `0x004F197A` 디투어 | 슬롯 42–47 레코드는 읽고 버린 뒤 `0x004F19EA`(다음 레코드), 48 이상은 함수 출구. 627 판독기 `CL627 0x0044D0A3`이 같은 스트림에 48칸임을 `정적 확인` |

- 기동 로그: `version=0.3.0`, `ready: 23 patches applied`.
- H05의 나머지: `0x004A9170`은 슬롯 ≥ 42를 이미 건너뛴다(`0x004A9238`, `정적 확인`) — 넘치거나 멈추지 않는다. 캐시 48칸 확장과 OcParamCar의 627 형식은 하지 않았다.
- E18: `CL627 0x00D5E8AD`는 빈 함수, `0x0040BCF6`은 `u32 글자수 + UTF-16`이다. RmObject 기반 본문 = WSTR 이름(+12) + u32(+40)(`정적 확인`). 블롭 머리(클래스 선택 `0x00458ACE`)와 값의 의미는 여전히 `미확인`이라 보내는 코드는 없다.
- 채널 3: `dist\ra-data\channel.xml`에 임의 정의를 더했다(채널 2 값 복사, RaceType 5). `tools\gen_ra_data.py`는 이 파일을 만들지 않는다(손으로 생성, `report.txt` 끝 절 참고).
- 시험: `ra_tests` 466 + 기능 154, `ra_image_test` 115, `check_hooks_ra` 70곳(디투어 9, 검사 61). 아래 6절의 숫자는 0.2.0 때 것이다.

## 1. 0.2.0에서 더한 것 한눈에

| 항목 | 스위치(개발용) | 상태 | 요약 |
| --- | --- | --- | --- |
| 보상 카드 없는 방(방+470=0)의 결과 화면 | `no_choice_result` | 구현, 단위 확인 | PcRaceVictoryInfo 뒤 5초에 PcRaceResult가 나가게 함 |
| 기능 36 경기 경험치 | `race_exp` | 구현, 단위 확인 | 결과 항목 +68/+72 = (RP합)×3 / ×2 (임의) |
| E13·기능 04 매치 보상 선택 | `match_reward` | 구현, 단위 확인 | 클래스 2개 + 처리기 + 선택 반영 (규칙 임의) |
| E17 방 SP | `room_sp` | 구현, 단위 확인 | 체크포인트 1등 통과자에게 PcRoomIncreaseSp 10 (임의) |
| E16 PvE 팀 순위 | `pve_team_rank` | 구현, 단위 확인. **580 스크립트로는 도달하지 않음** | PcPveRank 방송 뒤 PcPveTeamRank (임의) |
| E18 방 객체 | `room_objects` | **부분**: 패킷 클래스 2개 등록 + 송신 함수만. 보내는 곳 없음 | Rm 객체 본문을 끝까지 못 읽음(7절) |
| I07 int3 2개 | `file_write_trap` | 구현, 단위 확인 | `CC` → `90` |
| I02 SetSystemTime | `system_time` | 구현, 단위 확인 | 호출 2곳 제거(반환 1) |
| I09 PqCheatCode | 없음(상시) | 구현, 단위 확인 | 요청을 해제하고 무시 |
| G07·G08 (RA) | `decode_guard` | 구현, 단위 확인 | OcParamCar 126칸 / OcParamMovCar 42칸 상한 |
| H05 (RA `0x004B73F0`) | – | **부분(0.3.0)**: OcParamMovCar 슬롯 42–47 읽고 버리기 | 그 함수에는 42 상수가 없다(7절). 캐시 확장은 하지 않음(0절) |
| RA 데이터 파일 | – | 부족 목록 + 생성 스크립트 | 5절 |

기동 로그(`log\rc627_ra.log`): `rc627ra ready: 23 patches applied`(0.2.0은 22, 0.1.0은 6). 방 처리기 표가 만들어진 직후 `init ring: 4 entries`와 `reg: class '…' registered` 6줄, `reg: GameRace handler … registered for 'PqRaceChooseMatchReward'` 1줄이 나와야 한다.

## 2. 결과 화면 전이 문제 (우선순위 1)

### 2.1 사실

- 627 클라이언트 결과 상태 기계 `CL627 0x00C0B4B8`(`정적 확인`, IDA `par\ng-a`):
  - 상태 8(`case 7`): RaceGame+480(보관한 결과 패킷)이 생기면 상태 9.
  - 상태 9: 2000ms 뒤 상태 10. 상태 10 진입 함수 `0x00C085DC` `case 9`는 보관 패킷이 **PcRaceVictoryInfo여야** 정상 경로로 간다(아니면 공통 꼬리를 건너뛰고 반환 — 그 뒤 동작 `미확인`).
  - 상태 10: 1000ms 뒤 상태 11.
  - 상태 11(`case 10`): 보관 패킷의 opcode(+16)가 `dword_1188454`(= PcRaceVictoryInfo 등록값, `0x010520BF`)가 **아니어야** 상태 12(결과 화면)로 간다. 시간 초과 분기는 없다.
  - PcRaceVictoryInfo 처리기 `0x0055512A`와 PcRaceResult 처리기 `0x005552AB`는 같은 함수 `0x00555319`를 부른다(`정적 확인`). 그 함수가 RaceGame+480에 패킷을 보관한다는 것은 `core-flow-3way.md` 4절 인용(이번에 `0x00555319` 본문은 읽지 않음).
- 580 RA `endRaceGame 0x004426B0`(`정적 확인`, 바이트):
  - PcRaceVictoryInfo(vtable `0x00792108`)를 방송한 뒤, 방+470 ≠ 0이면 PcRaceResult(vtable `0x007920F0`)를 새로 만들어 방+400에 두고 카드 흐름(타이머 6204 8초 → 6205 3초 → `0x00443F10`이 방+400 방송).
  - **방+470 = 0이면 `0x00442C5D`의 `call 0x005C3A20`이 같은 PcRaceVictoryInfo 패킷을 방+400에 넣고**, `0x00442C68`의 `call 0x00443DE0`이 전원을 즉시 확정한 뒤 `0x00443F10`이 그 패킷을 **다시 방송**한다. 즉 클라이언트는 VictoryInfo를 두 번 받고 PcRaceResult는 받지 못한다. (기존 문서 `50-diff-580-627\race\unresolved.md` 1번의 "방+400이 비어 방송하지 않는다"는 틀렸다 — 방+400은 비어 있지 않다.)
  - 따라서 방+470 = 0인 방에서 627 클라이언트는 상태 11에 머문다(`정적 확인`으로 도출, 실기 `미확인`).
- 방+470의 출처: 방 생성 `0x0043D920`이 방 정보 구조(4번째 인자) +34를 복사(`정적 확인`). 같은 구조 +33이 아이템전(방+469). 클라이언트 방 만들기 UI의 어느 항목인지는 `미확인`. 실기(G4)의 기본 UI 방은 방+470 ≠ 0이었다.

### 2.2 고친 방식 (`h_result.cpp`)

| 지점 | 원래 | 바꾼 것 | 규약(근거) |
| --- | --- | --- | --- |
| `0x00442C5D` `E8 BE 0D 18 00` | `call 0x005C3A20`(스마트 포인터 대입, ecx=방+0x190, 인자=원본 슬롯 주소, `ret 4`) | 호출 대상 교체. 원본이 PcRaceVictoryInfo(vtable 비교)이고 스위치가 켜져 있으면 방+470≠0 분기(`0x00442C7F`–`0x00442D0D`)와 똑같이 PcRaceResult를 만들어 넣는다: `0x0054BC48`(operator new 0x78) → `0x0044CCC0`(생성자) → vtable `0x007920F0` → `0x0062A520`(슬롯 대입, `ret 4`) → `0x0044CC00`(결과 본문 복사, 양쪽 +0x14, `ret 4`). 그 밖(매치의 PcRaceResult_Match)은 원래 함수 | 정적 확인 |
| `0x00442C68` `E8 73 11 00 00` | `call 0x00443DE0`(전원 확정, thiscall(방), 스택 인자 없음) | 호출 대상 교체. 즉시 확정하지 않고 방 타이머 6204를 건다(`0x00693640(6204, ms, 1)`): 일반 방 `kNoChoiceResultDelayMs` 5000ms, 매치 방은 3절. 타이머 처리기 `0x00447E31`이 같은 `0x00443DE0`을 부르고, 방+470=0이므로 그 끝에서 `0x00443F10`이 방+400(PcRaceResult)을 방송 | 정적 확인(타이머 6204 → `0x00443DE0` 무조건 호출, `0x00443EDA`의 방+470 분기) |

- 지연이 필요한 이유: 상태 10 진입(2초 뒤) 때 보관 패킷이 아직 VictoryInfo여야 한다(2.1). 5000ms는 **임의**(2000ms + 여유).
- 부수 효과: 이 방들에서 DB 기록(`Set*RaceResult`)과 PcNotifyRaceResult 전파가 5초 늦어진다(카드 있는 방은 원래 8+3초 뒤).
- 시험: `ra_tests`가 두 호출 지점 주변 바이트, 방+470≠0 분기의 생성 순서, 타이머 6204/6205 처리기의 호출 대상, 각 함수의 `ret N`을 원본 EXE로 고정. `ra_image_test`가 DLL 적재 뒤 두 호출 대상이 DLL 안으로 바뀐 것을 확인. **후킹 본체는 서버 함수를 부르므로 단위 시험으로 실행하지 못했다**(실기 지점 8절 1).

## 3. 기능

### 3.1 등록 기반 (`reg.cpp`, `reg.h`)

| 기호 | 주소 | 규약 | 근거 |
| --- | --- | --- | --- |
| 기동 고리 | `0x00472C35` `E8 06 9F FC FF` (`call 0x0043CB40`, RaceSystem 초기화 `0x00472BA0` 안, 유일한 호출) | 호출 대상 교체: 원래 함수(cdecl, 인자 없음) 실행 뒤 대기열 실행(1회). 실패 시 0x627 종료 | 정적 확인 |
| 클래스 등록기 | `0x0054D550`, 객체 `0x007E3EC0` | thiscall(name, type_info*, factory, id=0) `ret 0x10`, 반환 opcode = Adler-32(이름, 시작 0) | 정적 확인(등록 스텁 `0x00783513`, `ret` `0x0054D962`). 해시 규칙은 580 RA 자체 등록 3종(PqRaceChooseReward `0x40DB0702` 등)으로 단위 확인 |
| 방 처리기 등록 | `0x00452170`, 표 `0x007F4AC4`(GameRace) | thiscall(type_info*, 처리기, this 보정 0) `ret 0xC` | 정적 확인(`0x0043CF66`–`0x0043CF90`: PqRaceChooseReward 등록) |
| 방 처리기 규약 | 예 `0x004431E0` | thiscall(방, 세션, 패킷) `ret 8`, 패킷 참조 1 해제 | 정적 확인 |
| 패킷 객체 | `0x0054BC48`(operator new 썽크), `0x0054F470`(the::Object 생성자), the::Packet vtable `0x00790674`(5칸, 칸 0 = EXE operator delete를 쓰는 삭제 소멸자 `0x004CF120`) | – | 정적 확인. the::Packet RTTI(단일 상속, 기반 4개)는 `ra_tests`가 EXE에서 고정 |
| 참조 해제 | `0x004010A0` | thiscall(객체), 0이면 int3, 0이 되면 vtable 칸 0(1) | 정적 확인, `ra_image_test`가 실제 주소에서 실행 |
| 멤버 1명 송신 | `0x0046A0F0` | thiscall(ecx=방+0x6C, cid, 패킷) `ret 8`, 참조 1 소비 | 정적 확인(`0x004443F0`–`0x004443FA`) |
| 방 방송 | `0x004632D0` | thiscall(방, 패킷) `ret 4`, 참조 1 소비 | 정적 확인 |
| 방 타이머 | `0x00693640` 설정(id, ms, flag) `ret 0xC` / `0x00693690` 해제(id) `ret 4`, ecx=방 | – | 정적 확인 |

- 새 클래스는 the::Packet에서 파생한 RTTI 기록(`src\gs\wire_reg.*` 공용, 수정 안 함)과 DLL의 읽기·쓰기 함수(vtable 칸 1·2)를 쓴다. 객체는 EXE 할당자로 만든다.
- RA는 클라이언트 리스너를 RaceSystem 초기화보다 먼저 연다(`overview.md` 1.1). 고리가 돌기 전 접속한 클라이언트는 방에 들어갈 수 없으므로(방 표가 없음) 문제없다고 봤다(`추론`).
- **PrLoginAgent의 opcode 목록(79개, `0x00419840`)에는 새 요청 opcode를 넣지 않았다.** 627 클라이언트는 PqRaceChooseMatchReward를 연결 이름 "race"를 직접 지정해 보낸다(`CL627 0x0053CE4A`, `정적 확인`). 그 경로가 목록을 보는지는 `미확인`(8절 4).

### 3.2 기능 36 — 경기 경험치 (`h_result.cpp`, `room.h`)

- `0x00442AAD` `E8 CE 6A 00 00`(`call 0x00449580`, thiscall(방, 우승팀*) `ret 4`) 호출 대상 교체: 원래 함수 뒤 결과 항목(방+496 벡터, 104바이트)마다 `+68 = (+60 + +64)×3`, `+72 = (+60 + +64)×2`, 미완주(+16 = 0xFFFF 또는 +32 = 1)는 0. 이후 `0x00449380`이 PcNotifyRaceResult +44/+40으로 GS에 싣는다(`race-result-flow.md` 6.1, 이번에 재확인 안 함).
- 카드 배율(`0x004438A0`)은 +60/+64에만 걸리므로 경험치는 카드 배율 전 RP 기준이다.
- 매치 방은 `0x00449580`을 타지 않는다(매치 보상은 `match.xml`).
- 돈(+56)은 그대로 0이다. 명세 36은 돈을 SQL(`SetRaceResult` 본문)에서 정하게 했다 — 이 DLL 범위 밖.

### 3.3 E13·기능 04 — 매치 보상 선택 (`h_match.cpp`)

- 클래스: `PcRaceChooseMatchReward`(0x67D508E1, 본문 21B: u32 cid, u8 순위, u32 기본 레인, 4칸×{u8 종류, u8 배율×10, u8 0}), `PqRaceChooseMatchReward`(0x690908EF, u8 칸). 와이어는 `50-diff-580-627\race\packets\`의 클라이언트 판독 결과.
- 흐름:
  1. 매치 방(방+332 ≠ 0. 이 바이트는 매치 종료 콜백 함수 객체의 "있음" 플래그이고, endRaceGame이 그 콜백 `0x00496E20`을 동기 호출해 항목의 레인 +56·경험치 +68·차량 경험치 +72를 채운다 — `정적 확인`: `0x00496AAC`, `0x00450890`)의 endRaceGame이 대기를 시작하는 두 지점에서 선택지를 보낸다: 카드 없는 방 `0x00442C68`(2.2와 같은 후킹), 카드 있는 방 `0x00442D2F` `E8 0C 09 25 00`(`call 0x00693640`, 타이머 6204 8000ms 설정 — 호출 대상 교체, 매치 방이면 10000ms로 늘림).
  2. 이탈자(+32 = 1)를 뺀 각 항목에 `PcRaceChooseMatchReward`를 `0x0046A0F0`로 보낸다. 순위 = 항목 +40(255 초과는 0), 레인 = +56.
  3. `PqRaceChooseMatchReward` 처리기(GameRace 표): 칸을 기억. 제안받은 전원이 고르면 타이머 6204를 끄고 `0x00443DE0`을 부른다.
  4. `0x004438A0`(멤버 확정, thiscall(방, u8 index, 카드) `ret 8`) 디투어(프롤로그 9B): 그 멤버가 고른 칸(안 골랐으면 칸 0)을 항목 값에 곱한 뒤 원래 함수(DB 기록 + PcNotifyRaceResult).
- 580 확정 경로는 그대로다. 응답 패킷은 보내지 않는다(클라이언트가 기다리는 응답을 찾지 못함, `미확인`).
- 카드 있는 매치 방에서는 580 카드 흐름도 같이 돈다. 627 클라이언트는 모드 5에서 카드 창을 열지 않으므로(`0x00C0B4B8` case 10, `정적 확인`) 카드는 시간 초과 무작위가 된다.

### 3.4 E17 — 방 SP (`h_room.cpp`)

- `0x0044622C` `E8 7F F6 FF FF`(PqRaceCheckPoint 처리기 `0x004461F0` 안 `call 0x004458B0`, thiscall(방, cid, lap, cp, 0) `ret 0x10`, al ≠ 0 = 통과) 호출 대상 교체. 통과했고 다른 멤버 누구도 (lap, cp) 이상에 있지 않으면 `PcRoomIncreaseSp{10}`(0x3411063D, u32)을 그 멤버에게.
- 다른 호출자 `0x00446D09`(골인)는 0.2.0에서 건드리지 않았다. 0.3.0에서 진단 로그용으로 호출 대상을 바꿨다(동작 변화 없음, 0절).
- 혼자 달리는 방에서는 매 체크포인트마다 +10이다(규칙대로).

### 3.5 E16 — PvE 팀 순위 (`h_room.cpp`)

- `0x0045FD33` `E8 98 35 00 00`(Lua 네이티브 `GamePve:sendRank` `0x0045FA30` 안 `call 0x004632D0`) 호출 대상 교체: PcPveRank를 원래대로 방송한 뒤 `PcPveTeamRank`(0x21C904F1: u32 기반값, VEC<u32> 팀, VEC<u32> 점수)를 방송.
- PcPveRank의 +24 목록을 "순위순 캐릭터 ID"로 읽는다(`추론`). 팀 = 방 슬롯 % 2(임의).
- **580에 실려 있는 Lua 스크립트는 `sendRank`를 부르지 않는다**(`files\lua\lua-scripts.md`). 즉 지금 스크립트로는 이 경로가 돌지 않는다.

### 3.6 E18 — 방 객체 (`h_room.cpp`) — 부분

- `PcGameRoomAddRmObject`(0x552607E9), `PcGameRoomMessageRmObject`(0x7B1909A5) 클래스를 등록하고 `room_object_send(room, add, base, objId, blob, n)`(블롭 256B까지)를 두었다. **부르는 곳이 없다.**
- 이유: 블롭 안의 객체 본문을 클라이언트가 받아들이게 만들 만큼 읽지 못했다(7절).

### 3.7 운영 (`h_ops.cpp`, `h_guard.cpp`)

| 항목 | 주소·바이트 | 바꾼 것 | 근거 |
| --- | --- | --- | --- |
| I07 | `0x0055194B` `75 01 CC`, `0x00551974` `74 01 CC` | `CC` → `90` | 정적 확인 |
| I02 | `0x00414909`, `0x00414B36` `FF 15 2C D0 78 00`(`call [SetSystemTime]`, IAT `0x0078D02C`) | `58 31 C0 40 90 90`(pop eax / xor eax,eax / inc eax / nop×2) | 정적 확인, `ra_image_test`가 패치된 6바이트를 실행해 스택 균형·반환 1 확인 |
| I09 | `0x0041B4A0` 프롤로그 `55 8B EC B8 C0 11 00 00`(8B), 끝 `0x00420F3C` `C2 04 00` | 디투어: 패킷을 `0x004010A0`으로 해제하고 반환. 원래 함수는 부르지 않음 | 정적 확인, `ra_image_test`가 실제 주소에서 실행(참조 2→1→0·소멸 1회) |
| G08 | OcParamMovCar 읽기 `0x004F1830` 안 `0x004F197A` `0F B6 55 FE 8B 45 C0`(7B) | 함수 중간 디투어: 슬롯 인덱스 `[ebp-2]`가 42–47이면 레코드를 읽고 버린 뒤 `0x004F19EA`로(0.3.0), ≥ 48이면 함수 출구 `0x004F1A06`으로 | 정적 확인, `ra_image_test`가 실제 판독기를 정상·조작 입력으로 실행 |
| G07 | OcParamCar 읽기 `0x004F2000` 안 `0x004F20EB`, `0x004F2109` 각 `8B 4D FC 8B 55 90`(6B) | 함수 중간 디투어: 전개 인덱스 `[ebp-4]` ≥ 126이면 루프 다음 `0x004F2127`로 | 같음 |

- I09: GM 명령 전부가 죽는다(결정 D6 권고). 응답 PrCheatCode도 보내지 않는다.
- G07·G08: 상한을 넘으면 남은 본문을 어긋난 위치에서 읽으므로 전송 계층의 길이 검사에서 패킷이 버려진다(`추론`). 메모리 쓰기는 객체 안에 머문다(`단위 확인`).

## 4. 임의 규칙 (근거 없는 값 — 바꿔도 클라이언트는 깨지지 않는다)

모두 `src\codec\race_rules.h`에 상수로 있다.

| 항목 | 값 |
| --- | --- |
| 카드 없는 방의 결과 지연 | 5000ms (2000ms 초과여야 함은 `정적 확인`, 값은 임의) |
| 경기 경험치 | 캐릭터 = (시간 RP + 순위 RP)×3, 차량 = ×2, 미완주 0 |
| 매치 선택 대기 | 10000ms, 미선택 = 칸 0 |
| 매치 칸 | 칸 i의 종류 = i+1 (1 레인, 2 캐릭터 경험치, 3 차량 경험치, 4 레인+캐릭터 경험치), 배율×10 ∈ {10, 15, 20, 30} 무작위, 셋째 값 0 |
| 매치 패킷 +4 / +20 | 표시 순위(항목 +40) / 기본 레인(항목 +56) |
| 방 SP | 체크포인트 1등 통과 시 +10 |
| PvE 팀 | 슬롯 % 2. 점수 = 팀원 (인원수 − 순위 위치)의 합, 동점은 팀 번호 작은 쪽 먼저 |

명세 `arbitrary-rules.csv`와 다른 점: 매치 칸의 "종류를 칸 번호로 고정"은 명세에 없던 세부(명세는 종류 1–4와 배율 집합만 정함). 명세 14의 RmTimedGauge·RmTeam 사용은 구현하지 않았다.

## 5. RA 데이터 파일 (`tools\gen_ra_data.py` → `dist\ra-data\`)

`WORK\server\Agent\Race\`(읽기만)를 627 클라이언트 `track\track.jmd`의 XML 14개(이미 풀어 둔 `analysis-v2\_work\cl-data-jmd\m627\track\track.jmd\`)와 대조했다. 국가 코드 kr 기준(`<stem>@kr.xml` 먼저, 없으면 `<stem>.xml`).

- 트랙 목록 13개(118 ID): **부족 없음.** `track_n1`, `track_b1..5`, `track_f1..6`은 클라이언트와 바이트 동일, `track@kr.xml`은 ID 64개 동일·`length`/`ccnt`/`cdist`/`groupid` 차이 0(바이트는 다름).
- 기동 필수(`config.xml`, `channel.xml`, `damage.xml`, `matchConfig.xml`, `Data\road_*.bin`, `Data\script\race.xml`): 있음.
- **부족한 것 4건**:
  1. `match@kr.xml`(또는 `match.xml`) 없음 — `match@sg.xml`만 있고 kr에서는 열리지 않는다.
  2. `matchtour@kr.xml`(또는 `matchtour.xml`) 없음 — 같은 이유.
  3. `match_guildBattle.xml`의 `channelId='3'`이 `channel.xml`에 없다(정의된 채널 0, 2).
  4. `match_zone.xml`도 같다.
- 선택 파일 없음(무해): `matchSetting.xml`, `ZoneAgitPortals.xml`, `ZoneMasterAdv.xml`.
- 생성물(`dist\ra-data\`): 트랙 목록 13개(`@kr`, 클라이언트 멤버의 바이트 복사), `match@kr.xml`·`matchtour@kr.xml`(`@sg`의 바이트 복사), `report.txt`. 채널 3은 0.3.0 때 임의 값으로 `channel.xml`을 손으로 만들었다(0절).
- 매치 일정 자체는 CS `event.xml` 날짜에 달려 있다(이 작업 범위 밖).

## 6. 시험 (`build_ra.cmd test`, 서버 프로세스 없음)

1. `ra_tests.exe` — 0.1.0의 골든 39건·코덱 방어·실제 580 쓰기 함수 시험(466 검사)에 더해 `tests\ra_tests_features.cpp`(135 검사): 규칙(경험치, 매치 칸·선택 장부, 체크포인트 1등, 팀 순위), 패킷 본문(가짜 아카이브 출력 = 코덱 바이트), 방 메모리(가짜 방), 클래스 opcode·파생 RTTI, 원본 EXE의 규약 바이트(함수 끝 `ret N`, 호출자 push, 흉내 내는 코드 순서, the::Packet RTTI).
2. `ra_image_test.exe` — 빌드된 DLL을 RaceAgent 코드 페이지 위에 올린 종단 시험(111 검사). 0.2.0 추가: 호출 대상 7곳·디투어 2곳이 DLL 안을 가리키는지, I07·I02 바이트, I02 패치 바이트 실행, I09 처리기 실행, G07·G08 실제 판독기 실행(도우미 5개만 스텁). RaceAgent 첫 코드 페이지(0x401000)는 시험 EXE의 한 페이지짜리 패딩 함수 자리에 올린다(`/ORDER:@tests\ra_image_test.order`).
3. `check_hooks_ra.py --require-decode` — 66곳(디투어 9, 검사 57): 바이트, 호출 지점 ↔ 함수, 함수 범위, 소스 상수 ↔ 즉치값, 프롤로그 디코드.

시험이 **못 하는 것**: 기동 고리와 등록(등록기의 STLport 맵이 필요), 서버 함수를 부르는 후킹 본체(결과 패킷 생성, 타이머, 멤버 송신, 매치 확정). 전부 실기 몫이다.

## 7. 못 한 것

- **E18 Rm 객체 본문**: 클라이언트 판독기를 읽은 데까지(`정적 확인`): RmObject 기반 읽기 `0x00480F3C` = `0x00D6C2B9`(the::Object 기반 `0x00D5E8AD` + `0x0040BCF6`로 +12 필드 — 문자열로 보이나 형식 `미확인`) + u32(+40). RmGame `0x00481593` = 기반 + VEC<u32>. RmTeam `0x004818E5` = 기반 + u32 + u32. RmTimedGauge `0x004D4D6F` = 기반 + u8 플래그[+ 형 ID 붙은 객체 1개] + VEC<{u32,u32}>. 메시지 `0x004CEBE6` = u32 메시지 ID + 객체별 본문(vtable 칸 1). 남은 것: `0x00D5E8AD`·`0x0040BCF6`의 바이트 형식, Lua 스크립트 객체가 요구하는 값, 메시지 ID 표. 틀린 블롭은 클라이언트 연결을 끊으므로 보내지 않았다.
- **H05 (RA `0x004B73F0`)**: 이 함수(Event_Race_MatchTournament.xml 생성)에는 `0x2A` 상수가 없고 장비 루프는 벡터 크기만큼 돈다(`정적 확인`, IDA 명령 검색 0건 + 의사코드). 42 상수는 그 벡터를 채우는 쪽에 있다: `0x004A9170`(`item no < 0x2A`만 받음), `0x004A9280`(고정 42칸 복사). 48칸으로 늘리려면 그 구조(24B×42 배열과 받는 쪽 42 dword)를 넓혀야 한다 — 구조 확장이라 손대지 않았다. patch-list H05의 RA 주소 설명은 고쳐야 한다.
- **기능 14의 RmTimedGauge(첫 골인 10초 게이지)·RmTeam(팀 점수판)**: 위 E18에 막힘.
- **기능 04의 Lua 창 표시 확인**(F04-1): `ChooseMatchRewardDlg`가 세 값을 어떻게 그리는지 읽지 않았다. 종류·배율 인코딩은 임의다.
- **PvE 팀 순위의 실제 발동**: Lua가 `sendRank`를 부르지 않는다. 스크립트 쪽(`TxRace.Pve@kr.0m` 덮어쓰기) 작업이 따로 필요하다.
- **돈 보상**(기능 36의 SQL 부분), **RA→GS 경험치 지급의 GS 쪽**: 범위 밖.
- 방+470이 클라이언트 UI의 어느 옵션인지, B14 짝 RA 읽기 `0x00428B80`, UDP 경로의 변환 필요 여부: 0.1.0 때와 같이 `미확인`.

## 8. 실기에서 볼 지점 (순서대로)

0. **완주 주입 절차**는 `specs-20261125\native-ra-goalin.md` 3절을 따른다(랩 0..방+433 전부, 랩이 바뀔 때 cp 0). `goal_in: … accepted` 로그와 클라이언트 rx `PrRaceGoalIn`이 인정의 증거다.
1. **기동**: `rc627_ra.log`에 `ready: 23 patches applied`, `init ring: 4 entries`, 클래스 6개 등록, 처리기 1개 등록. 없거나 `expect FAIL`이면 EXE가 다른 빌드다(0x627 종료).
2. **카드 있는 일반 방**(기본 UI 방): 0.1.0 실기와 같은 순서(VictoryInfo → PcRaceChooseReward → PcRaceResult)가 유지되는지. 로그 `race_exp: race #1 …`. GS 쪽에서 PcNotifyRaceResult 뒤 경험치 갱신(캐릭터·차량)이 나오는지.
3. **카드 없는 방**(방+470 = 0 — 만드는 방법부터 찾아야 함): 로그 `no_choice_result: PcRaceResult prepared …`, `… finalized in 5000 ms`. 클라이언트가 VictoryInfo 뒤 약 5초에 PcRaceResult를 받고 결과 화면(상태 12)으로 가는지. 5초 사이 방을 나가거나 방이 닫혀도 RA가 죽지 않는지.
4. **매치 방**: `match_reward: N racers offered …`, 클라이언트에 `ChooseMatchRewardDlg`가 뜨는지, 고르면 RA가 `chose slot` 로그를 남기고 **연결이 유지되는지**(미등록이면 끊긴다), 10초 방치 시 칸 0. GS 쪽 레인·경험치가 배율만큼인지. PrLoginAgent 목록에 없어도 요청이 RA로 오는지.
5. **체크포인트**: `room_sp: #1 character … PcRoomIncreaseSp 10`, 클라이언트 SP 게이지·`SPH` 효과음, GS에 PqHackSuspect type 4가 없는지.
6. **운영**: RA를 관리자 권한으로 띄워도 시스템 시각이 안 바뀌는지, GM 명령이 무시되고 `cheat_block` 로그만 남는지.
7. 매치 일정이 돌려면 5절의 `match@kr.xml`·채널 3이 먼저 있어야 한다.

## 9. 0.1.0 — 와이어 변환 (그대로)

580 RaceAgent가 게임 클라이언트로 쓰는 다섯 구조에 627 KR 클라이언트가 더 읽는 값을 넣는다. 580 쓰기 함수는 그대로 돌리고, 빠진 값만 같은 아카이브(스트림 `[archive+0x10]`, vtable `+0x1C/+0x20/+0x24` = u8/u16/u32)로 627 판독기가 기대하는 위치에 쓴다.

| 항목 | 대상 | 방식 | 넣는 값 | 627 판독기 |
| --- | --- | --- | --- | --- |
| C19 | 결과 레코드 쓰기 `0x004CBBC0` (PcRaceVictoryInfo, PcRaceResult, PcRaceResult_Match) | 디투어(프롤로그 6B), 원래 함수 뒤 | `u16 = *(u16*)(record+40)` | `0x0046EDED` |
| C20 | 매치 회원 쓰기 `0x00510CB0` 안 `0x00510D4D`의 `call 0x00510B50` | 호출 대상 교체, 원래 호출 앞 | `u32 0` ×4 (의미 `미확인`) | `0x00493A7C` |
| C21 | PqNotifyMatchFee 쓰기 `0x00428C50` | 디투어(6B), 원래 함수 뒤, vtable `0x00791568`일 때만 | `u8 0` | `0x004D6F7E` |
| C16 | PcAddNpc 원소 쓰기 `0x00531970` 안 `0x00531A87`의 `call 0x00531F20` | 호출 대상 교체, 원래 호출 앞 | `u8 0, u8 0, u16, u16` — 종류 1..13이면 (1, 255), 아니면 (0, 0) | (GS C15와 같은 클래스) |
| D05 | the::DestinationItem 쓰기 `0x006751C0` | 디투어(6B), 원래 함수 뒤, vtable `0x007AD9A4`일 때만 | `u16 0` (의미 `미확인`) | `0x00E5126D` |

- 클라이언트 연결 판별: 직렬화 루프 `0x006954F0`(thiscall, 프롤로그 9B) 디투어로 스레드별 "지금 직렬화 중인 연결"을 두고, 그 연결의 첫 dword가 `ClientTcpCommunicator` vtable `0x007908A4`일 때만 변환한다. Center 링크·프레임 밖은 580 바이트 그대로. RA에는 클라이언트 버전 정보가 없으므로 모든 게임 클라이언트를 627로 본다.
- 0.2.0의 새 패킷 클래스는 DLL의 쓰기 함수가 처음부터 627 형식으로 쓰므로 이 판별을 쓰지 않는다.
- C19–C21, C16, D05의 주소·바이트는 `hook_table_ra.h` 앞부분 15줄 그대로다. C19·C20·C21과 연결 판별은 `실기 확인`(G4·G5), C16·D05는 도달 조건이 없어 실기에 나오지 않았다.
- JS 원형(`race627-agent.js`)과의 차이, 0.1.0의 미확인 목록은 바뀌지 않았다: 다섯 구조가 UDP나 Center 경유로 클라이언트에 가는 경로는 찾지 않았다(`미확인`), C19 값의 클라이언트 표시 위치 `미확인`.

## 10. 파일

```
src\ra\dllmain.cpp       버전 0.3.0, 스위치 로드, 설치 순서
src\ra\ra.h              스위치, 연결 문맥, 설치 진입점
src\ra\hook_table_ra.h   주소 70곳과 기대 바이트
src\ra\ctx.cpp           직렬화 루프 디투어, expect, replace_call, 스위치
src\ra\h_race.cpp        와이어 변환 5종 (0.1.0)
src\ra\wire.h            아카이브 접근(쓰기·읽기)과 변환 본체
src\ra\reg.cpp, reg.h    기동 고리, 클래스·방 처리기 등록, 패킷 생성, 서버 함수 호출
src\ra\room.h            방·결과 항목·멤버 레이아웃과 그 메모리만 만지는 기능 본체(시험과 DLL 공용)
src\ra\packets.h         추가한 패킷 6종의 객체 레이아웃과 읽기·쓰기 함수
src\ra\h_result.cpp      카드 없는 방 결과 패킷, 경기 경험치
src\ra\h_match.cpp       매치 보상 선택
src\ra\h_room.cpp        방 SP, PvE 팀 순위, 방 객체 패킷
src\ra\h_ops.cpp         I07, I02, I09
src\ra\h_guard.cpp       G07, G08
src\codec\race_codec.*   580→627 바이트 규칙(0.1.0)
src\codec\race_rules.*   0.2.0 기능의 규칙과 패킷 본문(Win32 비의존, GS 빌드에도 와일드카드로 들어감: 경고 0)
src\gs\wire_reg.*        (공용, 수정 안 함) 파생 클래스 RTTI·opcode 해시 — RA 빌드에 포함
tests\ra_tests.cpp, ra_tests_features.cpp, ra_image_test.cpp, ra_image_test.order
tests\golden\gen_golden_ra.js, cases_ra.tsv
tools\check_hooks_ra.py, tools\gen_ra_data.py
build_ra.cmd             출력 build\bin-ra\, 끝에 dist\ra\rc627ra.dll 복사. build.cmd의 ra 블록도 같은 소스 목록
dist\ra\rc627ra.dll, rc627.ini.sample;  dist\ra-data\ (5절)
```

배치(통합·검증 몫): `dist\ra\rc627ra.dll`을 `server\Agent\Race\`의 DLL 자리에. Frida 원형(`race627-agent.js`)과 함께 쓰지 않는다. 스위치는 문제를 가를 때만 쓰는 개발용이고 출하 상태는 "rc627.ini 없음"이다.

## 0.5.0 (2026-11-25, round 12): 시험 스위치 `[test] anticheat`

상태: 빌드·단위·이미지 시험 통과(`build_ra.cmd test`), 미배치, 실기 미검증. 전체 표는 `..\..\..\specs-20261125\native-round12-anticheat-switch.md`.

- `rc627.ini` `[test] anticheat=1`(기본, 파일 없음 포함): 아무것도 패치하지 않고 9개 지점의 기대 바이트만 비교한다.
- `anticheat=0`: 아래 네 검사의 "의심" 블록 첫 명령이 `jmp thunk`가 되어 통과 경로로 간다(`h_anticheat.cpp`, `..\common\skipsite.h`). 로그 `TEST MODE: anti-cheat checks disabled (4 sites)`, `anticheat off: skipped …`(지점마다 처음 5번).

| 처리기 | 검사 | 실패 블록 → 통과 |
| --- | --- | --- |
| PqRaceCheckPoint `0x4461F0` | `0x446120` 시속 500km 초과(경과 30초 이상) → `Speed Hack Found`, PcRaceHackSuspect(3) | `0x4463A5` → `0x44653F` |
| 같음 | 클라 시각 > 서버 경과 × 1.01 + 200 → `Checkpoint speedhack suspected`, PcRaceHackSuspect(2) | `0x446A53` → `0x446C25` |
| PqRaceGoalIn `0x446C60` | 같은 속도 검사 | `0x446DC0` → `0x446F3B` |
| 같음 | 클라 시각 > 서버 경과 × 1.11 + 200 | `0x447036` → `0x4471A0` |

- 스위치 밖: `0x4458B0`의 순서 규칙(랩·체크포인트를 전부 보내야 함), cp 상한(배열 범위), PqCheatCode 무시.
- 원본에도 전역 바이트 `0x7F4084` ≠ 0이면 속도 검사를 건너뛰는 분기가 있다(세우는 곳 미확인).
- 시험: `ra_image_test.exe … anticheat0`(자기 폴더에 rc627.ini를 썼다 지움)이 네 지점을 실제 주소로 진입시킨다.
