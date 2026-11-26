# native627 13차 실기 검증 (2026-11-25 17:43-19:10): GS 0.14.1-round11b, 서버 Frida 0, 클라이언트 측 Frida만

판정: **부분 통과, 미검증 다수.** 기동·HUD 레벨 50·일반 계정 PC방 없음·PC방 지정 계정(PC BONUS 표시, PcUserInPcBang, PqUnuseSkill{605} 무사)·6200 수락값(방식 2, 300000 ms, 경로 2107.4 m)·HUD 타이머·목적지/아이템 시간 초과 실패·감점 지점 -20 은 실기 확인. **미션 성공 보상(채팅 문구, S_Money, PC방 1.2 비율), 목적지 도착 판정, 뻥튀기 문구 부재(미션 성공 화면), 6200 전속 ForcedClose 여부는 성공까지 못 가서 미검증.** 원인은 대부분 시험 도구(주행·텔레포트 불가)이며 서버 결함으로 확정된 것은 없다(관찰 5건).

표기: 자체 = 클라이언트가 스스로 보낸 패킷, 주입 = 하니스(`PqUnuseSkill` 1건). 화면 = D3D9 백버퍼 캡처 `verify-20261125\shots\s13-*.png`(직접 열어 봄).

## 항목별 판정
| 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- |
| A 기동: 7종 준비, 패치 158, 실패 0, 새 .dmp 없음, 보상표·목적지 영역 적재 | 실기+로그+DB | 통과 | `native-stage13-live-1\launcher1.out`, `gs-stage13.log`: `rc627gs ready: 158 patches applied`, `patch fail`/`expect FAIL` 0, .dmp 15 -> 15. DB: `GetMissionRewardTable` 5열 50행(1행 925,1,2,60 / 50행 9500,23,38,120), `GetDestShapeList` 4열 237행 |
| B1 HUD 레벨 50 (12579·12585), 차량 200 | 실기(화면) | 통과 | `s13-b1-hud-a-12579.png`, `s13-b1-hud-b-12585.png` (아이콘 50, 차량 200) |
| B2 레이스 방 목록 레벨 표시 | – | 미검증 | 레이스 방을 만들지 않음 |
| C 일반 계정: PC방 아이콘·상태 없음 | 실기(화면+수신) | 통과(일부) | 일반 로그인에 `PcUserInPcBang` 수신 없음, HUD에 PC BONUS 없음(`s13-b1-hud-*.png`). 미션 성공/레이스 종료 채팅 문구 부재는 **미검증**(성공을 못 만듦) |
| D1 PC방 지정(rc627.ini `logins=testuser`) 로그인 | 실기 | 통과 | GS 로그 19:01:39 `login #1 'testuser' is a PC room session`, `PcUserInPcBang{1, 1440 min}`, `skill 605 has a definition row`; 클라이언트 `PcUserInPcBang` 수신(w1=1440) |
| D2 화면: PC방 표시 | 실기(화면) | 부분 통과 | `s13-d1-pcbang-hud.png`: 채팅 "레이시티 PC방입니다. (남은 시간: 1440분)", SP 바 옆 "PC BONUS" 아이콘, SP 110/110. **버프 칸의 "PC방 혜택" 아이콘은 이 캡처에서 못 찾음**(605가 `PcUpdateSkillUsing`에 있는지 수신 words 130개 안에서 확인 못 함) |
| D3 `PqUnuseSkill{605}` | 실기(주입) | 통과 | `PrUnuseSkill{605, 3}` 응답, GS 생존(`native-stage13-d1\cmd02.out`) |
| D4 로그아웃 뒤 `SkillUsingInfo` 605 행 | DB | 통과 | 0행 |
| D5 PC방 미션 보상 1.2배, PC방 보너스 줄, 뻥튀기 문구 없음 | – | 미검증 | 성공 미션 없음 |
| E 부적 조합 | – | 미검증 | 시간 부족 |
| F 목적지 미션: 수락·HUD 타이머·MrAccept | 실기 | 통과 | 240(NPC 좌표 (-46.4,7.5), 도착점 627200001 = (194,-475)) 및 241: MrAccept 방식 1, 제한 60000 ms(경로가 짧아 최소값), +40 = 508/714. HUD "00:58.16" 카운트다운(`s13-m5-e-accepted.png`) |
| F 시간 초과 실패 | 실기 | 통과 | 240 두 번: 자체 `McTimeout`(수락 후 60 s) -> McUpdate -> 5 s 뒤 자체 `McEvent` -> `McFailed` (580 원본 경로, GS에 McTimeout 줄 없음), MissionLog 행 결과 1 |
| F 목적지 도착(완전 정차) -> McObjectiveSuccess -> MrSuccess, 보상 | – | **미검증** | 241 도착점 (-576,-74) 중심 4.5 m 까지 갔으나 60 s 를 넘겨 실패. 240 은 길을 몰라 도달 불가. 텔레포트 시도 실패(아래) |
| G 6200 수락값 | 실기 | 통과 | MrAccept `+32 = 2, +36 = 300000, +40 = 0`; GS 로그 `eat item: mission 9 (definition 6200): the client's distance is 0, route length 2107.4 m used`; HUD "04:59.91"·"0/300"(`s13-m13-6200-hud.png`) |
| G 300 s 초과 실패 | 실기 | 통과 | 두 번: 자체 `McTimeout` -> `McFailed`, GS `McTimeout (limit 300000 ms): team failed, mission state 4 -> 5`, 서버 생존 |
| G 성공·보상(S_Money 510?)·ForcedClose(전속) | – | **미검증** | 전속(90 m/s) 100 s 에 7점/48, 26 m/s 140 s 에 9, 15 m/s 195 s 에 9곳만 먹힘(최대 90점). 300점 못 채움 -> 속도 검사 시험 불가 |
| G 감점 지점 | 실기+로그 | 통과(일부) | 정의 파일 6200 의 48지점 중 종류 2(폭탄) 4개(`MissionEatItem.txt` 10번째마다). GS `spot 9: -20, combo 0, team total 20`; 클라이언트 `McEatItemPoint` +36 계열 값 `0xffffffec`(-20) 4건(`native-stage13-m13\client-a.ndjson`). **화면에서 폭탄이 꾸러미와 다르게 보이는지는 캡처 못 함**(폭탄 근처까지 주행 못 감). MrMakeMission 원소 바이트 덤프도 못 함(수신 words 는 객체 필드라 와이어 아님) |
| H NPC 가시성 | 실기(화면) | 부분 통과 | 240 NPC·6200 NPC·627000002 NPC 가 화면에 보이고 대화됨. 627100019·6202 NPC 는 미검증 |
| I 빙고 | – | 미검증 | |
| J 회귀: 로그인 2계정 | 실기 | 통과 | 12579·12585 동시 로그인·필드 입장(`s13-b1-*`). 필드 3분·레이스·채팅·럭키 스팟은 미검증 |
| K 럭키 레인(20:00~) | – | 미검증 | 시각 전에 종료 |

## 결함·관찰 (치명도 순)
1. **관찰(중간): 미션 NPC 627000002(좌표 (-69.5,-1.0))가 먼저 내주는 미션 2 "지름길 아저씨"는 목표 행(`MissionOJTList`)이 없는 빈 미션이다.** 수락하면 방식 3, 클라이언트가 곧 자체 `MqGiveUp` -> `McFailed`(`s13-m9-mission2-accepted.png` FAILED). 241 은 mission 2 를 한 번 수락해 실패시킨 뒤 몇 번 더 대화해야 가끔 제안됨(m9 6번째 대화, m10 로그인 직후). 이후 로그인에서는 다시 2 만 제안되는 경우가 잦아 241 에 이르는 조건을 못 규명(14~45회 시도). 재현: 로그인 -> (-66.5,-1) 정차 -> Enter. 12차에는 241 이 바로 제안됐다.
2. **관찰(중간): 미션 1 "위기의 아가씨" 자동 수락 직후 도착이 감지돼 서버가 실패 처리.** 시작 위치에서 수락 제한 시간이 끝나 자체 `MqAccept`, MqStart 전에 자체 `McEvent`(수락 3.2 s 뒤) -> McObjectiveSuccess -> 자체 MqSuccess -> **`McFailed`**. `workmanager_0001.log` 18:00:40 `position hack suspect!! - ID:NatTest1 - Dest Mileage:2708, Start Mileage:0`. 시작 마일리지가 0 으로 기록돼 거리 검사가 오탐. MissionLog 23번 행(결과 1). 클라이언트 McEvent 가 MqStart 보다 먼저 가는 경쟁이며 일반 플레이에서 날지는 미확인.
3. 관찰(낮음): 목적지 미션의 제한 시간이 최소값 60 s 라 NPC 에서 500 m 이상(240: 직선 520 m, 241: 경로 621 m)인 도착점은 평균 8.7~10.4 m/s 가 필요하다. 의도(S1·S2 표)대로이나 기록한다.
4. 관찰(낮음): 6200 HUD 하단에 "제한시간 안에 최종 지점에 도착하세요!" 문구(종류 30 에 맞지 않을 수 있음). 클라이언트 고정 문구로 추정.
5. 하니스 한계(서버 결함 아님): 클라이언트 위치 텔레포트는 `0x6F2592`(차량 변환 설정, thiscall 10 dword)를 불러 봤으나 `0x6F23CB` 읽기 값이 변하지 않았다(`verify-20261125\s13tp.py`; 물리가 덮어쓰거나 인자 해석 오류). 텔레포트 미완성.

## 주행 하니스 개선 (사용자 지적 반영)
- 새 `verify-20261125\s13pursuit.py`: 차선·지점 폴리라인의 주시점(look-ahead = 15 + 1.2×속도, 최대 80 m)까지 방위 오차에 비례한 **짧은 조향 펄스**(불감대 4도), 오차 35도 이상이면 가속 해제, 70도 이상이면 브레이크. bang-bang 제거. 이전 하니스는 NPC 근처 63 m 를 가는 데 후진을 반복하며 수 분이 걸렸으나 새 것은 7.4 s, 후진 0 회(최종 목표 오차 1.4 m).
- **스팟을 비켜간 거리 감소 확인은 못 함**: 럭키 스팟 시험을 하지 않았다(이번 차수 시험 대상 아님으로 판단). 아이템 줍기는 전속·26·15 m/s 모두 48지점 중 7~9곳만 먹혀 정밀도는 오히려 부족(조향이 아니라 지점이 차선 중심이 아닐 수 있음, 미규명).
- 급정지 스킬(스킬 6, 단축 `key_dn2` = 아래 키 두 번)은 시험 중 두드려 보지 않아 **응답 result·쿨타임 미확인**. 브레이크 키(후진 키 펄스)로 정차.

## 시험 중 DB 에 쓴 행과 정리
- 새 시험 캐릭터(레벨 15): 계정 nativetest1 의 캐릭터 **12669 NatTest1**: 레벨 15, 소지금 100000, 차량 36408 레벨 15·연료 100·CarID 803->182(speedray). 값 백업 `verify-20261125\s13-newchar-backup.txt`. 남겨 둠. MissionLog 23·24·25(12669, 실패 기록) 남김. 시작 위치는 마지막 로그아웃 위치.
- 12579: StartPos 를 원래 값(-5.376, 5.868, 21.388, 코드 32895)으로 복원, 시험 MissionLog 행(IDX>22) 삭제. 최고 사양은 그대로(레벨 50, 소지금 1억).
- `server\GameServer\rc627.ini` 만들었다가 삭제(없음 확인). `sql-pipe.txt` 를 이번 LocalDB 파이프로 갱신(하니스 설정).
- 새 파일: `verify-20261125\s13*.py/.sh`, `d13.py`, `native-stage13-*`, 캡처 `shots\s13-*.png`.
- 서버 7종 `--stop` 후 `--status` 전부 미기동, SQL 중계 닫힘. Raycity 프로세스 없음. 기존 frida bridge python(3108, 21800)·LocalDB sqlservr 는 건드리지 않음. 새 .dmp 0(15 유지). `server\` EXE·DLL·DB 프로시저 무변경.
- 사용자 PC 작업 창과 겹쳐 한 차례 클라이언트 렌더링이 멈춰 캡처가 안 됐고 클라이언트가 한 번 종료됐다(원인 미규명, 크래시 덤프 없음, GS 로그 AbnormalClose).
