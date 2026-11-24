# 627 한국판 리소스에서 확인한 580 DB 초기 데이터

추가 제공된 590 패키지에 SQL Server 백업 7개가 있다. 백업 카탈로그의 테이블·컬럼과 읽을 수 있는 프로시저를 추출했고 `GetItemList`의 실제 25개 컬럼을 아래 627 캐시 자료에 연결했다. [590 DB 백업과 새 범위](590-reference.md#590-db-백업에서-확인한-계약)

627 클라이언트에 동봉된 `DataSub`는 서버가 일부 DB 조회 결과와 XML을 가공해 보내는 캐시다. **캐시 9종을 마지막 바이트까지 해석**하고, 580 GameServer의 저장 프로시저 호출·캐시 번호·직렬화와 연결했다. 9개 평문 캐시의 SHA-256과 내보낸 CSV별 행 수를 기록했다. CSV의 헤더는 분석용 이름이다. 실제 SQL Server에 테이블을 만들거나 데이터를 적용하지 않았다. [시드 후보 파일](db-seeds) · [추출 매니페스트](db-seeds/manifest.json) · [580 저장 프로시저 집계](../580server2/catalogs/db-procedures.json) · [580 로더 REA 근거](db-seeds/re-tools-580-evidence.json)

## 초기 데이터로 쓸 수 있는 항목

| 627 캐시 | 추출 결과 | 580 연결과 적용 범위 |
| --- | --- | --- |
| `data09` | 고유 문자열 키/값 **4,939쌍**. 그중 `DB_` 접두사 **28개** | GameServer `0x0054E9F0`이 `GetStringBagList`의 `nvarchar, nvarchar`를 읽고 캐시 9를 만든다. `DB_` 키는 별도의 `InitDBMessageTable` 호출에도 사용한다. 반환 행이 0개면 로더에 `__debugbreak` 경로가 있다. [문자열 CSV](db-seeds/string-bag.csv) |
| `data18` | 차량 클래스 **10행**, 차량 타입별 표시 문자열 **223행** | `0x006C2E50`이 `GetCarClass`의 `tinyint, nvarchar`와 `GetCarDisplayName`의 `smallint, nvarchar, nvarchar`를 캐시 18에 쓴다. 두 조회 각각 결과가 0행이면 디버그 중단 분기로 들어간다. [클래스](db-seeds/car-classes.csv) · [표시명](db-seeds/car-display-names.csv) |
| `data14` | 구역 **10행**, 구역 경계 꼭짓점 **109행** | Zone 로더 `0x004B8A60`이 `GetZoneList`, `GetZonePolygonList`를 조회하고 `0x004B9960`과 `0x004BB940`에서 캐시 14로 연결한다. 109개 좌표쌍은 580이 읽는 정수형으로 표현된다. 구역 CSV의 보너스 열은 서버가 XML 설정과 합쳐 직렬화하는 값이다. `GetZoneStartPointList`의 스폰 좌표는 여기서 확인되지 않았고, `GetZoneAreaList` 대응 구간에는 0행이다. [구역](db-seeds/zone-list.csv) · [경계](db-seeds/zone-polygon.csv) |
| `data05` | 옵션 그룹 **783행**, 옵션 이름·수치 **1,523행** | `0x006C0B10`의 `GetOptionList`·`GetOptionDef`에서 캐시 5로 이어진다. 로더가 DB 옵션 이름 앞에 `op`를 붙이므로 CSV에 원래 이름 후보와 직렬화 이름을 함께 보존했다. 그룹 문자열은 첫 열이 615개 공란, 둘째 열은 전부 공란이다. 같은 그룹·옵션 이름을 가진 레코드 두 개가 있어 고유 제약을 적용하기 전에 확인해야 한다. [그룹](db-seeds/option-groups.csv) · [옵션](db-seeds/option-values.csv) |
| `data10` | 분해·재활용 관계 **6,627행** | `0x006C1A40`에서 `GetItemRecyclingList` 결과 `int, int, tinyint`를 읽고, 특정 아이템에 결과 ID 14625와 수량 3인 행을 코드로 추가한다. 627 캐시의 **6,577행**이 이 값과 같다. CSV에서 표시했으며, 해당 행의 생성 출처는 개별로 확정할 수 없다. 나머지 **50행**은 SQL 초기 데이터 후보로 우선 대조할 수 있다. [재활용 CSV](db-seeds/item-recycling.csv) |
| `data11` | 스킬 정의 **146행**, 스킬 인스턴스 **712행**, 추가 설명 **30행** | `0x00704550`의 `GetSkillList`, `GetSkillInstanceList(@SkillID)`, `GetCarSkill` 호출 뒤 캐시 11을 생성한다. 숫자·문자열·벡터를 모두 추출했다. 서버가 변환한 필드도 섞여 있어 인스턴스의 `ordinal`과 `wire_*` 열은 캐시의 표현이며 원래 SQL 컬럼이나 키를 의미하지 않는다. [스킬](db-seeds/skills.csv) · [인스턴스](db-seeds/skill-instances.csv) · [추가 설명](db-seeds/skill-extra-descriptions.csv) |
| `data13` | 이름·채팅 필터 조회 후보 **1,934행** | `0x0054EF30`은 `GetBlockKeywordList(@CountryCode, @BlockKeywordType)`를 타입 1과 2로 나눠 호출한다. 타입 1은 키워드 643행과 빈 대체 문자열 643개, 타입 2는 키워드 1,291행이다. 타입 2의 두 번째 결과 열은 클라이언트 캐시에 들어가지 않는다. [필터 CSV](db-seeds/block-keywords.csv) |
| `data03` | 강화 그룹 **157개**, 강화 결과 투영 **1,369행** | `0x006C02E0`의 `GetEnchantList @ItemID` 결과에서 캐시 3을 만든다. 그룹 ID와 뒤 8개 결과 필드는 복구했다. 호출 입력인 아이템 ID와 결과 첫 열은 이 캐시에서 확인할 수 없다. `GetEnchantList`를 채우려면 아이템과 강화 그룹을 연결해야 한다. [강화 CSV](db-seeds/enchant-projection.csv) |
| `data17` | 장비 셀 **48개**, 기본 장비 **50행** | 580은 해당 데이터를 `0x006C2950`에서 `CarDefaultEquip.xml`로 읽는다. 580 XML 60행 중 49행이 627 캐시와 같았다. 627에만 있는 한 행은 셀 14·레벨 25·아이템 9959다. 이 값은 계정별 소유 장비가 아니라 차량 기본 장비 설정이다. [장비 CSV](db-seeds/default-car-equipment.csv) · [580 설정](../580server/GS/cardefaultequip.xml) |

`data14`의 포털 트리를 82개 노드까지 복구했다. `GS`, `GS2`, `GS3`에 이미 들어 있는 `zoneagitportals.xml`과 노드 순서·태그·속성·텍스트가 일치한다. 이 포털 데이터는 배포본의 XML에서 그대로 쓸 수 있다. [복구한 포털 XML](db-seeds/zone-portals.xml) · [580 배포본](../580server/GS/zoneagitportals.xml)

## DB가 없어 남는 작업

580 GameServer는 시작 과정에서 `getGameDefDb()` 연결을 Zone·NPC 리소스 등 공용 정의 로더에 전달한다. 위 CSV로 이 계층의 일부를 채울 수 있다. 제공된 클라이언트에는 계정별 캐릭터와 차량 소유권, 인벤토리, 재화, 퀘스트 진행, 접속 이력을 복원할 자료가 확인되지 않았다. 복원한 627 문자열 인덱스 31,948개에서도 580의 OLE DB 공급자·DB 이름·대표 프로시저명·`dbo.` RPC 패턴이 확인되지 않았다. DB의 물리 테이블명, 키·제약, 프로시저 내부 SQL은 580 SQL 호출부에서 추가로 검증해야 한다.

GameServer 초기화 `0x004E7BD0`는 아래 순서로 초기화 결과를 확인한 뒤 다음 단계로 넘어간다. 초기 DB 실험은 로그인 프로시저에 도달하기 전에 이 정의 조회부터 통과해야 한다. 아래 표는 기동 루틴에서 직접 추적한 앞부분이다. 이후 빙고·미션·퀘스트·스킬·상품 로더도 이어진다. [GameServer 의사코드](../580server2/evidence/GameServer/pseudocode.ndjson.gz)

| 기동 순서 | 확인한 580 조회 | 현재 CSV 범위 |
| --- | --- | --- |
| 1. FieldManager | `GetRegionList`, `GetAreaList` | 구역 1,081행의 반환 7열과 지역 25행의 반환 1–3열을 CSV로 추출. 지역 반환 4–9열 값은 미확인. [반환 열과 CSV](static-audit/field-db-projection/manifest.json) |
| 2. UserInfoManager | `GetUserLevelTable`, `GetCarLevelTable`, `GetLegendCarLevelTable`, `GetCountryRelease`, `GetMissionRewardTable` | 계약 확인. 해당 조회의 초기 데이터 미확정 |
| 3. ZoneManager | `GetZoneList`, `GetZoneAreaList`, `GetZonePolygonList`, `GetZoneStartPointList` | 구역 10행과 경계 109행 복구. 토너먼트 시작점의 반환 계약과 소비 경로를 확인했고 원본 행 값은 미확인 |
| 4. NpcResManager·DestManager | `GetNpcResList`, `GetRegenPosList`, `GetDestList`, `GetDestShapeList`, `GetDestGroupList`, `GetDestAreaList` | 계약 확인. NPC 재생성 위치와 목적지의 초기 데이터 미확정 |
| 5. ItemManager | 공용 `GetCarList()`, `GetItemList`, `GetItemLimitLevel`, `GetItemReleaseList` | 627 아이템 정의 15,015개를 25열 순번으로 투영. 24열의 사용 위치를 확인했고 18열의 값과 출시 행은 미확인 |

| 목표 | 서버에서 요구하는 데이터와 프로시저 |
| --- | --- |
| 서버 기동 | GameServer의 문자열·차량·아이템·NPC·필드 정의와 각 반환 계약이 필요하다. CenterServer의 `GetContentRelease`는 성공한 0행을 허용하는 설정 갱신 경로다. 627 클라이언트 기능 플래그에서 원본 서버 릴리스 행을 확정할 수 없다. |
| 로그인 | 새 계정 ID 및 연결 상태를 저장할 계층. `AddAccount`, `Login`과 계정 조회 경계를 구현해야 한다. 580과 627 한국판 로그인 메시지의 본문 차이도 따로 해결해야 한다. |
| 캐릭터 선택 | `GetCharacterList(@AccountID)`, `GetCharacterStateRename`, `EnterGame`의 입력과 출력이 일관돼야 한다. 580이 `EnterGame`에서 요구하는 대표 값은 캐릭터 이름, 차고·길드·마지막 사용 차량 ID, 접속 로그 키다. |
| 필드 입장 | 공용 `GetCarList()`와 보유 차량용 `GetCarList(@CharacterID)`는 반환 형태가 다르다. 일반 캐릭터 위치는 `AddCharacter`, `GetCharacterInfo`, `SetCharacterStartPos`의 FieldCode와 XYZ로 유지된다. 토너먼트 시작점은 별도 `GetZoneStartPointList`에서 읽는다. |

후속 정적 분석에서 추가 캐시 10종을 JSON으로 내보냈다. `data04` 아이템 ID를 세트·재활용 참조와 대조했고 상품 구성과 아이템 변환의 미대응 값을 저장했다. `GetItemList` 25열 매핑에는 하위 클래스, 원본 행 오프셋, 양쪽 직렬화 주소가 있다. 580이 처리하지 않는 627 아이템 167행도 표시했다. `GetItemLimitLevel` 네 값은 별도 CSV에 보존했다. [25열 매핑](static-audit/item-db-projection/manifest.json) · [아이템 참조 대조](static-audit/item-id-reference-checks.json) · [기존 580 DB 계약](../580server2/Database.md)

580의 신규 캐릭터 등록 인자에서 TownCode 4097, FieldCode 32896, XYZ `(0, 0, 30)`을 확인했다. 627은 캐릭터 정보를 받을 때 조건에 따라 위치를 다시 설정한다. 두 분기에서 필드 코드와 좌표 상수를 확인했다. `GetZoneStartPointList`는 구역 토너먼트 위치 통지의 원본이며, 캐시 14의 구역 경계와 포털은 별도 데이터다. [초기 좌표와 토너먼트 근거](Static-audit.md#구역-시작점과-캐릭터-초기-위치)

627 전용 기능을 기준으로 580의 기존 미션·퀘스트 보상, 랜덤 캡슐, 차량 강화, 레이스 결과 호출을 대조했다. 자동 완료 포인트, 보너스 포인트, 솔로 플레이 교환 상태, 매치 환불의 627 원본 저장 계약은 확인되지 않았다. [전용 기능별 DB 근거](KR-only-workflows.md) · [비교 대상 580 프로시저와 인자](static-audit/627-only-workflows/580-db-related.json)

레벨·미션 보상 행의 정렬 조건, 지역 반환 8·9열의 채널 선택 소비 위치, NPC 재생성과 목적지의 좌표 처리, `GetContentRelease`의 키·값 소비까지 추가로 확인했다. `data17` 50행도 `data04`와 대조해 셀별 타입을 기록했다. [기동 로더 검증과 남은 시드](Implementation-readiness.md#580-기동에-쓰는-db-반환-계약) · [48개 셀 대조](static-audit/implementation-readiness/starter-slots.csv)

`data16`에서 `GetQuestNPCJobList`의 4열 115행과 `GetQuestNPCSlotList`의 2열 1,504행을 추출했다. 퀘스트 NPC 99행의 일부 열과 재생성 위치 투영, `data20`의 라이벌 NPC 4행도 저장했다. [퀘스트 NPC·라이벌 DB 시드](Implementation-readiness.md#퀘스트-npc라이벌-db-시드)
