# round 12 — 안티치트 시험 스위치 `[test] anticheat`, 미션 성공 주행 거리 규칙

작성 2026-11-25, adapter-impl. `rc627gs.dll` 0.14.2-round11c → **0.15.0-round12**, `rc627ra.dll` 0.4.0 → **0.5.0**.
상태: **빌드·단위·이미지 시험만 통과(`build.cmd test` BUILD OK, `build_ra.cmd test` BUILD RA OK). 미배치, 서버·클라이언트 실기 미검증.** `server\`, DB, IDA, 원본 EXE는 건드리지 않았다.
표기: `정적 확인`(원본 `backup-original\…\GameServer.exe`·`RaceAgent.exe` 바이트를 capstone으로 직접 읽음), `추론`, `미확인`.

## 0. 먼저: 무엇이 확인됐고 무엇이 남았나

- `정적 확인` + 이미지 시험: 스위치 1(기본)에서는 검사 지점 29곳(GS)·9곳(RA)이 기대 바이트 비교만 받고 한 바이트도 바뀌지 않는다. 스위치 0에서는 실패 블록 첫 명령이 `jmp thunk`로 바뀌고, thunk가 로그 뒤 "통과" 주소로 간다. 이미지 시험이 20개 지점 전부를 실제 주소로 진입시켜 통과 주소 도달·레지스터 보존·esp 균형·로그 줄을 확인했다.
- **실기 미확인(전부)**: 스위치 0으로 서버를 띄워 텔레포트 미션·럭키 스팟·레이스가 실제로 통과하는지, 미션 1이 `anticheat=1`에서 MrSuccess까지 가는지. verifier 몫(6절).
- 조사 범위의 한계는 4절에 적었다(문자열·강제 종료 호출 주변의 부동소수·시각 비교로 찾았다. 로그도 강제 종료도 없는 무음 검사는 다 봤다고 할 수 없다 — `미확인`).

## 1. 스위치

| | GS | RA |
| --- | --- | --- |
| 파일 | `GameServer.exe` 옆 `rc627.ini` | `RaceAgent.exe` 옆 `rc627.ini` |
| 키 | `[test]` `anticheat=0\|1` | 같음 |
| 기본값 | 1 (파일·키 없음 포함). 지금까지와 같은 동작, 패치 없음 | 같음 |
| 0일 때 기동 로그 | `TEST MODE: anti-cheat checks disabled (18 sites) …` (`log\rc627_gs.log`) | `TEST MODE: anti-cheat checks disabled (4 sites) …` (`log\rc627_ra.log`) |
| 건너뛸 때 로그 | `anticheat off: skipped <검사 이름> (#n)` — 지점마다 처음 5번, 그 뒤 1000번째마다 | 같음 |
| 잘못된 값 | 0·1이 아니면 경고 줄을 남기고 1로 본다 | 같음 |

- `[features]` 개발 스위치와 섹션을 나눴다. `switches:` 줄과 그 WARNING에는 나오지 않고 위 `TEST MODE` 줄로만 드러난다.
- 구현: `src\common\skipsite.h`(thunk·점프 인코더, 헤더 전용, GS·RA 공용), `src\gs\h_anticheat.cpp`(+ `h_anticheat.h`, `hook_table_anticheat.h`), `src\ra\h_anticheat.cpp`(+ `hook_table_ra.h` 끝). thunk = `pushad / pushfd / push 번호 / call note / add esp,4 / popfd / popad / jmp 통과주소`. 스위치가 1이면 thunk 메모리도 만들지 않는다.
- 스위치가 0이든 1이든 모든 지점(실패·통과 양쪽)의 기대 바이트를 검사하고, 하나라도 다르면 기동을 막는다(0x627).
- DLL 자체 검사 두 개도 같은 스위치를 따른다(`h_anticheat.h`의 `anticheat_on()` / `anticheat_skipped()`).

## 2. 검사 전수 표

"실패 블록" = 검사가 의심으로 판정한 뒤 실행되는 블록의 첫 명령 주소(스위치 0에서 `jmp thunk`가 되는 곳), "통과" = 같은 검사가 만족됐을 때 가는 주소.

### 2.1 GS (`GameServer.exe`) — 스위치에 넣은 것 16곳 + DLL 2개

| # | 처리기 | 조건(의심 판정) | 원래 결과 | 실패 블록 → 통과 | 스위치 0 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | MqSuccess `0x6762D0` | 서버 경과 < 3000ms && 수락 거리(+656) > 500 && 파티 아님 | 로그 `Mission duration distrust`, ForcedClose(Mission_ExtInterface 1196) | `0x6766FB` → `0x676852` | 다음 검사로 | 정적 확인 |
| 2 | 같음 | 거리 > 100 && 파티 아님 && 클라 경과(패킷 +32) × 0.001 < 거리 / 125 | 로그 `… (over 450km/h)`, ForcedClose 1218 | `0x6768CA` → `0x676A5E` | 다음 검사로 | 정적 확인 |
| 3 | 같음 | 서버 경과 S > 클라 C + 2000 또는 S + 15000 < C | 로그 `ElapsedTime Mismatched`, ForcedClose 1242 | `0x676AA6` → `0x676C10` | 다음 검사로 | 정적 확인 |
| 4 | 같음(마지막 분기) | 미션 종류 ∉ {4,10} && 주행 마일리지 < 필요 거리 | 로그 `position hack suspect`, `0x66C630` → McFailed | `0x676EA7` → `0x677074` | 성공 처리(팀 +12 = 4 …) | 정적 확인 |
| 5 | 게이지 검사 `0x6797F0` (호출: McEvent `0x675AD0`, MqSuccess `0x676C96`) | \|팀 게이지 − 클라 게이지\| > 2.0 | 로그 `Mission gauge mismatched … close:1`, ForcedClose(Mission_Gauge 123) | `0x679872` → `0x67987B` | 로그는 `close:0`으로 남고 클라 값을 받아들임 | 정적 확인 |
| 6 | 목적지 도착 `0x677400` | 보고 위치가 목적지 중심에서 50m 초과(이어서 모양 거리 50m 초과면 버림) | 무응답(버림) | `0x6775AA` → `0x677723` | 위치 판정 통과 | 정적 확인 |
| 7 | 같음 | 직전 기록 위치에서 500m 초과 && 경과 0ms | 로그 `onArriveDest: delay is zero`, 버림 | `0x67785E` → `0x677D08` | 도착 인정 | 정적 확인 |
| 8 | 같음 | 500m 초과 && 평균 > 120 m/s | 로그 `onArriveDest: too fast`, 버림 | `0x6779E0` → `0x677D08` | 도착 인정 | 정적 확인 |
| 9 | 같음 | 500m 초과 && 마일리지 증가 < 거리 × 0.7(상한 200 처리 포함) | 로그 `onArriveDest: invalid mileage`, 버림 | `0x677BC1` → `0x677D08` | 도착 인정 | 정적 확인(식의 세부는 추론) |
| 10 | GoqEatLuckySpot `0x6E3180` | 직전에 먹은 지점(연결 +0x1158 위치, +0x1164 tick)에서 30m 초과 && 경과 0ms | 무응답(보상 없음) | `0x6E33F6` → `0x6E34A7` | 보상 경로로 | 정적 확인 |
| 11 | 같음 | 30m 초과 && 거리 / 경과 > 0.5 m/ms | 무응답 | `0x6E3466` → `0x6E34A7` | 보상 경로로 | 정적 확인 |
| 12 | PqMoveField `0x565410` | 클라이언트 파일 해시(Sos) `0x719330` 실패 | `0x582D50`이 타이머 0x2F1F0016을 걸고 뒤에 ForcedLogOut 4560 | `0x56546F` → `0x56547A` | 타이머를 걸지 않음(해시 실패 로그 `SosReport cracking detected`는 `0x719330` 안에서 그대로) | 정적 확인 |
| 13 | 같음 | 서버 tick − 패킷 +48 + 2000 < 패킷 +52 (클라 시계가 빠름) | 로그 `Client Hacking Suspect(field speed-hack)`, ForcedLogOut 4130 | `0x5657A6` → `0x5658F5` | 필드 이동 계속 | 정적 확인 |
| 14 | 필드 정보 `0x631CD0`(CTC_Pub_GS.cpp) | Sos 검사 `0x719580` 실패 | 로그 `Field Info Change Suspect`, ForcedLogOut 668 | `0x632383` → `0x63251D` | 정상 종료 경로 | 정적 확인 |
| 15 | PcPlayCarMove `0x566050` | 한 패킷 마일리지(u64 +24) ≥ 987 | `0x5A4CE0("MIL", 8)`: 로그 `Client Hacking … msg=MIL`, 그 거리는 누적 안 함(설정 `KillHack`에 MIL이 있으면 ForcedLogOut 14053) | `0x566523` → `0x56612B` | 거리를 그대로 누적 | 정적 확인 |
| 16 | PqDealSellItem `0x6E60A0` | `0x5A8ED0`: 마지막 PqDealBuyItem 위치에서의 거리 / 경과 > 0.1 m/ms | ForcedLogOut(GameSystem.cpp 1402) | `0x6E6403` → `0x6E643C` | 판매 처리 계속 | 정적 확인 |
| 17 | PqHackSuspect `0x5827A0` (DLL 규칙 `h_hacksuspect.cpp`) | 클라 신고 type 2·3, 또는 type 5가 10분에 3번 | ForcedLogOut 8920 | — (DLL) | 기록만 하고 세션 유지, `skipped PqHackSuspect: forced log-out 8920` | 소스 |
| 18 | PlayAlone 타격 (DLL `h_playalone.cpp`) | 직전 타격 뒤 500ms 미만 | 타격 무시(무응답) | — (DLL) | 간격 제한 없음 | 소스 |

- 14번·12번의 Sos(클라이언트 파일 무결성)는 텔레포트와 무관하지만 "클라이언트를 의심하는 검사"라 포함했다.
- 17번: 580 처리기 자체의 `Client Hacking Suspect: … type[%d]` 서버 로그는 스위치와 무관하게 남는다.
- 18번이 지시문의 "500ms 미만 차단"이다(레이스가 아니라 PlayAlone 타격 간격, DLL이 만든 규칙). 토큰 인증(md5)과 진행 시간 초과는 프로토콜 규칙이라 그대로다.

### 2.2 RA (`RaceAgent.exe`) — 4곳

| # | 처리기 | 조건 | 원래 결과 | 실패 블록 → 통과 | 스위치 0 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| R1 | PqRaceCheckPoint `0x4461F0` | `0x446120`: 서버 경과 ≥ 30000ms && 트랙 거리(lap, cp) > 경과 ms × 500/3600 (시속 500km) | 로그 `Speed Hack Found(ID, CID) speed-…km`, PcRaceHackSuspect(3), 요청 버림 | `0x4463A5` → `0x44653F` | 다음 검사로 | 정적 확인 |
| R2 | 같음 | 클라 시각(패킷 +28) > 서버 경과 × 1.01 + 200 | 로그 `Checkpoint speedhack suspected … lap,checkpoint,server,client`, PcRaceHackSuspect(2) | `0x446A53` → `0x446C25` | 처리기 정상 끝(응답은 검사 전에 이미 나감) | 정적 확인 |
| R3 | PqRaceGoalIn `0x446C60` | R1과 같은 속도 검사 | 로그 `Speed Hack Found(ID) speed-%d`, PcRaceHackSuspect(3), 골인 버림 | `0x446DC0` → `0x446F3B` | 다음 검사로 | 정적 확인 |
| R4 | 같음 | 클라 시각(패킷 +20) > 서버 경과 × 1.11 + 200 | 로그 `Checkpoint speedhack suspected … final`, PcRaceHackSuspect(2), 골인 버림 | `0x447036` → `0x4471A0` | 골인 수락 | 정적 확인 |

- R1·R3은 원본에도 전역 바이트 `0x7F4084`가 0이 아니면 검사를 건너뛰는 분기가 있다(`0x44636C`, `0x446D87`; 그 값을 세우는 설정은 `미확인`).

## 3. 끄지 않은 것과 이유

| 모듈 | 위치 | 내용 | 끄지 않은 이유 |
| --- | --- | --- | --- |
| GS | MqSuccess 1156 / 1179, MqAccept 805, MqStart 897·915 | 미션 상태 불일치, `Unexpected mission success packet`(목표 미완료) | 프로토콜 상태 검사. 끄면 목표를 채우지 않은 성공이 통과한다 |
| GS | MqSuccess `0x679A80` | 팀 게이지 ≤ 0 → McFailed | 게임 규칙(게이지 소진 = 실패) |
| GS | `0x661BA0`, `0x6629D0`, `0x6635D0`, `0x6638E0` | `Hacking Suspect: TutorStepClear / TutorStepFail mismatch`, `PqTutorMissionSuccess / PqTutorPickItem error` → ForcedLogOut | 튜토리얼 단계·아이템 ID 일치 검사(상태 동일성). 위치·속도·시간 판정이 아니고, 끄면 임의 단계 완료가 된다 |
| GS | PqMoveField 4085 / 4160 | 필드 코드·대기 중인 필드 불일치 | 프로토콜 상태 |
| GS | GoqEatLuckySpot `0x6E3DCE` | 패킷 +32 종류 값 ≥ 3 | 표 색인 범위 검사 |
| GS | 수신 게이트 `0x552830`(1094), 타이머 `0x566870`(4368) | 연결 +0xFAC "해킹 플래그"면 강제 종료 | 죽은 코드: 이 바이트를 세우는 곳이 없다(생성자 `0x54FC5A`가 0으로만 씀, `정적 확인`) |
| GS | `0x566870` 4508·4511, `0x718000` | NProtect 시간 초과 | GameGuard 미구현 방침, 지금 구성에서 쓰이지 않음(`Don't use Nrotect` 경로, `추론`) |
| GS | `0x656930` CTC_Skill 810·819 | 스킬 사용 기록 갱신 실패 → ForcedClose | DB 저장 실패 처리 |
| GS | RUN `0x6EEE90` (GameSystemRUN 500) | RUN 필드 불일치 | 상태 검사 |
| GS | PcPlayCarMove 뒤 `0x5C18B0` | 마일리지 누적 뒤 처리 | 검사가 아님 |
| GS | `security: … dropped`, `row_owner`, GM 게이트, 거래 비밀번호, 거래 해시, PlayAlone 토큰 인증 | 본인 확인·권한·프로토콜 인증 | 지시대로 제외 |
| GS(DLL) | 아이템 줍기 미션 제한 시간(`mission_eat_time`) | 늦은 아이템·McTimeout → 실패 | 게임 규칙 |
| RA | `0x4458B0` (호출 `0x44622C`, `0x446D09`) | 체크포인트는 한 칸씩만, 골인은 마지막 랩 체크포인트 뒤 | 프로토콜 규칙(랩을 전부 보내야 함). 지시대로 유지 |
| RA | `0x446552`~ `Checkpoint mismatched(to many checkpoint)` | cp 번호 > 랩 기록 벡터 크기 | 배열 범위 검사 |
| RA | PqCheatCode 무시(I09) | | 보안 패치 |

조사 방법(4절)으로 찾지 못한 무음 검사가 더 있을 수 있다. 특히 RUN 이벤트(PqRUNPos / PqRUNRoundDestPass)의 위치 판정과 McEvent의 나머지 실패 분기(`0x675900`, `0x675961`, `0x6759C3`)는 읽지 않았다(`미확인`).

## 4. 조사 방법

1. 원본 EXE의 UTF-16/ASCII 문자열 `hack|suspect|cheat|abnormal|distrust|mismatch|speed|distance|too fast|corrupt|…`과 그 참조 위치(GS·RA).
2. GS 강제 종료 호출 전부(ForcedLogOut `0x5A8960` 323곳, ForcedClose `0x5A83D0` 14곳, 미션 실패 `0x66C630` 12곳) 중 같은 함수 안에 부동소수 비교 또는 시각 읽기가 있는 것 16개 함수를 읽음. 나머지는 `analysis-v2\10-server580\GameServer\handler-details\forced-logout-lines.csv`의 조건 열로 분류(아이템·인벤토리·DB 실패 등).
3. 해킹 보고 함수 `0x5A4CE0(msg, flags)`의 호출자 5곳(끊는 플래그 8은 `MIL` 하나), Sos 검사 `0x719330`·`0x719580` 호출자.
4. 기존 문서 `mission-full-flow.md` 3절, `mission-dest-arrival.md`, `native-ra-goalin.md`, `harness-teleport-and-eat.md` 2.1과 대조. 다른 점: 럭키 스팟 검사는 "플레이어 위치와 지점의 거리"가 아니라 **연속으로 먹은 두 지점 사이의 속도**(30m 초과일 때 0.5 m/ms)다. 플레이어 위치는 서버가 보지 않는다(`정적 확인`).

## 5. 스위치 0일 때의 정적 검산 (실기 아님)

- **거리 0·경과 3초 미만 미션 성공**: MqSuccess에서 1·2·3·4번이 차례로 건너뛰어져 `0x677074`(팀 +12 = 4 → `0x67B190` → `0x66B2D0`)에 닿는다. 상태(1156)·목표 완료(1179)는 여전히 필요하다. 게이지는 5번으로 불일치가 통과하고, 게이지 ≤ 0이면 여전히 실패한다(규칙).
- **보상 계산의 0 나눗셈·음수**: 보상 `0x67C540`은 주행 마일리지가 아니라 수락 거리(+656)를 쓴다. 거리 0이면 제한 시간(+648) > 0일 때만 `경과/제한 × 1.3`(상한 1) × 제한 × 0.03으로 대신 계산하고(`0x67C8F7`~, 나눗셈은 `+648 > 0` 검사 뒤), 아니면 0이다. `fidiv [+0x25C]`는 `> 0` 검사 뒤, 시간 보너스 `0x67C4A0`의 `div [+0x288]`은 방식 1·2에서 `+648 == 0`이면 `int 3`인데 이는 스위치와 무관한 기존 조건이다(`mission-time-limit.md`). 값은 전부 부호 없는 경과·거리의 곱이라 음수가 되지 않는다. → 거리 0이면 거리 보상 0, 부작용 없음(`정적 확인`).
- **럭키 스팟 연속 먹기**: 10번에서 건너뛰면 나눗셈(`0x6E3450 fdivr`, 경과로 나눔) 자체를 실행하지 않고 `0x6E34A7`로 간다. 지점 조회(`0x6E7FA0`)·이미 먹은 지점 처리·종류 범위는 그대로다.
- **목적지 도착**: 7번에서 건너뛰면 `경과`로 나누는 `0x6779BA`를 지나지 않는다.
- **PqDealSellItem**: `0x5A8ED0` 안의 `거리/경과`는 경과 0이어도 x87 예외가 가려져 있어 무한대 비교로 끝난다(원본 동작).
- 주의(`추론`): 15번이 꺼지면 클라이언트가 보내는 마일리지를 상한 없이 누적한다. 시험 계정의 주행 거리·관련 칭호 수치가 커질 수 있다.

## 6. 미션 성공 주행 거리 규칙 (지휘 세션 추가 지시, `anticheat=1`의 정상 동작)

- 근거 `harness-teleport-and-eat.md` 4절. 바이트·레지스터는 원본에서 다시 읽었고 문서와 같았다(`정적 확인`).
- 새 영역 `missiondist`(`h_missiondist.cpp`, `hook_table_missiondist.h`, `wire_missiondist.h`), 스위치 `mission_mileage_rule`, `mission_mileage_log`(둘 다 기본 1).
- **패치 1**: `0x676DEC`~`0x676E30`(0x45바이트, 580: `max(0.7 × (+836), 300)`을 `[ebp-2D8h]`에 저장) → `mov ecx,[ebp-2B8h] / push ecx / call mission_need / add esp,4 / fstp qword [ebp-2D8h] / jmp short 0x676E31 / nop…`. 비교(`0x676E31`~)는 서버 것 그대로. 블록 안으로 들어오는 바깥 점프 없음.
- **규칙(임의)**: 수락 거리 d(+656) > 0이면 `max(0.7×기대, min(300, 0.7×d))`; d = 0이고 목표 종류 1·30이 있으면 `max(0.7×기대, 300)`(580과 같음); 둘 다 아니면 `0.7×기대`(알려진 모든 미션에서 0). 마지막 경우를 지시문의 "0" 대신 `0.7×기대`로 둔 것은 기대 거리가 있는 미션을 느슨하게 만들지 않기 위해서다(현재 데이터에서는 값이 같다).
  - 미션 1(종류 6·14, d = 0) → 0m: 성공 가능. 6000(d 460.6) → 300m. 243(d 394.4) → 276.1m. 6200(d = DLL 경로 길이 2107m) → 300m. 580 규칙보다 커지는 경우는 없다(단위 시험).
  - 규칙이 580과 달라질 때 처음 8번 `mission mileage: mission definition N needs …` 로그.
- **패치 2(표시만)**: `0x676F82 push 0x8FA318` → DLL의 서식(`… Dest Mileage:%I64d, Start Mileage:%I64d - Mission id: %d, isParty: %d, isOwner: %d`). 로거 `0x749690`은 `_vsnwprintf`(MSVCR80)를 쓰고 서버의 다른 문자열도 `%I64d`를 쓴다(`정적 확인`).
- `anticheat=0`이면 4번이 실패 분기 전체를 건너뛰므로 이 규칙의 값과 무관하게 통과한다.

## 7. 바뀐 파일

- 새 파일: `native627\src\common\skipsite.h`, `src\gs\h_anticheat.cpp`, `h_anticheat.h`, `hook_table_anticheat.h`, `h_missiondist.cpp`, `hook_table_missiondist.h`, `wire_missiondist.h`, `src\ra\h_anticheat.cpp`, `tests\gs_tests_anticheat.cpp`, `tests\gs_tests_missiondist.cpp`, `tests\gs_image_round12.inc`, `dist\gs\rc627.ini.test`, `dist\ra\rc627.ini.test`.
- 고친 파일: `src\gs\dllmain.cpp`(버전, 영역 2개), `src\gs\h_hacksuspect.cpp`, `src\gs\h_playalone.cpp`, `src\ra\dllmain.cpp`(0.5.0), `src\ra\ra.h`, `src\ra\hook_table_ra.h`, `tests\gs_image_test.cpp`, `tests\ra_image_test.cpp`, `build.cmd`, `build_ra.cmd`(RA 소스 목록, `anticheat0` 시험 실행), `dist\gs\rc627.ini.sample`, `dist\ra\rc627.ini.sample`, `README.md`, `RESUME.md`, `src\ra\NOTES.md`.

## 8. 시험 결과

| 시험 | 결과 |
| --- | --- |
| `gs_tests.exe` | 81752 checks, 0 failed (`anticheat_thunk_encoding`, `anticheat_log_rule`, `anticheat_exe_bytes`, `missiondist_rule`, `missiondist_block`, `missiondist_exe_bytes` 포함) |
| `gs_image_host.exe`(스위치 1) | 1583 checks, 0 failed. 패치 160개(158 + missiondist 2). 지점 29곳 원본 바이트 그대로, `0x676DEC` 블록을 실제로 실행해 필요 거리 10가지 확인 |
| `gs_image_host.exe … anticheat0`(스위치 0) | 214 checks, 0 failed. 패치 176개. 16곳 진입 → 통과 주소 도달, ebx/edi/ecx/edx·esp 보존, 기동 줄 `(18 sites)`과 지점별 `skipped` 줄, 같은 지점 7번에 로그 5줄 |
| `check_hooks.py` | 39 tables, 481 sites, 전부 일치(capstone 해석 90 detour 통과) |
| `ra_tests.exe` | 466 + 154 checks, 0 failed |
| `ra_image_test.exe`(스위치 1 / `anticheat0`) | 148 / 172 checks, 0 failed (패치 26 / 30) |
| `check_hooks_ra.py --require-decode` | 88 sites, 전부 일치 |

시험 실행기는 `anticheat0` 인자를 받으면 자기 폴더에 `rc627.ini`(`[test] anticheat=0`)를 쓰고 DLL 로드 직후 지운다(이미 있으면 덮지 않고 중단).

## 9. 배치할 파일

| 파일 | SHA256 | 복사 위치 |
| --- | --- | --- |
| `native627\build\bin\rc627gs.dll` (0.15.0-round12) | `4DEF5BEC5D7C50869DEF3EB1A919424C2A2AF82EEAEBCE86935ADC455E4190C2` | `server\GameServer\rc627gs.dll` |
| `native627\dist\ra\rc627ra.dll` (0.5.0; `build_ra.cmd`가 복사함, `build\bin-ra\`와 같음) | `6AFE270B2A90B1DC26857A8C8871EEBC479876F19C0B2B1D0FF55200D1C9DABC` | `server\Agent\Race\rc627ra.dll` |
| `native627\dist\gs\rc627.ini.test` | `B7E3C8A0B35D85E27C597D42A9FAC2D1A2AAF87D85DF4F15AEFF4C170EBB0F3D` | 시험 때만 `server\GameServer\rc627.ini`로(이름 바꿔 복사) |
| `native627\dist\ra\rc627.ini.test` | 위와 같음(내용 동일) | 시험 때만 `server\Agent\Race\rc627.ini`로 |

- `dist\gs\rc627gs.dll`은 이전 판 그대로다(이번에도 복사하지 않았다). `build\bin\rc627ra.dll`(`build.cmd`가 만든 것, `B564C6A8…`)은 같은 소스의 다른 빌드이니 `dist\ra` 것을 쓴다.
- 지금 `server\`에 `rc627.ini`가 이미 있으면 덮지 말고 `[test]` 두 줄만 더한다. 시험이 끝나면 `anticheat=0`을 지운다.
- EXE 재패치·DB 설치는 필요 없다.

## 10. 실기에서 확인할 것 (verifier)

1. 스위치 없음: GS 로그 `rc627gs ready: 160 patches applied`, `TEST MODE` 줄 없음. 미션 1 수락 → 3초 뒤 자체 MqSuccess → **MrSuccess**, 로그 `mission mileage: mission definition 1 needs 0.0 m`. 241·6200은 300m 미만이면 여전히 McFailed이고 로그가 `Dest Mileage:<현재>, Start Mileage:<시작> - Mission id: <id>`로 제대로 찍히는지.
2. `anticheat=0`(GS·RA 둘 다): 기동 줄 `(18 sites)` / `(4 sites)`. 텔레포트로 6200을 20초 안에 끝내도 끊기지 않고 MrSuccess(로그 `skipped mission success: over 450 km/h`, `… driven mileage`), 럭키 스팟을 연달아 먹어 매번 보상(`skipped lucky spot: speed between two spots`), 목적지 미션을 텔레포트로 도착(`skipped destination arrival: …`), 레이스에서 30초 뒤 빠른 체크포인트·골인(`skipped checkpoint: speed over 500 km/h`).
3. 회귀: `anticheat=0`에서도 남의 우편·거래 비밀번호 등 `security: … dropped`가 그대로 막히는지.
