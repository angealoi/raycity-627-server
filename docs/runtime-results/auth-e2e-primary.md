# 로컬 580의 testuser 인증과 627 접속 검증

## 로컬 DB에서 검증한 내용

복원 인스턴스의 GlobalAccount에 일반 상태의 `testuser`를 생성했다. 테스트 계정의 비밀번호는 별도 테이블에 솔트를 붙인 검증값으로 저장했다. 기존 인증 경로에 테스트 계정의 비밀번호 검사를 연결했고, 직접 SQL 호출에서 올바른 비밀번호는 두 프로시저 모두 계정 ID를 반환했으며 틀린 비밀번호는 두 프로시저 모두 거절했다. [계정 검증 결과](account-verification.json) · [재현 스크립트](../provision-testuser.py)

## 첫 접속 시도

627 복사본의 로그인 폼에 테스트 자격 증명을 입력했다. 로그인 버튼을 누르면 채널 목록으로 돌아갔으며, 다시 `일반-1`의 `접속하기`를 눌렀을 때 GameServer가 `PqFirstPacket`을 받았다. 실행 파일 검사는 버전 627에서 통과했다. 580 GameServer의 로그는 `CountryCode not matched!! - Republic of Korea (South Korea)`를 기록했다. 이 시도의 설정은 590 패키지에서 가져온 `sg`였다. `PqUserLogin` 처리기, 캐릭터 선택 및 필드 입장에 도달하지 않았다. [로그인 실패 화면](post-connect-response.png) · [GameServer 추적](game-login-trace.ndjson) · [첫 패킷 검사](first-packet-checks.ndjson)

## 한국판 서버 설정과 임시 캐시로 재검증

1. 서버 복사본의 국가 코드를 `kr`로 설정하자 `PrFirstPacket` 결과가 0(성공)이 됐다. 서버는 캐시 갱신 조각 29개를 직렬화했다. 기존 캐시를 읽기 전용 핸들로 보호한 시험에서는 클라이언트가 캐시 저장 경로의 `0x004F1376`에서 종료됐다. [첫 응답](../auth-e2e-korea/first-packet-checks.ndjson) · [읽기 전용 캐시 시험의 종료 기록](../auth-e2e-korea/crash-summary.json)
2. 별도 임시 캐시 디렉터리를 연결한 실행에서는 원본과 기존 두 복사본의 캐시 해시가 모두 유지됐고, 20개 갱신은 임시 디렉터리 안에서만 발생했다. 이 실행에서 GameServer가 627의 `PqUserLogin`을 받았다. 580 역직렬화 루틴은 진입했고, 서버 로그는 `decode packet[PqUserLogin] failed`를 기록했다. [서버 오류 로그](../auth-e2e-overlay/server-login-error.txt) · [패킷 처리 추적](../auth-e2e-overlay/game-login-trace.ndjson) · [캐시 검증](../auth-e2e-overlay/cache-verification.json)
3. 실제 클라이언트 요청은 계정 인증 호출과 로그인 성공 응답까지 도달하지 않았다. 캐릭터 선택과 필드 입장도 관찰하지 못했다. 클라이언트 프로세스의 종료값 `0xE0001101`은 별도로 기록했으며 어떤 입력이 그 예외를 일으켰는지는 이번 시험에서 확정하지 않았다. [클라이언트 기록](../auth-e2e-overlay/client-evidence.json) · [클라이언트 종료 기록](../auth-e2e-overlay/crash-summary.json)

기존 정적 분석은 두 버전 사이에서 `PqUserLogin`의 바이트 문자열 두 개와 UTF-16 문자열 한 개가 추가된 위치를 확인했다. 이번 실험은 실제 통합 경계가 로그인 요청 역직렬화까지라는 점을 좁혔다. 기존 원본 `.0m` 22개도 분석 시점의 SHA-256과 일치했다. 시험 과정에서 computer-use 도구나 스킬은 사용하지 않았다. [627과 580 로그인 본문 대조](../../627-original-analysis/Protocol.md#로그인)
