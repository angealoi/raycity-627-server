# 627 한국판 리소스 구조

## 시작 설정과 배포 인덱스

`Raycity.exe`에서 시작 루틴 `0x005026B8`이 `Raycity.0m`을 읽은 뒤 `config.xml`을 찾는다. `Raycity.0m` 데이터는 `0x0040AA24`에서 읽고 `VirtualSSP` 객체를 거쳐 `0x0040BA87`에 전달한다. 원본 `Raycity.0m`의 압축을 해제하면 6,606바이트가 나온다. 바깥 객체의 ID는 `0x1AD5047F`이며 복원된 한국판 등록부 `0x01053BF9`에서 `StartupInfo`로 확인했다. 오프셋 14에 시작하는 바이너리 XML 트리를 끝까지 읽어 `content` 아래 기능 플래그와 `server`, `server_qa` 노드를 추출했다. [시작 설정 XML](resources/loose/Raycity.content.xml) · [한국판 REA 근거](re-tools-kr-evidence.json)

분배·검증 경로의 `0x0070B977`과 `0x007101F5`는 `FileInfo.0m`을 참조한다. 여기서 추출한 바이너리 XML의 430개 파일 항목을 배포 트리와 대조했고, 상대경로와 크기 430개가 모두 일치했다. 매니페스트 자체의 해시 필드 계산식까지 대조하지는 않았다. [파일 인덱스 XML](resources/loose/FileInfo.xml) · [경로와 크기 대조](resources/loose/fileinfo-join.json)

## Data 아카이브

`re_tools`로 실제 `gamedata.jmd`, `loginstage.jmd`를 열어 멤버 처리를 확인한 뒤, 같은 로컬 JMD 리더를 사용해 전체 배치를 돌렸다. JMD 2,439개의 헤더를 검증하고 103,430개 멤버, 6,117,735,644바이트를 추출했다. 추출 경로와 파일 크기를 전수 재검증했다. [JMD 전체 목록](resources/jmd-members.ndjson) · [검증 집계](resources/verified-extraction.json) · [추출 트리](resources/extracted)

| 영역 | 확인된 내용 |
| --- | --- |
| `Data/ui/loginstage.jmd` | 로그인 배경, 채널 목록 그림, 계절 설정을 포함한 27개 멤버. 한국판 UI 루틴 `0x006FD507`, `0x007113FF`에서 `loginstage` 문자열을 참조한다. |
| `Data/etc/gamedata.jmd` | `tutorial.xml`, `tutorial_car.xml`, `raceitem.xml`, `stats.xml` 등 게임 설정 14개. |
| `Data/etc/gameguide.jmd` | 퀘스트·튜토리얼 Lua 바이트코드 21개 및 `boot.xml`, `script.xml`. `FFFF` 접두사를 제거한 Lua 5.1 청크를 별도로 저장했다. |
| `Data/fieldinfo/kr.jmd` | 멤버 578개. 지역 필드 정보와 `trafficdata.0m`을 포함한다. |
| `Data/field`, `Data/car`, `Data/person`, `Data/track` | 필드 2,009개 JMD, 차량 248개, 캐릭터 5개, 트랙 1개. 직렬화 객체·텍스처·XML의 실제 위치를 멤버 인덱스에 보존했다. |
| `Data/etc/traffic.jmd` | `road_kr.bin`과 `road_n1.bin`. 두 파일 모두 580 RaceAgent 배포본과 바이트 차이가 있다. |

안쪽 `.0m` 35,338개를 분류했다. 35,176개는 오프셋 0에서 객체 헤더 `AA 47`로 시작한다. 이 헤더 다음의 32비트 형식 ID와 참조 번호를 한국판 `0x0040BADD`가 처리하고, `BB 47`은 앞서 읽은 참조 번호를 조회한다. `j2m_xref.0m` 16개는 4바이트 선두 값 뒤에 같은 객체 헤더가 있으며, 첫 형식 ID는 `ReXRefObj`다. 나머지는 Lua 바이트코드 21개, Ogg 2개, Lua 소스 1개, 구조가 미확정인 `Data/ai/ai.jmd` 멤버 122개다. 별도로 텍스트 XML 6,623개를 파싱했다. [형식·XML 전수 인덱스](resources/serialized-and-xml.ndjson) · [Lua 청크 인덱스](resources/lua-index.json)

`ai.jmd`의 122개 차종 멤버 모두에서 선두 36바이트는 유한한 little-endian `float32` 9개다. 4번째 값에서 1번째 값을 뺀 값이 7번째와 일치하고, 5번째에서 2번째를 뺀 값이 8번째와 일치한다. 6번째와 9번째는 동일하다. 차량의 축별 범위로 보이며, 뒤의 형상과 재질 레코드는 전부 해석하지 않았다. [122개 헤더 및 SHA-256](resources/ai-model-prefixes.json)

JMD 바깥의 `Data/movie` 영상 26개는 Ogg 페이지 경계를 모두 읽었고 Theora 스트림을 확인했다. `DataSub`의 PNG도 61개 모두 끝까지 읽고 각 청크 CRC와 해상도를 검증했다. 경로별로 `news` 56개, `loadingImage` 4개, `AD` 1개다. 한국판 코드에 `DataSub/news` 참조 `0x0058C8C6`, `DataSub/loadingImage` 참조 `0x00C6F9A0` 외 여러 곳, `DataSub/AD` 참조 `0x004EC546`, 영상 이름 `saver_op` 참조 `0x008F8214`와 `0x008F868D`가 있다. 개별 배너가 표시되는 조건은 확인하지 않았다. [느슨한 미디어 파일 87개](resources/loose-media.json)

| ID | 한국판 등록 클래스 | 헤더가 시작점인 멤버 수 |
| --- | --- | ---: |
| `0x0FDB0347` | `ReCarData` | 31,993 |
| `0x184B042C` | `MoFieldInfo` | 1,168 |
| `0x0A2202A0` | `MoField` | 967 |
| `0x0E07033C` | `Relement` | 249 |
| `0x10BD0370` | `RaceTrack` | 233 |
| `0x1DBB04B7` | `CharSequence` | 193 |
| `0x0D99032E` | `RePerson` | 152 |
| `0x037B0175` | `ReFx` | 96 |
| `0x10D40382` | `ReTriList` | 66 |
| `0x1D870492` | `TreeGeomData` | 45 |
| `0x10EF0378` | `RoadGraph` | 11 |
| `0x19540439` | `TrafficData` | 3 |

위 12종과 `ReXRefObj`, `StartupInfo`는 원본 한국판에서 복원한 등록 스텁, 클래스명과 RTTI로 교차 검증했다. 각 클래스의 객체 읽기 함수도 연결했다. 예를 들어 `ReCarData`는 `0x00E1D58B`에서 태그별 여러 배열과 하위 객체를 읽는다. `MoFieldInfo`의 `0x00E4D7CA`는 세 가지 레코드 배열을 구성한 뒤 객체 목록을 읽고, `TrafficData`의 `0x00F298EC`는 연속한 배열·구조와 두 후속 값을 읽는다. 개별 객체 본문의 모든 좌표·메시·차량 파라미터와 Lua의 동작까지 복원된 상태는 아니다. [클래스 등록 주소·팩토리·읽기 함수](resources/kr-object-types.json) · [리소스 판독기 의사코드](re-tools-kr-evidence.json)

`MoFieldInfo` 첫 배열의 차량 배치점 3,688개에서 XYZ, 방향 행렬과 요구 레벨을 추출했다. 선릉역의 두 입장 시험에서 실제 차량 XY가 아카이브에 기록된 배치점과 일치했다. [차량 배치점과 DB 타일 대조](Vehicle-placement.md)

## DataSub와 580 서버의 캐시 갱신

`DataSub/dataNN.0m` 20개에는 ID `00`, `02–14`, `16–21`가 들어 있다. 파일 구조는 `u32 컨테이너 길이`, `53 03`, `u32 평문 Adler-32`, `u32 키 시드`, `u32 압축 해제 길이`, XOR로 감싼 zlib 스트림이다. 20개 모두 외부·내부 길이, zlib 스트림 끝, 초기값 0인 Adler-32가 일치했다. 루트의 `FileInfo.0m`, `Raycity.0m`을 포함한 바깥 `.0m`은 총 22개다. [해시·길이·출력 파일 인덱스](resources/loose/zero-m-index.json) · [디코더](tools/decode_resources.py)

20개 캐시의 레코드 또는 내장 파일을 마지막 바이트까지 파싱했다. 신규 10개는 JSON으로 내보냈고, 레코드 중 의미가 확정되지 않은 필드는 원본 순서대로 보존했다. [추출 결과와 읽기·쓰기 주소](static-audit/caches/manifest.json) · [정적 분석 보강 보고서](Static-audit.md)

| 캐시 | 검증 수준 |
| --- | --- |
| `09` | 키/값 UTF-16 문자열 4,939쌍을 끝까지 읽었다. [문자열](resources/loose/DataSub/data09.strings.json) |
| `19` | 내장 파일 5개를 끝까지 읽었다. 이벤트 관련 Lua 5.1 청크 4개와 `gameserver.xml`을 추출했다. [내장 파일](resources/loose/DataSub/data19.files) |
| `03, 05, 10, 11, 13, 14, 17, 18` | 강화, 옵션, 재활용, 스킬, 이름·채팅 필터, 구역·포털, 기본 장비, 차량 표시명에 각각 연결된다. 바이트 끝까지 읽었고 SQL 조회와 겹치는 데이터를 CSV로 정리했다. [DB 시드 보고서](Database-seeds.md) |
| `00, 02, 04, 08` | 빙고 카드 850개, 교환 정의 72개, 아이템 정의 15,015개, 상품 정의 7,244개와 하위 객체를 내보냈다. [캐시별 JSON](static-audit/caches) |
| `06, 07, 12, 16, 20, 21` | 지역 25개와 구역 1,081개, 세트 1,078개, 변환 7,926개, 퀘스트 NPC 99개, 라이벌 44개, 미션 보상 33개와 하위 레코드를 내보냈다. [캐시별 JSON](static-audit/caches) |

JMD의 21개와 `DataSub/data19`의 4개를 합친 Lua 5.1 청크 25개를 끝까지 역어셈블했다. 4,424개 명령어 워드의 opcode, 피연산자, 상수, 점프 타깃, 서브함수를 JSON에 저장했다. 복원 결과는 바이트코드 기준이다. [Lua 역어셈블 인덱스](resources/lua-disassembly-index.json) · [Lua 5.1 로더 원본](https://www.lua.org/source/5.1/lundump.c.html) · [Lua 5.1 명령어 정의](https://www.lua.org/source/5.1/lopcodes.h.html)

한국판 `0x004F105A`는 `DataSub\data%02d.0m`을 열고 선두 4바이트를 건너뛴 뒤 나머지 컨테이너에 초기값 0의 Adler-32를 적용한다. 이 값은 압축 컨테이너 바깥의 파일 비교용 해시이며, 컨테이너 헤더에 든 평문 검사값과 적용 범위가 다르다. 초기 상태 루틴 `0x00D0AA74`는 이 캐시 객체들의 해시를 가져와 첫 요청에 넣는다. `0x00D09C86`는 상태 258에서 각 캐시 ID를 분배한다. 분기 목록 20개가 배포된 파일 목록과 정확히 일치한다. `0x004F11B0`은 수신 조각을 이어 붙이고 단계 2에서 해시를 갱신한 뒤 길이와 컨테이너를 파일에 기록한다.

캐시별 첫 요청 내 직렬화 슬롯, 실제 전송 순번, 수신 분기, 컨테이너 해시와 평문 해시를 함께 저장했다. 일부 캐시는 ID와 직렬화 슬롯 번호가 다르다. [DataSub 20개와 패킷 연결표](resources/kr-cache-protocol.json)

580 GameServer `0x0045F2C0`은 `PcUpdateCacheData`(`0x39260664`)로 캐시 ID와 단계, 길이를 앞에 붙인 바이트 버퍼를 보낸다. 조각 상한은 `0xF000`바이트이며 첫 조각은 0, 중간 조각은 1, 마지막 또는 단일 조각은 2다. 580 송신 `0x0041D090`과 실제 한국판 수신 `0x00442D57`의 상위 패킷 순서가 같다. 580이 생성하는 캐시 본문의 모든 레코드를 627이 동일하게 해석하는지는 별도 문제로 남는다. [한국판 REA 근거](re-tools-kr-evidence.json) · [580 캐시 디컴파일](re-tools-cache-evidence.json)

## 580 배포 파일과 바이트 대조

같은 basename의 XML·BIN·0m을 28쌍 대조했다. 동일한 것은 6쌍이며 고유 리소스로는 두 개다.

- 한국판 `Data/etc/gamedata.jmd/tutorial.xml`과 `GS`, `GS2`, `GS3/tutorial.xml`은 각각 15,102바이트로 동일하다.
- 한국판 `Data/fieldinfo/kr.jmd/trafficdata.0m`과 `TA`, `TA2`, `TA3/kr/trafficdata.0m`은 각각 7,165,376바이트로 동일하다.
- `road_kr.bin`은 한국판 7,036,263바이트와 580 7,037,475바이트, `road_n1.bin`은 각각 1,461,690과 1,000,718바이트다. `mov_chat.xml`, `aicarta.xml`, `boot.0m`도 바이트가 다르다. [전체 SHA-256 대조](resources/same-name-vs-580.json)
