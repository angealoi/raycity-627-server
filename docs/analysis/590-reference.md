# 590 패키지를 반영한 627 호환성 분석 범위

비교 대상은 제공된 `590/590SERVER`, `590/Database`, `590/Raycity`, `590/client`와 기존 580 서버 및 한국판 627 클라이언트다. 원본 파일의 해시, PE 바이트, `re_tools` 디컴파일, SQL 백업의 페이지, 배포 캐시를 대조했다. [590 패키지 설명](../590/README.md) · [분석 집계](static-audit/590-reference/manifest.json) · [re_tools 근거](static-audit/re-tools-590-comparison.json)

배포 README가 소개한 개별 기능은 바이너리 사용처, 590 SQL 본문, 한국판 시작 플래그와 캐시까지 별도로 대조했다. [590 README 기능별 호환성](590-feature-compatibility.md)

## 590 서버 계보

| 모듈 | 580 대비 결과 |
| --- | --- |
| `GameServer.exe`, `CenterServer.exe`, `AuctionAgent.exe`, `MessengerAgent.exe`, `sha1.dll` | SHA-256이 각각 일치한다. |
| `ChatAgent.exe` | 네 바이트가 PE `SizeOfCode`, `CheckSum`에 있다. 매핑된 섹션의 바이트는 일치한다. |
| `TrafficAgent.exe` | 세 바이트가 같은 PE 필드에 있다. 매핑된 섹션의 바이트는 일치한다. |
| `RaceAgent.exe` | 차이 여섯 바이트 중 네 바이트는 같은 PE 필드, 두 바이트는 `.text`에 있다. `0x00551930`의 파일 쓰기 함수에서 580의 디버그 중단 두 곳이 590에서 사라진다. `re_tools`로 양쪽 함수를 별도로 디컴파일했다. |

590에 동봉된 GameServer의 로그인 요청 읽기 `0x0041D250`, 로그인 응답 쓰기 `0x0041E1E0`, 신규 캐릭터 요청 읽기 `0x0041F160`도 재확인했다. 바이너리가 같은 만큼 한국판 627의 로그인 추가 필드와 48개 장비 슬롯 차이에 대응하는 새 서버 코드는 이 패키지에서 확인되지 않았다. [전 파일 바이트 차이](static-audit/590-reference/server-binary-deltas.json) · [580·627 패킷 비교](Protocol.md)

같은 모듈의 같은 상대 경로에 있는 XML·0m·BIN 84쌍 중 61쌍은 바이트가 같고 23쌍이 달랐다. 590에는 모듈별 `config.xml`, Center의 `info_server.xml`, SEA 레이스 설정 등 추가 파일이 있다. 차이가 난 설정에는 Center 일정·이벤트, GS 기본 장비·강화·포털, Race 채널·트랙, Traffic 설정이 포함된다. 같은 EXE에서 결과가 달라질 수 있는 입력이다. [서버 리소스 대조](static-audit/590-reference/server-resource-diff.csv)

## 590 DB 백업에서 확인한 계약

`GameDefinition`, `GameDB00`, `GlobalAccount`, `GameCoupon`, `GameEvent`, `GameReport`, `GameStat`의 `.bak` 7개가 있다. SQL 엔진을 실행하거나 백업을 복원하지 않고, 슬롯 디렉터리를 확인한 8 KiB 페이지에서 `dbo` 카탈로그 레코드를 추출했다. 지원하는 레코드 형식에서 **프로시저 250개, 테이블 115개, 컬럼 709개, 선별 프로시저 정의 17개**를 읽었다. 580 카탈로그의 고유 프로시저 488개 중 **213개**가 실제 프로시저 레코드와 연결됐고, 기존 GS 기동 호출 그래프의 81개 중 **73개**가 여기에 포함된다. 이 수치는 백업 전체 개체 수나 실제 기동에 필수인 호출 수를 의미하지 않는다. [카탈로그 집계](static-audit/590-reference/backup-page-catalog.json) · [개체 목록](static-audit/590-reference/backup-dbo-objects.csv) · [컬럼 목록](static-audit/590-reference/backup-table-columns.csv)

| 확인한 조회 | 590 백업에서 확인한 내용 |
| --- | --- |
| `GetItemList` | 정의가 `RC_GetItemList`에서 `SELECT *`를 수행한다. 25개 물리 컬럼을 확보했다. 18번은 `EnduranceDecRate`이고, `id`·`EquipID`는 590 테이블의 `bigint`, 580 바인딩은 각각 `Int`·`Smallint`다. 590 저장 타입과 580 반환 바인딩, 627 캐시 소비를 같은 순번으로 묶었다. [25열 대조](static-audit/590-reference/GetItemList-590-580-627.csv) |
| `GetRegionList` | `RC_RegionTable`에서 `RegionCode`, `RegionType`, `RegionName`, `minX`, `MaxX`, `minY`, `MaxY`, `smallint1`, `smallint2` 순서로 조회한다. 580 소비 코드에서 8·9열은 채널 선택에 사용된다. |
| `GetUserLevelTable`, `GetCarLevelTable`, `GetLegendCarLevelTable` | `RC_UserLevel`과 `RC_CarLevelTable`에서 레벨·경험치를 읽는다. 차량과 레전드 차량 조회가 둘 다 `RC_CarLevelTable`에 첫 반환 값 `0`을 붙인다. |
| `GetRegenPosList`, `GetZoneStartPointList`, `GetAreaList` | 각각 `RC_GetRegenPosList`, `ZoneStartPointList`, `RC_GetAreaList`에 대한 `SELECT *`를 확보했다. 일부 테이블 컬럼은 카탈로그 페이지에서 읽힌 순번만 확인됐다. |
| `GetCountryRelease` | 백업에 있는 정의는 최대 레벨 `45`, 최대 차량 레벨 `200`, 길드 수 관련 출력값 두 개 `0`을 설정한다. 590 SQL 선언은 `int output`이고 580 바인딩에는 `TinyintOut`으로 표시된다. |
| `AddMission` | `GameDB00`의 해당 개체 ID에 연결된 인라인 본문은 상수 다섯 개를 반환한다. 백업에 복원용 구현이 포함된 사례다. 627 미션 처리 규칙을 이 본문에서 확정할 수 없다. |

`GameDefinition`의 대상 테이블 8개를 내부 행 집합과 할당 레코드까지 연결했다. 백업 메타데이터의 행 개수는 `RC_GetItemList` 13,884, `RC_RegionTable` 24, `RC_GetRegenPosList` 68, `RC_NpcResList` 179다. 이 메타데이터 값과 실제 검출 슬롯 수를 CSV에 각각 기록했다. 고정 레코드 형식이 맞는 `RC_UserLevel` 48행과 `ZoneStartPointList` 9행을 별도로 추출했다. 확인한 시작점 9행에서는 뒤쪽 정수 컬럼 두 개가 SQL `NULL`이다. 누락 슬롯은 추정값으로 채우지 않았다. [정의 본문과 오프셋](static-audit/590-reference/backup-sql-definitions.json) · [행 집합 근거](static-audit/590-reference/startup-rowsets.csv) · [유저 레벨 행](static-audit/590-reference/590-RC_UserLevel.csv) · [구역 시작점 행](static-audit/590-reference/590-ZoneStartPointList.csv)

## 590과 627 클라이언트 자료 대조

동봉 `590/Raycity/Raycity.exe`는 `590_Raycity_sg.exe`와 해시가 같다. 동봉된 `627_Raycity_kr.exe`도 이미 분석한 한국판 원본과 해시가 같아 분석을 재사용할 수 있다. `DataSub`의 공통 파일 20개는 모두 바이트가 달랐다. 후속 분석에서 `53 02`를 압축 없이 마스킹한 형식으로 디코딩해 20개 모두 체크섬을 확인했다. 590 `data08`은 차량 변형당 42슬롯으로 읽으면 끝까지 파싱된다. `data12`와 `data21`은 각각 0행이다. [기존 캐시별 비교](static-audit/590-reference/datasub-comparison.json) · [후속 캐시 대조 및 접속 검증](../runtime-627-headless-20261123-112708/stock-e2e-live/RESULT.md)

`data04`를 양쪽 모두 끝까지 파싱했다. 아이템은 590 **13,843개**, 627 **15,015개**이며 **13,777개 ID**가 겹친다. 627에만 있는 ID는 **1,238개**, 공통 ID 중 타입 수치가 다른 것은 **189개**다. 공통 ID 중 파싱한 레코드 전체가 같은 것은 3,402개다. `data17`도 590의 **42셀·60행**과 627의 **48셀·50행**으로 달랐다. 이 차이 때문에 590 DB와 배포 캐시를 그대로 627 데이터로 간주할 수 없다. [비교 집계](static-audit/590-reference/manifest.json)

## 다시 잡은 분석 범위

| 순서 | 현재 자료로 다음에 확인할 범위 | 완료 판단 기준 |
| --- | --- | --- |
| 1. DB 기준과 시드 | 590 백업의 복원 가능한 정의와 데이터를 우선 사용한다. 기동 호출 그래프의 81개 중 확인된 73개도 반환 순서·타입·실제 행·상수 구현 여부를 대조한다. 미확인 8개는 다른 백업 페이지와 580 래퍼를 함께 확인한다. 계정·캐릭터 저장 프로시저는 별도 경로로 추적한다. | 첫 기동과 로그인에 필요한 호출마다 확인한 DB, 정의 또는 추출 경계, 타입·출력값, 시드 출처가 기록됐다. |
| 2. 배포 차이 | 590 쪽 서버 7종을 다시 전수 디컴파일하는 작업은 종료한다. PE 비교 결과, Race 파일 쓰기 두 변경점, 공통 경로에서 달라진 리소스 23쌍과 590에만 있는 입력을 기준으로 설정 소비를 추적한다. | 627 시작에 영향이 있는 설정의 로더, 적용 조건과 입력 출처를 확인했다. |
| 3. 627 세션과 패킷 | 동일한 580·590 GameServer를 서버 쪽 기준으로 삼아 첫 접속, 로그인, 캐릭터 선택, 캐시 갱신, 필드 입장, 에이전트 재연결을 대조한다. 기존 237건 미판정은 방향과 실제 사용 근거를 확인하면서 진행한다. 590 클라이언트는 627 차이가 지역 차이인지 버전 변화인지 확인하는 데 필요한 구간만 비교한다. | 실제 송수신 경로별로 일치, 변경 필요, 현재 자료로 판정 불가 중 하나가 근거 주소와 함께 남았다. |
| 4. 콘텐츠와 가변 상태 | `data04`·`data17`·지역·도로·Lua의 차이가 적용되는 곳과, 627 전용 57개가 요구하는 상태를 추적한다. 590 DB 상수 구현과 627 클라이언트가 요구하는 상태를 구분한다. | 영향을 받는 기능마다 입력·상태 전이·저장과 응답을 연결했다. |

590 백업으로 **빈 DB부터 설계하는 범위가 줄었다.** 현재 환경에서 SQL Server 엔진은 발견되지 않았으므로 이 결과는 페이지에서 읽은 데이터다. 두 개의 레코드 형식 이외의 행을 전부 추출하거나 프로시저를 실제로 호출한 결과는 없다. 원본 627 서버의 저장 규칙과 실행 결과도 미확인이다.
