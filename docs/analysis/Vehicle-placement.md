# 627 차량 배치점과 NPC 재생성 타일

## 627 차량 배치

`MoFieldInfo`의 판독기 `0x00E4D7CA`는 지역 이름과 타일 XY 다음의 첫 배열을 52바이트 단위로 읽는다. 한 행의 처음 12바이트는 XYZ, 그다음 36바이트는 방향 행렬이다. `0x00E4D552`는 행의 `+48`에 있는 16비트 최저 레벨이 캐릭터 레벨 이하인 점만 검사한 뒤 3차원 제곱거리가 가장 작은 점과 방향을 반환한다. 두 구현은 `re_tools`의 IDA 의사코드로 확인했다. `+50`의 2바이트는 원시 값으로 보존했다. [판독기와 레벨 필터](static-audit/field-db-projection/vehicle-placement-re-tools.json)

상위 루틴 `0x00604462`는 로딩된 필드 정보부터 검사하고, 타일 쪽 위치와 요청점의 거리 제곱 한계를 512와 2048로 두 번 적용한다. 후보가 있으면 `0x00B3AC1D`가 Z 방향 지면 충돌을 확인한다. 따라서 아카이브 전체에서 계산한 최근접점은 실제 시험과 대조할 후보이며 순간의 로딩 상태까지 재현하지는 않는다. [차량 배치 경로](../runtime-627-headless-20261123-112708/npc-transform627-live/re-tools-evidence.json)

| 저장/요청 XYZ | 같은 지역의 레벨 1 최근접 배치점 | 런타임 대조 |
| --- | --- | --- |
| (-43.3951, 7.4984, 22.5395) | (-6, 5.5, 21.4509), 필드 32895, 37.46m | 약 1.225초 뒤 X=-6, Y=5.5 |
| (-5, 5, 21) | (-6, 5.5, 21.4509), 필드 32895, 1.21m | 약 0.985초 뒤 X=-6, Y=5.5 |
| (0, 0, 30), 580 신규 캐릭터 인자 | (4, -3.75, 21.2573), 필드 32640, 10.32m | 이 입력으로 배치 분기 재시험 필요 |

[요청과 결과 좌표 원본 로그](../runtime-627-headless-20261123-112708/npc-transform627-live/RESULT.md)

24개 지역의 아카이브에서 1,168개 타일과 3,688개 배치점을 검증했다. 모든 배치점의 XY는 헤더 타일과 일치한다. `g1` 아카이브의 한 타일은 내부 이름이 `l1`이므로 CSV에 두 이름을 보존한다. `data06`에 등록된 `gr`의 `fieldinfo` 아카이브는 자료에 없다. 590 패키지에 동봉된 클라이언트의 대응 아카이브는 24개 모두 627 원본과 SHA-256이 일치한다. [배치점 CSV](static-audit/field-db-projection/627-vehicle-placements.csv) · [SHA-256과 지역별 대조](static-audit/field-db-projection/vehicle-placement-comparison.json)

## 복원 DB의 NPC 재생성 타일

580의 `GetRegenPosList` 소비 경로는 3·4열의 타일 좌표로 필드 코드를 만들고, 5·6열의 XYZ를 별도로 읽는다. 627 캐시에서 복구한 퀘스트 NPC 99건은 6열의 XY로 계산한 타일이 보존된 필드 코드와 모두 일치한다. 수정 전 복원 590 DB에서는 총 68건 중 44건이 두 타일 좌표와 실제 XY가 달랐다. 이 가운데 미션 1은 두 벡터가 `(-46.3951, 7.498426, 21.78948)`이고 저장 타일이 (1000, 1000)이어서 필드 32896으로 계산됐지만, 실제 좌표는 타일 (999, 1000)과 필드 32895에 해당한다. [580 DB 소비 경로와 627 캐시](Implementation-readiness.md) · [수정 전 행별 대조](static-audit/field-db-projection/vehicle-placement-comparison.json)

로컬 복제 DB에서 두 XYZ가 같은 타일을 가리키고 627 월드 자산으로 타일을 확인할 수 있는 43건의 타일 번호를 고쳤다. `kr` 34건과 `t3` 9건이다. 현재 연결된 미션 NPC 일곱 항목이 모두 포함된다. 각 재생성 키, 지역 ID, 두 XYZ는 SQL 검증에서 원래 값과 대조했다. `GetRegenPosList`로 68행 전체를 다시 읽었고, 재실행 시 수정 대상이 0건임을 확인했다. 580 서버 7종을 다시 띄워 GameServer의 첫 응답까지 검증했다. [수정 스크립트](../runtime-627-headless-20261123-112708/repair-kr-regen-tiles.py) · [수정 전후 타일](../runtime-627-headless-20261123-112708/regen627-db-compat/applied.json) · [재실행 검증](../runtime-627-headless-20261123-112708/regen627-db-compat/reapply.json) · [서버 기동 기록](../runtime-627-headless-20261123-112708/regen627-startup-check/server-evidence.json)

`t4` 재생성 키 1019는 XYZ가 (1001, 1000)을 가리키지만 해당 627 타일이 없어 자동 조정 대상에서 제외했다. 후속 작업에서 627과 다른 지역 ID 14개 및 `b1`, `d1`, `n1`의 범위를 조정했다. 복제 DB에 저장한 `d1` 위치로 필드 입장과 지면 판정을 검증했다. NPC 대화와 포털 이동은 추가 시험이 필요하다. [수정 전 지역 및 타일 경계](static-audit/field-db-projection/vehicle-placement-comparison.json) · [지역 수정과 d1 실접속](../runtime-627-headless-20261123-112708/region627-db-compat/RESULT.md)
