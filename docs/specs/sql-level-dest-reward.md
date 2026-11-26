# 레벨 상한 50 · 목적지 영역 확대 · 미션 보상 표 (2026-11-25, sql-impl)

상태 표기: `정적 확인`(의사코드·디스어셈블리에서 읽음) / `DB 확인`(SELECT) / `임시 DB 확인`(복제본 인스턴스에서 설치·재설치) / `추론` / `미확인`. **실기 확인 없음.** 실서버 LocalDB `RC627H231127`에는 아무것도 쓰지 않았다(SELECT와 읽기 전용 설치기 실행만). 쓰기 경로는 임시 인스턴스 `RC627SqlTmp1`(GameDefinition COPY_ONLY 백업 복원본)에서만 시험했고 인스턴스·백업·시험 백업 폴더를 지웠다.

## 설치 순서 (서버가 내려간 뒤, WORK에서)

```
python install-content-release627.py --apply     # CenterServer 재기동 필요
python install-dest-shape627.py --apply          # GameServer 재기동
python install-mission-reward627.py --apply      # GameServer 재기동
```
셋 다 인자 없이 실행하면 읽기 전용 비교만 한다. 서버 프로세스가 있으면 `--apply`를 거부한다. 서로 독립이라 순서는 무관. 모두 다시 실행해도 0행 변경.

## 1. 레벨 상한 (`install-content-release627.py`, `time-change627-content.sql`)

- 결과: `GetContentRelease`가 `timeChange, hasLegendSystem, newUserLevelTable, newCarLevelTable`(모두 `true`) 4행을 돌려준다. 읽기 전용 실행 출력: 추가 2행(`newUserLevelTable`, `newCarLevelTable`), 삭제 0행, 프로시저 본문 교체 1건.
- 근거: 클라이언트 `0x005B4A65`(newUserLevelTable 참이면 50, 아니면 45), `0x005B4AC0`(newCarLevelTable 참이면 200, 아니면 150), 맵 출처 = `GetContentRelease`(CS `0x00449AE0`) (`analysis-v2\60-server627-spec\settings\README.md`, `정적 확인`). GS 상한은 이미 50/200(`GetCountryRelease`, `DB 확인`).
- 되돌림 방지: 설치기가 읽는 `time-change627-content.sql`을 같이 바꿨다(`install-kr-time-change.py`가 같은 파일을 읽는다). **주의: `install-kr-time-change.py`의 `EXPECTED`는 아직 2행이라, 새 DB에서 그 스크립트를 다시 돌리면 4행을 "예상 밖"으로 보고 실패한다.** 이 파일은 내 지정 범위 밖이라 고치지 않았다. 새 환경 구성 때는 그 스크립트 뒤에 위 설치기를 쓰거나 `EXPECTED`를 4행으로 고친다.
- 적용 시점: CS가 기동 때 한 번 읽는 것으로 `추론`. CS 재기동 뒤 클라이언트 재로그인.

### 다른 콘텐츠 해금 이름 (켜지 않았다)

기준: 이 저장소의 서버 코드가 있고(`patch-list-status.csv`) 실기 통과가 확인된 것만 켠다는 보수 기준. 실기 확인된 해금 연동 기능이 없어 레벨표 둘만 켰다.

| 이름 | 켜지 않은 이유 | 켜려면 |
| --- | --- | --- |
| `QuestAutoComplete` | 서버 코드 있음(E02·E03·B05 구현됨, `h_questauto.cpp`), **실기 미검증**(`native-stage4-db-play-bonus-questauto.md` 0절) | 설치 SQL에 `(N'QuestAutoComplete', 4)` 행 추가 |
| `newMatchReward` | RA `PqRaceChooseMatchReward` 구현됨(E13, `h_match.cpp`), 실기 미검증. 켜고 미등록이면 연결이 끊김(`native-ra-features.md`) | 행 추가 |
| `SellTaxinOpenMarket` | 키가 없으면 클라 기본값 1(켜짐)이라 필요 없음. G04·B13·E15 구현됨, 실기 미검증 | 불필요 |
| `motorShow` | AA 장착 읽기(B15)·전시 XML(H05)가 부분 구현 | 구현 후 |
| `randomCapsule` | slaveNote 설정과 캡슐 기계 DB 필요, 저장소에 구현 근거 없음 | 구현 후 |
| `Saver` | 환불(E12)만 구현, RA Saver 매치 구현 근거 없음 | 구현 후 |
| `hasNewGuild2010`, `hasNewGuild2011`, `DealPw` | 2011 경로가 GS의 `PqChargeGuildFuel` 다른 프로시저 호출군을 열고 `PcNotifyGuild*` 처리(F02)가 필요, 실기 미검증 | 검증 후 |
| `Facebook`, `news`, `uploadimage`, `UseWebLoadingImage`, `guildNetURL`, `chargeUrl`, `exitUrl`, `findPwdUrl`, `nwServiceMonitor` | 소멸한 외부 웹 서비스가 있어야 동작(서버 구현만으로 완결 안 됨) | 대체 서비스 주소 확보 후 |
| `TPart`, `TurboCharger`, `Underneon`, `boosterPaint`, `coatingPaint`, `metalicPaint`, `noPolish`, `EquipEmblem`, `Cash2Free`, `VIPSystem`, `BullsShop`, `CapsuleCategory`, `ICafe`, `chkStoragePwd`, `newQuest2011`, `newCarSkill`, `newUserSkill`, `fieldRace`, `stockRace`, `MultiLvBoost`, `WeeklyRoadFightBuf`, `reportRUNBug`, `auction2Menu`, `f1GuildTagEnable`, `showResidentalDistrict`, `newtown` | 켰을 때 580에 없는 요청을 보내는지 `미확인`(`recommended-627kr.md` 1절 12행: 조회 지점과 직후 분기만 봄) | 키별 추적 후 |
| `grade`, `seasonShop`, `Race.NoLobby/UI2/Item/ItemBeta/NewLobby/NewLobby.RejoinButton`, `NWPcBang`, `Exterior2Open`, `hasRentacarSystem`, `exteriorJewel`, `helpBeginnerSystem`, `lampEffect`, `tournamentPoint`, `InformYouNeedToTakeARest`, `hasSkillCancel`, `manual`(+`manualfilepath`) | 기본값 0이라 현재 꺼져 있음. 서버 쪽 대응 `미확인` | 키별 추적 후 |

(전체 키·근거: `analysis-v2\60-server627-spec\settings\recommended-627kr.md`.)

## 2. 목적지 영역 (`install-dest-shape627.py`, `dest_shape_rule627.py`)

- 계약(`mission-dest-arrival.md` 5.1절 + 현행 프로시저·표의 열 `DB 확인`; `analysis-v2\db-gap`은 대조하지 않음): `GetDestShapeList` 결과 4열 `Int1 int, Int2 int, Int3 int, Nvarchar4 nvarchar(100)`, GS가 열 순서로 읽음. 열·형 그대로 유지(`DB 확인`: 실행 뒤 열 이름·개수 검사).
- 변경: 표에 `Seq int NULL` 열을 추가하고(1..4), 프로시저를 `SELECT Int1, Int2, Int3, Nvarchar4 ... ORDER BY Int1, ISNULL(Seq, 0)`로 바꾼다(`SELECT *`를 남기면 5번째 열이 생겨 GS 계약이 깨진다). 자리표시 모양 1(1행)은 `Seq` NULL.
- 모양 규칙(임의): 59개(627200001..059) 모양을 같은 중심·같은 점 순서·같은 z로 도로 방향 ±10 m(길이 20), 도로 폭 방향 ±8 m(폭 16)로 다시 만든다.
- **지시와 다른 점**: "도로 방향 = 긴 변 방향"이라고 했으나 생성기(`tools-quest\gen_extra.py`)의 점 순서는 P0=(+p,+t), P1=(-p,+t)… (t = 도로 접선, p = 직각)이라 **12 m 긴 변이 길을 가로지르는 변이고 도로 방향은 8 m 짧은 변**이다(DestList의 법선 열도 긴 변에 직각, `DB 확인`: 627200002 법선 (0.42,-0.91) ⟂ 긴 변). 그래서 점 순서(P0→P3 = 도로 방향)로 방향을 정했다. 긴 변을 도로 방향으로 취급했으면 20 m가 길을 가로지르는 모양이 나왔을 것이다.
- 검증된 것: 읽기 전용 실행 `shapes to enlarge: 59, rows to update: 236`(자리표시 1행 제외 `DB 확인`). 임시 DB: 적용 236행, 재실행 0행 변경, 59개 모두 16 × 20 m·꼭짓점 순서(대각선) 검사 통과, 결과 4열·237행.
- 원본 SQL: `quest-mission-extra627.sql`(Seq 열 추가 + 이전 설치 행 번호 매기기 + 프로시저 + MERGE 키 `(Int1, Seq)`), 생성기 `tools-quest\gen_extra.py`(±8/±10, Seq 열). 임시 DB에서 파일 단독 설치 후 설치기가 0행 변경을 보고(둘이 같은 결과).

## 3. 미션 보상 (`install-mission-reward627.py`, `mission_reward_rule627.py`)

### 확정한 계약 (`정적 확인`: GS `0x0050F2xx` 적재 루프 디스어셈블리 + `0x004B08D0`)

`GetMissionRewardTable` 행 = `(smallint1..5)`; 적재 루프는 행 오프셋 `+0x14`를 순번으로 검사(1부터 연속, 위반 시 GS 기동 실패), 열 2→`this+76`, 열 3→`this+100`, 열 4→`this+88`, 열 5→`this+64`에 넣는다(`0x004B0A95`–`0x004B0AD5`의 복사 대상 오프셋으로 확인).

| 열 | 의미 | 읽는 곳 |
| --- | --- | --- |
| 1 | 미션 레벨(1..N 연속, 표 끝 넘으면 마지막 행) | `0x004B1130` 등: `a2 >= N`이면 마지막 원소 |
| 2 | 1 km당 Rain | `0x004B1130` → 로그 "(4) 1Km Rain" |
| 3 | 1 km당 차량 경험치 | `0x004B11F0` → "(4) 1Km Car Exp" |
| 4 | 1 km당 경험치 | `0x004B1190` → "(4) 1Km Exp" |
| 5 | 기준 속도 km/h (×0.2778 = m/s; 종류 1 목표의 제한 시간 = 거리/속도 + 10 s, 최소 60 s) | `0x004B10D0`, 호출자 `0x0067xxxx` case 0 |

조회 키 = 미션 정의 `+668`(word) = `MissionList.MissionLevel`(열 8). 같은 값이 "(3) Level gap = 캐릭터 레벨 − 미션 레벨"에도 쓰인다(`0x00688460` 호출부). 미션 정의 `+60/+64/+68` = `MissionList.Int4/Int5/Int6`은 `추론`(열 11 이후 위치 + 590 원본 행의 Int4:Int5 ≈ 5:3, Int6 = 20이 기준 경험치·차량 경험치·Rain 비율과 일치).

공식(`정적 확인`, GS 로그 문자열 `(5)`·`(6)`·`(R0)`): 
- Rain = `int( int(km × 1KmRain) × (Int6/100) × 등급 × 보너스 )`
- 경험치 = `( int(km × 1KmExp × 레벨차보너스) + Int4 ) × 등급 × 보너스`, 차량 경험치 = `( int(km × 1KmCarExp) + Int5 ) × …`
- 레벨차보너스 = `RC627_OJTLevelRatio`/100(`DB 확인`: 전부 100 → 1.0). 등급·보너스는 1.0으로 가정(`미확인`).

### 규칙 (임의)

- 기준 거리 2 km. 한 번에 받는 Rain = 퀘스트 규칙과 같은 `round10(300 + 70 × 레벨)`, 경험치 = 그 레벨 필요 경험치(`GetUserLevelTable`의 L+1행 = (L+1)×100, 50은 5000)의 3 %, 절반은 `Int4`, 절반은 km당 값. 차량 경험치 = 경험치 × 0.6. `Int6` = 20(590 원본 미션과 같음). 속도 열 = 1 유지(바꾸면 제한 시간이 바뀜).
- 대상: 세 SQL 파일의 미션 + 590 자리표시 `(Int4, Int5, Int6) = (3, 3, 3)` 행 69개(레벨 1..50 중 47개 레벨, 범위 밖 0). 원본 590 미션 177개는 건드리지 않는다.
- 레벨 예(2 km, 등급·보너스 1): 레벨 1 → Rain 370·경험치 7·차량 4; 레벨 10 → Rain 1000(표 정확값은 설치기가 출력); 레벨 50 → Rain 3800 등.

### 검산 (설치기 출력, 2 km)

| 미션 | 레벨 | 표 행 (Rain/km, 차량/km, 경험치/km, 속도) | Int4, Int5, Int6 | Rain | 경험치 | 차량 경험치 |
| --- | --- | --- | --- | --- | --- | --- |
| 6000 | 1 | 925, 1, 2, 1 | 3, 2, 20 | 370 | 7 | 4 |
| 241 | 2 | 1100, 1, 2, 1 | 5, 3, 20 | 440 | 9 | 5 |
| 6200 | 3 | 1275, 2, 3, 1 | 6, 4, 20 | 510 | 12 | 8 |

예: 6000 = `int(2.0 × 925)` = 1850, × 0.20 = 370. 경험치 레벨 1 목표 3 %×200 = 6 → 반올림으로 7.
- 읽기 전용 출력: `MissionRewardTable 1행 → 50행(삽입 49, 갱신 1)`, `MissionList 갱신 69행`. 임시 DB: 적용 50+69행, 재실행 0행 변경, `GetMissionRewardTable` 5열 smallint·레벨 1..50 연속·0 값 없음.
- 원본 SQL: `quest-mission-full627.sql`(55행), `quest-mission-extra627.sql`(3행), `quest-mission-sample627.sql`(5행, `CASE` 식), 생성기 `tools-quest\gen_quests.py`·`gen_extra.py`가 `mission_reward_rule627.py`를 쓰도록 바꿨다. `MissionRewardTable` 자체의 원본 SQL 파일은 저장소에 없어(590 자리표시 행) 설치기가 그 역할을 한다.
- **미확인**: 경로 거리(`mission+656`)가 실제로 몇 m인지(예: 241), 등급 배수의 값 범위, `MissionOJTList.rewardMoney`(3200 등)가 다른 경로로 지급되는지. 파티 미션은 0(`0x0067BD50`)이라 위 공식 밖.

## 실기에서 볼 지점 (verifier)

1. 재로그인 뒤 `PrFirstPacket +28` 맵에 `newUserLevelTable=true`; HUD 레벨 아이콘 50, 차량 정보 Lv.200 유지.
2. 6000/241로 목적지에 20 m 폭 안에서 정차 → `McEvent` → `McObjectiveSuccess`(가장자리 8 m 안쪽에서도 되는지). GS 로그에 `onArriveDest:` 경고 없음.
3. 6200 성공 뒤 `RC627_MissionLog.S_Money` > 0(2 km면 약 510). GS 미션 로그 `(4) 1Km Rain = 1275`, `(6) Rain Ratio = 0.2`.
4. GS 기동 로그에 `GetMissionRewardTable`·`GetDestShapeList` 실패 없음.
