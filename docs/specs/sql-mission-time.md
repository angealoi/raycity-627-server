# SQL: 미션 제한 시간 (S1~S5) 설치 결과

2026-11-25, sql-impl. 명세 `mission-time-limit.md` 4.1. 대상: 공유 LocalDB `RC627H231127`, `GameDefinition` 만(한 트랜잭션). 서버 꺼짐 확인(설치기가 tasklist 로 거부 검사). 상태: **설치됨, 서버 호출 실기 미검증.**

## 바뀐 것 (값은 모두 임의 규칙)
| # | 대상 | 변경 | 행 수 |
| --- | --- | --- | --- |
| S1 | `MissionRewardTable.smallint5` | `60 + round(60(L-1)/49)` km/h (L1 60, L2 61, L3 62, L10 71, L25 89, L50 120) | 50 |
| S2 | 목표가 전부 종류 1인 미션 | `Tinyint4 = 1` (Int3 180 유지) | 60 (240~6140: 샘플 5 + full 55) |
| S3 | 위 60개 + 종류 30 3개 | `Smallint1 = 2` | 63 (S2·S4 행과 같은 행) |
| S4 | 목표가 전부 종류 30인 미션 6200~6202 | `Tinyint4 = 2`, `Int3 = 300` 유지 | 3 |
MissionList 갱신 합계 63행(명세의 "60개 + 3개"와 실제 행이 일치, 차이 없음). 미션 1 과 590 원본 미션은 그대로.

## 검사·검산
- 설치기 `install-mission-time627.py`: 모드 2/4 인 모든 행 `Int3 > 0` 검사(설치 전·후, 지금 3행, 위반 0). 기본은 읽기 전용, `--apply` 는 서버 가동 중이면 거부, 두 번째 실행은 변경 0.
- `MissionList` 분포 설치 후: (Tinyint4, Smallint1) = (1,1)×1 미션 1, (1,2)×60, (2,2)×3, (3,3)×182 (원본 590 등).
- 직접 SELECT: 6000 = flags 2, 모드 1, Int3 180, L1 속도 60 → 2 km 제한 130.0 s. 241 = 모드 1, L2 속도 61 → 128.0 s. 6200 = flags 2, 모드 2, Int3 300 → 300.0 s 고정. (식 `0x0066CA70`: ceil(d/(v×0.27779999)×1000)+10000 ms, 최소 60000)
- `GetMissionRewardTable`/`GetMissionList` 에 LOB 열 없음, 레벨 1..50 빈틈 없음.
- 백업: `verify-20261125\pre-install-mission-time\20261125-172248\` (`MissionRewardTable.csv` 50행 전체, `MissionList.csv` 바뀐 63행의 설치 전 값).

## S5 원본 반영
- `mission_reward_rule627.py`: `speed_kmh(level)`, `MODE_DEST=1`, `MODE_FIXED=2`, `FLAGS_GAUGE=2` 추가, `table_row` 가 속도에 사용(옛 `SPEED_KMH=1` 제거). `install-mission-reward627.py` 는 같은 규칙을 쓰므로 다시 돌려도 변경 0.
- `tools-quest\gen_quests.py`(미션 행 Smallint1=2, Tinyint4=1), `gen_extra.py`(Smallint1=2, Tinyint4=2).
- `quest-mission-full627.sql`(55행), `quest-mission-extra627.sql`(3행), `quest-mission-sample627.sql`(5행): 같은 값. 생성기를 다시 돌리지 않고 해당 값만 치환했고, `tools-quest\out\manifest.json`·`extra-manifest.json` 의 `generated_sql_sha256` 을 새로 계산해 넣었다(설치기 검사 방식으로 일치 확인).
- 재설치 시 full/extra 설치기의 MERGE 가 이 값으로 다시 쓰므로 되돌아가지 않는다(설치기 자체는 이번에 실행하지 않았다).

## 계약 밖·임의
- 속도 선형식, 방식 1/2 배정, 플래그 2 는 모두 임의 규칙. `Tinyint2`(미사용 미확인)는 3 유지.
- 알려진 위험(명세 7절): 클라이언트 예상 거리(MqAccept +40)가 0이면 방식 1은 항상 60초. 플래그 2 는 MqSuccess 의 평균 450 km/h 검사를 다시 켠다.

## verifier 가 실기에서 볼 지점
GameServer 재기동 후 6000 수락 → MrAccept `+32 = 1`, `+36` 약 120000~140000(60000 이면 클라이언트 거리 0), HUD 카운트다운. 6200 수락 → `+32 = 2`, `+36 = 300000`. 6000 성공 시 `RC627_MissionLog.S_EXP/S_Money > 0`(파티 플래그 가설). 6200 시간 초과는 DLL D1 이 없으면 끝나지 않는다(adapter-impl 영역).
