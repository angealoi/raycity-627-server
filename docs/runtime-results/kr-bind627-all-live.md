# 627 종류 2 조합 카탈로그와 저장 검증

## 실행 중인 서버의 카탈로그

627 `data12`의 종류 2 레시피 233개를 로컬 GameDefinition에 반영했다. 재기동한 GameServer의 캐시 12를 읽어 ID, 재료 종류와 수량, 결과물 종류와 수량을 233개 모두 대조했다. 종류 2 레시피가 참조하는 아이템 410개도 실제 캐시 4에서 627 원본과 일치했다. [캐시 검증](bind-catalog-cache-verification.json)

누락된 아이템 ID 4개를 채우고, 590 DB에서 같은 ID에 다른 아이템 타입이 등록된 11개를 복구했다. 해당 ID의 보유품과 장착 도색 ID를 확인했다. 28개 장비의 옵션 목록에 590 DB에서 두 번 등록된 행이 있어 627의 항목 수와 순서로 복구했다. 이 중 3개 장비는 보유품이 있었으며 적용 전후에 선택 가능한 옵션 ID 집합이 동일함을 확인했다. 기존 정의와 옵션은 로컬 백업 테이블에 남겼다. [설치 결과](../kr-bind627-catalog-live/bind-catalog-install.json) · [설치 코드](../install-kr-bind-catalog.py)

비장비 아이템 26개의 레벨 필드는 580 로더가 초기화한 기본값으로 남아 있었다. 조합 카탈로그가 참조하는 이 아이템들을 로컬 GameServer와 AuctionAgent가 등록할 때 627 자료의 네 필드를 적용했다. 두 프로세스에서 26개 전체의 적용을 읽어 확인했다. [GameServer](GameServer-item-level-ranges.json) · [AuctionAgent](AuctionAgent-item-level-ranges.json)

## 세이버 룬과 강화 데이터

초기 전수 시험은 세이버 룬 레시피 5993에서 중단됐다. 실행 중인 네이티브 스레드가 룬 옵션 생성과 아이템 조회를 반복하고 있었다. 590 DB에 실제 룬 옵션 연결이 없어서 기존과 다른 결과를 고르는 루프가 끝나지 않았다. 원본 `data04`의 룬 그룹 18개와 옵션 행 192개를 복구했다. 같은 레시피를 포함한 룬 옵션 재선택 6개에서 기존 옵션과 다른 결과가 저장됐고, 결과 옵션이 각각 허용된 그룹에 속함을 확인했다. [초기 스레드 기록](../kr-bind627-catalog-verified/bind-loop-stack.json) · [네이티브 전수 검증](bind-catalog-native-verification.json)

`data04`의 강화 아이템 연결과 `data03`의 강화 그룹 157개 및 결과 1,369행을 연결했다. GameServer가 생성한 캐시 3의 해독된 33,676바이트가 627 원본과 바이트 단위로 일치한다. 강화 재료 소비, 강화 결과 지급 및 실제 클라이언트 UI 경로는 후속 검증 범위다. [메타데이터 SQL](../item627-option-metadata.sql) · [캐시 해시](bind-catalog-cache-verification.json)

## 종류 2 전수 처리

재료가 있는 **227개 전부**를 627 형식의 `PqBindItem` 요청으로 네이티브 GameServer에 전달했다. 모든 경우 예상한 재료 개수와 결과물 행을 대조했고, 결과물 ID·수량·슬롯, 레인 유지와 인벤토리 갱신을 확인했다. 나머지 6개는 원본 레코드의 재료와 결과가 비어 있다. 소켓이 없는 서버 시험 객체와 로컬 시험 계정의 빈 차고에서 검증했으며 시험 행은 정리했다. [227개 검증 결과](bind-catalog-native-verification.json)

시험 퀘스트 627042도 재검증했다. 시작 아이템 소비, 에메랄드 조합 후 0회, 진주 조합 후 1·2회, DB에서 읽은 완료 상태, 보상 지급을 확인했다. 서버에는 627 조합·퀘스트와 상점 호환 처리가 적용돼 있다. [퀘스트 재검증](bind-quest-native-verification.json) · [서버 실행 확인](bind-catalog-live-status.json)

종류 1 조합과 종류 6 휠 변환의 후속 적용 및 검증은 별도 보고서에 정리했다. 실제 627 게임 화면, 종류 3·4·5, 강화 적용과 종류 2의 도착 슬롯이 찬 경우의 강제 로그아웃 동작은 추가 검증이 필요하다. [종류 1·6 후속 보고서](../kr-cook627-final/RESULT.md)

re_tools 근거는 아이템·룬·강화 로더 `ev_454acdfaa6171c3fb3eccac3f55c64d7f589dbf8bf1cbe3ac8863bd282640ce1`, GameServer 등록 지점 `ev_99be59f78088e4c14c7cfcfd3a0f51fde571c3de4a4a519b3ac62c9bf3f940c3`, AuctionAgent 등록 지점 `ev_3f60e2ce43469a6935d80e9d8f4b7c1bcaf4442df77cf2a9b24c393f154a14b8`이다.
