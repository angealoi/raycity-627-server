# 590 DB 복원 이후 580 서버·627 헤드리스 접속 결과

**서버는 첫 접속 패킷을 보낼 수 있는 상태까지 기동했다. 관리자 권한으로 실행한 627 복사본은 시작 직후 오류 창이 뜨고 서버에 TCP 연결하지 않았다.**

## LocalDB 설치와 590 복원

- 관리자 설치가 코드 0으로 완료됐다. 설치 버전은 SQL Server 2022 LocalDB 16.0.1000.6이다.
- 독립 인스턴스 `RC627H231127`에 `GameCoupon`, `GameDB00`, `GameDefinition`, `GameEvent`, `GameReport`, `GameStat`, `GlobalAccount`를 복원했다. 테스트 종료 뒤 7개 모두 `ONLINE`이었다.
- 32비트 `SQLOLEDB` 테스트에서 `GameDefinition` 접근을 확인했다. 네이티브 CenterServer는 직접 named pipe를 사용한 시도에서 DB 열기 호출까지 도달했지만 함수 반환과 서버 리스너는 관찰되지 않았다. 복사본의 DB 설정을 로컬 TCP `127.0.0.1:14330`에서 LocalDB named pipe로 이어주는 중계로 바꿔 기동했다. [관리자 설치 로그](sql-install-admin.log) · [복원 결과](sql-restore-result.json) · [CenterServer 호출 관찰](center-startup-trace.json) · [로컬 SQL 중계 로그](sql-relay.log)

## 580 서버와 첫 패킷

- CenterServer는 `2080`·`2081`을 열었다. GameServer와 Auction·Chat·Messenger·Race·Traffic Agent가 Center에 연결했고 마지막 측정에서 프로세스 7개가 모두 실행 중이었다.
- 복사본의 게임 채널 포트를 `2180`으로 지정했다. 실제 GameServer 주소는 이 PC의 `vEthernet (Default Switch)`에 있는 `172.17.208.1:2180`이었다.
- 별도의 로컬 TCP 확인에서 GameServer 접속에 성공했고 서버가 보낸 **25바이트** 프레임을 읽었다. 길이 필드는 **21**, opcode는 **`0x221A050B` (`PcFirstAccept`)**다. 627 클라이언트에서 수신한 결과와는 별개의 서버 측 확인이다.
- 기동 중 `dbo.SetZoneTournamentRound` 누락(SQL 오류 2812)도 기록됐다. 이 오류가 첫 프레임 송신을 막지는 않았다. [7개 서버와 TCP 기록](restored-localnic-final/server-evidence.json) · [SQL 이벤트](sql-startup-events.json)

## 627 관리자 헤드리스 재시도

- EXE는 배포 원본과 같은 복사본을 사용했다. 복사본 `Raycity.0m`에서 해당 로컬 어댑터의 `172.17.208.1:2180`을 지정했다.
- 관리자 권한의 숨김 실행에서 실제 627 프로세스가 시작됐다. 첫 관찰 **0.21초**에 제목 `Raycity`, 본문 `오류`인 대화상자가 나타났다. 약 **35초** 관찰 동안 627 프로세스의 IPv4 TCP 연결은 기록되지 않았다. 구체적 오류 원인과 클라이언트의 첫 패킷 수신, 로그인, 캐릭터 선택, 필드 입장은 확인되지 않았다.
- 전후 원본과 복사본의 `DataSub/data*.0m` 각 **20개**가 모두 동일했다. 원본 `.0m` 22개와 590 `.bak` 7개는 기존 SHA-256 기준과도 일치했다. 테스트 서버·클라이언트와 TCP 중계는 정리했고, 복원된 LocalDB는 보존했다. [클라이언트 창·TCP·캐시 기록](restored-localnic-final/client-evidence.json)
