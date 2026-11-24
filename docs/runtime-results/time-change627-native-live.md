# 627 게임 시간 동기화 실접속

## 접속 전 채널 목록

580의 `PrGetServerList`는 압축된 이진 XML을 전송한다. 로컬 서버에서 본 `serverlist/server/channel`의 이름·주소·포트·혼잡도·상태 속성을 보존하고, 같은 시계로 계산한 `timeEnvironment`만 추가했다. 원래 191바이트인 응답으로 1–4를 각각 왕복 검사했다. [원래 목록 본문](native-server-list-1.bin) · [627 표시 및 파싱 근거](../../627-original-analysis/static-audit/time-change627-content-route.json)

두 번째 627 인스턴스의 첫 채널 목록에 낮 아이콘이 보였다. 서버 시계가 밤으로 넘어간 뒤 새로 고침하자 동일한 채널에 밤 아이콘이 표시됐다. 서버는 두 요청에 1과 3을 기록했다. [낮 채널 목록](../time-change627-second-client/authenticated.png) · [밤 채널 목록](../time-change627-second-client/channel-list-night.png) · [목록과 시간대 전송](time-wire-live.ndjson)

## 로그인과 필드

`GetContentRelease`가 돌려주는 키와 값을 복원 DB에 `timeChange=true`로 등록했다. 627은 이 설정을 `PrFirstPacket`에서 받아 필드 조명 갱신에 사용한다. 첫 필드 시험에서 로그인 응답의 3을 받아 야간 환경을 적용했다. 이후 같은 접속에서 4→1→2→3 순서의 갱신, 인게임 채널 아이콘의 변경, 필드 환경 전환 루틴의 실행이 모두 기록됐다. [DB 조회 결과](../time-change627-cycle-live/time-change-content-verification.json) · [627 읽기와 필드 적용](../time-change627-native-client/stock-client-trace.ndjson)

580의 500ms 연결 타이머 6101에서 현재 시간대를 계산하고, 값이 달라지면 검증된 1바이트 메시지로 전송한다. 네이티브 전송 큐가 같은 호출 스택에서 직렬화를 처리하는 경우를 확인해, opcode 변환과 채널 목록 변환을 별도의 Frida 세션에서 실행했다. 실접속에 사용한 변환 스크립트와 같은 스크립트를 자동 기동에 연결했다. [580 타이머·직렬화 근거](../time-change627-cycle-live/re-tools-server.json) · [통합 기동 기록](../time-change627-boot-verified/compat-login.ndjson)

접속 시험은 16/10/16/10초를 사용했다. 627 메모리에서 환경 전환 간격 3,000ms와 전환 완료까지의 시간 180,000ms를 읽었다. 빠른 시험에서는 조명 보간을 시작하는 지점까지 확인했고, 낮과 밤 사이의 전환이 끝난 화면은 검증하지 못했다. 기본 서버 주기는 25/5/25/5분이며 원본 운영 서버 주기는 현재 자료에 없다. [627 전환 시간 측정](field-transition-timing.json)

두 번째 인스턴스는 낮의 로그인 응답과 첫 시간 통지를 받았고 `PrEnterField [0,1,32640]`를 읽었지만, 이후 로그인 창으로 돌아왔다. 이 테스트에서 반환 원인을 확인하지 못했다. 두 실행 파일은 수동 종료로 코드 0을 반환했다. 잠시 갱신된 각 테스트 복사본의 캐시 두 파일을 복원하고 20개 전체와 원본 `DataSub` 해시를 확인했다. 로컬 테스트 캐릭터 좌표 또한 복원했다. [두 번째 클라이언트 추적](../time-change627-second-client/stock-client-trace.ndjson) · [복사본 A 복원](../time-change627-native-client/cache-restore.json) · [복사본 B 복원](../time-change627-second-client/cache-restore.json) · [DB 좌표 복원](test-positions-verified.json)
