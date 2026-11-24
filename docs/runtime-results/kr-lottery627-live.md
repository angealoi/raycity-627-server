# 627 복권과 차량 경험치 아이템 검증

## 종류 3 복권

627 `data12`의 종류 3 기록 304건 중 결과가 하나인 11건을 로컬 서버 복사본에 반영했다. 580은 한 보상 그룹의 마지막 누적 가중치로 난수를 나눈 나머지를 사용한다. 후보가 하나일 때는 양의 가중치에서 항상 같은 결과를 선택한다. 재기동한 GameServer 캐시에서 11건의 재료, 결과 ID와 수량을 대조했고 종류 1·2·6 카탈로그도 이전과 일치했다. [캐시 대조](lottery-cache-verification.json) · [설치 기록](../kr-transform627-reference/lottery-install.json)

627 `PqLotteryItem` 본문을 580 판독기 `0x00448FA0`와 처리기 `0x005F7C50`에 전달했다. 아이템 지급 9건과 Rain 지급 2건이 전부 통과했다. Rain 지급량은 각각 50,000과 100,000이었다. 재료 한 개 차감, 지정 슬롯 지급 및 `PrLotteryItem`, `PcUpdateMoney`, `PcUpdateInventory`를 확인했다. 같은 재료 행 ID가 들어간 요청을 다시 보내면 11건 전부 결과 코드 1로 거절됐고 추가 지급이 없었다. 시험은 로그인 소켓 없이 네이티브 처리기와 실제 LocalDB를 사용했다. [네이티브 검증](lottery-native-verification.json)

Rain만 지급하는 결과는 원본 캐시에서 보상 ID 0으로 표시된다. DB는 출처 아이템, 설정된 보상액과 잔액 범위를 확인한 뒤 재료 차감과 지급을 한 트랜잭션에 반영한다. 보상액 불일치와 32비트 정수 범위 초과 시험에서 아이템과 잔액이 보존됐다. 이후 휠 변환 1,063건, 종류 2 조합 227건, 시험 퀘스트 627042도 재검증했다. [Rain DB 시험](lottery-credit-sql-verification.json) · [저장 SQL](../item-transform627.sql) · [휠](wheel-catalog-native-verification.json) · [조합](bind-catalog-native-verification.json) · [퀘스트](bind-quest-native-verification.json)

결과 후보가 여러 개인 290건과 결과가 비어 있는 3건은 운영 원본의 보상 그룹과 가중치가 필요하다. 결과가 빈 기록 중 5157번은 원본 아이템 설명이 여러 선물이 들어 있는 상자라고 표시한다. 590의 `GameDefinition.bak`을 격리된 참조 DB에 별도로 복원해 확인했으며, 변환 테이블은 0행이고 `GetTransformProcess`는 입력과 무관하게 1 여섯 개를 반환한다. [590 백업 확인](../kr-transform627-reference/590-transform-projection.json)

## 종류 4 차량 경험치 주사위

627 원본의 9건을 `PqCarExpItem` 직렬화와 580 처리기 `0x005FBBD0`에 연결했다. 빈 주사위 네 가지는 10,000·20,000·30,000·40,000을 차량에서 빼고 70%를 보존하는 아이템으로 바꾼다. 채워진 주사위 네 가지는 저장된 상수만큼 현재 차량 경험치를 올리고, 렌트카 주사위는 아이템 옵션에 저장된 경험치와 대상 차량 모델을 사용한다. [원본 아이템과 레시피 대조](../kr-transform627-reference/level-and-outcomes-audit.json)

590 차량 성장표는 200행이 전부 `레벨 × 100`이다. 현재 서버는 레벨 1 시작값만 0으로 보정했고 누적 최대는 20,000이다. 따라서 627 원본에서 30,000·40,000 경험치를 요구하는 빈 주사위는 정상 차량으로 사용할 수 없고, 7,000을 채우는 주사위만 사용해도 현재 표에서는 레벨 1에서 70이 된다. 627 바이너리의 `newCarLevelTable` 참조는 레벨 최대값 선택과 매치 UI 분기에 연결되며 성장표의 행 값은 제공하지 않는다. 종류 4의 서버 적용과 정상 성장 검증에는 627 성장표 근거가 남아 있다. [성장표 비교](../kr-transform627-reference/level-and-outcomes-audit.json)

## 종류 5 주사위 드롭

627 캐시의 59건에서 결과 후보가 하나인 기록이 52건이다. 580 처리기 `0x005FB180`는 종류 5의 누적 가중치를 그룹별 당첨 인원 값으로 읽고, 후보 아이템과 함께 `PrUseDiceDropItem`으로 전달한다. 후보가 하나여도 당첨 인원은 확정할 수 없다. 627 `data19`의 주사위 Lua는 전달받은 당첨·낙첨 목록을 대화창에 표시하며 당첨 인원 표는 갖고 있지 않다. [결과 후보 집계](../kr-transform627-reference/level-and-outcomes-audit.json)

re_tools 근거는 580 처리기·로더 `ev_0801678ca4e43d709728dc97ffdc01c7426ccb2c2937cf1c9b558042e75d984e`, 627 패킷·성장 플래그 `ev_c655d5b5cc386dd90611dfbd982e8b9cb2d27ad6bd51e220de383a2972d6893d`, 성장 플래그 참조 `ev_af857b122514a1d58ea29cf0f06d0b7b71fba0544175aab4a294309d49153e5f`다. 실제 627 클라이언트의 개봉 화면과 효과 표시는 추가 검증이 필요하다.
