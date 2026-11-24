# 627 한국 클라이언트 정적 분석

대상은 `client/627_Raycity_kr.exe`, SHA-256은 `f8d77d9d34b36b321e740fefde69743a5fc311dcfd5ef52c16c9f27f7e547a12`이다. x86 PE32이며 Windows 파일 버전 리소스는 `1, 627, 0, 1`, 제품명은 `Raycity Client`, 회사명은 `J2M Inc.`다. `re_tools`의 PE 인증서 분석에서 `EA Seoul Studio LLC` 인증서가 포함된 PKCS#7 레코드를 확인했다. 서명의 현재 신뢰 상태는 별도 검증이 필요하다. [REA 근거](evidence/re-tools-627KR.json)

## 진입점과 파일 구조

| 관찰 | 확인한 내용 |
| --- | --- |
| 진입점 | `0x00401000`의 `push 0x0155C001 → call 0x0040100B → ret`. `0x0040100B`도 `ret`이라 호출에서 돌아온 뒤 스택에 올린 `0x0155C001`의 로더로 제어가 넘어간다. |
| 첫 번째 섹션 | 이름 없음, RVA `0x1000`, 디스크 3,755,008바이트, 메모리 크기 12,980,224바이트. 엔트로피가 8에 가까움. |
| 보호 시그니처 | Detect It Easy가 `ASProtect (1.23–2.56)`와 `NTkrnl Protector`를 지목했다. 시그니처 탐지 결과만으로 정확한 제품 버전과 적용 순서를 확정할 수 없다. |
| TLS | 헤더가 가리키는 배열의 처음 8개 값이 모두 기본 이미지 주소 범위 밖이다. IDA가 만든 `TlsCallback_*` 라벨을 실제 콜백 또는 게임 함수 목록으로 채택하지 않았다. |
| 리소스 | `.rsrc`의 선언 범위 전체가 디스크 바이트에 매핑되지 않는다. 일반 리소스 열거가 이 범위에서 중단됐고, 평문 매니페스트와 파일 버전은 별도로 읽을 수 있었다. |
| 네트워크 import | `WS2_32.dll` ordinal 20을 IDA가 `sendto`로 해석했다. `WININET.dll`에는 `HttpSendRequestExA`가 보인다. 이 import 정보만으로 실제 게임 세션의 전송 경로나 패킷 구조를 판단할 수 없다. |

정적 IDA 패스가 인식한 함수 항목은 24개였고, 의사코드는 23개 항목에서 생성됐다. TLS 후보에서 자동으로 붙은 항목이 포함돼 있으므로 이 집계를 클라이언트 본체의 함수 수로 해석할 수 없다. 진입점의 제어 흐름은 바이트와 디스어셈블리로 확인했다. [진입점 디스어셈블리](evidence/Raycity627KR/entry-disassembly.txt) · [섹션과 TLS 근거](catalogs/pe-layout.json) · [Microsoft PE 형식](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format)

## 580 서버와 직접 비교한 범위

580 서버는 7개 EXE에서 `SG\REV_6381_110729` CodeView 빌드 경로가 확인됐고, CenterServer의 `info_client.xml`에는 버전 `580`이 들어 있다. 한국 클라이언트의 파일 버전 리소스는 `627`이지만, 이 값이 로그인 시 송신하는 버전 값인지 확인하려면 클라이언트 본체의 직렬화 코드나 패킷 캡처가 필요하다. 파일 버전 값과 네트워크 필드는 별개의 근거다. [580 빌드 정보](../580server2/catalogs/build-identities.json) · [580 프로토콜](../580server2/Protocol.md)

580 서버의 패킷 클래스 이름 1,086개를 기준으로 한국판 디스크 바이트에서 ASCII·UTF-16LE 이름과 MSVC RTTI 패턴을 검색했고, 일치 항목은 0개였다. 580 서버 쪽의 `PqFirstPacket`, `PqUserLogin`, `PqSelectCharacter`, `PqEnterField` ID와 핸들러는 확인했다. 한국판의 메시지 ID, 랩 상태, 필드 순서, 인증 흐름을 대조하려면 게임 코드가 보이는 자료가 필요하다. [평문 검색 근거](catalogs/raw-name-scan.json) · [핵심 패킷 대조](catalogs/critical-packets.json)

오프라인 정적 분석은 원본의 복사본으로 진행했다. 로컬 `Downloads/DEV`의 이름 검색에서 한국판의 평문 사본을 찾지 못했다. 같은 번호의 태국판 비교는 별도 빌드의 코드 근거로 취급한다.
