# RayCity 627 KR 호환 서버 (580 서버 기반)

580 서버 바이너리를 기반으로 한국판 627 클라이언트를 동작시키는 복원 프로젝트의 2026-11-24 시점 스냅숏이다. 개인 학습·연구용이며 비공개 저장소로 유지한다.

## 현재 상태

실제 627 클라이언트로 확인된 범위는 로그인, 레이서 생성, 캐릭터 선택, 필드 입장과 주행, 2클라이언트 채팅·주행 동기화, 레이스 방 생성과 경기 시작, 낮/밤 전환, 우편·선물 수령이다. 게임 내 구매, 미션, 퀘스트, 경기 완주와 보상은 대부분 실기 미검증이다.

| 항목 | 상태 |
| --- | --- |
| 서버 저장 프로시저 (488개) | 372개 설치, 115개 미복구 |
| 공통 패킷 (970개) | 차이 의심 260건 중 26건 상세 대조 |
| 627 전용 패킷 (57개) | 정적 분석 완료, 서버 구현은 플레이 이벤트 3개와 시간대 1개 |

알려진 문제: 마을·스테이지 전환 뒤 필드로 돌아오면 로그인 화면으로 복귀, NPC 대화 미성립, 경매 등록 응답 없음, 간헐적 GameServer `0xC0000409`. 자세한 내용은 [구현·실기 기록](docs/analysis/Implementation-readiness.md)과 [DB 복구 보고서](docs/analysis/DB-Recovery-2026-11-24.ko.md)에 있다.

## 폴더

| 폴더 | 내용 |
| --- | --- |
| `server/` | 580 서버 EXE 7종과 590 배포 설정·리소스. EXE는 원본과 해시가 같고 수정되지 않았다. 로그·덤프·순위 파일은 제외했다. |
| `adapter/` | 627 호환 계층. 실행 중인 `GameServer.exe`에 Frida로 주입하는 JS 13개와 이를 띄우는 파이썬 실행기. |
| `client/` | 627 KR `Raycity.exe`의 언패킹본, GameGuard 제거본, 멀티 인스턴스본과 로컬 접속용 `Raycity.0m`, `option.xml`. 게임 리소스(약 6GB)는 들어 있지 않다. |
| `database/` | SQL Server 백업 8개와 복구한 프로시저의 SQL 원본(`sql/`). |
| `docs/` | 정적 분석 보고서, 580 서버 분석, 실기 검증 결과, 패킷·프로시저 대조표. |

## 중요: EXE만 켜서는 627이 접속되지 않는다

580 → 627 패킷 변환은 서버 EXE에 들어 있지 않고 `adapter/`의 JS가 런타임에 처리한다. 서버를 재시작할 때마다 어댑터를 다시 붙여야 한다. 기동 순서는 다음과 같다.

1. SQL Server LocalDB 인스턴스에 `database/*.bak` 8개를 복원한다.
2. `adapter/probe-with-db.py <시험폴더> --with-sql-relay --keep-server`로 SQL 중계와 서버 7종을 띄운다. 포트는 CenterServer 2080/2081, GameServer 2180이다.
3. `adapter/arm-login627.py <시험폴더> --stock-cache --korean-test-account --npc-compat --play-event-compat --watch-server`로 GameServer에 어댑터를 붙인다.
4. 627 클라이언트 폴더의 `Raycity.exe`를 `client/Raycity627KR-multi.exe`로 바꾸고 인수 2개로 실행한다: `Raycity.exe "testuser|0|0|0|0|0|0|00112233445566778899aabbccddeeff" "0"`

`adapter/`의 파이썬은 원래 작업 폴더 구조를 전제로 한다. Frida와 pyodbc가 설치된 경로, `sql-pipe.txt`, 테스트 계정 검증 파일 위치가 스크립트에 고정돼 있어 이 저장소만으로는 그대로 실행되지 않는다. 다른 환경에서 쓰려면 경로를 고쳐야 한다.

## 데이터베이스

- 백업은 SQL Server 2022 LocalDB(16.0)에서 만들었다. 같은 버전 이상에서 복원한다.
- `GlobalAccount.bak`과 `GameDB00.bak`은 계정을 정리한 복사본에서 만들어 내부 DB 이름이 `GlobalAccount_export`, `GameDB00_export`다. 복원할 때 `RESTORE DATABASE [GlobalAccount] ... WITH MOVE`로 원래 이름을 지정한다.
- 계정은 테스트용 `testuser`, `testuserkr`와 각 캐릭터 1개만 남겼다. 590 패키지에 있던 다른 계정 2,506개와 캐릭터 2,563개 및 딸린 차량·인벤토리 행은 제거했다. 정리한 백업으로 서버를 다시 기동하는 시험은 하지 않았다.
- 서버가 쓰는 SQL 로그인은 백업에 들어 있지 않다. `server/CenterServer/config.xml`에 적힌 계정을 복원한 인스턴스에 만들어야 한다.
- `Ray627TransformReference`는 조합 데이터 대조용 참조 DB다.

## 문서의 링크

`docs/`의 보고서는 원래 작업 폴더에서 옮겨 왔다. 본문에 있는 증거 파일(JSON, 의사코드, 로그) 링크는 이 저장소에 없는 경로를 가리킨다.
