# RaceAgent 골인 거부 원인과 남은 RA 항목 (2026-11-25)

표기: `정적 확인` = 원본 `native627\backup-original\Agent\Race\RaceAgent.exe` 바이트(capstone) 또는 IDA 의사코드(`par\ra-c`, 627 클라는 `par\ng-f`)에서 직접 읽음. `실기 확인` = 기존 실기 로그·추적 파일에 남아 있는 것. `단위 확인` = `build_ra.cmd test`. `추론`, `미확인`.

**이번 작업에서 서버·클라이언트는 띄우지 않았다.** 아래 판정은 정적 분석과 기존 로그 대조이고, 올바른 절차로 골인이 인정되는지는 실기로 본 적이 없다. DLL 0.3.0도 실기를 돌리지 않았다.

## 1. 판정: 하니스 탓이다 (DLL 0.2.0 탓이 아니다)

하니스가 마지막 랩의 체크포인트를 보내지 않고 골인을 보냈다. 방의 마지막 랩 번호는 4(랩 0–4, 5바퀴)였는데 하니스는 랩 0–3만 보냈다.

### 1.1 근거

| # | 사실 | 상태 |
| --- | --- | --- |
| 1 | 같은 로그 줄이 **RA 0.1.0 때도** 났다. `server\Agent\Race\log\race_0001.log`의 `Checkpoint mismatched(ID:Rc627Compat) - final-checkpoint:0, cur:-1`: 02:45:37, 03:40:37(둘 다 `rc627_ra.log`상 0.1.0, 02:06:31·03:03:10 기동), 04:08:43, 05:29:41, 05:29:42(한글레이서), 05:56:25(0.2.0). 2·3차 실기의 "완주 통과"도 RA는 골인을 인정하지 않았다 | 실기 확인(로그) |
| 2 | 골인 처리기 `0x00446C60`은 골인을 체크포인트로 검증한다: `0x00446D09 call 0x004458B0(방, cid, lap = byte[방+433]+1, cp = 0, &이전cp)`, 이전cp 초기값 −1. 반환 0이면 위 문장을 `final-checkpoint = 0, cur = 이전cp`로 찍는다 | 정적 확인 |
| 3 | `0x004458B0`은 "이전" 포인터가 있으면 체크포인트 순서 규칙을 건너뛰고 **랩 규칙만** 본다: `lap <= 항목 랩(+24) + 1`(`0x00445A52`). 통과해야 `*이전 = 항목 cp`를 쓴다(`0x00445A8A`). 따라서 `cur:-1` = 랩 규칙 실패 또는 결과 항목 없음 | 정적 확인 |
| 4 | 방+433은 랩 요청 처리기 `0x00440DB0`이 패킷 +20(u8)으로 쓴다(방 종류 1은 시작 때 트랙 lapcnt 복사 `0x00441E9B`, 트랙 변경은 0으로 `0x00440D71`) | 정적 확인 |
| 5 | 5차 실기에서 클라이언트가 트랙 25 선택 뒤 스스로 `laps_request [4]`를 보냈다(`native-stage5-d1\client-a.ndjson`, elapsed 913.5). 트랙 25 = namsantown, `loop=1 lapcnt=5 ccnt=5` | 실기 확인(추적) |
| 6 | 하니스(`native-stage5-d1\cmd30.py`)는 `for lap in range(4)` × cp 1–5 뒤 골인. 응답도 랩 0–3뿐(`checkpoint_reply [cid, 0..3, 1..5]`). 골인 랩 5 > 3+1 → 거부. d3(`native-stage5-d3\cmd01.py`)은 랩 2 뒤 첫 골인에서 멈췄다 | 실기 확인 + 정적 확인 |
| 7 | 627 클라이언트 `0x00C0B314`: cp를 올려 유효하면 `PqRaceCheckPoint(lap, cp)`, 범위를 넘으면 `lap < 최대랩(+109)`일 때 랩을 올리고 `0x00C0E0DB`가 `PqRaceCheckPoint(새 lap, cp 0)`을 보낸다. 최대랩에서 범위를 넘어야 골인으로 간다. 즉 진짜 클라이언트는 마지막 랩 번호의 체크포인트를 반드시 보낸 뒤 골인한다 | 정적 확인 |
| 8 | 0.2.0의 체크포인트 훅(`0x0044622C`)은 인자 4개와 eax를 그대로 넘기고 돌려주며, 골인 쪽 호출(`0x00446D09`)은 0.2.0에서 건드리지 않았다. G07/G08·결과 타이밍·경험치 훅은 이 경로에 없다 | 정적 확인(소스) |

`방+433 = lapcnt − 1`이라는 대응(5 → 4)은 한 트랙의 관측이다(`추론`). 검증자는 값 자체를 추적에서 읽으면 된다(3절).

### 1.2 "거부"의 실제 동작 (580 원래 동작)

- `0x004458B0`은 먼저 결과 항목을 방+496 벡터에서 **빼내고**(`0x0044D830` 복사 + `0x004507E0` 삭제) 통과했을 때만 진행도 순서로 다시 넣는다. 거부하면 항목이 사라진다. `정적 확인`
- 골인 처리기는 거부를 로그만 남기고 계속 간다: 멤버 상태를 5(완주)로 바꾸고(`0x0046A790` 결과 +16), 항목을 찾지 못하므로 순위·기록·`PrRaceGoalIn`은 없다. 끝내기 카운트다운(`0x00444F00`, PcRaceFinishCountDown, 타이머 6200 10초) 또는 전원 상태 5면 즉시 `endRaceGame`. `정적 확인`
- 그래서 실기에서 PcRaceFinishCountDown → PcRaceVictoryInfo → PcRaceResult는 나왔지만 `PrRaceGoalIn`은 한 번도 없었고, 보상 패킷(PcRaceChooseReward·PcUpdateMoney·PcRaceRankResult)은 항목이 남은 미완주 쪽(b)에만 갔다. `실기 확인`(2–5차 결과와 일치)
- 체크포인트 처리기(`0x004461F0`)의 거부도 같은 함수라 항목을 지운다. 그쪽은 `Checkpoint mismatched(ID) - req:N` + PcRaceHackSuspect(3) + `0x006940A0(세션)`(동작 `미확인`)이 따른다.

## 2. `race_exp 0 entries`

훅의 순회는 맞다. 항목 수가 0인 것은 1.2 때문이다.

| 실기 | 골인 보낸 쪽 | `race_exp` 로그 | 설명 |
| --- | --- | --- | --- |
| 4차 04:08 | a만 | `1 entries, 0 with experience` | a 항목 삭제, 남은 b는 순위 0xFFFF(미완주) → 경험치 0 |
| 5차 d1 05:29 | a, b | `0 entries` | 둘 다 삭제 |
| 5차 d3 05:56 | a만 | `1 entries, 0 with experience` | 4차와 같음 |

- `0x00442AAD`의 훅은 `0x00449580` 뒤 방+496 항목(104바이트)을 돌며 +68/+72를 채운다. `0x00449580`도 같은 벡터를 같은 크기로 돈다(`정적 확인`).
- 완주자 항목의 RP 조건(`0x00449580`): `+32 != 1 && (+28 != 0 || +44 != 0)`. 골인이 인정되면 +28은 0이 되지만 +44(주행 거리, `0x0046B7B0`)가 0이 아니라 통과한다. 시간 RP +60 = 거리(m)×0.001×방+408×방+528(float)×1.1, 순위 RP +64는 표(`0x007DA670`/`0x007DA8B0`). 방+408이 채널 `rpPerKm`(채널 0은 25)이라는 것은 `추론`. `정적 확인`(식)
- 정상 골인에서 경험치가 실제로 0이 아닌지는 `미확인`(실기 몫).

## 3. 올바른 완주 주입 절차 (검증자용)

전제: 지금 하니스와 같은 경로(클라이언트 송신 함수 `0x0053CE4A`로 릴레이 송신, `relay=True`).

1. **마지막 랩 번호 N을 읽는다.** 방장 클라이언트 추적의 `race_packet kind=laps_request fields=[N]`(트랙 선택 뒤 클라이언트가 스스로 보냄). 트랙 25에서는 4였다. 이 패킷이 없으면 N = 0(트랙 변경이 0으로 되돌림).
2. **체크포인트**: 랩 `0..N` 전부. 랩마다 cp `1..ccnt`(트랙 25는 5) 순서대로. 랩이 바뀔 때는 진짜 클라이언트처럼 `(새 랩, cp 0)`을 먼저 보낸다.
   - 서버 규칙(`0x004458B0`, `정적 확인`): `cp <= 현재 cp` 또는 `cp == 현재 cp + 1`, 그리고 `lap <= 현재 랩 + 1`. 앞으로 한 칸씩만 갈 수 있고 건너뛰면 거부 + 항목 삭제.
   - cp 상한(`0x004461F0`): `cp <= (랩별 기록 벡터 크기) − 1`. 넘으면 `Checkpoint mismatched(to many checkpoint)` + PcRaceHackSuspect(4). 트랙 25에서 cp 5까지 받아졌다(`실기 확인`). cp 0은 식으로만 확인(`정적 확인`).
   - 최소 요건은 "골인 전에 랩 N의 체크포인트가 하나 인정돼 있을 것"뿐이다. 하지만 순위·SP 훅까지 보려면 위처럼 전부 보낸다.
3. **시각 필드**: 체크포인트 +28은 `서버 경과 ms × 1.01 + 200` 이하, 골인 +20은 `× 1.11 + 200` 이하여야 한다(넘으면 `Checkpoint speedhack suspected` + PcRaceHackSuspect(2)). **하한은 없다.** 서버 경과는 `PrRaceCheckPoint` 응답 +32에 실려 온다. 지금 하니스 값(자기 시계)으로 5차까지 걸린 적이 없다.
4. **간격**: 서버 경과 30초 미만이면 속도 검사를 하지 않는다. 30초 이상이면 `거리 > 경과 ms × 500/3600`(시속 500km)일 때 `Speed Hack Found` + PcRaceHackSuspect(3). 거리는 `0x0046B720`: lapcnt ≠ 0이면 `length/lapcnt×lap + cdist[cp−1]`, 아니면 `length`(lap ≠ 0일 때) + `cdist[cp−1]`. 트랙 25는 최대 약 2.5km라 30초 뒤에는 걸릴 수 없다. 직선 트랙(lapcnt 0, 약 7km)은 골인을 30초 전이나 약 52초 뒤에 보내야 한다. `정적 확인`
5. **골인**: `PqRaceGoalIn{+20 시각, +24, +28}`(뒤 두 값은 항목 +84/+88에 저장만 됨). 첫 골인 뒤 10초(타이머 6200) 안에 나머지도 골인해야 완주로 남는다. 전원이 골인하면 즉시 종료.
6. **인정됐다는 증거**: 양 클라이언트 rx에 `PrRaceGoalIn{cid, 기록, 순위}`(지금까지 한 번도 없었음), `race_0001.log`에 `Checkpoint mismatched` 줄 없음.

5차 하니스에서 바꿀 곳: `for lap in range(4)` → `range(N + 1)`(트랙 25면 5), 랩 1부터 각 랩 앞에 `(lap, 0)` 추가. d3의 "랩 2 뒤부터 골인 시도"는 쓰지 않는다(거부된 첫 시도가 항목을 지운다).

## 4. 고친 것 — rc627ra.dll 0.3.0 (`native627\dist\ra\rc627ra.dll`, sha256 `4ff0bef0…fe59f`)

골인 거부를 고칠 DLL 결함은 없었다. 아래는 진단과 H05다. `WORK\server\`에는 배치하지 않았다(배치본은 0.2.0 `157592d4…668e` 그대로).

| 항목 | 지점 | 내용 | 상태 |
| --- | --- | --- | --- |
| 골인 진단 로그 | `0x00446D09` `E8 A2 EB FF FF` 호출 대상 교체(스위치 없음) | 인자·반환 그대로. 호출 전 항목의 랩·cp를 읽어 `goal_in: #n character C accepted (goal lap L; …)` 또는 `goal_in: REFUSED … needs an accepted checkpoint of lap L−1 first, the last accepted one is lap X checkpoint Y …`를 `rc627_ra.log`에 남김 | 단위 확인(규칙·바이트), 훅 본체 실행은 실기 몫 |
| `race_exp` 로그 | `h_result.cpp` | `N entries (M finished), K with experience` | 단위 확인 |
| H05 OcParamMovCar | `0x004F197A` 디투어 변경 | 슬롯 42–47 레코드는 스트림에서 읽고 버린 뒤 `0x004F19EA`(다음 레코드)로, 48 이상은 전처럼 함수 출구 | 단위 확인(`ra_image_test`가 실제 판독기를 실행) |

기동 로그는 `rc627ra loaded: version=0.3.0`, `ready: 23 patches applied`(0.2.0은 22).

시험: `build_ra.cmd test` 통과 — `ra_tests` 466 + 기능 154 검사, `ra_image_test` 115 검사, `check_hooks_ra` 70곳(디투어 9, 검사 61).

## 5. 남은 RA 항목

### 5.1 H05 (RA 48슬롯)

- `0x004A9170`(장비 캐시 채우기)은 슬롯 ≥ 42 항목을 **건너뛴다**(`0x004A9238 cmp ecx,0x2A / jl / jmp 다음`). 입력은 세션 +2732의 아이템 목록(64바이트 원소 벡터, `0x00425670`)이고 매치 종료 콜백(`0x004874B0`, `0x00496E20`)에서만 불린다. `0x004A9280`은 캐시 42칸을 읽어 낸다. 42–47이 실려도 넘치거나 멈추지 않는다. `정적 확인`
- 세션의 그 목록을 채우는 패킷 판독기는 읽지 않았다(`미확인`).
- 627 클라이언트의 OcParamMovCar 판독기 `0x0044D0A3`은 580과 같은 레코드 스트림에 48칸이다(벡터 배열이 +268 = 76 + 48×4). `정적 확인`. RA 판독기 `0x004F1830`은 0.2.0에서 42 이상이면 읽기를 끝내 뒤 본문이 어긋났다 → 0.3.0에서 읽고 버리게 했다(4절).
- 627 클라이언트가 이 클래스를 RA로 보내지 않는다는 것은 `followups\07-48slot-decode-paths.md` 인용이고 이번에 다시 확인하지 않았다.
- **하지 않은 것**: 캐시를 48칸으로 넓히는 일(24바이트×42 구조와 출력 구조 176바이트 확장), OcParamCar(`0x004F2000`)의 627 형식 대응. OcParamCar는 RLE 뒤 고정 42바이트 등 본문 자체가 달라 "읽고 버리기"로는 맞지 않는다(627 판독기 대조 안 함, `미확인`).

### 5.2 E18 방 객체 — 구현하지 않음

새로 읽은 것(`정적 확인`, `par\ng-f`):
- `0x00D5E8AD`는 빈 함수다. `0x0040BCF6`은 `u32 글자수 + UTF-16 글자수×2 바이트`(읽기 전 남은 길이 검사, 실패 시 예외 0xE0001103).
- 따라서 RmObject 기반 본문 = `WSTR 이름(+12)` + `u32(+40)`. RmGame = 기반 + VEC<u32>, RmTeam = 기반 + u32 + u32, RmTimedGauge = 기반 + u8 플래그[+ 형 ID 붙은 객체] + VEC<{u32,u32}>.
- 추가 처리기 `0x0056EE61`: `0x00458ACE`가 블롭에서 객체를 만들고 `0x0048122E(패킷+24 = 객체 ID, 객체)`로 등록. 메시지 처리기 `0x0056EEF4`: 패킷+24로 객체를 찾아 `0x004CEBE6`(u32 메시지 ID + vtable 칸 1).

막힌 것(`미확인`): `0x00458ACE`가 블롭 머리에서 클래스를 고르는 방식, 이름·+40·벡터 값의 의미, 메시지 ID 표, Lua 쪽이 기대하는 값. 틀린 블롭은 클라이언트 예외로 이어지므로 보내는 코드를 넣지 않았다.

### 5.3 채널 3 — 데이터 생성

- `native627\dist\ra-data\channel.xml`(sha256 `2340d5d4…c6389`): 서버 `channel.xml`을 `</ChannelList>` 앞까지 바이트 그대로 두고 채널 3을 더했다.
  `<Channel id='3' name='MATCH PVE' minUserLevel='1' maxUserLevel='100' rpPerKm='0' moneyPerKm='0'><RaceType>5</RaceType></Channel>`
- 값은 전부 **임의**(채널 2 'LE MODE' 복사). 채널 판독기 `0x00433EE0`이 읽는 속성 6개와 `RaceType` 자식은 `정적 확인`.
- `미확인`: Pve 매치 방이 쓰는 RaceType 값, 매치가 `channelId`로 채널을 찾는 코드와 못 찾았을 때의 동작, 채널 3이 클라이언트 채널 목록에 보이는지.
- `WORK\server\`에는 넣지 않았다. `report.txt`에 한 절을 손으로 더했다(`tools\gen_ra_data.py`를 다시 돌리면 그 절은 사라지고 `channel.xml`은 남는다).

## 6. 실기에서 볼 지점

1. RA 0.3.0 배치 후 `rc627_ra.log`: `version=0.3.0`, `ready: 23 patches applied`, 실패 줄 0.
2. 3절 절차로 2클라 레이스: `goal_in: #1 character … accepted (goal lap N+1; last checkpoint was lap N checkpoint …)` 두 줄, `race_0001.log`에 `Checkpoint mismatched` 없음, 양 클라 rx `PrRaceGoalIn`.
3. `race_exp: race #1, 2 entries (2 finished), K with experience`에서 K > 0인지. K = 0이면 항목 +60/+64(RP)가 0이라는 뜻이므로 방+408(rpPerKm 추정)과 채널을 본다.
4. 완주한 양쪽 모두 PcRaceChooseReward → PcRaceResult 순서(4·5차에는 미완주 쪽만 받음), GS의 PcNotifyRaceResult 뒤 `CharacterExp` 증가.
5. 일부러 틀린 절차(랩 N 생략)로 한 번: `goal_in: REFUSED …` 줄이 `Checkpoint mismatched … cur:-1`과 같은 시각에 나오는지(진단 훅 확인).
6. 채널 3: `dist\ra-data\channel.xml` 배치 후 RA 기동 로그에 채널 오류가 없는지, 클라이언트 채널 목록 변화.

## 7. 못 한 것

- 실기 전부(위 6절).
- `방+433 = lapcnt − 1` 대응의 다른 트랙 확인, 방+592(경과 기준 시각)가 설정되는 지점, `0x006940A0`의 동작.
- H05 캐시 48칸 확장과 OcParamCar 627 형식, E18 객체 본문 생성, 채널 3의 올바른 값.
