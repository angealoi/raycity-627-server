# rc627gs 0.12.0-round9 — 미션 목표 종류 30 기동 크래시, 딜러 퀘스트 정의 누락 방어

작성 2026-11-25. 대상 `native627\src\gs\`. 근거: 원본 `native627\backup-original\GameServer\GameServer.exe` 바이트를 capstone으로 직접 디스어셈블(IDA 이름·주석은 쓰지 않음), 명세 `native-mission-kind30.md`.

**상태 요약**: 전부 `정적 확인` + 단위·이미지 시험 통과. **실기 확인된 것은 없다**(서버를 띄우지 않았고 `server\`에 배치하지 않았다). 산출물은 `native627\build\bin\rc627gs.dll`(SHA-256은 빌드마다 달라지므로 배치 시 다시 잴 것).

## 1. 패치 지점

| # | 주소 | 원래 바이트 | 바꾼 내용 | 효과 | 상태 |
| --- | --- | --- | --- | --- | --- |
| 1 | `0x006684B3` (9) | `0F B6 08 89 8D 54 FE FF FF` (`movzx ecx, byte [eax]` / `mov [ebp-1ACh], ecx`) | `E8 <stub> 90 90 90 90`. stub: `movzx ecx, byte [eax]` / 30이면 `ecx = 13h` / `mov [ebp-1ACh], ecx` / `ret` | `0x6684A0`(미션 정의의 목표 생성)에서 종류 30이 MiObjectiveDeal 분기 `0x6688A0`으로 감. 레코드와 `eax`는 그대로 | 정적 확인, 이미지 시험(분기 실행) |
| 1a | `0x006684CB` (13), `0x00668C22` (1), `0x00668BEC` (4) | `83 BD 54 FE FF FF 1B 0F 87 9C 06 00 00` / `08` / `A0 88 66 00` | 검사만 | 경계 검사, 인덱스 표의 종류 13h 칸 = 8, 점프 표 칸 8 = `0x6688A0` | 정적 확인 |
| 1b | `0x0068BA80` (기존 우회) | 변경 없음 | #1과 **한 쌍**으로 설치 순서만 바꿈 | 기반 init이 종류 30을 13h 사본으로 처리, 객체 +13은 30 유지 | 정적 확인(기존), 이미지 시험(기존) |
| 2 | `0x006DEB2D` (7) | `83 7D F4 00 75 01 CC` (`cmp [ebp-0Ch],0` / `jne` / `int 3`) | `E9 <stub> 90 90`. stub: 정의가 있으면 `0x6DEB34`로, 없으면 경고 로그 뒤 `0x6DEAFC`(다음 인덱스)로 | `0x6DEAD0`("이 딜러에 받을 퀘스트가 있나")가 정의 없는 ID를 건너뜀 | 정적 확인, 이미지 시험(실제 `0x6DEAD0` 실행) |
| 3 | `0x006E4DC4` (8) | `89 45 D4 8B 55 D4 8B 02` (`mov [ebp-2Ch],eax` / `mov edx,[ebp-2Ch]` / `mov eax,[edx]`) | `E9 <stub> 90 90 90`. stub: 같은 세 명령을 하되 null이면 경고 로그 뒤 `0x6E4D94`(다음 ID)로, 아니면 `0x6E4DCC`로 | 처리기 `0x6E4C80`("딜러의 퀘스트 목록")의 첫 루프가 정의 없는 ID를 모으지 않음(응답에 안 들어감) | 정적 확인, 이미지 시험(stub 진입·두 출구) |

기존 `0x006870AA` 패치: **제거하지 않았고 주석만 고쳤다.** `0x687000`은 핸디캡 덤 목표 팩터리(하드코딩 종류 12 한 행)라 종류 30이 도달하지 않는다 — 효과 없는 패치(정적 확인, `native-mission-kind30.md` 0.1).

### 1.1 설치 규칙 (#1 + #1b)
- `install_kind30_pair()`가 두 지점이 기대하는 바이트 7곳을 **모두 먼저 검사**하고, 하나라도 다르면 아무것도 쓰지 않고 실패(프로세스 종료 0x627)한다. 통과하면 우회 → 9바이트 패치 순으로 넣는다.
- `mission_eat_item` 스위치를 **묻기 전에** 설치한다. 스위치가 0이어도 이 쌍은 들어간다(이때 종류 30 목표는 MiObjectiveDeal로 만들어져 Deal 파라미터 객체로 나가고, 아이템 먹기 패킷은 없다. 로그 `eat item: mission_eat_item=0: only the kind 30 pair is installed`).
- 로그: 종류 30 객체가 만들어질 때 `eat item: objective of kind 30 built (mode N) (first 8 logged)`(처음 8번만).

### 1.2 스택·레지스터 (#2, #3)
- 두 stub은 `jmp`로 들어가 `push <주소> / ret`로 나온다. 진입 시점에 함수 프레임은 ebp 기준이고 스택에 쌓인 인자가 없다(조회 `0x6A03B0`은 `retn 4`로 자기 인자를 치움 — `0x6A0438`, 단위 시험에서 바이트 확인).
- #2: 재개 지점 `0x6DEB34`와 계속 지점 `0x6DEAFC` 모두 eax/ecx/edx를 쓰기 전에 다시 싣는다. 로그 호출(cdecl, 인자 2개, `add esp,8`)은 ebx/esi/edi를 보존한다. 이미지 시험이 esp 차 0과 ebx/edi 보존을 확인한다.
- #3: 재개 지점 `0x6E4DCC`는 `push eax`로 시작하므로 stub이 원래 명령대로 `edx = 정의`, `eax = [정의]`를 맞춘다. `[ebp-2Ch]`는 null일 때도 쓴다. 계속 지점 `0x6E4D94`는 루프의 다른 세 `jmp`(`0x6E4DDC`, `0x6E4DF3`, `0x6E4E1C`)와 같은 곳이다. 루프 전에 잡은 잠금(`0x73E360`)은 루프 끝 `0x6E4E21`에서 풀리므로 건너뛰어도 균형이 맞는다.
- #3의 둘째 루프(`0x6E4EE7`)는 첫 루프가 모은 정의의 ID(`0x69CDB0`이 `*정의`를 저장)만 조회하므로 null이 될 수 없어 손대지 않았다(정적 확인).

### 1.3 `0x6DEAD0` 구조 (할 일 2에서 확정한 것)
`char __thiscall sub_6DEAD0(dealer, conn)` `retn 4`. `dealer+70h`의 u32 벡터(퀘스트 ID)를 돌며 `0x6A03B0(this=0x96C8E8, id)` → `0x6AB5F0(this=0x96BCE0, 정의, conn, 0)`(`retn 0Ch`)이 참이면 1, 끝까지 없으면 0. 응답 원소를 만드는 함수가 아니라 **술어**다: 호출자는 `0x6E446A`(처리기 `0x6E4270`) 하나이고 결과를 응답 원소의 `+25h` 바이트에 넣는다. 따라서 "건너뛴다" = 그 ID는 받을 퀘스트가 아닌 것으로 친다. 같은 ID 목록을 실제로 응답에 싣는 곳이 #3(`0x6E4C80`)이다. 두 처리기의 패킷 이름(PqTalkDealClient가 어느 쪽인지)은 확인하지 않았다(`미확인`; IDA 이름을 읽지 않음).

경고 로그(장소·ID당 1회, 최대 64쌍): `defguard: WARNING dealer quest list names quest <id>, which has no quest definition: skipped (function 0x6DEAD0|0x6E4C80; logged once per id)`.

## 2. 아이템 먹기 진행 상태 (명세 "남은 불확실성" 1번)
고쳤다(`h_eatitem.cpp`).
- `hook_deal_make_param`: MqMakeMission 처리 밖에서 불렸고 그 목표의 상태가 없으면, 예전에는 salt 0·상태 없음으로 보냈다. 이제 **기본 정의로 상태를 만들고** 그 salt를 파라미터 객체에 싣는다(미션 ID를 알 수 없는 자리라 기본 정의). 로그 `eat item: objective N: parameter object made outside MqMakeMission, state made with the default definition`.
- `eat_event`(McEvent type 4): 상태가 없으면 거부하지 않고, 아이템 ID 상위 dword(`0x627E0000 | salt`)에서 salt를 되읽어(`eat_salt_of_id`) **미션 ID의 정의**(`g_defs->find(미션 ID, 목표 인덱스)`, 없으면 기본 정의)로 그 자리에서 상태를 만들어 점수를 매긴다. ID가 DLL 형식이 아니면 그때만 거부. 로그 `eat item: mission M objective N: no state for this objective, made on the spot`.
- 한계(`추론`): 상태를 잃은 뒤 다시 만들면 이미 먹은 지점·점수·콤보는 0에서 다시 시작한다. 정상 경로(상태가 있는 경우)는 바뀌지 않았다.

## 3. 같은 유형 훑기

방법: 코드 구간의 `E8 rel32`를 전수 스캔해 두 조회 함수의 호출자를 모으고, 호출 뒤 60바이트 안의 `75 01 CC`/`74 01 CC`와 호출 함수 전체의 같은 패턴을 모두 읽었다(정적 확인). 미션 정의 조회는 `0x67FEC0`(`this = 0x96CA78`; `0x6E0102`의 결과가 `0x668C40`의 정의 인자로 감).

### 3.1 조회 결과가 null이면 곧바로 `int 3`
| 조회 | 호출 | `int 3` | 도달 | 처리 |
| --- | --- | --- | --- | --- |
| `0x6A03B0` 퀘스트(호출 23곳) | `0x6DEB25` (`0x6DEAD0`) | `0x6DEB33` | 클라이언트 요청(처리기 `0x6E4270`) | **막음(#2)** |
| `0x67FEC0` 미션(호출 14곳) | — | — | 호출 직후 `int 3`인 곳 없음 | — |

이 유형은 **1곳뿐**이다.

### 3.2 null 검사 없이 바로 읽는 곳(접근 위반; `int 3`은 아님)
| 조회 | 호출 | 함수 | 도달 | 처리 |
| --- | --- | --- | --- | --- |
| 퀘스트 | `0x6E4DBF` | 처리기 `0x6E4C80` 첫 루프 | 클라이언트 요청, #2와 **같은 ID 목록** | **막음(#3)** |
| 퀘스트 | `0x6E4EE7` | 같은 처리기 둘째 루프 | 첫 루프가 모은 ID만 → null 불가 | 불필요(정적 확인) |
| 퀘스트 | `0x5389C2` (`0x5389A0`), `0x6A9E12` (`0x6A9DF0`) | 호출자 `0x58FBC2`/`0x58FDF5`, `0x578B7B`가 같은 조회의 null 검사 뒤에 부름 | 보호됨으로 보임 | 안 고침(`추론`: 같은 ID인지까지는 따라가지 않음) |
| 퀘스트 | `0x6A7B59`, `0x6A7F49`, `0x6A82AE` | `0x6A77B0` (호출자 `0x6E3159`) | `미확인` | 목록만 |
| 퀘스트 | `0x698452` | `0x698070` | `미확인` | 목록만 |
| 미션 | `0x6E0102` | 주기 작업 `0x6DFF40`(미션 NPC 생성); null이면 `0x6E0131` 부근에서 읽기 | 클라이언트 아님. `MissionNpcSlotList`가 정의 없는 미션 ID를 가리키면 **기동 직후** 죽음 | 안 고침(데이터 조건, 슬롯 건너뛰기는 함수 구조 분석 필요) |
| 미션 | `0x69F934` | 기동 적재 `0x69D320` | 기동 시 데이터 | 목록만 |

참고: `0x668C40`은 정의 인자가 null이면 `0x668C5F`에서 `int 3`이지만, 호출자 `0x6E2900`(MqTalkNpc)은 조회 직후 null이면 요청을 놓고 끝내고(`0x6E297B`), `0x6DFF40`은 그 전에 위 접근 위반으로 죽는다. 나머지 `0x6A03B0`/`0x67FEC0` 호출은 null이면 건너뛰거나 실패 응답으로 간다.

## 4. 바뀐 파일
- `src\gs\hook_table_eatitem.h`, `h_eatitem.cpp`, `wire_eatitem.h`(`eat_salt_of_id`)
- 새 영역: `src\gs\hook_table_defguard.h`, `h_defguard.cpp`, `wire_defguard.h`; `dllmain.cpp`(영역 1줄, 버전 0.12.0-round9)
- 시험: `tests\gs_tests_eatitem.cpp`(추가), `tests\gs_tests_defguard.cpp`(새), `tests\gs_image_round9.inc`(새), `tests\gs_image_test.cpp`(include 1줄 + 호출 1줄)
- `native627\README.md`, `RESUME.md`

시험 결과(`build.cmd test`, BUILD OK): gs_tests 80433 checks / 0 failed(등록 시험 161), gs_image_test 1196 / 0, check_hooks 35 tables 394 sites(pe-review 인터프리터로 81 detour 프롤로그 해독 통과).

## 5. 실기에서 볼 것 (verifier)
1. 종류 30 행이 있는 현재 DB로 7종 기동 → GS 30초 이상 생존, 새 `.dmp` 없음, `rc627_gs.log`에 `rc627gs 0.12.0-round9`와 `eat item: objective of kind 30 built (mode 1)` 1~3회. 메모리 `0x6684B3` = `E8 .. .. .. .. 90 90 90 90`.
2. 6200~6202 미션: MqTalkNpc → MqMakeMission → `MrMakeMission`에 `MOjtParamEatItemPoint`(0x56B0081E), 지점 먹기 → `McEatItemPoint`, 목표 도달 → `McObjectiveSuccess`/`MrSuccess`. 로그에 `no state for this objective, made on the spot`이나 `made outside MqMakeMission`이 나오면 그 경로가 실제로 있다는 뜻이니 보고할 것.
3. 회귀: 종류 1·6·14 미션(6000 등) 생성·진행, 딜러 NPC 대화와 퀘스트 목록이 예전과 같음(정의가 다 있으면 `defguard:` 로그가 없어야 한다).
4. 방어 확인(선택, DB를 잠시 고쳐야 하므로 백업 후): 딜러 퀘스트 목록에 정의 없는 ID 하나를 넣고 그 딜러와 대화 → 서버 생존, `defguard: WARNING ... quest <id>` 한 줄, 나머지 퀘스트는 정상 표시.

## 6. 못 한 것 / 남은 불확실성
- 실기 전부(위 5절).
- 3.2 표의 `미확인` 4곳(`0x6A77B0`의 3곳, `0x698070`)과 `0x6DFF40`의 미션 정의 null은 막지 않았다.
- `0x6E4270`·`0x6E4C80`의 패킷 이름 미확인.
- `dist\gs\rc627.ini.sample`은 건드리지 않았다(새 스위치 없음; `mission_eat_item` 설명에 "쌍은 항상 설치"가 빠져 있음).
