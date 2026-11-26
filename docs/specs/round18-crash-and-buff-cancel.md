# 18차 실기 이상 3건 분석: 클라 종료 0x04E3D469, 취소한 버프 부활, VIP 카드 취소·재사용

작성 2026-11-26. 정적 분석·로그·DB SELECT만 했다(서버·클라 기동 없음, DB 쓰기·IDA 쓰기 없음).
상태 표기: `정적 확인`(의사코드·로그·파일에서 직접 읽음) / `실기 확인`(18차 이전 실기 기록) / `추론` / `미확인`.

## 0. 결론 요약

| 건 | 판정 | 핵심 근거 |
| --- | --- | --- |
| 1. 클라 종료 `0x04E3D469` 읽기 `0xD` | **하니스 결함**(새 콘텐츠 키·GS DLL과 무관) | 종료는 "유휴 루프"가 아니라 **세 번째 `cmd03.py`가 `s18lib.py`를 다시 exec한 직후 0.58~0.82 s** 에 났다(6건 중 5건 전부). 같은 주소·같은 읽기 주소의 종료가 **17차 `native-stage17-b1`(7키, GS 0.18.0)** 에도 cmd03 시작 0.66 s 뒤에 있었다. 라이브러리 exec 3회 세션은 6/6 종료, 1~2회 세션은 0/30 종료 |
| 2. 취소한 버프가 재로그인 때 부활 | **프로시저 결함**(`SetSkillUsingCancel`) | 580 GS는 취소 때 메모리 원소를 지우고(`sub_5497A0` = 48 B vector erase) 남은 효과 ms를 넘기는데, 우리 프로시저는 행을 지우지 않고 `AffectRemainTick`을 그 값으로 덮기만 한다. 지운 원소는 5분 갱신 대상에서 빠지므로 행 값이 "고정"되고, `GetSkillUsingList`(필터 없음)가 로그인마다 다시 올린다. 일반 부적(1001~1006 등)도 같은 경로·같은 결함(16차 1005 실기 기록과 일치) |
| 3a. VIP(603/604) 오른클릭 취소 거절 | **클라 사양**(정상) | 627 클라 `sub_4AD51B`(취소 가능 분류)가 601~605(`0x259..0x25D`)에 0을 돌려준다 → `stPromptUnuseSkillForbidden` "취소가 불가능한 스킬입니다." 송신 없음. 툴팁의 "오른클릭시 취소 가능" 줄도 같은 함수로 숨는다 |
| 3b. VIP 재사용 시 합산 없이 7일로 교체 | **580 서버 규칙 그대로**(결함 아님). 기존 명세(`charm-use-failures.md` 1.2절 6행, `native-round16-vip-skills.md` 2.2절)의 "같음 → 합산"이 틀렸다 | GS `0x6578B0`: 합산 조건은 `sub_4879D0(아이템ID)` = **아이템 15181·15182만** 참. 20071/20072는 합산 안 함 → 같은 값이면 교체. 18차 로그 `604800000 ms in all`(남은 시간 0 더함)과 `PcUnsetSkill{603}` 응답이 이 경로와 일치 |

## 1. 클라이언트 비정상 종료 `0x04E3D469`

### 1.1 종료 기록 전수 (정적 확인: `native-stage18-a*\client-a.ndjson`, `native-stage17-b1\client-a.ndjson`, 파일 mtime)

`elapsed` → 벽시계 변환은 같은 파일의 `field_world_position.tick_ms - elapsed`로 했다.

| 세션 | 종료 시각 | 직전 cmd 파일 | cmd03.py 작성 → 종료 | 라이브러리 exec 횟수 | caller(=[esp]) |
| --- | --- | --- | --- | --- | --- |
| 18 a1 | 01:25:59.567 | cmd03.py 01:25:58.791 | 0.78 s | 3 | 0x255998c0 |
| 18 a2 | 01:28:00.958 | cmd03.py 01:28:00.135 | 0.82 s | 3 | 0x959fc18 |
| 18 a3 | 01:32:52.981 | cmd03.py 01:32:52.399 | 0.58 s | 3 | 0x310f8d28 |
| 18 a5 | 01:46:42.377 | cmd03.py 01:46:41.583 | 0.79 s | 3 | 0x251bfb18 |
| 18 a6 | 01:48:45.933 | cmd03.py 01:48:45.348 | 0.59 s | 3 | 0x1d9f8a8 |
| 18 a4 | 종료 없음(1320 s, 하니스가 분리) | cmd01만 | — | **1** | — |
| **17 b1** | 00:09:01.084 | cmd03.py 00:09:00.428 | 0.66 s | 3 | 0x2f7b5cd8 |
| 16·17 나머지 30세션 | 종료 없음 | | | 0~2 | |

- 모든 기록이 `type access-violation, module null, address 0x4e3d469, memory_operation read, memory_address 0xd`로 같다. 레지스터·스택은 기록되지 않았다(`verify-live-multiplayer.js:115` 처리기가 `details.context.esp.readPointer()`만 보낸다). `caller`는 매번 다른 힙 값 = [esp]가 반환 주소가 아니다.
- cmd03.out은 종료 0.4~0.5 s 뒤에 쓰였다 = cmd03 실행 **도중**(라이브러리 exec 단계) 죽었다. 보고서의 "명령 사이 유휴 루프에서 죽음"은 cmd03.py가 생기기 전과 후를 구분하지 않은 관찰이다.
- a3는 cmd01 안에서 110 s, cmd02 안에서 100 s를 무사히 유휴했고 cmd03 시작에서 죽었다. a4는 420 s 유휴(한 cmd 안)에도 살았다. 디스패처 세션(b1·c1·…)은 `s18lib.py`를 cmd01에서 한 번만 exec한다 → 죽지 않았다.
- 클라 미니덤프: 없음(`.dmp`는 GS 것뿐, 15 → 15).

### 1.2 주소 판정 (정적 확인)

- `Raycity627KR-multi.exe` ImageBase `0x400000`, SizeOfImage `0x116A000` → 이미지 범위 `0x400000..0x156A000`, DllCharacteristics 0(ASLR 없음). 마지막 섹션 `.idata` `0x1565000`. **`0x04E3D469`은 클라 이미지 밖**이고 Frida도 어느 모듈에도 속하지 않는다고 했다(`module null`) → 동적 할당 영역에서 실행된 코드다.
- 후보(추론): Frida가 할당한 코드(Interceptor 트램펄린·`NativeCallback` 썽크) 또는 하니스가 만든 임시 D3D9 장치와 관련된 드라이버 쪽 동적 코드. 17차·18차, GS DLL이 달라도 같은 주소인 것은 클라 프로세스 안의 할당 순서가 매번 같다는 뜻이다(하니스가 같은 순서로 같은 스크립트를 싣는다).

### 1.3 원인 경로 (정적 확인: 하니스 소스 / 마지막 단계는 추론)

각 cmd가 `exec(s18lib.py)` → `s17lib.py` → `s11lib.py`를 다시 실행하고, `s11lib.py` 8·9행이 **무조건** 아래를 다시 한다.

| 파일 | 하는 일 (exec마다) |
| --- | --- |
| `verify-20261125\cap5_lib.py` `cap_install` | `CAPS = {}`로 이전 상자를 버리고 새 스크립트 `CAP_JS` 적재: `Direct3DCreate9` + `CreateDevice`(바탕화면 창, **해제 안 함**) + d3d9 `Present`에 `Interceptor.attach` |
| `verify-20261125\s11drive.py` `drv_install` | `DRV = {}`로 이전 것을 버리고 새 `DRV_JS` 적재 + `enable(True)`: 입력 처리 `0x52be69`(이미 `verify-live-multiplayer.js`가 `Interceptor.replace`한 함수)와 `0xb3b4cf`에 `Interceptor.attach`, 매 폴링마다 입력 큐 9개 `resetQueue` |

따라서 세 번째 exec 시점에는 Present·`0x52be69`·`0xb3b4cf`에 같은 훅이 3겹이고, 임시 D3D9 장치가 3개이며, 참조를 잃은 이전 `Script` 객체 2개가 Python GC 대상이 된다(`box`↔`on_msg` 클로저 순환 참조라 즉시 해제되지 않고 순환 GC가 돌 때 해제된다). 어느 것이 직접 원인인지(3번째 장치 생성 / 이전 스크립트 해제에 따른 훅 해제 중 게임 스레드가 트램펄린 안에 있음 / 겹친 `replace`+`attach`)는 정적으로 가르지 못한다 → 1.5 실험.

### 1.4 새 콘텐츠 키 경로 (b)

17차 b1(키 7개, `Saver`·`VIPSystem` 등 없음, GS 0.18.0)에 같은 주소·같은 읽기 주소의 종료가 같은 타이밍(cmd03 시작)에 있었으므로, 이 증상의 원인에서 새 키 10개와 GS 0.19.0은 **배제된다**(정적 확인: 로그). 또 17키 상태의 디스패처 세션이 수십 분 살았다. 그래서 `Saver`(d1 적재 `0xB44B2D`/`0xB46289`)·HUD 버튼·VIP UI 타이머의 널 경로 정적 점검은 이 종료와 관계가 없어 하지 않았다(**미실시**). 이 키들이 켜는 화면(HUD 세이버 버튼, d1, VIP 상점)은 18차에서 클릭하지 않았으므로 기능 시험은 별도로 남는다.

### 1.5 가르는 실험 (verifier용)

| # | 방법 | 예상 |
| --- | --- | --- |
| E1 재현 | 디스패처 없이 d16 하니스로 한 세션, cmd01~03이 각각 `exec(s18lib.py)` 후 `time.sleep(10)`만 | cmd03 exec 시작 0.5~1 s 안에 `0x4e3d469` 읽기 `0xd`로 종료 |
| E2 하니스 수정 | `s11lib.py`의 두 줄을 `if a.side not in globals().get("CAPS", {}): cap_install(a)` 식으로 1회만, `cap5_lib.py`·`s11drive.py`의 `CAPS = {}`/`DRV = {}`를 `globals().get(...) or {}`로 | E1과 같은 순서로 5회 exec + 10분 유휴에도 종료 없음 |
| E3 원인 분리 | E1에서 `cap_install`만 3회 / `drv_install`만 3회 / 둘 다 하되 이전 스크립트를 `unload()`한 뒤 새로 적재 / `gc.disable()` 상태로 3회 | 어느 조합에서 죽는지로 D3D 장치 누적·훅 겹침·GC 해제를 가른다 |
| E4 키 배제(확인용) | Frida 없이 수동 로그인 후 필드 10분 유휴(17키 그대로) | 종료 없음 |
| 기록 보강 | 예외 처리기에 `Process.findRangeByAddress(details.address)`(base·size·protection·file), `details.context` 전 레지스터, `Thread.backtrace(details.context, Backtracer.FUZZY)` 추가 | 영역이 Frida 할당(파일 없음, rwx 소페이지)인지 드라이버 매핑인지 판정 |

권장(하니스 쪽, 실험과 별개로): `cap_install`/`drv_install`을 세션당 1회로 만들고, `CAP_JS`의 임시 장치를 Present 주소를 얻은 뒤 `Release`(vtable 2)한다. 하니스는 `verifier` 소관이므로 여기서는 고치지 않았다.

## 2. 취소한 버프가 재로그인 때 되살아남

### 2.1 580 GS 동작 (정적 확인: `580server2\evidence\GameServer\pseudocode.ndjson.gz`)

| 단계 | 주소 | 내용 |
| --- | --- | --- |
| `PqUnuseSkill` 처리 | `0x656540` | `sub_4A8EF0(skill)`==0 → 결과 3. 사용 목록(this+3772, 48 B)에서 SkillID가 같은 원소를 찾으면 `sub_53CE80(this+955*4, CharacterID=this[681], SkillUsingIDX=원소+0)`. 실패 && PC방 아님 → 결과 1. 성공 → `sub_656930(0,0)` 재계산 후 결과 0 |
| 취소 본체 | `0x53CE80` | 목록에서 SkillUsingIDX가 같은 원소를 찾아 `v29 = 원소+44`, `v27 = 원소+36`, **원소를 지운다**(`sub_5497A0`: 뒤 원소를 memmove, end -= 48). `v21 = max(0, v29 - (now - v27))`. `SetSkillUsingCancel(@CharacterID=a2, @SkillUsingIDX=a3, @AffectRemainTick=v21, @Result OUT)`. exec 성공 && `@Result==0` → 참 |
| 적재 | `GetSkillUsingList` → 행 열 4·5 → 원소 +40·+44 | 설치된 본문(DB 확인)은 `SkillUsingIDX, SkillID, SpentSP, WaitRemainTick, AffectRemainTick, WaitTime, AffectTime, Param0..3` 순서이고 **WHERE CharacterID만**(필터 없음). 그러므로 원소 +44 = 적재 시 `AffectRemainTick`, v21 = 지금 남은 효과 ms |

참고: `analysis-v2\10-server580\GameServer\db\contracts-part1.md` #103의 열 4~7 이름(WaitTime/AffectTime/WaitRemainTick/AffectRemainTick, `추론`)은 실제 본문 순서와 어긋난다. 실제는 열 4 WaitRemainTick → +40, 열 5 AffectRemainTick → +44, 열 6 WaitTime → +12, 열 7 AffectTime → +16(정적 확인: DB 정의 + 계약의 오프셋).

### 2.2 우리 프로시저 (정적 확인: DB `OBJECT_DEFINITION` = `active-skills627.sql` 130~144행)

```sql
SET @Result=1; IF @AffectRemainTick<0 RETURN;
UPDATE dbo.SkillUsingInfo SET AffectRemainTick=CASE WHEN AffectRemainTick>@AffectRemainTick THEN @AffectRemainTick ELSE AffectRemainTick END
WHERE CharacterID=@CharacterID AND SkillUsingIDX=@SkillUsingIDX;
IF @@ROWCOUNT=1 SET @Result=0;
```

행을 남기고 남은 시간을 "지금 값"으로 맞출 뿐이다. 590 원본(`analysis-v2\30-db590\sql\GameDB00\dbo.SetSkillUsingCancel.sql`)은 아무것도 안 하고 `@Result=0`인 자리표시자다.

### 2.3 부활 경위 (실기 기록 + 정적 확인)

1. `native-stage18-b1\j18.out`: 취소 → `PrUnuseSkill` 결과 0, `PcUpdateSkillUsing`. DB 1303 `AffectRemainTick` 569397 → **108625**(= GS가 넘긴 v21), 행 유지.
2. GS 메모리에서는 원소가 지워졌으므로 5분 주기 `SetSkillUsingRemainTick`이 이 행을 다시 건드리지 않는다 → 값 고정.
3. 다음 로그인: `GetSkillUsingList`가 행을 그대로 올린다 → 변신 재적용(108 s). 세션이 짧거나(하니스 종료 82~331 s) 갱신 전에 끝나면 값이 거의 그대로 남아 매 로그인 되살아난다.
4. 백업 행 `(12579, 52, 1303, …, WaitRemainTick 469974, AffectRemainTick 0)`(`s18-allUSER-19-22-backup.txt`): 한 세션에서 효과가 0까지 줄었지만 `WaitRemainTick`>0이라 `SetSkillUsingRemainTick`의 삭제 조건(둘 다 0)에 걸리지 않고 남았다. 이 상태(효과 0, 대기>0)에서 로그인 때 GS가 효과를 다시 거는지는 **미확인**(아래 수정안은 행을 지우므로 이 질문이 필요 없다).

일반 부적: `PqUnuseSkill` 처리는 스킬 ID별 분기가 없고(분류 함수만 봄) 같은 `0x53CE80`를 탄다 → 1001~1006·1101~·1303 모두 같은 결함(정적 확인). 16차 실기 기록 "1005 취소 → `AffectRemainTick` 3600000 → 3544040, 행 남음"(`native-stage16-live.md` 45행)과 일치.

다른 호출자(`PqUseCharmItem` 교체, `PqUseSkill`, `PqAffectedSkill`)는 취소 뒤 곧 `AddSkillUsing`이 같은 SkillID 행을 `DELETE` 후 넣으므로 증상이 드러나지 않는다.

### 2.4 수정 SQL (sql-impl에게)

GS 메모리와 같게 행을 지운다. `@AffectRemainTick`은 쓰지 않는다(GS가 남은 효과 ms를 넘김, 로그용). 행이 없어도 GS 메모리는 이미 지워졌으므로 `@Result=0`(590 자리표시자와 같은 규칙). 인자 순서·타입은 GS 바인딩 그대로(@AffectRemainTick은 IN).

```sql
ALTER PROCEDURE dbo.SetSkillUsingCancel
    @CharacterID int,
    @SkillUsingIDX int,
    @AffectRemainTick int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=0;
    DELETE dbo.SkillUsingInfo
    WHERE CharacterID=@CharacterID AND SkillUsingIDX=@SkillUsingIDX;
END;
```

- 같은 내용을 `runtime-627-headless-20261123-112708\active-skills627.sql` 130~144행에 반영(스냅숏 `raycity-627-server\database\sql\active-skills627.sql`은 사용자 지시 때만).
- 기존 잔여 행: DB만으로는 "취소된 행"을 가려낼 수 없다(취소 표시 열이 없음). 12579의 1303은 18차에 이미 지웠고, 현재 12579 행(603·604·1001~1006)은 정상 사용 중인 것이다(DB 확인). 별도 정리 SQL은 제안하지 않는다.
- 결과 영향: 취소한 스킬의 대기 시간(쿨다운)도 사라진다. GS 메모리에서도 원소째 지워지므로 같은 세션 안의 동작과 일치한다.

## 3. VIP 카드 603/604

### 3.1 오른클릭 취소 거절 = 클라 사양 (정적 확인: 627 클라 의사코드)

- 버프 버튼 처리 `0xA877F4`: `hasSkillCancel` 설정이 참이고 `CharmButton`이면 `sub_4AD51B(SkillID)` → 0이면 `stPromptUnuseSkillForbidden`("취소가 불가능한 스킬입니다.", `string-bag.csv` 766행) 표시 후 끝(송신 없음), 1이면 `stPromptUnuseSkill` 확인창 → 예 → `PqUnuseSkill{u16 SkillID}`.
- `sub_4AD51B`: `a1 <= 0x44F`, `< 0x44D`, `<= 0x25D`, `>= 0x259` → **0**. 즉 601~605는 취소 불가. 1001~1006(`0x3E9..0x3EE`) → 1, 1201~1212(`0x4B1..0x4BC`) → 1, 1301~1303(`0x515..0x517`) → 1.
- 같은 함수가 툴팁의 `stRightClickToCancel` 줄을 정한다(`0xA87DD7`). 18차 VIP 툴팁에 그 줄이 없던 것과 일치.

서버 쪽 정합(선택): DLL `vipskill` V2 훅은 `0x4A8EF0(603|604)`에 1을 돌려 서버의 `PqUnuseSkill`도 603/604 취소를 받아 준다. 클라가 보내지 않으므로 실해는 없지만, 클라와 맞추려면 V2를 `PqUseCharmItem` 호출 지점 `0x657B0C`에만 적용(또는 호출자 반환 주소 `0x6565D5`이면 원래 경로)하도록 바꾼다. 규칙 결정 사항이며 필수는 아니다.

### 3.2 재사용 시 교체 = 580 서버 규칙 (정적 확인: GS `0x6578B0` 의사코드 328~381행)

```
v226 = sub_4879D0(packet+20 /*아이템ID*/)    // a1 == 15181 || a1 == 15182
v241 = 같은 SkillID 사용 중
v228/v239 = 인스턴스 값 4개 비교(새 것 큼/작음), 1303이면 항상 v228=1
if (v226 && v241 && !v228 && !v239) v213 = 남은 시간   // 합산은 이 경우만
v242 = v213 + 1000 * 인스턴스 지속(초)
```

- 20071/20072는 15181·15182가 아니므로 `v213=0` → 합계 = 604800000 ms. 18차 GS 로그 `charm skill 603 passes the duration test #3: 604800000 ms in all`과 일치. 이어 값이 같으므로 `{7}` 아님 → 기존 효과 취소(`SetSkillUsingCancel`) + `PcUnsetSkill{603}` + 새 항목(7일). 18차 응답 순서와 일치.
- 기존 명세의 "같음 → 시간 합산"은 `sub_4879D0` 조건을 빠뜨린 것이다(`charm-use-failures.md` 1.2절 6행, 2절 217행; `native-round16-vip-skills.md` 2.1절 `[ebp-0ECh]` 설명, 2.2절, 5절 기대 "약 14일"). 이 문서들의 기대값을 "교체(7일)"로 고쳐야 한다.
- KR 원본 기대(추론): 클라는 603/604 중 하나라도 사용 중이면 `stPromptForceUseSameCharm`("이미 같은 종류의 부적을 사용중입니다. 그래도 아이템을 사용하시겠습니까?", `string-bag.csv` 3669행)을 띄운다(`charm-use-failures.md` 2절 CL `0xBA6E02`). "그래도 사용" 문구는 덮어쓰기와 맞고 합산을 알리는 문구는 없다. KR 캐시 스킬 정의 설명은 "태국용 VIP Card 1일권/7일권"뿐이고(`skills.csv` 61·62행) 기간 연장을 말하는 아이템 설명은 찾지 못했다. 627 서버 바이너리가 없어 KR 서버의 실제 규칙은 **미확인**.
- 판정: **결함 아님**. V1(14일 상한)은 합산이 없어도 필요하다(7일 = 604800000 > 100시간 360000000).
- 별개 데이터 문제(선택): 603 "1Day"의 인스턴스 지속이 KR 원본 정의부터 604800 s(7일)다(`skill-instances.csv` 191행). 1일로 할지는 `native-round16-vip-skills.md` 8절 선택 SQL의 규칙 결정 사항.

## 4. 메울 위치

| 건 | 어댑터·DLL | SQL | 하니스 |
| --- | --- | --- | --- |
| 1 | 없음 | 없음 | `s11lib.py`·`cap5_lib.py`·`s11drive.py` 1회 적재화, 임시 D3D 장치 해제, 예외 기록 보강(1.5) |
| 2 | 없음 | `SetSkillUsingCancel` DELETE(2.4) | 없음 |
| 3 | (선택) V2 훅을 `0x657B0C` 호출에만 | (선택) 603 지속 86400 | 없음. 기존 명세 문구 정정 |

## 5. 검증 방법

1. E1~E3(1.5). 성공 기준: E1 재현, E2 무종료 10분 이상.
2. 2.4 설치 뒤(서버 정지 상태에서): 12579로 1005 부적 사용 → 오른클릭 취소 → `PrUnuseSkill` 결과 0 → `SELECT * FROM SkillUsingInfo WHERE CharacterID=12579 AND SkillID=1005` **0행** → 재로그인 `skillusing_dump`에 1005 없음, 버프 칸에 아이콘 없음. 1303(변신)도 같은 절차로 재로그인 뒤 버스 변신 없음과 레전드 703 시전 가능 확인.
3. 회귀: 같은 부적 교체(12070 → 20175, `PcUnsetSkill` 후 새 행 1개), 만료 삭제(`SetSkillUsingRemainTick`)가 그대로인지.
4. VIP: 추가 확인 불필요(18차 관찰이 정적 분석과 일치). V2 범위를 바꾸면 `PqUnuseSkill{603}` 패킷 주입 시 `PrUnuseSkill` 결과 3.

## 6. 남은 불확실성 (영향 큰 순)

1. 0x04E3D469의 정체(Frida 트램펄린인지 D3D 드라이버 코드인지)와 세 번째 적재가 왜 죽이는지: 정적으로 못 가름 → E3 + 기록 보강. 하니스 원인이라는 판정 자체는 17차 b1 증거로 굳다.
2. 효과 0·대기>0 행을 GS가 로그인 때 다시 거는지: 미확인. DELETE 수정이면 무관하나, 자연 만료 뒤 대기만 남은 행(예: 1303 WaitTime=AffectTime이 아닌 경우)은 여전히 생길 수 있다.
3. KR 627 서버의 VIP 재사용 규칙(합산 여부): 바이너리 없음. 클라 문구로는 교체 쪽이 자연스럽다(추론).
