# 타일 열 수정과 빙고 카드 삭제 (2026-11-25, sql-impl)

상태: **설치됨, 서버 호출 실기 미검증.** 대상 LocalDB `RC627H231127`, 서버 꺼짐 확인 후 설치.

## 1. 미션 NPC 타일 열 (`GameDefinition.RC_GetRegenPosList`)

- 규칙(정적 확인 + 검산): `unknow3 = floor(x/512)+1000`, `unknow4 = floor(y/512)+1000` (PositionStand 기준). 590 원본 행 162개 중 161개가 이 식과 일치하고, 어긋난 1개는 PositionId 1019(RegionId 4100, 타일 1000,1000, 좌표 674.97,340.28 → 1001,1000)로 590 원본 그대로여서 건드리지 않았다. `LuckySpotList` 246행(6270101~)은 전부 일치(`gen-luckyspot627.py tile_of`와 같은 식).
- GS 사용(정적 확인, analysis-v2 `gs_plain.ndjson`): `NpcResManager::initialize` 0x00496A00이 행마다 키 `(unknow3-872) | (unknow4-872)<<8 | RegionId<<16`로 등록하고, 존 타일 객체 생성 0x00690A40도 같은 키와 이웃 8타일(`ii+kk-873`)을 쓴다. 따라서 NPC는 자기 타일과 이웃 타일의 클라이언트에게만 간다. 미션 슬롯 47개가 모두 999/1000이라 원점 근처 접속자에게는 먼 곳 슬롯이 오고, 실제 NPC 근처 접속자에게는 안 간다 = 실기 관찰과 일치(키 구성은 정적 확인, "주변 타일만 보낸다"는 소비 쪽 목록 전송은 추론).
- 원인: `quest-mission-full627.sql`(001~044)과 `quest-mission-extra627.sql`(045~047)의 생성기가 타일 열에 상수 999/1000을 썼다.
- 바뀐 행: 47 (627100001~047). 프로젝트가 넣은 다른 위치 표 점검: `DestList`/`DestShapeList`/`RC_GetDestAreaList`/`DestGroupList`/`RC_GetDealShopPolList`/`RC_QuestNpcList`/`RC627_*`는 좌표만 있고 타일 열이 없다. 6270000xx 5행(RC_GetRegenPosList)은 이미 일치. 타일 열이 있는 다른 표(`RC_GetStockList` 등 unknow3/4)는 좌표와 무관한 값이라 대상 아님.
- 새 타일은 전부 RegionCode 0(kr)의 min/max 범위(985..1015, 991..1019) 안이고, PositionMove와 PositionStand는 같은 타일이다.
- 파일: 설치기 `install-tile-fix627.py`(기본 읽기 전용, `--apply`, PositionId 627000000 이상만, 재실행 0행). 백업 `verify-20261125\pre-install-tile-fix\20261125-171146\RC_GetRegenPosList.csv`. 생성기 `tools-quest\gen_quests.py`, `tools-quest\gen_extra.py`가 좌표에서 타일을 계산하도록 고쳤고, 이미 만들어진 `quest-mission-full627.sql`/`quest-mission-extra627.sql`(47행)은 `tools-quest\patch_tiles.py --apply`로 같은 값으로 고치고 manifest 해시를 갱신했다(설치기의 해시 검사 통과, 원본 파일 백업 `verify-20261125\pre-install-tile-fix\files\`). `install-mission-npc-pos627.py`는 슬롯을 옮길 때 타일도 같이 갱신하도록 고쳤다(지금 옮길 슬롯 0개).
- 설치 뒤: `EXEC dbo.GetRegenPosList` 214행, 627100001 → (1000,1000), 627100019 → (992,1011), 627100047 → (1000,1000). 열 순서·타입 불변(UPDATE만).
- 임의 규칙: 없음(타일 식은 원본 검산). 임의인 것은 PositionId 627000000 이상만 고친다는 범위와 1019를 건드리지 않은 점.

## 2. 빙고 카드 삭제

- GS `PqDeleteBingoCard`(0x00576B00)는 `DeleteBingoCard`가 아니라 `SetBingoCardState @BingoCardIDX=요청+0x14, @BingoCardState=0`을 부른다(0 = 삭제, 2 = 보상 완료). EXEC가 성공해야 응답 결과 0, 이어서 세션 목록에서 카드를 뺀다(정적 확인).
- 이미 설치된 `SetBingoCardState`는 `RC627_PlayerBingoCard.CardState`를 0으로 바꾸고 `BingoCardList` 행을 지운다. 카드·칸 행은 남는다(소프트 삭제). 실기에서 "행이 그대로"로 보인 것은 이것이다(상태 열은 안 봤다). `GetBingoCellList`, `SetStampBingoCell`, `SetBingoReward_Item`은 모두 CardState=1만 다룬다. 임의 결정: 행을 물리적으로 지우지 않고 기록으로 남긴다.
- 고친 곳: `GetBingoCardList`가 `BingoCardList`만 읽어 상태 0/2인 카드의 목록 행이 남아 있으면 계속 보냈다. 이제 `RC627_PlayerBingoCard`와 LEFT JOIN해 CardState=1(플레이어 행이 없으면 보임)만 낸다. 열(BingoCardIDX int, BingoCardID int)·정렬 불변. 파일 `install-bingo-delete-fix627.py`, 원본 SQL `bingo-player627.sql` 같은 변경.
- 설치: `GameDB00`(GameDB* 중 유일). 백업 `verify-20261125\pre-install-bingo-delete-fix\20261125-171327\GameDB00.GetBingoCardList.sql`. LOB 열 검사 통과.
- 직접 실행(시험 카드 1행, 롤백, 시험 뒤 세 표 0행): 삭제 전 목록 `[(33,1)]` → `SetBingoCardState 33,0` → 목록 `[]`, CardState 0, 남은 목록 행도 숨김, 삭제 카드의 `GetBingoCellList` 칸 0행. 같은 카드를 한 번 더 삭제해도 성공(멱등).

## 재기동

GameServer와 RaceAgent(둘 다 `GetRegenPosList`를 기동 때 읽는다)를 다시 띄워야 타일이 적용된다. 빙고는 프로시저라 재기동 불필요.

## 실기에서 볼 것

- 원점 근처 접속: 먼 슬롯(627100019 등) 안 옴. 627100019 근처 접속: 그 NPC가 `PcAddNpc` 목록에 들어옴. 6202(627100047)는 7m 앞에서 보임(좌표가 도로 위인지는 별개).
- 타일 경계 이동 때 주변 NPC가 추가/제거되는지.
- 빙고: 본인 카드 삭제 후 `RC627_PlayerBingoCard` 행이 CardState 0이고, 재접속 후 카드 목록에 안 나오는지.
