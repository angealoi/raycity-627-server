# RayCity 627 데이터베이스 (SQL 스크립트)

RayCity 627 KR 복원 서버가 쓰는 SQL Server 데이터베이스 8개를 T-SQL 스크립트로 담은 폴더다. **사용자 데이터가 없는 초기 DB**다: 계정·캐릭터·길드·인벤토리·우편·기록 같은 사용자 행은 하나도 없고, 서버가 기동할 때 읽는 정의·설정 데이터만 들어 있다.
스크립트만 실행하면 되고 파이썬은 필요 없다.

| 데이터베이스 | 용도 |
|---|---|
| `GlobalAccount` | 계정·길드·캐시·로그인 (표는 모두 비어 있음; 메시지 표 등 시드 3개만 행이 있다) |
| `GameDB00` | 캐릭터·차량·인벤토리·월드 상태 (표는 비어 있음; 기본 스킬 표·점령 지역 표 등 시드만 행이 있다) |
| `GameDefinition` | 아이템·퀘스트·미션·지역 등 정의 자료 |
| `GameEvent` | 이벤트·로그인 이벤트·캡슐·모터쇼 일정 (참여·기록 표는 비어 있음) |
| `GameStat` / `GameReport` / `GameCoupon` | 통계(비어 있음) / 신고(비어 있음) / 쿠폰(쿠폰 정의 3개 샘플만, 사용 내역은 비어 있음) |
| `Ray627TransformReference` | 변환 규칙 참고용 정의 사본 |

## 설치

필요한 것: SQL Server 또는 LocalDB(SQL Server 2012 이상 문법만 썼다. 실제로는 2022 LocalDB 에서만 시험했다)와 `sqlcmd`(SQL Server 명령줄 유틸리티). 둘 다 PATH에 있으면 된다.

```
install.cmd [서버] [RC627GameLocal 로그인 암호]
install.cmd (localdb)\RC627 <암호>          :: 기본 서버는 (localdb)\RC627, 없으면 만든다
```

- 서버 프로세스가 쓰는 SQL 로그인 `RC627GameLocal` 은 두 번째 인자의 암호로 만든다(`00_login.sql`). 암호는 스크립트 어디에도 적혀 있지 않다. 암호를 주지 않으면 로그인과 그 데이터베이스 사용자는 만들지 않는다. 암호에 `% ^ & " '` 는 쓰지 말 것.
- 환경 변수 `SQLCMD`(sqlcmd 경로), `SQLCMD_ARGS`(기본 `-E`, Windows 인증)로 바꿀 수 있다.
- 이미 같은 이름의 데이터베이스가 있으면 아무것도 바꾸지 않고 멈춘다. 다시 설치하려면 직접 지우고 실행한다.
- 데이터베이스 파일 경로는 적혀 있지 않다. 인스턴스의 기본 데이터·로그 폴더에 만들고, 같은 이름 파일이 있으면 `이름_1` 로 피한다.

## 첫 계정 만들기

DB는 비어 있으므로 서버를 올리기 전에 계정을 하나 만든다. 서버 폴더(`627SERVER`)에서:

```
rc627server.exe --account add <id> <password>
```

계정 ID 는 영문·숫자와 `_ . - @` 로 1~32자, 암호는 공백 없는 ASCII 1~64자다. 런처가 `GlobalAccount.dbo.AddAccount` 로 계정 행을 만들고 암호 검증값을 `RC627_TestCredential` 에 쓴다. 게임 로그인 창에서 이 ID 와 암호로 들어가 캐릭터를 만든다(첫 캐릭터가 만들어지면 `GameDB00` 의 캐릭터·차량 표가 채워진다). 암호를 바꾸려면 `--account passwd <id> <password>`.

## 비운 표 / 남긴 표

원본(시험 운영 DB)에서 사용자·실행 상태를 가진 표를 비웠다. 표 이름만이 아니라 그 표를 쓰는 프로시저(`AddAccount`, `AddCharacter`, `InitFromAS` 등)가 넣는 행인지로 갈랐다. IDENTITY 는 처음 값(1)으로, 시퀀스는 아래 시작값으로 되돌렸다.

- `GlobalAccount` 비운 표 43개: `AdminIPList`, `RC_Account`, `RC_BanIP`, `RC_GetFriendList`, `RC_GetServiceItem`, `RC_Session`, `RC627_AccountBanLog`, `RC627_AccountBanTerm`, `RC627_AccountSession`, `RC627_AntiAddict`, `RC627_BonusTime`, `RC627_CashCharge`, `RC627_CashErrorLog`, `RC627_CashLog`, `RC627_DelCharLog`, `RC627_ExtremeRace`, `RC627_ExtremeRaceResult`, `RC627_FreeItemLog`, `RC627_GuildBattleLog`, `RC627_GuildDailyLog`, `RC627_GuildHistory`, `RC627_GuildLogo`, `RC627_GuildPlayLog`, `RC627_GuildPointChange`, `RC627_GuildPointReservation`, `RC627_GuildRaceResult`, `RC627_GuildRecruitment`, `RC627_GuildSkill`, `RC627_GuildSkillBonus`, `RC627_GuildSkillImprove`, `RC627_ICafeIP`, `RC627_LoginFail`, `RC627_LoginTicket`, `RC627_Notice`, `RC627_PublisherAccount`, `RC627_TestCredential`, `RC627_TimeAttackBest`, `RC627_TournamentRoundResult`, `RC627_TournamentSchedule`, `RC627_TournamentTeam`, `RC627_ZoneTournamentApply`, `RC627_ZoneTournamentRound`, `ZoneTournamentSchedule`
- `GameDB00` 비운 표 74개: `BingoCardList`, `CarUpgradeInfo`, `GetSkillImprove`, `GuildOilSkill`, `IDX_GuildGroupList_Table`, `IDX_GuildInfo_Table`, `PersonalShop`, `RAY_BonusCapsule`, `RAY_CashBalance`, `RAY_CashLog`, `RAY_PlayEventLog`, `RAY_QuestAutoPoint`, `RC_CarInfo`, `RC_CarInventoryInfo`, `RC_CarInventoryList`, `RC_CharacterInfo`, `RC_CharacterPassword`, `RC_CharacterState`, `RC_CheatLog`, `RC_ClassRaceResult`, `RC_ClassRaceTournamentState`, `RC_Enchant`, `RC_GetCarList`, `RC_GetGift`, `RC_GetInventoryItem`, `RC_GetInventoryItem2`, `RC_GetSkillListOwner`, `RC_MatchRacing`, `RC_Shortcut`, `RC_Trade`, `RC_TrunkItem`, `RC627_Auction`, `RC627_AuctionEscrow`, `RC627_BrotherInventoryMigration`, `RC627_CarExt`, `RC627_CarFuelSkill`, `RC627_CharacterRelax`, `RC627_CharacterWarehouse`, `RC627_ConnLog`, `RC627_DealClient`, `RC627_DealInventory`, `RC627_DealPurchase`, `RC627_GameOption`, `RC627_GuildGroup`, `RC627_GuildLeave`, `RC627_GuildMember`, `RC627_GuildNameUsed`, `RC627_InventoryError`, `RC627_ItemUse`, `RC627_Mail`, `RC627_MissionLog`, `RC627_NW_GetPCInventory_Table`, `RC627_PersonalShop`, `RC627_PersonalShopPrice`, `RC627_PersonalShopRefusal`, `RC627_PlayerBingoCard`, `RC627_PlayerBingoCell`, `RC627_PlayEventVisit`, `RC627_QuestLog`, `RC627_QuestObjectiveLog`, `RC627_RacerResult`, `RC627_RenameRequired`, `RC627_RoadFightLog`, `RC627_RoadFightState`, `RC627_SkillPointSpend`, `RC627_StockGift`, `RC627_ThanksPoint`, `RC627_TradeDone`, `RC627_TradeWait`, `RC627_TutorialLog`, `RC627_WarehousePassword`, `RoadFightEventLog`, `SkillUsingInfo`, `TrunkItem`
- `GameEvent` 비운 표 14개: `Rc_LoginEvent`, `RC627_AccountDice`, `RC627_CapsuleReward`, `RC627_CharacterTrack`, `RC627_CharacterTrackArchive`, `RC627_EventApplication`, `RC627_EventApplicationArchive`, `RC627_Facebook`, `RC627_LoginEventClaim`, `RC627_MotorShow`, `RC627_MotorShowRank`, `RC627_MotorShowVote`, `RC627_TrackWeekly`, `RC627_TrackWeeklyArchive`
- `GameStat` 비운 표 6개: `AddCrashDumpLog`, `Rc_GameConcurrentUser`, `RC627_ClientCrash`, `RC627_FirstInstall`, `RC627_GameDayReport`, `RC627_GameSummaryReport`
- `GameCoupon` 비운 표 1개: `RC627_CouponUse`
- `GameReport`: 표 없음. `GameDefinition`, `Ray627TransformReference`: 전체가 정의 데이터이므로 모든 표를 그대로 둔다.

행이 남아 있는 시드·정의 표(비우지 않음, 값 확인 완료):

| DB | 표 | 행 | 내용 |
|---|---|---|---|
| `GlobalAccount` | `Sequence` | 1 | `SEQ_INVENTORY_ID` 현재값 100001989 (590 원본 DB 의 시작값). 캐릭터를 만들 때마다 2씩 오른다 |
| `GlobalAccount` | `RC627_DBMessage` | 29 | 서버 메시지 문구 |
| `GlobalAccount` | `Tmp_GuildMemberList` | 1 | 원본에 있던 값 1 짜리 형식 행(어떤 프로시저도 쓰지 않음) |
| `GameDB00` | `ZoneInfo` | 10 | 지역별 점령 길드 `ZoneMasterGuildIDX` = 0 (점령 길드 없음) |
| `GameDB00` | `RC627_GuildIdxSeq` | 1 | `LastGuildIDX` = 0 (첫 길드가 1번이 된다) |
| `GameDB00` | `RC_GetSkillListOwnerallUSER` | 136 | 모든 사용자에게 기본으로 주는 스킬 |
| `GameDB00` | `RC_GetSkillList` | 650 | 원본의 CharacterID 0 짜리 스킬 목록(어떤 프로시저도 쓰지 않음) |
| `GameDB00` | `RC_GetMailList` | 1 | 원본에 있던 값 1 짜리 형식 행 |
| `GameEvent` | `RC627_CapsuleMachine`, `RC627_CapsuleMachineState` | 157, 18 | 캡슐 머신 정의와 재고(판매량 `Sold` = 0) |
| `GameEvent` | `RC627_EventList`, `RC627_LoginEvent`, `RC627_LoginEventStock` | 1, 1, 1 | 이벤트·로그인 이벤트 정의 |
| `GameEvent` | `RC627_MotorShowSchedule`, `RC627_MotorShowReward` | 52, 364 | 주간 모터쇼 일정과 보상(누적 금액 `AccumulateMoney` = 0). 일정은 2026-11-23 주부터 52주다 |
| `GameEvent` | `Rc_EventList`, `Rc_MotorShowScheduleList` | 1, 1 | 원본에 있던 정의 행 |
| `GameCoupon` | `RC627_Coupon`, `RC627_CouponReward` | 3, 3 | 시험용 쿠폰 정의 샘플 3개(발급 번호 1~3). 쿠폰을 쓰지 않으려면 행을 지워도 된다 |


## 데이터베이스마다 들어 있는 파일 (실행 순서)

| 파일 | 내용 |
|---|---|
| `01_database.sql` | `CREATE DATABASE`(원본과 같은 콜레이션·호환성 수준·복구 모델), 표 형식, 시퀀스 |
| `02_procedures.sql` | 저장 프로시저. 표보다 먼저 만든다(원본에는 지금 없는 열을 적은 프로시저가 있어, 표가 있으면 만들어지지 않는다) |
| `03_tables.sql` | 표(열·기본값·IDENTITY·계산 열)와 기본 키·고유 키·인덱스 |
| `04_data_*.sql` | 데이터(정의·시드 행만; 표가 모두 비어 있으면 파일이 없다) |
| `05_functions_views_triggers.sql` | 함수·뷰·트리거 (트리거는 데이터를 넣은 뒤에 만든다) |
| `06_constraints.sql` | CHECK·외래 키, IDENTITY 현재 값 복원 |
| `07_security.sql` | 데이터베이스 사용자·역할·권한 |

모든 파일은 UTF-16LE(BOM)이다. 프로시저·함수·트리거 정의는 `sys.sql_modules` 의 문자열을 줄 단위로 이어 붙여 `EXEC` 하므로 저장된 텍스트가 원본과 글자까지 같다(줄바꿈 포함).
프로시저를 만들 때 `다른 데이터베이스의 개체가 없다` 는 경고가 나오는 것은 정상이다(8개가 모두 만들어진 뒤에는 해결됨). `Caution: Changing any part of an object name` 도 정상이다(원본에서 이름을 바꾼 프로시저 6개를 같은 방식으로 되살린다).

## 내보내지 않은 것

사용자 데이터(위 "비운 표")는 구조만 담고 행은 담지 않았다.
우리 설치 스크립트가 남긴 백업 표(이름에 `Backup` 또는 `bak` 이 들어간 표)는 어떤 프로시저도 쓰지 않으므로 뺐다:

- `GameCoupon` (1): `RC627_Backup_Round70_RC627_CouponReward`
- `GameDB00` (7): `RC627_Backup_Round54_Inventory`, `RC627_Backup_Round54_Nul`, `RC627_Backup_Round58_TownCode`, `RC627_Backup_Round75_Proc`, `RC627_Backup_Round76_Proc`, `RC627_Backup_Round76_Recruit`, `RC627_Backup_S70_ConnLog12912`
- `GameDefinition` (30): `bak_round88_QuestNpcModel`, `bak_round88_QuestOJTList`, `RC_GetQuestList_bak_r74daily`, `RC627_Backup_Round53_RegenPos`, `RC627_Backup_Round58_MissionLevel`, `RC627_Backup_Round58_OJT`, `RC627_Backup_Round58_RegenPos`, `RC627_Backup_Round67_MissionItemReward`, `RC627_Backup_Round67_MissionList`, `RC627_Backup_Round67_MissionNpcSlotList`, `RC627_Backup_Round67_MissionOJTList`, `RC627_Backup_Round67_QuestOJTList`, `RC627_Backup_Round67_RC_GetQuestList`, `RC627_Backup_Round67_RC_GetRegenPosList`, `RC627_Backup_Round67_RC_QuestNPCJobList`, `RC627_Backup_Round67_RC_QuestNpcList`, `RC627_Backup_Round70_MissionGlobalReward`, `RC627_Backup_Round70_MissionGlobalRewardItemRate`, `RC627_Backup_Round70_RC_GetItemList`, `RC627_Backup_Round70_RC627_StockStageCar`, `RC627_Backup_Round70_RC627_TransformSteps`, `RC627_Backup_Round71_DestList`, `RC627_Backup_Round71_MissionGlobalReward`, `RC627_Backup_Round71_MissionGlobalRewardItemRate`, `RC627_Backup_Round71_MissionItemReward`, `RC627_Backup_Round71_MissionList`, `RC627_Backup_Round71_MissionNpcSlotList`, `RC627_Backup_Round71_MissionOJTList`, `RC627_Backup_Round71_RC_GetRegenPosList`, `RC627_Backup_Round92_TransformSteps`
- `GameEvent` (1): `RC627_Backup_Round70_RC627_CapsuleMachine`
- `GlobalAccount` (6): `RC627_Backup_Round58_ProcDef`, `RC627_Backup_Round73_Proc`, `RC627_Backup_Round74_ServiceItem`, `RC627_Backup_Round78_Nul`, `RC627_BanBackup_Round59`, `RC627_DefBackup_Round59`

## 알려진 차이 (원본과 같지 않은 곳)

- 로그인 없이 남아 있던 옛 사용자(`Raycity`, `sgGameAcc`, `dark_raycity`, `DRC_GameDB00`, `DRC_WEBSITE`, `web` 등)는 `WITHOUT LOGIN` 사용자로 만든다. 이름·역할·권한은 같다.
- `GlobalAccount` 의 기본값 1개와 계산 열 1개는 `CONVERT(.., getdate(), 0)` 의 스타일 인수가 `(0)` 으로 다시 저장된다(의미 동일).
- 원본의 `AUTO_CLOSE ON`, `PAGE_VERIFY TORN_PAGE_DETECTION` 은 가져오지 않았다(기본값 사용).
- 삭제된 열 때문에 비어 있던 `column_id` 번호는 다시 매겨진다(열 순서는 같다).
- 시퀀스 `RC627_SkillUsingSequence` 는 1 에서 시작한다.
