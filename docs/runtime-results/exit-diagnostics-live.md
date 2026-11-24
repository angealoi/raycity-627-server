# 627 종료와 재접속 경로 재검증

로컬 580 KR 복사본의 GameServer PID 18448을 관찰하면서 동일한 서버를 유지한 채 세 경로를 확인했다. 일반 종료, 레이싱 대기방에서 필드 복귀, 동일 Windows 세션에서 두 번째 클라이언트 시작을 구분했다.

## 일반 필드 종료

testuser의 캐릭터로 선릉역 사거리에 들어갔다. 게임 메뉴의 나가기와 종료 확인을 선택하자 클라이언트가 0x00000000으로 끝났고 GameServer에서 CenterServer 로그아웃 통지가 관찰됐다. 조사한 PcLogout 처리기의 호출은 없었으며 통지는 PqCenterUserLogout 형식이었다. GameServer는 같은 PID로 계속 실행됐다. [종료 확인 화면](../field-normal-exit-live/field-exit-dialog.png) · [GameServer 추적](game-login-trace.ndjson)

## 레이싱 방 이탈

testuserkr로 한글 방 서울 도로 이탈 시험을 만든 뒤 방을 나가 대기방으로 돌아왔다. 대기방에서도 나간 뒤 선릉역 사거리에서 한글레이서와 서울질주를 확인했다. RaceAgent의 PqLeaveRace가 정상 반환했고 같은 GameServer가 계속 작동했다. [대기방 복귀](../race-exit-live/lobby-after-room.png) · [필드 복귀](../race-exit-live/returned-to-field.png) · [RaceAgent 추적](../race-exit-live/race-lobby-trace.ndjson)

## 동일 PC에서 두 번째 실행

testuserkr가 레이싱 방을 다시 만든 상태에서 같은 Windows 세션에 testuser용 복사본을 실행했다. 첫 클라이언트 종료 코드 0x00000000을 기록하고 두 번째 복사본에서 testuser로 로그인했다. 필드 입장과 레이싱 대기방 입장에 성공했고 첫 클라이언트가 만든 방은 새 세션의 목록에 남지 않았다. 7개 서비스가 같은 PID로 674초 이상 실행 중인 것도 확인했다. 이전 실행에서 기록된 GameServer 0xC0000409는 이번에는 재현되지 않았다. 두 클라이언트가 동시에 로그인한 상태와 차량 동기화는 확인되지 않았다. [새 세션의 방 목록](../exit-overlap-live/lobby-after-other-client.png) · [서비스 상태](services-after-overlap.json) · [이전 예외 기록](../race-kr-full-start/server-evidence.json)

## 관찰 도구와 시험 정리

GameServer 전용 Windows 디버거를 추가했다. 네이티브 예외가 생기면 예외 코드, 모듈 위치, fast-fail 세부 코드, 실행 가능 영역을 가리키는 스택 주소를 기록한다. 인증값과 원시 스택은 저장하지 않는다. GameServer 패킷 관찰에는 PcLogout과 CenterServer 통지 판별을 추가했다. 다중 접속 시험의 관찰기와 호환 어댑터는 서버 프로세스가 끝날 때까지 유지할 수 있다. 관찰기가 클라이언트 종료 증거 파일이 생성된 뒤에도 실행되고 서버의 명시적 종료를 기록하는 것을 확인했다. [네이티브 관찰기](../observe-gameserver-fault.py) · [관찰 로그](gameserver-native-events.ndjson) · [명시적 서버 종료 관찰](../exit-observer-stop-check/gameserver-native-events.ndjson)

원본 DataSub 20개와 보존 대상 캐시의 해시는 세 시험에서 모두 일치했다. 테스트 클라이언트와 서버를 종료하고 복사본 전용 방화벽 규칙을 회수했다. Computer-use 도구와 스킬은 사용하지 않았다. [실행 및 해시 검증](verified-exit-results.json)

re_tools 증거는 GameServer PcLogout와 CenterServer 통지 직렬화의 ev_1c3c436b412cc7496854ad9342d9bb64683e1296d612212435a7468dbb30bd11에서 확인할 수 있다.
