# 580 복사본과 한국 627 로그인 시험

2026-11-23 14:57 KST, 로컬 580 서버 복사본과 590 백업에서 복원한 SQL LocalDB로 시험했다. 채널 `일반-1` 접속 후 서버가 `testuser`의 비밀번호를 확인하고 627 형식의 로그인 성공 응답을 생성했다. 클라이언트는 로그인 초기화 중 받은 차량 상점 캐시를 읽다가 종료됐다. 클라이언트의 `PrUserLogin` 처리 완료와 캐릭터 선택·필드 입장은 확인하지 못했다.

## 적용한 변경

- [요청 변환기](../login627-codec.js)는 627 `PqUserLogin`의 추가 문자열 세 개를 건너뛴다. 나머지 필드와 비밀번호는 580의 기존 역직렬화 루틴에 넘긴다. 길이가 잘렸거나 마지막 필드 뒤에 바이트가 더 있는 요청은 거절한다.
- [GameServer 호환 코드](../login627-server.js)는 627 연결을 기준으로 요청 변환을 적용한다. `testuser`는 원래 GameServer의 SQL 비밀번호 확인 함수에 연결한다. 627용 `PrUserLogin` 성공 본문에는 `timeChange=1`(낮)을 추가했다. 실패 본문은 기존 결과와 오류 코드 형식을 사용한다.
- [준비 스크립트](../arm-login627.py)는 대상 프로세스 경로와 바이너리 해시를 확인한 뒤 복사본 프로세스에 호환 코드를 로드한다. 복원 DB에서 테스트 계정의 검증값을 저장하고 올바른 비밀번호와 잘못된 비밀번호를 각각 확인했다. 디스크에 있는 GameServer 실행 파일은 원본과 SHA-256이 같다. 서버를 다시 시작하면 준비 스크립트로 호환 코드를 다시 로드해야 한다. [DB 검증 결과](credential-contract.json)

## 접속 결과

| 단계 | 로그에서 확인한 결과 |
|---|---|
| 첫 접속 | 627 실행 파일 검사를 통과했고 `PrFirstPacket status=0`을 보냈다. |
| `PqUserLogin` | 204바이트 본문을 126바이트로 변환했다. 580 역직렬화기가 변환 본문을 끝까지 읽었다. |
| `testuser` 인증 | 네이티브 SQL 인증 반환값 `13`과 `UserLoginOk` 진입을 기록했다. |
| `PrUserLogin` | 서버 성공 응답 직렬화 및 `timeChange` 추가를 기록했다. 클라이언트 응답 소비는 미확인이다. |
| 캐릭터 선택 | 서버의 `CharacterList` 경로는 호출됐다. `PqSelectCharacter`는 관측되지 않았다. |
| 필드 입장 | `PqEnterField`, `PrEnterField` 모두 관측되지 않았다. |

[첫 접속 로그](first-packet-checks.ndjson) · [요청·인증·응답 로그](compat-login.ndjson) · [GameServer 처리 로그](game-login-trace.ndjson)

## 멈춘 지점

클라이언트 종료 코드는 `0xE0001101`이다. 덤프에서 형식 ID `0x19400429`와 `0x004B0765`가 확인됐다. 627 등록표에서 이 ID는 `StockCarDef`이며, 해당 주소는 읽기 함수 `0x004B0606` 안에 있다. [클라이언트 덤프](client-crash.txt) · [627 타입 등록표](../../627-original-analysis/protocol/kr-registry.json#L38340)

시험 중 580에서 받은 `data08.0m`과 원본 627의 `data08.0m`을 동일한 627 파서로 비교했다. 두 파일 모두 컨테이너의 길이와 체크섬 검사를 통과했다. 원본 627은 차량 상품 묶음 196개를 포함해 끝까지 읽혔다. 580에서 받은 내용은 `StockCarDef` 변형 목록의 중첩 상품 참조에서 `Unexpected object tag 0000`으로 실패했다. 캐릭터 선택 확인을 막는 첫 호환 문제는 차량 상점 캐시 형식이다. [수신한 data08 검증](data08-validation.json)

원본 클라이언트의 `.0m` 22개가 기존 SHA-256 목록과 일치했다. 원본과 기존 시험 복사본의 `DataSub` 해시도 실행 전후 동일했다. 580의 캐시 갱신 20개는 이번에 만든 격리 캐시에만 기록됐다. Computer-use 도구와 스킬을 사용하지 않았다. [캐시 해시 검증](cache-verification.json)
