# 한국판 627 일반 필드 연결 추적

후속 시험에서 `PqUpdatePlayEvent`와 `PrUpdatePlayEvent`, `PcPlayEventLog`를 복사본 GameServer 및 로컬 DB에 연결했다. 선릉역의 두 캐릭터 스폰 좌표와 수정 후 연결 유지도 대조했다. [플레이 이벤트와 스폰 재검증](../play-event627-history-live/RESULT.md)

## 실행 조건

제공된 `Raycity627KR-multi.exe`와 SHA-256이 같은 `multi-b627-client/Raycity.exe`에서 `testuserkr`로 로그인했다. 580 서버 7종과 복원한 590 DB는 로컬 검증 환경에서 실행했다. 기존 로그인·캐시 변환과 실험용 `PqChangeStage` 변환을 켰다. 채널은 `172.21.144.1:2180`이다. 클라이언트와 GameServer의 로그는 같은 Windows 호스트의 밀리초 시각과 양쪽 포트로 대조했다. [서버 준비 기록](server-readiness.json) · [인증 및 단계 변환 기록](compat-login.ndjson)

## 서버가 종료한 첫 접속

`PcChangeStage` 다음에 양쪽이 `PrEnterField`의 `[0, 1, 32896]`을 기록했다. 첫 접속의 응답 929ms 뒤, GameServer에서 `shutdown`과 `closesocket`을 호출했다. 리턴 주소 `0x00761FAF`는 `sub_761AE0`의 패킷 디코딩 실패 분기다. GameServer 원본 로그에서 같은 상대 포트 `56320`, `decode packet[3b6606bc] failed`, `WiTcpCommunicator.cpp(521)`가 일치한다. [서버 소켓 추적](field-transport-server.ndjson) · [첫 클라이언트 소켓 추적](../field-disconnect-client/field-transport-client-first.ndjson)

`0x3B6606BC`는 627 전용 `PqUpdatePlayEvent`다. 본문은 `u32` 한 개다. 627의 `0x00543C65`는 대기 중인 이벤트를 확인해 요청하고, `PrUpdatePlayEvent` 처리기 `0x00546574`는 응답 ID로 그 대기 항목을 찾는다. 대상 580·590 GameServer에서 이 요청·응답이나 `PcPlayEventLog` 이름을 찾지 못했다. 배포 XML에는 ID 1의 `helpkey` 이벤트가 한 건 있으며 종료 날짜는 `20201231`이다. 새 `testuser` 프로세스에서 이벤트 ID `1`을 직렬화하고 3ms 뒤 같은 포트 `59028`을 서버가 동일한 디코딩 분기에서 닫는 것을 확인했다. 원본 서버의 이벤트 범위와 저장 규칙은 미확인이다. [627 이벤트 흐름](../../627-original-analysis/KR-only-workflows.md#플레이-이벤트와-보너스-캡슐-6개) · [새 프로세스의 이벤트 ID](../field-playevent-client/field-transport-client.ndjson)

복원한 590 DB의 `sys.objects`에서도 전용 PlayEvent 객체 이름은 확인되지 않았다. `GameEvent`에는 일반 이벤트와 로그인 이벤트 조회가 있고, `GameDB00`에서 이름에 `Event`가 있는 객체는 `RoadFightEventLog`와 조회·저장 프로시저였다. 627의 `PrUpdatePlayEvent` 수신으로 이어지는 `0x00544F69`에는 클라이언트 UI 동작 분기가 있으므로, ID가 같은 응답도 게임 동작에 영향을 준다. [서버 원본 로그 발췌](native-disconnect-lines.txt)

## 클라이언트가 종료한 재접속

동일한 클라이언트 프로세스에서 재접속했을 때는 클라이언트 쪽 `0x00F137B1`에서 소켓 종료를 호출했다. 이 코드는 패킷의 클라이언트 디코딩 실패 분기다. 세 번째 접속에서 실패한 패킷 번호 `0x0C6C02DD`까지 관측했다. 이 패킷은 공통 `PcAddNpc`다. 클라이언트가 종료한 3ms 뒤 같은 연결의 서버 소켓이 닫혔다. 재접속 두 건에서 서버의 종료 코드는 `2`, 위치는 `WiTcpCommunicator.cpp(277)`였다. [세 번째 접속 클라이언트 로그](../field-disconnect-client/field-transport-client-third.ndjson) · [서버 로그](field-transport-server.ndjson)

| 구조 | 580 GameServer | 한국판 627 |
| --- | --- | --- |
| 목록 | `u32` 개수 다음에 NPC 배열. 쓰기 `0x00417740`, 구성 요소의 메모리 간격 80바이트. | `u32` 개수 다음에 NPC 배열. 읽기 `0x00413EF9`, 메모리 간격 88바이트. |
| NPC 한 건 | `0x00415800`에서 레코드의 `+50`에 있는 `u16` 뒤에 목록을 바로 쓴다. | `0x004122E8`에서 그 `u16`과 목록 사이에 `u8·u8·u16·u16` 6바이트를 읽는다. 기존 목록은 메모리 `+52`에서 `+60`으로 이동한다. |
| 기존 목록 | `0x00415DE0`와 `0x004155C0`이 개수와 각 데이터의 `u32·u8·u16×4`, 중첩 `u32` 배열을 쓴다. | `0x004128AF`, `0x0041216F`, `0x0046FFD8`이 같은 형식으로 읽는다. |
| 추가 필드 소비 | 이 위치에 대응하는 필드는 송신하지 않는다. | `0x00D087CE`에서 6바이트를 `OcParamNpc +54`로 복사한다. `PcPartyMissionNpcState`도 동일한 6바이트 읽기 헬퍼 `0x0049A2A3`을 호출한다. |

## NPC 형식 변환 후 두 인스턴스 검증

`observe-field-transport.py --probe-npc-layout`은 검증용 580 GameServer의 627 세션에서만 `PcAddNpc` 레코드마다 6바이트를 넣는다. 의미를 확인하기 전까지 검증용 값은 모두 0으로 두었다. 서버가 양쪽에 8건씩 보냈고 각 클라이언트의 `PcAddNpc` 읽기 함수가 8건을 반환했다. 두 클라이언트는 재접속 후 선릉역 사거리에 동시에 머물렀고, 양쪽에서 `PcAddPeer` 읽기가 기록됐다. [서버 형식 변환 로그](field-transport-server-npc-layout.ndjson) · [한글레이서 필드 화면](../field-disconnect-client/npc-in-field.png) · [Rc627Compat 피어 로그](../field-playevent-client/stock-client-trace.ndjson) · [한글레이서 피어 로그](../field-disconnect-client/stock-client-trace.ndjson)

`Rc627Compat`로 출발하자 정지한 `한글레이서` 화면에서도 상대 차량이 출발 지점에서 건물 앞까지 이동했다. `한글레이서`가 보낸 `선릉 필드 전달 확인`은 `Rc627Compat` 화면에 같은 한글 이름과 문장으로 표시됐다. 반대 방향 주행은 두 번째 창이 전경 확인을 통과하지 못해 검증하지 못했다. [주행 전 상대 화면](../field-disconnect-client/npc-peer-before-drive.png) · [주행 후 상대 화면](../field-disconnect-client/npc-peer-after-drive.png) · [상대가 받은 한글 채팅](../field-playevent-client/field-chat-a-received.png)

## 구역과 남은 검증

복원 DB의 `kr` 구역은 채널 수가 1이다. 580 `0x00692500`은 채널 인덱스를 채널 수와 비교하며 이 조건에서 인덱스 0은 유효하다. 구역 전체 대조에서는 627 `data06`의 25개 ID 중 14개가 복원 DB에 같은 번호로 존재하지 않았다. 예를 들어 `d1`은 627의 49에 대응하지만 복원 DB에는 2로 있다. 이번 접속은 `kr`을 사용했으므로 다른 지역의 ID 변환과 이동은 별도 검증 대상으로 남는다.

두 클라이언트가 정상 종료했고 테스트 서버 7종과 SQL 릴레이, 두 실행 파일용 임시 방화벽 규칙을 정리했다. 제공 바이너리와 실행 복사본 두 개의 SHA-256이 일치했다. 각 실행의 전후 대조에서 원본 `DataSub` 20개와 복사본 캐시의 해시가 동일했다. [한글 계정 무결성 기록](../field-disconnect-client/client-evidence.json) · [기본 계정 무결성 기록](../field-playevent-client/client-evidence.json) · [서버 종료 기록](server-evidence.json)

정적 분석은 580의 연결 분기 `ev_b6990973eb992e9bad9c32b47efcd2100242531c044f9b5cbfdda2a788eb5a2f`, 627의 플레이 이벤트 `ev_af83ed74cd48645c0f11907157b4c9ddf0b894cd20607734bf7ae3e8c9373623`, NPC 직렬화 `ev_dbeaab64c0bccc18c3826706e8dbbb58667800fa2f7c96462c63595d0db8db5e`, 추가 필드 `ev_0b7f2bae5aa6e50c51f0067620ef2a4893a1c351a4dd6b995e073f1e20b74d14`, NPC 생성 경로 `ev_86ba8f5cc3fcfe87a6a5feea004bd623c7a38f67a12d3069e0e26f1d7790b88c`에 근거한다. [re_tools 의사코드와 분석 위치](re-tools-evidence.json)
