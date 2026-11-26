# 딜 트렁크 프로시저 복구 (deal-trunk-fix627)

작성 2026-11-26. 파일: `deal-trunk-fix627.sql`, `install-deal-trunk-fix627.py`(dry-run 기본). **설치하지 않았다(서버 기동 중). 작성됨, 실기 미검증.**
상태 표기: 정적 확인 / 추론 / 미확인.

## 계약 근거
- 인자 타입: `raycity-627-server/docs/catalogs/db-procedures.csv` 행 123(GetTrunkItem)·195(Move)·196(Merge)·197(Replace). 칸·`@Result`·`@MaxStackCnt`·GetTrunkItem 출력은 tinyint, Merge 첫 인자는 bigint(이전 설치본은 int). 정적 확인.
- GetTrunkItem 결과셋 `bigint, tinyint, int, int`, 3열 ItemID의 정의 유형이 3이 아니면 `__debugbreak`: `analysis-v2/10-server580/GameServer/db/contracts-part1.md` 67절(GS `0x00531D90` l.100-134). RETURN 값은 읽지 않는다. 정적 확인(이 세션에서 IDA를 다시 열지는 않고 위 문서와 `inventory-move-failures.md` 1절의 주소를 인용).
- 성공 판정 `GS 0x00551270`: exec 성공 && RETURN 0. Merge만 `@Result`를 읽는다(≠0 → 오류 로그, 결과 0). `inventory-move-failures.md` 1.1·1.5절.
- 데이터 모델(DB 조회): 트렁크 = `RC_CarInventoryList.InventoryType 2`(2503개), `RC_GetInventoryItem`에 칸 유일 제약이 없다 — 한 칸에 같은 ItemID 행 여러 개 = 스택(예: 12585 트렁크 칸 0 포탈권 1 + 확성기 2).

## 계약 밖이라 정한 것 (임의, 확정 아님)
1. Move/Replace는 칸 전체(스택)를 옮기고 목적 칸 내용은 출발 칸으로 보낸다(스왑, 한 UPDATE). `InventoryItemIDX`·`ItemIDX`는 건드리지 않는다.
2. 두 인벤토리가 `RC_CarInventoryList`에서 같은 `CharacterID`가 아니면 거절(프로시저는 CharacterID를 받지 않는다).
3. 거절 시: Move/Replace는 `@Result=1`과 RETURN 1(서버가 `@Result`를 안 읽으므로 성공으로 오인하지 않게), Merge는 `@Result=1`·RETURN 0(서버가 읽음). 590 원본은 거절 분기가 없는 단순 UPDATE였다(그 관례와 다름).
4. Merge: 목적 칸에 다른 ItemID가 있거나 이미 `@MaxStackCnt`(>0)개 행이 있으면 거절. Replace: 출발 칸이 `@FromItemID`, 목적 칸이 `@ToItemID`(≠0)와 일치해야 함.
5. GetTrunkItem: `@InventoryType = 2`(추론; 이전 스텁은 3, `GetInventoryItem`은 차량 인벤토리 2). `@MaxInventorySize` = `RC_CarInfo.CarInventorySize`(트렁크 IDX → `RC_CarInventoryList.CarIDX`), 행이 없으면 0(THROW 하지 않음: 예외는 서버의 적재 실패가 되므로). `@CurrentInventorySize` = 돌려준 행 수. 4열은 0. 종류 3(`GameDefinition.dbo.RC_GetItemList.type`)만 반환, 칸·IDX 순.

## 데이터 정리(설치 스크립트 T2)
- 트렁크의 종류 ≠ 3(정의 없음 포함) 행 58개 = 38 스택(칸+ItemID 단위), 캐릭터 7명(91, 10982, 11038, 11083, 11131, 12579, 12585). 스택마다 같은 캐릭터의 garage(`GarageIDX`)의 빈 칸(0..InventorySize-1, 행이 하나도 없는 칸)으로, garage가 차면 창고(`RC627_CharacterWarehouse`)로 옮긴다.
- garage가 가득 찬 시험 캐릭터: 12579(30칸 중 29칸 사용·창고도 29칸) 스택 3개 중 garage 1(8664 → 칸 29), 창고 1(8684 → 칸 7), **8704는 갈 곳이 없어 트렁크에 남는다**(GetTrunkItem이 숨기므로 서버가 죽지 않는다; 설치 출력에 STAYS로 표시). 12585: 11154×2 → garage 칸 8, 나머지 4개 → 창고 칸 10~13. 창고로 간 것은 UI에서 창고 → garage 이동으로 꺼낸다(580 규칙상 가능).
- `InventorySize`를 늘리지 않았다(클라가 30칸 초과를 그리는지 미확인).
- 백업: `verify-20261125/pre-install-deal-trunk-fix-<stamp>/`(옛 프로시저 정의 4개, 이동 행 전체 CSV, plan.json, undo.sql). 단일 트랜잭션, 자체 시험(SAVEPOINT 롤백) 뒤 커밋.

## 시험 세팅 스크립트
`verify-20261125/set_item_test_spec.py`: 12579의 세트 1 예비 부품(8664·8684·8704)을 트렁크가 아니라 garage 목록에 넣도록 바꿨다(파일 수정만, 실행 안 함). garage 칸이 모자라면 기존대로 "넣지 못한 것"에 보고된다.

## verifier가 실기에서 볼 지점
1. 설치 후 12585·12579 진입: GS가 죽지 않음, `db_000x.log`에 `GetTrunkItem` 오류 없음.
2. 딜러에서 딜 상품(종류 3, 예 3490) 구입 → 트렁크에 보임 → 트렁크 안 칸 이동(일련번호 0개, `MoveDealInventoryItem`) 결과 1, 겹친 행 이동(`MergeDealInventoryItem`) 결과 1, DB의 `InventoryItemIDX` 불변.
3. 트렁크 → 장착/차고는 580 규칙상 여전히 거절(설계).
4. 남은 미확인: `@InventoryType` 2/3 중 어느 쪽인지, 627 클라 트렁크 창이 딜 전용인지, Merge의 스택·ItemID 거절이 실제 UI 흐름을 막지 않는지.
