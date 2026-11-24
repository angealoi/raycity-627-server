# RayCity 580 서버 정적 분석

`580server`에서 SHA-256으로 중복을 확인한 뒤 고유 EXE 7종과 `sha1.dll` 1종을 분석했다. CenterServer부터 `re_tools`의 REA·IDA로 주요 루틴을 확인하고, 같은 IDA 엔진으로 전체 함수 인덱스와 의사코드를 내보냈다. DLL의 CLR 코드와 네이티브 export는 별도로 분석했다. 모든 주소는 해당 파일을 기본 이미지 베이스에 매핑했을 때의 VA다.

## 결과 파일

| 파일 | 내용 |
| --- | --- |
| [XML과 서버 구성](XML-and-services.md) | 설정 파일 입력 경로, 인스턴스, 센터 등록, 서버 간 메시지, 지역별 데이터 |
| [네트워크와 로그인 흐름](Protocol.md) | TCP 프레이밍, 메시지 ID, 송수신 등록, 로그인부터 필드 입장까지 |
| [호환 DB 명세](Database.md) | SQL Server 연결 역할, 프로시저 이름과 입출력, 직접 참조한 테이블, 복원에 필요한 데이터 |
| [패킷 CSV](catalogs/packet-registry.csv) · [패킷 JSON](catalogs/packet-registry.json) | 바이너리별 ID, 읽기·쓰기 함수, 수신 핸들러, 호출 근거 |
| [수신 등록 그룹](catalogs/dispatch-groups.json) | 바이너리와 등록 함수별 패킷 → 핸들러 매핑 |
| [DB CSV](catalogs/db-procedures.csv) · [DB JSON](catalogs/db-procedures.json) | 프로시저별 인자 타입과 방향, 결과 행 타입, 호출 함수 |
| [XML CSV](catalogs/xml-index.csv) · [XML JSON](catalogs/xml-index.json) | XML 96개 구조와 해시, 바이너리 내 이름, 로더 참조 주소 |
| [직접 SQL](catalogs/sql-literals.json) · [테이블 근거](catalogs/table-candidates.json) | SQL 리터럴과 주소, 테이블명 추출 결과 |
| [함수별 근거](evidence/) · [REA 근거 번들](evidence/re-tools.json) | 원본 해시, PE/CLR 메타데이터, 함수·문자열·RTTI 인덱스와 의사코드 |
| [복구한 의사코드 4개](evidence/recovered-pseudocode.md) | 새 IDA 세션에서 개별 디컴파일한 함수와 VA |
| [PE 빌드 정보](catalogs/build-identities.json) | EXE별 CodeView PDB 경로, GUID, age |
| [한국판 627 호환성 대조](../627-original-analysis/Implementation-readiness.md) | 로그인, 신규 차량 XML과 장비 슬롯, 580 초기화 DB 반환 조건, 방향별 패킷 차이 |

## 분석 범위

| 바이너리 | 의사코드 함수 | 패킷 클래스 행 | 로컬 ID 확인 행 | DB 래퍼 행 |
| --- | ---: | ---: | ---: | ---: |
| CenterServer | 2,763 | 76 | 72 | 13 |
| GameServer | 16,474 | 824 | 816 | 416 |
| AuctionAgent | 8,639 | 97 | 93 | 40 |
| ChatAgent | 7,940 | 113 | 110 | 2 |
| MessengerAgent | 10,130 | 333 | 329 | 64 |
| RaceAgent | 12,581 | 310 | 301 | 56 |
| TrafficAgent | 8,611 | 151 | 147 | 1 |
| **합계** | **67,138** | **1,904** | **1,868** | **592** |

파일별 행에 공용 패킷과 프로시저가 반복된다. 1,076개 고유 opcode와 488개 고유 프로시저 이름을 확인했다. 패킷 클래스 행에는 공용 기반 클래스가 포함된다. 패킷과 수신 콜백이 연결되는 등록 487건을 기록했다. [분석 집계](catalogs/coverage.json)

IDA에서 인식한 EXE 함수 68,947개 중 1,809개는 라이브러리 함수나 thunk로 표시됐다. 최초 일괄 실행에서 `MERR_BADCALL`이 발생한 4개는 새 IDA 세션에서 개별 디컴파일해 각 함수 아카이브에 반영했다. 위 표는 이 단계의 의사코드 67,138개를 집계한다. [복구한 의사코드](evidence/recovered-pseudocode.md)

후속 분석에서 제외했던 1,809개 중 1,802개의 의사코드를 추가했다. 합산 결과는 **68,947개 중 68,940개**다. 나머지 7개는 EXE마다 하나인 `_pre_c_init`이며 함수 전체의 명령어를 저장했다. [추가 의사코드와 집계](../627-original-analysis/static-audit/580-supplemental/coverage.json) · [7개 함수 명령어](../627-original-analysis/static-audit/580-supplemental/crt-assembly.json)

`sha1.dll`에는 [CLR IL](evidence/sha1/managed.il.txt), [관리 코드 의사코드](evidence/sha1/managed.cs.txt), [네이티브 export 디스어셈블리](evidence/sha1/native-exports.disassembly.txt)가 있다.

정적 분석으로 확인한 등록과 호출 관계를 기록했다. 서버 기동, 실제 580 클라이언트 접속, SQL Server 실행과 실제 게임 데이터에 대한 검증은 남아 있다. 패킷 카탈로그의 모든 복합 필드 의미와 프로시저 내부 테이블 정의는 현재 자료로 확정할 수 없다.

## 함수 주소로 의사코드 찾기

`evidence/<바이너리>/pseudocode.ndjson.gz`는 함수 하나당 JSON 한 줄이다. 다음은 `580server2`에서 PowerShell로 CenterServer 초기화 함수를 확인하는 예다.

```powershell
@'
import gzip, json
with gzip.open('evidence/CenterServer/pseudocode.ndjson.gz', 'rt', encoding='utf-8') as stream:
    for line in stream:
        row = json.loads(line)
        if row['address'] == '0x00445E60':
            print(row.get('pseudocode', row['status']))
            break
'@ | py -
```

`tools/ida_inventory.py`는 원본을 임시 디렉터리에 복사해 분석한다. `tools/build_catalogs.py`는 EXE 증거와 XML 원본에서 카탈로그를 재생성한다. XML 카탈로그에는 노드 경로와 속성명만 기록했다.
