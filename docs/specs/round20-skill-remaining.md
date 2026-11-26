# 20차 스킬 실기의 미검증·결함 풀이 명세 (길드·주유·세이버·환급·나머지 묶음)

작성 2026-11-26, `re-analyst`. 정적 분석 + LocalDB SELECT + 20차 로그 읽기만 했다. 서버·클라·DB 쓰기·IDA 쓰기 없음.
표기: `정적 확인`(의사코드·SQL 본문에서 직접 읽음), `DB 확인`(SELECT), `로그 확인`(20차 클라 Frida 이벤트·서버 로그), `추론`, `미확인`.
주소: `CL` = 627 KR 클라(`Raycity627KR-analysis.pe` 의사코드), `GS`/`MA`/`RA` = 580 서버 의사코드(`580server2\evidence`).
기준 문서: `verify-20261125\native-stage20-live.md`(20차), `specs-20261125\skill-inventory-and-test-matrix.md`(이하 "인벤토리").

## 0. 먼저 읽을 것: 기존 문서·보고와 다른 결론

| # | 기존 서술 | 이 문서 | 근거가 더 강한 쪽 |
| --- | --- | --- | --- |
| 1 | 20차 결함 1 "NP 를 싣는 MA 길드 정보 응답의 GP 값 또는 읽는 위치 확인 필요", `GetGuildInfo` 본문 의심 | `GetGuildInfo`·`IDX_GuildInfo_Table`(GP 100000)은 정상이다. 클라 NP(`CL 0x01190568`)를 쓰는 패킷 2종(`PrGetGuildGP`·`PrGetGuildInfo`)이 **20차 D4~D7 로그인 7회 모두 한 번도 오지 않았다**. 원인 둘: (A) `GetContentRelease`에 `hasNewGuild2010`·`hasNewGuild2011`이 없다(MA 의 접속 처리·길드 스킬 사용, GS 길드 주유, 클라 길드 주유가 모두 이 키로 막힘) (B) 클라가 NP 요청을 첫 `PcUpdateGuild`(GS) 수신 때 한 번만 보내는데, 그 시점이 에이전트 로그인 응답보다 항상 앞서 MA 쪽 요청이 사라진다 | 이 문서(로그 7/7 + 의사코드 + DB) |
| 2 | 20차 결함 2 "환급 규칙(`RC627_RefundSkill`)이 강화 비용 2^(n−1) 합산" | 환급 값은 SQL 이 아니라 **GS 가 계산해 넘긴다**(`GS 0x004A8850`·`0x004A8870`·`0x004A88C0`·`0x004A89A0`). 공식은 "보유 차량 스킬 수 n 의 습득 비용 2^(n−1)" 기반이며, n 에 **전원 보유표의 공짜 501~510 이 들어가서** +256/+511 이 나온다. 우리 `BuyAPSkill`(1점) 와도 어긋난다 | 이 문서 |
| 3 | 20차 I절 152 "다음 단계 7,000,000" | 다음 단계(레벨 2) 가격은 **10,000,000**. 7,000,000 은 레벨 1 행(이미 전원 보유) | 이 문서(`GS 0x006529F0` 가 목표 레벨 행 가격 사용 + DB) |
| 4 | 인벤토리 2.2 / T29 "세이버 = 레이스 모드" | 101~109 는 **다크시티(`d1` 지역) PvE 세이버 매치 전용** 스킬. 진입은 아이템 19302 "다크시티 입장권"(종류 14, 값 2) → `GeDarkcityPortalDlg` | 이 문서(`CL 0x00ACDB10`·`0x009D09D3`) |
| 5 | 인벤토리 T21 "10001–10010 12488–12497 사용" | 10001~10010 은 클라가 **송신하지 않는다**(`CL 0x00BA711B` 첫 분기). 클라 사양 | 이 문서 |
| 6 | 인벤토리 T26 "MA 는 스킬 보유를 검사" 취지 | MA `0x004962F0` 의 "보유" 검사 `0x0045AAB0` 은 **ID 범위(801~824) 검사뿐**이다. 길드가 그 스킬을 배웠는지는 보지 않는다 | 이 문서 |

---

## 1. 길드 스킬 801~824 — NP 0 원인

### 1.1 결론
클라 NP = 전역 `CL 0x01190568`(길드 관리자 `byte_1190510 + 0x58`). 이 값을 쓰는 곳은 `PrGetGuildInfo` 처리기(`CL 0x00526AD5`, flags&2)와 `PrGetGuildGP` 처리기(`CL 0x00526C15`) 둘뿐이다(`정적 확인`; `PcGuildGPChanged` 처리기 `CL 0x00522A20` 은 채팅만). 20차 로그인 7회(D4·D5·D6 a/b, D7 a) 모두 두 패킷 수신 0회, `PcUpdateGuildSkill` 도 0회(`로그 확인`: `native-stage20-D4..D7\client-*.ndjson`, 관찰기 `pkt-scn-built.js` 등록표에 세 패킷이 있음). 그래서 NP 는 초기값 0 이고 `CL 0x0057A453` 의 `dword_1190568 < 소모 NP` 분기가 `stShowMeTheGP`("NP가 부족합니다")로 송신을 막았다.

### 1.2 NP 가 들어오는 경로(627 클라가 기대하는 것)
| 단계 | 주소 | 내용 | 상태 |
| --- | --- | --- | --- |
| 1 | GS `0x00584370` | 로그인 등에서 `PcUpdateGuild` 송신(GetGuildGroupList·GetGuildMemberList 성공 시) | 정적 확인 |
| 2 | CL `0x005223F6`(PcUpdateGuild 처리) | 수신 횟수 `this+32` 를 올리고 **==1(첫 수신)일 때만** `PqNotifyConnect`(에이전트 "messenger", `CL 0x0053CE4A`) 송신 + `CL 0x00526DA4` 호출 | 정적 확인 |
| 3 | CL `0x00526DA4` | 에이전트 객체 `+144`≠0 이고 "messenger" 에이전트가 있으면 `PqGetGuildGP{+20 u32 GuildIDX}` 를 MA 로, 아니면 `PqGetGuildInfo{+20 u16 flags=2}` 를 GS 로 | 정적 확인 |
| 4a | MA `0x0047F4A0`(PqGetGuildGP) | `getGuild(+20)` → `PrGetGuildGP{+20 GuildIDX, +24 Guild+104(CurrentGP)}` | 정적 확인 |
| 4b | MA `0x0047ED50`(PqNotifyConnect) → `0x004A0360` | `hasNewGuild2010` 없으면 아무것도 안 함. 있으면 `0x004A05C0`: cid→길드 맵 등록(`0x004A4180`), 길드원 등록, `0x00493FD0` = `GetGuildInfo` 재실행 후 **`PrGetGuildGP` 송신**, 일일 접속 `ChkGuildDailyLog`→GP+20(`0x004937D0`→`SetGuildPoint`→`0x00494180` 이 온라인 길드원 전원에 `PrGetGuildGP`+`PcGuildGPChanged`). 이어서 `0x00496180` = `PcUpdateGuildSkill` | 정적 확인 |
| 4c | GS `0x00583D70`(PqGetGuildInfo) | `GetGuildInfo(session+0xDF8)` 성공 → `PrGetGuildInfo{+20 u32 1, +24 u16 flags, [flags&1] ExpandGuildInfo, [flags&2] +32 u32 @CurrentGP}` | 정적 확인 |
| 5 | CL `0x00526AD5` / `0x00526C15` | NP = `+32`(조건: `+20`≠0, flags&2) / NP = `+24`(조건: 길드 객체 +12 == `+20`) | 정적 확인 |

### 1.3 원인 판정
| # | 원인 | 근거 | 판정 |
| --- | --- | --- | --- |
| A | `hasNewGuild2010`·`hasNewGuild2011` 미전송 | `GameDefinition.dbo.GetContentRelease @CountryCode='KR'` 17행에 없음(`DB 확인`). MA 설정 조회 `MA 0x00473F50` 은 키가 없으면 기본값(0)을 돌려준다(`정적 확인`) → `MA 0x004A0360`·`0x004962F0` 즉시 종료. `GlobalAccount.dbo.RC627_GuildDailyLog` **0행**(일일 보너스 경로가 한 번도 안 돎, `DB 확인`) | **프로시저(데이터) 결함, 확정** |
| B | NP 요청 유실(경합) | 7회 모두 `PcUpdateGuild` 처리가 `PrLoginAgent` 5건보다 7~12 ms 앞섬(예 D4: 16.568 vs 16.579). 그 뒤 `PrGetGuildGP`·`PrGetGuildInfo` 0건. GS 경로(4c)였다면 GS 가 응답했어야 하므로 클라는 MA 경로(4a)를 탔고 MA 가 로그인 전 요청을 버린 것으로 본다 | `추론`(강함). 실기 관찰로 확정(5절 V1) |
| C | 키를 켜도 B 때문에 `PqNotifyConnect` 가 유실되면 MA 의 cid→길드 맵이 비어 `PqUseSkill` 이 `MA 0x004A09C0` 에서 실패(결과 1) | `MA 0x004819B0`: `0x004A09C0` 결과 0 → `PrUseSkill{id,1}` | 정적 확인(유실 여부는 B 와 같음) |

### 1.4 레이아웃 표

`PrGetGuildGP`(0x1D0F046E, MA→C)
| 필드 | 타입·폭 | 조건 | 580 MA | 627 CL | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| GuildIDX | u32 LE | – | +20 = Guild+24 | +20, 길드 객체 +12 와 같아야 반영 | MA `0x00493FD0`, CL `0x00424030`·`0x00526C15` | 확인 |
| CurrentGP | u32 LE | – | +24 = Guild+104 | +24 → `0x01190568` | 같음 | 확인 |

`PrGetGuildInfo`(0x27880563, GS→C)
| 필드 | 타입·폭 | 조건 | 580 GS | 627 CL | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| result | u32 | – | 1 성공 / 0 | ≠0 이어야 처리 | GS `0x00583D70`, CL `0x004151D5`·`0x00526AD5` | 확인 |
| flags | u16 | – | 요청 +20 복사 | bit0 확장, bit1 GP | 같음 | 확인 |
| ExpandGuildInfo | 객체(클래스명+본문) | flags&1 | +12 Max, +16 Cur, +20 RemainNext | +12 만 사용(+24 로 복사) | 같음 | 확인 |
| CurrentGP | u32 | flags&2 | `@CurrentGP` | → `0x01190568` | 같음 | 확인 |

`PqUseSkill`(0x150E03ED, C→MA, 길드) — 본문은 인벤토리 4.2 와 같다(`target u32, skillId u16, SpentSP u32, WaitTime u32, AffectTime u32, Param0..3 f32, 예비, targets, legendItemId, serials`). MA 는 `+20` 부터 48바이트 블록만 쓴다.

`PrUseSkill`(MA→C) `{+20 u16 skillId, +24 u32 result}`.

### 1.5 서버 처리기와 성공 조건 (MA `0x004819B0` → `0x004962F0`, `정적 확인`)
| 순서 | 검사 | 실패 시 result |
| --- | --- | --- |
| 1 | 스킬 정의 있음(`MA 0x004A6670`) | 1 |
| 2 | 세션 cid → 길드(`MA 0x004A09C0`, `0x004A05C0` 이 채운 맵) | 1 |
| 3 | `hasNewGuild2010` | 1 |
| 4 | ID 801~824(`MA 0x0045AAB0`, 범위만) | 1 |
| 5 | 직위 ≥ 0xFE(`MA 0x00492400`: 그룹 코드 255 → 0xFF, 254 → 0xFE) | 4 |
| 6 | Guild+104(GP) ≥ 블록 +8(SpentSP = 소모 NP) | 3 |
| 7 | 같은 스킬 사용 중 아님(`MA 0x0045AA60`) | 2 |
| 성공 | 사용 목록 추가, GP −SpentSP(`0x004937D0` → `SetGuildPoint(@UpdateSource 120)` → 온라인 길드원 `PrGetGuildGP`·`PcGuildGPChanged`), 길드원 `PcAffectedSkill{wstr 시전자, u8 1, 48B 블록}`(`0x00424560`, `0x00492640`), `0x00496760`(GS·RA 에 `PcNotifyGuildSkillUsing`, 인벤토리 P3) | 0 |

클라 쪽 조건(`CL 0x0057A453`, `정적 확인`): ID 801~824(`CL 0x004AD844`), 보유(전원 보유표에 801~810·821~824 있음 → 통과), NP ≥ 소모 NP(인스턴스 c3 를 길드 강화 단계로 읽음), 쿨타임, 이어서 `CL 0x0053CE4A` 로 "messenger" 송신 + 응답 대기 바이트 `0x0118FA50+0x114`=1.

### 1.6 DB 대조 (`DB 확인`)
| 항목 | 값 | 판정 |
| --- | --- | --- |
| `GameDB00.dbo.IDX_GuildInfo_Table` 길드 2 | CurrentGP 100000, CurGuildMember 2 | 정상 |
| `GlobalAccount.dbo.GetGuildInfo 2` | 출력 8개를 그 행에서 SET(행이 없으면 출력 NULL — 계약상 0 SET 권장, 지금 영향 없음) | 정상 |
| `GetCharacterID2GuildIDX` 12579 / 12585 | 2 / 2 | 정상 |
| `GetGuildGroupList 2` | (8,0,252)(9,0,253)(10,3,254)(7,255,255) | 정상(12579 그룹 7=255 마스터, 12585 그룹 10=254) |
| `GetGuildSkillList 2` | 801~806,808~810,821~824 레벨 1 (13행) | 정상 |
| `GetSkillImproveList 2`(globalDb) | 0행 → 강화 단계 기본 | 정상 |
| `GetContentRelease` | `hasNewGuild2010/2011` **없음** | **결함** |
| `RC627_GuildDailyLog` | 0행 | 결함 A 의 증상 |

### 1.7 807·811~820
`GameDefinition.dbo.RC_GetSkillList` 800~830 = 801~806, 808~810, 821~824 뿐, KR 캐시 11(`data11.a.csv`)도 같은 13개(`DB 확인` + `정적 확인`). **807·811~820 은 정의에 없다** → 시험 대상 아님(클라 사양).

### 1.8 메울 위치
| # | 담당 | 내용 |
| --- | --- | --- |
| G1 | sql-impl | `GameDefinition.dbo.GetContentRelease` 의 `VALUES` 에 `(N'hasNewGuild2010',17),(N'hasNewGuild2011',18)` 추가(값 'true'). 지금 정의 그대로 두고 두 행만. CS 재기동 필요(CS `0x00449AE0` 가 시작 때 읽어 `PcUpdateContentsSetting` 전파). 부작용: GS F02 방송 6종은 DLL `block_580_only` 가 이미 거름(`native627\README.md`) |
| G2 | adapter-impl(MA DLL `rc627ma.dll`) | **로그인 직후 `PqNotifyConnect` 처리 보장**: MA 의 `PqLoginAgent` 처리기 성공 끝에서 같은 세션으로 `MA 0x0047ED50(session, 합성 패킷)` 을 한 번 부른다. `0x0047ED50` 은 패킷 본문을 읽지 않고 세션 `v6[581]`(cid)만 쓴다(`정적 확인`). 합성 패킷은 참조수(+4)가 0 이 되지 않게 큰 값으로 둔 정적 객체(끝에서 `sub_401130` 으로 감소). 클라의 원래 `PqNotifyConnect` 가 뒤늦게 와도 `ChkGuildDailyLog` 가 일일 중복을 막고 `0x004A05C0` 은 재등록이라 두 번 돌아도 무해(`추론`). PqLoginAgent 처리기 주소는 MA `handlers.csv` 에서 확인할 것(이 문서에서 미확인) |
| G3 | adapter-impl(GS DLL, 선택·보강) | GS `0x00584370` 끝(PcUpdateGuild 를 큐에 넣은 뒤, `session+0xDF8`≠0)에서 `GS 0x00583D70(session, 합성 PqGetGuildInfo{+20 u16 = 2})` 호출 → 클라가 `PcUpdateGuild` 다음에 `PrGetGuildInfo{1,2,GP}` 를 받아 NP 를 채운다(경합과 무관). `0x00583D70` 은 `+20` u16 만 읽고 끝에서 `sub_401CE0(a2)` 로 참조수 감소(`정적 확인`) |
| G4 | 없음 | 클라 수정 없음. 807·811~820 은 추가하지 않음 |

G1 만으로는 B 경합이 남는다(MA 가 로그인 전 요청을 버린다면). **G1+G2 가 필수**, G3 은 NP 표시만 보강.

---

## 2. 주유 첨가제 901~910

### 2.1 결론
첨가제 = **길드 주유소 주유**의 부가 효과. 아이템 사용이 아니다(종류 34 첨가제 아이템 18331~18340 은 길드의 주유 스킬 단계를 올리는 강화 재료, `PqImproveGuildFuel`). 사용 경로: 일반 **주유소 NPC 대화 → 주유 창**에 길드 주유소 목록이 뜨고(목록 = `PrGetGuildFuelList`), 길드 주유소 줄을 골라 주유하면 `PqChargeGuildFuel` → GS 가 그 길드의 첨가제 단계를 캐릭터·차량에 기록(`AddOilSkill`)하고 `PcUpdateGuildFuelUsing` 으로 클라에 알린다. 20차에서 목록이 빈(`PrGetGuildFuelList` vec 0개, D6 `로그 확인`) 이유는 **`GameDB00.dbo.GuildOilSkill` 0행**(`DB 확인`)이고, 주유 자체는 **`hasNewGuild2011` 미전송** 때문에 클라가 길드 주유가 아닌 일반 `PqChargeFuel` 을 보낸다.

### 2.2 경로 표
| 단계 | 주소 | 내용 | 상태 |
| --- | --- | --- | --- |
| 목록 | C→GS `PqGetGuildFuelList`(본문 없음) / GS `0x0065C090` | 주유소 관리자(`dword_9639F0`)에서 **소유 길드(+12)와 길드 주유 정보(+20)가 모두 있는** 존만 `GuildFuelInfo` 로 | 정적 확인 |
| 목록 채움 | GS `0x004BA3D0`(10초 캐시) | 존마다 `GetZoneInfo(@ZoneID)` → 소유 길드, `0x004D8A70` = `GetGuildOilSkill(@GuildIDX)` 첫 행 → 정보. **행이 없으면 정보 NULL → 목록에서 빠짐** | 정적 확인 |
| 클라 표시 | CL `0x007DB43C` | 목록 줄(존 이름 `+56`, 길드 이름, 가격 `+16 + 75`), 목록이 비면 `stDefaultFuel` 한 줄 | 정적 확인 |
| 주유 송신 | CL `0x00CA8C3C` | `hasNewGuild2011`(문자열 `0x01087190`) 참 **이고** 선택 줄이 길드 주유소(`this[182]`·`CL 0x007DBBC7`≠0)면 `PqChargeGuildFuel{+20 u16 존, +24 u32 소유 길드, +28 f32 현재 연료, +32 f32 목표}`, 아니면 `PqChargeFuel{+20 NPC, +24 현재, +28 목표}` | 정적 확인 |
| 처리 | GS `0x0065C510` | 결과 기본 2. `hasNewGuild2011` 거짓 → 2 / +24 ≠ 존 현재 소유 길드 → 2 / `GetGuildOilSkill` 실패 → 2 / 충전량 ≤0 → 1 / 비용 = (첫 행 열2 `OilSetPrice` + 75.0) × 충전량, **캐릭터 레벨 ≤10 이면 0** / 소지금 부족 → 2 / 연료·주행거리 저장, `SetCharacterMoney(5, −비용)`, `AddOilSkill(@CharacterID, 차량, 901..910 = 길드 단계)` 실패 → 2 / 성공: `SetGuildOilTax`(세금 −비용/5) + `PcNotifyGuildFuelChange`(CS "messenger"), 세션 맵 +3796 갱신, `0x0065EE00` → **`PcUpdateGuildFuelUsing{map<u16,u16> 901..910, u32}`**, `PrChargeGuildFuel{u8 0, f32 연료}` | 정적 확인(handlers-part3 행 249 + `0x0065EE00`·`0x004379C0` vtable) |
| 로그인 재적재 | GS `0x0065E8F0` | 연료 > 0.0001 이면 `GetOilSkillUsing(@CharacterID,@CarIDX)` 열1..10 → 901..910 | 정적 확인 |
| 일반 주유 | GS `0x0057BEE0` | `hasNewGuild2011` 켜져 있으면 끝에서 `AddOilSkill(…, 모두 0)` → **일반 주유하면 첨가제가 지워진다** | 정적 확인 |
| 효과 | 901~906 클라 적용(A), 908 RA `0x004438A0` RP, 909 GS `0x00657740` 보석, 910 GS `0x0067C400` 드랍, 907 `미확인` | 인벤토리 5.2 | 정적 확인 |

### 2.3 DB 계약(이미 설치된 것, `DB 확인`)
| 프로시저 | 인자 | 결과 | 상태 |
| --- | --- | --- | --- |
| `GlobalAccount.dbo.GetZoneInfo` | `@ZoneID tinyint, @ZoneMasterGuildIDX int OUT` ← `GameDB00.dbo.ZoneInfo` | – | 존 1~10 모두 길드 1 소유 |
| `GlobalAccount.dbo.GetGuildOilSkill` | `@GuildIDX int` | 17열(OilPrice smallint, OilSetPrice smallint, FuelTax int, RedRPM..GLPrayer int ×10, ExpiresAt sdt, UpdateSource tinyint, CreatedAt sdt, UpdatedAt sdt), 서버는 1~14 사용 | 본문 정상(ISNULL), **행 0** |
| `GameDB00.dbo.AddOilSkill` | `@CharacterID, @CarIDX, @RedRPM..@GLPrayer`(int ×10) → `RC627_CarFuelSkill` MERGE | – | 정상(차량 소유 아니면 조용히 RETURN) |
| `GameDB00.dbo.GetOilSkillUsing` | `@CharacterID, @CarIDX` → 열 1..10 + 날짜 2 | – | 정상 |

### 2.4 메울 위치
| # | 담당 | 내용 |
| --- | --- | --- |
| F1 | sql-impl | 1.8 G1 과 같음(`hasNewGuild2011`) |
| F2 | sql-impl(시험 데이터) | 시험 길드 2 를 존 소유자로: `UPDATE GameDB00.dbo.ZoneInfo SET ZoneMasterGuildIDX=2 WHERE ZoneID=<시험 존>`(백업 먼저; 존 번호는 아래 V4 에서 정함, 모르면 1~10 전부 2 로 바꿔도 목록에 10줄이 생길 뿐). `INSERT GameDB00.dbo.GuildOilSkill(GuildIDX,Smallint1,Smallint2,int3,int4..int13,smalldatetime14,Tinyint15,smalldatetime16,smalldatetime17) VALUES(2,100,100,0,20,20,20,20,20,20,20,20,20,20,DATEADD(day,30,GETDATE()),0,GETDATE(),GETDATE())`. 만료일을 미래로 두는 이유: MA `GuildSystem::update`(`MA 0x004A1C20` → `0x00464960`)가 만료 오일 스킬을 고친다(`추론`: 0 으로 되돌릴 가능성) |
| F3 | 없음 | 코드 수정 없음(경로가 580 에 모두 있음). 선택: 강화 경로 시험은 종류 34 아이템 18331~18340 + `PqImproveGuildFuel`(마스터·부마스터, `this+2507` 신규 길드 체계, 만료 전) |

---

## 3. 세이버 101~109 (다크시티)

### 3.1 결론
101~109 는 일반 패시브가 아니라 **다크시티(지역 코드 `d1`, `GetRegionList` RegionCode 49 `DB 확인`) 안의 PvE 세이버 매치(`ScPve_Darkcity`, 매치 이름 `Saver`/`SaverTeam`) 전용 액티브 스킬**이다. 효과·판정은 클라와 RA(PvE Lua)에서 이뤄지고 GS 는 관여하지 않는다. 580 서버에는 진입(지역)과 매치 결과 보상 코드 조각만 있고 **세이버 게임 규칙(RA 스크립트)과 매치 설정이 없다** → 미구현 대형 기능.

### 3.2 스킬 정체 (클라 문자열 `정적 확인`, 대응은 `추론`)
| ID | 이름 | 효과음/문구 키 | 인스턴스(c4 쿨/c5 지속/c6) |
| --- | --- | --- | --- |
| 101 | 세이버 | `Saver_Use`, `sl_skill_Saver` | 쿨 2, 지속 1 |
| 102 | SP 회복 | `Saver_SPRecover` | – |
| 103 | 속도향상 | `Saver_Recover`?(미확인) | – |
| 104 | 투명 | – | – |
| 105 | 영혼 치료 | `stSaverSavedSoul` | c6 80 |
| 106 | 느려짐 | `Saver_Slow` | 지속 10, c6 0.5 |
| 107 | 저주 | `Saver_Curse` | 지속 10, c6 3.0 |
| 108 | 악취 | `Saver_Smell` | 지속 10 |
| 109 | 구조 | `Saver_Rescue` | – |

### 3.3 진입·발동 경로
| 단계 | 주소 | 내용 | 상태 |
| --- | --- | --- | --- |
| 다크시티 입장 | 아이템 19302 "다크시티 입장권"(종류 14, 값 2, 귀속) 사용 → CL `0x00ACDB10`(종류 14, `+24`==2) → `GeDarkcityPortalDlg`(`CL 0x009CFD9C`, 버튼 `GotoDarkcity`) → CL `0x009D09D3`: 이미 `d1` 이면 안내, 아니면 `CL 0x005B421D("d1", −734.7, 411.5, 88.5)` 로 지역 이동 후 `PqUseTownPortalItem{+24,+28 serial, +32 차량, +36}` 송신 | 정적 확인 |
| 서버 | GS `0x0059CD90`(PqUseTownPortalItem) → `PcItemUseResult{0}`. 지역 전환 자체는 일반 필드 전환 패킷 | 정적 확인(처리기), 전환 패킷 `추론` |
| 체류 제한 | `d1` 에서 5·6·8·9분 알림, 10분에 자동 서울 귀환(`CL 0x005B3887`→`0x005B421D`) | 정적 확인(기존 server-impact-2) |
| 매치 참가 | 매치 UI `ScMatch_Saver`(`CL 0x005350DC`) → `PqMatchJoin`(Saver/SaverTeam). 클라 사전 거절: 세이버 미장착 `stMatchMustEquipSaver`(차량 칸 41), 정화 필요 `stMatchMustCleanSaver`, 미션·RUN 중 | 정적 확인(문자열·분기), 본문 `미확인` |
| 게임 | RA PvE(`ScPve_Darkcity`), UI Lua `ui.MissionQuest.darkcity.*`(매치 다이얼로그·콤보 게이지·팀 보상) | 정적 확인(클라) |
| 스킬 사용 | CL `0x00BFB630`: SP ≥ 20(아니면 `stSaverNeedMoreSP`) → `CL 0x0057A453(id)`(101 은 특례: SP 차감 + `0x006F0889`) → `CL 0x0056E787` = `PqPlayerSkill{u32 tick, u16 skillId}` → RA `0x00463F40` → Lua 이벤트 `skill{characterId, clientTick, skillId}` | 정적 확인 |
| 쿨타임 | CL `0x00579FCE` 가 방 게임 객체(`0x0118FEC4`)에 101~110 을 물음 | 정적 확인(인벤토리) |

### 3.4 서버 지원 상태
| 부분 | 580 | 상태 |
| --- | --- | --- |
| `d1` 지역 | `GetRegionList` 49 'd1' 있음 | DB 확인. 교통(TA `d1`)은 F25 미해결 |
| GS 스테이지 이름 `Darkcity` | GS `0x005B58F0`(RoomGameStage=Darkcity 면 시간 게이지 0) | 정적 확인 |
| RA 매치 `Saver` 결과 보상 | RA `0x00488AC0`(`Saver.reward`) | 정적 확인 |
| RA 매치 설정(매치 그룹·스케줄) | `server\CenterServer\event.xml`, `server\Agent\Race\match*.xml` 에 Saver 없음 | 파일 확인 |
| RA PvE 세이버 규칙 | `data\script\TxRace.Pve*.0m` 에 `skill` 이벤트 처리기 없음(인벤토리 `lua-scripts.md` 66행) | 기존 문서 |
| 세이버 아이템(칸 41) | 장착·해제는 round17 에서 처리 | 기존 |

### 3.5 구현 범위(미구현 → 별도 기능 작업)
1. RA 매치 템플릿: `Saver`, `SaverTeam` 그룹(인원, 트랙/스테이지 `Darkcity`, 시간), 참가비(B14·C21), CS `event.xml` `matchGroup`.
2. RA PvE 세이버 게임 Lua(또는 RA DLL): 영혼·벌레(`PcPveCreateBug`/`PcPveBlowBug`)·아이템 박스·팀 점수·콤보 게이지(`RmTimedGauge`), 스킬 101~109 효과(느려짐·저주·악취 = 상대 상태 부여, 구조·영혼 치료 = 아군, SP 회복·속도·투명 = 자기). 규칙 원천이 없어 대부분 임의 규칙이 된다.
3. 보상: RA `Saver.reward` 경로 데이터.
4. 다크시티 필드: TA `d1` 교통 데이터(F25-2), NPC·퀘스트(다크/서울 제한).
최소 실기(구현 전 관찰만): 5절 V6.

---

## 4. 스킬 취소권 12028/12029 환급 과다

### 4.1 결론
환급 값은 SQL 이 아니라 **GS 가 계산해서** `UndoSkill`/`UndoAllSkill` 의 `@AcquirePoint`·`@LegendAcquirePoint`·`@ImprovePoint` 로 넘긴다(클라도 같은 값을 계산해 보내고 다르면 ForcedLogOut 362/302). 580 공식은 "차량 스킬 습득 비용 = 2^(보유 수−1)" 을 전제로 한 **정확한 역산**인데, (1) 보유 수에 전원 보유표의 공짜 501~510 이 들어가고 (2) 우리 `BuyAPSkill` 은 1점만 받으므로 환급이 실제 지출보다 커진다. SQL `RC627_RefundSkill` 은 받은 값을 그대로 더한다(`정적 확인`).

### 4.2 GS 공식 (`정적 확인`)
| 함수 | 식 | 쓰는 곳 |
| --- | --- | --- |
| `GS 0x004A85E0` | n = 차량 스킬 맵(+196)에서 ID/100≠7(레전드 아님)·길드 아님인 개수, 비용 = n==0 ? 0 : 2^(n−1) | 습득 `0x00652C80`(클라 +22 와 같아야, 아니면 ForcedLogOut 210, 그 값을 `BuyAPSkill @AcquirePoint` 로) |
| `GS 0x004A8850` | 단일 환급 AP = 2^(n−1) / 2 | `PqUndoCarSkill 0x00653FF0`(+38 비교) |
| `GS 0x004A88B0` | 단일 레전드 환급 = 1 | 같음(레전드) |
| `GS 0x004A8940` | 단일 강화 환급 = Σ_{종류0..6} (2^(단계−1) − 1) | 같음(+40 비교) |
| `GS 0x004A8870` | 전체 AP 환급 = 2^(n−1) − 1 | `PqUndoAllCarSkill 0x006537A0`(+36) |
| `GS 0x004A88C0` | 전체 레전드 환급 = 레전드 스킬 수 | 같음(+38) |
| `GS 0x004A89A0` | 전체 강화 환급 = 비길드 스킬마다 `0x004A8940` 합 | 같음(+40) |

실측 대조(`로그 확인` 20차 E): 12029(502) AP +256 = 2^(10−1)/2 → n=10(501~510, 전원 보유표). 12028 AP +511 = 2^9−1, Legend +8 = 701~708, Improve +1 = 단계 2 인 강화 1칸(T19). 모두 공식과 일치.

### 4.3 추가 결함(정적 확인, SQL 본문)
`RC627_RefundSkill @Mode=0`(전체)이 `DELETE dbo.RC_GetSkillListOwner WHERE CharacterID=@C` 로 **유저 스킬 150~160(돈 구매, SkillType 1) 개별 행까지 지운다**. 존재 검사도 SkillType 을 보지 않는다. 12585(150~160 개별 보유)가 12028 을 쓰면 돈으로 산 레벨이 모두 사라진다.

### 4.4 DB 계약(변경 없이 유지할 것)
`UndoSkill(@CharacterID int, @CarInventoryItemIDX bigint, @SkillId smallint, @AcquirePoint smallint, @ImprovePoint smallint, @IncludeSkillImprove tinyint, @Result tinyint OUT, @RetSkillLevel smallint OUT, @RetAcquirePoint smallint OUT, @RetImprovePoint smallint OUT)`, `UndoLegendSkill`(같은 꼴, `@LegendAcquirePoint`), `UndoAllSkill(@CharacterID, @CarInventoryItemIDX, @SkillType, @AcquirePoint, @LegendAcquirePoint, @ImprovePoint, @SourceItemIDX, @SourceItemID, @Result OUT, @RetAcquirePoint OUT, @RetLegendAcquirePoint OUT, @RetImprovePoint OUT)`, `UndoSkillImprove`. GS 는 `@Result`==0 이면 `@Ret*` 로 세션 포인트를 덮는다(`GS 0x0053B820`/`0x0053B930`/`0x0053BA40`) — 따라서 **SQL 이 실제 환급액을 정해 `@Ret*` 로 돌려주면 GS·클라가 그 값을 따른다**(클라는 `PcUpdateSkillPoint` 로 갱신, `추론`).

### 4.5 수정안 (sql-impl)
| # | 내용 |
| --- | --- |
| R1 | 지출 장부 테이블 `GameDB00.dbo.RC627_SkillPointSpend(SpendIDX bigint IDENTITY PK, CharacterID int, SkillID smallint, ImproveType tinyint /*255=습득*/, Stage smallint /*강화로 도달한 단계, 습득은 1*/, PointKind tinyint /*0 AP,1 Legend,2 Improve*/, Amount int, SpentAt datetime2)` |
| R2 | `BuyAPSkill`: 비용을 **`@AcquirePoint`(GS·클라가 합의한 2^(n−1))** 로 바꾼다(지금 1 = 임의). 클라가 "[128]만큼 필요" 를 이미 그 값으로 보여 준다(20차 `s20-c-C2-carclick0.png`). 0 이면 0 을 차감(첫 습득 무료 = 580 규칙). 성공 시 장부 (PointKind 0, Amount=@AcquirePoint). 결정이 부담되면 1 을 유지해도 R4 때문에 환급은 실제 지출과 같아진다 — 선택은 sql-impl 이 하되 보고에 적는다 |
| R3 | `BuyLegendAPSkill`: 장부 (1, @Cost). `SetSkillImprove`: 성공 시 장부 (2, @ImprovePoint, ImproveType, Stage=@New) |
| R4 | `RC627_RefundSkill`: 넘겨받은 `@AcquirePoint/@LegendAcquirePoint/@ImprovePoint` 는 0 이상인지만 보고 **환급액은 장부 합으로 계산**: Mode 0 = 그 캐릭터 차량 스킬(정의 SkillType 2) 전체 장부 합 / Mode 1·2 = 그 SkillID 장부 합(@IncludeImprove=0 이면 PointKind 2 제외) / Mode 3 = (SkillID, ImproveType, Stage=현재 단계) 강화 장부 1행의 Amount. 환급한 장부 행은 삭제. 장부가 없으면 0(전원 보유 공짜 스킬·과거 데이터) |
| R5 | `RC627_RefundSkill` Mode 0 의 삭제·존재 검사를 `SkillID IN (SELECT SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2)` 로 제한(유저 스킬 150~160 보존). `GetSkillImprove` 삭제도 같은 조건 |
| R6 | 기존 데이터: 12579 개별 차량 스킬 0행이라 장부 보충 불필요. 다른 캐릭터는 보충하지 않는다(환급 0 = 보수적). 지금 12579 의 AP 1165·Legend 11 은 시험 데이터로 둔다(되돌리지 않음) |

GS 쪽 변경은 없다(클라·GS 가 계산한 요청 값 검증 ForcedLogOut 362/302/315 는 그대로 통과).

---

## 5. 나머지 미검증 묶음

### 5.1 판정 표
| 묶음 | 정체 | 발동 | 클라 송신 조건(`CL 0x00BA711B` 등) | 판정 |
| --- | --- | --- | --- | --- |
| 206 SP(레이서), 207 스킬 강화 포인트(레이서) | SkillType 8 패시브, 전원 보유, 인스턴스 c7(p1)=1.0 | 보유만으로 클라 적용(A) | 송신 없음 | 시험 절차(효과 위치 `미확인`). 서버 계산에 없음(GS 상수 검색 0건) |
| 601 ICafe Gold, 602 ICafe Premium | 서버 합성 항목(DB 행 없음), `GS 0x00656D14` 가 세션 iCafe 등급(`+2412`) 1→601, 2→602 | CS `PcUpdateICafeData`(PcbangAdv.xml) → `GS 0x00520DF0`→`0x00551530`(등급 저장 + `PcICafeType`) | 없음 | **데이터/지역 기능**: KR 은 605(PC방)로 대체, 등급을 줄 원천(CS 쪽 iCafe 판정) 없음. 시험하려면 DLL 시험 스위치 필요(5.3) |
| 1101 RP 맑은 정신, 1102 RP 고도의 집중력, 1103 부스터 보호제 | 부적(종류 10) 12266/12267/12268(귀속) | `PqUseCharmItem` → P4 | 일반 부적 경로 | 시험 절차 |
| 1201 불스Plus30, 1202 불스파워, 1204 필굿 | 정의만 있음 | – | 아이템 없음(`RC_GetItemList.SkillID` 0행) | **클라 사양(아이템 없음)** |
| 1203 룩센왁스 11567, 1205 타이어보호제 11672("(사용불가)" 이름이나 클라 차단 없음), 1206 12770(/20172 레벨2), 1207 12771(/20171), 1208 12772(/20174), 1209 Mag Twister 12773(/20173), 1210 터빈 13071~13078(CharmType 1~8), 1211 제트 13079~13086, 1212 Booster Protector 12813 | 부적 | P4 | 일반 경로 | 시험 절차(1212 는 GS `0x00657880` 부스터 내구도 보호 = 서버 계산) |
| 1301 농심 11733, 1302 육개장 11858 | 이벤트 부적 | P4 | 일반 경로 | 시험 절차 |
| 2001~2005 E~A급 만족도 물약 12640, 12641, 12805, 12806, 12807 | 게이지 버프 | P4 + 성공 시 `PcUpdateSkillExecuting` | **미션 진행 중**(`CL 0x00C8DA43(&0x0118BFC8)` = 객체 +136≠0)만, 아니면 `stOnlyMission` | 시험 절차(미션 수락 후) |
| 2101 만족도 향수 13800~13804(CharmType 1~5) | 게이지 버프 | P4 | 위와 같음(미션 중) | 시험 절차 |
| 2200 업다운 캡슐 14526 | 게이지 | P4 | **방 모드 바이트(방 +349)=5**(`CL 0x0048522A` 가 4 로 변환)인 방 안에서만, 아니면 `stOnlyCrRace` | 시험 절차(해당 방 종류 `미확인`) |
| 2300 니트로 15522~15525, 2400 파티 부스터 15526(종류 30) | 게이지/파티 | P4(2400 은 종류 30 파티 분기) | 모드 5 방 안이면 송신 안 함, 금지 스테이지(`0x01188D20`)면 안 함, `CL 0x006F0FCE(car)` 참(차 +592==0 이고 물리 +628(속력 `추론`) > 0 = **주행 중**)일 때만. 효과(부스트)를 **송신 전에** 실행 | 시험 절차 |
| 10001~10010 부적 축복 12488~12497("[사용불가]") | 정의·아이템 있음 | – | **ID 0x2711~0x271A 면 송신 없이 반환** | **클라 사양** |
| 20001~20010 축복 부적 18974~18983 | 부적 | P4 | 일반 경로 | 시험 절차 |
| 152 MaxSP | 유저 스킬 | `PqAcquireUserSkill{152, 2}` | 소지금 ≥ 가격 | **레벨 2 가격 10,000,000**(전원 보유 레벨 1 → 목표 2, `GS 0x006529F0` 가 목표 레벨 행 `SkillPrice` 사용, `DB 확인`). 12585 소지금 233,000 → 9,767,000 이상 부족 |

### 5.2 한 번에 확인하는 최소 절차 (verifier)
공통 준비(서버 정지 중): 12579 트렁크/인벤토리에 아이템 각 1개(기존 `BuyItem` 셀 지급 방식). 사용은 인벤토리 오른클릭(20차 E 와 같음). 기대: `PqUseCharmItem{item, serial, car}` → `PcUpdateSkillUsing`(+`PcRemoveInvenItem`), DB `GameDB00.dbo.SkillUsingInfo` 에 SkillID 행, 버프 아이콘. 실패 코드 `PcItemCannotUse{3..8}` 는 인벤토리 T21 표.

| 순서 | 묶음 | 아이템 | 상태 준비 | 기대 |
| --- | --- | --- | --- | --- |
| 1 | 1101,1102,1103 | 12266,12267,12268 | 필드 | 행 3, 아이콘 3 |
| 2 | 1203,1205,1206,1207,1208,1209,1212 | 11567,11672,12770,12771,12772,12773,12813 | 같은 종류 중첩 거절(`{6}`) 확인 겸 순서대로 | 행 7(1205 는 이름만 "(사용불가)") |
| 3 | 1210,1211 | 13071,13079 | – | 행 2(레벨 1, 지속 1800 s) |
| 4 | 1301,1302 | 11733,11858 | – | 행 2 |
| 5 | 20001~20010 | 18974~18983 | 501~510 와 겹치는 효과라 파티 버프 없는 상태 | 행 10 |
| 6 | 10001~10010 | 12488~12497 | – | **송신 없음**(클라 사양 확인: `PqUseCharmItem` tx 0) |
| 7 | 2300, 2400 | 15522, 15526 | 주행 중(↑ 유지), 2400 은 20차 2클라 파티 | `PcUpdateSkillUsing`(2400 파티원 포함), 정지 상태면 송신 없음 |
| 8 | 2001~2005, 2101 | 12640,12641,12805,12806,12807,13800 | 먼저 미션 하나 수락(`MqAccept`) | 각 `PcUpdateSkillUsing`+`PcUpdateSkillExecuting`; 미션 밖에서는 `stOnlyMission` 채팅·송신 없음 |
| 9 | 2200 | 14526 | 모드 5 방(관찰: 방 객체 +349 값을 기록) | 방 밖 `stOnlyCrRace` |
| 10 | 206, 207 | – | 20차 D 와 같은 방식이되 **같은 세션 안에서**: 버프 0개(우클릭 취소)인 상태로 차량 정보 창 캡처 → 서버 정지 → 전원 보유표에서 206(또는 207)만 삭제 → 재로그인 → 버프 0개로 캡처 → 복구 | 206: 최대 SP 차이 1(`추론`). 207: 강화 포인트 표시 차이(`미확인`, 없으면 "효과 위치 미확인"으로 기록) |
| 11 | 152 | – | `UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterMoney=CharacterMoney+10000000 WHERE CharacterID=12585`(시험 데이터) | `PrAcquireUserSkill{0}`, 개별 행 152 레벨 2, 돈 −10,000,000 |
| 12 | 601/602 | – | 5.3 스위치가 있을 때만 | `PcICafeType{1}` + `PcUpdateSkillUsing` 에 601(IDX −1) |

### 5.3 601/602 시험 스위치(선택, adapter-impl)
GS DLL `rc627.ini [pcbang] icafe=<login>:<1|2>`: 로그인 완료 시 그 세션에 `GS 0x00551530(session, 합성 PcUpdateICafeData{+24 u8 등급, +28/+32/+36 f32 1.0})` 호출. 원래 CS 판정 원천이 없어 임의 규칙. 하지 않으면 601/602 는 "KR 비사용 — 시험 불가"로 표기.

---

## 6. 검증 방법 (관찰 지점)

| # | 무엇을 | 어디서 | 기대 |
| --- | --- | --- | --- |
| V1 | B 경합 확정 | 클라 Frida: `CL 0x0053CE4A` 진입(인자 패킷 vtable, `[ecx+0x240]`=+144 값), `CL 0x00526DA4` 분기, `CL 0x0053F41D`(GS 송신)에서 `PqGetGuildInfo` 여부. MA: `rc627ma` 로그 또는 개발용 훅으로 `MA 0x0047ED50`·`0x0047F4A0` 진입 | G1 전: 클라는 `PqNotifyConnect`·`PqGetGuildGP` 를 MA 로 보내는데 MA 진입 0 → 유실 확정. 클라가 GS 로 보냈다면 GS 의 `PrGetGuildInfo` 미송신이 새 결함 |
| V2 | G1+G2 후 NP | 클라 메모리 `0x01190568`, rx `PrGetGuildGP{2,100000}`(+일일 첫 접속이면 `PcGuildGPChanged`·GP 100020), 길드 창 NP | 100000(또는 100020) |
| V3 | 길드 스킬 사용 | 12579 로그인 → 길드 버프 탭 801 사용 → 예 | MA 로 `PqUseSkill`, `PrUseSkill{801,0}`, 12585 에 `PcAffectedSkill`, `IDX_GuildInfo_Table.CurrentGP` −소모 NP, `RC627_GuildPointChange` 행(UpdateSource 120), 12579 클라 NP 감소. 즉시 재사용 → `{801,2}`. 12585(직위 254)도 0, 직위 없는 길드원이면 4 |
| V4 | 주유 첨가제 | F1·F2 후 GS 재기동, 주유소 NPC 대화 → 주유 창 | `PrGetGuildFuelList` vec ≥1(존·길드 2), 길드 줄 선택 → `PqChargeGuildFuel` → `PrChargeGuildFuel{0}` + `PcUpdateGuildFuelUsing`(901..910=20), `RC627_CarFuelSkill` 행, `SetGuildOilTax` 반영. 이어 일반 주유 → 첨가제 0(`AddOilSkill` 전부 0) |
| V5 | 환급 | R1~R5 설치 후, 12579 로 T18 처럼 502 하나 습득(전원 보유표에서 일시 삭제) → 12029 | 습득 때 장부 1행, 12029 후 AP = 습득 직전 값, 장부 0행. 12585(150~160 개별 보유)로 12028 → 150~160 행 유지 |
| V6 | 세이버 관찰만 | 아이템 19302 지급 후 사용 → `GotoDarkcity` | 지역 `d1` 전환 성공 여부, `PqUseTownPortalItem`→`PcItemUseResult{0}`, 매치 UI `ScMatch_Saver` 에서 참가 시 `PqMatchJoin` 본문 캡처(구현 범위 산정용) |
| V7 | 5.2 표 | 각 행의 기대 | 각 결과를 ID 별로 표에 |

## 7. 남은 불확실성 (영향 큰 순)
1. **MA 가 로그인 전 패킷을 버리는지**(1.3 B): V1 로 확정. 아니라면 G2 대신 다른 원인(예: 클라 `+144`=0 → GS 경로인데 GS 무응답)을 찾아야 한다.
2. G2 의 `PqLoginAgent` 처리기 주소와, 그 끝에서 `0x0047ED50` 을 부를 때 세션 참조수 규약(`InterlockedIncrement(+4)` 후 넘김) — 구현 전에 MA 의사코드로 확인.
3. 주유 `OilSetPrice`(열 2)와 `OilPrice`(열 1) 중 비용 식이 쓰는 열(handlers-part3 "첫 행 +20 u16" = 열 2). 시험 데이터는 둘 다 100 으로 넣어 차이를 피한다.
4. MA 오일 스킬 만료 처리(`MA 0x00464960`)가 만료일 지난 행을 0 으로 되돌리는지(`추론`) — 만료일을 미래로.
5. R2 에서 습득 비용을 2^(n−1) 로 바꿀 때 전원 보유 501~510 때문에 n=10 → 개별 습득 비용 512(지금은 모두 전원 보유라 습득 자체가 없다).
6. 206/207 효과 계산 위치(`미확인`), 2200 의 방 모드 5 의 정체(`미확인`), 907 첨가제 계산 위치(`미확인`).
7. 세이버(3절)는 규칙 원천이 없어 구현 시 대부분 임의 규칙.
