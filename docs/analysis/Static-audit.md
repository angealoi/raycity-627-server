# RayCity 627 한국판과 580 서버 정적 분석 보강

대상은 627 한국판 원본에서 복원한 PE, 580 고유 서버 EXE 7종과 `sha1.dll`, 양쪽에 배포된 설정과 리소스다. 서버 바이너리와 클라이언트 원본은 수정하지 않았고 DB를 생성하거나 접속 시험을 수행하지 않았다. 주소는 각 이미지의 기본 베이스 기준 VA다. [627 분석 인덱스](README.md) · [580 분석 인덱스](../580server2/README.md) · [기본 집계](static-audit/static-index-counts.json) · [후속 re_tools 근거](static-audit/re-tools-items-spawn-packets.json)

## 패킷과 핸들러

627의 패킷 **1,027개**에서 등록, 생성, 읽기·쓰기 함수와 580의 모듈별 대응을 정리했다. 970개는 비교한 580 등록부와 이름·opcode가 같고, 627 쪽에만 57개, 580 쪽에만 116개의 이름이 있었다. 627 등록 루틴 바깥의 코드 참조는 전체 966개와 627 단독 이름 52개에서 찾았다. RTTI, 가상 함수 테이블, opcode 조건, 패킷 생성 함수 호출을 참조 근거로 썼다. 이 방식에서 참조를 확인하지 못한 627 단독 이름은 `GopAlive`, `PcMovTest`, `PcNotifyMatchComplete`, `PcNotifyMatchCrRaceResult`, `PqCrashEvent`다. 참조가 있어도 전송 시점과 도달 조건은 개별 호출 경로 확인이 필요하다. [전체 1,027개](static-audit/packet-use-index.json) · [627 단독 57개 CSV](static-audit/627-only-packet-use.csv) · [580 단독 목록과 양방향 비교 집계](protocol/kr-comparison-counts.json)

초기 인덱스는 한 가지 디컴파일 인자 형태에서 전체 72개와 627 단독 4개의 콜백을 얻었다. 후속 분석은 `0x00A5E4E0`, `0x00656F1C`, `0x00C68E01`의 세 바인더를 따라 **627 단독 34개**의 콜백과 15개의 송신 경로를 확인했다. 아래는 초기 인덱스에서 확인한 네 콜백이다. [627 단독 기능별 흐름과 580 DB 대응](KR-only-workflows.md) · [최신 상세 인덱스](static-audit/627-only-workflows/packets.json)

| 627 단독 패킷 | 콜백 등록 함수 | 콜백 함수 |
| --- | --- | --- |
| `PrPlayAloneStart` | `0x00D324DD` | `0x00D3463C` |
| `PcPlayAloneFinish` | `0x00D324DD` | `0x00D34739` |
| `PrHitPlayAloneBoss` | `0x00D324DD` | `0x00D349EB` |
| `QrTalkNpcAutoComplete` | `0x00CA33A4` | `0x00CB4531` |

첫 응답 `PcFirstAccept`와 캐릭터 선택·필드 입장 주요 메시지는 상위 구조를 대조했다. **로그인 요청 `PqUserLogin`의 627 직렬화에는 580 수신 구조에 없는 바이트 문자열 두 개와 UTF-16 문자열 하나가 있고, 로그인 응답 `PrUserLogin`의 0이 아닌 결과 분기에서 627은 끝에 1바이트를 더 읽는다.** 이름·opcode가 같은 나머지 패킷도 모듈별 스칼라 I/O 요약과 읽기·쓰기 주소를 보존했다. 중첩 객체, 조건부 분기, 가상 호출을 포함하는 패킷의 바이트 단위 동등성은 이 요약만으로 확정할 수 없다. [첫 접속부터 필드 입장까지](Protocol.md) · [직렬화 대조 원자료](protocol/kr-vs-580-packets.json)

후속 분석에서 공통 패킷 970개의 **모듈별 1,437쌍, 양방향 2,874건**을 대상으로 스트림을 넘기는 헬퍼까지 펼쳤다. 분기·반복, 스칼라 폭과 고정 바이트 길이, 간접 객체 디스패치 위치를 의사코드 줄 번호와 함께 저장했다. 중첩 폭 순서는 2,031건 일치, 506건 차이, 337건 비교 유보였다. 분기·반복 표기까지 넣은 순서는 1,346건 일치, 1,191건 차이였다. 실제 분기를 대조해 `PrSelectCharacter`의 객체 구성과 인벤토리 타입별 필드를 풀었고, `PqNewCharacter`의 **장비 블록 24바이트 차이** 및 거래·경매·RUN 메시지의 폭 차이를 추가로 확인했다. [공통 패킷 2,874건 인덱스](static-audit/nested-packet-io/pairs.csv) · [집계](static-audit/nested-packet-io/manifest.json) · [핵심 패킷 중첩 필드와 직접 확인한 차이](Protocol.md#중첩-객체와-조건부-필드)

## 서버 간 연결과 DB 호출

CenterServer의 XML 로드, 서버 등록과 준비 상태 통지는 기존 서버 분석에 있다. 이번에는 새 인덱스에 CenterServer `GetContentRelease`와 GameServer 기동·로그인·캐릭터 선택·필드 입장의 SQL 래퍼 도달 경로를 추가했다. 인덱스는 의사코드의 직접 호출을 최대 5단계까지 따라가며 가장 짧은 관찰 경로와 인자·결과 요약을 적는다. 호출 경로에는 조건부 분기가 포함되며, 가상 호출과 비동기 콜백은 직접 연결로 잡히지 않는다. [580 서버 간 프로토콜과 XML](../580server2/README.md) · [SQL 함수 경로](static-audit/startup-and-session-db-paths.json) · [580 DB 계약](../580server2/Database.md)

| 경계 | 함수 | 확인한 SQL 경로 |
| --- | --- | --- |
| CenterServer 릴리스 초기화 | `0x00449AE0` | `GetContentRelease` |
| GameServer 정의 초기화 | `0x004E7BD0` | SQL 래퍼 81개. 지역, 차량, NPC, 아이템 등 공용 정의 로더 포함 |
| 계정 생성·로그인 DB 단계 | `0x005557D0`, `0x005566A0` | `AddAccount` 1개와 `Login`을 포함한 9개 |
| 계정별 캐릭터 조회 | `0x00567720` | `GetCharacterList`, 캐릭터 타입과 스킬 등 6개 |
| 캐릭터 선택 | `0x0055A450` | `EnterGame`, 이름 변경 상태와 접속 이벤트 등 12개 |
| 필드 입장 | `0x00564E70` | `SetItemEndurance`, `GetGuildOilSkill`, `GetZoneInfo` |

## DB 시드와 DataSub

627 배포본의 **`DataSub` 캐시 20개를 모두 마지막 바이트까지 파싱**했다. 기존 CSV 시드 9종, 내장 파일 5개를 담은 `data19`, 이번에 레코드를 내보낸 10종을 합친 결과다. 새 JSON은 객체 유형, ID, 배열 순서, 정수 너비에 따라 읽은 값과 문자열을 보존한다. 의미가 확정되지 않은 필드는 위치로 남겼다. [신규 10종과 함수 주소](static-audit/caches/manifest.json) · [기존 9종 CSV](db-seeds/manifest.json) · [캐시 로드·패킷·Data 리소스 연결](Resources.md)

| 캐시 | 이번에 복원한 레코드 |
| --- | --- |
| `data00` | 빙고 카드 850개와 보상·셀·아이템 등 유형이 식별된 객체 31,090개 |
| `data02` | 교환 정의 72개와 연관 ID 목록 72개 |
| `data04` | 고유 아이템 정의 15,015개, 7개 하위 유형 |
| `data06` | 지역 25개, 구역 레코드 1,081개 |
| `data07` | 세트 정의 1,078개, 세트 역조회 아이템 키 6,012개 |
| `data08` | 상품 정의 7,244개, 차량 상품 묶음 196개, 상품 그룹 262개, 판매 제안 그룹 56개 |
| `data12` | 아이템 변환 레코드 7,926개 |
| `data16` | 퀘스트 NPC 레코드 99개, NPC 작업 객체 115개, 관계 목록 41개 |
| `data20` | 라이벌 44개, NPC 레코드 10개, 추가 레코드 4개 |
| `data21` | 미션 보상 레코드 33개 |

`data04`의 아이템 ID와 대조한 결과, 세트 멤버 참조 6,240건과 재활용 원본·결과 각 6,627건은 전부 대응했다. 변환 첫 배열의 값 9,077건 중 8건, 상품 구성 첫 필드의 값 6,089건 중 2건은 0이 아닌 값으로 아이템 정의에 없었다. 변환 두 번째 배열에는 아이템 정의에 없는 값 0이 526건 있었다. 이 값들의 처리 규칙과 상품 구성 필드의 모든 용도는 추가 증거가 필요하다. [아이템 참조 대조](static-audit/item-id-reference-checks.json)

`data06`의 지역·구역은 580 `GetRegionList`와 `GetAreaList` 조회 후 사용되는 직렬화 루틴에 연결했다. GameServer `0x00690A40`에서 DB 행을 읽는 순서와 캐시를 쓰는 순서를 따라갔다. `GetAreaList` 반환 7열의 값 후보 1,081행을 CSV로 저장했다. 좌표 두 열은 서버가 공백으로 구분된 숫자 3개를 읽는 형태로 재구성했으며, 원본 SQL 문자열은 확인할 수 없다. `GetRegionList`는 반환 9열 중 캐시에 남는 1–3열을 지역 25행으로 저장했다. 4–9열은 580 서버의 Region 객체에 사용된다. `GetZoneStartPointList`의 시작 위치와 연결되는 증거는 찾지 못했다. [지역·구역 반환 열과 함수 주소](static-audit/field-db-projection/manifest.json) · [구역 CSV](static-audit/field-db-projection/area-result-candidates.csv) · [지역 CSV](static-audit/field-db-projection/region-cached-columns.csv)

### GetItemList 반환 25열과 data04

GameServer 행 생성자 `0x004D5E00`과 로더 `0x004D3E40`, AuctionAgent 행 생성자 `0x00472890`과 로더 `0x004708D0`에서 같은 타입·순서를 확인했다. GameServer의 캐시 4 생성 `0x006B6210 → 0x006CB1C0`은 아이템 ID와 실제 하위 객체를 직렬화한다. 공통 쓰기 `0x00488520`와 한국판 공통 읽기 `0x0048F7F8`가 객체의 같은 오프셋을 처리하며, 장비와 6개 하위 클래스도 각각의 쓰기·읽기를 매핑했다. 아래 번호는 프로시저 반환 순번이다. 컬럼명은 원본 DB에서 확인되지 않았다. [25열 매핑과 함수 주소](static-audit/item-db-projection/manifest.json)

| 반환 열 | 캐시에 남는 위치와 조건 |
| --- | --- |
| 1–3 | 모든 아이템의 ID, 이름, 타입. 타입은 580 로더의 하위 클래스 분기를 선택 |
| 4–5 | 공통 32비트 값 `values[3]`, `values[4]` |
| 6–7 | 공통 바이트 `values[5]`, `values[6]`. 580은 아이템 14387의 7열 값을 조건에 따라 1로 덮어씀 |
| 8–9 | 설명과 공통 32비트 값 `values[2]`. 설명에서 리터럴 백슬래시-n을 줄바꿈으로 변환 |
| 10 | 일반·퀘스트 시작·부적·강화·세이버 룬의 첫 32비트 하위 필드 |
| 11–12 | 장비의 첫 바이트와 UTF-16 라벨 |
| 13 | 장비의 첫 16비트 값 또는 빙고의 첫 16비트 값. SQL에서 tinyint로 받음 |
| 14–15 | 장비의 두 번째·세 번째 16비트 값. SQL에서 tinyint로 받음 |
| 16–17 | 장비의 네 번째·다섯 번째 16비트 값 |
| 18 | smallint 바인딩은 양쪽 580 모듈에 존재. 두 로더에서 값 오프셋 `+0x9C`의 소비를 찾지 못함 |
| 19 | 장비의 불리언 바이트. SQL tinyint의 0 여부만 살아남음 |
| 20–21 | 장비의 마지막 두 16비트 값 |
| 22–23 | 빙고의 두 번째 32비트 값과 퀘스트 시작 아이템의 두 번째 32비트 값 |
| 24–25 | 부적 하위 구조의 두 16비트 값 |

627 캐시 15,015행을 순번별 CSV로 내보냈다. 그중 **167행**은 580 로더가 처리하지 않는 타입이다. 일반 아이템 타입 39가 4행이고 장비 타입 126–130이 163행이다. 해당 행도 캐시에 나타난 값을 보존했다. 공통 16비트 값 네 개는 `GetItemLimitLevel(@CountryCode)`의 별도 결과다. 580은 `ZZ` 다음에 설정된 국가 코드를 적용하므로 CSV는 최종 캐시 값만 담는다. 장비 옵션·강화·세이버 룬 배열은 별도 프로시저로 들어간다. `GetItemReleaseList`는 이 기동 경로에서 캐시 4 직렬화 후에 조회한다. [아이템 15,015행](static-audit/item-db-projection/get-item-list-values.csv) · [별도 레벨 제한 값](static-audit/item-db-projection/get-item-limit-level-final-values.csv)

### 구역 시작점과 캐릭터 초기 위치

`GetZoneStartPointList()`는 GameServer와 RaceAgent에서 동일하게 `tinyint, int, int`를 읽는다. GameServer `0x004B8A60`은 1열을 구역 키로 사용하고, 두 정수 좌표를 ZoneManager `+0xB4`의 구역별 벡터에 추가한다. `0x004BA170`은 구역 ID와 선택 인덱스를 받아 인덱스를 점 개수로 나눈 나머지의 좌표를 선택한다. 결과는 `float X, float Y, 0.0f`와 구역에 연결된 16비트 값이다. `0x00710F70`은 구역 토너먼트 분기에서 이 값을 `PcZoneTournamentInitialPos`에 넣는다. `data14` 직렬화는 별도 슬롯의 구역 정의·경계·포털 데이터를 사용한다. 확인한 627 `fieldinfo` 포털 XML 7개에는 포털 59개, `pos` 속성 36개, 경계 점 250개가 있다. 원본 DB의 토너먼트 시작점 행은 이 자료에서 확인되지 않았다. [580 반환 열](../580server2/Database.md#구역-정의-결과-행) · [구역과 포털 추출](Database-seeds.md#초기-데이터로-쓸-수-있는-항목)

580 `PqNewCharacter` 처리 `0x00558480`은 `AddCharacter`에 **TownCode 4097, FieldCode 32896, XYZ (0, 0, 30)**을 넣는다. `GetCharacterInfo` 결과의 FieldCode와 XYZ는 `0x0052F0E0`에서 캐릭터 객체 `+96/+100/+104/+108`에 들어간다. `0x00532760`은 저장 시 `SetCharacterStartPos`를 호출한다.

627은 `PrSelectCharacter → 0x00D0A87A → 0x0059F080 → 0x0059E23E → 0x004B2701`에서 `CharacterInfo`의 FieldCode와 XYZ를 로컬 캐릭터 상태로 옮긴다. 같은 루틴의 두 조건에서 필드와 좌표가 다시 설정된다.

| 627 분기 | 로컬 캐릭터 상태에 기록하는 값 | 근거 |
| --- | --- | --- |
| `CoexTownClosed`가 참이고 저장된 TownCode와 FieldCode 상위 16비트가 모두 4097 | TownCode 4098, FieldCode `0x00008181`, XYZ `(875.75, 543.25, 19.040001)` | 명령어 `0x0059E5D1`에 FieldCode 즉시값. 배포된 `Raycity.0m` 설정은 `false` |
| FieldCode 상위 16비트가 `d1`이고 캐릭터 레벨이 15 미만 | FieldCode의 상위 16비트는 `kr` 코드, 하위 16비트는 0. XYZ `(0.4, 13, 21.4)` | 레벨은 명령어 `0x004B27BF`에서 `CharacterInfo +0x28`을 읽어 상태 `+0x34`에 복사. `0x0059E6F6`에서 `kr` 조회, `0x0059E72C`에서 16비트 시프트 |

두 FieldCode는 디컴파일에서 일부 비트가 빠져 PE 명령어로 재확인했다. 이 좌표들은 클라이언트의 조건부 저장 위치이며 627 원본 서버의 신규 캐릭터 기본값은 확인되지 않았다. 627의 필드 입장 요청 생성 경로 세 곳은 같은 XYZ 구조를 쓰고 그중 두 곳은 현재 클라이언트 위치 상태를 읽는다. [배포 설정](resources/loose/Raycity.content.xml) · [필드 입장 경로](Protocol.md#캐릭터-선택채널필드-입장)

## 580 의사코드 보강

최초 580 집계에서 IDA가 라이브러리·썽크로 표시해 건너뛴 1,809개를 같은 IDA/Hex-Rays 엔진으로 다시 실행했다. **1,802개 성공, 7개 실패**였다. 앞서 복구한 4개가 포함된 기존 67,138개와 합하면 580 고유 EXE에 대해 68,947개 중 **68,940개**의 의사코드가 있다. 실패는 EXE마다 하나인 `_pre_c_init`이며, 7개 모두 함수 전체의 명령어와 바이트를 저장했다. GameServer와 CenterServer는 별도 `re_tools` 세션으로 재시도했고 Hex-Rays가 각각 `0x007337A9`, `0x0045A5A6`에서 `Decompilation failed`를 반환했다. 오류 메시지에서 구체적인 원인은 확인되지 않았다. `sha1.dll`은 기존 관리 코드 IL·의사코드와 네이티브 export 분석을 유지했다. [모듈별 의사코드 보강 자료](static-audit/580-supplemental) · [갱신 집계](static-audit/580-supplemental/coverage.json) · [실패 함수 디스어셈블리](static-audit/580-supplemental/crt-assembly.json) · [sha1.dll 분석](../580server2/evidence/sha1)

## 627 전체 호환성에 남은 근거

로그인 추가 문자열을 전역 xref까지 추적하고 성공 응답의 시간대 바이트를 627 전용 통지와 연결했다. 첫 차량 설정 XML의 수신 및 장식 화면 적용, 신규 캐릭터의 48개 장비 슬롯, 580 기동 DB 로더의 데이터 제약도 확인했다. 공통 패킷 자동 대조에서 수신 단서가 있는 260건을 뽑고 이번에 직접 확인한 필드 차이 5개를 재검토 결과에 기록했다. [구현 전 정적 분석](Implementation-readiness.md) · [수신 지점 기준 대조표](static-audit/implementation-readiness/common-packet-review-queue.csv)

현재 정적 자료로 627이 보관하는 캐시·패킷 구조와 580이 호출하는 DB 계약을 확인할 수 있다. 627 원본 서버·DB는 분석 자료에서 확인되지 않았다. 계정 상태, 캐릭터·차량 소유권, 서버의 판정과 보상 규칙, 프로시저 내부 트랜잭션은 서버 쪽 증거가 필요한 항목이다. `Data` 아카이브 멤버는 전체를 추출했으며, 각 리소스의 게임 내 동작 해석은 리소스 종류별로 증거 범위가 다르다. 627 송수신의 런타임 호환성, 캐릭터 선택 후 필드에서의 이동, 이벤트·레이스·상점 동작은 이 정적 분석에서 검증하지 않았다. [검증 기준](README.md#627-호환성-검증-기준) · [리소스별 검증 범위](Resources.md)
