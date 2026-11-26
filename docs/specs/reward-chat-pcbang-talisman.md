# 미션 보상 채팅 5줄: PC방 보너스 · 뻥튀기 부적 문구 · 경험치 0 (2026-11-25, re-analyst)

상태 표기: `정적 확인`(의사코드·디스어셈블리에서 직접 읽음) / `DB 확인`(SELECT) / `덤프 확인`(시험 폴더의 클라이언트 수신 객체 덤프) / `추론` / `미확인`. 실기 확인 없음. DB는 SELECT만 했다.

주소 접두: `GS` = 580 GameServer.exe(ImageBase 0x400000, 원본 `580server\GS\GameServer.exe`와 작업본 `WORK\server\GameServer\GameServer.exe`의 패치 지점 바이트가 같음), `CS` = 580 CenterServer.exe, `CL` = 627 클라이언트 분석 PE.

## 0. 결론

다섯 줄은 모두 **미션 성공 패킷 `MrSuccess`(0x114B0398) 하나**를 클라이언트 처리기 `CL 0x00C7D061`이 차례로 찍은 것이다. 레이스 결과 처리기들(`CL 0x00D34739`, `0x00CA5EA1`, `0x00D39772`)에는 PC방·뻥튀기 문자열이 없다. 패킷 레이아웃은 어긋나지 않았다: 해당 필드(+36..+69)는 580과 627이 같고, 덤프 값도 서버가 계산한 값 그대로다.

| 줄 | 원인 | 판정 |
| --- | --- | --- |
| `<레이서 경험치> : +0 exp` | 최고 레벨(50)이면 GS가 레이서 경험치를 차량 경험치로 옮기고 0으로 만든다 | **원본 동작**(정적 확인) |
| `<차량 경험치> : +6 exp` | 위에서 옮겨 온 값 + 미션 차량 경험치. 보상 표가 전부 1이라 작다 | 값이 작은 것은 이미 알려진 보상 표 결함(`sql-level-dest-reward.md`) |
| `<획득한 레인> : +0 레인` | 보상 표(1 km당 Rain = 1) × Int6/100 이 정수 절사로 0 | 이미 알려진 보상 표 결함 |
| `<PC방 보너스를 받았습니다>` | 실행 인자의 5번째 토큰 `"0"`이 PC방 ID로 전달되고, GS는 PC방 ID가 `"_"`가 아니면 PC방으로 본다 → CS 경유로 세션 PC방 플래그가 켜진다. 비율은 1.0이라 실제 보너스는 없다. 627 PC방 버프(스킬 605)·PC방 상태 패킷(`PcUserInPcBang`)은 580 서버가 보내지 않는다 | **서버 규칙(클라이언트 값 신뢰)과 627 기능 누락**. 레이아웃 문제 아님 |
| `경험치 부적을 사용하고 있는 상태에서만 뻥튀기 부적이 사용가능합니다.` | 580 GS는 이 플래그(+69)를 **1로 시작**해서 뻥튀기·경험치 부적·차 경험치 부적 중 하나라도 효과가 있으면 0으로 지운다. 부적을 하나도 안 쓴 보통 사용자는 매번 1 → 문구가 뜬다 | **580 원본 로직이 문구의 뜻과 반대**(정적 확인). 스킬 707/708 패치·"전원 보유" 표와는 무관 |

## 1. 클라이언트: 문자열과 조건 (627)

문자열 ID(`analysis-v2\20-client627\data-cache\cache-rows\data09_at_StringBag.pairs.csv`, 정적 확인):

| 줄 | 문자열 키 | StringBag 번호 | 처리기 안 참조 |
| --- | --- | --- | --- |
| 1 | `stUserExp` "<레이서 경험치> : %+d exp" | 4213 | `CL 0x00C7D061`(의사코드 574행), 값 `+36`. 뒤에 `+48>0`이면 `stPlusExpCharm`, `+112>0`이면 `stZtBounus` 덧붙임 |
| 2 | `stCarExp` "<차량 경험치> : %+d exp" | 4527 | 같은 함수 630행, 값 `+40`. 덧붙임 `+52`(`stPlusExpCharm`), `+116`(`stZtBounus`) |
| 3 | `wrAcquiredRain` "<획득한 레인> : %+d 레인" | 2852 | 같은 함수 686행(포인터 `0x010D5768` = `wrAcquiredRain`), 값 `+44`. 덧붙임 `+56`(`stPlusRainCharm`), `+120` |
| 4 | `stTakePCBonus` "<PC방 보너스를 받았습니다>" | 3169 | 758행, 조건 `byte +66 != 0` |
| 5 | `stNoEffectPoppingExpCharm` | 1818 | 898행, 조건 `byte +69 != 0` |

사이에 조건부 줄: `+64 != 0` → `stTakeRestBonus`, `+67 == 1/2` → `stTakeICafeGoldBonus`/`PremiumBonus`, `+68 != 0` → `stTakePartyBonus`, `+60 != 0`(트리) → `stRoadFightMissionFirstClear`. 모두 정적 확인. 처리기는 `MrSuccess` 구독(`analysis-v2\20-client627\catalog\handlers.csv`, Mission 관리자 `0x00C87F0F`).

`stNoEffectPoppingExpCharm`의 다른 사용처 `CL 0x00BA711B`(아이템 사용)에서는 "경험치 부적이 없고 PC방(`0x005AFADA`)도 아니면" 뻥튀기 부적 사용을 막는 문구로 쓴다(정적 확인). 즉 이 문구의 뜻은 "뻥튀기가 효과 없음"이다.

### PC방 표시의 두 갈래 (627)

1. **보상 줄**: `MrSuccess +66`만 본다(위 4번).
2. **PC방 상태**: 세션 `word_118E768 +1000`(`CL 0x005AFADA`가 반환). 이 값은 `PcUserInPcBang`(0x26CF0534) 처리기 `CL 0x005AFAEC`만 쓴다: `+20 u8 == 1`이면 1, `+24 u32`를 남은 분으로 저장, 1시간에 한 번 `stNWPCBangTime`(+%d) 안내. 사용처 20여 곳(PC방 아이템 사용·판매·거래 제한, PC방 상점, HUD `CL 0x00B4B2ED`의 위젯 표시 여부, Lua `GetUserNWPCBangState`). 정적 확인. HUD 위젯이 PC방 아이콘이라는 것은 `추론`.
3. **버프 칸**: 사용 중 스킬 목록(`PcUpdateSkillUsing`)의 스킬 아이콘. KR 정의에 **스킬 605 "PC방 혜택"(`buff_icon_pcbenefit`, 설명 "new PcBang 혜택")**이 있다(`627-original-analysis\db-seeds\skills.csv`, DB `RC_GetSkillList`·`RC_GetSkillInstanceList`에 605 행 있음: 인스턴스 `unknow5/6/7 = 150, 150, 10`, 601·602 iCafe와 같은 모양 — DB 확인). 1003 "[구]PC방부적"(`buff_icon_pcbang`)은 아이템 부적이다.

580 GS는 `PcUserInPcBang`을 치트 명령(`PqCheatCode` → `GS 0x005A9460`)에서만 보내고, 사용 목록에 605를 넣는 코드도 없다(601/602만, `GS 0x00656D14`). 그래서 지금은 2·3이 항상 꺼져 있고 1만 켜진다 → "보너스 받았다는데 버프 없음".

## 2. MrSuccess 레이아웃 (580 = 627, +128 이후만 627 추가)

와이어 순서. 근거: `analysis-v2\50-diff-580-627\mission\packets\MrSuccess.md`(GS 쓰기 `0x00429E60`, CL 읽기 `0x00420571`), 필드 의미는 이번에 GS 송신부 `0x006703C0`과 CL 처리기 `0x00C7D061`에서 읽음.

| 필드 | 타입·폭 | 조건 | 580 GS가 넣는 값(`0x006703C0`) | 627 클라 사용 | 근거 주소 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| +20 missionId | u32 | | 미션 ID | | GS `0x00670xxx`(v215[5]) | 확인 |
| +24 종류 | u8 | | 미션 정의 +72 | 10..13이면 결투 승패 줄 | CL 371행 | 확인 |
| +28 | f32 | | 미션 정의 +60 | | | 확인 |
| +32 | wstr | | 빈 문자열 | | | 확인 |
| +36 레이서 경험치 | i32 | | 최종 경험치(최고 레벨이면 0, 3절) | 줄 1 | GS `0x00670FDD` | 확인 |
| +40 차량 경험치 | i32 | | 최종 차량 경험치 | 줄 2 | `0x00670FE9` | 확인 |
| +44 Rain | i32 | | 최종 Rain | 줄 3 | `0x00670FF5` | 확인 |
| +48 경험치 부적 몫 | i32 | | 효과 1005(0x3ED)·길드 0x335 몫 + (조건부) 뻥튀기 몫 | 줄 1 덧붙임 | `0x00670978`, `0x00670C71` | 확인 |
| +52 차 경험치 부적 몫 | i32 | | 효과 1002(0x3EA) 몫 + (조건부) 뻥튀기 몫 | 줄 2 덧붙임 | `0x00670985`, `0x00670CCF` | 확인 |
| +56 Rain 부적 몫 | i32 | | 효과 1004(0x3EC) 몫 + (PC방이면) 뻥튀기 몫 | 줄 3 덧붙임 | `0x00670992`, `0x00670D11` | 확인 |
| +64 휴식 보너스 | u8 | | `0x533B60` 참이면 1(×1.4) | `stTakeRestBonus` | `0x00671001` | 확인 |
| +65 | u8 | | 쓰지 않음(생성자 값) | 안 읽음 | | 확인 |
| **+66 PC방 보너스** | u8 | | 세션 `+0x9AC` 바이트0 = 세션 `+0x930`(PC방 플래그) | 줄 4 | `0x0067100D` ← `0x005980F0` ← `0x00598140` | 확인 |
| +67 iCafe 등급 | u8 | | 세션 `+0x9AC` 바이트1 = `+0x96C` | `stTakeICafe*` | `0x00671019` | 확인 |
| +68 파티 보너스 | u8 | | 0 고정 | `stTakePartyBonus` | `0x00671022` | 확인 |
| **+69 뻥튀기 무효** | u8 | | 1로 시작, 아래 조건에서 0 | 줄 5 | `0x0067059C`, `0x0067092F`, `0x00670D56`, `0x00670D6C` | 확인 |
| +72, +84 | vector<u32> ×2 | | 드롭 | `ScItemDrop` | | 확인 |
| +96 hasQ, +100 q | u8, 목록 | | | | | 확인 |
| +112..+124 | u32 ×4 | | | +112/+116/+120 = `stZtBounus` 값 | CL 559·615·671행 | 확인 |
| hasT, 트리 | u8, 객체 | | | `+60` 포인터 | | 확인 |
| +128 이후 | 목록 4개 | 627만 | DLL이 빈 목록 4개 덧붙임(`h_mission.cpp`) | | | 확인 |

### +69 계산 (GS `0x006703C0`, 디스어셈블리로 분기 방향 확인)

```
0x0067059C  mov byte [eax+45h], 1                ; 시작값 1
0x006708D8  v213 = 효과 1006(0x3EE, 뻥튀기 부적)이 있으면 값×0.01−1, 없으면 0
0x0067091A  fldz / fcomp v213 / test ah,44h / jnp 0x670933   ; v213 == 0 이면 건너뜀
0x0067092F  mov byte [edx+45h], 0                ; 뻥튀기가 "있으면" 0
0x00670D4A  +48 != 0 이면 0 (0x00670D56),  +52 != 0 이면 0 (0x00670D6C)
```
결과: **+69 = 1 ⇔ 뻥튀기 없음 ∧ +48 = 0 ∧ +52 = 0**, 즉 부적을 하나도 안 쓴 보통 상태에서 1. 문구의 뜻("뻥튀기가 경험치 부적 없이 쓰여 효과 없음")과 맞는 조건은 **뻥튀기 있음 ∧ +48 = 0 ∧ +52 = 0** 이다. 590 SG 클라이언트(`598_Raycity_th…` `0x00C02A36`)도 +69를 읽으므로 580 서버와 짝인 원본 클라이언트에서도 같은 문구가 떴을 것으로 `추론`(원본 의도와 다른 버그). 627 서버 동작은 `미확인`.

스킬 707/708과 무관한 근거(정적 확인): +69에 영향을 주는 것은 `GS 0x00657620`(세션 사용 목록 `+3772`와 `+3784` 목록에서 효과 ID 검색)의 1006·1005·1002·0x335 결과뿐이다. 707/708 분기 패치(`0x00655E24`)는 `PqUseSkill` 처리기 안 switch 값만 바꾸고, 사용 중 목록에 들어가는 스킬 ID는 707/708 그대로이며 효과 1006이 아니다. "전원 보유" 표는 보유 목록이지 사용 중 목록(`SkillUsingInfo`)이 아니다. 시험 캐릭터 12579·12585·12690은 `SkillUsingInfo` 행이 0개(DB 확인) → 뻥튀기 없음 → +69 = 1.

### 덤프 확인

`native-stage11-m6\client-a.ndjson` 두 번째 `MrSuccess`(객체 +20부터 u32): `+36=0, +40=6, +44=0, +48..+56=0, +64 dword=0x00010000(+66=1), +68 dword=0x00000100(+69=1)`. 사용자 캡처와 같은 조합. `RC627_MissionLog` 22행(캐릭터 12579, 레벨 50, 미션 6200, `S_EXP 0, S_CarEXP 6, S_Money 0`, Mileage 10414)과 일치(DB 확인).
`native-stage12-c1`(파티 미션)은 `+66=1, +69=0` — 파티 미션 성공은 `0x006703C0`이 아닌 다른 송신 경로라 +69가 다르다(경로 `미확인`).

## 3. 레이서 경험치 +0, 레인 +0

- **경험치**: `GS 0x005687C0`(보상 적용) 안 `0x00532A50` = `캐릭터 레벨(+40 u16) < word_96C8D4(최고 레벨)`. 거짓(최고 레벨)이고 `+12` 플래그가 서 있으면 `차량 경험치 += 경험치; 경험치 = 0`(의사코드 `*(a3+4) += *a3; *a3 = 0`). 정적 확인. 시험 캐릭터는 레벨 50(DB 확인) → **원본 동작, 수정 대상 아님**. 차량 경험치 6에는 옮겨 온 몫이 포함된다.
- **레인**: `MissionRewardTable` 1행 `(1,1,1,1,1)`(DB 확인) → `Rain = int(int(km × 1) × Int6/100 × …)`가 0. `sql-level-dest-reward.md` 3절 설치(`install-mission-reward627.py --apply`)로 해결된다. 추가 수정 없음.
- 덧붙임: 클라이언트는 +36이 0이어도 줄을 항상 찍는다(조건 없음, 정적 확인).

## 4. 서버가 PC방을 정하는 경로 (580, 정적 확인)

```
클라 PqUserLogin +28 pcBangId(str8, 실행 인자 5번째 토큰; "_" = 없음)
GS 0x00555940: +0x940(2368) = 0;  lstrcmpA(pcBangId, "_") != 0 이면 +0xA9C = pcBangId, +0x940 = 1   (0x00555A3A~0x00555A9B)
GS → CS PqCenterUserLogin{.., pcbangFlag = +0x940, ..}            (0x0051F320)
CS 0x0042E030: 레코드 flags = pcbangFlag ? 0x10000000 : PcbangAdv형식(clientIp)   (CS 0x00441650)
               PrCenterUserLogin +28 isPcBang = pcbangFlag || 형식(ip)  → GS 0x005566A0: +0x940 = isPcBang
               PcUpdatePcbangData{flags = 형식(ip), 비율 4개}             → GS 0x005513C0: +0x930 = flags != 0
GS 캐릭터 입장(이벤트 0x1F1F0003, 0x0055B3A0) → 0x00656930(0,0) → PcUsePcBangSkill{on = 효과 1003 있음}  (0x0051F680)
CS 0x0042EDC0: flags = on ? flags|0x80000000 : flags&0x7FFFFFFF;  PcUpdatePcbangData{flags, 비율(flags로 PcbangAdv 조회, 없으면 1.0)}
GS 0x005513C0: +0x930 = flags != 0;  0x00598140: +0x9AC = {+0x930, +0x96C(iCafe), 이벤트배수>1}, 배수 +0x9A4/+0x9A8
GS 0x006703C0: MrSuccess +66 = +0x9AC 바이트0
```
- 실행 인자 `"testuser|0|0|0|0|0|0|…"`(`rc627-run.cmd`, `run-multi.cmd`, `verify-live-multiplayer.py`)는 `'|'` 7개 → 형식 `0,1,2,4,5,7,8,9`, 5번째 토큰 `"0"`이 형식 5 = PC방 ID(`analysis-v2\20-client627\core-boot\launch.md` 3.3). `"0" != "_"` → **모든 시험 클라이언트가 PC방**. 캐릭터 표 `PCBangID = '0\0'`(DB 확인)도 이 값이다.
- CS `pcbangadv.xml`(`WORK\server\CenterServer\pcbangadv.xml`)은 빈 `<PcRoomList/>`, `RC627_ICafeIP` 0행(DB 확인) → 비율 1.0, iCafe 없음. 그래서 문구만 뜨고 보너스는 0.
- 같은 PC방 플래그 `+0x940`은 뻥튀기의 Rain 적용(`0x00670D05`), 기타 3곳에도 쓰인다.

## 5. 수정 명세

원칙: 클라이언트가 보낸 PC방 ID는 믿지 않는다(기본 일반). PC방은 서버 설정으로 지정한다. PC방이면 ① 보상 줄(+66), ② 비율, ③ 버프 칸 605, ④ `PcUserInPcBang`이 함께 켜지고, 아니면 모두 꺼진다.

### 5.1 PC방 판정 규칙 (임의 규칙)

- **PC방 = 로그인 ID가 DLL 설정 `[pcbang] logins=`(쉼표 구분, 대소문자 무시)에 있음** 또는 **CS `pcbangadv.xml`의 `<PcbangType Ip=… Type=…/>`에 클라이언트 IP가 있음**(후자는 580 원본 경로 그대로).
- 기본: 설정 없음 + `pcbangadv.xml` 빈 목록 → 모두 일반.
- 클라이언트 `pcBangId`는 판정에 쓰지 않는다(`"_"`, `"0"` 무엇이든).
- PC방 비율(임의, KR 문자열 "Pc방 효과: 레이서/차량 경험치 1.2배"에 맞춤): 경험치·차량 경험치 1.2, Rain 1.2, Jewel 1.0, RaceRp 1.2.
- PC방 남은 시간 표시값(`PcUserInPcBang +24`): 설정 `[pcbang] minutes=`, 기본 1440(임의).
- 580의 "NW PC방" 세션 플래그 `+0x10B8`(4280, 켜지면 효과 1005/1002/1004 부적 버프 130/200/200 %를 붙임, `GS 0x00656930` 후반)은 **켜지 않는다**(부적을 안 썼는데 부적 아이콘 3개가 뜨므로). 그래서 `GS 0x005A9460`을 부르지 않고 패킷만 직접 보낸다.

### 5.2 GS DLL 패치 (새 영역 `pcbang`, 스위치 `pcbang`, 기본 켬)

모든 기대 바이트는 원본·작업본에서 같은 값으로 읽었다(정적 확인).

| # | 주소 | 기대 바이트 | 바꿀 내용 | 효과 |
| --- | --- | --- | --- | --- |
| P1 | `0x00555A41`..`0x00555A5D` (29바이트: `push 0x8EB474` / `mov ecx,[ebp-8]` / `add ecx,1Ch` / `call 0x5E05B0` / `neg` / `sbb` / `neg` / `movzx ecx,al` / `test ecx,ecx` / `je 0x555A9B`; 끝 2바이트 `74 3D` @`0x00555A5C`) | 시작 `68 74 B4 8E 00 8B 4D F8 83 C1 1C E8 5F AB 08 00`, 끝 `74 3D` | `jmp 스텁` + NOP. 스텁: `pkt = [ebp-8]`(PqUserLogin 객체), 로그인 ID = `*(const char**)(pkt+20)`(CStringA, `추론`: +28과 같은 str8 형), 설정 목록에 있으면 `jmp 0x00555A5E`(원래 PC방 경로: +0xA9C 복사, +0x940 = 1), 없으면 `jmp 0x00555A9B`. 레지스터: 원래 블록이 eax·ecx·edx를 덮으므로 보존 불필요, esp 불변 | 클라 PC방 ID 무시. 설정이 비면 `je`를 `jmp`(`EB 3D`)로 바꾼 것과 같다 |
| P2 | `0x00656A21`..`0x00656A2D` (13바이트: `cmp edx,25Ah` / `jne 0x656A2E` / `jmp 0x65699C`) | `81 FA 5A 02 00 00 75 05 E9 6E FF FF FF` | `jmp 스텁` + 8 NOP. 스텁: `edx == 602 || edx == 605` 이면 `jmp 0x0065699C`, 아니면 `jmp 0x00656A2E` | 사용 중 목록 갱신 루프가 합성 항목 605에 `SetSkillUsingRemainTick`(DB)을 부르지 않게 함. 안 하면 IDX −1 갱신 실패 시 `ForcedClose CTC_Skill.cpp(810)` 위험(`추론`) |
| P3 | `0x00656D14`..`0x00656D33` (32바이트: iCafe 등급 → `word [ebp-40h]` = 601/602) | `0F B6 4D F4 83 F9 01 75 08 66 C7 45 C0 59 02 EB 0F 0F B6 55 F4 83 FA 02 75 06 66 C7 45 C0 5A 02` | `jmp 스텁` + NOP. 스텁: `t = byte [ebp-0Ch]`; `t==1` → 601, `t==2` → 602, 그 밖에 `byte [[ebp-314h] + 0x940] != 0` → **605**, 아니면 그대로 0; `word [ebp-40h]`에 쓰고 `jmp 0x00656D34` | 원래 iCafe 코드가 `sub_706380(id)`로 정의 행을 읽어 `+3772` 목록에 넣고 `PcUpdateSkillUsing`으로 보낸다 → 버프 칸에 "PC방 혜택". iCafe가 있으면 iCafe가 우선 |
| P4 | `0x0055D5C9` (`call 0x00656930`, 이벤트 0x1F1F0003 = 캐릭터 입장 처리 `0x0055B3A0` 안, `ecx = [ebp-0F5Ch]` = 세션) | `E8 62 93 0F 00` | 호출 대상을 스텁으로. 스텁(thiscall, 인자 2개, `ret 8`): `byte [ecx+0x940] != 0` 이면 `PcUserInPcBang` 생성 `reg::new_packet(0x1C, (void**)0x008DB384)`, `+20 u8 = 1`, `+24 u32 = minutes`, `reg::send(세션, pkt)`; 그 뒤 원래 `0x00656930(0,0)`로 넘김 | 627 PC방 상태(HUD·PC방 아이템·상점) 켬. 일반이면 아무것도 안 보냄(클라 기본 0) |
| P5 | `0x0067059F` (명령 `0x0067059C` `C6 40 45 01`의 즉치값) | `01` | `00` | +69 시작값 0 |
| P6 | `0x00670932` (명령 `0x0067092F` `C6 42 45 00`의 즉치값) | `00` | `01` | 뻥튀기 있음이면 +69 = 1. 뒤의 `0x00670D56`/`0x00670D6C`(+48·+52 ≠ 0이면 0)는 그대로 → **+69 = 뻥튀기 ∧ +48 = 0 ∧ +52 = 0** |

`PcUserInPcBang` 와이어: `u8 +20, u32 +24`, 580 쓰기 `GS 0x00439AB0`(slot 28 u8, slot 36 u32) = 627 읽기 `CL 0x0042EEA2`(diff-auto `same`, 정적 확인). vtable `0x008DB384`, 객체 크기 0x1C(`GS 0x005A9460`의 `new 0x1C`). 등록은 580에 이미 있음(opcode 0x26CF0534) → 클래스 추가 불필요.

P3 주의: 605 정의 행은 GS 기동 때 `GetSkillInstanceList`에서 적재되는 것으로 `추론`(DB에 행 있음, DB 확인). 없으면 `sub_706380(605)`이 실패할 수 있으므로 스텁 작성 시 601 경로와 같은 함수를 쓰고, 기동 로그에 605 조회 결과를 한 번 남긴다.

### 5.3 설정 파일

- `WORK\server\CenterServer\pcbangadv.xml`(UTF-16 LE, BOM 유지, 원본 사본을 먼저 남김). PC방 비율을 넣는다. `Type`은 CS 레코드 flags 값이다: 설정 목록 PC방은 `0x10000000` = 10진 `268435456`, IP 지정 PC방은 `PcbangType`의 `Type`:
  ```xml
  <?xml version='1.0' encoding='UTF-16'?>
  <PcRoomList>
  <Adventage Type="268435456" MissionExpRatio="1.2" MissionRainRatio="1.2" JewelRatio="1.0" RaceRpRatio="1.2"/>
  <Adventage Type="1" MissionExpRatio="1.2" MissionRainRatio="1.2" JewelRatio="1.0" RaceRpRatio="1.2"/>
  </PcRoomList>
  ```
  `<PcbangType Ip=…>` 행은 넣지 않는다(기본 일반). CS가 5분마다 다시 읽는다(`CenterServer\config.md` 3.4). `Type` 10진 파싱(`CS 0x00417CF0`)은 `미확인`.
- 효과 1003(구 PC방 부적)을 쓰는 동안은 CS flags에 bit31이 붙어 비율 조회가 빗나가 1.0이 된다(CS `0x00442200`, `0x00441F00`, 원본 동작). 바꾸지 않는다.
- `rc627.ini`(선택): 
  ```
  [pcbang]
  logins=
  minutes=1440
  ```
  없으면 모두 일반.

### 5.4 SQL

없음. 레인 0은 `install-mission-reward627.py --apply`(기존 명세)로 해결. 참고(이번 문제와 무관): 캐릭터 11083에 `SkillUsingInfo` 55행이 모두 `SkillUsingIDX = 0`으로 들어 있다(1003·1006 포함, DB 확인). `SetSkillUsingRemainTick`이 IDX로 갱신하므로 이 캐릭터로 로그인하면 한 번에 모든 행이 깎인다. 시험 캐릭터가 아니라 건드리지 않았다.

## 6. 검증 방법 (verifier)

1. **일반(설정 없음)**: 6200 미션 성공 → `MrSuccess` 덤프 `+66 = 0`, `+69 = 0`. 채팅에 경험치·차량 경험치·레인 3줄만. `PcUserInPcBang` 수신 없음. `PcUpdateSkillUsing`에 605 없음.
2. **PC방(`logins=testuser`)**: 재로그인·캐릭터 입장 직후 `PcUserInPcBang{1, 1440}` 수신, `PcUpdateSkillUsing`에 605(버프 칸 "PC방 혜택" 아이콘), 1시간 안내 문구 1회. 미션 성공 → `+66 = 1`(채팅 "PC방 보너스"), 차량 경험치가 일반 대비 약 1.2배(최고 레벨이면 레이서 경험치는 계속 0). CS가 `PcUpdatePcbangData{flags=0x10000000, 1.2…}`를 보내는지(GS 패킷 로그).
3. **뻥튀기**: 일반 캐릭터에 1006만 활성(부적 아이템 사용) → 미션 성공 `+69 = 1`(문구 표시). 1005(경험치 부적)와 함께 → `+69 = 0`, `+48 > 0`.
4. 회귀: 로그인 흐름(P1)과 레벨업·스킬 사용(P2/P3) 후 `ForcedClose CTC_Skill.cpp(810/819)` 없음. iCafe(601/602) 동작 유지.
5. 파티 미션 성공(`native-stage12-c1` 경로)에서 `+66`이 일반 캐릭터로 0이 되는지(이 경로가 +66을 세션 값에서 가져오는지 `미확인`).

## 7. 남은 불확실성 (영향 큰 순)

1. P3로 넣은 605 합성 항목을 다른 GS 코드(`PqUnuseSkill` 처리기 `0x006565D0`, 분류 `0x004A8EF0`, 로그아웃 저장)가 DB 행으로 취급하는지 `미확인`. 601/602와 같은 취급이면 문제없다(`추론`). 실기: 605가 붙은 상태로 로그아웃·재로그인, `SkillUsingInfo`에 605 행이 생기지 않는지.
2. 627 원본 서버가 PC방을 어떻게 판정하고 605·`PcUserInPcBang`을 언제 보냈는지 `미확인`(클라이언트 역추론만). 규칙 전체가 임의다.
3. P1 스텁의 로그인 ID 형(`+20` CStringA)은 `추론`. 틀리면 PC방 지정이 안 될 뿐 일반 동작은 같다(목록이 비면 항상 일반 경로).
4. `pcbangadv.xml`의 `Type="268435456"` 파싱과 IP 키 바이트 순서(`CS 0x00472670`) `미확인`. 틀리면 비율이 1.0으로 남는다(문구·아이콘은 정상).
5. HUD `CL 0x00B4B2ED` 위젯이 PC방 아이콘이라는 것은 `추론`.
6. 파티 미션 성공 경로의 +66/+69 출처 `미확인`(덤프에서 +66=1, +69=0).
