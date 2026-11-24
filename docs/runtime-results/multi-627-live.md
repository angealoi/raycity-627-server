# 627 멀티 인스턴스 실기 검증

## 실행과 동시 로그인

사용자가 제공한 Raycity627KR-multi.exe를 두 검증용 복사본의 Raycity.exe로 배치했다. 두 실행 파일의 SHA-256은 제공본과 같다. 복사본별 DataSub를 분리했다. Hyper-V Default Switch 주소가 바뀌어 첫 실행이 채널 확인에서 멈췄다. GameServer의 첫 패킷을 받은 현재 로컬 주소로 새 복사본 두 곳의 Raycity.0m 채널만 갱신했다. [검증 채널](multi-channel-config.json) · [실행 검증](verified-multiplayer-results.json)

testuser의 Rc627Compat·Thousand와 testuserkr의 한글레이서·서울질주가 별도 PID로 동시 접속했다. GameServer 인증 성공이 두 번 기록됐고, 두 클라이언트 모두 캐릭터 선택 응답을 읽었다. 선릉역 사거리가 양쪽 화면에 표시됐다. [Rc627Compat의 필드](../multi-a-field-live/both-in-field.png) · [한글레이서의 필드](../multi-b-field-live/both-in-field.png) · [인증 기록](compat-login.ndjson)

## 필드 차량과 채팅

후속 실기에서 `PqUpdatePlayEvent`와 `PcAddNpc`의 디코딩 실패를 각각 확인했다. [일반 필드 후속 추적](../field-disconnect-live/RESULT.md)

Rc627Compat를 주행시켰고 이 클라이언트의 PcPlayCarMove 직렬화가 기록됐다. 정지해 있던 한글레이서의 화면에서는 Rc627Compat 차량이 보이지 않았다. TrafficAgent의 PqEnterField는 두 번 관측됐으며 GameServer와 TrafficAgent의 PcAddPeer 발신은 관찰 범위에서 없었다. 한글 필드 채팅은 송신자 화면에 표시됐다. 상대 화면의 수신은 관측되지 않았다. [주행 입력 화면](../multi-a-field-live/field-a-driving.png) · [상대의 필드 화면](../multi-b-field-live/field-b-after-a-drive.png) · [필드 채팅 송신](../multi-a-field-live/field-chat-sent.png) · [TrafficAgent 추적](traffic-peer-trace.ndjson)

## 레이싱 입장·경기 시작·동기화

첫 계정이 만든 멀티 검증 방이 두 번째 계정의 목록에 표시됐다. 방 입장 후 양쪽 화면에 두 레이서가 표시됐다. 첫 준비에서 시작 전 경고가 뜬 뒤 방장이 로비로 나갔고, 남은 레이서에게 방장 권한이 넘어갔다. 다시 입장해 준비와 시작을 연달아 실행하자 압구정동 코스가 열렸다. RaceAgent의 PrRaceStart 송신이 두 건이고 두 클라이언트가 각각 시작 응답과 카운트다운을 읽었다. [방 목록](../multi-b-field-live/race-room-list.png) · [두 레이서가 입장한 화면](../multi-b-field-live/race-join-result.png) · [출발선](../multi-a-field-live/race-a-after-start.png) · [RaceAgent 로그](race-lobby-trace.ndjson)

경기 중 움직이지 않던 한글레이서의 화면에서 Rc627Compat 차량이 3m에서 35m로 멀어졌고 순위가 뒤바뀌었다. 양쪽에서 차량 이름과 외관이 표시됐다. 두 번째 창의 주행 입력은 테스트 창의 전경 확인을 통과하지 못해 반대 방향 위치 갱신 시험을 완료하지 못했다. [움직이기 전](../multi-b-field-live/race-b-before-motion.png) · [상대가 출발한 뒤](../multi-b-field-live/race-b-after-a-motion.png)

레이싱 중 두 클라이언트에서 한글 채팅을 각각 보냈고 상대 화면에서 원문을 확인했다. 한글레이서가 게임 메뉴로 정상 종료한 뒤 Rc627Compat의 경기 화면에 한글레이서가 기권으로 표시됐다. 남은 클라이언트는 경기 화면을 유지했고 서버 7종이 같은 PID로 동작했다. [A의 채팅을 받은 B](../multi-b-field-live/race-peer-after-drive.png) · [B의 한글 답장을 받은 A](../multi-a-field-live/race-a-before-b-drive.png) · [기권 표시](../multi-a-field-live/race-after-other-exit.png) · [기권 직후 서버 상태](live-after-forfeit.json)

## 남은 검증과 정리

메신저에서 친구 추가를 제출했지만 상대 알림이나 친구 등록은 확인하지 못했다. 일반 필드의 상호 표시와 이동, 경기 완주·기록·보상, 파티·거래·길드 등은 추가 시험이 필요하다. 이번 경기의 주행 테스트는 종료 메뉴로 정리했다. 두 클라이언트가 정상 종료했고 테스트 서버 및 방화벽 규칙을 정리했다. 원본 DataSub 20개와 기존 검증용 캐시 해시가 유지됐다. Computer-use 도구와 스킬은 사용하지 않았다. [친구 요청 화면](../multi-b-field-live/friend-requested.png) · [패킷 및 해시 대조](verified-multiplayer-results.json)

re_tools 증거 ID는 TrafficAgent의 필드 수신·피어 전송 ev_828be81419da3ee4facbab21900a0409a8006047073e9b614149aea1e0e5cdd9와 RaceAgent의 방 입장·멤버 추가·경기 시작 ev_242b97b8ba5cfec2e7fdfcb0c95f965dfc2e5924bc3c682c62272bd61062cebe다.
