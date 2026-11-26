# native627 14차 실기 검증 (2026-11-25 19:42-20:50): GS 0.15.0-round12 (4DEF5BEC…), RA 0.5.0 (6AFE270B…), 서버 Frida 0, 클라이언트 측 Frida만

판정: **텔레포트 구현 성공(방식 A·C 모두 동작). 아이템 줍기 6200(폭탄 모양·-20·성공·보상·300초 실패), 일반 계정 미션 성공 채팅, PC방 계정(1.2배·보너스 줄), 목적지 미션 240·241·2, 미션 1(안티치트 켬·끔 모두), 안티치트 켠 상태의 거리 규칙(양방향), 레전드 날개 3단계, 럭키 스팟 12/12, 레이스 완주는 실기 확인. 서버 결함으로 확정된 것 없음. 급정지 스킬·빙고·딜러 퀘스트·6201/6202·NPC 가시성·럭키 레인 비·캐릭터 610은 미검증.**

표기: 화면 = D3D9 백버퍼 캡처 `verify-20261125\shots\s14*.png`(직접 열어 봄). 주입 = 하니스가 보낸 패킷(레이스 PqRaceCheckPoint·PqRaceGoalIn만; 그 밖의 미션 패킷은 전부 클라이언트 자체 송신). 하니스: `verify-20261125\s14tp.py`, `s14lib.py`, `s14wings.py`, `s14crop.py`, `s14run.sh`(d13.py 재사용). 로그: `native-stage14-live-1\`, 명령 로그 `native-stage14-*\cmd*.py/.out`.

## 0. 텔레포트 (첫 과제) — 동작 확인
- 구현: `s14tp.py` `teleport(c,x,y,z,method='A'|'C',snap,load,yaw,wait)`. 게임 스레드 `0xB361E2` 진입 훅 안에서 요청 실행. 방식 A = `0xB3AC1D`(지면 레이캐스트, 결과 z = 지면+1.0, 마일리지 안 잡힘), 방식 C = `0x6EB4CF`(z 그대로). 먼 곳은 `load=True`로 `0xA935A3` 선적재. 회전은 기본 현재 행렬 유지, `yaw`를 주면 z축 회전 행렬.
- 동작 확인(실기): 12579 (-5.90,5.56)에서 A로 (-35.9,5.56) → `0x6F23CB` 위치 (-35.90,5.56,21.51), 화면 장면·미니맵 변경(`s14-tp-before.png` → `s14-tp-after-A.png`). 540 m 먼 곳(444.85,157.90)·(-576,-74)·(194,-475)까지 `load=True` A로 이동해 도착 판정 통과. 서버가 받은 위치: 목적지 미션 도착 McEvent가 GS에서 `MrSuccess`까지 처리됨(위치는 클라이언트 McEvent 좌표로 전달). 전역 `0x118DA98 == ScPlayCar+0x74`도 같음(`gptr`: 둘 다 0x2a7dee30).
- 회전 규약: `yaw`로 만든 행렬 `[c,-s,0; s,c,0; 0,0,1]`에서 **차가 목표 방향 atan2(dy,dx)를 보려면 yaw = atan2(dy,dx)+90°** (폭탄 앞 4방향 캡처로 확인, `s14-m1-bomb-yaw1.png`에서 도로 앞쪽을 봄).
- **명세와 다른 점**: (1) `DeRigid+0x238` 위치 읽기는 이 클라이언트에서 0을 돌려줌(스냅샷 pos가 0). 위치는 `0x6F23CB` 값(`pos(a)`)으로 확인한다. (2) **방식 C도 GS 쪽 마일리지가 안 잡혔다**: 안티치트 켠 상태에서 6200을 C 도약 18회(약 1 km 이동)로 시도하자 GS `position hack suspect!! … Dest Mileage:5374, Start Mileage:5374 - Mission id: 6200`(미션 55, MissionLog 55 결과 1, 마일리지 0). 명세 1.4의 "C는 마일리지에 잡힘"은 틀렸다(원인 미규명: `0xB3B4CF`의 `v75≠0` 조건 추정). 실제 주행은 잡힘(아래 E, 6200 922 m). (3) 아이템은 **지점 위에 바로 놓아도 먹힌다**(방식 C, 48지점 중 시도한 20여 곳 전부).
- 하니스 관찰: 로그인 3초 뒤(캐릭터 12669 e1) `load=True` A 직후 클라이언트가 `0x69af6c`(읽기 0x70) 접근 위반으로 종료(`native-stage14-e1\client-a.ndjson`, 덤프 없음, GS AbnormalClose). 같은 호출을 로그인 8~12초 뒤에는 수십 회 문제없이 썼다(재현 0/수십). 하니스 조건(로그인 직후)으로 추정.

## 항목별 판정
| 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- |
| A 기동: 7종 준비, 패치 실패 0, GS `TEST MODE … (18 sites)`, RA `(4 sites)`, 새 .dmp 없음 | 실기+로그 | 통과 | `native-stage14-live-1\launcher1.out`; `rc627_gs.log` 19:42:13 `TEST MODE … 18 sites`, `ready: 176 patches applied`; `rc627_ra.log` `4 sites`, `30 patches`; `patch fail` 0; .dmp 15(GS)·15(합 30) 그대로. 안티치트 켠 재기동(20:32)은 `160 patches`, TEST MODE 줄 없음 |
| B 6200 폭탄 모양·감점 글꼴 | 실기(화면) | 통과 | `s14-m1-bomb-yaw1.png`: 도로 위 검은 둥근 폭탄 모델(꾸러미 주황 상자와 다름, `s14-g-spot00-before.png`) + 위에 분홍 `-20`. `MissionEatItem.txt` 6200 블록 종류 2가 10개(48지점 중 10번째마다). 10개 전부 화면 확인은 안 함(1~2개 캡처) |
| B 폭탄 먹기 -20, HUD 점수 | 실기(화면+로그) | 통과 | 점수 10에서 폭탄: 화면 `-20` 터지는 별 모양(`s14-m1-bomb-eaten-a.png`), HUD 10→0, 얼굴 슬픈 표정. GS `spot 2: -10, team total 0`(0 미만으로 안 내려가므로 실제 차감 10, 표시는 -20). 점수 0에서 폭탄(spot 7): 화면 `-20` 뜸(`s14-m1-bomb2-eaten-a.png`), HUD 0 유지, GS `+0` |
| B 좋은 아이템만 텔레포트 → 300점 → McObjectiveSuccess → 자체 MqSuccess → MrSuccess | 실기 | 통과(안티치트 끔) | 방식 C로 지점 위에 직접 18곳 1.4 s 간격: 310점(연속 combo 18) → McObjectiveSuccess·자체 MqSuccess·MrSuccess(`native-stage14-m1\cmd08.out`). 안티치트 켠 상태는 아래 E |
| B 보상 12669: S_EXP·S_Money > 0, 채팅 줄 | 실기(화면+DB) | 통과 | MissionLog 34: 6200 결과 2, S_EXP 6, S_CarEXP 8, **S_Money 537**; 소지금 100,003→100,540; 채팅 "미션 성공!/<레이서 경험치>: +6 exp/<차량 경험치>: +8 exp/<획득한 레인>: +537 레인"(`s14-m1-success-chat.png`) |
| B 300초 초과 실패 | 실기 | 통과 | 수락→MqStart 후 300 s: 자체 McTimeout → McFailed, GS `McTimeout (limit 300000 ms): team failed, mission state 4 -> 5`, MissionLog 35 결과 1, 서버 생존 |
| C 일반 계정 미션 성공 채팅: PC방·뻥튀기 문구 없음 | 실기(화면) | 통과 | `s14-m1-success-chat.png`(6200), `s14-d-m2b-arrived.png`·`s14-e-offer-now.png`(미션 2·1): "<PC방 보너스를 받았습니다>"·뻥튀기 문구 없음 |
| C PC방 지정 계정(`[pcbang] logins=nativetest1`): 보너스 줄·1.2배 | 실기(화면+DB) | 통과 | 미션 241: 일반 164 레인·EXP 5 → PC방 **196 레인(=164×1.2)·EXP 6**, 채팅 "<PC방 보너스를 받았습니다>"(`s14-c-pcbang-success-chat.png`), MissionLog 47. 로그인 시 채팅 "레이시티 PC방입니다. (남은 시간: 1440분)", HUD "PC BONUS" 아이콘, SP 110/110(`s14-c-pcbang-hud.png`); 수신 `PcUserInPcBang{1,1440}`, `PcUpdateSkillUsing` 1건. ini는 로그인마다 읽힘(GS 로그 "read at every login") |
| C 버프 칸 "PC방 혜택" 아이콘 | 실기(화면) | 미검증 | 캡처에서 버프 칸 아이콘을 찾지 못함(HUD 우하단은 PC BONUS·BONUS TIME 아이콘만). 605가 `PcUpdateSkillUsing`에 들어갔다는 것은 GS 로그 `skill 605 has a definition row`로만 확인 |
| D 목적지 240 | 실기 | 통과 | MrAccept 방식 2·120000 ms, HUD 카운트다운(`s14-d-m240-hud2.png`); 도착점으로 A 텔레포트 → 자체 McEvent → McObjectiveSuccess → 자체 MqSuccess → MrSuccess, MissionLog 46: **S_Money 113**, EXP 3 |
| D 목적지 241 | 실기 | 통과 | MrAccept 방식 2·120000, 텔레포트 도착 → MrSuccess, MissionLog 39: **S_Money 164**, EXP 5(`s14-d-m241-hud.png`) |
| D 새로 채운 미션 2 "지름길 아저씨" | 실기(화면+DB) | 통과(문구 어색) | MrAccept +32=2, +36=120000, HUD 01:59.92 + HP바 375/750(`s14-d-m2-hud.png`), 수락 직후 MqGiveUp 없음(두 번 수락·성공), 도착 → MrSuccess·EXP 6·**S_Money 152**·"EXCELLENT"(`s14-d-m2b-arrived.png`). 화면 관찰: 수락 대화창 본문이 이름과 같은 "지름길 아저씨" 한 줄, 목표란이 비어 있음(`s14-d-offer1.png`는 덮어써졌으니 `s14-d-giveup-dialog.png` 전후 캡처 대신 `s14-m1-state2.png`류 참고 불가 — 본 것만 기록; 590 원본 문구 그대로, 한국판 문구와 맞는지 미확인). 미션 3~7은 시험하지 않음 |
| E 미션 1 성공(안티치트 끔) | 실기+DB | 통과 | 5회 연속 MrSuccess(수락 4.5 s 뒤), MissionLog 40·44·45: 결과 2, EXP 1, S_Money 0, `s14-e-offer-now.png`(대화창)·`s14-e-offer-None.png`(GREAT) |
| E 미션 1 성공(**안티치트 켬**, 새 거리 규칙) | 실기+로그 | 통과 | `anticheat=1` 재기동(20:32): MrSuccess 4.5 s, GS `mission mileage: mission definition 1 needs 0.0 m (580 rule: 300.0 m …)`, MissionLog 50 결과 2 |
| E 목적지 거리 규칙(안티치트 켬): 부족하면 실패·충분하면 성공 | 실기+로그+DB | 통과 | 240 두 번: 197 m 주행 후 도착 → McFailed, `workmanager`·GS `position hack suspect!! … Dest Mileage:5059, Start Mileage:4862 - Mission id: 240`(서식이 int64로 정상 표시), MissionLog 53 결과 1·Mileage 197; 315 m 주행 후 도착 → MrSuccess, MissionLog 54 S_Money 113·Mileage 315. A 텔레포트만(마일리지 0)으로 도착 → McFailed(MissionLog 49) |
| E 6200(안티치트 켬) | 실기+DB | 통과 | 실제 주행 40 s(≈700 m)+지점 텔레포트 → MrSuccess, MissionLog 56: 마일리지 922, S_Money 537. C 도약만(마일리지 0) → McFailed(위 0절) |
| F 레전드 날개 1/3/5대 | 실기(화면)+수신 | 통과 | 12579에 CarID 2001~2005를 1→3→5대(`RC_CarInfo`, 행 36487~36491, 모델 행 36407을 본뜸). `PcCharacterLegendPoint{12579, 1/3/5}` 수신. HUD 날개: 1대 금색 작은 날개, 3대 은색 날개, 5대 노란 큰 원형 날개(`s14-wings-1.png`, `-3.png`, `-5.png`, 비교 기준 날개 없음 `s14-wings-0-ref.png`; 전체 캡처 `*-full.png`) |
| F 캐릭터 610 로그인 | – | 미검증 | 시간 부족 |
| G 럭키 스팟 8곳 이상, 연속 3개 | 실기 | 통과 | 활성 30곳 중 12곳을 A 텔레포트로 연속 방문: 12/12 `GoqEatLuckySpot` 송신(`native-stage14-m1\cmd37.out`). 화면 판정은 `s14-g-spot00-before.png`(도로 위 약 1 m 주황 상자)·`s14-g-spot05-before.png`(파란 캡슐) 2곳만 열어 봄. 나머지 10곳은 먹힘만 확인 |
| H HUD 레벨 50 vs 레이스 방 목록 | 실기(화면) | 통과 | HUD 50(`s14-h-hud-a.png`), 레이스 방 슬롯 두 명 모두 레벨 50(`s14-h-room-b.png`) |
| H 빙고 카드 삭제 후 재접속 목록 | – | 미검증 | 시간 부족 |
| H 급정지 스킬(단축키) 서버 응답 | 실기 | 미검증 | 12579 단축키 칸에 스킬 2개가 있고 아래 키 두 번(3가지 간격)·숫자 키 1·2를 보냈으나 `PqUseSkill`류 송신 자체가 없었음(`native-stage14-w5b\cmd03~05.out`). 하니스 키 입력이 스킬 단축키로 처리되지 않는 것으로 보이며 서버 응답은 못 봄 |
| I 로그인 2계정·레이스 완주 | 실기 | 통과 | 12579·12585 동시 로그인·필드 입장, 레이스 방 생성·참가·시작, 5랩 체크포인트 58/58 응답, 해킹 의심 0, 1·2위 PrRaceGoalIn·PcRaceResult·PcRaceRankResult(`native-stage14-r1\cmd01.out`, 체크포인트·골인은 **주입**). RA 로그 `goal_in: #1 character 12579 accepted`, `race_result … rank=1/2`. 이 시험의 간격(1.6 s)은 속도 검사 면제 여부를 가리지 못함. "RA 안티치트 끔" 증거는 기동 줄 `(4 sites)`뿐 |
| I 채팅 | – | 미검증 | 시험하지 않음 |
| J 럭키 레인(20:00~20:59) | 실기(화면) | 미검증(부분) | 20:36 로그인에서 `PcUpdateLuckyRainEvent`(w0=513) 수신, GS `lucky rain initial sync queued`. 20:41 캡처에 비·날씨 변화 없음(`s14-j-luckyrain-eat.png`), 스팟 먹기 때 보상 패킷도 안 옴(해당 스팟은 이전에 먹은 것일 수 있음) |
| J 6201·6202, 딜러 퀘스트, NPC 627100019·627100047 | – | 미검증 | 시간 부족 |

## 결함·관찰
1. **결함 없음(서버)**. 시험 중 GS·RA 종료 없음, 새 .dmp 없음(GS 15 → 15, 전체 30 → 30), `0xC0000409` 없음.
2. 명세 오류(하니스): 방식 C가 GS 마일리지에 안 잡힘(위 0절). `harness-teleport-and-eat.md` 1.4·2.1·6절 보정 필요.
3. 하니스 한계: 로그인 3초 뒤 텔레포트 직후 클라이언트 접근 위반 1회(서버 무관으로 추정, 재현 안 됨).
4. 관찰(낮음): 미션 수락 대화창이 15 s 지나면 자체 MqAccept(accept=0)를 보내고 GS는 MrAccept를 안 보낸다(GS 로그 `MqAccept converted … accept 0`, 거절로 처리되는 것으로 보임; 클라이언트 설계 동작으로 추정). 수락은 버튼 클릭 또는 Enter 한 번 더로 한다.
5. 관찰(낮음): 6200 300초 초과 실패 뒤 클라이언트에 "해당 미션을 재도전 하시겠습니까?" 팝업이 뜨고(캡처 `s14-d-offer1.png`는 같은 이름으로 나중에 덮어써 이 팝업이 아님; 팝업은 본 것만 기록), 버튼을 누르자 새 6200 미션(미션 56)이 바로 만들어져 시작됐다. 어느 버튼이 눌렸는지 불확실.
6. 관찰: 미션 2의 수락 대화 본문이 이름과 같은 한 줄이고 목표란이 비어 있다(위 D). 미션 1 보상은 EXP 1·돈 0(정의 값).
7. 관찰: 폭탄 -20이 점수보다 크면 GS는 0까지만 깎는다(10→0, 로그 `-10`). 화면 표시는 -20.

## 시험 중 DB 에 쓴 행과 정리
- `GameDB00.RC_CarInfo`: 12579에 레전드 차량 5행 추가(CarIDX 36487~36491 = CarID 2001~2005, 닉네임 `s14leg1~5`, CarType 1, 레벨 1, 모델 행 36407). **최종 상태로 남김(사용자가 날개를 볼 수 있게)**. 백업 `verify-20261125\s14-wings-backup.json`(변경 전 12579 차량 행).
- `RC627_MissionLog`: 12669 행 34~56(6200·240·241·2·1 시험 기록), 12579·12585 레이스 기록은 RA 쪽. 삭제하지 않음.
- 12669 NatTest1: 소지금 100,003→약 101,3xx(미션 보상), EXP 소량. 레벨 15 유지, 되돌리지 않음. 12579·12585 레벨 50·소지금 1억 그대로(레이스 후에도 변화 없음).
- `server\GameServer\rc627.ini`: 시험 중 `[pcbang] logins=nativetest1`을 덧붙였다가 뺐고, `anticheat=1`로 바꿨다가 **`[test]` `anticheat=0`만 남김**(CRLF 확인). `server\Agent\Race\rc627.ini`는 `anticheat=0` 그대로. `server\` EXE·DLL·DB 프로시저·정의 무변경(DLL SHA 4DEF5BEC…, 6AFE270B… 확인).
- `sql-pipe.txt`를 이번 LocalDB 파이프(`np:\\.\pipe\LOCALDB#18B08E5B\tsql\query`)로 갱신(하니스 설정). `native-stage14-live-1\server-readiness.json`은 하니스 shim.
- 서버 7종 `--stop` 후 `--status` 전부 미기동, SQL 중계 닫힘. Raycity 클라이언트 프로세스 없음. 기존 frida bridge python(3108, 21800)·LocalDB sqlservr는 건드리지 않음.
