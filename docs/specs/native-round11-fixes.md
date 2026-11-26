# round 11: PC방 판정 · 605 버프 · PcUserInPcBang · 뻥튀기 문구 (`rc627gs.dll` 0.14.0-round11)

2026-11-25. 명세 `reward-chat-pcbang-talisman.md` 5절의 구현 결과다.

**상태: 빌드·단위 시험·이미지 시험만 통과. 실기 확인 없음, 미배치.** `WORK\server\`에는 아무것도 쓰지 않았고 서버·클라이언트를 띄우지 않았다. DB는 건드리지 않았다(SELECT도 하지 않음).

상태 표기: `정적 확인`(원본 `native627\backup-original\GameServer\GameServer.exe`·`CenterServer.exe` 바이트를 capstone으로 직접 읽음) / `이미지 시험`(원본 EXE 이미지를 0x400000에 올리고 DLL 패치를 건 뒤 해당 서버 코드를 실제로 실행) / `추론` / `미확인`.

## 1. 결과물

| 파일 | 내용 |
| --- | --- |
| `native627\build\bin\rc627gs.dll` | 0.14.0-round11, 패치 156개(0.13.1 대비 +6). SHA256 `AA0702E2B0B0FEADB0CF7203E491806C25F9F893C0B68659543A1CD72EDB0E59` |
| `native627\dist\cs\pcbangadv.xml` | 새로 만듦. UTF-16 LE + BOM, CRLF, 기존 `server\CenterServer\pcbangadv.xml`(빈 `<PcRoomList>`)과 같은 선언·형식에 `Adventage` 두 줄 |
| `native627\dist\gs\rc627.ini.sample` | `[features] pcbang`, `popping_notice`와 `[pcbang] logins`, `minutes` 설명 추가 |
| `native627\src\gs\hook_table_pcbang.h`, `h_pcbang.cpp`, `wire_pcbang.h` | 새 영역 `pcbang` |
| `native627\src\gs\dllmain.cpp` | 영역 한 줄, 버전 |
| `native627\tests\gs_tests_pcbang.cpp`, `gs_image_round11.inc`, `gs_image_test.cpp`(include·호출 2줄) | 시험 |
| `native627\README.md`, `RESUME.md` | 영역 표 한 줄, round 11 절 |

`build.cmd test`: BUILD OK. gs_tests 81150 검사 0 실패, gs_image_test 1441 검사 0 실패, check_hooks 37표 430곳 일치(capstone 있는 인터프리터로 디투어 88곳 해독 통과), 작업본 `server\GameServer\GameServer.exe`와도 430곳 일치(읽기만 함).

## 2. 패치 지점

기대 바이트는 전부 DLL이 기동 때 검사하고(다르면 0x627로 종료), `gs_tests_pcbang.cpp`의 `pcbang_exe_bytes`가 원본 EXE에 고정한다.

| # | 주소 | 원래 바이트 | 바꾼 내용 | 근거 |
| --- | --- | --- | --- | --- |
| P1 | `0x00555A41` 29바이트 | `68 74 B4 8E 00 8B 4D F8 83 C1 1C E8 5F AB 08 00 F7 D8 1B C0 F7 D8 0F B6 C8 85 C9 74 3D` (클라 PC방 문자열을 `"_"`와 비교, 같으면 `je 0x555A9B`) | `jmp 스텁` + NOP 24. 스텁: `[ebp-8]`(패킷) `+14h`의 로그인 ID가 `rc627.ini [pcbang] logins`에 있으면 `0x555A5E`(서버의 원래 PC방 경로: `+0xA9C` 복사, `+0x940 = 1`), 없으면 `0x555A9B` | 정적 확인 + 이미지 시험(실제 `0x555A34..0x555A9B` 실행) |
| P2 | `0x00656A21` 13바이트 | `81 FA 5A 02 00 00 75 05 E9 6E FF FF FF` | `jmp 스텁` + NOP 8. 스텁: `edx == 602 \|\| edx == 605` → `0x65699C`(다음 항목), 아니면 `0x656A2E`(DB 갱신) | 정적 확인 + 이미지 시험(스킬 ID 0..65535 전부) |
| P3 | `0x00656D14` 32바이트 | `0F B6 4D F4 83 F9 01 75 08 66 C7 45 C0 59 02 EB 0F 0F B6 55 F4 83 FA 02 75 06 66 C7 45 C0 5A 02` | `jmp 스텁` + NOP 27. 스텁: iCafe 등급 1 → 601, 2 → 602, 그 밖에 `세션 +0x940 != 0`이고 605 정의 행이 있으면 605, 아니면 0. `word [ebp-40h]`에 쓰고 `0x656D34`로. 605일 때만 `[ebp-48h]`, `[ebp-44h]`(항목 +28h, +2Ch) = 0 | 정적 확인 + 이미지 시험(실제 `0x656D0E..0x656E42` 실행, 서버의 `0x706380`·`0x661A80`이 시험용 정의 맵에서 행을 찾고 서버가 만든 항목을 push_back 호출에서 확인) |
| P4 | `0x0055D5C9` | `E8 62 93 0F 00` (`call 0x656930`) | 호출 대상을 DLL 함수로. `세션 +0x940 != 0`이면 `PcUserInPcBang{+20 u8 = 1, +24 u32 = minutes}`(크기 0x1C, vtable `0x8DB384`)를 EXE의 new·큐로 보내고, 그 뒤 원래 `0x656930(인자 2개 그대로)` | 정적 확인 + 이미지 시험(EXE 소멸자가 파괴하는 객체를 가로채 vtable·필드 확인, 일반 세션은 할당 0회) |
| P5 | `0x0067059F` | `01` (`0x67059C  C6 40 45 01`) | `00` | 정적 확인 + 이미지 시험 |
| P6 | `0x00670932` | `00` (`0x67092F  C6 42 45 00`) | `01` | 정적 확인 + 이미지 시험 |

스텁 진입·복귀: 세 스텁 모두 함수의 ebp 프레임 그대로 `jmp`로 들어와 `push 주소 / ret`으로 나간다. 진입 시 스택에 쌓인 것이 없고, 복귀 주소 다섯 곳(`0x555A5E`, `0x555A9B`, `0x65699C`, `0x656A2E`, `0x656D34`)의 첫 명령이 eax·ecx·edx를 다시 읽는다(정적 확인). 바꾼 범위 안으로 들어오는 바깥 분기는 없다(함수 전체 분기 대상 전수 확인). P4의 디투어 인자 수는 `0x656930`의 `ret 8`(0x6572F1)과 호출부의 `push 0 / push 0`에 맞춘 2개다. 이미지 시험에서 esp 변화 0, ebx·edi 보존을 잰다.

### 명세와 다르게 읽었거나 덧붙인 것

1. **P3의 605 정의 검사(추가)**: 서버의 정의 조회 `0x706380`은 ID가 맵에 없으면 `int 3`(0x7063BC)이고, 바로 뒤 코드가 0번 행을 검사 없이 읽는다(정적 확인). 그래서 스텁이 605를 고르기 전에 맵(`0x964730 + 0x3C`)을 서버의 `0x661A80`으로 직접 찾아 행이 1개 이상일 때만 605를 쓴다. 없으면 항목을 넣지 않고 로그 `pcbang: WARNING skill 605 has no definition row`를 남긴다. 있으면 `pcbang: skill 605 has a definition row`(상태가 바뀔 때만 한 줄).
2. **P3의 +28h/+2Ch(추가)**: 서버는 합성 항목(601/602)의 +28h, +2Ch(저장 항목의 WaitTime·AffectTime 자리)를 **쓰지 않는다**. 스택 쓰레기가 그대로 `PcUpdateSkillUsing`에 실린다(정적 확인: 항목 `[ebp-70h]`에 +0..+24h만 기록). 605는 0, 0으로 채웠다(임의). 601/602는 580 그대로 둔다.
3. **PC방 플래그가 두 개다**: `+0x940`(로그인·`PrCenterUserLogin`이 쓰는 "PC방 세션")과 `+0x930`(CS가 보낸 `PcUpdatePcbangData` flags ≠ 0). `MrSuccess +66`은 `+0x930` 쪽이고, 605·`PcUserInPcBang`은 명세대로 `+0x940`을 본다. 구 PC방 부적(1003)을 쓰는 일반 세션은 CS가 flags에 bit31을 붙여 `+0x930 = 1`이 되므로 보너스 줄은 뜨고 605·PC방 상태는 안 뜬다(580 원본 동작, 1003은 자기 아이콘이 따로 있음). 바꾸지 않았다.
4. **605는 `skill_class_unknown`(round 8)에 기대므로 연결했다**: 아래 3절. 그 스위치를 끄면 605를 넣지 않는다.
5. **로그인 목록은 로그인마다 다시 읽는다**: 서버를 다시 띄우지 않아도 다음 로그인부터 적용된다.

## 3. 명세 "남은 불확실성" 중 닫은 것

### 1번 — 합성 항목 605를 다른 코드가 DB 행으로 취급하는가 → 정적으로 닫음

세션 사용 중 목록(`+0xEBC`)을 읽는 곳을 전부 찾았다(오프셋 `BC 0E 00 00` 참조 31곳, `SetSkillUsingRemainTick 0x53CD00` 호출 2곳).

| 경로 | 읽은 내용 | 605 영향 |
| --- | --- | --- |
| `0x656930` 첫 루프(틱 저장) | 항목마다 `0x53CD00`으로 DB 갱신, 실패하면 `ForcedClose CTC_Skill.cpp(0x32A = 810)`. 601·602만 건너뜀 | P2로 605도 건너뜀. P2가 없으면 IDX −1 갱신 실패 시 강제 종료 |
| **로그아웃** = 세션 종료 `0x55235C`의 `0x656930(0, 1)` | 첫 루프 → 목록 비움(`0x656AC4`) → `logout != 0`이면 바로 반환(`0x656AC9`) | 저장 안 됨. 다음 로그인 때 PC방 플래그로 다시 만든다 |
| `0x656930` 재적재 | 목록을 비우고 DB에서 다시 읽은(`0x53D0C0`) 뒤 합성 항목을 덧붙임 | 호출 때마다 605는 1개만 |
| **`PqUnuseSkill`** `0x656540` | 목록을 뒤지기 **전에** 스킬 분류 `0x4A8EF0`을 부르고 분류 0이면 결과 3으로 응답하고 끝(`0x6565DD`) | 605는 `0x4A8EF0`의 어느 범위에도 없어 580에서는 `int 3`(0x4A9124), round 8 패치(`skill_class_unknown`)가 걸리면 분류 0 → 응답 3 "취소 불가". 목록 검색·DB 호출에 닿지 않는다. 601·602는 원래 분류 0 |
| `PqCheatCode` 0x0C(`0x590362`) | 목록 전부에 `0x53CD00`, 결과 무시 | GM 전용, 580에서 601/602도 같음. 손대지 않음 |
| `0x65BE73`, `0x657620`, `0x657300`, `0x657590` | 스킬 ID 수집·효과 검색(ID 일치) | 605는 605로만 걸림 |

조치: `PqUnuseSkill{605}`가 `int 3`에 닿지 않으려면 round 8의 `skill_class_unknown`이 켜져 있어야 하므로, 그 스위치가 꺼져 있으면 DLL이 605를 아예 넣지 않고 경고를 남긴다. 기본(전부 켬)에서는 추가로 막을 경로가 없다.

부수 효과: 목록이 비어 있지 않으면 `0x656930`이 끝에서 타이머를 건다(`0x656FAA..0x656FE7`: `min(가장 짧은 남은 시간, 300000) + 1000`과 0x2710을 `0x7657F0`에 넘김 — 정적 확인). 이 타이머가 `0x656930`을 다시 부르는 것으로 `추론`한다. 그렇다면 PC방 세션은 605 때문에 약 5분마다 목록 재적재와 `PcUpdateSkillUsing` 재전송이 일어난다(iCafe 세션과 같은 동작).

### 3번 — 로그인 ID 필드 형 → 정적으로 닫음

`0x555968 mov edx,[ebp-8] / add edx,14h / push edx / call 0x41DA60`: `0x41DA60`은 인자가 가리키는 곳의 값을 문자열 포인터로 읽고 그 앞 10h를 헤더로 쓰는 `CStringA::operator=(const CStringA&)`이다(`mov eax,[ebp+8] / mov ecx,[eax] / sub ecx,10h`). 따라서 `패킷 +14h`는 문자 포인터 하나(CStringA)이고 스텁의 `*(const char**)(pkt+20)`이 맞다. PC방 경로의 `+1Ch`도 같은 형이다(`mov eax,[edx+1Ch] / push eax`).

### 5번(명세 6번) — 파티 미션 성공 경로의 +66/+69 → 정적으로 닫음

`MrSuccess` vtable `0x8D7D30`을 쓰는 명령은 EXE 전체에 생성자 `0x429A80` 한 곳뿐이고, 그 생성자를 부르는 곳은 팩터리(`0x429A5F`)와 `0x6703C0`(`0x6704D8`) 둘뿐이다. 즉 GS가 만드는 `MrSuccess`는 전부 `0x6703C0`을 지나고, `0x6703C0`의 호출처도 `0x682116` 하나다. 파티 미션 전용 송신 경로는 없다. `native-stage12-c1`의 `+69 = 0`은 같은 함수의 세 조건(뻥튀기 사용 중이거나 +48·+52가 0이 아님) 중 하나였다는 뜻이다(그 캐릭터의 `SkillUsingInfo`는 보지 않았음 — `미확인`). `+66`은 항상 세션 `+0x9AC` 바이트0이다(`0x67100A`).

### 4번 — `pcbangadv.xml`의 `Type` 10진 파싱 → 대부분 닫음

CS 로더(`0x441AE0` 근처)는 `<PcbangType Ip Type>`와 `<Adventage Type MissionExpRatio MissionRainRatio JewelRatio RaceRpRatio>`를 읽고 `Type`은 `0x417CF0` → `0x4659A0` → 자체 파서 `0x4663F0`으로 간다. 이 파서는 `0x` 접두면 16진, `0`으로 시작하면 8진, 그 밖에는 10진 분기로 간다(정적 확인; 10진 자릿수 루프 본문은 끝까지 읽지 않음 — `추론`). `268435456`은 10진 분기다. **`Type` 값을 0으로 시작하게 쓰면 8진으로 읽힌다.** IP 키 바이트 순서(`0x472670`)는 여전히 `미확인`.

### 닫지 못한 것

- 627 클라이언트가 합성 항목(IDX −1, 시간 0)을 버프 칸에 그리는지, `PcUserInPcBang` 뒤 HUD가 어떻게 바뀌는지: `미확인`(클라이언트 처리기는 패킷을 큐에 넣기만 하고 실제 처리는 다른 곳이라 이번에 읽지 않음).
- 627 원본 서버의 PC방 판정·605 송신 시점: `미확인`. 규칙 전체가 임의다.
- 605 정의 행이 GS 기동 때 실제로 적재되는지: 명세의 `DB 확인`(행 있음)까지. 실기에서는 위 로그 한 줄로 알 수 있다.

## 4. 뻥튀기 문구(+69) 검산

`0x6703C0`이 `+45h`(= 와이어 +69)를 쓰는 곳은 넷뿐이다(함수 전체에서 `[reg+45h]` 쓰기 전수: `0x67059C`, `0x67092F`, `0x670D56`, `0x670D6C`).

```
0x67059C  mov byte [eax+45h], 1          ; 시작값                       (P5: 0)
0x67091A  fldz / fcomp [ebp-0A4h] / fnstsw ax / test ah,44h / jnp 0x670933
          ; [ebp-0A4h] = 뻥튀기 계수(스킬 1006 있으면 값×0.01−1, 없으면 0). 0과 같으면 C3=1 → ah&44h = 40h(비트 1개, 홀수 패리티) → jnp 성립 → 건너뜀
0x67092F  mov byte [edx+45h], 0          ; 뻥튀기 "있음"일 때만 실행     (P6: 1)
0x670D4A  cmp [edx+30h],0 / je / mov byte [eax+45h],0     ; +48 ≠ 0 이면 0   (그대로)
0x670D60  cmp [ecx+34h],0 / je / mov byte [edx+45h],0     ; +52 ≠ 0 이면 0   (그대로)
```

+48/+52에 들어가는 몫(정적 확인): 경험치 부적(1005) → +48, 길드 효과 0x335 → +48, 차 경험치 부적(1002) → +52. 뻥튀기 몫은 "1005가 있거나 PC방 보너스 플래그(`[ebp-80h]`)나 iCafe(`[ebp-7Fh]`)가 서 있을 때"만 +48에, "1002가 있거나 같은 두 플래그"일 때만 +52에 더해진다(`0x670C46..0x670D00`).

| 사용 중 부적 | 뻥튀기 계수 | +48 | +52 | 580 원본 +69 | 패치 뒤 +69 | 기대 |
| --- | --- | --- | --- | --- | --- | --- |
| 없음 | 0 | 0 | 0 | **1** (문구) | **0** | 0 — 문구 없음 |
| 경험치 부적만 | 0 | > 0 | 0 | 0 | 0 | 0 |
| 뻥튀기만 (일반) | ≠ 0 | 0 | 0 | 0 | **1** (문구) | 1 — "경험치 부적과 함께만" |
| 둘 다 | ≠ 0 | > 0 | 0 | 0 | 0 | 0 |
| 뻥튀기만 (PC방/iCafe) | ≠ 0 | > 0 (뻥튀기 몫) | > 0 | 0 | 0 | 0 — 클라이언트의 아이템 사용 규칙(`CL 0xBA711B`: PC방이면 허용)과 같음 |

이미지 시험 `r11::test_popping_notice`가 패치된 실제 세 조각(`0x670596`, `0x67090E`, `0x670D44`)을 순서대로 실행해 위 다섯 줄과 차 경험치 부적 경우를 확인한다. 단위 시험 `pcbang_popping_notice_table`은 같은 표를 580식·627식 두 함수로 돌린다.

남는 모서리(`추론`): 경험치 부적이 있어도 기본 경험치가 작아 몫이 0으로 절사되면(+48 = 0) 뻥튀기와 함께일 때 문구가 뜬다. 보상 표가 정상 값이면 생기지 않는다.

## 5. 임의 규칙

원본 627 서버 규칙을 알 수 없어 정한 것들이다.

| 규칙 | 값 |
| --- | --- |
| PC방 판정 | 로그인 ID가 `rc627.ini [pcbang] logins=`(쉼표 구분, 앞뒤 공백 무시, ASCII 대소문자 무시, 항목 전체 일치)에 있음. 또는 CS `pcbangadv.xml`의 `<PcbangType Ip=… Type=…/>`(원본 경로). 기본은 전원 일반 |
| 클라이언트 PC방 문자열 | 판정에 쓰지 않음(`"_"`, `"0"` 무엇이든). `PCBangLogin` 로그와 UserManager 등록(`0x514370`)은 그대로 — 쓰이는 곳은 로그와 GM 치트 목록(`0x5144D0`)뿐(정적 확인) |
| PC방 비율 | 미션 경험치 1.2, 미션 Rain 1.2, Jewel 1.0, RaceRp 1.2 (`pcbangadv.xml`) |
| `PcUserInPcBang +24` | `[pcbang] minutes=`, 기본 1440, 범위 1..525600(밖이면 1440). 서버는 줄이지 않는다. 캐릭터 입장마다 다시 보냄 |
| 605 항목의 +28h/+2Ch | 0, 0 |
| iCafe 등급과 PC방이 겹치면 | iCafe(601/602) 우선, 605 없음 |
| NW PC방 플래그 `+0x10B8` | 켜지 않음(`0x5A9460`을 부르지 않고 패킷만 보냄) |
| 뻥튀기 문구 | 뻥튀기 사용 ∧ +48 = 0 ∧ +52 = 0 일 때만 |

스위치 `pcbang`, `popping_notice`는 개발용이다(기본 켬, 끄면 580 동작과 `switches: WARNING`). `[pcbang]` 절은 스위치가 아니라 게임 규칙 설정이다.

## 6. 배치할 것 (서버를 내린 뒤)

| 원본 | 복사 위치 | 비고 |
| --- | --- | --- |
| `native627\build\bin\rc627gs.dll` | `server\GameServer\rc627gs.dll` | 0.14.0-round11 |
| `native627\dist\cs\pcbangadv.xml` | `server\CenterServer\pcbangadv.xml` | 기존 파일(빈 목록)을 먼저 따로 남길 것. 없어도 문구·아이콘은 정상이고 비율만 1.0 |
| (PC방 계정을 시험할 때만) `server\GameServer\rc627.ini`에 `[pcbang]`<br>`logins=testuser` | — | 파일이 없으면 새로 만든다. `[features]`는 넣지 않는다. 서버가 떠 있어도 다음 로그인부터 적용 |

SQL 설치는 없다. 다른 에이전트 DLL은 바뀌지 않았다(`build.cmd`가 `dist\ta·ma·ca·cs`의 DLL을 같은 소스로 다시 빌드해 덮어쓴 것은 평소와 같다).

기동 로그(`server\GameServer\log\rc627_gs.log`)에서 볼 줄: `rc627gs loaded: version=0.14.0-round11`, `patch ok pcbang_login(0x555A41)`, `pcbang_tick(0x656A21)`, `pcbang_pick(0x656D14)`, `call-replace ok pcbang_enter(0x55D5C9)`, `patch ok popping_start(0x67059F)`, `popping_charm(0x670932)`, `pcbang: the client's PC room text is ignored; … (now: '<목록>' …)`, `rc627gs ready: 156 patches applied`.

## 7. 실기에서 볼 것

### 일반 계정 (`rc627.ini` 없음 또는 `logins`에 없음) — 실행 인자의 PC방 토큰은 지금처럼 `"0"` 그대로

1. 로그인·캐릭터 입장 정상. GS 로그에 `pcbang: login … is a PC room session` 없음.
2. 입장 직후 `PcUserInPcBang` 수신 없음. `PcUpdateSkillUsing`에 605 없음(버프 칸에 "PC방 혜택" 없음).
3. 6200 미션 성공: `MrSuccess +66 = 0`, `+69 = 0`. 채팅에 `<PC방 보너스를 받았습니다>`와 `경험치 부적을 사용하고 있는 상태에서만…` 둘 다 없음.
4. CS 로그·GS 패킷 로그에서 `PcUpdatePcbangData` flags = 0.
5. 뻥튀기 부적(1006)만 사용 → 미션 성공 `+69 = 1`(문구 표시). 경험치 부적(1005)과 함께 → `+69 = 0`, `+48 > 0`.
6. 회귀: 스킬 사용·해제, 부적 사용, 로그아웃·재로그인에서 `ForcedClose CTC_Skill.cpp(810/819)` 없음.

### PC방 지정 계정 (`[pcbang] logins=testuser`, `pcbangadv.xml` 배치)

1. 로그인 때 GS 로그 `pcbang: login #n 'testuser' is a PC room session`.
2. 캐릭터 입장 직후 `PcUserInPcBang{1, 1440}` 수신(GS 로그 `pcbang: PcUserInPcBang{1, 1440 min} #n to character …`), 로그 `pcbang: skill 605 has a definition row`, `PcUpdateSkillUsing`에 스킬 605 항목(IDX −1). 버프 칸에 "PC방 혜택" 아이콘이 뜨는지, HUD PC방 표시, 1시간 안내 문구.
   - 로그가 `WARNING skill 605 has no definition row`면 GS가 605 정의를 적재하지 않은 것이다(DB `RC_GetSkillList`·`RC_GetSkillInstanceList` 쪽 문제, 아이콘만 안 나옴).
3. 미션 성공 `+66 = 1`(보너스 줄), 차량 경험치가 일반 계정 대비 약 1.2배, `+69 = 0`. CS가 `PcUpdatePcbangData{flags = 0x10000000, 1.2, 1.2, 1.0, 1.2}`를 보내는지 — 비율이 1.0이면 `Type="268435456"` 파싱이나 파일 배치 문제.
4. 뻥튀기만 사용 → `+69 = 0`(PC방에서는 뻥튀기가 효과 있음: `+48`·`+52`에 뻥튀기 몫).
5. 버프 칸의 605를 우클릭 등으로 해제 시도(`PqUnuseSkill{605}`) → 응답 3, 서버 생존, 아이콘 유지.
6. 5분 이상 접속 유지: 주기 갱신(약 301초) 뒤 강제 종료 없음, 605 유지.
7. 605가 붙은 채 로그아웃 → `SkillUsingInfo`에 605 행이 생기지 않음(SELECT) → 재로그인 뒤 다시 605.
8. 채널 이동·재입장 때마다 `PcUserInPcBang` 다시 수신.
9. `logins=`에서 지운 뒤 재로그인 → 일반 계정 동작으로 돌아감(서버 재기동 없이).

### 못 한 것

- 실기 전부(위 목록).
- 클라이언트 쪽에서 605 항목·`PcUserInPcBang`이 화면에 어떻게 나타나는지의 정적 확인.
- `pcbangadv.xml` IP 지정 PC방 경로(행 없음, IP 키 바이트 순서 미확인).
