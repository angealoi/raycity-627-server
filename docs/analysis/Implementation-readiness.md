# 580에서 한국판 627로 전환하기 위한 정적 분석

확인한 대상은 원본 한국판 627에서 복원한 분석용 PE와 580 CenterServer, GameServer, RaceAgent, AuctionAgent다. `re_tools`의 IDA/Hex-Rays 디컴파일과 데이터 xref를 기존 전체 의사코드, PE 리터럴, 배포 XML 및 `DataSub`와 대조했다. 이 문서에서 `+N`은 패킷 객체 메모리 오프셋이다. 전송 필드 순서와 길이는 읽기·쓰기 함수에서 따로 확인했다. [re_tools 증거](static-audit/re-tools-implementation-readiness.json) · [기존 전체 정적 분석](Static-audit.md)

## 로그인과 시간대 동기화

후속 분석에서 채널 아이콘과 필드 환경이 같은 게임 시간대를 쓰는 경로를 확인했다. [시간대 코드와 지역별 동작](Game-time.md)

| 패킷 객체 필드 | 정적 분석에서 확인한 출처와 소비 경로 |
| --- | --- |
| `PqUserLogin +40` | 빌더 `0x00D09564`가 전역 `0x0118E8A8`에서 복사하는 바이트 문자열. IDA 데이터 xref `0x00D098CD`. |
| `PqUserLogin +44` | 같은 빌더가 전역 `0x0118E8AC`에서 복사하는 바이트 문자열. IDA 데이터 xref `0x00D09933`. |
| `PqUserLogin +92` | 같은 빌더가 전역 `0x0118E89C`에서 복사하는 UTF-16 문자열. IDA 데이터 xref `0x00D09923`. `+96`에 있는 공통 문자열보다 먼저 전송한다. |
| `PrUserLogin +74` | 627 성공 응답의 추가 `u8`. `0x00D0AA74 → 0x00D0A33E`에서 성공을 처리하고 `0x0059EB9C`에서 `timeChange` 설정을 조회한다. 설정 조건과 `1..4` 범위를 통과하면 현재 값을 `0x01190F60`에 저장하고 `0x00607073`으로 환경을 갱신한다. |
| `PcUpdateTimeChange +20` | 627 전용 후속 통지. 콜백 `0x00573AB4`가 현재와 다른 `1..4` 값에서 같은 환경과 전역을 갱신한다. `1 day`, `2 sunset`, `3 night_kr`, `4 sunrise`는 복원 PE의 UTF-16 리터럴과 분기를 대조했다. |

세 요청 문자열의 전역은 복원 PE `.data`의 파일에 없는 가상 영역에 있다. `re_tools`는 각 전역에서 요청 빌더의 참조 한 곳을 찾았고 실행 섹션의 절대 피연산자 검색도 같은 위치를 가리켰다. 전역에 값을 공급하는 경로와 각 문자열의 의미, 실제 접속에서의 값은 확인되지 않았다. 문자열이 비어도 전송에는 32비트 길이 필드 세 개가 들어간다. 로그인 성공을 받은 한국판 상태 `259`는 `260`인 `kPcGetCharacterListWait`로 이동한다. 실패 경로는 결과 뒤 `u32`를 소비한다. 원본 627 서버의 시간대 결정 규칙과 갱신 주기는 확인되지 않았다. [로그인 본문 비교](Protocol.md#로그인)

## 신규 캐릭터와 기본 차량

### 첫 차량 선택 정보

580 CenterServer `0x00445E60`은 `Setting.xml`을 읽고 설정 전송 경로 `0x0042EF60`에서 `PcUpdateSetting`을 만든다. 580 GS `0x00521460`은 수신 설정에서 `FirstCar`를 꺼낸다. `0x00507AA0 → 0x00736C10`에서 XML 텍스트를 만들고 GS 로그인 처리 경로 `0x005566A0`에서 `PcFirstCarInfo`에 넣는다. `PcFirstCarInfo`의 580 쓰기 `0x00407370`과 627 읽기 `0x00426A03`은 텍스트를 `u32` UTF-16 코드 유닛 수와 그 뒤의 문자열로 처리한다. [580 배포 설정](../580server/CS/setting.xml) · [580 XML 추출과 항목 대조](static-audit/implementation-readiness/580-first-car-settings.json)

627의 `0x00D0A531 → 0x004F9031 → 0x00D64693`은 이 문자열을 XML로 읽고 차량 ID별 정보를 재구성한다. `0x0071852A → 0x004F8FC4`에서 장식 화면이 같은 ID 맵을 조회한다. 배포된 580 XML의 차량 4종은 `803 Thousand`, `1010 QQi`, `1011 BNV3i`, `1009 iSpa`다. 선택 항목 202행 중 `exteriorItem`, `lamp`, `glass`, `plate`, `wheel`, `decal`에 있는 170행의 `id`가 모두 627 `data04`에 있다. `paint`와 `exteriorSet`은 별도 항목으로 유지했다. 627 파서에는 `exteriorSet`, `paint`, `lamp`, `glass`, `plate`, `wheel`, `decal`, `randomSet` 분기가 있으며 기존 XML의 `exteriorItem`을 직접 이름으로 받는 분기는 관찰되지 않았다. 따라서 ID의 존재 여부와 장식 화면에 실제로 표시되는 조건은 각각 확인해야 한다. [캐시 4 매핑](Static-audit.md#getitemlist-반환-25열과-data04)

### 48개 장비 슬롯

627 장식 화면 `0x007201E1`은 선택 중인 장비 배열을 `0x00D0C068`에 전달한다. 요청 빌더가 객체 `+44`에서 시작해 48개 `u32`를 복사하고 쓰기 함수 `0x004446DE`가 192바이트를 보낸다. 580 읽기 함수 `0x0041F160`의 대응 구간은 42개, 168바이트다. 627 이름 조회 `0x004891F7`과 580 `0x00480970`의 명시 항목을 전부 대조했다.

| 셀 | 확인 결과 |
| --- | --- |
| `0–41` | 양쪽의 이름과 인덱스가 모두 일치한다. |
| `42–45` | 627에서 차례로 `underneon`, `Emblem`, `glass2`, `driver`. |
| `46–47` | 627 요청에는 들어가지만 이름 조회 함수에 명시 리터럴이 없다. 정적 증거로 슬롯 용도를 특정하지 못했다. |

627의 별도 `Equip` 파서 `0x004BCAC7`도 이름을 조회하고 인덱스가 48 미만인 항목에 ID와 옵션을 반영한다. `data17`은 48개 셀 중 11, 14, 15, 16번에 50개 기본 장비 행을 담고 있다. `data04`의 대응 타입은 각각 117, 121, 122, 123이다. 이 자료로 장식 화면의 모든 선택 값이나 46·47번의 용도를 결정할 수는 없다. [48개 셀 CSV](static-audit/implementation-readiness/starter-slots.csv) · [구조화한 슬롯 근거](static-audit/implementation-readiness/starter-slots.json)

580 신규 캐릭터 처리기 `0x00558480`은 24–26번을 도색 값으로 읽어 `AddCharacter` 경로 `0x005BBBB0`에 전달한다. 나머지는 캐릭터 생성 뒤 0–41번을 순회하며, 24–26번을 제외하고 차량·아이템에 대응하는 슬롯을 조회한 후 슬롯 처리 함수에 넘긴다. 627의 48개 값을 그대로 SQL 파라미터 48개에 대응시키는 근거는 없다. [초기 위치 및 캐릭터 생성 DB](Static-audit.md#구역-시작점과-캐릭터-초기-위치)

## 580 기동에 쓰는 DB 반환 계약

반환 열은 SQL 결과의 1부터 시작하는 순번이다. 반환 형식과 데이터 제약은 구별해서 기록했다. 성공·빈 행·데이터 오류는 각 로더에서 처리하는 결과다. 전체 7개 프로세스의 기동을 재현하기 위한 완전한 시드 집합은 아직 확인되지 않았다. [전체 저장 프로시저 카탈로그](../580server2/catalogs/db-procedures.csv) · [단계별 DB 호출 그래프](static-audit/startup-and-session-db-paths.json)

| 조회 | 580이 실제로 검사하거나 소비하는 값 | 주요 함수 |
| --- | --- | --- |
| Center `GetContentRelease` | `@CountryCode` 입력과 UTF-16 문자열 열 3개. 1열을 기능 설정 키, 2열을 값으로 넣고 3열은 복사 이후 해당 맵에서 소비되지 않는다. 쿼리 성공 시 0행도 이 갱신 함수에서 성공이다. 기존 맵과 달라지면 `PcUpdateContentsSetting`을 보내는 경로가 있다. 호출 경로 중 하나는 주기 갱신이다. | `0x00449AE0`, `0x0044CB90`, `0x0044DE30`, `0x0044B6D0` |
| GS `GetCountryRelease` | `@CountryCode`를 전달하고 `@MaxLevel`, `@MaxCarLevel`, `@InitGuildCount`, `@MaxGuildCount`의 `TinyintOut` 네 개를 사용한다. 호출 실패 시 초기화가 성공을 반환하지 않는다. | `0x0050E740`, `0x0050FEC0` |
| GS `GetUserLevelTable`, `GetMissionRewardTable` | 1열이 1부터 행마다 연속 증가해야 한다. 순서가 어긋나면 초기화가 0을 반환한다. 각각 2열 `Int`, 2–5열 `Smallint` 수치를 적재한다. | `0x0050E740`, `0x0050F890`, `0x0050FC70` |
| GS `GetCarLevelTable`, `GetLegendCarLevelTable` | 1열 `Smallint`를 그룹 키로 쓰고 3열 `Int`를 그룹에 넣는다. 2열 `Smallint` 레벨의 연속 증가와 1로 재시작하는 경우를 허용한다. 다른 순서면 초기화가 0을 반환한다. | `0x0050E740`, `0x00510280`, `0x00510330` |
| GS `GetRegionList` | `data06`에서 확인한 1–3열 25행 외에 4–7열을 지역 객체에 보존한다. 8열은 채널 인덱스 범위 판단과 `PrEnterField`의 두 번째 `u32`에 쓰인다. 9열은 채널 부하와 비교해 그 미만인 첫 후보를 고르고, 없으면 최소 부하를 택하는 데 쓰인다. 원본 4–9열 값은 미확인이다. | `0x00690A40`, `0x00564E70`, `0x00692500`, `0x006922E0` |
| GS `GetAreaList` | 일곱 열을 사용하는 580 로더에 627 `data06`의 1,081행을 대조했다. 좌표/회전의 저장 형식과 체크는 기존 투영 자료에 있다. | `0x00690A40`, `0x00691E20` |
| GS `GetNpcResList` | `Int` ID, `Nvarchar`, `Tinyint` 두 개. ID가 0이거나 중복이면 디버그 중단 분기로 들어간다. | `0x00496A00`, `0x00497470` |
| GS `GetRegenPosList` | `Bigint,Smallint,Int,Int,Nvarchar,Nvarchar`. 0행과 1열의 하위 32비트가 0인 경우에 디버그 중단 분기가 있다. 580은 지역 코드로 `(c3−872) OR ((c4−872) << 8) OR (c2 << 16)`을 만들고 5·6열을 각각 3개의 `float`로 파싱한다. | `0x00496A00`, `0x00497640`, `0x007464E0` |
| GS `GetDestList` | `@AdultLevel` 입력. 빈 결과에 디버그 중단 분기가 있다. 580은 1열 ID가 0이거나 중복이면 초기화에서 거절한다. 8·9열은 같은 3성분 파서로 해석한다. 뒤이어 구역·그룹·모양 목록을 별도로 조회한다. | `0x00471E40`, `0x00473F70`, `0x00474390`, `0x004744D0`, `0x00474640` |
| GS `GetItemList`, `GetItemReleaseList` | `GetItemList` 실패 시 초기화가 0을 반환하고 0행에는 디버그 중단 분기가 있다. `GetItemReleaseList`는 아이템 정의 적재 이후에 조회한다. 627에서 옮길 수 있는 정의·반환 열은 캐시 4 투영에 있고 원본 출시 목록은 미확인이다. | `0x006BF020`, `0x004D3E40`, `0x006C5B90` |

가용 시드로는 지역·구역, 구역 경계, 아이템, 차량 일부 정의, 문자열, 옵션, 스킬 등이 있다. 레벨·미션 보상·NPC 재생성·목적지의 원본 행, 지역 4–9열, 아이템 출시 행과 실제 627 DB의 테이블 구조는 현재 입력에서 확인되지 않았다. 계정·차량 소유·인벤토리·재화와 같은 가변 상태에는 일관된 저장 구현이 필요하다. [시드 원천과 제한](Database-seeds.md) · [아이템 25열 대응](static-audit/item-db-projection/manifest.json) · [지역·구역 대응](static-audit/field-db-projection/manifest.json)

### 퀘스트 NPC·라이벌 DB 시드

| 조회 | 캐시에서 추출한 580 형식의 후보 |
| --- | --- |
| `GetQuestNPCJobList` | `data16`의 NPC별 객체 참조를 풀어 `Int NPC ID, Tinyint, Int, Int` 순서의 115행을 만들었다. 580 `0x0069D320`은 1열로 NPC를 찾고 2–4열로 `QuestNpcJob`을 생성한다. 캐시의 115개 객체는 각각 정확히 한 번 참조됐다. [작업 115행](static-audit/implementation-readiness/quest-npc-job-result-candidates.csv) |
| `GetQuestNPCSlotList` | `0x006AAC60`은 2열로 그룹을 만들고 그 안에 1열을 추가한다. `0x006AD100`의 반대 순서로 `data16`의 41개 그룹을 풀어 1,504개의 `Int, Int` 쌍을 얻었다. 41개 그룹 키 중 4개는 같은 캐시의 99개 NPC 레코드에 없어서 그대로 보존했다. [슬롯 관계 1,504행](static-audit/implementation-readiness/quest-npc-slot-result-candidates.csv) |
| `GetQuestNpcList` | 99행의 1열과 두 문자열인 3·5열을 투영했다. 580 `0x0069FF50`에서 SQL 값을 적재하고 `0x006AA330 → 0x006AD040 → 0x00499830`에서 캐시 본문을 쓴다. 2·4·6열은 해당 본문에서 보이지 않는다. |
| `GetRoadFightRivalNPC` | `data20`의 마지막 구조에서 4행의 1·3–8열을 추출했다. `0x0069D320`은 2열을 별도 맵에 보관하고 `0x006ACB70 → 0x006AD390 → 0x0049BDB0`의 캐시 본문에는 그 값이 없다. [라이벌 NPC 4행](static-audit/implementation-readiness/roadfight-rival-npc-projection.csv) |

580은 퀘스트 NPC의 4열로 재생성 레코드를 조회한다. `0x006AA330 → 0x00497290`이 조회 결과의 필드 코드와 두 번째 3성분 벡터를 캐시 16에 복사한다. 따라서 99행에는 `GetRegenPosList`의 합성 필드 코드와 6열에서 파싱한 수치가 들어 있다. 재생성 키와 첫 번째 벡터는 이 캐시에 없어서 전체 SQL 반환 행으로 복원할 수 없다. [NPC와 위치 투영 99행](static-audit/implementation-readiness/quest-npc-projection.csv)

## 공통 패킷의 방향별 재검토

일반 필드에서 627 재접속이 끊길 때 수신 디코더가 거부한 `PcAddNpc`를 확인했다. 627은 각 NPC의 기존 중첩 목록 앞에서 `u8·u8·u16·u16`을 추가로 읽는다. 새 클라이언트 프로세스에서는 별도로 627 전용 `PqUpdatePlayEvent`가 580 디코더에 도달해 연결을 종료했다. [패킷 구조 및 실기 로그](../runtime-627-headless-20261123-112708/field-disconnect-live/RESULT.md)

기존 자동 비교 2,874건 중 폭 순서 불일치 506건과 비교 불가 337건을 조사 대상으로 삼았다. 해당 방향의 수신 지점에서 580 핸들러 등록 또는 627 콜백·opcode 비교가 확인된 조합은 260건이다. 627 → 580은 115건, 580 → 627은 145건이며, 폭 불일치 165건과 비교 불가 95건을 포함한다. 같은 이름이 여러 모듈에서 나올 수 있다. 260건은 실제 수신 단서가 있는 정적 검토 목록이며, 아래 확인 결과는 양쪽 직렬화 본문과 헬퍼를 직접 대조한 항목이다. [방향·모듈·수신 위치 CSV](static-audit/implementation-readiness/common-packet-review-queue.csv)

| 패킷과 방향 | 확인한 전송 구조 | 627 / 580 주소 |
| --- | --- | --- |
| `PqBuyCar` → GS | 627 끝에 `u32`가 더 있다. 클라이언트 `0x00C382DA`가 `0x0118F6F8`에서 가져오며 `0x007247BD`의 `PqChangeStage` 송신 경로가 그 전역에 값을 보관한다. 원본 서버의 해석은 미확인이다. | `0x00433E16` / `0x0043F080` |
| `PqGiftCar` → GS | 두 공통 UTF-16 문자열 뒤 627에서 UTF-16 문자열 하나를 더 보낸다. 전송 경로 `0x00C39136`은 `0x005A9324`로 계산한 16바이트 다이제스트를 32개 16진 문자로 표현한 값을 해당 필드에 넣는다. | `0x004345A7` / `0x0043F7F0` |
| `PqTradeConfirmState` → GS | 공통 `u8, u32, UTF-16` 뒤 627에 `u32`가 더 있다. `0x00BB21B2`는 거래 UI 상태에서 해당 값을 복사한다. | `0x0042E197` / `0x0044D110` |
| `PqTradeMoveToTradeInventory` → GS | 양쪽에 `u32 N`과 8바이트 레코드 N개를 가진 목록이 있다. 목록 뒤 `u8`은 공통이며, 580이 그 뒤에서 읽는 UTF-16 문자열은 627 쓰기에 없다. | `0x0042DCFC → 0x0042C8A5` / `0x00438350 → 0x00436EF0` |
| `PqChangeStage` → GS | 627은 UTF-16 문자열 세 개를, 580은 첫 두 개를 처리한다. 627 호출부 `0x007247BD`가 세 번째 값을 계산한다. 580 처리기 `0x005B0BD0`은 첫 두 값을 세션에 보관하고 `PcChangeStage`로 알린다. | `0x00430645` / `0x0043B630` |
| `PqMoveField` → GS·RaceAgent | `u32`, XYZ `float` 세 개, `u8,u32,u8,u32,u32`, 중첩 `u32,u32,u8,u32,u32,u32` 순서가 일치한다. 자동 대조에서 빠졌던 중첩 호출을 펼쳤다. | `0x00413B2F` / GS `0x004170C0`, RaceAgent `0x005329E0` |
| `PqEnterRace` → RaceAgent | `u32` 세 개, `u8, UTF-16, u16, UTF-16, u16, u8, u8` 순서가 일치한다. | `0x00470FE8` / `0x004CD470 → 0x00427320` |
| `PqMakeRace` → RaceAgent | `u32, u8, u8, UTF-16, u8, u8, UTF-16, u16, u16, u8, u8, u8` 순서가 일치한다. | `0x00472914` / `0x004CD990 → 0x00427320` |
| `PqGetAuctionList` → AuctionAgent | `u32`, `u32 N`과 `u16` N개, `u16`, UTF-16 문자열의 순서가 일치한다. 등록된 AuctionAgent 수신 경로를 기준으로 확인했다. | `0x00454D0A → 0x004365DB` / `0x00440520 → 0x00440640 / 0x0041A1F0` |
| `PcNotifyMatchRaceResult` | 공통 첫 `u32` 뒤 `u32 N`과 `(u32,u32)` N개의 폭·순서가 양방향 직렬화에서 일치한다. 580 RaceAgent `0x004874B0`, `0x00496E20`이 `matchDrop`의 `param1`, `param2`로 목록을 만들고 `PqCenterPropagateMsg`에 담는다. GS 수신 등록은 `CenterTcpCommunicator`에서 확인됐다. | 627 읽기 `0x004D7BC9`, 쓰기 `0x004D7C71` / GS 읽기 `0x0040BF50`, 쓰기 `0x0040C010`, 센터 연결 `0x0051CA20` |
| `PcFirstCarInfo` GS → 627 | `u32` 코드 유닛 수와 UTF-16 XML 문자열의 폭이 일치한다. XML 태그와 장식 화면의 선택 항목은 별도로 대조했다. | `0x00426A03 → 0x0040BCF6` / `0x00407370 → 0x004028E0` |
| `PqGetCarInfoList`, `PqGetCarList` → GS | 양쪽에서 패킷 헤더 이후 본문이 비어 있다. 580 공통 함수 `0x00733EC0`의 PE 명령어와 627 공통 함수 `0x00D5E8B8`의 의사코드를 대조했다. | `0x004694B8` / `0x004175A0` |
| `PqRaceMatchEnter` → RaceAgent | 양쪽에서 패킷 헤더 이후 본문이 비어 있다. 580 공통 함수 `0x0054F510`의 PE 명령어도 확인했다. | `0x004694B8` / `0x004D1E60` |
| `PrNewCharacter`, `PrDelCharacter` GS → 627 | 상위 구조가 각각 `u8,u8`과 `u8,u32` 뒤 `u32 N` 및 타입 객체 N개다. 627 콜백 `0x00D0A6E3`, `0x00D0A7C8`은 선두 결과 0에서 캐릭터 목록을 갱신한다. 목록의 객체별 필드는 이 행의 대조 범위 밖이다. | `0x004448C9`, `0x00444A5C` / `0x0041F4D0`, `0x0041F720` |

## 627 전용 기능과 검증 범위

한국판 전용 57개의 직렬화와 사용처는 기능별 보고서에 있다. `PcUpdateTimeChange`는 로그인 초기값과 동작 중 환경 갱신을 이어준다. 차량 강화 선택·취소는 본문이 없는 별도 요청이며 앞선 강화 흐름의 상태가 필요하다. 필드 객체는 580에도 있는 `GoPacketLump` 안에서 새 타입을 해석하고 라우팅해야 한다. 솔로 플레이·보너스 포인트·자동 완료·매치 환불의 서버 보상 공식과 저장 계약은 클라이언트 코드로 확인되지 않았다. 공통 패킷 표의 260건 중 26건에 상세 대조를 연결했다. 이번에 전체 폭을 확인한 `PcAddLuckySpot`, `PqRejoinPartyRoom`과 외곽만 확인한 `PrRenameCharName`을 포함한다. 나머지 234건은 대조 대기 상태다. [627 전용 57개와 기능별 근거](KR-only-workflows.md) · [590 기능 분석과 패킷 근거](590-feature-compatibility.md#공통-패킷-수동-확인)

대상 EXE를 실행하지 않은 정적 분석이다. DB 원본 행과 프로그램의 실제 세션 값은 위에 명시한 항목에서 미확인이다. 프로토콜 폭이 일치한 항목도 상태 전이, 동적 객체 내용, 게임 결과의 동등성은 별도로 검증해야 한다.

## 레이싱 방과 트랙의 실기 검증

627 KR 복사본에서 두 이름 지정 트랙과 신규 트랙 랜덤을 선택하고, 580 RaceAgent의 수신과 클라이언트의 갱신 응답을 대조했다. 한글 방 이름과 개인전에서 단체전으로의 변경도 확인했다. 627 트랙의 출시·속도 설정 차이를 서버 복사본에 반영하고 네이티브 파서의 로드 값을 검증했다. 실제 경기 시작과 랜덤 모드의 최종 트랙 선택은 미검증이다. [레이싱 방 및 트랙 검증](../runtime-627-headless-20261123-112708/race-track-config-live/RESULT.md)

## 장면 변경과 필드 응답 실기 검증

627 장면 변경 요청의 세 문자열을 읽는 시험용 어댑터를 구현했다. GameServer 처리와 클라이언트 장면 응답을 두 번 확인했다. 이어지는 필드 응답을 읽은 클라이언트가 로그인 화면으로 복귀해 어댑터는 시험 옵션으로 유지했다. 580과 627 양쪽의 필드 응답 세 값을 확보했다. [장면과 필드 전환 검증](../runtime-627-headless-20261123-112708/stage-transition-fixed-live/RESULT.md)

## 627 멀티 인스턴스 실기 검증

제공된 627 멀티 인스턴스 EXE의 복사본 두 개로 같은 일반 필드에서 `PcAddPeer`와 차량 생성을 확인했다. 두 계정 모두 상대의 한글 일반 채팅과 귓속말을 받았고, 채팅창에 전달된 최종 문자열에 이름과 본문이 들어갔다. [필드 채팅 실행 로그](../runtime-627-headless-20261123-112708/peer627-chat-rendered/multiplayer-verification.json)

두 627 클라이언트가 차례로 5초간 가속했다. 각 클라이언트가 관측한 자기 차량과 상대 차량의 ID를 대조하고, 상대가 해당 ID에 대한 `GopCarStatus`를 처리하는 일반 필드 주행을 양쪽에서 확인했다. 움직인 구간의 상대 좌표를 600ms 안의 자기 차량 좌표와 비교했다. 두 방향 모두 비교 대상 32개가 2.5m 이내였고, 각 관측에서 가장 가까운 좌표와의 최대 차이는 각각 0.38m, 0.29m였다. 두 GameServer TCP 연결은 20.110초간 동시에 유지됐다. 원본과 두 복사본의 DataSub 해시가 실행 전후에 일치했다. [최종 양방향 주행 로그](../runtime-627-headless-20261123-112708/peer627-drive-confirmed/multiplayer-verification.json)

헤드리스 입력은 복사본 프로세스의 기본 가속 키 매핑과 네이티브 입력 큐를 사용했다. 화면 렌더링 픽셀은 직접 확인하지 않았다. 중간 실행 한 번은 두 GameServer TCP 연결을 동시에 관측하지 못했고, 다른 실행에서는 상대 차량의 기준 좌표가 생기기 전에 가속을 시작했다. 최종 실행은 두 방향의 동일 차량 ID와 상대 좌표가 관측된 뒤 가속을 시작했다. [입력과 상대 차량 계측](../runtime-627-headless-20261123-112708/verify-live-drive.js) · [동시 TCP가 관측되지 않은 실행](../runtime-627-headless-20261123-112708/peer627-drive-matched/multiplayer-verification.json) · [시작 전 상대 좌표가 빠진 실행](../runtime-627-headless-20261123-112708/peer627-drive-aligned/multiplayer-verification.json)

`GopCarStatus`(`0x1D6D04C0`)의 627 읽기·쓰기 및 하위 레코드를 580 GameServer·TrafficAgent·RaceAgent와 비교했다. 상태 플래그 `0x4000`, `0x100000`, `0x1000000`, `0x2000000` 분기와 최대 여덟 항목씩인 세 반복 목록이 양쪽에 있다. 네이티브 주행 시험은 일반 가속 중 실제로 사용한 필드 조합을 검증했다. 627 정적 분석 근거는 `ev_f327b94025fb5891bae1f767ad20b086adac7bf4beb7ba6c0b11b74bc1daa9df`다.

기존 레이싱 방 시험에서는 두 계정의 같은 방 입장, 경기 시작, 경기 내 한 방향 위치 갱신과 중도 기권을 확인했다. 경기 완주와 보상은 실기 검증이 남아 있다. [레이싱과 기권 실행 기록](../runtime-627-headless-20261123-112708/multi-627-live/RESULT.md)

### 627 기본 트랙 목록과 출발

기존 RaceAgent의 기본 한국어 목록은 590 트랙 137개를 등록했다. 동대문운동장 ID 28의 경로 파일은 아카이브에 있었지만 627의 활성 `track.xml`에는 해당 ID가 없다. 기존 트랙 설정으로 시작 응답을 받은 두 627 검증 프로세스는 스테이지가 트랙 메타데이터를 읽는 동안 종료됐다. [변경 전 실행 로그](../runtime-627-headless-20261123-112708/race627-headless-track/race-verification.json)

복사한 RaceAgent의 기본 목록을 627에 등록된 64개로 맞추고 각 경로 파일명을 627 표기에 맞췄다. 지역별 나머지 12개 목록을 포함한 13개 목록의 ID를 다시 대조했고, 어느 쪽에만 등록된 ID도 없었다. 590 참조 파일과 627 원본 DataSub는 읽기 전용 자료로 사용했다. [설치 및 제외 ID](../runtime-627-headless-20261123-112708/race627-track-catalog/race-kr-files.json) · [13개 목록 대조](../runtime-627-headless-20261123-112708/race627-track-catalog/race-627-track-comparison.json)

재기동한 복사 서버에서 제공된 멀티 인스턴스 클라이언트 두 개가 같은 방에 들어갔다. RaceAgent가 남산마을 ID 25 선택을 처리하고 양쪽에 `PrRaceStart`를 보냈다. 각 클라이언트는 ID 25를 경기 스테이지에 선택하고 카운트다운을 받았다. 로드된 트랙의 출발 위치 20개, 경로점 86개, 결승선 중심 좌표가 원본 트랙 파일과 일치했다. 원본과 복사본의 DataSub 해시는 실행 전후에 일치했다. [최종 627 실행 기록](../runtime-627-headless-20261123-112708/race627-track-selected/race-verification.json) · [RaceAgent 추적](../runtime-627-headless-20261123-112708/race627-track-selected/race-server.ndjson)

현재 격리 DB의 `GameDB00.dbo.SetRaceResult`는 차량 경기 수·순위, 레인과 RP를 갱신하는 경로가 있다. `GameEvent.dbo.GetTrackRankingTOP1000`은 `SELECT 0`만 수행하며, `SetClassRaceResult`는 최초 검사에서 로컬 DB들에 없었다. 아래 급별 레이싱 항목에 저장 및 조회 경로의 복구 상태를 기록했다. 순위 읽기와 급별 레이싱 보상 검증은 남아 있다. [580 프로시저 호출 계약](../580server2/catalogs/db-procedures.csv)

## 580 전체 저장 프로시저와 복원 DB 감사

580 서버 7종의 프로시저 래퍼 592개에서 고유 이름 488개를 추출하고, 서버 설정에 지정된 격리 LocalDB 7개의 `dbo` 정의와 비교했다. 기준 실행에서 누락된 이름은 250개였다. 길드 조회 두 개를 복구한 뒤 240개가 존재하며 248개가 누락됐다. 누락 중 243개는 기존 정적 분석에 호출 주소가 있다. 원본 590 백업 7개를 감사용 DB에 따로 복원해 확인했으며, 남은 248개 중 백업에 같은 이름으로 정의된 프로시저는 없었다. 다른 이름의 기존 SQL이나 테이블로 재구성할 수 있는 항목은 개별 계약 확인이 필요하다. [전체 488개 CSV](../runtime-627-headless-20261123-112708/kr-db-recovery-final/procedure-audit.csv) · [모듈별 함수·인자·결과 열 JSON](../runtime-627-headless-20261123-112708/kr-db-recovery-final/procedure-audit.json)

| 모듈 | 누락 이름 | 예시 |
| --- | ---: | --- |
| GameServer | 190 | `AddSkill`, `BuyRainRandomCapsule`, `SetStampBingoCell`, `SetQuestReward_Skill`, `SetMailState`, `AddDealItem` |
| MessengerAgent | 38 | `AddGuildSkill`, `GetGuildJoinPr`, `GetNoticeList` |
| RaceAgent | 28 | `SetClassRaceResult`, `SetFieldRaceResult`, `SetItemRaceResult`, `ResetTrackRanking` |
| AuctionAgent | 16 | `GetAuctionState`, `AuctionComplete`, `GetMotorShowDetail` |
| CenterServer | 3 | `SetMailState`, `GS_GetLockUserList`, `NW_AddCashItemErrorLog` |
| ChatAgent·TrafficAgent | 각 0 | 카탈로그에 식별된 이름 기준 |

여러 모듈이 공유하는 이름은 모듈별 수에 중복된다. 존재하는 이름 중 상수만 반환하거나 본문이 비어 있는 후보는 49개다. 카탈로그상 인자 이름·순서·타입·방향과 전부 일치하는 설치본이 없는 이름은 82개이며, 첫 결과 행의 형식 차이가 있는 이름은 58개다. 이 수에는 같은 이름의 복수 버전과 SQL에서 변환 가능한 타입 차이도 포함된다. 16개 이름은 여러 DB에 있어 개별 호출의 실제 연결 대상 확인이 필요하다. 이 분류는 메타데이터 비교 결과이며 실기 실패 건수로 해석할 수 없다. [감사 코드](../runtime-627-headless-20261123-112708/audit-db-recovery.py)

`GetClassRaceState`는 정수 7개를 모두 1로 반환하며, GameServer는 정수 14개와 `smalldatetime` 2개를 바인딩한다. `GetTrackRankingTOP1000`은 정수 한 열을 반환하지만 RaceAgent는 캐릭터 ID와 기록을 받는 정수 두 열을 요구한다. `GetMailList`는 GameDefinition에서 같은 DB의 `RC_GetMailList`를 찾지만 해당 이름은 GameDB00에만 있다. GameDB00의 테이블에 있는 세 문자열 칸은 각각 `nvarchar(1)`이고, 여섯 번째 열은 네이티브가 요구하는 날짜가 아닌 `smallint`다. [네이티브 DB 호출 규격](../580server2/catalogs/db-procedures.csv)

`GlobalAccount`에 `GetCharacterID2GuildIDX`와 `GetGuildIDX2GuildName`을 설치했다. 두 조회는 복원된 GameDB00의 길드·회원 테이블을 읽는다. 서버가 사용하는 SQL 로그인으로 실행해 기존 회원의 길드 ID와 길드 이름, 미가입 캐릭터의 길드 ID 0, 없는 길드의 반환 상태를 검증했다. 실제 클라이언트의 길드 가입·탈퇴·보상은 검증 범위에 남아 있다. [SQL 정의](../runtime-627-headless-20261123-112708/guild-lookup627.sql) · [길드 조회 검증](../runtime-627-headless-20261123-112708/kr-db-recovery-audit/guild-lookups-verification.json)


### 급별 레이싱 결과와 토너먼트 포인트

원본 590 백업에서 `SetClassRaceResult`와 `SetClassRaceTournament` 정의를 찾지 못했다. 기존 `GetClassRaceState`는 590에도 동일한 상수 반환 정의가 있었다. 580 RaceAgent의 급별 종료 함수 `0x004A39E0`는 캐릭터별 이미 처리된 종료를 걸러 낸 뒤 `0x004A9480`에서 게임 샤드의 `SetClassRaceResult`를 호출한다. 17개 인자와 순서는 래퍼 `0x004AA6E0`에서 확인했다. 같은 라운드 번호가 다른 일정에서 재사용될 수 있어 저장 테이블은 개별 결과에 식별자를 부여했다. 서버 SQL 계정으로 17개 입력의 저장과 조회, 32비트 범위를 넘는 차량 인덱스와 차량 인덱스 0, 동일 라운드의 별도 결과 저장을 시험했다. 시험 행은 롤백했다. re_tools 근거는 `ev_22461aeba88e27b7b40de512bd78ca2e0fdf728599512140f96852f4e384118c`다. [결과 저장 SQL](../runtime-627-headless-20261123-112708/class-race627.sql) · [저장 검증](../runtime-627-headless-20261123-112708/kr-db-recovery-class-race/class-race-writer-verification.json)

GameServer의 `0x005AEDA0`는 토너먼트 포인트 아이템 하나에 포인트를 1 증가시킨다. RaceAgent의 `0x00448930`과 `0x00495710`은 소모에 음수 증분을 보내고 `0x00494140`은 승리 수를 증가시킨다. `SetClassRaceTournament`를 공유 원장으로 연결하고, `GetClassRaceState`에서 14번째 정수 열에 포인트를 반환한다. GameServer `0x0053D370`은 이 열만 캐릭터의 포인트 캐시에 올린다. 나머지 정수 13열의 원래 의미는 미확인 상태다. 두 날짜 열도 의미가 확인되지 않았다. NULL 시험에서 네이티브 날짜 변환 `0x0073B890`이 중단점을 발생시켜 두 날짜에는 변환 범위의 최솟값 1900-01-01을 사용했다. 서버 SQL 계정으로 16개 반환 형식, 포인트 30 적립과 차감, 참가·승리 카운터 저장을 시험했다. re_tools 근거는 `ev_b5d1354a1174548c4df1bc1fe9db3f0777044b63dd0828523808f5d84d0625c4`다. [포인트 SQL](../runtime-627-headless-20261123-112708/class-race-tournament627.sql) · [포인트 DB 검증](../runtime-627-headless-20261123-112708/kr-db-recovery-class-race/class-race-state-sql-verification.json) · [날짜 변환 오류 로그](../runtime-627-headless-20261123-112708/class-race627-server/gameserver-native-events.ndjson)

설치 후 원본 590 백업 7개를 별도 복원해 전체를 다시 감사했다. 580 카탈로그의 488개 중 242개가 설치되어 있고 246개가 누락됐다. 상수·빈 본문 후보는 48개, 인자 계약 대조 후보는 82개, 첫 결과 열 대조 후보는 57개다. 분류는 서로 중복될 수 있다. 원본 580·590과 복사 서버의 `matchschedule.xml`은 바이트 단위로 일치하며 일정 본문이 비어 있다. 급별 경기 정상 모집·완주, RaceAgent 결과 쓰기, 627 보상 선택과 실지급은 실기 미검증 상태다. [갱신된 전체 프로시저 감사](../runtime-627-headless-20261123-112708/kr-db-recovery-after-class-date-fix/procedure-audit.csv)

날짜 열 수정 후 실제 627 복사본 두 개가 각각 로그인, 캐릭터 선택, 필드 입장까지 완료했다. GameServer의 네이티브 조회에서 캐릭터 12579는 SQL 시험값 7, 기록이 없는 캐릭터 12585는 0을 읽었다. 시험용 7점 행은 제거했으며 원본과 두 복사본의 DataSub 해시가 실행 전후 일치했다. 날짜 변환의 re_tools 근거는 `ev_ecce7a925d1bede0956c4f4da122215668a9743b415cb5f17b7b37de7a527bf8`다. [627 접속 및 조회 검증](../runtime-627-headless-20261123-112708/class-race627-live-date-fix/class-race-live-verification.json)

627의 네이티브 포인트 요청 함수 `0x00539FB3`을 호출하자 두 클라이언트 모두 `PrUseClassRacePointItem` 상태 0을 받았다. 점수는 각각 7과 0이었다. 이어 원본 627 data04의 토너먼트 참가권 ID 15274를 지급한 시험에서는 GameServer `ClientTcpCommunicator.cpp(15774)`의 인벤토리 검증에서 연결을 끊었다. 포인트는 7, 티켓은 그대로였고 시험 데이터는 제거했다. 포인트 조회는 양방향으로 검증됐으며 티켓 적립, 급별 경기 결과 저장과 경기 보상은 실기 확인이 남아 있다. 627 요청 구성 분석 근거는 `ev_24828b7d3231a88c3414554dab6de2354a86c679af47cdf3ab90caa5c4997575`다. [실제 포인트 요청과 응답](../runtime-627-headless-20261123-112708/class-race627-live-point-packet/class-race-live-verification.json) · [참가권 시험](../runtime-627-headless-20261123-112708/class-race627-live-ticket-retry/class-race-live-verification.json)


### 누락 246개 추적과 로컬 DB 복구

직전 감사의 누락 후보 246개를 모두 추적 목록에 넣었다. 신규 프로시저 35개를 로컬 DB에 설치하고 서버 SQL 계정으로 검증했다. 같은 이름이 다른 DB에만 있던 플레이어 빙고 칸 조회를 포함해 연관 계약 9개를 별도로 설치하거나 수정했다. `sp_executesql`은 SQL Server 기본 프로시저이며 실제 서버 계정으로 확인했다. 커스텀 프로시저 210개가 여전히 누락돼 있다. 590 백업 7개에서 이 210개와 일치하는 정의는 발견되지 않았다. [246개 상태 추적](../runtime-627-headless-20261123-112708/kr-db-recovery-246-final/scope-246.csv) · [488개 전체 감사](../runtime-627-headless-20261123-112708/kr-db-recovery-246-final/procedure-audit.csv)

| 경로 | 신규 | 연관 계약 수정·추가 | 확인 |
| --- | ---: | ---: | --- |
| 급별 토너먼트 | 8 | 0 | 일정 등록·상태·날짜 조회, 한글 팀 명단, 라운드 생성과 순서·상태 변경 |
| 계정·길드 조회 및 메시지 | 4 | 0 | 계정 ID와 길드 그룹 조회, 한국어 길드 메시지 저장 |
| 인벤토리 | 2 | 0 | 옵션·귀속 조회, 아이템 인스턴스가 다른 변경 요청 거절 |
| 플레이어 빙고 | 6 | 2 | 3×3·4×4·5×5 생성, 재료 소비와 스탬프, 아이템 보상 중복 차단 |
| 길드 이력과 공지 | 4 | 0 | 한글 이력과 공지, 업데이트 출처·공지 상태 필터 |
| 차량별 트랙 기록과 타임어택 | 3 | 1 | 트랙별 최저 주행시간과 최고 속도, 미션별 상위 5명 |
| 로드파이터 | 3 | 2 | 상태 전이·초기화, 이벤트 종류별 저장과 삭제 |
| 활성 스킬 | 1 | 3 | 아이템 1회 소비, 스킬 재조회, 취소와 만료 |
| 지역 토너먼트 | 4 | 1 | 590 일정 테이블 재사용, 라운드·승자·통과 수·보상 값 저장 |

급별 토너먼트 RaceAgent의 호출과 반환 필드 검증은 re_tools `ev_867a4d2515c82c00d39f3c3b12942955531dd07c62a622e4fc71b68d220dc77a`에 있다. GameServer 인벤토리·빙고·길드·계정 호출 근거는 `ev_8683ddf2ee56a6fd5fe914e840200766986e729a025954583f3dce38797da974`다. 590으로부터 복원된 테이블의 위치와 실제로 읽는 열을 대조해 기존 데이터를 계속 사용했다. 590에 빠진 테이블은 각 호출의 저장 단위와 반환 필드에 맞춰 추가했다. 모든 SQL 시험 행은 롤백했다. [설치 및 SQL 검증 코드](../runtime-627-headless-20261123-112708/install-recovered-procedures.py)

빙고 카드 목록의 기존 SQL은 카드 정의 ID와 인스턴스 ID를 바꿔 반환했다. 순서를 고치고, 접속한 캐릭터의 네이티브 카드 목록에서 찾은 인스턴스만 칸 조회·삭제로 넘기도록 연결했다. 실제 627 복사본이 필드 입장 후 DB에 넣은 3×3 시험 카드의 9칸과 스탬프 상태를 받았다. 시험 카드는 삭제했고 원본과 복사본 DataSub 해시를 확인했다. 인게임 빙고 생성·스탬프·보상 흐름과 두 종류 토너먼트 완주·보상은 실기 미검증이다. [실제 627 빙고 칸 응답](../runtime-627-headless-20261123-112708/db-recovery627-bingo-native-order/bingo-live-result.json)

### 11월 24일 누락 프로시저 후속 복구 1차 집계

이번 작업에서 누락 프로시저 70개와 연관 계약 13개를 복사본 LocalDB에 적용했다. 처음 추적한 246개 중 105개를 설치하고 서버 SQL 계정으로 검증했다. 1개는 SQL Server 기본 프로시저이고 140개는 미설치다. 590 백업 7개를 별도 로컬 DB로 다시 복원한 결과, 미설치 140개와 이름이 일치하는 원본 정의는 없었다. 전체 DB 감사에는 상수·빈 본문 후보 43개, 네이티브 입력 규격이 일치하는 설치본을 찾지 못한 후보 75개, 첫 반환 열 대조 후보 52개가 있다. 후보는 서로 중복될 수 있다. [246개 항목별 현황](../runtime-627-headless-20261123-112708/kr-db-recovery-246-verified-20261124/scope-246.csv) · [전체 감사](../runtime-627-headless-20261123-112708/kr-db-recovery-246-verified-20261124/procedure-audit.csv)

| SQL 경로 | 이번 신규 | 연관 수정·추가 | 서버 SQL 계정 검증 |
| --- | ---: | ---: | --- |
| 캐릭터·차량 경험치와 서비스 아이템 | 12 | 3 | RP 환산·차감, 판매, 차고·트렁크 크기, 미션 아이템, 스킬, 휴식 게이지 |
| 계정·상품 이벤트와 선물 | 17 | 3 | 주사위와 로그인 이벤트, 일일 무료 상품, 이벤트 구매의 지급·잔액·이력, 레인 선물과 수신자 조회 |
| 보상 우편 | 5 | 1 | 한글 제목·본문, 수신자와 재고 제한, 레인·아이템 1회 수령 |
| 지역 토너먼트·길드 모집·로고·주유 | 23 | 1 | 지역 토너먼트 등록·환불, 길드 모집 GP 차감, 로고 승인과 4,000바이트 원본, 길드 주유 설정·세금, 길드 레벨·GP 기록 |
| 경기 결과·퀘스트 보상 확률·오류 기록 | 8 | 3 | 필드·아이템·길드 경기 결과, 폭주 경기 라운드, 퀘스트 단위 확률 조회, 한글 크래시 보고 |
| 수리·도색·재생·레이서 이름·거점 초기화 | 5 | 2 | 레인·RP 수리, 장착 데칼의 염료 소비, 내구도와 재료, 계정·이름 중복, 점령 길드 초기화 |

실제 627 멀티 인스턴스 바이너리의 복사본에서 로그인·캐릭터 선택·필드 입장을 거쳐 세 경로를 확인했다. 보상 우편에서 아이템 15274와 17레인을 수령해 잔액과 인벤토리가 갱신됐다. 기존 `GetRecentIDX`의 상수 반환을 교체한 뒤 자연 갱신 경로의 `PcUpdateGift`로 선물 상품 1404를 수신했다. 아이템 6724 재생은 627 네이티브 요청과 `PrRepairEndurance` 성공 응답을 통해 재료 14625 세 개가 소모되고 최대·현재 내구도가 모두 5,000으로 저장되는 것을 확인했다. 시험 데이터는 제거했고 원본과 사용한 복사본의 DataSub 해시를 대조했다. [우편 수령](../runtime-627-headless-20261123-112708/db-recovery627-mail-live/mail-live-result.json) · [선물 목록](../runtime-627-headless-20261123-112708/db-recovery627-stock-gift-recent-live/stock-gift-live-result.json) · [재생](../runtime-627-headless-20261123-112708/db-recovery627-recycling-live/recycling-live-result.json)

네이티브 생성자의 좁은 문자열로 된 매개변수 이름도 감사에 포함했다. `RecyclingItem`은 기존 목록에서 1개로 표시됐으나 실제로는 35개를 받는다. `SetGuildLogo`에 신청자 ID와 이름이 있고 `BuyEventItem`에 신청 시작·종료 날짜가 있다. 재생 규칙은 627 자료의 6,627행을 적재했다. 그중 재료 11개가 필요한 2행은 580의 10개 재료 슬롯으로 지급까지 처리할 수 없다. 퀘스트별 보상 확률은 반환 규격을 복구했으며 운영에 쓰일 개별 확률 행은 제공 자료에서 확보하지 못했다. 길드·필드·아이템 경기의 실제 완주와 보상, 선물 수락, 주유 효과와 데칼 렌더링은 실기 미검증이다. [SQL 검증 기록](../runtime-627-headless-20261123-112708/kr-db-recovery-batches) · [재생 규칙 검증](../runtime-627-headless-20261123-112708/kr-db-recovery-batches/recycling-rules.json)

### 11월 24일 작업 종료 집계

1차 집계 이후 우편·선물 상태 2개, 스킬 초기화 3개, 길드 스킬 4개, 자동차 전시회 11개, 경매 5개를 설치했다. 관련 기존 계약 7개도 수정하거나 DB를 추가해 검증했다. 이번 작업 합계는 신규 95개와 연관 계약 20개다. 원래 246개 중 누적 130개는 복구 및 SQL 검증을 끝냈고, 1개는 SQL Server 시스템 프로시저이며, 115개는 미복구로 남았다. [종합 보고서](DB-Recovery-2026-11-24.ko.md) · [246개 최종 추적표](../runtime-627-headless-20261123-112708/kr-db-recovery-246-consolidated-20261124/scope-246.csv)

실제 627 복사본에서 우편과 선물의 읽음·숨김 응답 4개와 DB 상태를 확인했다. 두 클라이언트로 실행한 경매 시험은 필드 입장과 판매자 요청 전송까지 확인했다. 등록 응답이 돌아오지 않았고 DB 등록이 발생하지 않아 구매 단계는 시작되지 않았다. 경매의 단일 샤드 등록·구매·판매대금 우편·취소는 서버 SQL 계정으로 따로 검증했다. [우편·선물 실기 로그](../runtime-627-headless-20261123-112708/db-recovery627-inbox-states-live/inbox-state-live-result.json) · [경매 실기 로그](../runtime-627-headless-20261123-112708/db-recovery627-auction-live/auction-live-result.json) · [경매 SQL 검증](../runtime-627-headless-20261123-112708/kr-db-recovery-batches/auction-escrow.json)
