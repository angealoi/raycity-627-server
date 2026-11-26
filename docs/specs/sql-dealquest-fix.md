# 딜러 퀘스트 매달린 참조 수정 (임의 작성)

작성: 2026-11-25. 상태: **설치됨(공유 `RC627H231127`, GameDefinition), 실기 미검증.** 서버·클라이언트 안 띄움. 테스트 계정 데이터 미접근.

## 원인 (정적 확인 + DB 확인)
- `PqTalkDealClient`(0x006E4270) → `sub_6DEAD0`: 딜러의 퀘스트 ID 벡터(딜러+28)를 돌며 `sub_6A03B0(id)`로 퀘스트 매니저에서 정의 조회, 0이면 `__debugbreak`(0x6DEB33). 벡터는 기동 때 `GetDealQuestList(@DealShopID int, @CountryCode nvarchar(1))`(본문: `SELECT QuestID FROM DealQuestList WHERE DealShopID AND CountryCode`)로 채움. 'kr' 은 1글자로 잘려 'k' 행만 읽힘.
- `DealQuestList`(GameDefinition) = KR 캐시 `data02.post`(상점 → 퀘스트 ID, 142행 'k') + 580 자리표시 1행 (1677,'0',0). 퀘스트 정의는 `data16.b`(NPC → 퀘스트 ID)에서만 만들어서 두 ID 집합이 겹치지 않았다(143/143).
- 캐시에는 딜러 퀘스트의 내용(이름·목표·보상)이 없다. 목록 원본(상점 → ID)은 이미 동기화돼 있어 바꿀 것이 없었고, 행을 지우면 딜러 퀘스트가 사라지므로 **정의를 추가**하는 쪽으로 했다.

## 한 일
| 표 | 변화 |
| --- | --- |
| `RC_GetQuestList` | +142 (ID 4002~4820) |
| `QuestOJTList` | +142 (목표 1개, 종류 14 딜러 방문) |
| `QuestRewardList` | +426 (종류 1 경험치, 2 차량 경험치... 아래 규칙) |
| `DealQuestList` | -1 (1677,'0',0) |

## 임의 규칙 (원본 627 DB 없음)
- 이름 `<상점명>의 의뢰 <n>`(n = 상점 안 ID 순번), 설명 `[대상 상점]을(를) 방문하세요.`, 제공 문구 `<상점명>의 의뢰입니다.`, 완료 문구는 NPC 퀘스트와 같음. 조건 열은 `gen_quests.py`와 같음(반복 0, 레벨 범위 `level~255`, 차량 레벨 1~255, 기간 2000-01-01~2079-06-01).
- 레벨: 142개를 ID 오름차순으로 1~45에 균등 배정(1·45는 양끝).
- 목표: 다른 상점 방문. 대상 = 상점 ID 정렬 순서에서 (자기 위치 + 1 + 16×상점 안 순번) 번째(자기 자신이면 다음). 판정은 `PqTalkDealClient` → `0x0069B900`(정적 근거는 `sql-quest-mission-full.md` 5절).
- 보상: `(1 → 종류 1, 2 → 종류 3 Rain, 3 → 종류 2)` 순서는 기존 `gen_quests.py`와 같다: 경험치 `max(10, 0.25 × 레벨 단계 경험치)`, Rain `round10(300+70×레벨)`, 차량 경험치 `max(5, 0.25×차량 단계/2)`. 아이템 보상·선행 퀘스트 없음.
- 삭제한 자리표시 행은 국가 '0' 이고 퀘스트 ID 0: ID 0 은 정의할 수 없고(GS 가 ID 0 에서 중단) 서버가 '0' 국가로 묻지 않는다.

## 전수 점검 (GameDefinition, 읽기)
| 참조 | 매달린 수 | 판단 |
| --- | --- | --- |
| `DealQuestList.QuestID` → 퀘스트 | 143 → **0** | 수정함 |
| `ChainQuestList`(1,1)·`QuestOJTList`/`QuestRewardList`/`QuestMissionReward` 퀘스트 1, `QuestOJTList` 퀘스트 12(행 1개씩) | 각 1 | 590 자리표시. 서버는 퀘스트 ID 로만 조회하므로 도달 불가. 안 건드림 |
| `RC_QuestNPCSlotList.QuestNPCId` → 퀘스트 | 149 | sync-2 의 (NPC id, '0') 행(NPC 0 아래의 가짜 퀘스트 번호). 7차 명세 2절 1번 결정대로 둠. 서버는 없는 ID 를 건너뜀(`0x006A77B0`), 기동 중 실기에서 문제 없었음 |
| `RC_QuestNPCJobList.QuestNpcId`(1021) → NPC | 1 | 도달 확인 못 함(직업 목록은 NPC 로 조회). 안 건드림 |
| `RC_NpcResList.ResQuestNpcId` → NPC | 131/179 | 이 표의 열 의미가 NPC 정의 ID 가 아닐 가능성(자원 표). 미확인, 안 건드림 |
| `MissionItemReward.int2` → 아이템 | 1 (아이템 10, 미션 1 자리표시 행) | 미션 1 은 정의된 미션 아님이면 도달 불가. 안 건드림 |
| `MissionNpcSlotList` 포트 100 → 위치 표 | 1 (미션 288) | 590 시험 행. 미션 288 의 스폰 위치만 없음. 안 건드림(이 일의 범위 밖) |
| `RC627_StockStageItem.ItemID` → 아이템 | 2 (20501, 20234) | 정의 없는 아이템. 상점 쪽 별도 점검 필요. 안 건드림 |
| `RC_ItemTransform.ItemId` → 아이템 | 5,235 | 열 의미 불명(키가 아이템 ID 가 아닌 것으로 보임). 미확인 |
| 딜러 판매 아이템·상점 위치·퀘스트 목표(NPC 551/딜러 144+142/미션 110)·퀘스트 보상 아이템·딜 클라이언트 | 0 | 정상 |
- GS 가 기동 때 null 역참조로 죽는 후보(`__debugbreak`)는 딜러 퀘스트 한 곳뿐이었다. 위 표의 남은 것들은 기동 목록에 없거나 ID 로 조회되는 경로가 없다(정적 추정, 도달 경로 전수 확인은 아님).

## 설치·확인
- 설치기 `install-dealquest-fix627.py`(dry-run 기본, `--apply --servers-stopped`, 한 트랜잭션, NOT EXISTS 삽입이라 재실행 안전, 두 번째 패스 0행을 설치기가 검사, 백업 CSV, `assert_no_lob_result_columns`).
- 설치 뒤 SELECT: `DealQuestList` 142행 매달린 0, `GetQuestList` 1,596행. `EXEC GetDealQuestList 1677,'kr'` → 1열 (4050, 4047).

## verifier 가 실기에서 볼 지점
1. 딜러(예: 상점 14245, 1677)에서 `PqTalkDealClient` → `PrTalkDealClient` 이 오고 GS 가 안 죽음(+40 딜 퀘스트 ID, +37 플래그).
2. `PqGetDealQuest` → `PrGetDealQuest` 의 QuestInfo 목록(퀘스트 2개)이 보이고 수락 → 딜러 방문 목표 진행 → 보상.
3. 이름 접두 `(Lv%d)` 표시와 퀘스트 이름의 한글.
