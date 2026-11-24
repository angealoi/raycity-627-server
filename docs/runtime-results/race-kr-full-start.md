# 627 한국어 문자열 및 레이싱 방 검증

## 한국어 이름과 문자열

627 실기에서 만든 레이서 이름 **한글레이서**와 차량 이름 **서울질주**로 다시 로그인했다. 캐릭터 선택 후 선릉역 사거리에서 두 이름과 이전에 고른 도색을 확인했다. 생성 시험의 SQL 검증에서 두 이름은 UTF-16 종결자 없이 저장됐다. [재접속 화면](../kr-race-stack-client/in-field.png) · [생성과 DB 검증](../kr-input-e2e/RESULT.md) · [서버 패킷 추적](../kr-race-stack-client/game-login-trace.ndjson)

서버에서 받은 `data09.0m`에는 627 원본의 한국어 문자열 키 4,939개와 기존 서버 전용 키 64개가 들어 있다. 원본 키 4,939개는 값까지 일치했다. 추출한 자료의 88개 명시적 `#sb(...)`·`!sb(...)` 참조 키도 모두 수신 파일에 있었다. 이전에 `!sb(stAlreadyProfileName)`이 표시되던 중복 이름 경고는 실기에서 **이미 존재하는 레이서 이름입니다.**로 표시됐다. `0x00D6A38C`의 인라인 문자열 처리와 `0x00D6A814`의 직접 조회는 모두 `0x00D69DDC`에서 키를 찾지 못하면 `!sb(...)`를 만든다. 그 두 호출 경로를 관찰한 재접속·레이싱 방 시험에서 누락 키는 없었다. 실행 중 조합되는 키의 모든 화면은 검증 범위에 남아 있다. [문자열 키별 검증](../kr-race-stack-client/stringbag-coverage.json) · [중복 이름 경고 화면](../kr-input-e2e/duplicate-message.png) · [감사 스크립트](../audit-kr-stringbag.py)

## 레이싱 대기방과 방 생성

580 RaceAgent는 KR 설정에서 `track@kr.xml` 등 13종의 트랙 파일을 열려고 했다. 복사본에는 `@sg.xml` 이름의 파일만 있어 트랙 목록이 비었고 초기화가 실패했다. 590 자료에 있는 한국어 트랙 목록을 서버 복사본의 `@kr.xml` 경로로 배치했다. 배치 후 파일 열기와 `TrackManager::initialize`가 성공했다. 전체 서비스 기동에서도 RaceAgent를 포함한 7종 모두 188초 이상 실행되는 것을 확인했다. [설치 파일·해시](../peers-field-live/race-kr-files.json) · [수정 전 파일 열기](../peers-field-live/race-files-before.ndjson) · [수정 후 파일 열기](../peers-field-live/race-files.ndjson) · [전체 서비스 상태](all-services-observed.json)

627 클라이언트에서 레이싱 대기방에 들어가 한글 방 **서울 도로 시험**을 만들었다. RaceAgent에서 `PqEnterRace`, `PrEnterRace`, `PqGetGameRoomList`, `PqMakeRace` 호출이 확인됐다. 한 명이 입장한 방에서는 START 버튼이 비활성 상태였다. [대기방](../kr-race-stack-client/race-lobby.png) · [생성된 방](../kr-race-stack-client/room-created.png) · [RaceAgent 패킷 추적](../kr-race-stack-client/race-lobby-trace.ndjson)

627 `track.jmd`의 기본 트랙 ID 64개는 모두 590 목록에 있다. 공유 ID 중 28개는 파일명 대소문자가 다르고, 3개는 출시 값이 다르며, 그중 1개는 최고 속도 값도 다르다. 590 목록에만 있는 73개 ID도 627 아카이브에 대응 경로 `.0m`이 있다. 이 트랙의 실제 주행과 정책 차이는 아직 확인하지 못했다. [트랙별 비교](race-627-track-comparison.json)

## 동시 접속에서 관측한 종료

같은 PC에서 두 클라이언트를 동시에 시험했다. 첫 시도에서 두 번째 실행 프로세스가 접속 로그 없이 종료했다. 다시 시험했을 때는 두 번째 실행이 시작되는 시각에 레이싱 방에 있던 첫 실행이 종료 코드 `0x00000000`으로 끝났고, 바로 뒤에 GameServer가 `0xC0000409`로 종료했다. 보관된 로그로는 두 종료의 원인을 판별할 수 없다. 먼저 같은 계정의 정상 로그아웃과 레이싱 방 이탈을 각각 재현해 종료 경로를 분리할 수 있다. 다른 레이서의 화면을 통한 위치 동기화와 실제 경기 시작은 검증되지 않았다. [클라이언트 종료 기록](../kr-race-stack-client/client-evidence.json) · [GameServer 종료 기록](server-evidence.json)

원본 DataSub 20개와 기존 검증용 캐시의 해시 일치를 확인했다. 시험용 방화벽 규칙은 회수했다. Computer-use 도구와 스킬은 사용하지 않았다. [해시 및 정리 검증](cache-verification.json)

re_tools 증거 ID는 트랙 초기화 분기 `ev_c58a4e61c7c6761b78c9f7377578b4b8f3a9d2a0981544331bcfbcd6b0934d0e`, 580 파일 조회 `ev_117259f36558d1f60f09eb5c19820937f6922196b9e346045a14d1ada045b22f`, 627 문자열 폴백 `ev_47c3741e2c7c2789e6c9c9e147b8dd449d3a2b46d13b85e4d93a573e0707d433`, 피어·이동 경로 `ev_33c6d00bd1679cd6bc21aa3b49fcad609be9a6e03be380ec70947df04f3c90df`다.

후속 시험에서 일반 필드 종료, 레이싱 방 이탈, 같은 PC에서의 재실행을 구분해 검증했다. [종료와 재접속 경로 재검증](../exit-diagnostics-live/RESULT.md)
