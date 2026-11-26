# 22차 실기 후속: 길드 스킬 UI 차단, 주유소 NPC, 2200(모드 5 방), 207, 첫 길드 주유 금액, 12028 거절

작성 2026-11-26, re-analyst. 정적 분석, 로그 읽기, DB SELECT만 했다(서버·클라 기동, DB 쓰기, IDA 쓰기 없음).
표기: `정적 확인`(의사코드에서 직접 읽음), `DB 확인`(SELECT), `로그 확인`(서버 로그 직접 읽음), `추론`, `미확인`.
의사코드 출처: MA `580server2\evidence\MessengerAgent\pseudocode.ndjson.gz`(+ 주석본 `analysis-v2\_work\ma-db\a_*.c`), GS `580server2\evidence\GameServer\...`, 627 클라 `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz`.

## 0. 기존 보고와 다른 점 (먼저 읽을 것)

1. `native-stage22-live.md` 결함 1의 추정 "MA 가 로그인 경로에서 길드 스킬 목록을 읽지 않는다"는 절반만 맞다. MA는 **로그인 경로에서 원래 읽지 않는다**(설계). 목록은 길드 캐시 적재 때 한 번만 읽는다. 진짜 원인은 **길드 2가 MA 기동 직후, CS가 콘텐츠 키를 보내기 전에 캐시에 올라가 `hasNewGuild2010`이 거짓인 채로 스킬 표를 비워 두었고, 그 캐시가 서버를 끌 때까지 재적재되지 않는 것**이다(1.2). SQL 데이터·프로시저 계약은 정상이다.
2. `PcUpdateGuildSkill`의 580 MA 쓰기와 627 클라 읽기는 **바이트 단위로 같다.** 변환은 필요 없다(1.3).
3. 결함 5(텔레포트가 지붕 위)는 하니스 높이 문제가 아니라 **맵이 다른 것**이다. 주유소 NPC는 전부 마을 맵(지역 4097~4101)에 있고, 22차 캐릭터는 바깥 필드(필드 코드 32638, 지역 0)에 있었다(2.2).
4. 결함 2(첫 길드 주유 13,425원)는 **결함이 아니다.** 580 원본 규칙이다(5절).

---

## 1. 길드 스킬 UI ("획득"만 보이고 "사용"이 안 나감)

### 1.1 결론
`PcUpdateGuildSkill`이 빈 목록이라 클라의 "보유 여부"(`isAcquiredSkill`) 판정이 801~824 전부 거짓 → 버튼 "획득", `0x57A453` 은 조용히 0. 빈 목록의 원인은 MA 길드 캐시의 적재 시점(키 경합). **수정은 MA DLL**(콘텐츠 키 `hasNewGuild2010/2011` 조회를 항상 참으로). SQL 변경 없음.

### 1.2 원인 사슬
| # | 사실 | 근거 | 상태 |
| --- | --- | --- | --- |
| 1 | 클라 `0x57A453(skill)`: `sub_57900D`(정의 표 `this+0x80`에 있나) 통과 뒤 `v310 = sub_57C5EC(skill) ∥ sub_580786(skill) ∥ 종류==9`. 거짓이면 메시지 없이 0 반환(송신 없음). 길드 범위(`sub_4AD844`: 800 < id < 825)는 추가로 `sub_526FE3()`(상수 1) | CL `0x57A453`, `0x4AD844`, `0x526FE3` | 정적 확인 |
| 2 | `sub_57C5EC` = 스킬 데이터 객체(`관리자+280` 포인터)의 맵 `+44`(키 u16) 또는 `+68`(키 u16)에 그 ID가 있나. Lua `isAcquiredSkill`(`0x58490E`)도 같은 함수 → 길드 버프 탭 "획득"/"사용·강화" 분기 | CL `0x57C5EC`, `0x580786`, `0x584AAA`("isAcquiredSkill") | 정적 확인(버튼 분기가 이 Lua 함수를 쓰는 것은 `추론`: UI 스크립트 미독해) |
| 3 | 두 맵의 길드 범위(801~824)를 채우는 곳은 `PcUpdateGuildSkill` 처리기 `CL 0x57FF66` 하나: 기존 맵에서 길드 범위가 **아닌** 항목만 남기고, 패킷 `+48` 맵 → 데이터 `+44`, 패킷 `+20` 맵 → 데이터 `+68`로 합친다. **빈 패킷은 길드 스킬을 지운다** | CL `0x57FF66`(구독 `0x5780D6`) | 정적 확인 |
| 4 | MA `PcUpdateGuildSkill` 송신 `0x496180`: 새 패킷(ctor `0x423BA0`)의 `+20` 맵에 **길드 객체 `+204` 표를 복사**(`0x49B800`)만 한다. `+48` 맵은 비워 둔다. 로그인 경로(`0x47ED50`→`0x4A0360`, DLL `guild_login`이 부름)에서 DB를 다시 읽지 않는다 | MA `0x496180`, `0x49B800`, `0x423BA0` | 정적 확인 |
| 5 | 길드 `+204` 표를 채우는 곳은 캐시 적재 `0x490D60`뿐(획득 `0x495740`은 한 항목 추가). 적재 시 **`hasNewGuild2010`이 참일 때만** `GetGuildSkillList`·`GetSkillImproveList`를 부르고, 종류 5·6 스킬을 `+204`에 넣는다. `hasNewGuild2011`이 참일 때만 `GetGuildOilSkill` | MA `0x490D60` | 정적 확인 |
| 6 | 캐시 `getGuild 0x4A0BE0`: 512 버킷에 있으면 그대로 반환, 없을 때만 `new GuildInstance(0x4904B0)` → 적재. 키가 나중에 켜져도 재적재하지 않는다 | MA `0x4A0BE0` | 정적 확인 |
| 7 | MA 가 hello 때 받는 `PcUpdateContentsSetting`은 매 기동 **8바이트**(빈 맵). 맵이 실린 두 번째 패킷(188·310바이트)은 CS 의 60초 재적재(`CS 0x0044B6D0` → `0x00449AE0`) 뒤에 온다. 22차 04:58:06 기동도 첫 패킷 8바이트 | `server\Agent\Messenger\log\packet_0001.log`(UTF-16): 20261125-211653·224753 세션은 2개(196·318B), 그 밖 모든 기동은 1개 8B | 로그 확인 / 빈 맵이라는 해석은 `추론`(크기로만 판단) |
| 8 | MA `GuildSystem::update`(10초 타이머 `0x4A1C20`)는 첫 틱에 날짜 비교(`0x4DF610`, 저장값 0)가 참 → 존 목록(`0x4692D0`)의 존마다 소유 길드를 `0x4A26D0(길드,1)` → `getGuild` 로 적재한다. 존 1~10 소유자 = 길드 2 | MA `0x4A1C20`, `0x4A26D0`; `GameDB00.dbo.ZoneInfo` 10행 모두 2 | 정적 확인 + DB 확인. 첫 틱이 실제로 기동 10초 안에 돈 것은 `추론` |
| 9 | 따라서 길드 2 는 기동 후 약 10초에 키 없이 적재(+204 비어 있음, 오일 정보도 미적재) → 04:59:15 로그인 때는 키가 켜져 있어 `0x4A0360`이 돌고 `PrGetGuildGP`는 나가지만, `PcUpdateGuildSkill`은 비어 있는 캐시를 그대로 보낸다 | 위 4~8 | `추론`(강함) |
| 10 | 22차 보고의 `GetGuildSkillList` 2회(05:01:33, 05:12:05)는 MA 재적재가 아니다: 그 뒤 05:05:32(12585)·B1 로그인도 빈 목록. 시험자의 수동 SELECT 였을 가능성(`미확인`). 지금 LocalDB 는 재시작돼 통계가 비어 다시 볼 수 없다 | `sys.dm_exec_procedure_stats` 0행 | DB 확인 |

DB 쪽은 정상(`DB 확인`): `GetGuildSkillList 2` = (SkillID smallint, SkillLevel smallint) 13행 801~806, 808~810, 821~824; `GetSkillImproveList 2` = (smallint, tinyint, smallint) 0행; `GetBonusGuildSkillPoint 2` = 0; `GetContentRelease 'KR'` 19행에 두 키 'true'.

### 1.3 `PcUpdateGuildSkill` (0x4180070A) 레이아웃 — 580 MA 쓰기 vs 627 클라 읽기
| 오프셋(객체) | 필드 | 타입·폭(와이어) | 조건 | 580 MA | 627 클라 | 근거 주소 | 상태 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| +20 | 길드 스킬·강화 맵 | u32 개수 N, N×{u16 SkillID, u16×7 강화 레벨(종류 0~5, 6번째 칸 v100)} (LE) | 없음 | 쓰기 `0x423CD0`→`0x423690`/`0x459940`. 값 = 길드 `+204` 표 | 읽기 `0x42C559`→`0x42C00B`/`0x4ACB2B` → 데이터 `+68` | 위 + `analysis-v2\50-diff-580-627\auto\diff-auto.csv`(same) | 확인 |
| +44 | u8 | 1B | 없음 | `0x496180`이 쓰지 않음(생성자도 0 초기화 안 함 — 값 미정) | `0x57FF66`에서 읽지 않음 | ctor `0x423BA0`, CL `0x57FF66` | 확인(값은 미정이나 무해) |
| +45 | u8 | 1B | 없음 | 같음 | 같음 | 같음 | 확인 |
| +48 | 스킬 레벨 맵 | u32 개수, ×{u16, u16} | 없음 | 비움 | 데이터 `+44` | MA `0x423040`, CL `0x42BAAB` | 확인 |

판정: 차이 없음. `+20` 맵만 차도 `sub_57C5EC`가 참이 된다(데이터 `+68` 검사). 변환 불필요.

### 1.4 길드 스킬 경로 표 (MA 처리기, 응답 대상은 요청자)
| 동작 | 클라 송신(연결 "messenger") | MA 처리기 | 검사(실패 코드) | DB(순서) | 응답 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| 사용 | `PqUseSkill` | `0x4819B0`→`0x4962F0` | `hasNewGuild2010`, 정의, 직위 ≥0xFE, GP ≥ 정의 비용. 보유 여부는 보지 않음 | `SetGuildPoint(−비용, 120)` | `PrUseSkill`, 길드원 `PcAffectedSkill`, GS·RA `PcNotifyGuildSkillUsing` | 정적 확인(문서) + 22차 주입 실기 |
| 획득 | `PqAcquireGuildSkill` | `0x482580`→`0x495740` | 정의 없음 1 / 남은 포인트(길드 `+240`, **signed i16**) ≤0 → 4 / GP < 5000(종류 5) 또는 10000(그 밖) → 2 / `AddGuildSkill` RET≠0 → 1 | `AddGuildSkill(@GuildIDX,@SkillID,@SkillType=정의+16,@SkillLevel=1)` → 메모리 표 추가 → `SetGuildPoint(−5000/−10000, 120)` → `AddGuildHistory(110)` → `GetBonusGuildSkillPoint` | `PrAcquireGuildSkill{u8}`(클라 `0x57EEFF`: 0 성공, 1~4 메시지), `PcUpdateGuildSkill`, `PrGetGuildGP`, `PcUpdateSkillPoint` | 정적 확인(`a_495740.c`) |
| 강화 | `PqImproveSkill` | `0x481D20` | 기본 7, 스킬 없음 4, 직위 8, GP 9 | `SetGuildSkillImprove(@ImproveLevel=1,@GuildPoint=비용)` | `PrImproveSkill{+20 레벨, +22 코드}`, `PcUpdateGuildSkill` | 정적 확인(문서) |

남은 포인트 = `GuildLevel/5 + 1 − 보유 수 + 보너스`(`analysis-v2\...\guild-zone-data-model.md` 3.4). 길드 2: 레벨 5 → 2 − 13 + 0 = **−11**. 수정 뒤에는 13개가 이미 보유로 보이므로 "획득"은 필요 없고(전부 "사용/강화"), 추가 획득은 코드 4로 거절되는 것이 원본 규칙이다. 지금(빈 표)은 남은 포인트가 2라 "획득"을 누르면 `AddGuildSkill`이 이미 있는 행에서 실패(1)할 것이다(`추론`: 프로시저 중복 처리 미독해).

### 1.5 메울 위치
**MA DLL(adapter-impl, `native627\src\ma\`)** — 권고안 A:
- `MA 0x473F50` 디투어. 원형 `char __thiscall(ConfigMap* this, const wchar_t** key, char* default)`, 스택 인자 2개(`ret 8`; 프롤로그·끝 바이트는 구현자가 EXE에서 읽어 `RC627_HOOK`/`RC627_EXPECT`로 고정). 동작: `*key`가 `L"hasNewGuild2010"` 또는 `L"hasNewGuild2011"`이면 1 반환, 그 밖은 원래 함수. 이 게터를 이 두 키로 부르는 곳은 MA 8개 함수(`0x4725A0`, `0x4738E0`, `0x4815B0`, `0x490D60`(2), `0x491930`, `0x491B80`, `0x4962F0`, `0x4A0360`)뿐이라(`정적 확인`) 다른 기능에 영향이 없다. 627 전용 서버에서 두 키는 항상 켜야 하므로 규칙 변경도 없다. 스위치: `[features] guild_keys_forced`(기본 on).
- 대안 B(채택하지 않음): 로그인 때 `+204`가 비어 있으면 `0x490D60` 재적재 — 락(`+65`)·멤버 목록 재구성 부작용이 커서 비권고.
- 대안 C(별건, 선택): CS 가 기동 직후 `GetContentRelease`를 먼저 읽고 나서 hello 에 실어 보내게 CS 를 고침. GS 의 `PrFirstPacket` 맵도 첫 60초 동안 비는 같은 문제를 같이 없앤다(`60-server627-spec\settings\recommended-627kr.md` 159행). 이번 결함에는 A 로 충분.

**SQL(sql-impl)**: 없음.

### 1.6 검증 방법
1. (원인 판별, 수정 전에 해도 됨) 서버 7종 기동 → **70초 이상 기다린 뒤 MA 만 재기동**(CS 가 이미 맵을 가진 상태에서 hello) → 12579 로그인. 기대: `PcUpdateGuildSkill` 이 13개. 그러면 1.2의 경합이 원인으로 실기 확인된다. MA `packet_0001.log`의 `PcUpdateContentsSetting` 크기가 8이 아닌지도 본다.
2. (수정 후) 정상 기동 → 곧바로 12579 로그인: MA 로그 `guild_keys_forced` 설치 줄, 클라 rx `PcUpdateGuildSkill` +20 맵 개수 13(키 801..806,808..810,821..824), 클라 데이터 `[관리자+280]+68` 맵 13개.
3. 화면: 메신저(R) → 길드 → 길드 버프 탭: "사용/강화". "사용" 클릭(또는 `0x57A453(801)` 호출) → 송신 `PqUseSkill`(messenger) → `PrUseSkill{801,0}`, NP −100, 12585 `PcAffectedSkill`.
4. 강화 1회: `PqImproveSkill` → `PrImproveSkill` 코드, `GetSkillImproveList 2` 행 생김, 이어지는 `PcUpdateGuildSkill`의 7칸 중 해당 칸 +1.
5. DB: 기동 직후 `GetGuildSkillList`·`GetGuildOilSkill` 실행 통계가 기동 시각 근처에 1회 이상.

---

## 2. 주유소 NPC

### 2.1 정의 (`DB 확인`: `GameDefinition.RC_QuestNPCJobList` JobId 2 ⨝ `RC_QuestNpcList` ⨝ `RC_GetRegenPosList`)
| NPC ID | 이름 | 지역(RegionId) | 서 있는 위치 PositionStand | JobId 2 Param1(단가)/Param2(화폐) |
| --- | --- | --- | --- | --- |
| 7 / 1000 | 머슴이 | 4097 | (235,163,−0.85) / (235,160,−0.82) | 75/0 / 0/0 |
| 28 / 1008 | 빨간모자아가씨 | 4098 | (71,124,−2.19) / (69.98,124.50,−2.16) | 75/0 / 0/0 |
| 35 / 1013 | 애교씨 | 4099 | (720.25,472,13.34) / (720.49,472.61,13.35) | 75/0 / 0/0 |
| 76 / 1018 | 려선 | 4100 | (258,332,0.98) / (260,332,1.00) | 75/0 / 0/0 |
| 255 | 한체형 | 4101 | (32,18,0) | 75/0 |
| 82, 190 | 출장나온 해왕, 치어걸 수준 | 8193, 8194 | (179,206,0), (261,247,10.5) | 8/1(RP) |

### 2.2 왜 22차에 안 보였나
- 필드 코드 = `gx | gy<<8 | region<<16`, `gx = floor((x+512000)/512) − 872`(`round19-mission-dealer-gate.md` 1.2, 정적 확인 + 실기 값 일치). 바깥 필드는 region 0(32638 = 0x7F7E). 지역 4097~4101 은 **마을 맵**(19차: 0x10048080 = 4100 마을).
- 22차는 필드 32638(region 0)에서 마을 좌표로 텔레포트했다 → 그 좌표에 NPC 가 없고, 하니스 방식 A(`0xB3AC1D`)의 지면 보정(z+500에서 아래로)이 바깥 필드의 건물 지붕에 닿았다(z 76). `추론`(강함).

### 2.3 주유 창을 여는 조건
| 단계 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 열기 | 주유 NPC(Job 2) 대화 메뉴 → 주유 창. 구역 트리거가 아니다: 일반 주유 요청 `PqChargeFuel{+20 NPC ID, +24, +28 목표}`가 NPC ID 를 싣고, GS `0x57BEE0`이 NPC(`0x6A0440`)와 서비스 종류 2 를 찾지 못하면 2 로 거절 | GS `0x57BEE0`(handlers-part1 행 112) | NPC 대화로 연다는 것은 `추론`(클라 창 열기 함수는 미독해; 목록 요청 송신자 `CL 0xCA8B81`의 호출자 `0x51C4C5`, `0x7DAE88`, `0x7DBC63`, `0xB5AAB5`, `0xD0525F`) |
| 목록 | 창이 열리면 `PqGetGuildFuelList` → `PrGetGuildFuelList`(22차 로그인 때 10줄 수신 확인) | `round20-skill-remaining.md` 2.2 | 정적 확인 + 실기 |
| 길드 줄 | `hasNewGuild2011` 참 + 목록에 (존 소유 길드, 오일 정보) 있는 줄 → 선택 시 `PqChargeGuildFuel{u16 존, u32 소유 길드, f32 현재, f32 목표}`(`CL 0xCA8C3C`, 선택 `0x7DBBC7`) | 같음 | 정적 확인 |
| NPC 위치 검사 | 길드 주유(`0x65C510`)는 NPC·거리를 보지 않는다 | GS `0x65C510` | 정적 확인 |

7 과 1000 중 GS 가 실제로 내보내는 NPC(`PcAddNpc` 본문 +12)는 `미확인`(같은 이름·같은 지역의 두 벌). 1000 계열은 단가 0 이라 일반 주유가 무료가 된다(`추론`).

### 2.4 실기 절차 (verifier)
1. 서버 정지 중 백업 후 12579 시작 위치를 4097 마을, 머슴이 앞 약 8 m 로:
   ```sql
   -- 백업: SELECT CharacterID,StartPos_TownCode,StartPos_FieldCode,StartPos_X,StartPos_Y,StartPos_Z FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=12579
   UPDATE GameDB00.dbo.RC_CharacterInfo
      SET StartPos_TownCode=4097, StartPos_FieldCode=268533888,   -- 0x10018080: gx 0x80, gy 0x80, region 0x1001
          StartPos_X=235.0, StartPos_Y=152.0, StartPos_Z=0.0
    WHERE CharacterID=12579;
   ```
   (x 235, y 152 → gx = gy = 128 = 0x80. 좌표가 도로 위인지는 `미확인` — 차가 끼면 y 를 155~158 로.)
2. 로그인 → `PrEnterField` +8 = 268533888 확인(아니면 중단). `PcAddNpc` 본문 +12 에 7 또는 1000 이 있는지 기록.
3. NPC 쪽으로 저속 접근(텔레포트하지 말 것; 꼭 하면 방식 A 대신 z 를 직접 주는 방식 C, z = PositionStand z + 0.3).
4. NPC 대화 → 주유 → 창에 `PrGetGuildFuelList` 10줄, 길드 2 줄 선택 → 목표 연료 입력 → `PqChargeGuildFuel` → `PrChargeGuildFuel{0, 연료}`, `PcUpdateGuildFuelUsing`. 일반 줄도 1회(`PqChargeFuel{+20 = 대화한 NPC ID}` → `PrChargeFuel{0}`, 첨가제 0).
5. 대안 경로: 아이템 11740 마을포탈권(`PqUseTownPortalItem` `GS 0x59CD90`) — 어느 마을로 가는지 `미확인`.

---

## 3. 스킬 2200 업다운 캡슐 — 모드 5 방

| 항목 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 클라 조건 | 현재 방 객체 `+349` 바이트 원값 5(`CL 0x48522A`가 4 로 변환)일 때만 사용, 아니면 `stOnlyCrRace` = "급별 레이싱 중에만 사용 가능합니다." | `round20-skill-remaining.md` 238행, `CL 0x48522A`, 문자열 `db-seeds\string-bag.csv` | 정적 확인 |
| 모드 5 의 정체 | **급별 레이싱(CrRace) = RA 매치 시스템의 매치 방.** RA `MatchGroup` 의 `type` 기본값이 `CrRace`, 클래스 Alpha/Beta/Delta/Gamma(`SetClassRaceResult` @AlphaJoinCnt…). 같은 모드 4(원값 5) 방에서는 `0x57A453`이 일반 스킬 사용도 막는다 | `analysis-v2\10-server580\RaceAgent\files\schemas\matchgroup.md`, `native-ra-features.md` 3.3 | 문자열·구조로 `추론`(강함). RA 가 매치 방에 +349 원값 5 를 주는 필드는 `미확인` |
| 방을 만드는 UI·패킷 | 사용자가 방을 만들지 않는다. 매치 그룹이 열린 동안 클라가 `PqRaceMatchEnter`(RA `0x41B190` → `registerForMatch 0x46EB20`)로 신청, `PqRaceMatchAccept`(`0x41B370`)로 수락 → RA 가 방 생성 | `analysis-v2\10-server580\RaceAgent\overview.md` 5절 | 정적 확인(처리기), 클라 UI 위치 `미확인` |
| 매치 그룹을 여는 법 | (1) CS `event.xml` `<matchEvent>` 일정 → `PcUpdateEvent` → RA `0x4B6310` 이 `match.xml`(국가 접미사 → `match@kr.xml`)을 연다. **런타임 `server\CenterServer\event.xml`에는 `<matchEvent>` 블록이 없다**(원본 580 은 있었으나 endDate 2019). (2) GM `PqCheatCode`(RA `0x41B4A0`) — **RA DLL `cheat_block`이 항상 막는다**(`native627\src\ra\hook_table_ra.h` 196행) | 파일 확인, `matchgroup.md` 1절 | 정적 확인 |
| RA 지원 | 580 RA 매치 경로 + DLL C20(match_member)·C21(match_fee)·E13(보상 선택)이 있다. 매치 방 실기는 한 번도 없음 | `native627\src\ra\ra.h`, `native-ra-features.md` | `미확인`(실기) |

실기 절차(설정 변경은 verifier 또는 adapter-impl, 원본 보존): `event.xml` 사본을 고쳐 원본 580 의 `<matchEvent>`(eventInfo `match` + `<matchGroup>match.xml</matchGroup>`)를 넣고 `<event id='9001' beginDate='20261101' endDate='20271231' beginWeekday='0' endWeekday='6' time='HHMM' eventInfo='match'/>`(HHMM = 시험 시각 몇 분 뒤) 한 줄. `RA\matchLog\` 에 `match_9001*` 이 없는지 확인. `match@kr.xml` 은 teamMemberCount 2·teamCount 1·fee 10 → 2클라(12579+12585, 각자 14526 보유)로 신청. 관찰: RA 로그 "Create new MatchGroup", 클라 `PrRaceMatchEnter`, 방 입장 후 방 객체 `+349` 값(5 기대), 14526 더블클릭 → `PqUseCharmItem` → DB `SkillUsingInfo` 2200 행. 2인이 안 되면 `match@kr.xml` 사본의 teamMemberCount 1, teamCount 2.

---

## 4. 레이서 스킬 207 "스킬 강화 포인트"

| 항목 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 정의 | SkillType 8, 설명 "차량스킬을 강화할 때 소모되는 수치를 증가시킵니다." 인스턴스 레벨 1, Param(unknow6) 1.0, needSP 0 | `RC_GetSkillList`, `RC_GetSkillInstanceList` | DB 확인 |
| 서버 | GS 포인트 함수(`0x4A8850` = f/2, `0x4A8870` = f−1, `0x4A88C0` 보유 수, `0x4A8940`/`0x4A89A0` 강화 합)는 207 을 보지 않는다. GS 상수 검색 0건(20차), GameDB00 프로시저 중 강화 포인트를 늘리는 것은 `RC627_RefundSkill`·`SetSkillImprove`(감소)뿐 | GS 의사코드, `sys.sql_modules` | 정적 확인 / DB 확인 |
| 클라 | 206 은 최대 SP +1.0(22차 실기). 207 의 소비 위치는 못 찾음(상수 207 은 무관한 `0x852114` 1곳) | CL 검색 | `미확인` |
| 판정 | 22차 G3(보유 유무로 강화 포인트 표시 3=3)과 합치면 "효과 소비자 없음" 후보. 원본에서도 강화 포인트 지급 시점(차량 레벨업)에 더해졌을 가능성이 있으나 그 지급식이 580 GS·현 SQL 어디에도 없다 | | `추론` |

실기 확인 방법: 207 보유·미보유 두 캐릭터(또는 전원 보유표 행 삭제 전후)로 **차량 레벨업 1회** 전후 `PcUpdateSkillPoint` 강화 포인트 증가량 비교. 같으면 "클라 사양(효과 없음)"으로 닫는다.

---

## 5. 첫 길드 주유 13,425원 — 결함 아님

`GS 0x65C510`(`정적 확인`): 길드 첨가제 단계(`GetGuildOilSkill` 첫 행 → 901~910)를 세션 캐시(`this+949`, 901~910)와 비교해 **모두 같으면** 충전량 = 목표 − 현재 연료(`0x536300`), **하나라도 다르면 충전량 = 목표 전체**(탱크 전체를 첨가제 연료로 교체). 비용 = `(int)((OilSetPrice + 75.0) × 충전량)`, 캐릭터 레벨 ≤10 이면 0. 세션 캐시는 로그인 때 연료 > 0.0001 이면 `GetOilSkillUsing`(그 차량의 `RC627_CarFuelSkill`)으로 채운다(`GS 0x65E8F0`). 12579 첫 주유 때 캐시 = 0(이전 첨가제 없음) ≠ 길드 20 → 76.7 L 전체 × 175 = 13,4xx, 세금 = 비용/5 = 2,685. 이후는 캐시가 같아져 차분만 청구(875, 1,750). 580 원본 규칙이며 손볼 것 없다. 세션 연료 값의 출처 문제가 아니다(현재 연료는 정상 66.7 이었을 것: `추론`).

## 6. 12028(전체 차량 스킬 취소권) — 차량 스킬 없는 캐릭터의 `PrUndoAllCarSkill{1}`

의도된 거절이다. GS `0x6537A0`은 DB `UndoAllSkill` 이 성공(@Result 0)했을 때만 아이템을 지운다(`정적 확인`, handlers-part3 행 243). `GameDB00.dbo.UndoAllSkill` → `RC627_RefundSkill @Mode=0` 은 그 캐릭터에 SkillType 2(차량) 스킬 보유 행(`RC_GetSkillListOwner.unknow1>0`)이 하나도 없으면 아이템 삭제·포인트 변경 없이 @Result=1(`DB 확인`: 프로시저 본문). 클라는 막지 않고 보내므로 거절 응답 1 + 아이템 유지가 정상(프로젝트 SQL 규칙, 원본 590 프로시저는 없음).

---

## 7. 남은 불확실성 (영향 큰 순)
1. 1.2 #7·#8(빈 맵 hello, 첫 틱 적재)은 로그 크기와 정적 경로로 세운 `추론`. 1.6-1 실험(MA 만 늦게 재기동)으로 갈린다. 만약 그래도 빈 목록이면 `0x496180` 직전의 `+204` 내용을 디버거로 봐야 한다(종류 5/6 판정 `0x4A6810`이 801~824 를 5/6 으로 주는지).
2. 버튼 "획득"/"사용" 분기가 `isAcquiredSkill` 하나인지(UI 스크립트 미독해). 수정 후 화면으로 확인.
3. 모드 5 = 급별 레이싱 매치 방(문자열 근거). RA 매치 방이 실제로 +349 = 5 를 내는지, 627 클라 매치 신청 UI 위치는 실기에서.
4. 마을 4097 시작 좌표(235,152)가 도로인지, GS 가 7·1000 중 무엇을 띄우는지.
5. 207 효과 위치.
