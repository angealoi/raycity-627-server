# native627 21차 — `PrImproveSkill` 결과 코드를 627 번호로 (`rc627gs.dll` 0.24.0-round21, `rc627ma.dll` 0.5.0-round21)

작성 2026-11-26, 구현 담당. 선행 명세 `round25-defects.md` 3절.
표기: `정적 확인`(원본 EXE·클라이언트 바이트를 capstone 으로 직접 디코드 + 덤프 의사코드), `단위 확인`(서버 프로세스 없이, 원본 EXE 이미지를 제 주소에 올린 이미지 시험 포함), `실기 확인`, `추론`, `미확인`.

**실기 상태: 실기를 하지 않았다.** 서버·클라이언트를 띄우지 않았고 `server\` 는 건드리지 않았다(배치 안 함: `server\` 의 GS DLL·MA DLL 은 그대로). DB 쓰기·IDA 쓰기 없음. 아래 "한다"는 코드가 그렇게 짜여 있고 `build.cmd test`(= `build_agents.cmd test` 포함)가 통과했다는 뜻이다.

## 1. 코드 대응표 (확정)

스킬 응답 4종은 클라이언트에서 "결과 → 문구" 함수 하나를 같이 쓴다. 627 은 그 번호 한가운데(6)에 새 값을 끼웠다. 580 서버의 짝인 590 클라이언트(`ray-re\ver\598_Raycity_th_custom_57091_upxunpacked`)와 627 KR(`ray-re\db\Raycity627KR-noguard.exe`)의 switch 를 점프 표까지 직접 디코드해 대조했다(선행 명세 7절 1번의 "590 과 직접 대조하지 않음"이 풀렸다).

| 값 | 590 클라 `0xB2FCA3`(점프 표 `0xB3009C`, 10칸) | 627 KR 클라 `0xBA034F`(점프 표 `0xBA075B`, 11칸) | 상태 |
| --- | --- | --- | --- |
| 0 | `stSkillAcquireGotSkill` + `wrSuccess` | 같음 | 정적 확인 |
| 1 | `stSkillAcquireInsufficientMoney` | 같음 | 정적 확인 |
| 2 | `stSkillAcquireInsufficientLevel` | 같음 | 정적 확인 |
| 3 | `stSkillAcquireInsufficientSkillLevel` | 같음 | 정적 확인 |
| 4 | `stSkillAcquireInvalidSkill` | 같음 | 정적 확인 |
| 5 | `stFailToAcquireSkill` | 같음 | 정적 확인 |
| 6 | `stSucceedToImproveSkill` + `wrSuccess` | **`stLearnedSkill`**(627 에서 새로 생김) | 정적 확인 |
| 7 | `stFailToImproveSkill` | `stSucceedToImproveSkill` + `wrSuccess` | 정적 확인 |
| 8 | `stNoPower` | `stFailToImproveSkill` | 정적 확인 |
| 9 | `stShowMeTheGP` | `stNoPower` | 정적 확인 |
| 10 | (없음, `cmp 9 / ja`) | `stShowMeTheGP` | 정적 확인 |
| 제목 | 값 > 5 면 `wrImproveSkill`, 아니면 `wrAcquireSkill`(`0xB2FDA3 cmp eax,5`) | 값 > 6 이면 `wrImproveSkill`(`0xBA0461 cmp eax,6`) | 정적 확인 |

`PrImproveSkill` 처리기가 값(+14h)을 받아들이고 스킬 창을 갱신하는 조건: 590 `0x563C37 cmp eax,6`, 627 `0x57E0C6 cmp eax,7`(`정적 확인`). 즉 **580 → 627: 0~5 그대로, 6 → 7, 7 → 8, 8 → 9, 9 → 10.** 선행 명세의 대응안과 같고, 이제 추론이 아니다.

### 1.1 이 번호를 쓰는 응답 패킷과 서버가 실제로 내는 값

| 패킷(결과 위치) | 보내는 곳 | 서버가 쓰는 값과 조건 | 590 / 627 클라 처리 | 어긋남 |
| --- | --- | --- | --- | --- |
| `PrImproveSkill` +16h | GS `0x6533D0`(차량 스킬 강화) | 기본 **7**(`0x653486`; 스킬 정의 없음, 강화 비용 불일치, `ImproveSkill` 실행 실패·결과 ≠ 0), **4**(`0x6534A8`; `0x4A9360` 이 참 = 차량 스킬이 아님), **6**(`0x6536B2`; 프로시저 성공, +14h = `@RetImprovePoint`) — 처리기 안의 +16h 쓰기는 이 3곳뿐 | 590 호출 `0x563C2B`→`0xB2FCA3`, `== 6` 성공 / 627 `0x57E071`(호출 `0x57E0BA`)→`0xBA034F`, `== 7` 성공 | **있음**: 6·7 |
| `PrImproveSkill` +16h | MA `0x481D20`(길드 스킬 강화) | 기본 **7**(`0x481DFA`; `ImproveGuildSkill` 실행 실패·결과 ≠ 0), **4**(`0x481E58`; 스킬 정의 없음·길드 스킬 아님), **8**(`0x481FA7`; 길드 없음·직위 < 0xFE), **9**(`0x4820EB`; 길드 GP < 가격), 프로시저 성공이면 `0x495A80` 의 반환(`0x4823B2`): **6**(`0x495DC8`) 또는 **7**(`0x495AEF`, 길드 표에 그 스킬이 없음). +14h = `@RetImproveLevel` | 위와 같음 | **있음**: 6·7·8·9 |
| `PrAcquireUserSkill` +14h | GS `0x6529F0` | 0(성공), 1(돈), 2(레벨), 3(선행 스킬 레벨), 4(잘못된 스킬) — 쓰기 8곳 | 590 `0x563A65` / 627 `0x57DEB5`: 값 그대로 문구 함수로 | 없음(0~4 는 두 클라가 같다) |
| `PrAcquireCarSkill` +18h | GS `0x652C80` | 0(성공), 4(잘못된 스킬), 5(실패) — 쓰기 7곳 | 590 `0x563ACB` / 627 `0x57DF11`: 문구 함수 + `== 0` 이면 슬롯 등록 | 없음 |
| `PrAcquireGuildSkill` +14h | MA `0x482580`(`0x495740`) | 0(성공), 1(실패), 2(GP 부족), 3(직위), 4(습득 포인트 없음) | 590 `0x564A70` / 627 `0x57EEFF`: **자체 switch**(1 `stGuildAgentNotAvailable`, 2 `stShowMeTheGP`, 3 `stNoPower`, 4 `stInsufficientGuildSkillAcquirePoint` — 두 클라가 같은 문구), 0 만 문구 함수로 | 없음 |

상태는 전부 `정적 확인`(서버 값은 원본 EXE 의 `C6 4x disp imm` 쓰기를 처리기 범위에서 전수 스캔, 클라 문구는 문자열 참조 디코드). 16차의 "유저 스킬 구매 결과 0"·20차의 "UI 구매 정상 표시"는 이 표와 맞는다(0 은 양쪽에서 성공). 16차의 "차량 강화 결과 6"은 627 화면에서는 "획득한 스킬입니다"였을 것이다(`추론`).

**변환 대상은 `PrImproveSkill` 하나, 값 6~9 뿐이다.** 다른 세 패킷은 건드리지 않는다.

## 2. 구현

두 서버 모두 **`PrImproveSkill` 의 쓰기 함수(직렬화)** 를 디투어한다. 이 함수는 클래스 전용이다: 파일 전체에서 주소가 값으로 나오는 곳은 `PrImproveSkill` vtable 의 2번 칸 하나뿐이고 직접 `call`/`jmp` 도 없다(`정적 확인`, 시험이 스캔). 훅은 18h 바이트 객체의 **사본**을 만들어 결과 바이트만 627 번호로 바꾼 뒤 원본 쓰기 함수를 사본으로 부른다. 패킷 객체 자체는 바꾸지 않는다(같은 패킷이 두 번 쓰여도 같은 바이트, 다른 스레드가 객체를 읽어도 580 값 그대로). 원본 쓰기 함수는 객체에서 +14h(u16)·+16h(u8)만 읽고 기반 쓰기 함수는 빈 함수라(둘 다 본문 전체를 표에 고정) 사본으로 불러도 같다. 객체 첫 dword 가 `PrImproveSkill` vtable 이 아니면 변환 없이 원본 그대로(580 에는 그런 호출이 없다, 방어용).

| | GS (`rc627gs.dll`, 영역 `skillresult`) | MA (`rc627ma.dll`) |
| --- | --- | --- |
| 디투어 | `0x435400`, thiscall(ecx = 패킷, 아카이브) `ret 4` | `0x422320`, 같은 코드 |
| 원본 바이트(밀려나는 프롤로그 6바이트) | `55 8B EC 83 EC 08`(`push ebp / mov ebp,esp / sub esp,8`) | `55 8B EC 83 EC 08` |
| 본문(검사만) | `0x435406`~`0x43545D`(88바이트, `ret 4` 까지) | `0x422326`~`0x42237D` |
| 기반 쓰기 함수(검사만) | `0x733ED0`: `55 8B EC 51 89 4D FC 8B E5 5D C2 04 00` | `0x4D0BB0`: 같은 바이트 |
| vtable·칸 | `0x8D92AC`, 2번 칸 `0x8D92B4` = `00 54 43 00` | `0x6E2314`, 2번 칸 `0x6E231C` = `20 23 42 00` |
| 보내는 처리기(검사만) | `0x6533D0`: 객체 크기 `0x65340A 6A 18`, vtable `0x653434`, 값 쓰기 `0x653483`(7)·`0x6534A5`(4)·`0x6536AF`(6), +14h `0x6536C1`, 끝 `0x65379A` | `0x481D20`: `0x481D72 6A 18`, `0x481D9C`, `0x481DF4`(7)·`0x481E52`(4)·`0x481FA1`(8)·`0x4820E5`(9)·`0x4823A7`(`call 0x495A80` → +16h), +14h `0x4823C6`, 끝 `0x482570`; `0x495A80` 의 `0x495AEF`(7)·`0x495DC8`(6)·끝 `0x495DD7` |
| 스위치 | `[features] skill_result_remap`(기본 켬, GS `rc627.ini`) | `[features] skill_result_remap`(기본 켬, MA `rc627.ini`) |
| 로그 | `skillresult: PrImproveSkill result 6 -> 7 for the 627 client, value N (converted #n)`(처음 20건, 이후 1000건마다), 변환 없이 나간 것 처음 5건 | `skill_result: PrImproveSkill result 6 -> 7 for the 627 client, level N (converted #n)`(처음 몇 건 + 1000건마다) |
| 패치 수 | 173 → **174**(`anticheat=0` 이면 190) | 14 → **15** |

규칙은 두 DLL 이 같은 머리 파일 `native627\src\gs\wire_skillresult.h`(`improve_result_627`, `improve_reply_627`)를 쓴다.

### 바뀐 파일 (`native627\`)
- 새 파일: `src\gs\wire_skillresult.h`, `src\gs\hook_table_skillresult.h`, `src\gs\h_skillresult.cpp`, `src\ma\h_skill_result.cpp`, `tests\gs_tests_skillresult.cpp`, `tests\gs_image_round21.inc`
- 고친 파일: `src\gs\dllmain.cpp`(영역 한 줄, 버전), `src\ma\dllmain.cpp`·`src\ma\ma.h`(스위치, 버전), `src\ma\hook_table_ma.h`(21차 절 16곳 + vtable 상수), `build_agents.cmd`(MA 소스 한 개, `skill_result0` 이미지 시험), `tests\gs_image_test.cpp`(include·호출 2줄), `tests\agent_image_test.cpp`(`ma_test_skill_result`, 옵션 `skill_result0`), `tests\ta_tests.cpp`(규칙 시험), `tools\check_hooks_agents.py`(21차 관계 검사), `dist\gs\rc627.ini.sample`, `RESUME.md`(`README.md` 의 영역 표는 13차 이후 갱신되지 않고 있어 그대로 두었다)
- `tools\check_hooks.py` 는 고치지 않았다(표를 자동으로 읽는다: 44표 579곳).

### 산출물
`native627\dist\pinned-0.24.0\`(pinned-0.23.0 을 이어받음, 바뀐 것은 아래 셋):
- `rc627gs.dll` 0.24.0-round21 — SHA256 `DEF201F214317DF05F576B4B87827F5DF410CBCAED172D0E6E6FC890A922D082`
- `rc627ma.dll` 0.5.0-round21 — SHA256 `C9C662CE2E7C13F378E7823A1089DD5BC7436A08EF58E771C380AEDE3328B995`
- `rc627.ini.sample` — `4F1C0922…7BD2`(스위치 설명 추가)
- 나머지(aa·ca·ra·ta DLL, `MissionEatItem.txt`, `pcbangadv.xml`)는 pinned-0.23.0 과 같은 파일. `SHA256SUMS.txt` 갱신.
- pinned-0.24.0 의 GS 는 0.22.0-round19 + 이 영역 하나다(0.23.0 이라는 GS 판은 없다: pinned-0.23.0 의 GS 가 0.22.0-round19). 배치하지 않았다.

## 3. 시험 (`단위 확인`)

`build.cmd test` 전체 통과(2026-11-26 08:06):
- `gs_tests` 84,296(+583): `skillresult_rule`(0~255 전수: 6~9 만 +1, 어떤 값도 6 이 되지 않음, 사본만 바뀜), `skillresult_exe_bytes`(쓰기 함수 본문·`ret 4`·객체 읽기 2곳뿐, vtable 칸·RTTI 이름 `PrImproveSkill`, 주소 참조 1곳·직접 호출 0곳, vtable 저장 2곳(팩토리 `0x435391`, 처리기), 처리기의 +16h 쓰기 3곳 = {7, 4, 6}, `PrAcquireUserSkill` +14h 쓰기 8곳 = {0..4}, `PrAcquireCarSkill` +18h 쓰기 7곳 = {0, 4, 5}).
- `gs_image_test` 4,428(+1,305), anticheat0 214: `r21::test_skillresult` — 패치된 이미지에서 vtable 칸을 통해 쓰기 함수를 호출(가짜 아카이브), 결과 0~255 전수: 와이어 = 값 u16 + 627 번호 u8, 객체 불변, 스택 4바이트 제거, 같은 패킷 두 번 쓰기, 다른 클래스 객체는 변환 없음, 로그 줄.
- `ta_tests` 1,704(+264): 규칙. 에이전트 이미지 시험 `ma` 180(+30) / `guild_login_notify0` 176 / `guild_keys0` 180 / **`skill_result0` 180**(스위치 끔: 쓰기 함수가 580 코드 그대로, 6 은 6 으로 나감). DLL 적재 전(원본 580 코드)에도 같은 시험을 돌려 580 이 6 을 보내는 것을 확인.
- `check_hooks.py` 44표 579곳(capstone 있는 인터프리터로 따로 돌려 디투어 93개 프롤로그 디코드 통과), `check_hooks_agents.py --require-decode` ma 74곳(디투어 9): 21차 관계 검사 = 쓰기 함수 참조 1곳·직접 호출 없음, vtable 저장 2곳, 처리기 등록 1곳, 처리기 안의 +16h 쓰기 전수 = 표의 5곳, `0x495A80` 의 반환 값 2개 = 표, 값들이 `wire_skillresult.h` 의 580 상수와 같음.
- `dist\ta`·`dist\ca`·`dist\cs` DLL 은 빌드 전 파일로 되돌렸다. `dist\ma\rc627ma.dll` 은 새 0.5.0-round21. `dist\gs\rc627gs.dll` 은 관례대로 복사하지 않았다.

## 4. 실기 확인 절차 (verifier, 전부 미실시)

배치: 서버를 내린 뒤 `dist\pinned-0.24.0\rc627gs.dll` → `server\GameServer\`, `rc627ma.dll` → `server\Agent\Messenger\`. 기동 로그 `rc627gs ready: 174 patches applied`, `rc627ma ready: 15 patches applied`, 각각 `skillresult: skill_result_remap=1 …`, `skill_result: PrImproveSkill writer 0x422320 detoured …`.

1. **길드 스킬 강화(MA 경로)**: 길드장(직위 ≥ 0xFE) 캐릭터, GP 충분한 길드에서 길드 버프 강화 1회 → 팝업 제목 `wrImproveSkill` + `wrSuccess`, 문구 `stSucceedToImproveSkill`(25차에는 제목 `wrAcquireSkill` + `wrFail` "스킬 배우기 실패", 문구 `stLearnedSkill` "획득한 스킬입니다"였다). rx `PrImproveSkill` +16h = **7**(words[0] 상위 = 0x0007). MA 로그 `skill_result: PrImproveSkill result 6 -> 7 … level N (converted #1)`. 스킬 창의 단계 표시가 재로그인 없이 바뀌는지.
2. **차량 스킬 강화(GS 경로)**: K 창 차량 스킬(예 501) 강화 → 같은 성공 팝업, rx +16h = 7, GS 로그 `skillresult: … result 6 -> 7 … value N`, 이어서 `PcUpdateCarSkill`·`PcUpdateSkillPoint`, 강화 포인트 표시 갱신.
3. **실패 문구**: GP 부족 길드에서 강화 → +16h = **10**, 문구 `stShowMeTheGP`; 직위 낮은 길드원 → **9**, `stNoPower`; 강화 조건이 안 맞는 차량 스킬(비용 불일치 등) → **8**, `stFailToImproveSkill`. 제목은 셋 다 `wrImproveSkill` + `wrFail`.
4. **회귀(변환 없음)**: 유저 스킬 구매(`PrAcquireUserSkill` 0), 차량 스킬 습득(`PrAcquireCarSkill` 0), 길드 스킬 습득(`PrAcquireGuildSkill` 0) 뒤 문구가 20차와 같은지.
5. 이상하면 해당 서버 `rc627.ini` 에 `[features] skill_result_remap=0` 으로 끄고 비교.

## 5. 남은 불확실성

- 성공 코드일 때 클라는 +14h 를 `[스킬 관리자 +118h] +14h` 에 저장한다: 627 `0x57E0CB`~`0x57E0F1`(`call 0x4B5A4C`), 590 `0x563C3C`~`0x563C62`(`call 0x4A9846`) — 두 클라의 명령열이 같다(`정적 확인`). GS 경로에서는 남은 강화 포인트, MA 경로에서는 길드 스킬의 새 레벨이 같은 칸에 들어가는 것도 590 원래 동작이다. 다만 지금까지는 코드 6 이라 627 클라가 이 저장을 한 번도 하지 않았다 → 길드 강화 직후 차량 탭의 강화 포인트 표시가 잠깐 틀릴 수 있는지는 `미확인`(선행 명세 3.3). 실기 1번 뒤 K 창 차량 탭을 볼 것.
- 627 의 6(`stLearnedSkill`)을 서버가 낼 조건(이미 최고 단계 등)은 580 에 없다. 580 은 그런 요청에 7(→ 8 "강화 실패")을 낸다. 따로 구현하지 않았다.
- 실제 송신 루프가 쓰기 함수를 한 패킷에 몇 번 부르는지는 읽지 않았다(사본 방식이라 횟수와 무관). 로그의 `converted #n` 이 강화 1회에 2씩 늘 수 있다.
