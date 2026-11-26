# native627 12차 실기 검증 (2026-11-25 15:35-17:12): GS 0.13.1-round10b, 서버 Frida 0, 클라이언트 측 Frida만

판정: **부분 통과.** 럭키 스팟 위치(차선 위, 약 1 m)·실제 주행으로 먹기·보상, 아이템 줍기 6200 의 NPC 대화 → 자체 MqAccept/MqStart → 실제 주행으로 300점 → McObjectiveSuccess → **자체 MqSuccess** → MrSuccess, 본인 확인(정상 통과 / 남의 행 차단 + dropped 로그 / DB 불변), 회귀(2계정·필드 171초·채팅·레이스 완주)는 실기 확인. 서버 결함으로 확정된 것은 없고, 관찰 3건(아래). 미검증: 럭키 레인 이벤트 상태, 스팟 8곳 이상 화면 판정(6곳만), 터널 근처, 6201 언덕 구간 먹기, 6202·627100019 NPC 대화, 단축키·빙고 UI 경로, 연속 3개 먹기, G 전부.

표기: 자체 = 클라이언트가 스스로 보낸 패킷(`tx`), 주입 = 하니스가 클라이언트 송신 함수로 보낸 것, 화면 = D3D9 백버퍼 캡처(`verify-20261125\shots\s12*.png`, 직접 열어 봄), DB = 시험 중 SELECT. 주행 = 클라이언트 쪽 Frida 로 키보드 입력만 흉내(`s11drive`/`s12lib.py drive_speed`), 패킷·McEvent 주입 없음.

## 환경
- 서버: `rc627server.exe` 1회 기동(15:35:5x, 16:3x 이후 `--stop`), 7종 준비, GS PID 17092 가 끝까지 생존. 클라이언트 `Raycity627KR-multi.exe`(`multi-a627-client`), 계정 testuser(12579) / testuserkr(12585).
- 하니스(새 파일, `verify-20261125\`): `d12.py`(= d9.py 에서 수신 words 24→130 만 바꾼 사본), `s12lib.py`, `s12lucky2_cmd.py`, `s12run2.sh`, `s12setpos.py`, `s12startpos.py`, `s12spots.py`, `s12chain.py`, `s12crop.py`, `s12prep.py`, `s12prep2.py`, `s12restore.py`. 시험 폴더 `native-stage12-*`, 로그 `native-stage12-live-1\`(`gs-stage12.log` = 이번 부팅 GS 로그 사본).
- 시험 도구 한계: 키보드 주행이 느리고 부정확(차선을 못 맞추면 막힘·후진 반복). "먹기 실패"는 대부분 이 때문이며 서버 판정과 구분해 적었다. 캐릭터 시작 위치는 DB `StartPos` 를 넣으면 그 근처 배치점으로 스냅된다(8~480 m 어긋남).

## 항목별 판정
| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A1 | 7종 준비, 패치 실패 0 | 실기 | 통과 | `launcher1.out`: 7종 준비됨. `rc627_gs.log` 6366행 `rc627gs ready: 150 patches applied`, `patch fail`·`expect FAIL` 0. `rowowner: 6 handlers ask RAY_RowOwner`, switches 에 `row_owner=1 row_owner_enforce=1`, `eat item: MissionEatItem.txt: 4 definition(s) of the file, 0 built-in left; default 48 spots, target 300 (of the file)` |
| A2 | 새 .dmp 없음 | 파일 | 통과 | `server\GameServer\*.dmp` 15 → 15. 이번 부팅 `ForcedClose`·`hack suspect`·`position hack suspect`·`DB Execute failed`·`call failed` 0, `not checked` 0 (`gs-stage12.log`) |
| B1 | DB 스팟 246행 z = 1.00, x·y 가 차선 위로 재적재됨 | DB | 통과 | `LuckySpotList` Int1 6270101..346 중 `% 1.00` 246행(`s11sql.py`) |
| B2 | 로그인 때 받는 PcAddLuckySpot 의 z = 1.0, 좌표가 DB 행과 일치 | 실기(수신 패킷) | 통과 | 11개 로그인의 `actives.json` 115 원소: z 전부 1.0, DB 행과 불일치 0, 서로 다른 DB 행 35개. 첫 로그인(b1) 원소 3개 직접 디코드: (-20.45, 42.09, 1.0)=6270151, (-291.42, 367.01, 1.0)=152, (-172.41, 275.76, 1.0)=153 |
| B3 | 스팟이 도로 면 위 약 1 m, 차가 지나갈 수 있는 차선 위에 보임 | 실기(화면) | 부분 통과 | 아래 스팟별 표. 6곳 화면 판정 모두 "노면 위 차선, 약 1 m, 공중·지붕·나무·고가 위 아님". 8곳 미달 |
| B4 | 실제 주행으로 먹힘(먹기 패킷·보상·GS 로그) | 실기 | 통과 | 자체 `GoqEatLuckySpot`(tx) → `PcUpdateMoney`(소지금 증가) → `PcDelLuckySpot` → 약 11 초 뒤 같은 스팟 `PcAddLuckySpot` 재생성. 5건: 151(b1 156.8 s, n2 127.5 s), 229(n1 63.2 s), 228(n1 82.9 s), 213(n4 57.3 s), 172(p1 113.3 s). GS 로그에는 럭키 스팟 먹기 줄이 없어 GS 쪽 증거는 응답 패킷뿐 |
| B5 | 연속 먹기 시 시간/거리 비율 검사 | 실기 | 부분 통과 | 229 → 228(직선 66 m, 19.7 s, >30 m 이라 비율 검사 대상) 둘 다 보상. 거부 0. 3개 연속은 못 함 |
| B6 | 럭키 레인 이벤트(20:00~20:59) 상태 | – | **미검증** | 시험 시각이 15:35~17:12 라 이벤트 시간 밖. 상시 스팟만 봄. event.xml 은 건드리지 않음 |
| C1 | 6200 NPC 대화·수락 UI | 실기(자체)+화면 | 통과 | NPC (-65.59,-41.15)에서 `MrTalkNpc` → 자체 `MqMakeMission` → `MrMakeMission`, 수락 창 `s12-missioneat-c1-at-npc2.png`. 수락 제한 시간이 끝나 자체 `MqAccept`(accept 1) 송신(`gs-stage12.log` 16:20:23 `MqAccept converted 85 -> 17 bytes (mission 9, accept 1)`). 6201 NPC 도 같은 방식으로 창이 뜨고 "거절" 클릭 = 자체 `MqAccept`(accept 0) (`s12-npc-6201.png`) |
| C2 | GS 수락 줄 | 로그 | 통과 | `eat item: mission 9 (definition 6200) objective 0: 48 spot(s), target 300, style 0 (own definition), id salt 1` (16:20:22), 6201 도 `mission 10 (definition 6201) … 48 spot(s) … (own definition)`. `default`·`built-in` 줄 없음 |
| C3 | MrMakeMission 48지점 → 클라이언트 정상 | 실기(화면) | 통과 | 수락 뒤 자체 `MqStart`(139.8 s) → HUD "0/300", 도로 위 녹색 꾸러미가 차선을 따라 줄지어 보임(`s12-missioneat-c1-started.png`, `-drive-12.png`: 노면 높이, 차선 위) |
| C4 | 실제 주행으로 먹어 300점 | 실기 | 통과 | GS `team total 300, target reached` (16:37:48) = 지점 3 번에서. 총 3회 주행(1회 4점 단위로 느림 → 속도제한 제어로 교체, 2·3회로 놓친 지점 회수). 자체 `McEvent` 송신 다수(주입 아님), McEatItemPoint 수신. 폭탄 3개를 밟아 -60 |
| C5 | McObjectiveSuccess → 자체 MqSuccess → MrSuccess | 실기 | 통과 | `cmd09.out`: `McObjectiveSuccess` → `tx MqSuccess`(자체) → `MrWaitSuccess` → `MrSuccess` 같은 프레임 1181.5 s. 화면 "미션 성공! 차량 경험치 +6 exp"(`s12-missioneat-c1-after-pass3.png`). DB `RC627_MissionLog` 22번 행: 6200, 결과 2, 등급 4, S_CarEXP 6 |
| C6 | position hack suspect 0건 | 로그 | 통과 | `gs-stage12.log` 0건. 다만 소요 1,041,777 ms(약 17분)로 끝났는데 시간 초과 실패가 없었다(관찰 2) |
| C7 | 6201 언덕 구간 | – | **미검증** | 수락 창까지만 봄(거절) |
| D1 | 정상 사용: `dropped` 0 | 실기 | 통과 | 선물 목록 열기: 클라이언트 자체 `PqSetGiftState` → DB 66번 3→2. 우편 열람·삭제 UI: 자체 `PqSetMailState` → `PrSetMailState`. 주입 own 행: 우편 읽기(73: 1→2)·삭제(75: 1→0)·첨부 조회·선물 상태·단축 슬롯 삭제(11823 삭제됨)·빙고 카드 삭제 모두 응답/동작, `security:` 줄 0 (`cmd14.out`) |
| D2 | 남의 행 번호 주입 → 무시 + dropped 로그 + DB 불변 | 실기(주입)+DB | 통과 | 12579 연결로: `PqSetMailState`{54,0}, `PqGetAttachItem`{55}, `PqSetGiftState`{75,0}, `PqDelShortcut`{11762}, `PqDeleteBingoCard`{31}: 응답 0, DB 전후 동일(`db-diff {}`), 로그 `security: PqSetMailState #1 dropped (network id 42576, character 12579, row 54 of kind 1 belongs to character 12585)` 등 5줄(종류 1·1·2·3·4, 소유자 12585·12585·12585·294·12585) |
| D3 | 없는 행 번호 | 실기(주입) | 통과 | `PqSetMailState`{2000000000,0} → `PrSetMailState`(580 식 응답), 로그 없음 |
| D4 | `not checked` | 로그 | 통과 | 0줄 |
| D5 | 차량 이름 변경(로그만), `row_owner_enforce=0` | – | **미검증** | 시험 안 함 |
| E1 | 미션 NPC 6200 위치 | 실기(화면) | 통과 | (-65.59,-41.15) 에서 차선 가장자리·흰 실선 옆에 서 있고 대화됨(`s12-missioneat-c1-at-npc2.png`, `-started.png`) |
| E2 | 6201 | 실기(화면) | 통과 | (31.0,33.42) 도로 가장자리에 서 있고 대화 창 열림(`s12-npc-6201.png`) |
| E3 | 6202 | 실기 | **미검증** | 7 m 앞까지 가서 대화 없음, NPC 가 화면에 안 보임(`s12-npc6202-at-npc.png`). 이유 불명(하니스 정차 위치 또는 아래 관찰 1) |
| E4 | 627100019 | 실기 | **미검증(관찰 1)** | 근처에서 로그인하면 이 NPC 가 오지 않음 |
| F1 | 로그인 2계정 | 실기 | 통과 | 12579·12585 `PrUserLogin`·`PrEnterField` 각 1, 동시 접속 확인(`native-stage12-chat\multiplayer-verification.json` overlap 12.1 s, `native-stage12-f1\cmd01.out`) |
| F2 | 필드 3분 | 실기 | 통과 | 두 클라이언트 필드 171 s 유지, detached [false,false], 스크립트 오류 0 |
| F3 | 채팅 | 실기 | 통과 | 일반 2건·귓속말 2건 submitted/received/display 모두 true(`multiplayer-verification.json`) |
| F4 | 레이스 1회 완주 | 실기(주입 체크포인트) | 통과 | 체크포인트 29×2 송신(주입, `relay=True`), 응답 58/58, `PcRaceHackSuspect` 0, 양쪽 `PrRaceGoalIn`·`PcRaceFinishCountDown`·`PcRaceVictoryInfo`·`PcRaceResult`·`PcUpdateMoney`(`native-stage12-f1\cmd02.out`). 주행 자체는 하지 않음 |
| G | 보상 선택 꺼진 방, 룬 제거, 매치 참가, 유형 10 인벤토리 UI, 딜러 창 퀘스트 이름 | – | **미검증** | 시간 부족 |

## 럭키 스팟별 판정 (화면 캡처를 직접 열어 판정, 지면 높이는 `s12spots.py` 의 road_kr 차선 높이)
| 스팟 ID | 타일 | 지면 | 경사 | 위·아래 다른 층 점 | 지형 | 캡처 | 화면 판정 | 먹기 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 6270229 | (988,1010) | 102.87 | 4.2% | 4 | 남산 쪽 산길 | `s12-luckyspot-6270229-a/b.png` | 노면 위, 반대편 차선 가장자리 옹벽 옆, 1 m 안팎. 차량 위 높이 이상 아님 | 먹음(63.2 s) |
| 6270228 | (988,1010) | 98.51 | 5.2% | 40 | 산길·고가 근처 | `…6270228-a.png` | 커브 노면 위 코인(좌측 가장자리) | 먹음(82.9 s) |
| 6270222 | (987,1011) | 42.95 | 0.5% | 46 | **고가 교각 바로 아래** 차도 | `…6270222-b.png` | 교각 아래 차선 위 노면 높이. 고가 위로 뜨지 않음 | 못 먹음(주행 오차) |
| 6270213 | (1002,1000) | 21.62 | 5.7% | 3 | 평지에서 오르막 | `…6270213-a.png` | 차선 위 노면 높이, 앞쪽에 보임 | 먹음(57.3 s) |
| 6270172 | (1000,999) | 26.44 | 8.9% | 0 | 가장 가파른 언덕 | `…6270172-b.png` | 노면 위, 땅에 묻히지 않음 | 먹음(p1 113.3 s). 앞서 2.1·2.6 m 비켜가서 2회 못 먹음 |
| 6270143 | (999,999) | 23.09 | 1.1% | 0 | 가로수 길 평지 | `…6270143-b.png` | 연석 옆 차선 노면 위 1 m 안팎, 선명 | 못 먹음(2.0 m 비켜감) |
| 6270151 | (999,1000) | 21.13 | 0.5% | 0 | 시작 근처 교차로 | `…6270151-a/b.png` | **판정 불가**(b 는 먹기 직전 불꽃, 코인 안 보임) | 먹음 ×2(b1 156.8 s, n2 127.5 s) |
| 6270112 | (998,998) | 36.10 | 4.8% | 0 | 언덕 | `…6270112-a/b.png` | **판정 불가**(로그인 뉴스 창이 화면을 가림) | – |
공중·지붕·나무·고가 위에 뜬 스팟: **본 것 중 0개**. 보지 못한 스팟은 판정 없음(활성 스팟은 접속 때마다 타일 그룹에서 일부만 오고, 이번 부팅에서 본 서로 다른 행은 35개). 터널 근처 스팟은 후보(6270298/299)가 있었으나 그 위치에서 로그인하면 퀘스트 컷신(샤오팡 "집에 못 들어갈 줄 알아!")이 걸려 차가 움직이지 못해 못 봄(`s12-lk-n3-login.png`).

## 결함·관찰 (치명도 순)
1. **관찰(중간, 기존): 미션 NPC 행의 타일 열이 좌표와 안 맞는다.** `GameDefinition.dbo.RC_GetRegenPosList` 627100001~047 은 전부 `unknow3/unknow4 = 999/1000`(이동 전 백업 CSV 도 같음)인데 좌표는 여러 타일에 걸쳐 있다. 일반 NPC 는 좌표의 타일과 같다(예: PositionId 219 = 992/1011, 좌표 (-3669.5,6006)). 실기: 원점 근처에서 로그인하면 `PcAddNpc` 24개 목록에 (-3643.36, 5983.58, 44.4) = 627100019 가 들어 있지만(`native-stage12-c1\client-a.ndjson` 18.6 s), 그 근처(타일 992/1011)에서 로그인하면 `PcAddNpc` 가 1개((-3669.5,6006.0,42.31) = 일반 NPC 219)뿐이고 627100019 는 오지 않는다(`native-stage12-e1\client-a.ndjson`, 화면에 NPC 없음 `s12-npc627100019-at-npc.png`). 원점 타일에서 로그인한 뒤 멀리 간 경우 NPC 객체가 유지되는지는 못 봤다. 같은 이유로 6200 NPC(타일 999/999)도 타일 999/1000 에서 로그인해야 온다. 원인은 타일 열이라는 추론(미확정). 재현: 12579 StartPos 를 (-3640,5984)로 두고 로그인 → PcAddNpc 확인.
2. **관찰(낮음): 아이템 줍기 미션에 시간 제한이 없다.** `native-missioneat-positions.md` 는 제한 300초라 쓰지만 이번 6200 은 약 17분(Duration 1,041,777 ms) 뒤에도 McFailed 없이 성공, HUD 에도 타이머 없음. 원본 규칙은 미상이라 결함 단정은 안 함.
3. **관찰(낮음): `PqDeleteBingoCard` 본인 카드 삭제 후 `RC627_PlayerBingoCard` 행 목록이 안 바뀜.** 응답(`PrDeleteBingoCard [0x0, 0x1e]`)은 왔고 `security:` 로그 없음(본인 확인 통과). 카드 행의 CardState 변경 여부는 안 봤고 `DeleteBingoCard` 프로시저는 이 DB 에 없다(정의 NULL) → 의미 미확정. 본인 확인 항목과는 무관.
4. 하니스 한계(서버 결함 아님): 로그인마다 "레이시티 뉴스" 창이 떠 화면을 가림(`(787,592)` 클릭으로 닫음), 11차에서 피하라 한 `0xC7CDB3`/`0xC7CEAD` 훅은 걸지 않았고 클라이언트 접근 위반 없음.

## 시험 중 DB 에 쓴 행과 복원 (`s12restore.py`, 끝에 실행)
- 만든 행: `RC627_Mail` 73·74·75(12579, 삭제함), `RC627_PlayerBingoCard` 30·31(삭제함), `RC627_MissionLog` 22(삭제함).
- 바꿨다 되돌림: `RC627_StockGift` 66(1→3→2→1), 67(변경 없음, 1 로 재설정), 단축 슬롯 11823(주입으로 삭제 → 같은 값으로 `IDENTITY_INSERT` 재삽입), `RC_CharacterInfo` 12579·12585(소지금·마일리지·RP·시작 위치를 시험 전 최고 사양 값으로), `RC_CarInfo` 34079·34085(경험치·마일리지).
- **남은 것**: 레이스로 생긴 `RC_CarInventoryList` 유형 10 행(43908 = 12579, 43909 = 12585)과 레이스 결과 기록 행은 지우지 않았다. 최고 사양(레벨 50·차량 200·소지금 1억)은 그대로. 선물 74(12585)는 시험 전부터 3.
- 스팟 먹기 보상으로 늘어난 소지금(+수십)은 위 복원에서 1억으로 되돌림.

## 정리 상태
`rc627server.exe --stop` → `--status` 7종 전부 미기동, SQL 중계 닫힘. 클라이언트(`Raycity*`) 프로세스 없음, 내 하니스 파이썬 종료. 이전부터 있던 frida bridge-service 파이썬(PID 3108, 21800)과 LocalDB `sqlservr`(PID 21724)는 건드리지 않음. 새 .dmp 0. `server\`·DB 프로시저·정의·`event.xml` 변경 없음(새 파일은 `verify-20261125\`, `native-stage12-*` 에만).

## 파일
- 보고: `verify-20261125\native-stage12-live.md`. 캡처 74장 `verify-20261125\shots\s12-*.png`(럭키 `s12-luckyspot-*`, `s12-lk-*`, 미션 `s12-missioneat-*`, 본인 확인 `s12-rowowner-*`, NPC `s12-npc*`).
- 근거 로그: `native-stage12-live-1\gs-stage12.log`, `native-stage12-n1\`(229·228), `-n4\`(213), `-n5\`(222), `-p1\`(172·143), `-c1\`(미션·본인 확인, `cmd14.out`), `-e1\ -e2\`(NPC), `-f1\`(레이스), `-chat\`(채팅), 각 폴더 `client-a.ndjson`·`actives.json`·`progress.log`.
