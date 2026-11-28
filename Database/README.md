﻿# RayCity 627 데이터베이스

RayCity 627 KR 서버가 쓰는 SQL Server 데이터베이스 7개다. 데이터베이스 하나가 `.sql` 파일 하나이고, `install.cmd`가 순서대로 설치한다.

**사용자 데이터가 없는 초기 DB다.** 계정·캐릭터·길드·인벤토리·우편·기록 행은 하나도 없고, 서버가 읽는 정의·설정 데이터만 들어 있다.

| 파일 | 내용 |
|---|---|
| `GameCoupon.sql` | 쿠폰 (시험용 쿠폰 정의 3개만 있음, 사용 내역 없음) |
| `GameDB00.sql` | 캐릭터·차량·인벤토리·월드 상태 (비어 있음; 기본 스킬·점령 지역 같은 시드 행만 있음) |
| `GameDefinition.sql` | 아이템·퀘스트·미션·지역 등 정의 자료 (가장 큼, 약 24MB) |
| `GameEvent.sql` | 이벤트·로그인 이벤트·캡슐·모터쇼 일정 (참여 기록 없음) |
| `GameReport.sql` | 신고 (표 없음) |
| `GameStat.sql` | 통계 (비어 있음) |
| `GlobalAccount.sql` | 계정·길드·캐시·로그인 (비어 있음; 서버 메시지 문구 등 시드 행만 있음) |
| `install.cmd` | 설치 스크립트 |

## 설치

필요한 것: SQL Server 또는 LocalDB, 그리고 `sqlcmd`. 파이썬은 필요 없다. (SQL Server 2022 LocalDB에서만 시험했다.)

```
install.cmd [서버] [RC627GameLocal 로그인 암호]
install.cmd (localdb)\RC627 <암호>
```

- 서버를 생략하면 `(localdb)\RC627`이고, 그 LocalDB 인스턴스가 없으면 만든다.
- 서버 프로세스가 쓰는 SQL 로그인 `RC627GameLocal`은 `install.cmd`가 두 번째 인자의 암호로 직접 만든다. 암호가 어떤 파일에도 남지 않게 하려고 로그인은 `.sql` 파일에 넣지 않았다. 암호를 주지 않으면 로그인과 그 DB 사용자는 만들지 않는다. 암호에 `% ^ & " '`는 쓰지 말 것.
- 설치 순서는 `GameCoupon` → `GameDB00` → `GameDefinition` → `GameEvent` → `GameReport` → `GameStat` → `GlobalAccount`. 실패하면 어느 파일에서 멈췄는지 알려 주고 끝난다(종료 코드 1).
- 같은 이름의 데이터베이스가 이미 있으면 아무것도 바꾸지 않고 멈춘다. 다시 설치하려면 직접 지우고 실행한다.
- 환경 변수 `SQLCMD`(sqlcmd 경로), `SQLCMD_ARGS`(기본 `-E`, Windows 인증)로 바꿀 수 있다.
- LocalDB일 때는 `install.cmd`가 인스턴스를 만들고 띄운 뒤 그 인스턴스의 파이프 이름으로 접속한다. `(localdb)\이름`을 직접 찾지 못하는 `sqlcmd`(Go판 1.10)에서도 그대로 된다.

파일 하나만 따로 설치할 수도 있다. `-x`는 꼭 붙인다(데이터 안의 `$(...)`를 sqlcmd가 바꾸지 않게).

```
sqlcmd -S <서버> -E -C -b -x -d master -i GameDB00.sql
```

설치 중 `depends on the missing object`(다른 데이터베이스의 개체가 아직 없다)와 `Caution: Changing any part of an object name` 메시지는 정상이다. 7개가 모두 설치되면 해결된다.

## 설치한 뒤

DB가 비어 있으므로 계정을 하나 만든다. `627SERVER\`에서:

```
rc627server.exe --account add <아이디> <비밀번호>
```

그 계정으로 로그인해 캐릭터를 만들면 `GameDB00`의 캐릭터·차량 표가 채워진다. 자세한 기동 순서는 상위 폴더의 `README.md`에 있다.

## 파일 안의 순서

각 `.sql`은 UTF-16LE(BOM)이고, 아래 순서로 한 데이터베이스를 처음부터 끝까지 만든다.

1. `CREATE DATABASE`(원본과 같은 콜레이션·호환성 수준·복구 모델), 표 형식, 시퀀스
2. 저장 프로시저 — 표보다 먼저 만든다(지금은 없는 열을 적은 옛 프로시저가 있어서, 표가 있으면 만들어지지 않는다)
3. 표, 기본 키·인덱스
4. 데이터(정의·시드 행)
5. 함수·뷰·트리거
6. CHECK·외래 키, IDENTITY 현재 값
7. 데이터베이스 사용자·역할·권한

데이터베이스 파일 경로는 적혀 있지 않다. 인스턴스의 기본 데이터 폴더에 만들고, 같은 이름의 파일이 있으면 `이름_1`처럼 피한다.

## 지난 판과 달라진 점

데이터베이스마다 폴더에 7~10개로 나뉘어 있던 파일을 **데이터베이스당 `.sql` 하나**로 합쳤고(내용과 설치 순서는 같다), 서버가 쓰지 않는 참고용 `Ray627TransformReference` 데이터베이스는 뺐다.
