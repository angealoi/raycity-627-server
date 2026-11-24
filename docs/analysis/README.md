# RayCity 627 한국판 원본 분석

대상은 `627 original clients/RayCity/Raycity.exe`, 비교 대상은 기존 `580server`의 7개 고유 서버 모듈이다. 원본 `Raycity.exe`의 SHA-256은 `f8d77d9d34b36b321e740fefde69743a5fc311dcfd5ef52c16c9f27f7e547a12`이며, 앞서 분석한 `client/627_Raycity_kr.exe`와 동일하다. 이번 분석에서 원본을 변경하지 않았다.

## 627 호환성 검증 기준

목표는 580 서버를 기반으로 위 한국판 627 원본 클라이언트의 기능 전반이 동작하도록 하는 것이다. 접속·로그인·캐릭터 선택·필드 진입은 첫 통합 검증이다. 새 계정과 기존 계정, 캐릭터 생성, 재접속, 서버 재시작 후 데이터 보존을 확인한다. 이어 필드 이동·교통, 미션·퀘스트·보상, 차량·아이템·스킬, 멀티플레이·레이스, 채팅·친구·길드, 상점·경매·이벤트를 서비스별로 검증한다. 627 등록부에만 있는 57개 이름도 실제 사용 경로와 기능에 대응시킨다. 등록이 같아도 메시지의 분기형 필드와 서버 상태 전이는 각각 확인한다.

확인한 배포 폴더에는 580 서버 EXE와 627 클라이언트가 있다. 627 서버 소스·바이너리나 DB 덤프는 확인하지 못했다. 두 버전의 로그인 본문 차이는 입출력 함수에서 확인했으며, 실제 627 접속과 필드 진입은 미검증 상태다. [서버 구성](../580server2/XML-and-services.md) · [패킷 차이](Protocol.md) · [기동에 필요한 DB 데이터](Database-seeds.md)

## EXE 언팩과 디컴파일

기본 자동 언팩은 대상 보호기와 맞지 않았다. 오프라인 Speakeasy 에뮬레이션이 보호 로더를 실행해 이미지 영역을 복원했다. `0x00401000`부터의 약 12.4MiB 영역에서 원본 디스크 매핑과 12,362,702바이트가 달라졌고, 복원 이미지에서 정상 x86 함수와 패킷 RTTI를 확인했다. 후반에 에뮬레이터의 가상 주소 `0xF0002070`를 읽으면서 예외가 발생했고, 보호 로더는 `Protection Error 253`을 표시하는 경로로 종료했다. 이 종료 이후 게임 프로세스와 서버 접속은 확인되지 않았다.

메모리 스냅샷을 원래 가상 주소를 유지한 14,519,808바이트 분석용 PE로 재구성하고 `re_tools`의 IDA로 열어 핵심 함수를 디컴파일했다. 실제 OEP와 IAT 복구는 미완료여서 실행용 이미지 검증은 하지 않았다. 일부 외부 호출은 디컴파일에 주소로 남는다. [분석용 PE](executable/Raycity627KR-analysis.pe) · [복원 검증 및 해시](executable/Raycity627KR-analysis.json) · [오프라인 실행 증거](executable/speakeasy-optimized.json) · [한국판 REA 증거](re-tools-kr-evidence.json)

전체 IDA 인벤토리 36,613개에 모두 의사코드가 있다. 첫 일괄 패스에서 36,435개를 얻었고, 처음 실패했던 3개와 처음 제외했던 175개를 추가했다. 최종 집계는 36,613개 반환, 실패 0개, 제외 0개다. 예외 처리 종료 루틴 2개는 Hex-Rays 스택 경고가 있어 해당 레코드에 원본 명령어도 저장했다. [함수 집계](evidence/Raycity627KR-recovered/decompilation.json) · [함수 목록](evidence/Raycity627KR-recovered/functions.json) · [전체 의사코드](evidence/Raycity627KR-recovered/pseudocode.ndjson.gz)

### 처음 실패한 3개 함수

세 함수는 분석 PE의 `0x0116F950`에 저장된 내장 DLL `shzip.dll`에 속한다. 처음에는 바깥 EXE 주소로 코드를 해석해 DLL 자체의 이미지 베이스 `0x10000000`을 참조하는 점프 테이블을 매핑할 수 없었다. 내장 PE의 73,728바이트를 그대로 분리해 새로운 `re_tools` IDA 세션의 입력으로 사용했다. 해당 점프 테이블의 엔트리가 DLL의 코드 섹션을 가리키는 것을 검증하고 세 함수의 의사코드를 얻었다. [첫 패스 오류](re-tools-kr-evidence.json) · [주소 매핑 및 검증](evidence/Raycity627KR-recovered/embedded/retry-summary.json) · [새 IDA 세션 근거](evidence/Raycity627KR-recovered/embedded/re-tools-retry.json)

| 바깥 PE의 저장 주소 | DLL 내부 분석 주소 | 확인한 기능 |
| --- | --- | --- |
| `0x01172F2A` | `0x100035DA` | 압축 해제 상태 머신. 헤더, 데이터 검사값, 오류 상태 분기. [의사코드](evidence/Raycity627KR-recovered/embedded/0x01172F2A.pseudocode.txt) |
| `0x01174D90` | `0x10005440` | 메모리 복사 루틴. 원본과 대상 범위가 겹칠 때 역방향으로 복사한다. [의사코드](evidence/Raycity627KR-recovered/embedded/0x01174D90.pseudocode.txt) |
| `0x01178240` | `0x100088F0` | 별도로 존재하는 두 번째 메모리 복사 루틴. 범위 중첩 처리가 있다. [의사코드](evidence/Raycity627KR-recovered/embedded/0x01178240.pseudocode.txt) |

전체 의사코드 인덱스는 기존 검색을 위해 바깥 PE 주소를 유지한다. 복구된 세 레코드의 `pseudocode_origin`에 의사코드가 사용하는 DLL 주소와 해시로 식별할 수 있는 REA 증거를 기록했다.

### 처음 제외했던 라이브러리·썽크 175개

580 서버 분석에서 재사용한 일괄 스크립트는 IDA가 `FUNC_LIB` 또는 `FUNC_THUNK`로 표시한 함수를 건너뛰었다. 원본 명령어 기준으로 다른 주소로 전달하는 점프 썽크 170개와 예외 처리 보조 함수 5개였다. 한국판 분석에서는 이 필터를 해제했다. 새 `re_tools` IDA 세션으로 175개를 요청해 바깥 PE에서 171개, 내장 `shzip.dll` 세션에서 남은 4개의 의사코드를 얻었다. 썽크의 의사코드는 전달 동작을 보여 주며, 일부 간접 호출의 최종 대상 심볼은 복원 이미지에서 확인되지 않는다. [175개 재시도 증거](evidence/Raycity627KR-recovered/library-thunk-retry.json)

## 580과 패킷 비교

**로그인 메시지에 양방향 차이가 있다.** `PqUserLogin`에서 627 한국판은 길이가 붙은 바이트 문자열 두 개와 후반 UTF-16 문자열 한 개를 더 보낸다. `PrUserLogin`의 0이 아닌 결과 분기에서 한국판은 마지막에 1바이트를 더 읽는다. 첫 서버 응답 `PcFirstAccept`, 캐릭터 선택 요청, 필드 입장 요청·응답은 대응하는 상위 구조를 확인했다. [첫 접속부터 필드 입장까지](Protocol.md)

627 한국판 등록부에서 패킷 1,027개의 읽기·쓰기 주소를 확인했다. 580과 이름·opcode가 일치하는 것은 970개로, 같은 opcode에서도 로그인처럼 본문이 다를 수 있다. [패킷 CSV](protocol/kr-vs-580-packets.csv) · [함수·모듈별 비교 JSON](protocol/kr-vs-580-packets.json) · [집계와 단독 이름 목록](protocol/kr-comparison-counts.json)

## Data, DataSub, 0m

JMD 2,439개에서 멤버 103,430개를 모두 추출했고, 안쪽 `.0m` 35,338개의 형식과 XML 6,623개를 분류·파싱했다. 바깥 `.0m` 22개 중 `DataSub` 캐시 20개를 첫 요청의 해시 위치와 수신 갱신 함수까지 연결했다. 580과 바이트가 같은 `tutorial.xml`, `trafficdata.0m`을 확인했고, 도로 그래프 두 파일은 달랐다. [리소스 구조와 서버 연결](Resources.md) · [전체 추출 목록](resources/jmd-members.ndjson) · [캐시와 패킷 연결표](resources/kr-cache-protocol.json)

## 580 DB 시드 후보

627 캐시 9종을 580 GameServer의 조회 경로에 대조해 DB 초기 데이터 후보를 CSV로 저장했다. 문자열 4,939쌍, 구역 10개와 경계 꼭짓점 109개, 차량 클래스 10개와 표시명 223행, 스킬 정의 146개와 인스턴스 712행이 포함된다. 프로시저의 반환 순서, 서버가 가공한 필드, 캐시에서 확인하지 못한 계정 데이터와 스폰 좌표를 보고서에 정리했다. [DB 시드 보고서](Database-seeds.md) · [파일 및 행 수](db-seeds/manifest.json)

## 정적 분석 보강

627 패킷 1,027개의 사용처를 정리하고, 580과 이름이 겹치지 않는 57개의 목록을 저장했다. GameServer의 기동·로그인·캐릭터·필드 경계를 SQL 래퍼까지 추적했다. 추가 캐시 10종을 파싱해 `DataSub` 20종을 모두 마지막 바이트까지 읽었으며, 아이템 정의 15,015개와 상품 정의 7,244개를 포함한다. 580 EXE는 제외 함수 재시도를 합해 68,947개 중 68,940개의 의사코드를 확보했다. [보강 보고서](Static-audit.md) · [분석 집계](static-audit/static-index-counts.json)

`GetItemList` 반환 25열과 아이템 캐시, 580의 DB 위치·토너먼트 위치·627의 조건부 위치, 공통 패킷 970개의 중첩·조건부 I/O를 추가 대조했다. [아이템 반환 계약](Static-audit.md#getitemlist-반환-25열과-data04) · [스폰과 초기 좌표](Static-audit.md#구역-시작점과-캐릭터-초기-위치) · [공통 패킷](Protocol.md#중첩-객체와-조건부-필드)

627 전용 패킷 57개를 10개 기능으로 연결하고 클라이언트 처리기, 송신 경로, 대응하는 580 DB 계약을 정리했다. [전용 기능 분석](KR-only-workflows.md) · [57개 대조표](static-audit/627-only-workflows/packets.csv)

## 구현 전 확인한 계약

로그인 필드의 출처와 시간대 갱신, `FirstCar` XML에서 장식 화면까지의 경로, 신규 캐릭터 48개 장비 슬롯, 580 기동 DB의 반환 조건을 정리했다. 실제 수신 단서가 있는 공통 패킷 비교 260건과 그중 수동 확인한 필드 차이도 기록했다. [구현 전 정적 분석](Implementation-readiness.md) · [re_tools 증거](static-audit/re-tools-implementation-readiness.json)

CenterServer의 에이전트 목록에서 627의 TCP 연결, `PqLoginAgent`, `PrLoginAgent`를 거쳐 게임 요청 경로가 등록되는 흐름을 추적했다. 580 다섯 에이전트가 성공 응답에 싣는 178개 항목 모두를 627 등록부와 대조했다. [에이전트 로그인](Agent-login.md) · [178개 대조표](static-audit/agent-login/advertised-opcodes.csv)

추가로 제공된 590 패키지의 GameServer·CenterServer는 580과 바이트가 같고 서버 코드 차이는 RaceAgent 파일 쓰기 함수에만 있었다. 590 DB 백업 7개를 오프라인으로 읽어 580 호출 계약에 연결하고, 590·627 캐시 차이를 반영해 남은 분석 범위를 다시 잡았다. [590 패키지와 수정된 범위](590-reference.md)

590 README의 기능과 옵션은 627 시작 설정·데이터, 서버 처리기, SQL 본문에서 각각 확인했다. 그대로 쓸 수 있는 파일, 재사용 가능한 처리 경로, 627에서 추가해야 할 동작은 기능별 표에 기록했다. [590 README 기능별 호환성](590-feature-compatibility.md)
