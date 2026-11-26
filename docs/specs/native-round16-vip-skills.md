# rc627gs 0.19.0-round16 — VIP 카드 스킬 603/604(지속 상한·분류)와 사용 중 스킬 타이머 중복 제거 (새 영역 `vipskill`)

작성 2026-11-26. 선행 명세: `charm-use-failures.md` 2절(VIP 카드)·3절(일괄 `PcUpdateSkillUsing`). 이전 판: 0.18.0-round15.
상태 표기: `정적 확인`(원본 EXE 바이트를 capstone으로 직접 디스어셈블) / `시험 확인`(이미지 시험에서 실제 서버 코드를 실행) / `추론` / `미확인`.
주소는 전부 580 `GameServer.exe`(ImageBase 0x400000, `native627\backup-original\GameServer\GameServer.exe`).

## 0. 상태

- **실기 확인: 없음.** 서버·클라이언트를 띄우지 않았고, `server\` 아래는 건드리지 않았다(배치하지 않음: `server\GameServer\rc627gs.dll`은 0.18.0 `6A6DE780…9E33` 그대로). DB 쓰기 없음, IDA 쓰기 없음.
- 빌드·시험: `native627\build.cmd test` → `BUILD OK`. `gs_tests` 82,367 검사 0 실패(0.18.0: 82,254), `gs_image_test` 2,074 검사 0 실패(0.18.0: 1,721), `anticheat0` 214 검사 0 실패. `check_hooks`(pe-review 인터프리터, capstone 있음): 41표 535곳(디투어 91, 기대 바이트 444) 일치, 디투어 91개 프롤로그 해독 통과.
- 패치 수: **169**(0.18.0의 165 + 4: 바이트 패치 1, 디투어 1, 호출 교체 2). `[test] anticheat=0`이면 185.
- 산출물: `native627\dist\pinned-0.19.0\`(6절). `dist\gs\rc627gs.dll`은 건드리지 않았다(`dist\gs\rc627.ini.sample`만 스위치 3줄 추가).
- **임의 값 2개**: VIP 카드 지속 상한 14일, 603/604의 스킬 분류 1. 627 원본 서버의 규칙은 모른다. 로그·주석·ini 예시에 `ARBITRARY`로 적었다.
- 이 DLL만으로는 VIP 카드가 동작하지 않는다. 클라이언트가 송신하려면 `GetContentRelease`에 `VIPSystem`이 있어야 한다(`charm-use-failures.md` 2.3, SQL 쪽 작업).

## 1. 패치 표

| # | 스위치(기본 1) | 주소 | 원본 바이트 | 바뀐 뒤 | 종류 |
|---|---|---|---|---|---|
| V1 | `vip_charm_limit` | `0x657CF7` (13) | `81 7D F0 00 2A 75 15` `0F 86 5B 01 00 00` = `cmp dword [ebp-10h],15752A00h` / `jbe 657E5F` | `E9 rel32`(DLL `stub_charm_limit`) + `90`×8 | 바이트 패치 |
| V2 | `vip_skill_class` | `0x4A8EF0` (8) | `55 8B EC 51 0F B7 45 08` = `push ebp` / `mov ebp,esp` / `push ecx` / `movzx eax,word [ebp+8]` | `E9 rel32`(DLL `hook_skill_class`), 나머지 3바이트는 그대로(트램펄린이 `0x4A8EF8`로 복귀) | 디투어 |
| V3a | `skill_timer_dedupe` | `0x656FE7` (5) | `E8 04 E8 10 00` = `call 7657F0` | `call` DLL `hook_timer_add` | 호출 교체 |
| V3b | 같음 | `0x566E7E` (5) | `E8 AD FA 0E 00` = `call 656930` | `call` DLL `hook_timer_fired` | 호출 교체 |

기대 바이트(패치 전에 전부 대조, 하나라도 다르면 프로세스 종료 0x627): `hook_table_vipskill.h`의 19곳. 주변 문맥(아래 2절)까지 고정했다.

## 2. 디스어셈블로 다시 확인한 것 — 전부 `정적 확인`

### 2.1 V1: `PqUseCharmItem` 처리기 `0x6578B0`의 지속 상한

| 주소 | 바이트 | 내용 |
|---|---|---|
| `657AEA` | `66 8B 51 3C 66 89 55 E0` | 부적 정의 `+3Ch`(SkillID) → `word [ebp-20h]` |
| `657CD4` | `99 6A 00 68 E8 03 00 00 52 50 E8 7D B7 0D 00` | 인스턴스 `+8`(지속 초) × 1000 (64비트 곱 `0x733460`) |
| `657CE3` | `8B 8D 14 FF FF FF 33 F6 03 C1 13 D6` | `+ [ebp-0ECh]`(사용 중 항목의 남은 ms, 합산 조건이 아니면 0), `add`/`adc` |
| `657CEF` | `89 45 F0 89 55 F4 75 0D` | 합 → `[ebp-10h]:[ebp-0Ch]`; 상위 dword ≠ 0이면 `jne 657D04`(adc의 플래그) |
| `657CF7` | `81 7D F0 00 2A 75 15 0F 86 5B 01 00 00` | **패치 자리**: 하위 dword > 360,000,000(100시간)이면 아래로 |
| `657D04` | `6A 1C E8 7D B3 0D 00` … `657D8C C6 42 14 08 0F B7 45 E0` | `PcItemCannotUse{+14h = 8, +18h = word [ebp-20h]}` 송신 후 처리기 종료(`jmp 6597A4`) |
| `657E5F` | `8B 85 60 FF FF FF 50` | 상한 이내: 처리 계속 |

- `0x6578B0` 전체(0x1F10바이트)를 선형 디스어셈블해 `657CF7..657D03` 안으로 들어오는 분기가 없음을 확인했다(앞의 `jne`는 `657D04`로 간다).
- 두 출구 모두 서버 코드가 eax/ecx/edx를 읽기 전에 다시 싣는다(`657D04 push 1Ch / call`, `657E5F mov eax,[ebp-0A0h]` / `lea ecx,…`). esi(= 0, `657CE9`)는 cdecl 도우미가 보존한다.

스텁 동작: `skill = word [ebp-20h]`, `total = dword [ebp-10h]` → `charm_within_limit(skill, total)`(`wire_vipskill.h`). 603·604면 상한 **1,209,600,000 ms(14일, 임의)**, 그 밖의 스킬은 원래 값 360,000,000 ms. 이내면 `0x657E5F`, 넘으면 `0x657D04`로 간다. 상위 dword 검사는 서버 코드 그대로다.

14일로 정한 이유(임의): KR 정의의 인스턴스 (603,1)·(604,1)이 둘 다 604800 s(7일)라 100시간 상한에서는 첫 사용부터 거절된다. 14일이면 카드 한 장 위에 한 장을 더 쌓을 수 있고(정확히 14일은 통과, `jbe`와 같은 `<=`), 세 번째는 `{8}`로 거절된다. 14일 = 1.2096×10⁹ ms는 u32(49.7일)와 양의 i32(24.8일) 안이다.

### 2.2 V2: 스킬 분류 `0x4A8EF0`

- cdecl, 스택 인자 1개(u16을 dword로 push), 답은 `al`, `4A9127 8B E5 5D C3`(plain ret). 호출자는 EXE 전체에서 둘뿐이다(코드 섹션 `E8` 전수 검색): `6565D0`(PqUnuseSkill 처리기 `0x656540`), `657B0C`(PqUseCharmItem). 둘 다 `add esp,4`.
- `6565D0 call / add esp,4 / movzx ecx,al / test / jne 65664A`: 분류 0이면 `PrUnuseSkill` 결과 3(취소 불가).
- `657B0C call / add esp,4 / mov [ebp-25h],al` → `657E8B movzx eax,byte [ebp-11h] / test / je 6581AF / movzx ecx,byte [ebp-25h] / test / jne 658023`: 같은 스킬이 사용 중(`[ebp-11h]`)인데 분류가 0이면 `PcItemCannotUse{6}`.
- 603·604는 함수의 하드코딩 범위 밖이다(580은 `int 3`, round 8 `skill_class_unknown`으로 분류 0). 601·602는 `4A90DB`에서 0.

훅 동작: 인자의 하위 16비트가 603·604면 **1을 돌려준다(임의: 부적 스킬 1001~1303과 같은 분류)**. 다른 ID는 트램펄린으로 서버 함수를 그대로 실행한다(`skill_class_unknown` 패치 포함).

분류 1의 결과(`정적 확인`은 분기까지, 그 뒤 동작은 `charm-use-failures.md` 1.2절 6·8행 기준 `추론`):
- 같은 카드를 다시 쓰면 `{6}` 대신 "같은 스킬 사용 중" 경로(인스턴스 값이 같으므로 시간 합산)로 간다. 합산 뒤 V1 상한(14일)이 적용된다.
- 603 사용 중 604 사용은 SkillID가 달라 따로 올라간다(공존).
- `PqUnuseSkill{603|604}`가 결과 3 대신 다른 부적과 같은 취소 경로(`0x53CE80`)로 간다. 취소를 막고 싶으면 이 훅을 PqUseCharmItem 호출(`657B0C`)에만 걸도록 바꿔야 한다 — 규칙 결정 사항.
- 설치 순서: 영역 `skillparam`이 `0x4A8EF0` 프롤로그를 기대 바이트로 확인하므로 `vipskill`은 그 뒤(영역 목록 맨 끝)에 설치한다.

### 2.3 V3: 사용 중 스킬 만료 타이머(이벤트 10000)

| 주소 | 바이트 | 내용 |
|---|---|---|
| `656FA8` | `75 42` | 사용 중 목록이 비면 타이머 등록 건너뜀 |
| `656FAA` | `81 7D E0 E0 93 04 00` … | 지연 = min(가장 짧은 남은 시간, 300000) |
| `656FD1` | `6A 01 8B 45 E0 05 E8 03 00 00 50 68 10 27 00 00 8B 8D EC FC FF FF` | `push 1` / `push 지연+1000` / `push 2710h` / `ecx = 세션` |
| `656FE7` | `E8 04 E8 10 00` | **교체**: `call 7657F0` |
| `656FEC` | `8B 4D E8 E8 CC 72 0E 00` | 목록 락 해제(등록은 락 안에서 일어난다) |
| `7657F0` | `55 8B EC 51 89 4D FC 8B 4D FC E8 11 FA FF FF` … `76582F 8B E5 5D C2 0C 00` | thiscall(세션, 이벤트, 지연, one_shot) `retn 0Ch` → `al`. 세션 상태(`+1Ch`, `0x765210`)가 1일 때만 관리자 `0x9642A0`의 `0x7684D0`을 부른다 |
| `7684D0` | — | 노드 할당, `768641 call [96D350]`(서버 틱) + 지연. **같은 세션·이벤트의 기존 타이머를 찾지 않는다.** 호출자는 `76581B` 하나 |
| `765840` → `768830` | — | 이벤트 번호로 타이머 제거. 호출 13곳의 이벤트: 17D4h, 2711h, 17D5h, 4BAF0h×3, 2715h, 271Ch, 271Bh, 189Dh×2, 189Eh×2 — **2710h는 없다** |
| `566870` | `566885 call 765210` | 세션 이벤트 처리기: 세션 상태가 1이 아니면 아무것도 안 하고 끝 |
| `5669F7` | `81 BD 7C FD FF FF 10 27 00 00 0F 84 6D 04 00 00` | 이벤트 2710h → `566E74` |
| `566E74` | `6A 00 6A 00 8B 8D 80 FD FF FF` / `566E7E E8 AD FA 0E 00` | `0x656930(세션, 0, 0)` — **교체** |

`0x656930`의 호출자 9곳(`55235C`, `55D5C9`, `566E7E`, `590381`, `5904B5`, `655270`, `656823`, `657AD3`, `6596E8`)이 부를 때마다 타이머가 하나씩 늘고, 터질 때마다 다시 하나를 등록하므로 개수가 줄지 않는다(명세 3절과 일치).

DLL 동작(`wire_vipskill.h`의 규칙 함수 4개, 세션별 기록 = `{대기 중, 만료 틱}`, 틱은 `[0x96D350]`의 u32 ms, 부호 있는 차로 비교해 랩어라운드에 안전):
1. `hook_timer_add`(이벤트 10000, one_shot 1일 때만 개입): 기록이 "대기 중"이고(만료 틱이 아직 미래) 그 만료가 `지금 + 지연 + 1000 ms` 이하면 **등록을 건너뛰고 1을 돌려준다**(호출자는 반환값을 읽지 않는다). 아니면 서버 함수를 그대로 부르고, 답이 1이면 기록을 더 이른 만료로 갱신한다. 답이 0(세션 상태 ≠ 1)이면 기록하지 않는다.
2. `hook_timer_fired`(이벤트 처리기의 호출): 기록의 만료가 `지금 + 2000 ms` 이하면 기록을 지운다(그 타이머가 돌아온 것). 훨씬 먼 미래면 다른(옛) 타이머이므로 둔다. 그 뒤 서버의 `0x656930`을 인자 그대로 부른다.
3. 만료 틱이 지난 기록은 믿지 않는다(이벤트가 버려졌을 수 있다: 처리기는 세션 상태가 1이 아니면 그냥 끝난다).
4. 세션 종료(`at_session_end`) 때 기록을 지운다.

안전하다고 본 근거와 남는 위험:
- 건너뛰는 것은 "이미 대기 중인 타이머가 새 타이머보다 늦지 않게(최대 1초 차) 온다"가 확인될 때뿐이다. 대기 중 타이머가 사라지는 경로는 (가) 이벤트 번호 지정 제거 — 2710h를 넘기는 곳이 없음(`gs_tests`가 13곳 전부 고정), (나) 세션 상태 ≠ 1에서 이벤트가 버려짐 — 그때는 이미 만료 틱이 지났으므로 규칙 3으로 다음 호출이 다시 등록한다, (다) 세션 종료 — 규칙 4.
- 실패해도 580보다 나빠지는 경우는 "기록은 미래인데 실제 타이머가 없는" 경우뿐이고 위 세 경로 밖에서는 찾지 못했다. 그 경우의 증상은 만료 통지가 기록 시각까지 늦어지는 것이다(최대 301초). 타이머 관리자의 발화 정밀도(예정보다 2초 넘게 일찍 터지는지)는 읽지 않았다 — `미확인`. 일찍 터져도 기록이 남을 뿐 타이머를 잃지는 않는다(그 이벤트의 `0x656930` 호출이 새 지연을 계산하고, 기록보다 이르면 등록한다).
- 클라이언트에 보이는 차이: 같은 만료 순간의 `PcUpdateSkillUsing` N건 → 1건, `SetSkillUsingRemainTick` DB 호출도 그만큼 준다. 580과 다른 동작이며 원본 627 서버가 어땠는지는 모른다.
- 문제가 보이면 `rc627.ini [features] skill_timer_dedupe=0`으로 이 조각만 끌 수 있다.

## 3. 로그 (`log\rc627_gs.log`)

- 로드 시(스위치마다 한 줄):
  - `vipskill: vip_charm_limit=1: PqUseCharmItem duration limit for the skills 603 / 604 (VIP cards) is 1209600000 ms = 14 days (ARBITRARY VALUE, the 627 limit is not known); every other skill keeps the 580 limit 360000000 ms = 100 hours`
  - `vipskill: vip_skill_class=1: skill class lookup 0x4A8EF0 answers 1 for the skills 603 / 604 (ARBITRARY: …)`
  - `vipskill: skill_timer_dedupe=1: the skills-in-use refresh 0x656930 arms its session timer 10000 only when no timer of the session is pending that is due within 1000 ms of the new one (…)`
- 실행 중:
  - `vipskill: charm skill 603 passes the duration test #N: 604800000 ms in all, VIP card limit …`(580 상한이라면 거절됐을 사용만, 처음 20번 + 1000번마다)
  - `vipskill: charm skill 604 refused #N: … above the VIP card limit … -> PcItemCannotUse{8}`
  - `vipskill: skill class of 603 asked #N: 1 (ARBITRARY, …)`(처음 10번)
  - `vipskill: skills-in-use timer left out #N (character C): one is pending, due in D ms; asked for X ms (580 would arm a second one)`(처음 10번 + 10000번마다)

## 4. 시험

### 4.1 단위 (`gs_tests`, `tests\gs_tests_vipskill.cpp`)

- `vipskill_charm_limit`: 상수(100시간 = 15752A00h, 14일 = 48190800h = 7일 카드 2장), 603·604만 14일이고 601·602·605·1001·1006·1303·2001·20001 등은 100시간에서 1 ms 단위로 갈림.
- `vipskill_timer_rules`: 등록·건너뛰기·슬랙 경계(1000/1001 ms)·더 이른 타이머·발화 여유 경계(2000/2001 ms)·지난 기록 불신·틱 랩어라운드.
- `vipskill_exe_bytes`: 표의 19곳 + `kPcbRefresh`가 원본 EXE와 같음. 패치 13바이트의 즉치값과 `jbe` 목적지, 앞 `jne`의 목적지, 합 계산 27바이트, `0x4A8EF0`의 `ret`와 두 호출자의 rel32, `0x7657F0`의 `retn 0Ch`, 이벤트 분기의 목적지, `0x656930`의 `retn 8`, 관리자의 시계 포인터. 코드 섹션 전체에서 `call 765840` 13곳을 찾아 넘기는 이벤트가 전부 2710h가 아님, `call 7684D0`이 `76581B` 하나뿐임.

### 4.2 이미지 (`gs_image_test`, `tests\gs_image_round16.inc`) — `시험 확인`

원본 이미지에 DLL 패치를 적용한 상태에서:
1. **V1**: 처리기 프레임을 만들고 서버 코드 `0x657CE3`부터 실제로 실행(합 계산, 서버의 상위 dword 검사, DLL 스텁). 두 출구에는 표시값을 돌려주는 `mov eax,N / ret`을 잠시 심었다. 일반 스킬 11종은 100시간에서 정확히 갈리고, 603·604는 7일 통과, 7일 + 7일 통과, 7일 + 7일 + 1 ms 거절, 세 번째 카드 거절, 상위 dword ≠ 0·자리올림은 스킬과 무관하게 거절. esp·ebx·edi 보존 확인.
2. **V2**: 디투어된 `0x4A8EF0`을 호출자처럼 호출. 603·604(상위 워드에 쓰레기가 있어도) → 1, 그 밖의 18개 ID는 서버 함수의 답(601·602·605·707 → 0, 1001·1303·10000·20001 → 1 등). 두 호출자는 여전히 `0x4A8EF0`을 부른다. round 8 시험의 "분류 0" 목록에서 603만 뺐다.
3. **V3**: `0x656FE7`·`0x566E7E`의 새 호출 대상을 직접 호출. 시계 `[0x96D350]`와 `0x7657F0`·`0x656930`은 기록기로 대체. 첫 등록 통과 → 이후 같은 만료·늦은 만료·900 ms 이른 만료는 건너뜀 → 16초짜리는 새로 등록 → 다른 세션은 별도 → 다른 이벤트·반복 타이머는 무조건 통과 → 이벤트 도착 뒤 다시 등록 → 옛(먼) 타이머 도착 시 기록 유지 → 버려진 이벤트(시간 경과) 뒤 재등록 → 세션 상태 ≠ 1(답 0)은 기록 안 함. 틱은 0xFFFF0000에서 시작해 시험 도중 랩어라운드한다.
4. 로그 줄 7개 확인(로드 3줄, 실행 4줄).

실행하지 않은 것: 실제 `PqUseCharmItem` 처리기 전체, 실제 타이머 관리자·세션 이벤트 큐, 세션 종료 고리에서의 기록 삭제, DB 프로시저.

## 5. 실기 확인 절차 (verifier, 아직 안 함)

전제: ① `server\GameServer\rc627gs.dll`을 `dist\pinned-0.19.0\rc627gs.dll`로 교체(서버 정지 중), ② `GetContentRelease`에 `VIPSystem` = true(SQL 작업), ③ 시험 캐릭터가 20071·20072를 여러 장 갖고 그 행의 `ItemIDX <> 0`(`charm-use-failures.md` 1.5).

1. 기동 로그에 `rc627gs loaded: version=0.19.0-round16`, 3절의 로드 줄 3개, `rc627gs ready: 169 patches applied`.
2. 20071 더블클릭 → tx `PqUseCharmItem`, rx `PcUpdateSkillUsing` 2건(두 번째에 SkillID 603, Param0 50, 지속 604800), `PcRemoveInvenItem`, 버프 칸 `Buff_vip_1`. GS 로그 `charm skill 603 passes the duration test #1: 604800000 ms`. `PcItemCannotUse`가 오면 실패(+20 = 8이면 V1, 6이면 V2).
3. 같은 카드 다시 더블클릭 → 확인창 `stPromptForceUseSameCharm` → 확인 → rx에 603의 남은 시간이 약 14일(1,209,600 s 근처). 로그 `skill class of 603 asked`. 세 번째 → `PcItemCannotUse{8, 603}`, 로그 `charm skill 603 refused`.
4. 603 사용 중 20072 사용 → 604가 별도 항목으로 추가(공존)되는지.
5. 버프 아이콘 오른클릭(`PqUnuseSkill{603}`) → 취소되고 `PcUnsetSkill`(분류 1의 결과). 취소가 안 되어야 한다고 판단하면 2.2절의 대안으로 바꾼다.
6. 603 사용 상태로 5분 넘게 유지(주기 갱신), 로그아웃·재로그인 뒤에도 항목과 남은 시간이 유지되는지, ForcedClose가 없는지. 지속 100시간을 넘는 항목이 `0x656930`의 남은 시간 계산과 `SetSkillUsingRemainTick`·`SkillUsingInfo`에서 깨지지 않는지는 **정적으로 읽지 않았다(`미확인`)**: 이 단계가 그 확인이다.
7. 일반 부적 회귀: 11561(1002)·12814(1005)·14889(1006) 사용이 0.18.0과 같고, 1시간 부적을 100번 넘게 쌓는 시도는 여전히 100시간에서 `{8}`.
8. V3: 짧은 부적(예: 2200 15 s, 1210 600 s)과 스킬 5xx를 섞어 쓴 뒤 만료 순간의 rx `PcUpdateSkillUsing` 건수가 1건(0.18.0: 13~14건, `charm-use-failures.md` 3.2)인지, 만료된 항목이 제때(만료 + 1~2초) 목록에서 빠지는지, 채널 이동·레이스 입장·퇴장 뒤에도 만료 통지가 오는지. 로그 `skills-in-use timer left out #N`. 만료 통지가 오지 않는 세션이 나오면 `skill_timer_dedupe=0`으로 끄고 보고.

## 6. 산출물 `native627\dist\pinned-0.19.0\` (배치하지 않음)

| 파일 | SHA256 | 배치 위치 |
|---|---|---|
| `rc627gs.dll` (0.19.0-round16) | `22C773032C66A308B059F4CE7896A4D8256D4D41E082F454EF35307C4A3422DF` | `server\GameServer\` |
| `rc627.ini.sample` | `00A0F21F48D595FBB94591186ED2546C6B10ED95523B708099F79ED2766A5A3B` | 참고용(스위치 3줄 추가) |
| `pcbangadv.xml`, `MissionEatItem.txt`, `rc627aa/ca/ma/ra/ta.dll` | pinned-0.18.0과 같은 파일(해시 동일, `SHA256SUMS.txt`) | 변동 없음 |

## 7. 바뀐 파일

- 새 파일: `native627\src\gs\hook_table_vipskill.h`, `wire_vipskill.h`, `h_vipskill.cpp`, `native627\tests\gs_tests_vipskill.cpp`, `tests\gs_image_round16.inc`
- 수정: `native627\src\gs\dllmain.cpp`(버전 `0.19.0-round16`, 영역 `vipskill` 한 줄), `tests\gs_image_test.cpp`(include·호출 2줄), `tests\gs_image_round8.inc`(분류 0 목록에서 603 제외), `dist\gs\rc627.ini.sample`, `native627\RESUME.md`

## 8. 남은 것

- 실기 전부(5절).
- 임의 값 2개(14일, 분류 1)와 603 인스턴스 지속(1일권인데 604800 s — `charm-use-failures.md` 2.3의 선택 SQL)은 규칙 결정 사항.
- 603/604의 실제 효과(RPM 값이 클라이언트에서만 적용되는지), `VIPSystem`을 켰을 때 상점 UI가 보내는 요청은 이 작업 범위 밖(`charm-use-failures.md` 6절 2·4).
