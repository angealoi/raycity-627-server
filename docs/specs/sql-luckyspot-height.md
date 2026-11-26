# 럭키 스팟 높이 수정 (SQL) — 작성됨, 실기 미검증, 미설치

근거 명세: `lucky-rain-position.md` (z = 지면 위 높이, CL 0x00642BF1).

## 바뀐 파일 (WORK)
- `gen-luckyspot627.py`: z = 상수 `SPOT_HEIGHT = 1.00`(임의). 머리글의 "도로 높이 + 1.3 m" 정정. 고가 규칙 추가(임의): 후보 점에서 수평 12 m 안에 `road_kr.bin`(580 사본+627 사본)의 다른 도로가 3 m 넘게 위에 있으면 후보 제외. 제외된 후보 706개.
- `bonus-capsule-luckyspot627.sql`: VALUES 246행 재생성(ID·티어·타일 유지), INSERT 뒤에 멱등 `UPDATE ... JOIN (VALUES ...) WHERE 위치/티어/지역/타일 <> V.*` 배치 추가, 머리말 정정.
- `install-luckyspot-height627.py`(신규): 기본 dry-run, `--apply`, 서버 프로세스(gameserver/centerserver/rc627server/agent.exe)가 있으면 `--apply` 거부, 전체 `LuckySpotList` 백업 `verify-20261125\pre-install-luckyspot-height\<시각>\LuckySpotList.csv`, 설치 후 246행·z 전부 1.00 확인, `assert_no_lob_result_columns` 통과. 이 파일은 SQL 파일의 INSERT 배치에서 행을 읽는다.

## 위치가 바뀌는 행 (x/y 4행, 임의 규칙)
타일 (994,1008)의 4행(6270315..6270318)만 x,y가 바뀐다: 6270315 (-2846.25,4421.66) -> (-3049.54,4332.38), 6270316 -> (-2837.82,4419.54), 6270317 -> (-2956.72,4413.83), 6270318 -> (-2739.00,4583.57). 6270315는 고가 아래 점이라 제외돼 선택이 밀렸다. 타일·행 수·ID·티어는 불변이라 그룹 스폰 수는 그대로(10행 타일 3개, 7행 타일 2개 스폰). 고가 규칙으로 걸러진 다른 후보는 선택에 영향 없었음(다른 246행의 x,y는 그대로).

## dry-run (2026-11-25, 서버 가동 중에 실행)
```
246 rows to change (z not 1.00: 246, x/y replaced: 4), table rows 248
check ok: 246 rows, all z = 1.00, no LOB result columns
dry run, rolled back
```
주의: dry-run은 트랜잭션 안에서 246행 UPDATE 후 ROLLBACK한다(짧은 행 잠금, 커밋 없음). 확인용 SELECT 외 영구 쓰기 없음. 자리표시 2행(ID 1, 2)은 건드리지 않음. 6270315 외에 다른 행이 고가/터널 아래인지는 12 m, 3 m 규칙으로만 걸렀고 터널은 판별 못 함(미확인).

## 설치 (서버 내린 뒤)
`C:/Users/sadisty/Downloads/DEV/ray/runtime-627-headless-20261123-112708` 에서:
`PYTHONPATH=C:/Users/sadisty/Downloads/DEV/TOOLS/raycity-stack/python-env/Lib/site-packages "C:/Program Files/Python314/python.exe" install-luckyspot-height627.py --apply`
설치 후 GameServer 재기동 필수(기동 때만 GetLuckySpotList를 읽는다).

## verifier가 실기에서 볼 지점
1. `SELECT COUNT(*) FROM GameDefinition.dbo.LuckySpotList WHERE Int1 BETWEEN 6270101 AND 6270346 AND Nvarchar6 LIKE '% 1.00'` = 246.
2. 클라이언트 접속 1초 뒤 스팟이 도로 면 위 약 1 m에서 회전(공중·지붕·고가 위에 안 뜸), 지나가면 먹힘(`GoqEatLuckySpot`).
3. 땅에 묻히거나 안 먹히면 SPOT_HEIGHT를 0.7/1.3으로(임의값). 미션 아이템(종류 30, tier 5, 절대 z)과 `wire_eatitem.h`는 건드리지 않음.
