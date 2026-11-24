# 에이전트 광고와 로그인 상태 전이

분석에는 보유 중인 580 EXE, 한국판 627에서 복원한 분석용 PE, `re_tools` 의사코드와 기존 등록부만 사용했다. 패킷 형식, 생성·소비 위치, 목록의 opcode를 각각 대조했다. [re_tools 근거](static-audit/re-tools-agent-login.json)

## CenterServer에서 627의 TCP 연결까지

580 CenterServer `0x00432860`은 등록된 에이전트 중 해당 GameServer에 배정된 항목들로 `PcCenterAgentList`를 만든다. GameServer `0x0051E200`은 이 패킷을 `0x00520280`에 연결한다. `0x00520280`은 목록의 항목을 `PcGameAgentList`로 복사하고 최근 목록을 보관한 뒤 사용자 연결들에 전달한다. 새 로그인 경로 `0x005566A0`에서도 조건에 따라 저장된 목록을 전송한다. [센터 및 서비스 구성](../580server2/XML-and-services.md)

`PcGameAgentList`(`0x2BC305B8`)의 본문은 `u32 N` 뒤 아래 레코드 N개다. GameServer 쓰기 `0x0041F8D0 → 0x0041F9B0 → 0x0041BE60`과 627 읽기 `0x00444BA0 → 0x00444BF2 → 0x00441D93`를 대조했다.

| 순서 | 필드 | 한국판에서의 용도 |
| --- | --- | --- |
| 1 | `u32` 코드 유닛 수와 UTF-16 문자열 | `race`, `messenger` 등 에이전트 라벨. |
| 2 | `u32` | 에이전트 항목을 찾는 키. 이후 `PrLoginAgent +24`와 대조한다. |
| 3–4 | `u32` IPv4 주소와 `u16` 포트 | `0x00D058CF → 0x00F12B7B`가 TCP 대상 주소로 사용한다. |

627은 새 항목에 TCP 객체를 만들고 기존 항목은 목록에서 갱신한다. 목록에서 사라진 항목의 연결과 패킷 경로는 `0x00D03CD2`에서 정리한다. 연결 업데이트 `0x00D04C1A`는 TCP 연결 완료와 선택된 캐릭터 상태를 관찰한 경로에서 `0x00D03B56`으로 `PqLoginAgent`를 만든다. `0x00D03F22`에도 보유한 에이전트 연결을 순회하며 같은 빌더를 호출하는 경로가 있다.

## 요청과 응답의 바이트 순서

아래 문자열 길이는 UTF-16 코드 유닛 수다. `+N`은 전송 오프셋이 아닌 패킷 객체 메모리 오프셋이다.

| 패킷 | 확인한 본문 |
| --- | --- |
| `PqLoginAgent` `0x1D8504A9` | `u32` 세 개, 주소·포트 구조 `u32,u16`, 길이 붙은 UTF-16 문자열. 580 로그는 첫 세 값을 `aid`, `cid`, `nid`로 표시하고 메신저는 마지막 문자열을 채널 상태에 저장한다. 627 빌더는 세 값을 세션·선택 캐릭터 상태에서 가져온다. |
| `PrLoginAgent` `0x1D9004AA` | `u8` 결과, `u32` 에이전트 키, `u32 N`과 opcode `u32` N개. 627 `0x00D051B5 → 0x00D0525F`는 결과가 0이고 키로 에이전트 항목을 찾은 경우에 목록을 적용한다. |

627 요청 쓰기는 `0x00456030 → 0x0041696A / 0x0040C0A7`, 응답 읽기는 `0x00456147 → 0x0046FFD8`이다. 580 다섯 에이전트의 요청 읽기·응답 쓰기는 모듈별 주소와 함께 저장했다. 형식이 같아도 에이전트의 사용자 상태 준비와 후속 라우팅은 각각 확인해야 한다. [모듈별 함수와 집계](static-audit/agent-login/manifest.json)

## 에이전트가 광고하는 opcode

성공 응답 생성 함수에서 목록에 추가하는 전역을 찾아 로컬 등록 스텁의 이름·opcode까지 연결했다. 같은 패킷이 서로 다른 에이전트의 목록에 포함될 수 있다. 아래 **178개 항목, 고유 이름 170개**는 모두 627 등록부에서 같은 이름과 ID로 확인됐다. [순서·opcode·등록 위치 CSV](static-audit/agent-login/advertised-opcodes.csv)

| 에이전트 | 580 성공 응답 생성 | 항목 |
| --- | --- | ---: |
| AuctionAgent | `0x0040EF90` | 12 |
| ChatAgent | `0x0043DC90` | 9 |
| MessengerAgent | `0x00475220` | 73 |
| RaceAgent | `0x00419840` | 79 |
| TrafficAgent | `0x0046C940` | 5 |

627 `0x00D0525F`은 각 opcode에 대응하는 전송 경로를 등록한다. RaceAgent와 TrafficAgent가 광고하는 `PqEnterField`가 목록에 있고 클라이언트 필드 상태 조건이 맞으면, 클라이언트가 현재 필드 코드를 담은 `PqEnterField`를 해당 연결에도 보낸다. `PqUdpEcho` 또는 `PqUdpRelay`를 광고한 연결에는 UDP 초기화 경로가 이어진다. `messenger`에서는 별도의 상태가 있을 때 `PqNotifyConnect`를 보내고, 580 수신기 `0x0047ED50`에 연결된다. `race` 성공 분기에는 별도의 로컬 상태 갱신 호출이 있다.

178개 항목 중 131개는 같은 모듈에서 등록된 580 수신 핸들러도 찾았다. 클라이언트 송신과 580 수신의 기존 자동 대조를 연결하면, 이 131개 중 폭 순서가 다른 항목은 27개, 비교 불가는 21개다. 폭이 같은 83개 중에도 분기·반복 표기가 다른 27개가 있다. CSV에는 이 판정과 기존 수동 검토 상태를 함께 보존했다. [방향별 비교가 포함된 CSV](static-audit/agent-login/advertised-opcodes.csv)

## 서버 내부 연결과 증거 범위

580 다섯 에이전트의 요청 핸들러는 클라이언트 식별값을 자기 연결에 보관하고 `PqCenterUserEnterRace`를 생성하거나 해당 생성 함수로 이어진다. CenterServer `0x00455640`이 응답 객체 `PrCenterUserEnterRace`를 만들며, RaceAgent에는 수신 전달 함수 `0x004149E0`이 등록돼 있다. AuctionAgent와 MessengerAgent의 후속 처리에는 `GetCharacterID2CharacterName` 실패를 기록하는 경로도 있다. 이 흐름의 세부 결과는 각 모듈의 로컬 계정과 연결 상태에 따라 달라진다. [서버 간 등록 목록](../580server2/catalogs/dispatch-groups.json) · [580 DB 계약](../580server2/Database.md)

627 서버가 성공 응답에서 실제로 광고한 opcode 목록과 서비스별 실행 결과는 현재 자료로 확인되지 않는다. CSV의 178개는 제공된 580 서버의 생성 코드에서 복구한 목록이다. 목록에 있는 각 패킷의 조건부 본문과 서버 동작은 독립적으로 대조해야 한다.
