# 627 동시 필드 접속과 야간 전환

## 이전 연결 종료

이전 두 번째 접속의 상대 포트 58373과 GameServer 원본 로그에서 종료 코드 7이 일치한다. 580의 `0x00762370`은 `WSARecv`의 즉시 실패에서 `WSA_IO_PENDING`을 제외한 뒤 그 코드를 남긴다. 이 원본 로그는 Winsock 오류 번호를 보존하지 않았다. [이전 서버 로그](prior-close-line.txt) · [re_tools 종료 처리 의사코드](re-tools-close.json)

## 동시 필드 접속

새 시험에서 제공된 627 멀티 실행 파일 두 복사본을 같은 로컬 GameServer에 접속시켰다.

| 인스턴스 | 입장 필드 | 지면 판정 시 차량 배치 XYZ | 수신한 피어 건수 |
| --- | --- | --- | --- |
| A | 32895 | (-6, 5.5, 22.374733) | 2 |
| B | 32640 | (4, -3.75, 22.353737) | 2 |

두 인스턴스가 같은 채널의 선릉역 도로에 배치됐다. B는 필드 입장 응답 후 직접 종료할 때까지 약 192초 동안 게임 소켓을 유지했다. 두 인스턴스에서 이전의 입장 직후 종료가 재현되지 않았다. 첫 서버 추적에서 `server_receive_error`로 기록된 오류 값 0은 계측 결과에서 제외했다. 다듬은 추적은 Frida가 보존한 호출의 오류 값을 읽고 0과 `WSA_IO_PENDING`을 제외한다. [A 입장과 배치](../peer627-time-regression-a/field-transport-client.ndjson) · [B 입장과 배치](../peer627-time-regression-b/field-transport-client.ndjson) · [B 소켓과 종료](../peer627-time-regression-b/client-evidence.json)

## 선릉역 야간 전환 완료

한 연결의 시간대 1에서 3으로 넘어가는 것을 재접속 없이 관측했다. A의 627 로그에서 밤 통지를 185.3422초에 처리했고 환경 보간을 188.3221초에 시작했으며 365.3893초에 완료했다. 두 지점의 시간차는 180.0471초다. 같은 접속과 지역에서 낮의 푸른 하늘과 밤의 어두운 하늘 및 조명이 화면에 나타났다. B도 같은 밤 통지를 받았다. [A 게임 시계 로그](../peer627-time-regression-a/stock-client-trace.ndjson) · [B 게임 시계 로그](../peer627-time-regression-b/stock-client-trace.ndjson) · [낮 화면](../peer627-time-regression-a/before-night.png) · [밤 전환 완료 화면](../peer627-time-regression-a/night-transition-complete.png)

기존 코드를 함께 기동했을 때는 `PcUpdateTimeChange`가 큐에 올랐으나 opcode 전환 기록과 클라이언트의 수신이 빠졌다. 시간대와 플레이 이벤트가 공통 opcode 조회 함수 `0x00739830`에 각자 후크를 설치하고 있었다. `PcUpdateTimeChange`, `PcPlayEventLog`, `PrUpdatePlayEvent`의 opcode 변환과 이벤트 이력 본문 쓰기를 한 모듈로 모았다. [초기 큐 기록과 재동기화 이후 전송](compat-login.ndjson) · [두 기존 세션 시계 재동기화](joint-time-wire-live.ndjson) · [공통 직렬화 코드](../time-change627-wire.js)
