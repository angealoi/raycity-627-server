# 선물 상태 2 거부 수정 (sql-giftstate-fix)

상태: 설치됨, 실기 미검증.

## 원인 (정적 확인)
627 클라이언트(`Raycity627KR` IDA, 선물 목록 처리): `sub_5339F1`(GeGiftList)는 목록의 선물 중 로컬 상태가 3 인 것에 `PqSetGiftState{+20 GiftIDX, +24 state=2}` 를 보낸다. `sub_533B3B`(GeGiftRead)는 로컬 상태가 0 이 아닌 선물에 state=0 을 보낸다. 우편 쪽 `sub_531F8D`(상태 2 → 1 전송)·`sub_5320D7`(→ 0)와 같은 짝이다.
따라서 값 의미: 3 새 선물, 2 목록에서 확인함(클라이언트가 자동 전송), 1 수령함, 0 숨김. GS 처리기 `0x0058DC60` 은 `SetGiftState(@GiftIDX=+20, @GiftState=+24)` 를 그대로 호출하고 OUTPUT 없음, `exec 성공 && RETURN 0` 이면 `PrSetGiftState +25=1`. 기존 프로시저는 0·1·3 만 받아 `THROW 50673`.

## 바뀐 프로시저 (GameDB00)
| 프로시저 | 변경 |
|---|---|
| `SetGiftState` | 값 0·1·2·3 수용(그 밖은 50673). 대상은 상태 1·2·3 인 선물만(없거나 숨김 = 50674). 상태 2 요청이 수령함(1) 선물에 오면 1 을 유지하고 성공 반환(강등 금지). |
| `GetGift`, `ChkExistGiftStockID` | 상태 1·3 → 1·2·3. 안 고치면 상태 2 가 된 선물이 목록에서 사라진다. |
| `AcceptGiftItem`, `AcceptGiftInventory`, `AcceptGiftPersonalShop`, `AcceptGiftCashCar` | 수령 가능 상태 3 → 2·3(수령 뒤 상태는 1). 안 고치면 목록을 본 선물(상태 2)은 수령이 항상 실패한다. GS 는 선물 상태를 검사하지 않고 DB 에서만 걸린다. |

## 임의로 정한 것 (원본 본문 없음)
- 상태 전이 규칙: 살아 있는 선물(1·2·3)은 0·1·3 으로 갈 수 있고, 2 는 3(또는 2)에서만 올라간다. 숨김(0)에서 되살리지 않는다. **임의.**
- 상태 2 가 목록(GetGift)에 남는 것, 수령 가능한 것: 클라이언트 동작에서의 추론. 클라이언트가 상태 2 를 UI 에서 어떻게 그리는지는 미확인(GS 의 새 선물 개수는 상태 3 만 센다).
- 소유 검사 없음: `SetGiftState` 인자는 `GiftIDX`, `GiftState` 뿐이다(580 계약). 프로시저에서 소유자를 알 수 없어 남의 선물 ID 로 상태를 바꾸는 것은 못 막는다(`native-round8-fixes.md` 의 알려진 항목). GS 처리기에서 막아야 한다.

## 우편(같은 유형 점검)
`PqSetMailState` 클라이언트 전송 값은 1(상태 2 → 읽음)과 0(삭제)뿐이고 `SetMailState` 는 0·1·2 를 받으므로 빠진 값 없음. 변경 없음.

## 설치·확인
설치기 `install-giftstate-fix627.py [--apply]`, 백업 `verify-20261125\pre-install-giftstate-fix\20261125-142205\`. 시험 결과는 `sql-install.md` 해당 절.

## verifier 가 실기에서 볼 지점
1. 12585(상태 3 선물 1건 있음, IDX 74)로 로그인해 선물 목록을 열면 `db_*.log` 에 `DB Execute failed … SetGiftState` 가 없고 DB 에서 IDX 74 가 3 → 2.
2. 상태 2 가 된 선물이 다음 로그인 목록에 남고 수령(PqAcceptGift)이 성공(상태 1)하는지. 새 선물 개수 표시(상태 3 만 셈)가 어떻게 보이는지.
3. 선물 삭제(PqSetGiftState 0)가 상태 2 선물에도 성공하는지.
