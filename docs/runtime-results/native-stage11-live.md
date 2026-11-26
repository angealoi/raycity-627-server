# native627 11차 실기 검증 (2026-11-25 14:28-15:35): GS 0.12.0-round9 그대로, 서버 Frida 0, 클라이언트 측 Frida만

판정: **부분 통과.** 종류 30 미션(6200)은 클라이언트 UI 대화 -> UI 수락 -> 클라이언트 자체 MqAccept/MqStart -> McObjectiveSuccess -> **클라이언트 자체 MqSuccess** -> MrWaitSuccess/MrSuccess 까지 실기 확인(10차 ForcedClose 는 하니스 원인이라는 명세 주장과 일치). 단 아이템 먹기는 실제 주행으로 줍지 못해 클라이언트 자신의 McEvent type 4 송신 함수로 대신했고, 목적지형 미션(241, 6000 과 같은 종류 1)은 목적지에 실제로 들어갔는데도 도착이 인식되지 않아 **끝까지 못 감(결함 후보)**. 선물 상태 2 수정은 실기 확인(3->2, 재로그인 후 목록 유지, 수령 성공). 미션 보상은 DB 로 확인하지 못함(아래).

표기: 자체 = 클라이언트가 스스로 보낸 패킷(`tx`). 주입 = 하니스가 클라이언트 함수를 불러 보낸 것. 화면 = D3D9 백버퍼(`shots\s11-*.png`). 서버 가동은 `rc627server.exe` 1회(14:28 기동, 15:3x `--stop`), GS PID 29188 가 끝까지 생존, 새 .dmp 0(15 -> 15), 이번 부팅의 `ForcedClose`·`hack suspect`·`position hack suspect`·`DB Execute failed` 0건(마지막 1242 는 10차 13:58).

## 사용자 추가 지시: 시험 캐릭터 최고 사양 (`verify-20261125\set_max_spec.py`, 시험 뒤 되돌리지 않음)
- 대상 12579, 12585, 12690. 로그아웃 상태에서 DB 로 설정(서버는 켜 둔 채 DB 만). 세팅 전 값 백업: `verify-20261125\max-spec-backup-20261125-143710.json`.
- 정의에서 읽은 값: 레벨 50(`RC_UserLevel` 최대 행), 차량 레벨 200(`RC_CarLevelTable` 최대 행), 부품 6칸(셀 11..16 = 엔진 117·기어 118·부스터 124·스티어 121·타이어 122·브레이크 123)은 형식별 최고 등급·최대 요구 차량 레벨·내구도 항목(엔진 8602, 기어 8655(클래스 6용), 부스터 9958, 스티어 9978, 타이어 10003, 브레이크 10023).
- **임의**: 차량 CarID 182 speedray(클래스 6, 속도표가 DB 에 없어 "가장 빠른" 을 정의로 가릴 수 없음), 소지금(처음 999,999,999 -> 보상 상한에 걸려 S_Money 0 이라 100,000,000 으로 낮춤), RP 100000/200000, 마일리지 1,000,000, 연료 100.
- 실기 확인(화면): `s11-m-maxspec-field.png`(차량 레벨 200, 소지금 표시), `s11-g-login-b.png`(12585: 차량 정보창 "Zet speedray" Lv.200, 속도 77.4·가속 12.3·핸들링 54.3, 연료 40%). 이 사양 로그인에서 ForcedLogOut·크래시 없음(12690 로그인 9회, 12585 3회).
- **관찰(원인 미규명)**: DB 레벨 50 인데 HUD 레벨 아이콘은 45 로 표시(`s11-m-maxspec-field.png`, 전 로그인). 차량 레벨 200 은 그대로 표시됨. 레벨 표시가 클라이언트 쪽 표 한계인지 GS 값인지 가르지 못함.

## 볼 것 1: 미션
| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| M1 | 6200 NPC 에 차를 대면 클라이언트가 스스로 MqTalkNpc -> MqMakeMission 을 보내고 수락 창이 뜸 | 실기(자체) + 화면 | 통과 | `s11-m6-at-npc2.png`(수락 창, 수락 카운트다운 13), 이벤트 `MqTalkNpc`(자체)->`MrTalkNpc`->`MqMakeMission`(자체)->`MrMakeMission`. 같은 방식으로 241(NPC id 241) 도 `s11-m10-at-npc241b.png` |
| M2 | 수락 버튼을 UI 클릭(창 좌표 (302,341))으로 눌러 자체 MqAccept (accept 바이트 조작 없음, d9 `--mission` 안 씀) | 실기(자체) | 통과 | `native-stage11-m6\cmd04.out`: 클릭 직후 `MqAccept`->`MrAccept`->`McUpdate`. GS 로그 "MqAccept converted 85 -> 17 bytes (mission 55, accept 1)" |
| M3 | **MqStart 를 주입하지 않아도 클라이언트가 자체 MqStart 를 보내고 상태 2 가 됨**(명세 V0) | 실기(자체) + Frida | 통과 | MqAccept 후 3.3~4.4 초에 자체 `MqStart`(m5 111.8s, m6 144.9s, m10 121.8s) -> `MrStart`/`McUpdate`. `0xC7B098` 적중 1426+회, Mission `+88` = 0x10002(상태 2), `+80` = 미션 런타임 ID. 화면 `s11-m5` 수락 후 HUD(제목·"0/300"·게이지), 6200 목적지 표식은 해당 없음 |
| M4 | 241(종류 1 목적지형): 수락 후 HUD·목적지 표식 | 화면 | 통과 | `s11-m10-241-accepted.png`: 미션 패널, 만족도 게이지 375/750, 미니맵에 목적지 "M" 표식과 경로선, 화면 속 주황 화살표. 클라이언트 Mission 목표 객체의 목적지 위치 = (-576.09,-73.67,35.81) 으로 DB `DestList 627200002` 와 일치(Frida 덤프, `native-stage11-m10\cmd11.out`) |
| M5 | 6200 아이템 먹기: 실제 주행으로 줍기 | 실기 | **미검증** | 도로망 정보 없이 키보드로 0.5 m 반경 구체를 맞추지 못함(`native-stage11-m5\tour.log`, 40 지점 중 0 건). 배포 DLL 의 40 지점은 도로 외곽선 위라는 다른 문서(`gen-missioneat627.py` 머리말)와 같은 상황 |
| M6 | 6200 먹기 -> 목표 점수 -> McObjectiveSuccess | 실기(주입: 클라이언트의 McEvent type 4 송신 함수 `0xC84AAA` 로 지점 1..21 에 보냄, 해시는 클라이언트가 계산) | 통과 | 지점 20 에서 "target reached", `McObjectiveSuccess`(+28 = 2, 팀 게이지 375.0f, +36=1, +48=1). GS "objective success for team 1 -> 1" (14:58:30) |
| M7 | **클라이언트 자체 MqSuccess**(주입 없음) -> MrWaitSuccess -> MrSuccess | 실기(자체) + 화면 | 통과 | `native-stage11-m6\cmd06.out`: 같은 프레임에 `tx MqSuccess`(자체) -> `MrWaitSuccess` -> `MrSuccess`(+4 = 4, 375.0f). 10차의 ForcedClose 없음. 화면 `s11-m6-after-eat.png` 채팅: "차량 경험치 +6 exp", "획득한 레인 +0". 클라이언트의 MqSuccess 바이트(+32 경과 ms) 자체는 이벤트 로그에 words 가 안 남아 직접 보지 못함(GS 가 1242 로 끊지 않았다는 것으로만 확인) |
| M8 | GS 주행 거리 조건(>= max(0.7 x 기대, 300)) | 실기 | 통과(양성만) | 실제 키 입력 주행 후 MrSuccess 가 옴, "position hack suspect" 0건. 모자란 경우(McFailed)는 시험하지 않음 -> 음성 경로 미검증 |
| M9 | 보상 반영(DB 경험치·소지금) | DB | **미검증** | 레벨 50·차량 200 이라 경험치 불변, 소지금은 999,999,999 상한이라 `RC627_MissionLog` 행 20: `MissionResult 2, MissionGrade 4, Duration 282133, S_EXP 0, S_CarEXP 6, S_Money 0, Mileage 2064`. 소지금을 낮춘 뒤 성공 시험을 다시 못 함 |
| M10 | 241 목적지 도착 -> McObjectiveSuccess -> MqSuccess | 실기 | **실패(원인 미규명)** | 아래 결함 1 |
| M11 | 6000(NPC 슬롯 627100001 은 (362.7,164.0), 차 스폰에서 400 m) | 실기 | 미검증 | 스폰 위치를 정할 수 없고(StartPos 는 로그인마다 달라짐) 맹목 주행으로 도착 못 함(`native-stage11-m8`). 같은 종류 1 인 241 로 대신 시험 |
| M12 | 미션 포기 UI | 실기(자체) | 통과 | 241 미션 중 "미션포기" 클릭 -> 자체 `MqGiveUp` -> `McFailed` -> 화면 "FAILED" (`s11-m10-giveup-dialog.png`), `RC627_MissionLog` 행 기록 |

## 결함·관찰 (치명도 순)
1. **결함 후보(높음, 재현 2/2 패스 x 3 접근): 목적지형 미션(241)에서 목적지에 들어가도 도착이 인식되지 않음.** 재현: 241 NPC 에서 수락 -> 자체 MqStart 후 `route241b.json`(road_kr 차선 그래프 경로)대로 주행해 목적지 (-576.1,-73.7)에 (a) 남쪽에서 2.5 m 이내로 20 m/s 통과, (b) 북서쪽에서 통과(-575.1,-71.9 이 중심 1.9 m), (c) 저속으로 중심 4.6 m 에 정차. 기대: 클라이언트가 도착을 알려(McEvent) GS 가 McObjectiveSuccess. 실제: 세 번 모두 자체 McEvent 송신 0, McObjectiveSuccess 0, 클라이언트 상태 변화 없음(`native-stage11-m10\cmd09/10/13.out`). 정적·Frida 사실: 클라이언트는 목적지 객체를 만들었고(`MiObjectiveDest` +80 = 17 = 도착 감지 객체 ID 비영, 위치 DB 와 일치, 클라 코드 `0xC9337E` 는 중심 +-15 m 사각형), 목표 `+40/+41` 은 0. 서버 문제인지(DestinationItem 의 모양·방향 필드, `item+48` = 4, `+52`) 클라이언트 쪽 도착 판정 조건(진행 방향·속도·높이)인지는 못 가름. 서버 결함이면 정의 미션 ID 말고 `h_quest.cpp` 의 DestinationItem 쓰기(627 꼬리 u16)를 볼 것.
2. **하니스 관찰: 첫 6200 시도 직후 클라이언트가 MSVCR80 `0x428f30` 읽기 접근 위반(0x5C0035FB)으로 종료**(McObjectiveSuccess 와 같은 순간, 자체 MqSuccess 구성 중 `tx vt0x5C0035FF` 쓰레기 객체). 그 시도에서 나는 `0xC7CDB3`/`0xC7CEAD` 에 Frida 인라인 훅을 걸었다. 같은 흐름을 그 훅 없이 다시 하자 크래시 없이 정상 완료(M7)라서 훅이 명령 경계를 깬 것으로 보임(추정). 서버 결함 증거는 없음.
3. 관찰: 6200 에서 소지금 999,999,999 는 `S_Money` 0, 즉 상한 근처에서 보상이 0 으로 처리됨(상한 처리인지 의도인지 미확인). 시험 사양은 1억으로 낮춤.
4. 관찰: HUD 레벨 45 대 DB 50(위 사양 절).
5. 관찰: 수락 창의 "14.수락" 은 결함이 아니라 수락 제한 시간(초) 카운트다운이다(13, 14 로 시험마다 다름).
6. 관찰(선물, 아래): 현금(캐쉬) 선물은 클라이언트가 삭제를 거부("캐쉬 상품이라서 바로 삭제하실 수 없습니다").
7. 낮음: 선물 "차량-sparrow 5레벨"(StockID 2940)을 수령하면 차량 레벨 18 짜리가 만들어짐(DB `RC_CarInfo` CarLevel 18, 제목은 5레벨). 정의 쪽 CarLevel 인지 DB 문제인지 확인 못 함.

## 볼 것 2: 선물 상태 (12585)
| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| G1 | GS 로그에 `SetGiftState` 오류 0 | 로그 | 통과 | 이번 부팅(14:28~) `db_0002.log` 의 `DB Execute failed` 0건(마지막은 10차 14:02:15), `rc627_gs.log` 오류 0. 선물 요청 후 `SetGiftState` 프로파일 줄만 있음 |
| G2 | 선물 IDX 74: 상태 3 -> 2 | 실기(자체 `PqSetGiftState` -> `PrSetGiftState`) + DB | 통과 | 선물함 창에서 항목을 클릭하자 자체 송신, DB 74: 3 -> 2 (`native-stage11-g1\cmd05.out`, 창 `s11-g-item-click.png`). 로그인만으로는 안 보내고 항목 클릭/목록 표시 때 보냄(122 는 로그인 뒤 목록에서 자동으로 3 -> 2) |
| G3 | 상태 2 선물이 재로그인 뒤에도 목록에 보임 | 실기 + 화면 | 통과 | `s11-g-relogin-list3.png`: 74(sparrow, 열람 아이콘)와 122(옵션변환기) 둘 다 표시, DB 74 = 2 |
| G4 | 상태 2 선물 수령 | 실기(자체) + DB | 통과 | 차 선물 74: `PqAcceptGiftCar`->`PrAcceptGiftCar`(결과 0), DB 74 -> 1, 차 36486 생성(애칭 입력 `tteesstt`). 아이템 선물 122: `PqAcceptGift`->`PcUpdateInventory`+`PrAcceptGift`(0), DB 122 -> 1, 인벤토리 행 생성. 화면 `s11-g-accept74b.png` |
| G5 | 삭제(상태 2 -> 0) | UI 는 실패, DB 로 확인 | 부분 | UI: 시험한 선물(122, 119, 75 전부 캐시 상품)은 클라이언트가 삭제를 막음(`s11-g-delete122.png`, `s11-g-delete119.png`) -> 삭제 요청이 서버로 안 나감, 서버 경로 **실기 미검증**. DB: 서버가 쓰는 인자로 `exec dbo.SetGiftState @GiftIDX=119,@GiftState=0` (상태 2 였음) -> RETURN 0, 119 = 0. 비캐시 선물이 없어 UI 삭제는 못 봄 |

## 볼 것 3: 미검증
보상 선택 꺼진 방, 룬 제거, 매치 참가, 유형 10 인벤토리 UI, 딜러 창 퀘스트 이름: 미션 주행·선물에 시간을 다 써서 **미검증**.

## 럭키 레인 위치 (참고, 원인 분석 아님)
시험 중 화면에서 럭키 레인을 보지 못해 `s11-luckyrain-*.png` 는 없음. 로그인 때 받은 `PcAddLuckySpot`(`native-stage11-g3\client-a.ndjson`, 18.6초, 원소 21개)의 앞쪽 지점: (66.83,-491.26,24.85), (20.26,-89.32,27.66), ... 이 값은 LuckySpotList 행과 같다. 그때 내 차량 좌표 (4.2,-3.6,21.4). 지점 z 는 도로 높이보다 3~6 m 높음(첫 지점 24.85, 두번째 27.66; 클라이언트는 지면에 z 를 더함). 화면 확인은 못 함.

## 시험 값 복원 (`verify-20261125\s11restore.py`)
- 선물 72..122 상태를 시험 전(`native-stage11-live-1\gift-pre-12585.txt`)으로: 74 = 3, 나머지 1. 수령으로 생긴 차 36486, 차량 보관함 43940/43941, 인벤토리 1273118..1273122 삭제. `RC627_MissionLog` 행 19 이후(시험 기록) 삭제. 12690 StartPos 원래 값으로.
- **되돌리지 않은 것(지시)**: 세 캐릭터의 최고 사양, 12690 차량 연료·마일리지(주행 증가분), 12690 에 `RC_CarInfo` 연료 100.
- 시험 중 DB 임시 변경: 12690 StartPos(로그인마다 로그아웃 때 덮어써짐), 선물 122/75/119 상태(위에서 복원).

## 정리 상태
`rc627server.exe --stop` 으로 종료, `--status` 7종 전부 미기동, 클라이언트(`Raycity*`) 프로세스 없음, 내 하니스 파이썬 모두 종료. 이전부터 있던 frida bridge-service 파이썬(PID 3108, 21800)은 건드리지 않음. LocalDB `sqlservr`(PID 21724)는 런처가 띄운 것, 그대로 둠.

## 파일
- 하니스/스크립트(`verify-20261125\`): `s11drive.py`(클라이언트 입력 큐로 방향키 주행 + 차량 위치 읽기), `s11lib.py`, `s11route.py`(road_kr 차선 그래프 최단 경로), `s11sql.py`, `s11restore.py`, `set_max_spec.py`, `max-spec-backup-20261125-143710.json`.
- 시험 폴더: `native-stage11-live-1`(런처 출력, `pretest-db*.txt`, 선물·인벤토리 시험 전), `-m1..m10`(미션), `-g1..g3`(선물).
- 캡처(`verify-20261125\shots\`): `s11-m-*.png`, `s11-m5/m6/m10 계열`, `s11-g-*.png`.
