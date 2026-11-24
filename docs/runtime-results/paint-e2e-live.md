# 627 기본 차량 도색과 주행 보고 검증

2026-11-23 KST, 580 서버 복사본과 590 백업을 복원한 LocalDB에서 `한글레이서`의 차량 `서울질주`로 재접속했다. 차체는 기존 시험에서 검은색으로 표시됐다. 이번에는 생성 시 고른 `노말 스텔라 블루`가 `내 레이서` 화면과 선릉역 사거리에서 모두 표시됐다. [변경 전 필드](../kr-input-e2e/select-result.png) · [변경 후 목록](paint-in-garage.png) · [변경 후 필드](paint-in-field.png)

## 도색 저장과 읽기

580 `PqNewCharacter` 처리기 `0x00558480`은 도색 슬롯 24–26을 `AddCharacter`에 전달한 뒤 일반 장비 등록 루프에서는 건너뛴다. 복원 DB에는 차량의 `PaintID_0..2`에 세 값 `3610`이 남았지만, 그 값을 장착 인벤토리에 넣는 경로가 없었다. 정상적으로 도색된 590 차량에는 타입 101 아이템이 같은 슬롯의 장착 행에 있었다. 580의 일반 소유 차량 읽기 `0x0052FBF0`과 인벤토리 읽기 `0x00530F80`, 627의 선택 응답 소비 경로를 re_tools로 대조했다.

`AddCharacter` 트랜잭션에서 차량이 소유한 장착 인벤토리에 실제 타입 101 도색 아이템을 기록한다. 이미 채워진 슬롯은 유지한다. 기존 테스트 차량 두 대는 저장된 선택값을 이용해 보완했고, `GetInventoryItem`을 통해 세 슬롯과 아이템 ID를 확인했다. 보완을 다시 실행해도 행 ID와 값은 같았다. 새 차량 생성 SQL은 서로 다른 도색 선택을 포함하는 롤백 시험도 통과했다. [도색 저장 SQL](../character-equipped-paint.sql) · [DB 검증](verified-results.json) · [생성 SQL 검증](character-creation-contract.json)

## 주행 보고와 위치 동기화

짧은 단독 주행에서 차량은 이동했다. 전체 클라이언트 추적에는 `PcPlayCarMove` 직렬화 2회가 있었고, 같은 실행의 GameServer `0x00566050`에는 해당 콜백이 기록되지 않았다. 이후 추가 계측 구간에서 거리 누적값은 약 `0.301`에서 `0.577`로 증가했다. 627 `0x00B3B4CF`의 주행 보고 분기는 시간이 `4,000ms`를 넘고 거리 누적값이 `10.0`을 넘어야 실행된다. 이 기준은 추가 계측 구간의 동작을 설명한다. 앞서 직렬화된 두 보고의 실제 전달 대상과 다른 레이서 화면에서의 위치 동기화는 남아 있다. [전체 클라이언트 직렬화 추적](stock-client-trace.ndjson) · [추가 거리 계측](mileage-conditions.ndjson) · [GameServer 주행 콜백](drive-packet-trace.ndjson)

`PqSelectCharacter`와 `PrEnterField`의 일부 직렬화 함수는 시간 동기화 패킷과 공유된다. 이후 관찰기는 RTTI 테이블에서 확인한 타입 주소를 비교해 공유 함수 호출을 구분한다. `PcAddPeer`는 580 쓰기와 627 읽기에서 피어당 16바이트 및 조건부 본문을 사용한다. 이번 단독 세션에서 피어 추가는 관측되지 않았다.

re_tools 증거 ID는 580 차량 로더 `ev_9eb8fa68c664ac3ed400a9b49cf8fa8b0dc63206582530b6565a597380380866`, 580 주행 수신 `ev_b7c70d45aac4fb1eb3251f958a5d392414a5fabfd46b818aab6bae9be3ec9827`, 627 주행·피어 경로 `ev_d080dc09d62731d1e78420ae749dd4e13b8ef6ddc755e341713263226a2449b9`다.

원본과 기존 `DataSub`의 해시는 유지됐다. 갱신은 이번 시험용 캐시에만 기록됐다. Computer-use 도구와 스킬은 사용하지 않았다. [해시 검증](cache-verification.json)
