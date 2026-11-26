# 아이템 종류 전수 목록과 실기 검증표 (2026-11-25, re-analyst)

상태 표기: `정적 확인`(의사코드·디스어셈블리·DB 본문을 직접 읽음) / `DB 확인`(LocalDB `RC627H231127` SELECT) / `추론` / `미확인`. **실기 확인 없음.** 서버·클라이언트·IDA 쓰기·DB 쓰기는 하지 않았다.
주소 접두: `GS` = 580 GameServer.exe(원본 `580server\GS\GameServer.exe`), `RA` = 580 RaceAgent.exe, `CL` = 627 KR 분석 PE(`627-original-analysis\executable\Raycity627KR-analysis.pe`). 의사코드는 `580server2\evidence\*\pseudocode.ndjson.gz`, `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz`.

## 0. 먼저 읽을 것 (결론)

1. **아이템 정의는 77개 종류, 15,082행**(`GameDefinition.dbo.RC_GetItemList`, `GetItemList`가 한글 이름을 덧씌워 돌려줌). KR 캐시 04(15,015행)의 모든 ID가 DB에 있고 종류 값도 전부 같다. DB에만 있는 67행은 590 잔재(종류 104~114·201·12·5, 예 6672~6682, 627043)다 — DB 확인. 종류별 장착 옵션 후보(`GetItemEquipOptionList`)도 KR 캐시의 l80/l92/l104 목록과 종류별 개수까지 일치한다 — DB 확인 + 캐시 행 집계.
2. **차량 성능(엔진·가속·부스터 등 물리 능력치)은 627 클라이언트가 계산한다. 서버는 계산하지도 보내지도 않는다.** GS의 능력치 재계산 `GS 0x005A80E0 → 0x006C32B0`은 옵션 묶음을 모은 뒤 `US_` 계열 네 개(`opUS_MissionGauge` → 세션 +2520, `opUS_MissionTime` → +2528, `opUS_Angel`, `opUS_PCBang`)만 읽는다(`GS 0x00561790`, `0x00561980`, `0x00561490`, `0x00484700`) — 정적 확인. `EG_`/`BT_`/`BK_`/`TI_`/`ST_`/`US_MaxSP`/`US_MovAttackDamage` 같은 성능 옵션은 서버의 어떤 함수에서도 이름으로 읽히지 않는다(GS·RA 문자열 전수 검색) — 정적 확인. 따라서 "외형 스탯·세트 옵션·파츠 옵션이 적용되는가"의 대부분은 **클라이언트 화면(차량 정보 창·주행 감각)에서만** 확인할 수 있고, 서버 쪽 검증 대상은 미션 게이지·미션 시간·PC방·천사 옵션과 DB 행(옵션 값이 제대로 저장·복원되는가)이다.
3. **세트 효과 규칙**: 세트(1,078개)의 **구성 아이템이 전부** 장착돼야 하고(부분 세트 단계 없음), 칸 27~38(외형2)에 낀 것은 세지 않는다. 서버 `GS 0x00484470`·클라이언트 `CL 0x0048BB5E`가 같은 코드다(클라이언트는 48칸, 칸 44 제외) — 정적 확인. 클라이언트 문자열 `stCantEffectSetItem` "외형2셋은 아이템의 성능이 구현되지 않습니다(세트효과, 인챈트 효과)"가 같은 규칙을 말한다.
4. **외형 아이템(종류 101~116) 자체에는 옵션이 하나도 없다**(DB의 장착 옵션 후보 0개, 107 한 개 예외) — DB 확인. 외형 파츠가 주는 능력치는 ① **세트 효과**, ② **소켓의 쥬얼·룬**(종류 104·105·106·108·109·110·112·114만 소켓 가능, 칸 27 미만에서만 합산), ③ 클라이언트 JMD의 `EquipID` 기본 성능(추론) 세 가지다.
5. **부적(종류 10·30)**: 아이템 정의의 `SkillID`(+60)·`CharmType`(+62 = 스킬 레벨)로 `RC_GetSkillInstanceList` 한 행을 골라 사용 중 스킬로 넣는다(`PqUseCharmItem` → `GS 0x006578B0`) — 정적 확인. 배율이 실제로 곱해지는 곳은 **미션 성공 보상 `GS 0x006703C0` 한 곳뿐**이다(경험치 1005, 차경험치 1002, 레인 1004, 뻥튀기 1006, 길드 0x335). 레이스·RUN·럭키 스팟 보상에는 쥬얼 부적(1001)만 적용되고 경험치·레인 부적은 적용되지 않는다 — 정적 확인(효과 ID 상수 전수 검색: 0x3EA/0x3EC/0x3ED/0x3EE를 읽는 함수는 `0x006703C0` 하나). RA에는 부적 코드가 없다.
6. **정적으로 확실한 결함 후보**는 9절에 7건. 가장 큰 것: (D1) 서버의 옵션 합산이 칸 27 이상(엠블럼 43·터보 46·47번 칸, 세이버 41번 칸)을 무시해 클라이언트와 `US_MissionGauge` 값이 갈린다, (D2) 시험 캐릭터의 장착 부품이 전부 옵션 0으로 저장돼 있어 "파츠 옵션 효과"를 실기로 볼 수 없다, (D3) `GetSkillInstanceList`가 `ORDER BY` 없이 힙 순서로 돌려준다(1005는 레벨 6 행이 먼저 나옴).

---

## 1. 정의 출처

### 1.1 서버 DB (GameDefinition) — DB 확인

| 테이블 | 행 | 내용 | 서버가 읽는 프로시저 |
| --- | ---: | --- | --- |
| `RC_GetItemList` | 15,082 | 아이템 정의 25열(id, name, type, BuyPrice, SellPrice, MaxStackCnt, Bonding, Descc, unknow6=값(정의 +24), IconID, ItemGrade, IconName, ReqUserLevel, ReqCarLevel, ReqCarClass, CanUse2, EnduranceMax, EnduranceDecRate, IsRepairable, CarID, EquipID, BingoID, QuestID, SkillID, CharmType) | `GetItemList`(+`RC627_KoreanItemText` 9,878행 한글) |
| `RC_GetItemEquipOptionList` + `RC627_BindEquipOptionOrder` | 6,108 / 6,106 | 아이템별 장착 옵션 **후보**(ItemID, OptionID, 칸 1~3). 생성 시 칸마다 하나를 무작위로 골라 인벤토리 `ItemOption1~3`에 넣는다 | `GetItemEquipOptionList` |
| `RC_GetOptionDef` + `RC627_EmblemOption` | 1,624 / 13 | 옵션 묶음(그룹 ID → `Ops` 이름, real 값). 엠블럼 그룹이 있으면 그것이 우선 | `GetOptionDef @PerfOptionGroupIDX`(그룹마다) |
| `RC_GetOptionList` + `RC627_OptionText` | 829 / 783 | 옵션 그룹 표시 문구 | `GetOptionList` |
| `RC_GetSetItemList` | 1,078 | 세트(ItemSetIDX 1~1079, 이름, OptionID=옵션 그룹) | `GetSetItemList` |
| `RC_GetSetItemDef` + `RC627_BrotherSetOrder` | 6,240 / 8 | 세트 구성 ItemID(세트 1067만 브라더 순서 표) | `GetSetItemDef @SetItemID` |
| `RC_GetSkillList` / `RC_GetSkillInstanceList` | 146 / 712 | 스킬·부적 효과 정의, 레벨별(unknow1=레벨, unknow3/4=지속 초, unknow5~8=값) | `GetSkillList`, `GetSkillInstanceList @SkillID` |
| `RC627_RuneItemGroup` / `RC627_RuneGroupOption` | 18 / 192 | 룬 → 옵션 그룹 후보 | `GetRuneOptionHave`, `GetRuneOptionGroupHave` |
| `RC627_EnchantItemGroup` / `RC627_EnchantRule` | 157 / 1,369 | 강화 공구 → 강화 규칙 | `GetEnchantList` |
| `RC_ItemTransform` | 6,863 | 변환·재활용·결합·복권 레시피(Unknow1 = 레시피 종류 1~5) | `GetItemTransform` |
| `RC_ItemLimitLevelList` | 39 | 레벨 제한 | `GetItemLimitLevel` |
| `RC_GetStockList` / `RC_GetStockItemHave` / `RC_GetStockReleaseList` | 12,303 / 12,049 / 12,301 | 상점 상품·구성(StockID, itemId, un1=수량, Duration=기간) | `GetStockList`, `GetStockItemHave` |
| `RC_ItemReleaseList` | **0** | 아이템 공개 목록 | `GetItemReleaseList` |
| `RC_GetRandomCapsuleRewardList` | **1** | 랜덤 캡슐 보상 | `GetRandomCapsuleRewardList` |

모든 정의 프로시저는 존재하고 본문이 있다(스텁 표지 없음) — DB 확인. 인벤토리 행은 `GameDB00.dbo.RC_GetInventoryItem`(InventoryItemIDX, CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, ItemOption1~3, Bonding, ExpireDate, Duration), 인벤토리 종류는 `RC_CarInventoryList.InventoryType`(1 = 장착, 2 = 트렁크, 10~15 = 레이서 인벤토리) — DB 확인.

### 1.2 클라이언트

- 627 클라이언트는 아이템 정의를 **서버가 만든 캐시 04**(the::Object 아카이브, 정의마다 클래스 이름)로 받는다. 클래스 7종: `ItemDefItem`, `ItemDefQuestStart`(5), `ItemDefCharm`(10·30), `ItemDefEnchant`(11), `ItemDefSaverRune`(36), `ItemDefEquip`(101~130), `ItemDefBingo`(201) — 정적 확인(`specs-20261125\native-item-kinds.md` 1절, 캐시 행).
- 세트는 캐시 07(`GS 0x006C8820` 생성, `CL 0x00CC02E8`/`0x00CC03EE` 읽기), 옵션 그룹은 캐시 내 옵션 표, 장착 칸 → 종류 표는 `CL 0x01077F08`(u16×48) — 정적 확인.
- 파츠의 기본 성능(엔진 토크 곡선, 타이어 마찰 등)은 정의의 `EquipID`(정의 +78)가 가리키는 클라이언트 자료로 정해진다고 `추론`한다(서버 `0x006C32B0`은 `EquipID` 배열을 만들 수 있으나 유일한 호출자 `0x005A80E0`이 그 인자를 0으로 넘긴다 — 정적 확인).

---

## 2. 장착 칸 48개 (627)

`CL 0x01077F08` 표를 직접 읽음(정적 확인). 0~41은 580 `GS 0x008DE240`과 같다(native-item-kinds.md). 이름은 DB 대표 아이템에서 붙인 것(추론).

| 칸 | 종류 | 부위(추론) | 세트 판정 | 인스턴스 옵션 합산 GS(580/DLL) | 인스턴스 옵션 합산 CL627 | 소켓(쥬얼·룬) |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 104 | 프론트범퍼 | 셈 | 예 | 예 | 예 |
| 1 | 105 | 리어범퍼 | 셈 | 예 | 예 | 예 |
| 2 | 106 | 스포일러 | 셈 | 예 | 예 | 예 |
| 3 | 107 | 램프(루프 장식) | 셈 | 예 | 예 | 아니오 |
| 4 | 108 | 스커트 | 셈 | 예 | 예 | 예 |
| 5 | 109 | 루프 | 셈 | 예 | 예 | 예 |
| 6 | 110 | 헤드라이트 | 셈 | 예 | 예 | 예 |
| 7 | 111 | 라디에이터 | 셈 | 예 | 예 | 아니오 |
| 8 | 112 | 리어라이트 | 셈 | 예 | 예 | 예 |
| 9 | 114 | 후드 | 셈 | 예 | 예 | 예 |
| 10 | 116 | (정의 0개) | 셈 | 예 | 예 | – |
| 11 | 117 | 엔진 | 셈 | 예 | 예 | 아니오 |
| 12 | 118 | 기어 | 셈 | 예 | 예 | 아니오 |
| 13 | 124 | 부스터 | 셈 | 예 | 예 | 아니오 |
| 14 | 121 | 스티어 | 셈 | 예 | 예 | 아니오 |
| 15 | 122 | 타이어 | 셈 | 예 | 예 | 아니오 |
| 16 | 123 | 브레이크 | 셈 | 예 | 예 | 아니오 |
| 17 | 113 | 번호판 | 셈 | 예 | 예 | 아니오 |
| 18 | 102 | 글래스 | 셈 | **아니오** | 예 | 아니오 |
| 19 | 103 | 휠 | 셈 | 예 | 예 | 아니오 |
| 20~23 | 115 | 데칼 ×4 | 셈 | 아니오(옵션 칸 = 데칼 색 페인트 ItemID) | 아니오(같음) | 아니오 |
| 24~26 | 101 | 페인트 ×3 | 셈 | 예(옵션 없음) | 예 | 아니오 |
| 27~38 | 104,105,106,108,109,110,111,112,114,107,113,103 | **외형2**(겉모습만) | **안 셈** | 아니오 | 아니오 | 아니오 |
| 39, 40 | 101 | 페인트 | 셈 | 아니오 | 39만 예 | 아니오 |
| 41 | 125 | 세이버 | 셈 | 아니오 | **예(옵션마다 3개로 펼침 `CL 0x0048F76C`)** | 아니오 |
| 42 | 126 | 언더네온 | 셈(DLL 이후) | 아니오 | **예** | 아니오 |
| 43 | 127 | 엠블럼 | 셈(DLL 이후) | 아니오 | **예** | 아니오 |
| 44 | 102 | 글래스2 | 안 셈 | 아니오 | 아니오 | 아니오 |
| 45 | 128 | 드라이버 | 셈(DLL 이후) | 아니오 | **예** | 아니오 |
| 46 | 129 | 터보차저 | 셈(DLL 이후) | 아니오 | **예** | 아니오 |
| 47 | 130 | (데시벨·윈드웨이브: 소리 계열 추론) | 셈(DLL 이후) | 아니오 | **예** | 아니오 |

근거(정적 확인):
- GS 옵션 합산 `0x006C32B0`: `(i < 20 || i > 23) && i != 18 && i < 27`일 때 칸의 옵션 3개를 `0x00484700`(그룹 → 속성)으로 넘김. 소켓은 `0x00486F90(종류)`가 참이고 `i < 27`이면 옵션 3개를 u16 5개(hi1, lo1, hi2, lo2, hi3)로 쪼개 각각 그룹으로 넘김.
- CL 합산 `CL 0x00CBCFEA`(48칸): `(i < 20 || i > 23)`일 때 `i == 41`이면 `0x0048F76C`로 3개씩 펼쳐 넘기고, 아니면 `(i < 27 || i == 39 || i == 42 || i == 43 || i == 45 || i == 46 || i == 47)`이면 넘김. 칸 20~23은 옵션 값을 종류 101(페인트) 정의로 읽어 데칼 색으로 쓴다. 소켓은 `0x0048E7AD(종류) && i < 27`.
- **기존 문서와의 차이**: `native-slot48.md` 3.1은 "칸 42–47 부품의 옵션은 서버·클라이언트 모두 합산하지 않는다(클라 `0x00488AD2` 근거), 클라 능력치 합산 함수 자체와의 대조는 미확인"이라고 했다. 이번에 그 능력치 합산 함수 `CL 0x00CBCFEA`를 직접 읽었고 **클라이언트는 39·41·42·43·45·46·47번 칸의 옵션을 합산한다.** 근거는 이쪽이 더 강하다(합산 함수 본문 직접 확인, `0x00488AD2`는 다른 용도의 술어). 영향은 9절 D1.
- 세트 판정: GS `0x00484470` 조건 `i < 27 || i > 38`(DLL `slot48_stats`로 루프 상한 42→48), CL `0x0048BB5E` 조건 `(i < 27 || i > 38) && i != 44`. DLL은 칸 44를 0으로 넘겨 맞췄다(native-slot48.md 3.1).

---

## 3. 종류 전수 표 (77종)

열: 개수 = `RC_GetItemList` 행, ID 범위 = 최소~최대, 대표 = 가장 작은 ID(이름은 `GetItemList`가 돌려주는 한글), 경로 = 사용·장착 패킷 → GS 처리기 → 주요 프로시저 → 응답. 처리기·프로시저는 `analysis-v2\10-server580\GameServer\handler-details\handlers-part1..3.csv`와 이번에 대조한 의사코드(GS `+22 == 종류` 비교 전수 검색), 효과 = 효과가 계산되는 곳. 프로시저 존재는 LocalDB에서 전부 확인했다(스텁 표지 없음, 아래 "없음" 표시 외).

### 3.1 일반·소모·특수 아이템 (클래스 ItemDefItem 등)

| 종류 | 하위(정의 +24 = `unknow6`) | 개수 | ID 범위 | 대표 | 사용 경로 | 효과 적용 위치 | 상태 |
| --- | --- | ---: | --- | --- | --- | --- | --- |
| 1 | 재료·특수권. 값 5 = 차량 강화 황금키트(19149), 13 = 퀘스트 자동완료 충전(16163), 99 = 강화 옵션변환기(20099) | 24 | 11803~20170 | 11803 휠 교체 세트 | 재료: `PqRecycleItem` `0x0057D890`(RecyclingItem), `PqCookItem` `0x005F19B0`, `PqBindItem` `0x005F4070`(SetItemTransform). 값 99: `PqCarUpgradeChange`(DLL `upgrade`), 값 13: `PqQuestAutoCompletePointAdd`(DLL `questauto`) | 레시피(`RC_ItemTransform`) / DLL | 정적 확인(경로), 재료 레시피 개별은 미확인 |
| 2 | 수집·잡화 | 385 | 3099~19731 | 3099 블랙펄 | 판매(`PqSellInventoryItem`·`PqDealSellItem`), 퀘스트 수집 | 없음(판매가) | 추론 |
| 3 | 딜 상품(트렁크 화물) | 27 | 3490~11359 | 3490 껌 | 딜러 `PqDealBuyItem` `0x006E5300`/`PqDealSellItem` `0x006E60A0`(종류 3 검사 `0x00531D90`) | 거리 기반 경험치(딜) | 추론(종류 3 = 딜 상품) |
| 4 | 매뉴얼 페이지·출석 도장(값 500030) | 1,143 | 3288~21144 | 3288 소형차 매뉴얼 1page | 수집·빙고·퀘스트 재료 | 없음 | 추론 |
| 5 | 퀘스트 시작 | 26 | 8323~627043 | 8323 테스트퀘스트시작아이템 | `PqTryUseQuestStartItem` `0x00577EE0` → `PqUseQuestStartItem` `0x005786E0`(DelCarInventoryItem) → `PrUseQuestStartItem` | 퀘스트 시작(정의 +60 = QuestID) | 정적 확인 |
| 6 | 이벤트 응모 | 16 | 8521~17789 | 8521 아이리버 이어폰 | `PqUseEventApplyItem` `0x00579010` → CS `PcApplyGlobalGameEvent` | CS 이벤트 | 정적 확인 |
| 7 | 채널 확성기 | 2 | 11154~11158 | 11154 일반확성기(채널) | `PqConfirmUseItemMic` `0x0059A630` → `PcUseItemMic` `0x0059ACE0` | 채팅 | 정적 확인 |
| 8 | 전체 확성기 | 4 | 11160~19464 | 11160 슈퍼확성기(전체) | 같음 | 채팅 | 정적 확인 |
| 9 | 길드 인원 증가(값 = 인원), 선물 | 22 | 11346~18028 | 11346 정성어린 선물 | `PqExpandGuildMember` `0x00587530`(SetIncreaseGuildMember) | 길드 최대 인원 | 정적 확인 |
| 10 | **부적**(SkillID·CharmType, 5절) | 149 | 11339~20175 | 11339 보석 부적 | `PqUseCharmItem` `0x006578B0` → AddSkillUsing / AddSkillUsingWithItem → `PcUpdateSkillUsing`, 실패 `PcItemCannotUse{3..8}` | 미션 보상 `0x006703C0`, 쥬얼 `0x00657740`, 차량 물리(클라) | 정적 확인 |
| 11 | 강화 공구 상자(값 30 = 스페셜) | 12 | 11813~19067 | 11813 업그레이드 공구 상자 | `PqEnchantItem2` `0x005806E0`(SetEnchantItem) → `PrEnchantItem2{0..4}`, 실패 시 `PqEnchantRecover` `0x005AC8B0` | 대상 부품의 옵션 등급 상승(인스턴스 옵션 교체) | 정적 확인 |
| 12 | 수리·재생 세트 | 5 | 11542~19059 | 11542 타이어 수리 세트 | `PqRecycleItem`(재료, 문구 `stNeedMoreRecyclingTireItem`) | 내구도 | 추론 |
| 13 | 차 이름 변경권 | 2 | 11732~14316 | 11732 차이름 변경권 | 미확인(차 이름 변경 패킷) | – | 미확인 |
| 14 | 포탈권(값 1 아지트, 2 다크시티) | 6 | 11740~19302 | 11740 마을포탈권 | `PqUseTownPortalItem` `0x0059CD90` → `PcItemUseResult{0}` | 이동(클라) | 정적 확인 |
| 15 | 보석 상자·변환기(값 1 분쇄기, 2 엔진변환기, 3 룬 변환기) | 162 | 11804~20251 | 11804 일회용 보석상자 | `PqBindItem` `0x005F4070`(종류 15 검사) / `PqLotteryItem` `0x005F7C50` | 레시피 결과 아이템 | 정적 확인(15 검사), 상자별 레시피 미확인 |
| 16 | 상자(이벤트·페인트 상자 등) | 309 | 11817~21137 | 11817 [이벤트]육개장 박스 | `PqLotteryItem` `0x005F7C50`(레시피 종류 3, 가중 추첨) → `PrLotteryItem{0..4}` | 결과 아이템 | 추론(종류↔레시피 대응) |
| 18 | 스킬·강화 초기화권(값 1~7, 10) | 11 | 12028~20274 | 12028 모든 차량 스킬 취소권 | `PqUndoAllCarSkill` `0x006537A0`(종류 18 검사), `PqUndoCarSkill`, `PqUndoUserSkill`, `PqDegradeSkill`; 값 10은 `PqUndoCarUpgrade`(DLL `upgrade`) | 스킬 상태 | 정적 확인 |
| 19 | 빈 차경험치 주사기(값 = 흡수량) | 4 | 12646~12649 | 12646 | `PqTryCarExp` `0x005FAE80` / `PqCarExpItem` `0x005FBBD0` → `PcUpdateCarExp` | 차량 경험치 | 정적 확인 |
| 20 | 꽉찬 차경험치 주사기(값 = 주입량) | 4 | 12650~12653 | 12650 | 같음 | 같음 | 정적 확인 |
| 21 | 길드 이름·로고 변경 | 2 | 13290~17898 | 13290 길드이름 변경권 | 메신저 경유(미확인) | – | 미확인 |
| 22 | 주사위 | 60 | 13628~19508 | 13628 신기한 주사위 | `PqUseDiceDropItem` `0x005FB180` → `PrUseDiceDropItem` + `PcDropItem` | 드롭 후보 | 정적 확인 |
| 23 | 외형 황금 열쇠 | 2 | 13961~16200 | 13961 | `PqOpenExteriorCell` `0x005AB7A0`(SetCarExtState) → `PrOpenExteriorCell{0..4}`, `PcUpdateCarExtState` | **외형2 칸(27~38) 열기** | 정적 확인 |
| 24 | 외형 복원(강화 실패 보호, 값 1~3 급) | 7 | 14255~21064 | 14255 루마의 1급 외형복원 | `PqEnchantItem2`·`PqEnchantRecover`가 검사(`0x005825E0`) | 강화 실패 시 보호 | 정적 확인 |
| 26 | 쥬얼 | 18 | 14574~19539 | 14574 평속 쥬얼 | `PqConversionItem` `0x005F0830` → `0x005EFE80`(SetItemConversion) 소켓 장착, 제거 `PqRemoveJewelItem` `0x005F0D30` → **`PrResetSocket`**(DLL `remove_jewel`) | 소켓 옵션(칸 < 27의 소켓 가능 종류) | 정적 확인 |
| 27 | 급별 토너먼트 참가권 | 1 | 15274 | 15274 | `PqUseClassRacePointItem` `0x005AEDA0` | 토너먼트 | 정적 확인 |
| 28 | 차량 키(값 = 상점 차량 ID) | 185 | 15433~21136 | 15433 Uptimus차량키 | 차량 획득(`PqAcquireCar`, DLL `acquire_car`) | 차량 생성 | 추론(값 = 차량) |
| 29 | 캡슐(써니의 ○○캡슐) | 116 | 15449~21133 | 15449 써니의 Uptimus캡슐1000 | 미확인(`PqLotteryItem` 또는 랜덤 캡슐 `NY_BuyRandomCapsule`) | 결과 아이템 | 미확인 |
| 30 | 파티 부스터(블랙박스, 스킬 2400) | 1 | 15526 | 15526 가이아의 블랙박스 | `PqUseCharmItem`(종류 30 분기, 파티 적용) | 파티원 버프 | 정적 확인 |
| 31 | 드릴(값 1~6) | 6 | 16192~18329 | 16192 강철 드릴 | `PqConversionItem` → `0x005EFE80`(소켓 뚫기) | 소켓 수 | 정적 확인 |
| 32 | 레이서 이름 변경권 | 1 | 16328 | 16328 | 미확인 | – | 미확인 |
| 33 | 렌트카 경험치 주사기 | 1 | 16932 | 16932 | `PqCarExpItem` `0x005FBBD0`(종류 33) | 렌트카 경험치 | 정적 확인 |
| 34 | 첨가제(값 901~910 = 길드 주유 스킬) | 10 | 18331~18340 | 18331 평속 첨가제 | `PqImproveGuildFuel` `0x006597B0` → `PrImproveGuildFuel{0..8}` | 길드 주유 스킬(909 = 쥬얼 드롭, `0x00657740`) | 정적 확인 |
| 35 | 소켓 초기화 펜치 | 1 | 18921 | 18921 | 소켓 UI 도구(`PqRemoveJewelItem`/`PqRemoveRuneItem`의 ToolItemIDX) | 소켓 비우기 | 추론 |
| 36 | 룬(값 1~3 등급) | 8 | 18926~19140 | 18926 파워 룬 | 생성 시 룬 그룹에서 옵션 3개 추첨(`0x006BFCB0`), 장착 `PqConversionItem` → `0x005EF650`, 제거 `PqRemoveRuneItem`(627 신규, DLL `rune`) → `PrResetSocket` | 소켓·세이버 옵션 | 정적 확인 |
| 37 | 세이버 충전기 | 3 | 19060~19208 | 19060 전체 세이버 충전기 | 580: `PqSaverClean` `0x005B5BD0`. **627 클라이언트에 이 패킷이 없다**(changed-master: 590/580-only) | – | 정적 확인(627 사용 경로 미확인) |
| 38 | 세이버 제거기 | 1 | 19062 | 19062 | 580: `PqSaverRelease` `0x005B67B0`. **627 미등록** | – | 같음 |
| 39 | 싱글 플레이 티켓(값 = 그룹 1~4) | 4 | 20752~20875 | 20752 크래쉬 타임 Easy | `PqPlayAloneStart`(DLL `playalone`), 580 적재 분기 버림 → DLL `itemkinds` | 싱글 플레이 | 정적 확인(DLL) |
| 201 | 빙고 카드 | 852 | 6207~21146 | 6207 레인-1 | `PqUseBingoCardItem` `0x00574930`(DLL `bingo_limit` 20장) | 빙고 | 정적 확인 |
| 301~305 | 창고(30칸) | 각 1 | 10944~12023 | 10944 창고1(서비스) | 구매 분기 `0x00614350` | 창고 확장 | 정적 확인 |
| 310~315 | 개인상점 개설권·간판 | 10 | 11553~11565 | 11553 개인상점개설권5 | 개인상점(미확인) | 상점 슬롯 | 미확인 |
| 321 | 창고 패키지 | 1 | 12352 | 12352 | `0x00614350`, `0x005305C0` | 창고 | 정적 확인 |

### 3.2 장비 (클래스 ItemDefEquip, 장착 = `PqMoveInventoryItem`)

장착 공통 경로(정적 확인): `PqMoveInventoryItem`(`GS 0x0055EC20`) → 사전 검증 `0x00535D70` → `0x0047FC90`(장비 클래스, 차종 `CarID`·레벨·`칸 종류 == 정의 +22`; 칸 종류는 DLL `equip_cell_type`) → Move/Replace/Merge/OverwriteCarInventoryItem → `PrMoveInventoryItem{0/1}` + `PcUpdateInventory` → 능력치 재계산 `0x005A80E0`(호출 `0x0055E90F`). 서버가 클라이언트에 능력치 패킷을 따로 보내지 않는다 — 정적 확인(재계산 뒤 송신 없음, 미션 게이지만 미션 객체에 반영 `0x00682940`).

| 종류 | 칸 | 개수 | ID 범위 | 대표 | 장착 옵션 후보(아이템 수 / 후보 행) | 세트 구성원(세트 수) | 효과 적용 위치 | 기타 경로 |
| --- | --- | ---: | --- | --- | --- | --- | --- | --- |
| 101 페인트 | 24~26, 39, 40 | 509 | 3550~19337 | 3550 노말 화이트 | 0 / 0 | 아니오 | 차체 색(클라). 데칼 색은 `PqEnchantItem` `0x0057E870`(SetDecalColor) | 버리기 검사 `0x00563240` |
| 102 글래스 | 18, 44 | 453 | 6353~21028 | 6353 앤틱 화이트 글래스 | 0 / 0 | 예(191) | 세트, 겉모습 | |
| 103 휠 | 19, 38 | 1,078 | 6354~20932 | 6354 핫스톡의 피플스타 | 0 / 0 | 예(130) | 세트, 겉모습(와이드 휠 변환 `0x006C1ED0`) | |
| 104 프론트범퍼 | 0, 27 | 660 | 6680~21122 | 6680 카오스의 프론트범퍼 | 0 / 0 | 예(587) | 세트, 소켓 | 소켓 |
| 105 리어범퍼 | 1, 28 | 640 | 6731~21120 | 6731 호르메스의 리어범퍼 | 0 / 0 | 예(581) | 세트, 소켓 | 소켓 |
| 106 스포일러 | 2, 29 | 1,475 | 6696~21118 | 6696 에어윙의 메인스포일러 | 0 / 0 | 예(541) | 세트, 소켓 | 소켓 |
| 107 램프 | 3, 36 | 357 | 10388~20936 | 10388 인터폴의 폴리스 | 1 / 1(`US_Angel`) | 예(135) | 세트, 천사 옵션(`0x00561490`) | |
| 108 스커트 | 4, 30 | 668 | 6699~21116 | 6699 카오스이글의 스커트 | 0 / 0 | 예(577) | 세트, 소켓 | 소켓 |
| 109 루프 | 5, 31 | 995 | 6705~21114 | 6705 카오스이글의 루프 | 0 / 0 | 예(566) | 세트, 소켓 | 소켓 |
| 110 헤드라이트 | 6, 32 | 780 | 6711~21108 | 6711 카오스이글의 헤드라이트 | 0 / 0 | 예(722) | 세트, 소켓 | 소켓 |
| 111 라디에이터 | 7, 33 | 482 | 6766~21104 | 6766 호르메스의 라디에이터 | 0 / 0 | 예(445) | 세트 | |
| 112 리어라이트 | 8, 34 | 773 | 6721~21102 | 6721 본의 후미등 | 0 / 0 | 예(728) | 세트, 소켓 | 소켓 |
| 113 번호판 | 17, 37 | 629 | 8608~20922 | 8608 파이오니어의 번호판 | 0 / 0 | 예(234) | 세트 | |
| 114 후드 | 9, 35 | 649 | 6672~21098 | 6672 카오스이글의 후드 | 0 / 0 | 예(576) | 세트, 소켓 | 소켓 |
| 115 데칼 | 20~23 | 752 | 6503~20935 | 6503 스퀘어 | 0 / 0 | 예(131) | 세트, 데칼 색 | `PqEnchantItem`(색) |
| 116 | 10 | **0** | – | – | – | – | – | 정의 없음 |
| 117 엔진 | 11 | 97 | 8529~13129 | 8529 알파엔진 1.0 노말 | 72 / 2,696 | 아니오 | 인스턴스 옵션(클라 물리) | 강화 `PqEnchantItem2` |
| 118 기어 | 12 | 30 | 8603~14084 | 8603 소형 3단기어 | 0 / 0 | 아니오 | `EquipID`(클라) | |
| 121 스티어 | 14 | 42 | 8663~12163 | 8663 아론의 스티어 | 32 / 306 | 예(32) | 인스턴스 옵션, 세트 | 강화 |
| 122 타이어 | 15 | 54 | 8683~14182 | 8683 아론의 타이어 | 32 / 306 | 예(32) | 같음, 내구도 | 수리 `PqRepairEndurance` `0x0057C910` |
| 123 브레이크 | 16 | 42 | 8703~12164 | 8703 아론의 브레이크 | 32 / 306 | 예(32) | 같음 | 강화 |
| 124 부스터 | 13 | 142 | 3548~17958 | 3548 퀵부스터N | 112 / 2,452 | 아니오 | 인스턴스 옵션, 내구도 | 수리 |
| 125 세이버 | 41 | 4 | 18927~18937 | 18937 세이버 | 0 / 0(룬으로 채움) | 아니오 | CL만 합산(칸 41) | 룬 장착 `PqConversionItem` |
| 126 언더네온 | 42 | 121 | 19204~20764 | 19343 네온 베이직 레드 | 0 / 0 | 아니오 | 겉모습(Y키 켜기, 클라) | 580 적재 분기 버림 → DLL `appearance` |
| 127 엠블럼 | 43 | 2 | 19798~19799 | 19798 실버 엠블럼 | 2 / 2(엠블럼 그룹: `EG_Torque`, `US_MovAttackDamage`, `US_MissionGauge`, `US_MaxSP`) | 아니오 | **CL만 합산** | DLL `appearance` |
| 128 드라이버 | 45 | 1 | 20247 | 20247 common_Driver_testDriver | 0 / 0 | 아니오 | 겉모습 | DLL `itemkinds` |
| 129 터보차저 | 46 | 3 | 20507~20750 | 20750 터보차져 A 세트 | 3 / 3(1개는 `US_MissionGauge`·`US_MaxSP`·`US_MovAttackDamage` 포함) | 아니오 | **CL만 합산** | DLL `itemkinds` |
| 130 (소리 계열 추론) | 47 | 36 | 20508~21061 | 20620 Vega의 데시벨 | 36 / 36(1개는 `US_` 포함) | 아니오 | **CL만 합산** | DLL `itemkinds` |

**580에 없고 627에서만 의미가 있는 것**: 종류 39·126·127·128·129·130(580 적재기가 167개 정의를 버리던 것, 지금 DLL이 적재), 칸 42~47, 엠블럼 옵션 표(`RC627_EmblemOption`), 룬 옵션 표(`RC627_Rune*`), 룬 제거 `PqRemoveRuneItem`, 응답 `PrResetSocket`, 강화 변경·되돌리기(`PqCarUpgradeChange`/`PqUndoCarUpgrade`), 보너스 캡슐(`PqBonusCapsule`), 퀘스트 자동완료 충전 아이템, 스킬 603·604(VIP 카드 부적)·605(PC방 혜택). 반대로 627에서 사라진 것: `PqSaverClean`/`PqSaverRelease`(종류 37·38의 580 사용 경로) — 정적 확인(`50-diff-580-627\master\changed-master.csv`).

아이템 사용 패킷 본문(`PqUseCharmItem`, `PqMoveInventoryItem`, `PcUpdateInventory`, `PcUpdateSkillUsing`, `PqLotteryItem`, `PqConversionItem`, `PqEnchantItem2` 등)은 changed-master에 없다 = 580과 627의 와이어가 같다 — 정적 확인(목록 기준).

---

## 4. 옵션이 효과를 내는 공통 경로

### 4.1 인스턴스 옵션이 생기는 곳 (서버) — 정적 확인

`GS 0x006BFCB0(아이템 ID, out[3])`(호출: `0x0059D1A0` 등 보상·구매·변환 경로):
- 장비 클래스(정의 +20 == 1)면 칸 j = 0..2마다 후보 목록(정의 +80/+92/+104, `GetItemEquipOptionList`의 `option` 열 = 칸)에서 **세션 RNG로 하나** 골라 `ItemOption{j+1}`.
- 종류 36(룬)이면 룬 그룹(`RC627_RuneItemGroup`)을 최대 `정의 +24`(등급)개 골라 각 그룹의 옵션 하나씩.
- 종류 26(쥬얼)이면 `0x006BFBD0(아이템 ID)` 하나.
- 결과는 `@ItemOption1..3`으로 Set*Reward_Item / AcceptGiftItem / BuyItem 등에 넘어가 DB에 저장된다(contracts-part2 159·160·161 등).

DB만으로 넣은 행(설치 스크립트, `RC627_GrantInventoryReward`)은 옵션이 0이다 — DB 확인(본문에 `0, 0, 0`).

### 4.2 옵션 이름 → 값 (서버) — 정적 확인

`GS 0x00484700(그룹 ID, out)`: `GetOptionDef` 그룹의 (`Ops`, 값)마다 이름 `"op"+Ops`, 값 문자열 `"%.3f"`로 속성 객체를 만든다. `opUS_PCBang`이 있으면 속성에 "PCBang" 표지를 붙인다. 결과 목록은 세션 +0x9E4(+2532)에 들어가고(`0x005A80E0` → `0x005023A0`), 다음 세 함수가 이름으로 합산한다.

| 서버 함수 | 옵션 이름 | 저장 | 쓰는 곳 |
| --- | --- | --- | --- |
| `GS 0x00561790` | `opUS_MissionGauge` | 세션 +2520(합) → `0x00561B90`(+2520 + +2524) → `0x00682940` → 미션 객체 `0x0067BD70` | 미션 게이지(미션 보상 계산 `0x0067C540`의 "Gauge bonus" 로그 근처) |
| `GS 0x00561980` | `opUS_MissionTime` | 세션 +2528 | 미션 시간(읽는 곳 `GS 0x0067AD60` 1곳, 본문 미독) |
| `GS 0x00561490` | `opUS_Angel` / `US_Angel` | 미독(천사 효과) | 미확인 |
| `GS 0x00484700` | `opUS_PCBang` | 속성 표지 | PC방 옵션(RA에도 문자열) |

`US_MissionTime`을 가진 옵션 그룹은 DB에 **0개**다(`RC_GetOptionDef` Ops 전수) — DB 확인. 그 밖의 `US_*`(Legend*, RunS*, lamp_* 등 58종)는 서버 문자열에 없으므로 클라이언트 전용이다(추론: 클라가 `opUS` 접두로 처리, `CL 0x0048BDDF`).

### 4.3 클라이언트 합산 — 정적 확인

`CL 0x00CBCFEA`(48칸 능력치 합산, 호출자 8곳: `0x0062C9EE`, `0x00634308`, `0x0063459B`, `0x007009AE`, `0x0071F843`, `0x0077115B`, `0x00AAB2AE`, `0x00B7EF67`) = 세트(`0x0048BD43` → `0x0048BB5E`) + 칸별 인스턴스 옵션 + 소켓 + 칸 41 세이버 펼침. 그룹 → 속성은 `CL 0x0048BDDF`(서버 `0x00484700`과 같은 코드, 단 "SP/LP만" 모드 인자가 있음: 그 모드에서는 `opUS_MaxSP`와 `opLP*`만 남김). 어느 호출자가 차량 정보 창인지는 미확인(9절 U2).

---

## 5. 부적 (종류 10·30)

### 5.1 정의 — DB 확인

정의 열: `SkillID`(정의 +60), `CharmType`(+62 = 스킬 인스턴스 레벨). 효과 값은 `RC_GetSkillInstanceList`(SkillID, unknow1=레벨) 행의 `unknow3`(지속 초), `unknow5`(값, 100 = 1.0배).

| SkillID | 아이콘 | 의미 | 아이템(대표) | 레벨: 값, 지속 | 효과 위치 |
| --- | --- | --- | --- | --- | --- |
| 1001 | buff_icon_jewel | 쥬얼 드롭 | 11339 보석 부적 | 1: 150, 2.0, 10 / 3600 s | `GS 0x00657740`: 드롭 배율 = max(1, 150×0.01), 추가 개수 = int(unknow6)−1, unknow7 % 확률로 +1. 사용처: 레이스 완료 `0x0056E050`, RUN 보상 `0x005A7000`, 미션 보상 `0x0067C540` |
| 1002 | buff_icon_carexpup | 차량 경험치 | 11561 1.5배 / 11543 2배 / 13939 2배(3시간) / 19790 2.5배 | 1:150 2:200 3:200(10800 s) 4:250 | 미션 성공 `0x006703C0` |
| 1003 | buff_icon_pcbang | [구] PC방 | 11670 | 1: 0 | 입장 시 `0x00656930` → CS `PcUsePcBangSkill` |
| 1004 | buff_icon_rainup | 레인 | 12068 레인 2배 부적 | 1: 200 | 미션 성공 |
| 1005 | buff_icon_userup | 레이서 경험치 | 12814 1.5배 / 12070 2배 / 13940 1.5배(3시간) / 13674 1.2배 / 18663 1.3배 / 20175 2.5배 | 1:150 2:200 3:150(10800 s) 4:120 5:130 6:250 | 미션 성공 |
| 1006 | buff_icon_up | 뻥튀기 | 14889 +10% / 14890 +30% | 1:110 2:130 | 미션 성공(조건부) |
| 1101·1102·1103·1203·1205~1212 | rpmup 등 | RP·부스터·타이어·RPM 버프 | 12266, 12770, 13071~13086 … | 1210·1211: 50~400(600~1800 s) | 클라 물리(추론), 1103·1205는 입장 시 `0x00656930`이 확인 |
| 1301·1302 | 이벤트 | 농심·육개장 | 11733, 11858 | | 미확인 |
| 1303 | transform | 차변신(값 = 차량 ID) | 11941 … 17942(19레벨) | 600/3600 s | 클라(외형 차량 교체), 서버는 같은 스킬 재사용 시 항상 교체(`0x006578B0`의 1303 분기) |
| 2001~2005·2101 | mgauge | 만족도 물약·향수 | 12640 … | 2001: 400, 60 s | 미확인(미션 게이지 계열 추론) |
| 2200 | SP | 업다운 SP 캡슐 | 14526 | | 미확인 |
| 2300 | redfire | 니트로 | 15522~15525 | 180 s | 클라 |
| 2400 (종류 30) | blackboxred | 파티 부스터 | 15526 | 600 s | 파티 적용 |
| 603·604 | Buff_vip | VIP 카드 | 20071, 20072 | 604800 s, RedRPM+50/+200 | 클라. 580 스킬 분류 `0x004A8EF0` 범위 밖 → DLL `skill_class_unknown`이 `int 3`만 막음(분류값은 미확인) |
| 10001~10010, 20001~20010 | 축복류 | [사용불가]/길들여진 부스터 등 | 12488~12497, 18974~18983 | | 클라 |
| 0 | – | 스킬 없는 부적 | 11544 등 11개(대부분 "(사용불가)") | – | `0x006578B0`이 `0x00706340(0)` 실패로 **응답 없이 끝남**(정적 확인) |

모든 (SkillID, CharmType) 조합에 인스턴스 행이 있다 — DB 확인(누락 0).

### 5.2 사용 흐름 — 정적 확인 (`GS 0x006578B0`, `gs_0x006578B0` 의사코드)

1. 아이템 조회, 정의 클래스·종류(10/30) 확인. `SkillID` 정의 없음(`0x00706340`) 또는 `CharmType == 0` → **아무 응답 없이 반환**.
2. 사용 조건 `0x005AD500`, 입장 효과 재적용 `0x00656930(0,0)`.
3. 같은 SkillID가 사용 중이면(`0x00657620`) 값 4개(인스턴스 +12..+24 vs 사용 중 +20..)를 비교: 새 것이 크면 교체, 작으면 사용 불가, 같으면 남은 시간에 더함(1303은 항상 교체). 합계 시간 > `0x15752A00` ms(= 100시간) → `PcItemCannotUse{8, SkillID}`.
4. 지속 = 인스턴스 `unknow3` × 1000 ms. DB: AddSkillUsing / AddSkillUsingWithItem / AddSkillUsingWithMoney(종류 10이고 정의 +64 ≠ 0이면 "AddCharm" 경로), 아이템 소모(SetItemEndurance 또는 삭제).
5. 응답: `PcUpdateSkillExecuting`, `PcUpdateSkillUsing`(버프 칸), `PcUpdateInventory`, 레인 즉시 지급형은 `PcItemUseBonus_Rain` + 채팅 `stReceivedBonusRain`. 실패 `PcItemCannotUse{3,4,5,6,7,8}`.
6. 사용 중 목록은 세션 +3772(48바이트 항목, +4 = SkillID, +20 = Param0 = 값)과 +3784. 로그아웃·재접속 시 `SkillUsingInfo`(GameDB00: SkillUsingIDX, SkillID, AffectTime, Param0~3, AffectRemainTick)로 복원(`GetSkillUsingList`), 남은 시간 갱신 `SetSkillUsingRemainTick`.

### 5.3 미션 보상 배율 — 정적 확인 (`GS 0x006703C0`, 의사코드 352~440행)

E·C·R = 이벤트 배율까지 적용한 레이서 경험치·차량 경험치·레인. `P(id)` = 사용 중 스킬 id의 Param0.

```
+48 = round(E × (P(1005)/100 − 1))          [1005 있을 때]
+48 += round(E × (P(821)/100 − 1))          [길드 0x335 있을 때]
+52 = round(C × (P(1002)/100 − 1))          [1002 있을 때]
+56 = round(R × (P(1004) − 100)/100)        [1004 있을 때]
p = P(1006)/100 − 1                          [1006 있을 때, 없으면 0]
p ≠ 0 이면:  (1005 ∨ v222 ∨ v223) → +48 += round(E × p)
             (1002 ∨ v222 ∨ v223) → +52 += round(C × p)
             PC방(0x00551350)     → +56 += round(R × p)
E += +48;  C += +52;  R += +56
MrSuccess: +36 = E, +40 = C, +44 = R, +48/+52/+56 = 부적 몫, +69 = 뻥튀기 무효 표지
```
- v222·v223의 정체는 미확인(PC방·NW PC방 계열 추론).
- 최고 레벨(50)이면 레이서 경험치 E가 차량 경험치로 옮겨지고 0이 된다(`0x005687C0`, reward-chat-pcbang-talisman.md 3절) → **레벨 50 캐릭터로는 1005의 +48이 화면상 0으로 보일 수 있다**(E가 0이 되는 시점이 보상 적용 단계라 +48 자체는 계산된다: 추론). 경험치 부적 검증은 레벨 50 미만 캐릭터 또는 차량 경험치(1002)로 한다.
- 클라이언트 표시(`CL 0x00C7D061`): +48 > 0이면 `stPlusExpCharm` "(+%d 부적/버프 보너스)"를 경험치 줄에, +52는 차량 경험치 줄에, +56 > 0이면 `stPlusRainCharm` "(+%d 레인 부적)". +69 ≠ 0이면 `stNoEffectPoppingExpCharm`. 레이스 결과 처리기에는 이 문구가 없다 — 정적 확인.
- +69 의미는 DLL `pcbang`/`popping_notice`(P5·P6)로 "뻥튀기 있음 ∧ +48 = 0 ∧ +52 = 0"으로 고쳐져 있다(reward-chat-pcbang-talisman.md 5.2).
- 레이스: RA는 돈·경험치를 0으로 두고(36-race-reward-formula.md), GS `onRaceComplete 0x0056E050`은 쥬얼 부적(1001)만 본다 → 경험치·레인 부적은 **레이스에 적용되지 않는다**(580 원본 동작, 정적 확인). 627 원본 서버가 적용했는지는 미확인(클라이언트 레이스 결과 화면에 부적 문구 없음 → 적용하지 않았을 가능성이 높음, 추론).

---

## 6. 세트 옵션

### 6.1 정의와 판정 — DB 확인 / 정적 확인

- 세트 1,078개, 구성원 수 분포: 0명 4개(462, 576, 809, 1021 — "사용안함"·TH 이벤트, 462는 옵션 그룹도 없음), 1명 8, 2명 276, 3명 101, 4명 36, 5명 101, 6명 15, 7명 18, 8명 159, 9명 360.
- 구성원 종류: 102~115, 121~123만(126~130 없음). 옵션 접두: `EG_` 869세트, `BT_` 852, `US_` 206(`US_MaxSP` 162, `US_MissionGauge` 100, `US_LegendBooster`/`LegendWind` 25 …).
- 판정(서버 `GS 0x00484470`, 클라 `CL 0x0048BB5E`): 장착 칸(27~38 제외, 클라는 44도 제외)의 각 아이템이 속한 세트를 모아, **세트의 모든 구성 ItemID가 장착 칸 어딘가에 있으면** 그 세트의 OptionID를 결과에 넣는다. 부위 수에 따른 단계 효과는 없다(테이블에 필요 개수 열이 없고 코드도 전체 일치만 본다).
- 효과: 옵션 그룹 → 4.2/4.3. 서버에 의미 있는 것은 `US_MissionGauge`(100세트)와 `US_PCBang`(2세트: 432 등)뿐이다.
- UI: 클라이언트 문자열 `wrSetEffect` "세트효과", `stTipNameItemSet` "세트 효과", `stWarnNoSetEffect`, `stCantEffectSetItem`(외형2 경고, `CL 0x007FA602`). 툴팁·차량 정보 창 어디에 표시되는지는 미확인.

### 6.2 시험용 세트 (DB 확인)

| 세트 | 이름 | 구성(ID·종류·칸) | 옵션 그룹 → 값 | 차종 제한 | 서버에 보이는 효과 |
| --- | --- | --- | --- | --- | --- |
| 1 | 아론 파워 세트 | 8664(121, 칸 14), 8684(122, 칸 15), 8704(123, 칸 16) | 221: `EG_RedRPM` 200, `EG_MaxRPM` 400 | 없음(차량 레벨 5 이상) | 없음(클라 물리만) |
| 348 | 레이싱모델의 아름다운 걸 | 12791(102, 칸 18), 12789(103, 칸 19), 12788(107, 칸 3), 12787(113, 칸 17), 12786(115, 칸 20~23 중 하나) | 332: `EG_Torque` 10, `US_MissionGauge` 5, `BT_NeedSP` 5, `US_MaxSP` 5 | 없음 | **`US_MissionGauge` +5** |
| 265 | Milano의 블래키 세트 | 7871·7876·7882·7890·7895·7901·7906·7915(104~114, 칸 0~9) | 279: `EG_Torque` 50, `BT_Power` 35, `US_MaxSP` 20, `EG_MaxRPM` 20, `BT_OverRPM` 25 | CarID 31(Milano), 레벨 35 | 없음 |

시험 캐릭터 12579·12585·12690은 모두 차종 182 차량을 쓰고 있다(`LastUseCarIDX` 34079·34085·36420) — DB 확인. 세트 1·348은 차종 제한이 없어 그대로 쓸 수 있다.

---

## 7. 외형 스탯 (외형 아이템이 주는 능력치)

"외형 스탯"으로 보이는 것은 정적으로 네 갈래다.

| 갈래 | 대상 | 계산 | 서버 반영 | 클라 반영 | 상태 |
| --- | --- | --- | --- | --- | --- |
| 세트 효과 | 102~115(칸 0~26의 외형 칸) | 6절 | `US_MissionGauge`·`US_PCBang`만 | 전부 | 정적 확인 |
| 소켓 | 104·105·106·108·109·110·112·114(칸 0~9, 27 미만) | 인벤토리 옵션 3개를 u16 5개로 쪼갠 각 값이 옵션 그룹(쥬얼 `0x006BFBD0`, 룬 그룹) | 같은 4종만 | 전부 | 정적 확인 |
| 외형2(칸 27~38) | 같은 종류 | **없음**(세트·옵션·소켓 모두 제외) | – | – | 정적 확인 |
| 627 신규 외형 칸 | 126 언더네온(42), 127 엠블럼(43), 128 드라이버(45), 129(46), 130(47) | 인스턴스 옵션(엠블럼 그룹 763 등: `EG_Torque` 30, `US_MovAttackDamage` 10, `US_MissionGauge` 5) | **안 함**(9절 D1) | 함(`CL 0x00CBCFEA`) | 정적 확인 |

외형 아이템 자체(101~116)의 장착 옵션 후보는 0개다(107의 1개 = `US_Angel` 예외). 외형2 칸을 여는 것은 종류 23 열쇠(`PqOpenExteriorCell`)다.

### 7.1 파츠·강화·룬의 스탯 합산 (같은 방식)

| 대상 | 저장 | 서버 계산 | 클라 계산 | 검증 수단 |
| --- | --- | --- | --- | --- |
| 파츠 인스턴스 옵션(117, 121~124) | `ItemOption1~3` = 옵션 그룹 ID | `0x006C32B0`(US_만 의미) | 물리 | 차량 정보 창 수치, DB 옵션 값 |
| 아이템 강화(종류 11 공구) | `SetEnchantItem`이 옵션 교체(`RC627_EnchantRule`) | 같음 | 같음 | `PrEnchantItem2{0}` 뒤 옵션 값 변화 |
| 차량 강화(`PqCarUpgrade` `0x005B7CC0`) | `SetCarEnchant`(단계 + u16 스탯 8종, `CarUpgradeInfo.xml`) | 차량 정보 `PrCarUpgrade`(CarInfo·CarUpgradeInfo 객체) | 화면 | `PcGetCarUpgradeInfo`(DLL `car_upgrade_info`) |
| 쥬얼(26)·드릴(31)·룬(36)·세이버(125) | 대상 아이템 옵션 칸 | `0x005EFE80`/`0x005EF650`(SetItemConversion) | 소켓·칸 41 | `PrConversionItem{0}`, 제거 `PrResetSocket{0}` |

---

## 8. 검증표 (verifier용)

공통 준비(서버 7종이 **꺼진 상태**에서만 DB 쓰기). 캐릭터는 12579(`Rc627Compat`, 레벨 50) 기준. 장착 인벤토리 = `RC_CarInventoryList`에서 `CarIDX = RC_CharacterInfo.LastUseCarIDX AND InventoryType = 1`(12579: 36670), 트렁크 = 같은 차의 `InventoryType = 2`(36674). 장착 칸에 직접 넣는 틀:

```sql
USE GameDB00;
DECLARE @cid int = 12579, @eq bigint = 36670, @cell tinyint = 14, @item int = 8664,
        @o1 int = 0, @o2 int = 0, @o3 int = 0, @id bigint;
DELETE FROM dbo.RC_GetInventoryItem WHERE CharacterID = @cid AND CarInventoryIDX = @eq AND InventoryCellNo = @cell; -- 그 칸의 기존 행(백업 먼저)
INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, MaxEndurance, CurEndurance,
                                ExpireDate, ItemOption1, ItemOption2, ItemOption3, Bonding)
SELECT @cid, @eq, @cell, 0, @item, EnduranceMax, EnduranceMax, '20790606', @o1, @o2, @o3, Bonding
  FROM GameDefinition.dbo.RC_GetItemList WHERE id = @item;
SET @id = SCOPE_IDENTITY();
UPDATE dbo.RC_GetInventoryItem SET ItemIDX = @id WHERE InventoryItemIDX = @id;
```
트렁크에 넣을 때: `EXEC GameDB00.dbo.RC627_GrantInventoryReward @CharacterID=12579, @InventoryIDX=36674, @ItemID=<id>, @Amount=<n>, @PreferredCell=-1, @Granted=@g OUTPUT`(옵션 0, 만료 2079-06-06). 기존 행은 먼저 `SELECT … INTO` 로 백업한다(CLAUDE.md). 패킷 관찰은 기존 `client-a.ndjson` 덤프 방식(수신 객체 덤프)과 GS 로그(`log\rc627_gs.log`)를 쓴다.

### 8.1 장착·해제 (모든 장비 종류, 칸 48개)

| 단계 | 내용 |
| --- | --- |
| 준비 | 트렁크(36674)에 종류마다 대표 1개: 104 6680, 105 6731, 106 6696, 107 10388, 108 6699, 109 6705, 110 6711, 111 6766, 112 6721, 113 8608, 114 6672, 115 6503, 101 3550, 102 6353, 103 6354, 117 8529, 118 8603, 121 8663, 122 8683, 123 8703, 124 3548, 125 18937, 126 19343, 127 19798, 128 20247, 129 20750, 130 20620. 차종 제한이 있는 것(104~114 대표는 `CarID`가 있을 수 있음)은 `RC_GetItemList.CarID IN (0, 182)`인 ID로 바꾼다(`SELECT TOP 1 id FROM RC_GetItemList WHERE type=@t AND CarID IN (0,182) AND ReqUserLevel<=50 ORDER BY id`). |
| 조작 | 인벤토리 창에서 각 아이템을 차량 칸으로 끌어 장착, 다시 트렁크로 해제. 외형2 칸(27~38)은 종류 23 열쇠로 연 뒤 같은 종류를 한 번 더 장착. |
| 기대 패킷 | `PqMoveInventoryItem` → `PrMoveInventoryItem{0}` + `PcUpdateInventory`. 강제 종료·`PrMoveInventoryItem{1}` 없음. |
| 화면 | 차량 외형이 바뀜(범퍼·휠·네온 등), 인벤토리 칸 아이콘. 언더네온은 Y키로 켜짐. |
| DB | `RC_GetInventoryItem`에서 해당 ItemID 행의 `CarInventoryIDX = 36670`, `InventoryCellNo` = 2절 칸 번호. 재접속 후에도 같은 칸. |
| 통과 | 27종 전부 장착·해제 성공, 재접속 유지, 칸 42~47 포함. 실패한 종류는 GS 로그의 `SetInventoryErrorState`·ForcedLogOut 줄과 함께 기록. |

### 8.2 부적 (5절) — 독립 절

| 단계 | 내용 |
| --- | --- |
| 준비 | 레벨 50 미만 시험 캐릭터가 있으면 그것, 없으면 12579(레벨 50: 레이서 경험치 대신 차량 경험치·레인으로 판정). 트렁크에 12814(1005 ×1.5), 11561(1002 ×1.5), 12068(1004 ×2), 14889(1006 +10%), 11339(1001 쥬얼) 각 3개. `SkillUsingInfo`에서 그 캐릭터 행을 비워 둔다(백업 후 `DELETE … WHERE CharacterID=@cid AND SkillID IN (1001,1002,1004,1005,1006)`). 미션 보상 표가 1인 문제(`sql-level-dest-reward.md`)는 먼저 해결된 상태여야 비교가 된다. |
| 조작 | ① 부적 없이 미션 M(예 6200)을 성공 → 기준값. ② 1002만 사용 → 같은 미션. ③ 1004만. ④ 1005만. ⑤ 1006만(뻥튀기 단독). ⑥ 1005+1006. ⑦ 같은 부적 2회 연속 사용(시간 누적). ⑧ 1005 레벨 1 사용 후 레벨 2(12070) 사용(교체). |
| 기대 패킷 | 사용: `PqUseCharmItem` → `PcUpdateSkillUsing`(목록에 SkillID, 남은 시간), `PcUpdateInventory`(개수 −1). 미션: `MrSuccess` +48/+52/+56, +69. |
| 화면 | 버프 칸 아이콘(`buff_icon_carexpup`/`rainup`/`userup`/`up`/`jewel`), 미션 성공 채팅 줄에 "(+N 부적/버프 보너스)", "(+N 레인 부적)". ⑤에서 "경험치 부적을 사용하고 있는 상태에서만 뻥튀기 부적이 사용가능합니다" 1줄(클라이언트 사용 단계에서 막힐 수 있음: `CL 0x00BA711B`가 경험치 부적·PC방 없으면 사용 거부). |
| 수치 검증 | 같은 미션·같은 이벤트 상태에서: ② +52 = round(C₀ × 0.5), ③ +56 = round(R₀ × 1.0), ④ +48 = round(E₀ × 0.5), ⑥ +48 = round(E₀×0.5) + round(E₀×0.1), +69 = 0, ⑤ +69 = 1이고 +48 = +52 = 0. C₀·R₀·E₀ = ① 값(정수 절사 차이 ±1 허용). 레벨 50이면 E 대신 C로 확인. |
| DB | `SkillUsingInfo`(CharacterID, SkillID, AffectTime = 3600000 ms 계열, Param0 = 150/200/110, AffectRemainTick 감소). 아이템 행 감소. 재접속 뒤 같은 행이 다시 읽혀 버프 칸 유지. |
| 통과 | 위 등식 성립, 버프 칸 표시, 재접속 유지, ⑦ 남은 시간 합산(100시간 초과 시 `PcItemCannotUse{8}`), ⑧ 큰 값으로 교체. 레이스 결과에는 부적 몫이 붙지 않는 것이 **원본 동작**(5.3). |
| 추가 | 쥬얼 부적(1001): 레이스 완주 전후 쥬얼 드롭 수 비교(드롭은 확률이라 10회 이상 평균, 판정은 약하게). 스킬 0 부적(11544): 사용해도 아무 응답 없음 = 원본 동작(9절 D6). |

### 8.3 세트 옵션 (6절) — 독립 절

| 단계 | 내용 |
| --- | --- |
| 준비 | 장착 칸에 직접: 세트 1 = 칸 14←8664, 15←8684, 16←8704(옵션 0,0,0으로 넣어 인스턴스 옵션 효과를 없앤다). 세트 348 = 칸 18←12791, 19←12789, 3←12788, 17←12787, 20←12786. 비교용으로 세트 1의 2부위판(칸 16 비움)과 세트 348의 4부위판(칸 20 비움). |
| 조작 | 각 구성으로 접속해 차고·필드에서 차량 정보 창 열기, 같은 직선 구간 가속 시험(선택). 세트 348 상태로 미션 1회. |
| 기대 패킷 | 장착 상태는 로그인 `PcUpdateInventory`로만 온다(능력치 패킷 없음). |
| 화면 | 차량 정보 창의 RPM 계열(세트 1: Red RPM +200, Max RPM +400) 수치가 3부위일 때만 오르고 2부위일 때는 오르지 않음. 세트 348: 토크 +10, 최대 SP +5. 툴팁의 "세트 효과" 표시(위치 미확인 — 보이는 곳을 기록). |
| 수치 검증 | 3부위(완성) − 2부위(미완성) = 옵션 그룹 값. 부분 세트 효과가 있으면 정적 결론(전체 일치만)과 다른 것이므로 보고. |
| 서버 쪽 | 세트 348 완성 시 서버 세션 +2520 = 5.0(미션 게이지). 관찰: 미션 게이지 최대치가 클라이언트 HUD에서 늘었는지, 미션 보상 디버그 로그(`Gauge bonus`)가 켜져 있으면 그 값. 직접 관찰 수단이 없으면 x32dbg로 `GS 0x00561790` 끝의 `InterlockedExchange(+2520)` 값 확인. |
| 외형2 대조 | 같은 세트 348 구성원을 칸 27~38 대응 칸(예 휠 103은 칸 38, 번호판 113은 37, 램프 107은 36)에 넣으면 세트 효과가 **없어야** 한다(`stCantEffectSetItem`). |
| DB | `RC_GetInventoryItem` 장착 행 그대로. |
| 통과 | 완성 시에만 수치 변화, 외형2에서는 변화 없음, 서버 +2520 = 5.0. |

### 8.4 외형 스탯 (7절) — 독립 절

| 단계 | 내용 |
| --- | --- |
| 준비 A(소켓) | 칸 0에 소켓 가능 범퍼(차종 0·182인 104) + 쥬얼 14576(토크 쥬얼)과 드릴 16192를 트렁크에. |
| 조작 A | 드릴로 소켓 뚫기(`PqConversionItem`) → 쥬얼 장착(`PqConversionItem`) → 소켓 초기화(펜치 18921, `PqRemoveJewelItem`). |
| 기대 A | `PrConversionItem{0}`, `PcUpdateInventory`. 제거는 **`PrResetSocket{0}`**(opcode 0x2367052E)이고 연결 유지. |
| 화면 A | 범퍼 툴팁 소켓 표시, 차량 정보 창 토크 증가 → 제거 후 원래대로. |
| DB A | 범퍼 행 `ItemOption1~3`이 소켓 값(u16 쌍)으로 바뀜. 예: 쥬얼 그룹 ID가 `ItemOption1`의 하위 또는 상위 16비트. |
| 준비 B(627 칸) | 칸 43←19798(엠블럼), 칸 46←20750(터보), 칸 47←20620. 옵션은 `GetItemEquipOptionList`의 유일 후보를 그대로 넣는다: `SELECT ItemID, optionIDX, [option] FROM GameDefinition.dbo.RC_GetItemEquipOptionList WHERE ItemID IN (19798,19799,20507,20511,20750)` + `RC627_BindEquipOptionOrder`(옵션 칸 번호 1~3 → `ItemOption1~3`). |
| 조작·화면 B | 차량 정보 창: 엠블럼의 토크 +30, 최대 SP, 이동 공격력이 반영되는지(클라). 서버 +2520이 5.0 늘어나는지(9절 D1: 지금은 **늘지 않을 것**으로 예상). |
| 준비 C(외형2) | 종류 23 열쇠(13961)로 외형2 칸 열기 → 칸 27에 범퍼 장착. |
| 화면 C | 겉모습은 외형2 범퍼, 능력치는 칸 0 범퍼 기준(외형2는 능력치 없음). |
| 통과 | A: 소켓 수치 반영·제거 정상. B: 클라 수치 반영(서버 불일치는 D1로 기록). C: 겉모습만 바뀜. |

### 8.5 파츠 옵션·강화

| 단계 | 내용 |
| --- | --- |
| 준비 | 칸 11 엔진 8531(알파엔진 1.1 파워)에 옵션 후보에서 고른 3개(`RC_GetItemEquipOptionList WHERE ItemID=8531`, 칸 1·2·3별 하나)를 넣은 행과 0,0,0 행 두 벌. 강화 공구 11813 3개. |
| 조작 | 두 벌을 번갈아 장착해 차량 정보 창 비교 → 공구로 강화(`PqEnchantItem2`). |
| 기대 | `PrEnchantItem2{0..4}`, `PcItemUseResult`, `PcUpdateInventory`. 실패 시 복구 창 → `PqEnchantRecover`. |
| DB | 강화 뒤 `ItemOption1~3` 변화(`RC627_EnchantRule` 규칙대로). |
| 통과 | 옵션 있는 행의 수치 > 0,0,0 행, 강화 후 옵션 값 변화가 화면에 반영. |
| 차량 강화 | `PqCarUpgrade` → `PrCarUpgrade 0/2`, `PcGetCarUpgradeInfo`(notifyType 0). `SetCarEnchant` 행의 스탯 8종이 정보 창과 같은지. 변경·되돌리기는 1/99·18/10 아이템(DLL `upgrade`). |

### 8.6 소모·기타 종류 (경로별 한 번씩)

| 종류 | 대표 | 조작 | 기대 패킷 | 통과 |
| --- | --- | --- | --- | --- |
| 5 | 8336 [편의점] 1차 홍보 | 더블클릭 | `PrTryUseQuestStartItem` → `PrUseQuestStartItem{0}` | 퀘스트 목록에 추가, 아이템 −1 |
| 6 | 8521 | 사용 | 실패 시만 `PrUseEventApplyItem{1}` | 연결 유지, 아이템 −1 |
| 7·8 | 11154, 11160 | 확성기 입력 | `PrConfirmUseItemMic`(티켓) → 채팅 방송 | 전 채널/채널 표시 |
| 9 | 17960(길드장) | 사용 | `PrExpandGuildMember{0}` | 길드 최대 인원 증가 |
| 11 | 11813 | 8.5 | | |
| 14 | 11740 | 사용 | `PcItemUseResult{0}`, `PcRemoveInvenItem` | 마을로 이동 |
| 15·16 | 11804, 11942 | 열기 | `PrLotteryItem{0, 목록}` 또는 `{4}`(비동기 대기) | 결과 아이템 생성, 원료 −1 |
| 18 | 12028 | 차량 스킬 초기화 | `PrUndoAllCarSkill{0}` | 스킬 포인트 회수 |
| 19·20 | 12646, 12650 | 주사기 | `PrTryCarExp` → `PcUpdateCarExp` | 차량 경험치 이동량 = 값 |
| 22 | 13628 | 주사위 | `PrUseDiceDropItem` + `PcDropItem` | 드롭 생김 |
| 23 | 13961 | 외형 칸 열기 | `PrOpenExteriorCell{0}`, `PcUpdateCarExtState` | 외형2 칸 열림(`GetCarExtState`) |
| 26·31·35·36 | 8.4 | | | |
| 27 | 15274 | 사용 | `PrUseClassRacePointItem{0}` | |
| 28 | 16207 BZO차량키 | 사용 | 차량 획득 응답(`PrAcquireCar`, DLL `pr_acquire_car`) | 차고에 차 추가 |
| 29 | 15449 | 사용 | **미확인**(어떤 패킷이 나가는지 기록) | 결과 아이템 |
| 30 | 15526 | 파티 중 사용 | `PcUpdateSkillUsing`(파티원 포함) | 파티원 버프 칸 |
| 33 | 16932 | 렌트카에서 사용 | `PcUpdateCarExp` | |
| 34 | 18337 | 길드 주유 강화 | `PrImproveGuildFuel{0}` | 길드 스킬 907 |
| 37·38 | 19060, 19062 | 사용 시도 | **627 클라이언트가 무엇을 보내는지 관찰**(580 패킷은 627에 없음) | 결과 기록(9절 D5) |
| 39 | 20752 | 싱글 플레이 | `PqPlayAloneStart` 처리 로그(native-item-kinds.md 6절) | 티켓 −1 |
| 201 | 6207 | 빙고 카드 사용 | `PrUseBingoCardItem{0}` | 20장까지 |
| 301~305·321 | 10945 | 상점 구매 | `PrBuyStock{0}` | 창고 확장 |
| 기간제 | 상점 기간 상품(`RC_GetStockItemHave.Duration ≠ 0`) | 구매 후 `ExpireDate`를 과거로 UPDATE → 재접속 | `PqUpdateExpiredInventory` → `PcExpiredItem`, `PcUpdateInventory` | 만료 아이템 삭제 |
| 판매·버리기 | 아무 아이템 | 판매/버리기 | `PrSellInventoryItem{0, 합계}`(SellPrice), `PrDropInventoryItem` | 돈 증가·행 삭제 |
| 선물 | 상점 선물 | `PqGiftStock` → 받는 쪽 `PqAcceptGift` | `PrGiftStock`, `PrAcceptGift{0}` | 받는 쪽 인벤토리 생성(옵션 굴림 여부 DB 확인) |

---

## 9. 결함 후보 (정적으로 확실하거나 강하게 의심되는 것)

| # | 내용 | 근거 | 영향 | 수정안 | 상태 |
| --- | --- | --- | --- | --- | --- |
| **D1** | 서버 옵션 합산 `GS 0x006C32B0`이 칸 27 이상(41 세이버, 42·43·45·46·47)의 인스턴스 옵션을 무시한다. 클라이언트 `CL 0x00CBCFEA`는 39·41·42·43·45·46·47을 합산한다. 엠블럼(127)·터보(129)·130·세이버 룬의 `US_MissionGauge`가 클라이언트에만 반영된다 | `0x006C32B0` 조건 `i != 18 && i < 27`(DLL `slot48_stats`는 루프 상한만 48로 넓힘), CL 조건 직접 읽음 | 미션 게이지 최대치 불일치(서버 값이 작음). 627 게이지 판정이 서버 값을 쓰면 미션 실패·보상 차이 | DLL `slot48`에 술어 교체: `0x006C32B0`의 칸 술어를 클라 술어 `(i<20 ∨ i>23) ∧ (i<27 ∨ i∈{39,42,43,45,46,47})`로, 칸 41은 `CL 0x0048F76C`와 같은 3개 펼침(그 함수의 서버 대응이 없으면 DLL에 구현). 칸 18 포함 여부도 클라에 맞춤 | 정적 확인(영향은 추론) |
| **D2** | 시험 캐릭터 12579·12585·12690의 장착 부품 31행이 전부 `ItemOption1~3 = 0`. 설치 스크립트·`RC627_GrantInventoryReward`가 넣은 부품도 0 | DB 확인 | "파츠 옵션 효과" 실기 검증 불가, 사용자에게는 옵션 없는 부품으로 보임 | 시험 준비 SQL에서 후보 목록으로 옵션을 채운다(8.5). 장비를 지급하는 DB 쪽 프로시저(`RC627_GrantInventoryReward` 등)가 장비 클래스일 때 칸별 후보에서 하나를 고르도록 고친다(`ABS(CHECKSUM(NEWID())) % 후보 수`) | DB 확인 |
| **D3** | `GetSkillInstanceList`가 `ORDER BY` 없이 힙(`RC_GetSkillInstanceList`는 HEAP) 순서로 돌려준다. 1005는 레벨 6(250)이 맨 앞 | DB 확인(실행 결과) | 서버 적재기 `GS 0x00704550`이 레벨 값으로 배열 크기를 맞추고 넣는 것으로 보여(`0x007072C0` 확장 후 `0x00707100`) 순서 무관일 가능성이 높다(추론). 순서대로 push라면 1005 레벨 1 부적(12814)이 2.5배가 된다 | `ORDER BY L.SkillID, L.unknow1` 추가(무해). 실기: 12814 사용 후 `SkillUsingInfo.Param0 = 150`인지 | 정적 확인(DB) / 영향 미확인 |
| D4 | `US_MissionTime` 옵션 그룹이 DB에 0개 | DB 확인 | 서버 +2528 미션 시간 보너스가 항상 0. KR 원본에도 없었으면 정상 | 조치 없음(기록) | DB 확인 |
| D5 | 종류 37(세이버 충전기)·38(세이버 제거기)의 580 경로 `PqSaverClean`/`PqSaverRelease`가 627에 없다 | changed-master(590/580-only) | 627에서 이 아이템이 다른 패킷으로 쓰이면 서버가 모름 → 무반응 | 실기에서 627이 보내는 패킷 확인 후 결정(8.6) | 정적 확인 / 627 경로 미확인 |
| D6 | SkillID 0인 부적 11개(11544 "(사용불가)불스원샷" 등, 11671~11708 과일모듬 4개 CharmType 1)는 `PqUseCharmItem`이 **응답 없이** 끝난다 | `GS 0x006578B0` `0x00706340` 실패 분기 | 클라가 응답을 기다리면 사용 UI가 멈춘 것처럼 보임. 대부분 "(사용불가)" 표기라 원본 의도일 수 있음 | 조치 보류. 실기에서 UI 멈춤이면 DLL에서 `PcItemCannotUse{3}` 응답 | 정적 확인 |
| D7 | 세트 462는 옵션 그룹 345가 없고 구성원도 0, 576·809·1021은 구성원 0 | DB 확인 | 효과 없음(이름이 "사용안함" 계열) | 조치 없음 | DB 확인 |

참고(결함 아님, 원본 동작):
- 경험치·레인·뻥튀기 부적은 레이스·RUN·럭키 스팟에 적용되지 않는다(5.3).
- 외형2 칸은 능력치 없음.
- 레벨 50 캐릭터는 레이서 경험치가 차량 경험치로 옮겨진다.

---

## 10. 현재 DLL(`native627\src\gs\`)이 다루는 것 / 다루지 않는 것

| 다루는 것(영역) | 다루지 않는 것 |
| --- | --- |
| 종류 39·126~130 적재(`itemkinds`, `appearance`), 칸 42~47 종류(`equip_cell_type`), 48칸 재계산·세트 상한(`slot48_stats`), 신규 캐릭터·기본 장비·전시 차량 48칸 | 칸 27 이상 옵션 합산(D1) |
| 쥬얼 제거 응답 `PrResetSocket`(`remove_jewel`), 룬 제거(`rune`) | 종류 37·38의 627 경로(D5) |
| 부적 +69 표지·PC방 605(`pcbang`, `popping_notice`), 스킬 707/708·분류 int3(`skillparam`) | 레이스 부적 배율(원본에도 없음) |
| 강화 변경·되돌리기(`upgrade`), 차량 강화 정보 와이어(`car_upgrade_info`) | 종류 29 캡슐 경로(미확인) |
| 싱글 플레이 티켓(`playalone`), 퀘스트 자동완료 충전(`questauto`), 보너스 캡슐(`bonus`), 빙고 20장(`bingo_limit`), 캐시 상점 즉시 완료(`cash`) | 옵션 0으로 지급되는 DB 경로(D2) |
| 레벨 제한 26개 결합 아이템(`item_level_ranges`) | `GetSkillInstanceList` 순서(D3, SQL 몫) |

---

## 11. 남은 불확실성 (영향 큰 순)

1. **U1 (D1의 영향)**: 서버의 `US_MissionGauge`(+2520) 값이 627 클라이언트의 미션 게이지 판정·보상에 실제로 쓰이는지. 관찰: 엠블럼 19798(옵션 포함) 장착 전후 같은 미션에서 클라 HUD 게이지 최대치와 `MrSuccess` 보상, GS `0x00561790` 결과값.
2. **U2**: 클라이언트 차량 정보 창이 `CL 0x00CBCFEA`의 어느 호출자이며 세트·소켓·칸 42~47 옵션이 그 창 수치에 들어가는지. 관찰: 8.3·8.4의 창 수치.
3. **U3 (D3)**: 스킬 인스턴스 적재가 레벨 색인인지 순서 push인지. 관찰: 12814(1005 레벨 1) 사용 직후 `SkillUsingInfo.Param0`(150이어야 함), 미션 +48 = E×0.5.
4. **U4**: 종류 13·21·29·32·310~315의 627 사용 패킷. 관찰: 사용 시 클라 송신 패킷 덤프.
5. **U5**: 종류 37·38을 627이 어떻게 쓰는지(D5).
6. **U6**: 부적 v222·v223(뻥튀기 조건의 다른 두 플래그)의 정체. 관찰: PC방 설정 켬/끔에서 1006 단독 사용 시 +48/+52.
7. **U7**: 세트 효과가 툴팁·정보 창 어디에 표시되는지(`wrSetEffect`, `stTipNameItemSet` 참조 위치 미발견).
8. **U8**: 쥬얼·룬의 소켓 값이 `ItemOption` 상·하위 16비트 중 어디에 들어가는지(`SetItemConversion` 인자 조립 미독). 관찰: 8.4 A의 DB 값.

## 12. 이번에 쓴 근거 파일

- 서버 의사코드 발췌: `GS 0x005A80E0`, `0x006C32B0`, `0x00484470`, `0x00484670`, `0x00484700`, `0x006C1270`, `0x00484990`, `0x00561790`, `0x00561980`, `0x00561490`, `0x006BFCB0`, `0x0059D1A0`, `0x006578B0`, `0x00657620`, `0x00657740`, `0x00657300`, `0x006703C0`, `0x0067C540`, `0x00704550`.
- 클라이언트: `CL 0x00CBCFEA`, `0x0048BB5E`, `0x0048BD43`, `0x0048BDDF`, 칸 표 `0x01077F08`, 문자열 `data09_at_StringBag.pairs.csv`.
- DB: `GameDefinition`(RC_GetItemList, RC_GetItemEquipOptionList, RC627_BindEquipOptionOrder, RC_GetOptionDef, RC627_EmblemOption, RC_GetSetItemList/Def, RC_GetSkillList/InstanceList, RC627_Rune*), `GameDB00`(RC_GetInventoryItem, RC_CarInventoryList, RC_CharacterInfo, SkillUsingInfo, 프로시저 본문).
- 기존 문서: `specs-20261125\native-item-kinds.md`, `native-slot48.md`, `reward-chat-pcbang-talisman.md`, `analysis-v2\10-server580\GameServer\handler-details\handlers-part1..3.csv`, `analysis-v2\60-server627-spec\features\07-…`, `36-…`, `50-diff-580-627\master\changed-master.csv`.
