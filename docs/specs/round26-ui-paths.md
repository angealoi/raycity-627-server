# 26차 후속: 매치 신청 UI, 레이스 중 나가기, 럭키 레인 콤보 등급, 수리비 0 — 실기 조작 경로

작성: re-analyst, 2026-11-26. 정적 분석만(실기·DB 쓰기 없음, DB는 `verify-20261125\q.sh` 읽기만).
주소 접두: `CL` = 627 KR 클라(`Raycity627KR-analysis.pe`, 의사코드 `pseudocode.ndjson.gz`), `RA`/`GS` = 580 서버.
상태: `정적 확인`(의사코드에서 직접 읽음) / `추론` / `미확인`. 실기 확인 항목은 없다.

## 0. 기존 문서와 다른 결론 (먼저 읽을 것)

1. **`round22-guild-skill-ui.md` 3절의 "매치 그룹이 열린 동안 클라가 `PqRaceMatchEnter`로 신청" 은 틀렸다.** 근거 강도는 이 문서 쪽이 높다.
   - `PqRaceMatchEnter`/`PqRaceMatchAccept`/`PqRaceMatchLeave` 는 RA `RaceMatchSystem`(`0x0046E540`) 경로다. 처리기 `RA 0x0041B190` → `registerForMatch 0x0046EB20` 가 DB `GetGuildInfo` 를 부르고 `RaceMatchGuild` 를 만든다(`analysis-v2\10-server580\RaceAgent\overview.md` 185행, `정적 확인`). 알림 `PcRaceMatchNotify` 의 RA 송신처는 "길드 매치 멤버 1명"(`RaceAgent\send-sites.csv`). 즉 **길드전 매칭**이다.
   - 26차에서 연 `event.xml <matchEvent>` → RA "Create new MatchGroup (LE mode racing)" 은 `MatchSystem`(`RA 0x004B1750`) 쪽이고, 이 그룹의 신청 패킷은 **`PqMatchJoin`(0x18D2043E) → `PrMatchJoin`** 이다(클라 송신 `CL 0x005350DC`, RA 처리기 `0x00421A70`, `정적 확인`).
2. 럭키 레인 등급의 "콤보"는 **스팟 먹기 콤보가 아니라 스릴(thrill, 근접 추월) 콤보**다(`CL 0x00B3EA05`, 3절). 스팟을 아무리 빨리 먹어도 등급은 오르지 않는다. `lucky-rain-event-visual.md` 107행의 "스팟 30회 이상 먹기(콤보 10 이상 유지하면 …)" 는 고쳐야 한다.
3. 수리비 0 은 **26차에 말을 건 NPC 가 590 원본 행(NPC 1001, 수리율 0)** 이었기 때문이다(4절). 같은 마을 거의 같은 자리에 627 KR 행(NPC 5, 수리율 20)이 따로 있다.

---

## 1. 매치(일정 매치, RA `MatchSystem`의 MatchGroup) 신청 UI

### 1.1 결론
- 신청 UI = **필드/마을 화면에 자동으로 뜨는 매치 창 `GeMatchDlg`(또는 `GeMatchDlgTheta`) 안의 `JoinButton`**. 별도 메뉴·NPC 가 아니다. 창은 서버가 `PcMatchInfo` 로 **type 이 `CrRace` 또는 `CrRaceTournament` 인 그룹**을 알려 주면 `ScMatch` 컴포넌트가 그룹마다 하나씩 띄운다(`정적 확인`).
- 클릭 → (확인 창) → `PqMatchJoin` → RA `PrMatchJoin` → (대기 `PcMatchWait`/`PcMatchRegister`) → RA 가 매치 방 생성. 매치 방이 "모드 5 방"(방 +349 원값 5)이면 스킬 2200 사용 가능(`round22-guild-skill-ui.md` 3절, `추론`).

### 1.2 클라이언트 경로 (주소 순)

| 단계 | 함수 | 내용 | 상태 |
| --- | --- | --- | --- |
| 수신 | `CL 0x00535038` (`PcMatchInfo` 처리기, 관리자 `dword_118E238` = MatchManager) → `0x0053918A` | 그룹 벡터(원소 80B)를 순회해 관리자 목록 갱신. 없는 그룹이면 `0x00539A07` 로 추가 | 정적 확인 |
| 창 띄우기 | `CL 0x00AD942D` (`ScMatch` 초기화) | 관리자 목록의 모든 그룹에 `0x00ADDA03` 호출 + 관리자 이벤트(`dword_118E268`/`118E288`/`118E280`)에 `0x00ADDA03` 구독 → 새 그룹이 오면 자동 호출 | 정적 확인(구독 이벤트 의미는 추론) |
| 창 조건 | `CL 0x00ADDA03` | (a) 그룹 ID 가 닫힘 목록 `dword_118E394` 에 있으면 안 띄움 (b) `0x00D38F08` 이 RUN 소속을 돌려주면(`0x004C1DFA` 참) 안 띄움 (c) 그룹 `+20` 문자열이 `"CrRace"` 또는 `"CrRaceTournament"`(`0x010834E4`) 일 때만 (d) 설정 `newCarLevelTable`(`0x01088438`)이 있으면 `GeMatchDlgTheta`, 그룹 `+16`(상태)=3 이고 CrRace 면 안 띄움 (e) 상태 2 + `+168`≠0 + CrRaceTournament 면 `GeMatchTournamentDlg`. 창 이름 `!matchDlg`, 레이아웃 슬롯 6(`0x005308E0(&dword_1190108, dlg, 6, …)`) | 정적 확인 |
| 컴포넌트가 있는 스테이지 | `CL 0x00C1E718`(FieldGameStage), `CL 0x00C2AB1F`(TownGameStage) | 두 스테이지 모두 `ScMatch`(`0x01083404`) 를 붙인다. **레이싱 로비(LobbyGameStage)·방·레이스 스테이지에는 없다** | 정적 확인 |
| 버튼 | `CL 0x00A503BB` (GeMatchDlg 클릭 처리) | 컨트롤 이름 앞 10자가 `JoinButton` + 클릭 이벤트(`dword_14B4B5C`) → 리소스 `"n1"` 검사(`0x0058D1A8(byte_118F9B0,"n1",1000,1000)`) 실패면 "stMatchNeedFieldPatch" 창, 성공이면 이벤트 `dword_11A810C`(evJoin, 인자 = 버튼 객체 `+528` = 그룹 ID) 게시 | 정적 확인 |
| 이벤트 처리 | `CL 0x00ADC007` (ScMatch) | evJoin: 이미 신청한 그룹(`dword_118E340`)이면 "stMatchConfirmCancel" 취소 확인, 다른 그룹 신청 중이면 무시, 아니면 `0x005350DC(dword_118E238, 그룹ID, 1, 0)`. 초보 도우미 중이면 "stCantJoinMatchRaceInHelpBeginner". `matchFeeConfirmDialog::btYes` → `0x00537AA9`(참가비 확인 후 진행) | 정적 확인 |
| 송신 | `CL 0x005350DC` | 신청(a3=1) 전 클라 검사: 미션 중 "stCannotJoinWhileMission"(`0x01082D18`), 파티 필요 그룹인데 파티 없음 "stMatchError_NotParty", 파티원인데 파티장 아님 "stMatchError_CannotJoinButPartyMaster", RUN 중 "stMatchError_CannotJoinWhileRun", Saver/SaverTeam 충돌. 통과하면 `PqMatchJoin` 생성(`+44` u16 = `word_1190544`) → 연결 이름 `"race"`(`0x01082B8C`) 로 송신 `0x00535CDA` | 정적 확인(검사 목록), 패킷 본문 일부 미확인 |

`PqRaceMatchEnter` 쪽(참고): 송신 코드는 IDA 함수 경계 밖(`0x00560C00` 끝 뒤 ~`0x00560D36`), 같은 묶음의 `0x00560B18`/`0x00560C00` 이 `PqRaceMatchAccept{+20=0/1}`, `0x00560DD9` 가 `PqRaceMatchLeave`. 알림 `PcRaceMatchNotify` 처리기 `CL 0x00560AAB`, 컴포넌트 `ScRaceMatch`(Field·Town 스테이지). 길드전 수락 창 경로로 `추론`(이번 범위 밖).

### 1.3 서버(580)가 보내는 것

| 패킷 | 보내는 곳 | 조건 | 상태 |
| --- | --- | --- | --- |
| `PcMatchInfo`(0x183A042C), `PcMatchInstInfo` | RA `0x004B2DC0` 이 그룹 목록을 바꿀 때마다 새로 만들어 `MatchSystem+55/+56` 에 보관 → 세션마다 `PcInitMatchInfo` 내부 이벤트(`RA 0x004219D0`) → `0x004B3190` 이 보관본을 `0x006953F0` 로 세션에 송신 | 그룹이 하나라도 있으면. 레벨·채널 조건 없음 | 정적 확인(보관·송신 함수), 이벤트 게시 주기 미확인 |
| 와이어 | 627 은 회원 원소에 MRI 16B 추가 — native627 RA C20(`0x00510CB0` 안 `0x00510D4D`)이 이미 메움 | — | 정적 확인(`native-ra-features.md` C20) |
| 26차 실측 | `native-stage26-M1\client-a.ndjson` 에 `PcMatchInfo` rx 2건(경과 155 s, 175 s), 벡터 길이 80B = 그룹 1개 | — | 로그 확인(창 표시 여부는 미확인) |
| `PrMatchJoin` | RA `0x00421A70` | 요청 그룹 조회 `0x004B2CA0` 실패면 오류 결과 | 정적 확인(성공 조건 세부는 미독) |

CS/GS 는 일정만 전파한다(CS `event.xml <matchEvent>` → `PcUpdateEvent` → RA `0x00414DF0` → `0x004B6310`). GS 가 매치 시작을 클라에 알리는 패킷은 없다(`추론`: GS 송신 목록에 Match 계열 없음).

### 1.4 실기 조작 절차 (verifier)
1. `event.xml` 에 26차와 같은 `<matchEvent>` 일정(시각 = 몇 분 뒤). `match@kr.xml` 에 `type` 을 생략(기본 CrRace)하거나 `type='CrRace'`.
2. 두 클라 모두 **필드 또는 마을에 서 있는 상태**로 일정 시각을 맞는다(레이싱 로비·방에 있으면 창이 안 뜬다. 로비에 있었다면 필드로 돌아오면 `ScMatch` 초기화에서 다시 뜬다). RUN·미션 중이 아니어야 한다. 파티는 없거나 파티장.
3. 관찰: 클라 rx `PcMatchInfo` 직후 화면 레이아웃 슬롯 6(우측 HUD 근처로 추정)에 "매치 대기"(stMatchTitle_WaitForMatch, 남은 시간 stMatchMsg_TimeLeft) 창. 창의 **참가(JoinButton)** 클릭 → 참가비 확인 창(fee 가 있으면) **예** → tx `PqMatchJoin`, rx `PrMatchJoin`.
4. 창이 안 뜨면 갈리는 지점: (a) `CL 0x0053918A` 에 들어오는지 (b) 그룹 `+20` 문자열이 `CrRace` 인지 — `0x00ADDA03` 진입 시 `[a2+20]` 를 읽어 기록 (c) `0x00ADDA03` 이 (a)~(c) 조건 중 어디서 돌아가는지. JoinButton 클릭 뒤 "stMatchNeedFieldPatch" 가 뜨면 리소스 `n1` 이 클라에 없다는 뜻.
5. 매칭 후 방이 생기면 방 객체 `+349` = 5 확인 → 14526 업다운 캡슐 더블클릭 → `PqUseCharmItem`, DB `SkillUsingInfo` 2200 행.

### 1.5 스킬 2200
`round22-guild-skill-ui.md` 3절 그대로: 방 모드 바이트(방 +349) 원값 5(`CL 0x0048522A` 가 4 로 변환)인 방에서만, 그 밖은 `stOnlyCrRace`. 그 방은 위 매치 경로로만 생긴다(`추론`). RA 가 매치 방 +349 에 5 를 주는 필드 `미확인`.

---

## 2. 레이스 진행 중 방 나가기 / 중도 포기

### 2.1 결론
- **레이스 스테이지(RaceGameStage)에는 자발적으로 방을 나가는 버튼·키가 없다**(`정적 확인`: 아래 송신처 전수). ESC 메뉴의 "나가기 F12" 는 26차 관찰대로 게임 종료(메뉴바 `bt_quit` → `quitConfirmDialog`, `CL 0x00AEC3F0`/`0x00AEE159`)다.
- 레이스 중 방에서 빠지는 경로는 셋: ① **창 포커스 상실 강퇴**(클라가 스스로 "stKickedOutRace" 를 띄우고 `PqGameRoomLeave`+`PqLeaveRace` 송신) ② 게임 종료 ③ 방 상태가 끝남으로 바뀔 때 자동 복귀.
- 출발 전 대기방에서는 방 창의 **`exit` 버튼**이 `PqGameRoomLeave` 를 보낸다. 레이싱 로비(방 목록)의 **`btClose`** 는 `PqGameRoomLeave`+`PqLeaveRace`.

### 2.2 송신처 전수 (`20-client627\catalog\send-sites.csv`)

| 패킷 | 송신 함수 | 호출자 → UI | 상태 |
| --- | --- | --- | --- |
| `PqGameRoomLeave`만 | `CL 0x0055262D` | `0x00B71215`(ScRaceLobby 이벤트) 이벤트 `dword_11A7D80` ← `CL 0x009AB435` 방 창의 컨트롤 `"exit"`(`0x010B26F4`) 클릭; `0x00B70DDF`("stRaceBossOut" 방장 이탈 시) | 정적 확인 |
| `PqGameRoomLeave` + `PqLeaveRace` | `CL 0x0055DE2C`(연결 `"race"`) | ① `0x00B71215` 이벤트 `dword_11A7E18` ← `CL 0x009AEFBF` 방 목록 창의 `"btClose"`(`0x0109172C`) ② `CL 0x00C27141`(RaceGameStage 매 프레임 갱신) ③ `CL 0x00C28C6D`(RoomGameStage 갱신) ④ `CL 0x0055F1AC`(`PcGameRoomTerm` 처리기) | 정적 확인 |

`CL 0x00C27141` 의 두 분기:
- 방 객체가 없어졌거나 바뀌었고 ScRace 상태(`+56`) ≤ 6 또는 13 → 로비(설정 `Race.NoLobby` 면 필드/마을)로 스테이지 전환 + `0x0055DE2C`.
- `MEMORY[0xEE575C9C]()` == 0(IAT 미복구 외부 함수, 포커스/활성 창 검사로 `추론`) && `0x00503DE4(byte_1190EF0)`(옵션 바이트 `+64`) && ScRace `+464` ≠ 0 → "stKickedOutRace" 메시지, 다른 참가자 피어 정리, `0x0055DE2C`. 플래그 `+464` 를 세우는 곳 `미확인`.

### 2.3 실기 조작 절차
- 중도 이탈 시험 = 레이스 중 **해당 클라 창의 포커스를 뺏는다**(다른 창 클릭/최소화). 기대: 클라 "stKickedOutRace", tx `PqGameRoomLeave`, `PqLeaveRace`, 스테이지가 로비/필드로 바뀜. RA 쪽은 `PcGameRoomFocusOut`(`CL 0x00C28C6D` 송신, RoomGameStage)도 볼 것. 하니스의 포커스 우회(race-scn)를 이 클라만 끄면 된다.
- 출발 전: 대기방 창 **나가기(exit)** 버튼 → tx `PqGameRoomLeave` → 방 인원 감소(`PcGameRoomDelMember`).
- 갈림 지점: 포커스를 뺏어도 안 나가면 `0x00C27141` 두 번째 분기의 세 조건(외부 함수 반환, `0x00503DE4`, ScRace `+464`) 중 어느 것이 거짓인지 기록.

---

## 3. 럭키 레인 콤보·등급

### 3.1 결론
- 등급(0/1/2)은 **스릴 콤보 수**로 정한다: `<5 → 0`, `5..9 → 1`, `≥10 → 2`(`CL 0x00B3EA05`, `정적 확인`). 먹기 순간의 등급이 `GoqEatLuckySpot +32`(`word_118E768+634`)로 간다.
- 콤보는 **다른 차(교통 AI 차·다른 유저 차·MovD 차)를 1.5 m 안으로 스치듯 지나갈 때만** 1 오른다. 스팟을 먹는 것·텔레포트는 콤보를 올리지 않는다. 26차 195회 전부 g0 은 설계대로다.
- 콤보는 **마지막 스릴 후 25 초** 안에 다음 스릴이 없으면 0, 차 접촉(아래)도 0.
- jackpot 은 클라 조건이 없다. 서버가 등급별 확률(0.01 % / 0.1 % / 1 %)로 굴리고, native627 round13 규칙으로 "이벤트당 등급별 첫 대박 1회"만 지급(`native-round13-luckyjackpot.md`).

### 3.2 콤보 카운터 (전부 `정적 확인`)

| 항목 | 위치 | 값 |
| --- | --- | --- |
| 카운터 | HUD 객체 `+204`(보호 정수, 읽기 `0x004A4B4C`, 쓰기 `0x004A4BCB`) | u32 |
| 증가 | `CL 0x00B3CCE3(this, n)`: 카운터 += n, 시각 `+216` = 현재 ms, `B3EA05` 로 등급 갱신. 호출은 `CL 0x00B361E2` 의 스릴 이벤트 루프 한 곳뿐(n=1) | 스릴 1회 = +1 |
| 시간 초기화 | `CL 0x00B3CDE3`: `now - [+216] > 0x61A8`(25,000 ms) → 카운터 0, `+216 = -1` | 25 초 |
| 접촉 초기화 | 차 객체 `+1396` 이벤트 벡터에 `0xFFFF` 가 들어오면 `B361E2` 가 카운터 0(`CL 0x00B361E2` 1305행). 넣는 곳 `CL 0x006EF642`(매 프레임, `0x006E3F58` 에서 호출): 바퀴 접촉 대상이 추적 중인 근접 차이고 그 바퀴 플래그(`+17536+i`)가 0 이면, 또는 바퀴 상태 `0x8000` 비트, 또는 차 `+720` ≠ 0 | 정확한 물리 의미(벽/차 충돌)는 `추론` |
| 등급 반영 | `B3EA05` → `0x005A5D20(word_118E768, grade)` → `+634` | 0/1/2 |
| 최고 콤보 | 카운터 > 캐릭터 최고 콤보(`dword_118E8D8+120`)면 `PqUpdateMaxCombo{+20 u16 = 콤보}` 송신(`0x005A5E72`, 10000 이하일 때) | 관찰 지점 |
| 화면 | 증가 후 800 ms 지나 `ef_thrill_combo` 효과 + 콤보 숫자(`0x00B3CDE3` 끝) | 관찰 지점 |

### 3.3 스릴 1회의 조건 (`CL 0x006EE51F` 근접 추적, `CL 0x006EDFD3` 판정, 전부 `정적 확인`)

추적 대상: `GoAICar`(교통), `GoUserCar`, `GoMovDCar`(`+832`=0 인 것). 차마다 항목에 최소 간격(m, 두 차 경계상자 사이 최단 거리) `+20`, 그때 내 속도 `+24 = |내 속도|`(m/s), 상대 속도 `+28 = |상대 속도 − 내 속도|`(m/s), 방향 `+32` 를 기록. 간격이 1.5 m 를 넘어가면 "지나감"(`+16`=1). 그 차와 닿으면(`+24` 바이트 접촉 플래그) 그 차로는 스릴이 없다.

판정(`0x006EDFD3`): 기준 속도 `ref = AvrVelTable[차 레벨] × 0.2777`(km/h → m/s). `AvrVelTable` = `gamedata.jmd::avrveltable.xml`(로더 `CL 0x00511A2F`, 키 `carLevel` 1..255). 차 레벨 = `dword_118E908+128`(`추론`: 현재 차). 값 예: 레벨 1 → 72, 100 → 131, 185 → 171, 190 → 174, **200 → 178 km/h**, 255 → 204.

필수 조건: `내 속도 > 0.7 × ref` **그리고** `최소 간격 < 1.5 m`. 그러면 점수 = 세 항목 합:

| 항목 | 6 | 5 | 4 | 3 | 2 | 1 |
| --- | --- | --- | --- | --- | --- | --- |
| 최소 간격 | < 0.2 m | < 0.4 | < 0.6 | < 0.9 | < 1.2 | < 1.5 |
| 내 속도 / ref | > 1.3 | > 1.1 | > 1.0 | > 0.9 | > 0.8 | > 0.7 |
| 상대 속도 | > 330 km/h | > 270 | > 210 | > 150 | > 90 | ≤ 90 |

점수 ≥ 17 → super(0), 15–16 → great(1), 12–14 → good(2), 6–11 → easy(3), 5 이하 → 스릴 아님. 종류와 무관하게 콤보 +1(SP 보너스만 종류별 16/10/8/6).

추가: 차 `+720` ≠ 0 이고 `+264` = 0 이면 추적 목록을 비우고 판정 안 함(`+720` 의미 `미확인`).

### 3.4 실기 조작 절차
- 캐릭터 차 레벨 200 기준: **약 125 km/h 이상으로 달리며 교통 차량을 1.5 m 안쪽으로 스치고(닿지 않게) 지나가기**를 25 초 간격 안으로 연속 5회 → 등급 1, 10회 → 등급 2. 마주 오는 차를 스치면 상대 속도 점수가 커서 쉽다. 그 상태에서 럭키 스팟에 닿는다(텔레포트로 스팟에 가면 25 초 타이머 안이어야 등급 유지 — 텔레포트가 접촉 초기화를 일으키는지 `미확인`).
- 관찰: tx `PqUpdateMaxCombo`(최고 기록 갱신 때만), 화면 콤보 숫자, 스팟 모델이 동전 → 상자로 바뀜(`byte_118E821`, `lucky-rain-event-visual.md` 1.2), tx `GoqEatLuckySpot +32` = 1/2, DB 16813/16814, jackpot 이면 GS `luckyjackpot: jackpot #N accepted` 줄.
- 실주행이 어려우면(주입 열로 표기): HUD 객체에 `CL 0x00B3CCE3(this, 1)` 를 N 번 호출하거나 `0x005A5D20(word_118E768, 2)` 로 등급만 세운 뒤 먹기. 이건 UI 검증이 아니다.

---

## 4. 수리비 0

### 4.1 결론
- **원인 = 데이터.** 26차에 말을 건 "우부" 는 NPC **1001**(590 원본 정의 행)이고, 그 수리 서비스 행 `RC_QuestNPCJobList(1001, JobId 3, Param1 0, Param2 0)` 의 수리율이 0 이다. 서버 비용 = `rate × BuyPrice / 100` = 0, 클라 표시도 rate 를 곱하므로 0. 같은 마을의 KR 행 NPC **5**(우부, (158,222))는 `Param1 = 20` 이다(`DB 확인`, 아래 표). NPC 1001 이었다는 것은 `QrTalkNpc` 워드 `0x03E90000`(= 1001)로 본 `추론`.
- 590 패키지 원본(`30-db590\definition-dump\GameDefinition.RC_QuestNPCJobList.csv`)은 수리 행 4개(1001/1014/1016/1023) 모두 `Param1 = 0`. 즉 590 데이터로는 수리 무료가 원본 그대로이고, 627 KR 은 rate 20(일부 2, RP 지불) 이다. 판정: **590 행이 남아 있어 생긴 데이터 문제**(627 설계는 유료).
- 별도 결함(SQL): rate 가 0 이 아니면 **서버는 내구도와 무관하게 `rate×BuyPrice/100` 을 통째로 받는데, 클라는 닳은 비율만큼만 표시**한다 → NPC 5 로 시험하면 표시액 < DB 차감액이 된다. 590 원본 `RepairItem` 본문은 비어 있어 원래 계산식이 SQL 에 있었는지 알 수 없지만, 서버가 `@ConvDivider=100`·`@InitEndurance` 를 넘기는 것과 클라 식이 정확히 맞물리므로 원래 SQL 이 비율 계산을 했다고 `추론`한다.

### 4.2 DB (읽기, 2026-11-26)

| QuestNpcId | 이름 | 위치(4097 마을) | JobId 3 Param1(rate) | Param2(payType) |
| --- | --- | --- | --- | --- |
| 1001 | 우부 | (155, 220) | 0 | 0 |
| 5 | 우부 | (158, 222) | 20 | 0 |
| 4·34·79·256 | 루마·송눈섭·제이슨 봉·노아 | 다른 지역 | 20 | 0 |
| 82·190 | 출장나온 해왕·치어걸 수준 | | 2 | 1(RP) |
| 1014·1016·1023 | 590 원본 | | 0 | 0 |

부품 예(12585): 세타엔진 2.9 유니크 8602 BuyPrice 190,300, EnduranceMax 1000; 슈퍼 7단기어 8655 200,000/2500; 탑스피드부스터 유니크 9958(종류 124) 11,650/3600, ReqCarLevel 185. 차량 부품(101–125, IsRepairable≠0) 6,720개 중 BuyPrice 0 은 1,622개.

### 4.3 계산식

GS `0x0057C910`(`handler-details\handlers-part2.md` 행 113, `정적 확인`): NPC 서비스 목록에서 `type(+12)==3` 항목 → `rate = +16`(= `GetQuestNPCJobList` 3열 Param1), `payType = +20`(= Param2). 항목마다 `price = rate × def+28 / 100`(def+28 = `GetItemList` 4열 **BuyPrice**), 종류 124 면 `price = rate × def+72(EnduranceMax) × def+66(ReqCarLevel) / 200`. payType 0 → `RepairItem`, 1 → `RepairItemRP`, ≥2 → 호출 안 함. 인자 `@MaxEndurance=0, @CurEndurance=0, @ConvDivider=100, @InitEndurance=def+72`.

클라 `CL 0x009386EE`(GeRepairDlg 목록 갱신, `정적 확인`): 아이템마다
```
cur100 = item+36 / 100 ; max100 = item+38 / 100 ; init100 = def+72 / 100
cost   = (max100 - cur100) * rate * def+28 / init100 / 100          (u32)
type 124: cost = ((max100 - cur100) * rate * def+66) >> 1
```
rate = 대화창 객체 `[134]` ← NPC 대화의 수리 메뉴(`CL 0x008F514D` case 3)가 서비스 항목 `+16` 을 넣고, `+20` 으로 지불 수단(`0x0093A09F`: 0 돈 "stRepairRain", 1 RP "stRepairRP")을 정한다. 합계가 소지금보다 크면 "stNeedMoreRain"/"stNeedMoreRP"(`0x00939B02`/`0x00939D33`)로 막고, 통과하면 `PqRepairEndurance`(`CL 0x00CA9255`, NpcID = NPC 객체 `+272`).

작업본 SQL(`item-repair627.sql` `RC627_RepairInventoryItem`): `@Price` 를 그대로 차감, 내구도는 저장된 최대값으로 채움. 클라와 맞추려면(`sql-impl` 몫, 이 문서는 고치지 않음):
```
Δ100   = StoredMaximum/@ConvDivider - StoredCurrent/@ConvDivider
charge = Δ100 * @Price / (@InitEndurance/@ConvDivider)     -- @InitEndurance/@ConvDivider = 0 이면 @Price
```
(종류 124 도 같은 식이 클라 `>>1` 과 같아진다. `@Price` 가 서버에서 이미 /100 절삭돼 클라 값과 1 단위 차이가 날 수 있다.)

### 4.4 실기 조작 절차
- **(158,222) 의 우부(NPC 5)** 에게 말 건다(1001 은 (155,220), 거의 겹침 — 말 건 뒤 tx `QqTalkNpc` 의 NPC ID 를 기록). 수리 창에 비용이 0 이 아니어야 한다. 예: 엔진 8602 cur 300/max 1000 → 클라 표시 (10−3)×20×190300/10/100 = **26,642**. 현재 SQL 로는 DB 차감 **38,060**(= 20×190300/100). 두 값이 다르면 4.3 의 SQL 결함 확인.
- NPC 1001 로 하면 0 이 정상(원본 590 행). 1001 행을 KR 값으로 맞출지(또는 1001 NPC 를 숨길지)는 지휘 세션 결정.

---

## 5. 남은 불확실성 (영향 큰 순)
1. 매치 창이 26차에 안 보인 실제 원인(스테이지가 로비였는지, 그룹 `+20` type 문자열이 `CrRace` 로 오는지). RA MTI 쓰기에서 type 문자열을 어떻게 싣는지는 읽지 않았다 — 실기에서 `CL 0x00ADDA03` 진입 인자로 가른다.
2. `PqMatchJoin` 이후 RA 성공 조건(장비 조건 `<condition>`, 참가비, 인원 `teamMemberCount`)과 매치 방 +349 = 5 여부.
3. 레이스 중 포커스 강퇴 분기의 외부 함수(`0xEE575C9C`, IAT 미복구)와 ScRace `+464` 의 의미.
4. 콤보 접촉 초기화(`0x006EF642`)의 정확한 물리 의미, 차 `+720` 의미, 텔레포트가 접촉 초기화를 일으키는지.
5. 클라 def `+28` 이 서버와 같은 BuyPrice 인지(레이아웃 동일 가정, `추론`). NPC 1001 판정은 `QrTalkNpc` 워드 해석(`추론`).
