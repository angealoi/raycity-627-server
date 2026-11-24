# 627 한국어 이름과 선릉역 사거리 주행 시험

2026-11-23 16시 KST, 580 복사본 서버와 590 백업을 복원한 LocalDB에서 별도 로컬 계정 `testuserkr`로 시험했다. 기존 `testuser` 레이서는 보존했다.

## 한국어 이름

627 클라이언트의 실제 레이서 생성 화면에 `한글레이서`와 차량 애칭 `서울질주`를 입력했다. `PqNewCharacter`를 서버가 처리하고 `PrNewCharacter`를 클라이언트가 읽었다. 생성된 두 이름이 `내 레이서` 목록과 필드 HUD에 모두 나타났다. [레이서 이름 입력](korean-racer-input.png) · [차량 애칭 입력](korean-car-input.png) · [생성 후 목록](created-korean-character.png)

복원 DB에도 같은 이름과 기본 장비 8개가 저장됐다. 네이티브 SQL 호출이 이름 끝에 붙인 UTF-16 NUL을 실제 저장값에서 확인했다. 생성과 중복 검사에서 그 종결자를 제거하도록 수정하고 테스트 레이서의 기존 저장 행에도 적용했다. 정규화 뒤 DB에서 두 이름이 종결자 없이 입력 내용과 일치했다. 별도의 롤백 시험에서 종결자를 포함한 두 문자열의 입력과 정규화된 저장, 중복 검사를 검증했다. [저장 데이터](verified-results.json) · [이름 정규화](../character-wire-name.sql) · [SQL 계약 시험](character-creation-contract.json)

## 문자열 표시

같은 클라이언트에서 이미 존재하는 `Rc627Compat` 이름을 먼저 제출했다. 예전에 `!sb(stAlreadyProfileName)`로 보였던 경고가 `이미 존재하는 레이서 이름입니다.`로 나타났다. 클라이언트가 내려받은 `data09`에는 627 원본과 값이 같은 4,939개 키와 기존 서버 전용 키 64개가 있다. [중복 이름 경고](duplicate-message.png) · [수신 파일 및 저장 데이터 검증](verified-results.json) · [문자열 경로 분석](../kr-names-e2e/RESULT.md)

배포본 문자열 전체의 전달을 검증했다. 게임의 코드가 런타임에 조합하는 문자열과 627 배포본에 없는 참조 후보의 화면별 재현은 남아 있다.

## 필드 입장과 주행

별도 보관함 인벤토리 유형 3을 실제 DB에 생성한 뒤 신규 레이서로 접속했다. 서버의 `PrSelectCharacter` 직렬화와 클라이언트 읽기가 각각 1회 정상 반환했다. 클라이언트에서 `선릉역 사거리`와 두 한국어 이름이 표시됐다. 위 방향키 1.5초 시험에서 차량이 이동했고 속도계가 56km/h를 표시했다. [선릉역 사거리](select-result.png) · [주행 화면](field-after-up-arrow.png) · [서버 추적](game-login-trace.ndjson) · [클라이언트 추적](stock-client-trace.ndjson)

주행 중 로컬 GameServer TCP 연결은 유지됐다. 추가로 조사한 서버 이동 콜백 세 개에는 호출이 기록되지 않아 위치 동기화까지는 확인하지 못했다. 꾸미기 화면의 밝은 차체색은 저장 후 검은색으로 표시됐다. 차량 외관 데이터는 별도로 맞춰야 한다. [주행 콜백 추적](drive-packet-trace.ndjson)

원본과 이전 캐시 복사본의 해시가 유지됐고, 갱신은 이번 전용 캐시에만 기록됐다. Computer-use 도구와 스킬은 사용하지 않았다. [캐시 보존 검증](cache-verification.json)
