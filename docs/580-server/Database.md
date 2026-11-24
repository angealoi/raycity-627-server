# 호환 SQL Server 명세

## 연결과 DB 역할

CenterServer `0x00478740`이 `CLSIDFromProgID(L"SQLOLEDB")`를 호출한다. `0x00424900`이 `ip`, `dbName`, `account`, `password` 속성을 읽고, `0x00445E60`이 `slaveNote` 아래 DB 설정과 샤드 목록을 파싱한다. 실행기 `0x004772C0`은 프로시저 이름을 바탕으로 `dbo.` 및 `{rpc ...}` 명령을 구성한다. GameServer의 대응 실행기는 `0x00764300`이다.

| XML 항목 | DB 설정값 | 확인된 용도 범위 |
| --- | --- | --- |
| `globalDb` | `GlobalAccount` | 전역 연결 |
| `gameDefDb` | `GameDefinition` | 공용 게임 정의 연결 |
| `gameStatDb` | `GameStat` | 통계 연결 |
| `gameReportDb` | `GameReport` | 집계·리포트 연결 |
| `couponDb` | `GameCoupon` | 쿠폰 설정 |
| `eventDb` | `GameEvent` | 이벤트 연결 |
| `ICafeIPListDb` | `GlobalAccount` | IP 목록이 공유하는 연결 |
| `gameDbList/gameDb` | `GameDB00`–`GameDB03` | `idx`로 설정된 게임 샤드 |
| `gameDbList/logDb` | `GameLog00`–`GameLog03` | `idx`로 설정된 로그 샤드 |

15개 설정 항목에 고유 DB 이름이 14개 있다. 각 프로시저가 어느 연결 핸들을 쓰는지까지 일괄 확정한 상태는 아니다. [프로시저 JSON](catalogs/db-procedures.json)의 `caller_vas`에서 연결 핸들을 역추적할 수 있다.

## 프로시저 계약

래퍼 생성자의 실제 문자열과 `DbIntIn`, `DbTinyintOut`, `DbNvarcharOut` 등의 형식을 연결했다. `parameters` 배열은 발견한 생성 순서이며 `result_shapes`는 결과 행 클래스에 설정된 컬럼 타입이다. 컬럼 위치와 타입은 모델링에 쓸 수 있지만, 원본 컬럼명이나 SQL `NULL` 허용 여부는 바이너리 증거가 있는 경우에만 확정할 수 있다. `width_argument`는 바인더에 숫자가 전달된 경우에만 기록한다. 예를 들어 `NvarcharOut(40)`은 버퍼 규격이다. 값이 빈 칸인 `NvarcharIn`은 길이가 확인되지 않았다.

| 단계 | 프로시저 | 확인한 계약 | 서비스·함수 VA |
| --- | --- | --- | --- |
| 콘텐츠 로딩 | `GetContentRelease` | `@CountryCode` nvarchar 입력, 결과 행 `nvarchar, nvarchar, nvarchar` | CS 래퍼 `0x0044A000`, 호출 `0x00449AE0` |
| IP 목록 | `GetIPList` | 명시 인자 없음, 결과 행 `varchar, smallint` | CS 래퍼 `0x0043AFF0`, 호출 `0x0043AC80` |
| 캐릭터 이름 조회 | `GetCharacterID2CharacterName` | `@CharacterID` int 입력, `@CharacterName` nvarchar(40) 출력 | CS `0x0043FE50`, GS `0x005C3D60` 등 |
| 계정 생성 경로 | `AddAccount` | `@UserID` nvarchar 입력, `@AccountID` int와 `@Result` tinyint 출력 | GS 래퍼 `0x005BB770`, 호출 `0x005557D0` |
| 로그인 | `Login` | `@AccountID` int, `@ClientIPPrv`·`@ClientIPPub`·`@PCBangID` nvarchar, `@CurConnServerID` tinyint 입력 | GS 래퍼 `0x005BB820`, 호출 `0x005566A0` |
| 캐릭터 목록 | `GetCharacterList` | `@AccountID` int 입력, 결과 행 `int, nvarchar, smalldatetime` | GS 래퍼 `0x005C1A60`, 호출 `0x00567720` |
| 이름 상태 확인 | `GetCharacterStateRename` | `@CharacterID` int 입력, `@CharacterState` tinyint 출력 | GS 래퍼 `0x005BEC20`, 선택 핸들러 `0x0055A450` |
| 캐릭터 접속 | `EnterGame` | 아래 입출력 참조 | GS 래퍼 `0x005BECB0`, 선택 핸들러 `0x0055A450` |
| 구역 정의 | `GetZoneList`, `GetZoneAreaList`, `GetZonePolygonList`, `GetZoneStartPointList` | 명시 인자 없음. 결과 행 타입은 아래 표에 정리 | GS `0x004BAC50`, `0x004BADC0`, `0x004BAF10`, `0x004BB0A0`; 호출 `0x004B8A60` |

`EnterGame`은 아래 순서의 명시 인자를 등록한다. `Login`과 `EnterGame`에서 `@CurConnServerID`의 바인딩 크기가 다르다.

- 입력 `@AccountID` int, `@CharacterID` int, `@CurConnServerID` int, `@ClientIPPrv` nvarchar, `@ClientIPPub` nvarchar
- 출력 `@CharacterName` nvarchar(40), `@GarageIDX` int, `@GuildIDX` int, `@LastUseCarIDX` int, `@RelaxTime` int, `@GameTipLevel` tinyint, `@LastTutorialID` tinyint, `@InventoryErrorState` tinyint, `@ConnLogKey` bigint

### 구역 정의 결과 행

| 구역 프로시저 | 결과 행 타입 |
| --- | --- |
| `GetZoneList` | tinyint, nvarchar, smallint |
| `GetZoneAreaList` | tinyint, int, int |
| `GetZonePolygonList` | tinyint, smallint, int, int |
| `GetZoneStartPointList` | tinyint, int, int |

`GetZoneStartPointList`의 결과는 구역별 정수 좌표 두 개다. GameServer `0x004B8A60`에서 로드하고 `0x004BA170`에서 좌표를 선택해 `0x00710F70`의 `PcZoneTournamentInitialPos`에 연결한다. 일반 캐릭터 저장 위치는 `GetCharacterInfo`, `AddCharacter`, `SetCharacterStartPos`에 있다. [시작점과 캐릭터 위치](../627-original-analysis/Static-audit.md#구역-시작점과-캐릭터-초기-위치)

`GetItemList`는 GameServer와 AuctionAgent에서 같은 25열을 바인딩한다. 24열의 사용 위치, 18열의 미확인 소비, 한국판 `data04`로의 매핑을 후속 보고서에 정리했다. [반환 25열과 데이터 대조](../627-original-analysis/Static-audit.md#getitemlist-반환-25열과-data04)

## 테이블 근거와 복원 범위

직접 SQL에서 테이블명까지 확인된 것은 `CharacterState`다. GameServer `0x0058E2A0`의 세 `UPDATE` 리터럴이 `CharacterID`로 행을 찾고 `LegendAcquirePoint`, `ImprovePoint`, `AcquirePoint` 값에 정수를 더한다. SQL 텍스트는 해당 컬럼이 연산에 사용된다는 근거다. 물리 타입, 기본값, 키 제약은 추가 자료가 필요하다. [SQL 리터럴](catalogs/sql-literals.json)

대부분의 접근은 저장 프로시저 RPC다. 위 결과로 해당 프로시저의 입출력 경계와 결과 행을 재구성할 수 있다. 프로시저가 DB 내부에서 조인하는 테이블·트리거·인덱스, 지급 규칙과 원래 초기 데이터는 백업이나 프로시저 정의가 있어야 확인할 수 있다. 따라서 기존 플레이어 데이터를 복구하려면 원본 데이터가 필요하며, 새 호환 DB는 프로시저별 계약과 따로 준비한 시드 데이터를 조합해야 한다. 이번 작업은 DB 서버 실행이나 DDL 적용을 포함하지 않았다.

627 한국판 배포 캐시 9종에서 공용 정의 DB의 시드 후보를 추출했다. 구역·경계, 문자열, 차량 분류와 표시명, 스킬, 옵션 등은 580 GameServer의 캐시 생성 경로와 연결된다. 580이 자동으로 만드는 재활용 행과 627 캐시에 포함되지 않는 스폰 좌표를 함께 표시했다. [627 캐시와 580 프로시저 대조](../627-original-analysis/Database-seeds.md) · [CSV 매니페스트](../627-original-analysis/db-seeds/manifest.json)

## `sha1.dll`과 GameServer

`sha1.dll`은 x86 CLR 혼합 모듈이며 export는 `PwdEncript` `0x10001110`, `PwdEncriptRelease` `0x10001130` 두 개다. 두 export 모두 간접 `jmp` thunk다. GameServer `0x006270B0`에서 `LoadLibraryW`·`GetProcAddress`로 두 export를 가져와 호출하는 코드를 확인했다. 이 근거는 GameServer에서의 사용을 보여 준다. 어떤 기능이 이 호출을 쓰는지와 로그인 경로에서 실제로 실행되는지는 추가 확인이 필요하다.

관리 코드의 데이터 흐름은 ASCII 입력에 MD5 소문자 hex를 만들고, 그 문자열의 ASCII 바이트를 SHA-1으로 해시해 Base64로 변환한 뒤 `+`를 `*`로 바꾸고 다시 MD5 소문자 hex로 만드는 순서다. 결과는 종료 문자를 포함하는 UTF-16 버퍼다. `PwdEncriptRelease`의 IL에는 인자 포인터가 0이 아닐 때 삭제 코드를 건너뛰는 분기가 있다. 실제 호출에서의 메모리 관리는 실행 검증 대상이다. [CLR IL](evidence/sha1/managed.il.txt) · [C# 의사코드](evidence/sha1/managed.cs.txt)
