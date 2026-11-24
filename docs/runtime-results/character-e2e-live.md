# 한국 627 신규 레이서 생성과 선택 경계

2026-11-23 KST, 580 GameServer 복사본과 590 백업을 복원한 LocalDB로 시험했다. 627 클라이언트에서 `testuser`로 로그인하고 `Rc627Compat` 레이서를 만들었다. 성공 응답을 받은 클라이언트에 새 레이서와 기본차 `Thousand`가 나타났다. 같은 레이서로 게임 시작을 눌렀을 때 서버는 선택 요청을 받았으나 후속 초기화 중 접속을 종료했다. 필드 입장 요청은 관측되지 않았다. [레이서 생성 화면](create-racer-result.png) · [서버 처리 로그](game-login-trace.ndjson) · [클라이언트 처리 로그](stock-client-trace.ndjson)

## 패킷과 생성 DB 변경

- re_tools/IDA에서 627 `PqNewCharacter` 쓰기 `0x004446DE`와 580 읽기 `0x0041F160`을 비교했다. 공통 UTF-16 문자열 3개 및 스칼라 필드 뒤에 627은 `u32` 슬롯 48개, 580은 42개를 처리한다. 627 전용 슬롯 6개가 모두 비었을 때 공통 42개를 580에 전달한다. 값이 있는 경우 명시적으로 거절한다. 실제 기본차 생성 요청은 250바이트에서 226바이트로 변환됐고 네이티브 읽기가 끝까지 완료됐다. [요청 변환](../login627-codec.js) · [실제 요청 로그](compat-login.ndjson)
- 590 백업에 남아 있던 `AddCharacter`의 RPC 인수 74개를 같은 순서로 유지했다. 복원된 `GameDB00`의 기존 테이블에서 캐릭터, 상태, 기본차와 장착 인벤토리를 한 트랜잭션으로 연결한다. 캐릭터와 차량의 키는 기존 IDENTITY를 쓰고, 차고 ID는 복원 DB의 `SEQ_INVENTORY_ID`를 사용한다. `GetCharacterList`는 580이 바인딩하는 `int`, `nvarchar(50)`, `smalldatetime` 세 열을 반환한다. 복원 테이블에 날짜 열이 없고 확인한 호출자가 ID만 사용하므로 마지막 열에 `1900-01-01`을 반환한다. [생성 SQL](../character-creation-body.sql) · [DB 설치 및 롤백 검증](../restore-character-creation.py) · [SQL 검증 결과](character-creation-contract.json)
- 실제 DB에는 계정 42576 소유의 캐릭터 12579, 차량과 연결된 장착 인벤토리, 기본 장비 8개가 남았다. 서버는 `PrNewCharacter` 상태 `0`을 보냈고 627 읽기 함수가 정상 반환했다. [저장된 캐릭터·차량·장비](persisted-character.json)
- 생성 시 기존 `GetCarInventoryItemIDX2CarInventoryItem`이 `@ItemIDX`를 출력으로 선언하지 않아 조회에 실패했다. 서버 SQL 계약대로 출력 인수와 본문을 복원했고, 장비를 삽입한 뒤 같은 장비 ID를 조회하는 롤백 시험이 통과했다. 이 수정 뒤 실제 접속에서 장비가 정상 표시되는지는 재시험이 필요하다. [오류 원문](server-selection-boundary.txt) · [롤백 검증](character-creation-contract.json)

서버 re_tools 증거 ID는 `ev_e33e5f9c62b49b0cea9419af85b451f69b0223e51522b17d6ec823e5c9d3521c`, 627 클라이언트는 `ev_64cdfd29fda81993125eb532e6e7360dfc9b8c9aa8e0cdc36499deb4950d4239`이다.

## 캐릭터 선택과 필드 입장

627이 `PqSelectCharacter`를 썼고 580 서버는 읽기와 핸들러에 진입했다. 클라이언트의 `PrSelectCharacter` 읽기와 `PqEnterField` 쓰기는 없었다. 서버 링크에서 `PrEnterField` 직렬화가 한 번 호출됐으나, 클라이언트의 응답 읽기나 필드 로딩을 확인하지 못했다. 서버에는 `ForcedLogOut` 및 `ClientTcpCommunicator.cpp(2515)`가 기록됐다. [선택 실패 로그](server-selection-boundary.txt)

580 `0x0055B3A0`의 2515 분기는 `0x00532690`의 캐릭터·차량 초기화가 실패할 때 실행된다. 내부의 `0x0053A890`은 소유차와 렌트차 목록을 읽고, `0x00532240`은 차고·차량 인벤토리 목록을 읽는다. 복원 DB `GetCarList`는 9열을 반환해 580 네이티브 10열 바인딩과 다르다. `GetCarInventoryList`도 2열과 4열이 다르며, `EnterGame`은 현재 캐릭터명과 차량·차고 ID를 고정값으로 반환한다. 세 계약을 실제 저장 데이터와 맞추고 2515 분기 내에서 먼저 실패하는 호출을 확인해야 한다. [580 DB 카탈로그](../../580server2/catalogs/db-procedures.csv)

원본 GameServer 실행 파일과 이전 `DataSub`의 해시를 확인했다. 갱신은 이번 시험 전용 캐시에만 기록됐다. Computer-use 도구와 스킬은 사용하지 않았다. [캐시 해시](cache-verification.json)
