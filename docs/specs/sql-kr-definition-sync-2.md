# KR 캐시 기준 정의 데이터 동기화 2차 (나머지 캐시)

작성: 2026-11-25, sql-impl(+포크 2). 상태: **작성됨, 공유 인스턴스(`RC627H231127`) 미설치**. 사설 복제 `RC627W3Fresh`에서 세 묶음을 한 트랜잭션으로 적용 → 자체 검증 → 두 번째 적용(변경 0행) → 롤백까지 시험했다(커밋하지 않아 복제는 그대로). 서버가 이 정의를 읽어 캐시를 만들고 627 클라이언트가 받아 본 것은 아니다(**실기 미검증**). 공유 인스턴스는 SELECT/EXEC와 `SET PARSEONLY`만 했다.

1차(`sql-kr-definition-sync.md`: 아이템 04·상점 08·변환 12)는 이미 공유 인스턴스에 설치돼 있었다(아이템 15,082행, 레시피 6,863개 확인). 이번 SQL은 그 위에 얹는 것이고 1차 표를 건드리지 않는다.

## 0. 먼저 알아야 할 것 (호출자 결정이 필요한 것)

1. **새 표 2개와 프로시저 2개가 바뀐다.** 표현할 수 없는 값만 새 `RC627_` 표로 뺐다. 기존 표의 열·구조는 그대로다.
   - `RC627_BlockKeyword`(종류·순번·단어·치환어) + `GetBlockKeywordList` 본문 교체: KR 금칙어는 종류 1(643개)·종류 2(1,291개)로 목록이 다른데, 590 표 `RC_BlockKeyword`는 종류 열이 없고 프로시저가 두 종류에 같은 1,395개를 줬다(KR 목록과 단어가 겹치는 것은 380/392개뿐). 이제 `@BlockKeywordType`별로 KR 목록을 준다(종류 1은 치환어 열 = 빈 문자열, 캐시의 list1이 전부 빈 값). ChatAgent·MessengerAgent는 종류 1을 부르므로 **채팅 필터 단어가 590의 1,395개에서 KR의 643개로 바뀐다.**
   - `RC627_RoadFightRivalText` + `GetRoadFightRivalNPC` 본문 교체: 라이벌 대사 207–293자가 `RoadFightRivalNPC.Nvarchar5`(100자 열, 50자 저장)에 안 들어간다. 표에는 앞 50자, 새 표에 전문.
   - 기존 스키마 변경 금지에 걸리지는 않지만 CLAUDE.md의 "묻고 하는 것(스키마 변경)" 경계라서 설치 전에 알린다.
2. **`quest-mission-sample627.sql`이 `GetBlockKeywordList`를 옛 본문으로 다시 만든다**(173행). 그 파일을 이 SQL 뒤에 돌리면 KR 본문이 덮인다. 설치 순서는 그 파일 먼저, 이 SQL 나중이거나 그 파일에서 프로시저를 빼야 한다(그 파일은 건드리지 않았다).
3. **`GetCarSkill`이 바뀐다**(스킬 묶음). KR 캐시의 차량 스킬 연결은 701 → 2001 하나뿐인데 서버는 701–706 → 14017로 돌려주고 있었다. KR대로 701 → 2001만 남기고 702–706은 0. 다른 SQL에서 쓰는 곳은 찾지 못했지만 서버 로직이 702–706의 14017을 기대하면 되돌려야 한다(되돌리기: 백업 CSV의 `RC_GetSkillList.CarSkill`).
4. **퀘스트 NPC 위치 id가 미션 포트 id와 겹친다.** KR 캐시에서 NPC의 위치 id(f0)가 NPC id와 같다. 기존 미션 슬롯 포트 2·4·5·6·7이 쓰던 위치 행(`RC_GetRegenPosList` 2,4,5,6,7)을 KR NPC 위치로 덮어야 해서, 덮기 전에 옛 행을 `PositionId = 627000000 + id`로 복사하고 `MissionNpcSlotList.MissionRegenPort`를 거기로 돌렸다(미션 NPC 스폰 위치 보존, 슬롯 행 7개).
5. **삭제 없음.** 590 전용 행은 어느 표에서도 지우지 않았다(목록은 6절). 다만 "같은 키를 KR 목록으로 다시 쓰는" 문장은 있다: 옵션 값 행(73행), 세트 구성 행(103행)을 지우고 KR 순서로 다시 넣는다. 1차의 옵션 목록 재작성과 같은 성격이다.
6. **레벨표·길드 경험치는 KR 값이 없다.** 6절·5절 참조.

## 1. 산출물 (WORK = `runtime-627-headless-20261123-112708`)

| 파일 | 용도 |
| --- | --- |
| `kr-definition-sync627-text.sql` (282 KB, 16배치) | 옵션 05, 세트 07, 금칙어 13 |
| `kr-definition-sync627-skillcar.sql` (221 KB, 19배치) | 스킬 11, 차량 목록·차량 스킬, 구역 14, 지역·구역 06, 길드 레벨표 |
| `kr-definition-sync627-world.sql` (56 KB, 12배치) | 퀘스트 NPC 16, 미션 전역 보상 21, 로드파이트 20, 거래처 02 |
| `install-kr-definition-sync627-2.py` | 설치기. 기본 dry-run, `--apply`(공유는 `--servers-stopped`), `--rollback-after`, `--check-idempotent` |
| `tools-defsync\gen_text.py` `gen_skillcar.py` `gen_world.py` | SQL 생성기(KR 캐시 덤프 → 데이터 인라인 SQL) |
| `tools-defsync\verify_text.py` `verify_skillcar.py` `verify_world.py` | `plan(cur)` 읽기 전용 대조, `verify(cur)` 설치 후 실제 프로시저 ↔ KR 캐시 대조 |
| `tools-defsync\defsync2_lib.py` `defsync2_text.py` `text_data.py` `world_data.py` `test_group.py` `compare_misc.py` | 공용·시험 도구 |

SQL은 데이터가 안에 들어 있어 단독으로 돌릴 수 있다(첫 줄 `-- TABLES:` 목록이 백업 대상). 모든 단계가 다시 돌려도 0행이다.

## 2. 설치 순서와 방법

```
python install-kr-definition-sync627-2.py                                    # dry-run (읽기 + PARSEONLY, 결과 verify-20261125\kr-definition-sync\<인스턴스>-2-dry-run.json)
python install-kr-definition-sync627-2.py --instance RC627W3Fresh --apply --rollback-after --check-idempotent   # 리허설
python install-kr-definition-sync627-2.py --apply --servers-stopped --check-idempotent                          # 공유 인스턴스
```

`--apply`: ① 대상 표 35개를 `verify-20261125\pre-install-kr-definition-sync-2\<인스턴스>\<시각>\*.csv`로, 바뀌는 프로시저 2개를 `proc-*.sql`로 백업(덮어쓰기 없음) → ② text → skillcar → world 순서로 한 트랜잭션 → ③ 각 묶음의 verify가 실제 프로시저를 KR 캐시 덤프와 대조, 하나라도 어긋나면 롤백 → ④ 커밋. 묶음끼리 겹치는 표는 없다. 1차(`install-kr-definition-sync627.py`)와도 겹치지 않는다. 사설 복제의 프로시저 본문은 공유보다 옛것이라 `verify_world.ensure_procs`가 열린 트랜잭션 안에서만 공유 본문을 복사한다(공유에서는 아무것도 안 함).

## 3. 캐시별 차이와 넣는 것

KR 캐시 20개 중 이번 대상: 00 03 02 05 06 07 09 10 11 13 14 16 18 20 21 (17·19는 DB가 아님: XML·파일). "전"은 공유 인스턴스 측정(2026-11-25), "후"는 복제의 트랜잭션 안(검증 통과).

| 캐시 | 원천 프로시저 | KR | 전: 추가 / 갱신 / 서버 전용 | 후 | 넣는 것 |
| --- | --- | ---: | --- | --- | --- |
| 00 빙고 | `GetBingoCardIDList` 등 4개 | 850 | 0 / 0 / 0 (카드·아이템·칸·보상 전부 일치) | 같음 | 없음(실제 프로시저로 재확인) |
| 03 강화 | `GetEnchantList` | 157 | 0 / 0 / 0 | 같음 | 없음 |
| 05 옵션 | `GetOptionList`·`GetOptionDef` | 783 | 2 / 60 (+값 순서만 3) / 25 | 0 / 0 / 25 | 그룹 788·789 추가, 값 목록 60개 KR로 재작성(행 73 삭제 → 177 삽입, 예 396–437·765–787), 텍스트는 이미 KR |
| 07 세트 | `GetSetItemList`·`GetSetItemDef` | 1,078 | 109 / 489 (이름 489·옵션 18·구성 19) / 0 | 0 / 0 / 0 | 세트 109 추가, 이름·옵션 갱신, 구성 목록 103세트 재작성(행 659). 구성 순서만 다른 880 한 건은 그대로 |
| 09 문자열 | `GetStringBagList` | 4,939 | 0 / 0 / 64 | 같음 | 없음(KR 4,939키는 이미 `RC627_StringBag`) |
| 10 재활용 | `GetItemRecyclingList` | 50(+합성) | 0 / 0 / 0 | 같음 | 없음(집합은 일치, 순서만 다름: 6절) |
| 18 차량 | `GetCarClass`·`GetCarDisplayName` | 10 / 223 | 0 / 0 / 0 | 같음 | 없음 |
| 13 금칙어 | `GetBlockKeywordList` | 643 / 1,291 | 종류 1: 서버 1,395개·공통 380, 종류 2: 공통 392 | KR와 순서까지 같음 | 새 표 행 1,934 + 프로시저(0절 1) |
| 11 스킬 | `GetSkillList`·`GetSkillInstanceList`·`GetCarSkill` | 스킬 146, 인스턴스 712 | 스킬 14 추가(10 22 154–160 603–605 707 708), 5 갱신(105–109 종류·이름·아이콘); 인스턴스 필드 차이 needSP 157·f12 210·f16 151·c3 140·c4 92·가격 27·레벨 26, 레벨 수 부족 8스킬(153 1002 1005 1206–1210) | 차이 0 | 스킬 14 추가·100 갱신, 인스턴스 357 갱신·61 추가, `CarSkill` KR화(0절 3) |
| 14 구역 | `GetZoneList`·`GetZoneAreaList`·`GetZonePolygonList` | 10 | 10곳 모두 다름(이름·레벨 열, 다각형·시작점 NULL 자리표시) | 0 | 이름·레벨 열 10 갱신, 다각형 점 99 추가+10 채움, 시작점 10 채움(임의) |
| 06 지역 | `GetRegionList` | 25 | 1 추가(`gr` 20480) | 0 | 1행 |
| 06 구역 | `GetAreaList` | 1,081 (kr 863·n1 61·d1 157) | 219 추가 / 862 갱신(이름 518·종류 556·라벨 104·좌표) / 138 | 0 / 0 / 138 | 지역 코드(node0)를 kr ''·n1 '1'·d1 '49'로, 좌표 문자열·이름·종류·라벨 KR화. 지금까지 1,000행 전부 지역 0이었다 |
| 16 퀘스트 NPC | `GetQuestNpcList`·`GetQuestNPCSlotList`·`GetQuestNPCJobList`·`GetRegenPosList` | 99 | 96 추가 / 3 갱신(2·7·28) / 32 | 0 / 0 / 32 | NPC 96·슬롯 96·업무 113·위치 94 추가, 위치 5 갱신, 미션 포트 보존(0절 4) |
| 21 미션 전역 보상 | `GetMissionGlobalReward`·`…ItemRate` | 33 | 33 / 0 / 2 | 0 / 0 / 2 | 보상 33 + 아이템 비율 48 |
| 20 로드파이트 | `GetRoadFight`·`…Mission`·`…Area`·`…RivalNPC` | 44 / 10 / 4 | 44 추가 / 0 / 26; 구역 10 추가; 라이벌 3 추가·1 갱신 | 0 / 0 / 26 | 44 + 미션 연결 176 + 자리표시 미션 176 + 구역 10 + 라이벌 4(+대사 표 4) |
| 02 거래처 | `GetDealShopList` 등 | 72 | 71 추가 / 1 갱신(1677) / 0 | 0 | 상점 71·위치 71·판매 아이템 213·퀘스트 142 |
| 레벨표 | `GetCountryRelease`·`GetUserLevelTable`·`GetNewUserLevelTable`·`GetCarLevelTable` | – | 최대 레벨 50·200 이미 설정, 캐릭터 1–50·46–50·차량 1–200 행 있음 | 같음 | 변경 없음(5절) |
| 길드 레벨표 | `GetGuildLevelTable` | – | 0행 | 30행 | 임의(5절) |
| 차량 정의 | `GetCarList` | 223 | 3 추가(차 7·25·29) / 이름 74 갱신 | 223/223 | 클래스는 임의(5절) |

**캐시 21의 정정**: 캐시 21은 "미션 NPC 슬롯"이 아니라 `GetMissionGlobalReward` + `GetMissionGlobalRewardItemRate`(GS `0x00682D30`: `MisionNpcSLot` 읽기는 보상 위치용이고 21번 캐시에 실리는 객체는 종류 21의 전역 보상, 정적 확인; 열 `key f0 b4 b5 b6 f8 f12 l16 l_u16` = 보상 행 + 아이템 목록·비율). `cache-to-proc.csv`의 21행 표기를 고쳐야 한다. 미션 슬롯(`MissionNpcSlotList`)·미션 정의(`MissionList`)는 캐시에 나가지 않는 서버 전용이라 KR 값이 없고 `quest-mission-sample627.sql`이 맡는다.

## 4. 넣지 않는 것

- 590 전용 행 삭제: 6절 목록. 이 SQL로는 서버 캐시 05·06·16·20·21이 KR보다 항목이 많게 남는다.
- **퀘스트 정의 본문과 NPC→퀘스트 ID 목록(캐시 16의 `data16.b`, 41개 NPC·1,445개 ID)**: 퀘스트 정의(기능 35)와 한 묶음이라 이번에 쓰지 않았다. NPC는 들어가지만 NPC에 연결된 퀘스트 목록은 `GetQuestList` 쪽에서 나온다.
- 미션 정의(`MissionList`)의 KR 값, 슬롯 `MissionNpcSlotList`, `GetNpcResList`(캐시가 안 싣는다).
- 캐시 17(`cardefaultequip.xml`), 19(스크립트 파일): DB가 아니다. 차량 업그레이드 단계는 `CarUpgradeInfo.xml`이라 DB에 없다. 트랙 목록은 RA 트랙 XML 파일이고 DB쪽은 `GetRegionList`(위 `gr`; `d1`은 이미 있었다)뿐이다.
- `ZoneAreaList`의 NULL 자리표시 10행(KR에는 없음), 구역 11(KR 10개), 차량 id 51 중복 행: 지우지 않고 남김.

## 5. 임의로 정한 값 (KR 캐시에 없음)

| 값 | 정한 값 | 근거 |
| --- | --- | --- |
| 레벨 경험치표(`RC_UserLevel` 1–50, `RC_NewUserLevel` 46–50, `RC_CarLevelTable` 1–200) | **바꾸지 않음**: 590 합성값(레벨×100) 그대로 | `20-client627`에서 클라이언트 경험치표를 찾지 못했다. 레벨 상한은 `GetCountryRelease` 50·200으로 이미 맞다 |
| 길드 레벨표 `GuildLevelTable` | 레벨 1–30, 경험치 = (L−1)·L·500 (레벨 1 = 0) | 표가 비면 길드 레벨업이 없다. 레벨은 1부터 연속이어야 한다(MA `0x0049F800`). 상한 30은 임의 |
| 새 차량 7·25·29의 `CarClass` | 5, 6, 5 | 이름이 같거나 같은 계열인 기존 차량 |
| `ZoneStartPointList` | KR 다각형의 무게중심 | 기존 행은 NULL이었다 |
| 새 지역 `gr`의 격자 열 | 지역 `g1` 값 복사 | 같은 종류(5) |
| 스킬 인스턴스 c1(캐시에 없음) | KR 목록의 순번(1부터) | GS `0x00704550`: 0이면 `__debugbreak`, 중복이면 `__debugbreak`, 스킬 안에서 1..N 연속이면 안전 |
| 스킬 본표 텍스트 255자 초과분 | 잘라 넣고 전문은 `RC627_Skill*Text` | 열 길이 |
| 퀘스트 NPC `QuestModelId` | 같은 일러스트를 쓰는 기존 NPC의 값, 없으면 50 | 캐시 미전송 |
| 퀘스트 NPC 위치 | `PositionId` = NPC id, `PositionMove` = `PositionStand`, 슬롯 값 `'0'`, 업무 `Id` = 6270000+n | 위치 id는 캐시 f0이 NPC id와 같아서 강제됨(정적 확인), 나머지는 590 패턴 |
| 로드파이트 미션 176개 | 이름 "로드파이트 미션 N", 열 4/5/6/8/9/10은 미션 240에서 복사, 목표 행 없음 | 캐시가 로드파이트→미션 id만 싣는다 |
| 로드파이트 날짜 | KR처럼 시작 = 끝 | 1900-01-01 기준일(추론) |
| 라이벌 `Int2` | = id | 캐시 미전송 |
| 미션 전역 보상 아이템 비율 | DB값 = 캐시값 | GS 배율 `flt_96C634` 를 1로 가정(값 미확인) |
| 거래처 `GetDealShopList` c3·c4·c6·c7, 거래 퀘스트 국가 | 기존 상수(0/0/이름/빈칸), 국가 `'k'` | 프로시저 인자가 `nvarchar(1)`이라 `'kr'`이 `'k'`로 잘린다 |

## 6. 590 전용·순서만 다른 것 (삭제하지 않고 목록만)

| 캐시 | 서버 전용(590) | 설치 후 KR와 달라지는 점 |
| --- | --- | --- |
| 05 | 그룹 790 811–816 956–973 (25개, 790은 21행 중복) | 서버 캐시에 25개 더 |
| 07 | 없음 | 구성 순서만 다른 세트 880, 값 순서만 다른 옵션 470 504 661, `GetItemRecyclingList`는 id 오름차순이라 KR 순서와 다름 — 모두 의미 영향 없음, 캐시 바이트 해시만 다름 |
| 09 | 64키: `stCancelRequest` `stCarClass` `stSkillNeedltem` 등(오타 포함 590 키) | 서버 캐시에 64개 더 |
| 06 | 구역 138개(590에만 있는 id) | |
| 14 | 구역 11, 영역 자리표시 10행 | |
| 16 | NPC 32개(id 1000대)와 그 슬롯 91행·업무 32행 | 서버 캐시 16이 131개 NPC |
| 20 | 로드파이트 26개(id 10000–10025), `RoadFightMission` 자리표시 1행 | |
| 21 | 전역 보상 id 1·2 | |
| 02 | 거래 퀘스트 자리표시 `'0'` 1행 | |
| 11 | 없음 | |

D11 대로 KR 캐시와 같게 하려면 이 항목들을 지워야 하며 그것은 호출자의 승인 사항이다.

## 7. 검증 결과

복제 `RC627W3Fresh`, 한 트랜잭션: 파싱 47배치 통과 → 적용(묶음 로그의 모든 단계 행 수 위 표와 같음) → verify 문제 0 → 두 번째 적용 전 단계 0행 → verify 문제 0 → 롤백(복제는 그대로). 실행한 명령: `install-kr-definition-sync627-2.py --instance RC627W3Fresh --apply --rollback-after --check-idempotent` (결과 `verify-20261125\kr-definition-sync\RC627W3Fresh-2-apply-20261125-081832.json`). 묶음별 `test_group.py`로도 각각 통과.
verify가 확인하는 것: 05 옵션 783개(이름·설명·값 목록)·07 세트 1,078개(이름·옵션·구성)·09 4,939키·10 재활용 50행·13 두 목록(순서까지)·18 / 11 스킬 146·인스턴스 712행·차량 스킬·차량 223·지역 25·구역 1,081·구역(Zone) 10 / 16 NPC 99(위치 f16·좌표·업무)·21 보상 33·20 로드파이트 44(미션 구성·날짜)·구역 10·라이벌 4·02 상점 72. 모두 **실제 프로시저를 EXEC해 GS가 읽는 방식으로 조립**해 비교한다(GS 조립 근거 주소는 `cache-to-proc.csv`·0.x절).
공유 인스턴스 dry-run: 47배치 PARSEONLY 통과, 결과 `RC627H231127-2-dry-run.json`.

## 8. verifier 가 실기에서 볼 지점

1. 서버 기동 로그: 퀘스트 NPC·미션·로드파이트·스킬 적재에서 `int 3`(`__debugbreak`)이 없는지(스킬 인스턴스 c1 중복·0, 로드파이트 미션 id, 퀘스트 NPC 위치 id가 걸리는 곳).
2. 첫 접속 `PcUpdateCacheData`: 캐시 05·06·07·11·13·14·16·20·21·02가 한 번 오고 두 번째 접속에는 안 오는지. 서버 전용 항목(6절) 때문에 KR 파일과 바이트는 다르다.
3. 스킬 창: 707·708 표시(`stSkill…Param` 줄 포함), 스킬 레벨·가격·툴팁이 KR, `PqUseSkill` 707/708 사용 시 ForcedLogOut 564/600 없음. **707·708의 매개변수 표는 GS 하드코딩이 701–706뿐이고 `SkillParamText.xml`로만 채워진다**(KR 캐시의 `sub` 목록: 707 3항목·708 4항목). 이 XML이 서버 쪽에 없으면 DB만으로는 안 채워진다 — XML 담당 확인.
4. 지도: 지역 kr·n1·d1 지역 이름·구역 이름 표시(d1 157개), 구역 경계(Zone 다각형), 차량 목록 화면의 차 이름(`Sonnet6` 등).
5. 퀘스트 NPC: 무치(2)·루마(4)·머슴이(7)의 위치·방향(f16: 지역 4097/4098)과 업무 창. 미션 NPC가 옛 위치에 서는지(포트 보존).
6. 채팅 필터: 종류 1(ChatAgent) 단어가 643개로 줄었다 — 채팅 금칙어 동작, 캐릭터 이름 필터(종류 2).
7. 로드파이트 목록 44개·미션 4개씩(`PcRoadFightLog`)과 **시작**: 자리표시 미션에는 목표 행이 없어 실제 시작이 위험하다. 거래처 NPC(1677 등)의 판매 목록.
8. 길드: 길드 경험치 증가 시 레벨업(표 30행), 레벨 상한 도달 시 절단.
9. 레벨: 캐릭터 레벨 46–50, 차량 151–200 레벨업(경험치 값 자체는 590 합성값).

## 9. 남은 것

- 590 전용 행 삭제(승인 필요), 서버 캐시와 KR 캐시를 항목 수까지 같게 하려면 필요.
- 퀘스트 정의 본문·NPC→퀘스트 ID 1,445개(기능 35), 미션 정의, `data16.b`.
- 707·708 매개변수 XML(위 8-3), 캐시 17·19(DB 아님), 상점 캐시 StockCarDef 슬롯 42→48(1차 6절).
- 레벨 경험치표의 실제 KR 값(클라이언트에 없음 → 원본 서버 DB 없이는 불명), 길드 상한·경험치.
- `GetCarSkill` KR화의 영향(0절 3), 구역(Zone) 열 3(레벨)이 GS에서 쓰이는지(KR 값 0).
- 설치는 서버 정지 상태에서 호출자 승인 후.
