# RayCity 627 한국 클라이언트와 580 서버 비교

지정된 `627_Raycity_kr.exe`는 627 한국판 파일 버전과 보호 로더를 확인했다. 580 서버에서 읽을 수 있었던 패킷 클래스와 게임 본체 코드는 이 한국판의 디스크 이미지에서 확인하지 못했다. 한국판의 직접 접속 호환 여부는 보류한다.

로컬의 627 태국판 참조 사본은 게임 코드와 RTTI가 보여 580 서버와 패킷 단위로 대조할 수 있었다. 해당 참조 사본은 580과 TCP 프레임과 이름 기반 opcode 규칙을 공유하지만, 같은 ID를 사용하는 `PqUserLogin`의 필드 순서가 다르다. 이 결과는 태국판과 580 서버의 비교에 해당한다.

태국판 패킷 클래스 1,023행 중 580과 이름이 같은 클래스는 964개, 이름과 opcode가 모두 일치하는 항목은 956개다. 태국판 함수 의사코드는 34,997개이며 디컴파일 실패 6개와 라이브러리·thunk 413개가 집계에 포함된다.

## 결과 파일

| 파일 | 내용 |
| --- | --- |
| [한국판 정적 분석](KR-static-analysis.md) | 정확한 대상의 해시, PE, 파일 버전, 보호 로더, TLS, import와 직접 비교 범위 |
| [태국판 참조 비교](TH-vs-580.md) | 580과 공유하는 TCP 프레임, 첫 패킷, 로그인, 캐릭터 선택, 필드 입장의 차이 |
| [핵심 패킷 JSON](catalogs/critical-packets.json) | 한국판 디스크 검색 결과, 태국판 직렬화 주소, 580 서버 직렬화·핸들러 주소 |
| [전체 패킷 비교 CSV](catalogs/th-vs-580-packets.csv) · [JSON](catalogs/th-vs-580-packets.json) | 태국판과 580 서버의 동일 이름·opcode·송수신 함수 대조 |
| [평문 이름 검색](catalogs/raw-name-scan.json) · [집계 JSON](catalogs/comparison-counts.json) | 한국판과 태국판의 파일 바이트 검색 및 등록 비교 집계 |
| [한국판 의사코드](evidence/Raycity627KR/pseudocode.ndjson.gz) · [태국판 의사코드](evidence/Raycity627TH-reference/pseudocode.ndjson.gz) | IDA가 정적으로 인식한 함수와 반환된 의사코드 |
| [한국판 REA 번들](evidence/re-tools-627KR.json) · [태국판 REA 번들](evidence/re-tools-627TH-reference.json) | PE 관찰과 주요 함수의 `re_tools` 분석. 같은 세션에 보존된 580 근거 포함 |

함수 주소는 각 PE의 기본 이미지 베이스 기준 VA다. 비교 카탈로그는 원본 파일과 IDA 인벤토리의 SHA-256이 일치하는지 확인한 뒤 작성했다. 서버 실행이나 클라이언트 접속 관찰을 포함하지 않은 오프라인 정적 결과다.
