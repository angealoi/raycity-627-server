# native627 10차 실기 검증 (2026-11-25 13:42-14:12): GS 0.12.0-round9(143 패치) + 딜러 퀘스트 정의 142개 + 종류 30 행 그대로

판정: **부분 통과.** 종류 30 행이 있는 채 2회 기동 통과(9차 결함 1 해결), 딜러 대화 크래시 해결(9차 결함 2 해결), 결함 3은 결함이 아니라는 문서 주장이 실기(원본 UI)와 일치. 아이템 먹기는 점수 누적→목표 달성(McObjectiveSuccess)까지 실기 확인, **미션 성공(MrSuccess)·미션 보상·일반 미션 목적지/도착은 미검증**. 새 결함 후보: `SetGiftState` 상태 2 거부(재현), 미션별 먹기 정의 조회 키 문제(정적, 낮음).

표기: 실기 = 627 클라이언트(서버 Frida 0). 주입 = 하니스가 클라이언트 송신 함수로 보냄(UI 경로 아님). 자체 = 클라이언트가 스스로 보냄(`tx`). 화면 = D3D9 백버퍼(`shots\s10*.png`). DB = 시험 중 SELECT. 하니스: `d9.py`(1~2클라, `--mission` = 클라이언트가 보내는 MqAccept 의 accept 바이트를 0→1 로 바꿈 = 수락 버튼 대용), `s10evt.py`(새 파일: 클라이언트의 McEvent type 4 송신 함수 `0xC84AAA` 를 가짜 `this`(+80=미션 ID)로 호출, 해시 값은 클라이언트 자신의 쓰기 함수가 계산).

## 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A0 | 배치 DLL = 0.12.0-round9 | 실기 | 통과 | `rc627_gs.log:5169` `rc627gs loaded: version=0.12.0-round9`, SHA256 EB141091…D4BA(서버 폴더) |
| A1 | 기동 1회차(13:42:42) | 실기 | 통과 | 7종 준비, `ready: 143 patches applied`, 패치 실패 줄 0, `eat item: objective of kind 30 built (mode 1)` 3줄(13:42:52), GS 2분 30초 이상 생존(`native-stage10-live-1\launcher1.out`) |
| A2 | 기동 2회차(13:45:22) | 실기 | 통과 | 같은 로그 3줄·143 패치, GS 는 14:12 `--stop` 까지 약 26분 생존, 이 사이 시험 전부 수행 |
| A3 | 새 .dmp 0 | 실기 | 통과 | `server\GameServer\*.dmp` 15개 그대로(시험 전후 15) |
| B1 | 딜러 `PqTalkDealClient` 14245, 1677 → `PrTalkDealClient` | 주입, 실기 | 통과 | `native-stage10-q1\cmd01.out`: 두 상점 모두 응답, GS 생존(9차는 크래시). `defguard: WARNING` 로그 0 줄(정의 누락 없음) |
| B2 | `PqGetDealQuest` → `PrGetDealQuest` | 주입, 실기 | 통과(수신·개수) / 이름 화면 미확인 | 14245: 목록 바이트 길이 8 = 2개(DB: 4015 Lv3, 4021 Lv4 ≤ 캐릭터 레벨 6). 1677: 빈 목록 = DB 상 4047/4050 이 Lv10/11 이라 레벨 게이트(데이터와 일치, 결함 아님). 딜러 창 `(Lv%d)` 접두 이름은 못 봄(딜러 UI 를 열지 못함) |
| B3 | 딜러 퀘스트 수락(4015, 4021) | 주입 `QqStart` | 통과 | `QrStart`+`PcNotifyAvailableQuests`, DB `RC627_QuestLog` 상태 1, 목표 횟수 0 |
| B4 | 딜러 방문 목표 → 보상 | 주입 + DB | 통과 | 조기 `QqReward` → `QrReward` 거부; `PqTalkDealClient{14586}`(목표 상점) → `QcObjectiveUpdate`+`QcComplete`; `QqReward` → 경험치 636→661(+25), 소지금 0→510, 차량 경험치 424→436(+12) = 정의(25/510/12), 상태 2 (`cmd02.out`) |
| B5 | 퀘스트 로그 화면의 이름·목표 | 화면 | 통과 | `s10-q-questlog.png`: 한글 이름 "지영 온누리 약국의 의뢰 2", 레벨 4, 의뢰내용 "[새로나 슈퍼]를 방문하세요.", 진행 "상점 찾아가기 - 새로나 슈퍼", 보상 25/580/12 = 4021 정의. 수락 직후 "(완료)" 없음 |
| C1 | 종류 30 미션(6200) 생성 | 주입 `MqTalkNpc`(정의 6200, 키 -1) + 자체 `MqMakeMission`·`MqAccept`(accept 바이트는 하니스가 1로) | 통과(서버 응답) | `MrTalkNpc`, `MrMakeMission`, `MrAccept`, `McUpdate`; GS `eat item: mission 56 objective 0: 40 spot(s), target 300, style 0 (default definition), id salt 1`, `MqAccept converted 21 -> 17 bytes (mission 56, accept 1)`. `MrMakeMission` 에 `MOjtParamEatItemPoint` 원소가 실제로 실렸는지는 패킷 바이트로 직접 보지 못함(DLL 의 파라미터 객체 생성 로그로만 확인) |
| C2 | 미션 시작 | 주입 `MqStart`(56) | 통과 | `MrStart`+`McUpdate`(`native-stage10-m1\cmd03.out`). 자체 `MqStart` 는 없음(하니스는 자동 주행을 안 함) |
| C3 | 아이템 먹기 → 점수 | 자체(클라이언트 송신 함수 호출) | 통과 | McEvent type 4 를 지점 1~28 에 송신: 각 건 `McEatItemPoint` 수신, GS `eat item: mission 56 objective 0 character 12690 team 1 spot N: +10/+15, combo …, team total …`, 지점 10 은 폭탄(-20), 총점 310 에 `target reached` (13:56:32~13:57:07). `no state for this objective` 와 `outside MqMakeMission` 줄 0 |
| C4 | 목표 달성 통지 | 실기 | 통과 | `McObjectiveSuccess`(팀 1, +48 = 1) 수신, GS `mission: McObjectiveSuccess written with team 1` |
| C5 | 미션 성공(`MrSuccess`)·보상·`MqSuccess` | – | **미검증** | 클라이언트가 `McObjectiveSuccess` 를 받고도 `MqSuccess` 를 보내지 않음(`0xC7BFCD` 에 따르면 미션 객체·로컬 팀이 맞아야 보냄; 정의 ID 로 만든 미션이라 HUD 도 없음). 내가 추측한 필드로 주입한 `MqSuccess` 는 `McFailed` + GS `ForcedClose Mission_ExtInterface.cpp(1242)`(cid 12690, 13:58:00, `user_0001.log`). 하니스 문제인지 서버(McObjectiveSuccess 팀 ID 등) 문제인지 가르지 못함 |
| C6 | 목적지 표식·NPC 키로 시작하는 UI 흐름 | – | **미검증** | 위는 전부 NPC 키 -1·정의 ID 주입 경로. 미션 NPC 6200~6202(슬롯 627100045~47)의 NPC 키로 대화하지 못함 |
| D1 | 일반 미션(6000) 생성·수락·시작 | 주입 + 자체 + 화면 | 부분 통과 | `MrTalkNpc`/`MrMakeMission`/`MrAccept`/`McUpdate`, 주입 `MqStart` → `MrStart`/`McUpdate`(`native-stage10-m2\cmd01.out`). 화면 `s10-d-marker.png` 에 미션 HUD·목적지 표식 보이지 않음 |
| D2 | 목적지 도착 판정·완료·보상 | – | **미검증** | 자동 주행/위치 이동 수단이 하니스에 없음, D1 의 HUD 부재로 클라이언트가 이 미션을 "현재 미션"으로 취급하는지도 불명 |
| E1 | 결함 3 주장: 수락 직후 "(완료)" 표시·보상 버튼 꺼짐 | 화면 | **주장과 일치** | `QqStart{720383}` 후 `s10-e-after-accept.png`: 로그에 "(완료) 한체형의 의뢰 1", 상세 패널에 "퀘스트 포기" 버튼만(보상받기 없음). 클라이언트 자체 `QqReward` 송신 0건(`cmd05.out`, `cmd06.out`) |
| E2 | 대상 NPC 대화 후 보상 버튼·완료 | 주입 `QqTalkNpc` + 화면 | 통과 | `QcObjectiveUpdate`+`QcComplete`+`QrTalkNpc`, DB 횟수 1, 화면 `s10-e-after-talk.png`: "COMPLETED" 도장 + "보상받기" 버튼 |
| E3 | 클라이언트 UI 의 NPC 대화 | 자체 | 통과 | 보상받기 클릭 → 차량이 NPC "위기의 써니"로 이동, Enter 로 클라이언트가 **스스로** `QqTalkNpc` 송신 → `QcObjectiveUpdate`+`QrTalkNpc`(`cmd08.out`, `s10-e-enter-talk.png`) |
| E4 | `QqReward` → 성공 | 주입 + DB | 통과 | result 0: 소지금 510→880(+370), 경험치 661→686(+25), 차량 436→448(+12), 상태 2. 대화창의 "계속(Enter)"을 하니스 클릭·키로 넘기지 못해 UI 가 보내는 `QqReward` 는 못 봄(`cmd09/10.out`, 미검증) |
| F1 | 로그인 2계정 | 실기 | 통과 | 12690·12585 모두 `PrUserLogin`·`PrEnterField`·`PcUpdateQuestList`·`PcNotifyAvailableQuests` (`native-stage10-r1\cmd01.out`), ready 41~48초 |
| F2 | 필드 3분 | 실기 | 통과 | 두 클라이언트 필드 유지 171초 + 접속 약 60초, detached [false, false], 스크립트 오류 0 |
| F3 | 채팅 | 실기 | 부분 통과 | `native-stage10-chat\multiplayer-verification.json`: 일반 문장 필드·귓속말 received/display true. 금칙어 문장은 이 하니스 기준(원문 일치)으로 display false/수신 false — 9차에서 규명한 하니스 한계와 같은 모양(이번에는 재확인 안 함) |
| F4 | 레이스 1회 완주(모든 랩) | 실기 + DB | 통과 | 체크포인트 29×2 송신, 응답 58/58, 해킹 의심 0, 두 쪽 `PrRaceGoalIn`·`PcRaceVictoryInfo`·`PcRaceChooseReward`·`PcRaceResult`, 12690 레벨 6→13, 12585 1→6, 유형 10 행 생성(`native-stage10-r1\cmd02.out`) |
| F5 | 경매 등록·구매 | 실기 | 통과 | `native-stage10-auc\auction-live-result.json`: 등록 listing 65 result 0, 구매 result 0, 잔액 [1700, 20000](8·9차와 같음), 수익 메일 8800 |
| G | 보상 선택 꺼진 방, 룬 제거, 매치 참가, 유형 10 인벤토리 UI | – | 미검증 | 시간 부족 |
| H | 서버 로그 감사(13:42 이후) | 로그 | 아래 표 | |

## 결함·관찰 (치명도 순)

1. **결함 후보(중간, 재현): `SetGiftState` 상태 2 거부.** 12585 로그인 세션 중 14:01~14:02 `db_0002.log` 에 `DB Execute failed … SetGiftState @GiftIDX=122,121,119,76,75,74,72 / 상태 2 … Native Error 50673 "The requested native gift state is invalid."` 22건(9차 12:17 의 8건과 같은 선물 ID 7개; 서로 다른 두 시험에서 재현 = 2/2). 프로시저 정의(`GameDB00.dbo.SetGiftState`)는 상태 0·1·3 만 받는다(`@GiftState NOT IN(0,1,3)` → THROW 50673). 요청은 클라이언트가 자동으로 보낸 것으로 보이나(로그 시각이 내 명령과 무관), 어떤 UI 동작이 보낸 것인지는 직접 확인 못 함. 서버 크래시·클라이언트 이상은 없음. 데이터 결함(SQL)로 분류.
2. **미검증(중요): 미션 성공·보상 경로.** C5·D2 참조. 서버 결함인지 하니스 한계인지 판정 못 함. 단서: `McObjectiveSuccess` 이후 클라이언트가 `MqSuccess` 를 안 보냄 → 서버 쪽 `McObjectiveSuccess` 의 팀 ID(+48)·`McTeamChanged` 키와 클라이언트 로컬 팀의 일치, 또는 정의 ID 주입 경로로 생긴 미션이 클라이언트 쪽 "현재 미션"이 아닌 문제.
3. **낮음(정적+로그): 먹기 정의의 미션별 조회 키.** `h_eatitem.cpp:192` 는 `g_defs->find(t_make_mission, index)` 이고 `t_make_mission` 은 `MqMakeMission` 의 +20 = 런타임 미션 객체 ID(로그의 "mission 56")이지 `MissionList` 의 미션 ID(6200)가 아니다. `MissionEatItem.txt` 에 미션 6200 용 정의를 적어도 맞지 않는다(현재 파일 없음, 기본 정의 40지점·목표 300만 쓰므로 지금은 영향 없음).
4. **관찰(결함 아님): 주입한 잘못된 `MqSuccess`(추측 필드) → GS `ForcedClose`(Mission_ExtInterface.cpp 1242).** 하니스 원인. 클라이언트 세션은 이어서 동작.
5. 결함 3(NPC 대화 퀘스트 "(완료)")은 **결함 아님**으로 확인: E1~E3.

## 로그 감사 (13:42:42 이후, 이번 부팅)

| 로그 | 항목 | 결과 |
| --- | --- | --- |
| 런처 | 비정상 종료·재시작 | 0 (2회 기동, `--stop` 으로만 종료) |
| 덤프 | 새 .dmp | 0 (15 → 15) |
| `rc627_gs.log` | `security: … dropped`, `defguard: WARNING`, `hack suspect`, `no state`, 패치 실패 | 0 (13:05 의 `security:` 줄은 9차 것) |
| `user_0001.log` | `ForcedClose` | 1건(13:58:00, 위 4번), `AbnormalClose` 는 클라이언트 종료 흔적(8회) |
| `workmanager_0001.log` / `HACK_0001.log` | ForcedLogOut·Hacking Suspect | 이번 부팅 0(04:22, 12:17 의 오래된 줄만) |
| `db_0002.log` | `DB Execute failed` | 22건 전부 `SetGiftState`(위 1번) |
| 에이전트·CenterServer db/error 로그 | 새 오류 | 0 |

## 시험 값 복원 (`verify-20261125\s10restore.py`, 서버 정지 후, `pretest-db.txt`→`restored-db.txt` diff)
- 12579·12585·12690 레벨·경험치·소지금·RP·마일리지·시작 위치, 차량 34079·34085·36420, `RAY_CashBalance`(42576=900, 42596=2000, 42577 행 삭제), `RAY_CashLog` 74·75 삭제, `RC627_QuestLog`/`ObjectiveLog` 94~96 삭제, 12585 인벤토리 새 행 8개(1273108~1273115, 레벨업 보상) 삭제 → 시험 전과 같음.
- **복원 안 된 차이 1건**: 12585 의 인벤토리 행 수가 시험 전 6 → 지금 5. 시험 전 있던 행 하나가 시험 중(경매 하니스 또는 레벨업 보상 처리)에 사라졌고 어떤 행인지 시험 전 목록을 안 떠서 모른다. 최대 InventoryItemIDX 1273068 은 남아 있음.
- 9차에서 남은 것(6724 가 12585 로 이동 등)은 그대로. 경매 시험이 만든 listing 65 는 시험 하니스가 자체 정리.
- `MissionOJTList` 종류 30 행 3개는 건드리지 않음(그대로 있음).

## 정리 상태
`rc627server.exe --stop` → 종료, `--status` 7종 전부 미기동, tasklist 에 Server/Agent/Raycity 없음, 내 하니스 파이썬 모두 종료. 이전부터 있던 frida bridge-service 파이썬(PID 3108, 21800)과 LocalDB `sqlservr`(PID 5368, 런처가 기동)은 건드리지 않음. 서버 프로세스 Frida 0.

## 파일
- 새 하니스/스크립트(`verify-20261125\`): `s10snap.py`, `s10q.py`, `s10evt.py`, `s10restore.py`; `sql-pipe.txt`(WORK 루트)를 현재 LocalDB 파이프 `LOCALDB#B1AB7E8A` 로 갱신.
- 시험 폴더: `native-stage10-live-1`(런처 출력, `pretest-db.txt`, `posttest-db.txt`, `restored-db.txt`), `-q1`(딜러·퀘스트), `-m1`(종류 30 미션), `-m2`(일반 미션), `-r1`(2클라 필드·레이스), `-chat`, `-auc`.
- 캡처(`verify-20261125\shots\`): `s10-field-a/b.png`, `s10-q-questlog.png`, `s10-e-after-accept.png`, `s10-e-after-talk.png`, `s10-e-enter-talk.png`, `s10-c-after-talk6200.png`, `s10-c-after-start.png`, `s10-c-eat-done.png`(전체지도가 열려 있음), `s10-d-after-start.png`(뉴스 창), `s10-d-marker.png`, 레이스 결과 `s9q4-race1-result-*` 가 아니라 이번 것은 `s9q4-race1-result-*.png` 이름으로 덮어써졌다(스크립트 상수; 9차 파일을 덮어씀).
