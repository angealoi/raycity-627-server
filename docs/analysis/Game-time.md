# 627 채널과 필드의 게임 시간대

627은 성공한 `PrUserLogin`의 끝에 붙은 한 바이트를 초기 시간대로 사용한다. `0x0059EB9C`가 `timeChange` 설정을 확인한 뒤 1–4 값을 전역 `0x01190F60`에 저장한다. 접속 중에는 `PcUpdateTimeChange` opcode `0x40FE06EB`의 본문 `u8` 값이 같은 전역을 갱신한다. `0x00573AB4`는 현재와 다른 1–4를 받아 필드 환경 적용과 활성 채널 화면 갱신을 각각 호출한다. [re_tools 수신 및 화면 갱신 경로](static-audit/time-change627-re-tools.json)

| 코드 | 시간대 | 필드 환경 리소스 |
| --- | --- | --- |
| 1 | 낮 | `day.xml` |
| 2 | 해질녘 | `sunset.xml` |
| 3 | 밤 | `night_kr.xml` |
| 4 | 해뜰녘 | `sunrise.xml` |

접속 중 채널 표시의 `0x00AF6AEF`는 `loginstage`의 `time_icon` 이미지를 불러와 시간대에 해당하는 16×16 영역을 표시한다. `0x00AF6DDE`가 통지 수신 뒤 그 영역을 바꾼다. 접속 전 서버·채널 목록은 별도 경로다. `PrGetServerList`의 XML에서 `0x0070E3A6`이 채널별 `timeEnvironment` 속성을 읽고 `0x0070EE82`가 그 값으로 같은 아이콘을 고른다. [채널 아이콘](resources/extracted/Data/ui/loginstage.jmd/time_icon.png)

필드의 `0x00607073`은 시간대 코드로 환경 XML을 고른다. 실제 전환을 진행하는 `0x00600EED → 0x006079D0`도 `timeChange` 설정을 확인한다. 627은 `PrFirstPacket`의 설정 map을 `0x00D09564 → 0x00503A98`에서 읽어 이후 로그인 및 필드 루틴과 공유한다. [지역별 환경 설정](resources/extracted/Data/etc/env.jmd/setting.xml)

627 배포 월드의 `kr`, `t1`, `t2`, `t3`, `t4`에는 `<timechange/>`가 있다. `d1`과 `t5`는 `night_d1` 환경을 지정한다. `d1` 실접속에서 야간 배경을 봤지만 이 지역 설정은 서버의 자동 시간 순환을 입증하지 않는다. [d1 실접속](../runtime-627-headless-20261123-112708/region627-db-compat/RESULT.md)

580 호환 코드는 로그인 성공 때 현재 시간대를 보내고, 게임 연결의 500ms 타이머에서 첫 동기화와 이후 시간 변경 때 `PcUpdateTimeChange`를 전송한다. 기본 주기는 낮 25분, 해질녘 5분, 밤 25분, 해뜰녘 5분이다. 이 시간은 로컬 호환 서버에서 정한 값이다. 원본 운영 서버의 전환 주기는 현재 자료에서 확인하지 못했다. 서버 실행 옵션 `--time-cycle=1500,300,1500,300`으로 각 구간을 초 단위로 지정할 수 있다. 복제 DB의 `GetContentRelease`에서 `timeChange=true`를 반환하도록 변경했다. [게임 시간 구현](../runtime-627-headless-20261123-112708/time-change627-server.js) · [복제 DB 결과](../runtime-627-headless-20261123-112708/time-change627-cycle-live/time-change-content-verification.json)

서버가 처음 채널 목록에도 같은 시간대 값을 담도록 연결했다. 627 화면에서 처음 조회한 낮 아이콘과 새로 고침 뒤 밤 아이콘을 확인했다. 선릉역 필드에서 네 단계의 환경 전환 신호를 확인했다. 627의 환경 보간은 180초가 필요하므로 짧은 시험 주기에서는 완료 화면까지 확인하지 못했다. [채널 목록과 필드 실접속 결과](../runtime-627-headless-20261123-112708/time-change627-native-live/RESULT.md)

장기 시험에서는 선릉역의 같은 연결에서 낮에서 밤으로의 환경 전환이 완료됐다. 627 로그의 밤 통지부터 완료까지 180.047초였고, 전환 전후 화면의 하늘과 건물 조명을 확인했다. [야간 전환 완료와 동시 필드 접속](../runtime-627-headless-20261123-112708/peer627-time-regression-live/RESULT.md)
