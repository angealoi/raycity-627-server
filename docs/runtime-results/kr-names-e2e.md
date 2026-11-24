# 627 한국어 문자열과 캐릭터 선택 초기화

## 문자열 캐시

580·590이 보내던 `data09.0m`은 2,139개 키를 담고 있었다. 627 한국판의 4,939개 중 2,864개가 빠져 있었으며, 그중 하나가 `!sb(stAlreadyProfileName)`에 해당하는 `stAlreadyProfileName`이었다. 이 키의 원본 값은 `이미 존재하는 레이서 이름입니다.`다. 627 실행 코드에서 이 키가 레이서 생성 화면의 문자열 조회 함수에 전달되는 참조도 확인했다. [627 문자열 원본](../../627-original-analysis/resources/loose/DataSub/data09.strings.json) · [서버 설정](../install-kr-stringbag.py)

원본 627의 문자열을 복원 DB의 `GetStringBagList`에 연결했다. 겹치는 키는 627 값을 사용하고, 580 전용 키 64개를 함께 반환한다. `DB_` 계열 29개는 원래 GameServer가 전역 DB와 게임 DB에 저장하려는 초기 문구다. `InitDBMessageTable`에 실제 저장 경로를 연결한 뒤 서버가 기동했고, 클라이언트가 내려받은 `data09` 5,003개를 끝까지 읽었다. 627 원본 4,939개의 키와 값이 수신 파일과 일치했다. [문자열 DB 계약](../kr-localization-contract/stringbag-contract.json) · [클라이언트 수신 내용 검증](received-stringbag.json)

기존 `testuser`는 이미 레이서 하나를 갖고 있다. 이 계정의 생성 메뉴에 들어가자 `더 이상 레이서를 등록할 수 없습니다.`가 표시됐다. 동일 이름을 제출해 `stAlreadyProfileName`을 직접 표시하는 시험은 캐릭터가 없는 별도 테스트 계정으로 이어간다. [레이서 등록 제한 화면](duplicate-message.png)

## 한국어 이름 저장

실제 `AddCharacter` RPC에 한국어 레이서 이름과 차량 이름을 입력하고, `GetCharacterList`, 차량의 `NickName`, 중복 확인 결과에서 같은 문자열을 확인했다. 시험 행은 저장점으로 롤백했다. `testuser`의 기존 레이서를 보존하기 위해 캐릭터가 없는 별도 로컬 계정 `testuserkr`를 만들고 올바른 비밀번호와 잘못된 비밀번호를 확인했다. [한국어 저장 검증](character-creation-contract.json) · [별도 시험 계정 검증](../auth-e2e-kr/account-verification.json)

## 캐릭터 선택 초기화

`EnterGame`은 `AccountID`와 `CharacterID`가 일치하고 마지막 차량이 실제로 그 캐릭터 소유인 경우에만 저장된 이름, 차고 ID, 차량 ID를 반환한다. 소유차, 렌트차, 인벤토리 조회의 결과 열을 580의 바인딩에 맞췄다. 렌트 데이터가 없는 이번 복원 DB에서는 해당 조회가 14개 열을 가진 빈 목록을 반환한다. 실제 `Rc627Compat` 선택에서 소유차 목록·캐릭터 인벤토리·활성차 로더가 두 번 모두 정상 반환했다. [SQL 정의](../character-selection.sql) · [실행 추적](verified-selection-calls.json) · [DB 검증](selection-db-contract.json)

다음 중단 위치는 `ClientTcpCommunicator.cpp(2660)`이었다. re_tools에서 `0x0055B3A0`이 차고 유형 2와 별도 보관함 유형 3을 모두 읽는 것을 확인했다. 부재하던 유형 3이 ID `0`으로 들어가 실패했다. 복원 DB에 두 번째 인벤토리를 생성하고, 기존 테스트 레이서도 소유권이 있는 별도 ID로 조회되는 것을 확인했다. 이 변경 후 필드 입장은 재시험 대상이다. [실제 오류 로그](server-selection-boundary.txt) · [보관함 정의](../character-warehouse.sql)

re_tools 증거 ID는 580 초기화 `ev_c49977c52e2bede3d22aae24b8303267d63f43223bf3e9b5f28325647b378c25`, 캐시 생성 `ev_131dcd6a3158205250e8b15cda3e657090c4837db8f51ce4d1da332fb7e4ee93`, 627 문자열 참조 `ev_46cb28a30aef4fa96073f5c246aa38e3ed622a4d4a3cf83c2c7aa21c756ba502`이다.

원본 `DataSub`와 앞서 사용한 캐시 복사본은 해시가 유지됐다. 캐시 갱신은 이번 시험 전용 디렉터리에만 기록됐다. Computer-use 도구와 스킬은 사용하지 않았다. [캐시 해시](cache-verification.json)
