# 627 지역 테이블과 d1 접속

## 580 지역 조회 검증

580 GameServer의 `PqEnterField` 처리기 `0x00564E70`는 32비트 필드 코드를 오른쪽으로 16비트 시프트한 값을 지역 조회 `0x00692240`에 넘긴다. 채널 선택에도 같은 지역 ID를 넘긴다. 디컴파일이 일부 인자를 `char`로 표시하므로 원본 명령어의 `shr edx, 16`과 `shr eax, 16`, 조회 함수의 16비트 키 비교를 대조했다. 지역 타입 4의 길드 판정은 기존 서버 경로를 사용한다. [re_tools 함수와 명령어](re-tools-regions.json)

복원한 로컬 DB에서 이름이 같은 24개 지역 중 17행을 조정했다. ID 14개를 `data06`과 맞췄고, `g1`은 4103에서 16385 및 타입 4로, `b2`는 4103에서 18로 분리했다. `l1`과 `l2`는 타입 3을 적용했다. `b1`, `d1`, `n1`의 범위는 기존 범위와 실제 627 아카이브 타일을 모두 포함하도록 넓혔다. 기존 채널 수와 채널 부하 설정을 사용했다. 캐릭터 저장 위치, 재생성, NPC 자원, 판매점 및 구역에서 바뀔 기존 ID를 참조한 행은 없었다. [적용 전후와 참조 결과](applied.json)

`GetRegionList`의 24행을 검증했고 재실행에서 수정 대상이 0건이었다. 서버 7종을 기동한 뒤 GameServer가 실제 입장 처리에서 사용하는 지역 조회 함수로 24개 ID·타입·범위와 채널 설정을 대조했다. 이제 사용하지 않는 기존 ID 12개가 조회되지 않는 것도 확인했다. 627에만 있는 `gr`의 경계와 채널 설정은 확보 자료에서 확인되지 않았다. [재실행 결과](reapply.json) · [GameServer 메모리 조회](../region627-native-live/region-index-verification.json)

## d1 실접속

`testuser`의 로컬 테스트 캐릭터를 레벨 15와 필드 3243902에 두었다. 627은 `CharacterInfo`와 `PqEnterField`에서 같은 필드 및 좌표 `(-603.5, -497.5, 101.098625)`를 사용했다. 580은 `PrEnterField [0, 1, 3243902]`로 응답했다. 3.324초 뒤 627의 차량 배치 함수가 선택한 점으로 지면 충돌을 확인했고, 차량은 도로 위에서 Z 약 101.21에 자리 잡았다. GameServer 소켓은 입장 요청부터 직접 종료할 때까지 71.715초 동안 유지됐고 클라이언트는 코드 0으로 종료됐다. 이 시험에서는 저장 위치에서 `d1`에 처음 들어가는 경로를 검증했다. [입장과 지면 판정](../region627-d1-client-live/field-transport-client.ndjson) · [d1 화면](../region627-d1-client-live/in-field.png)

서버 기동 및 접속에서 갱신된 테스트 복사본 캐시 `data06.0m`과 `data16.0m`은 사전 해시와 일치하는 파일로 복원했다. 전체 20개 복사본 캐시와 원본 `DataSub`의 해시를 대조했고 로컬 캐릭터의 시험 전 좌표와 레벨을 복원했다. 테스트 서버와 임시 방화벽 규칙을 정리했다. [클라이언트 실행 기록](../region627-d1-client-live/client-evidence.json) · [복사본 캐시 복원](../region627-d1-client-live/cache-restore-verification.json) · [캐릭터 복원](../region627-native-live/d1-fixture-restored.json) · [서버 종료 기록](../region627-native-live/server-evidence.json)
