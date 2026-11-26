"""Behavior checks of worklist-new627-b.sql."""
import datetime

from wave3_common import call_named, need, new_racer, rows, scalar


def verify_stat(cursor):
    cursor.execute("INSERT dbo.Rc_GameConcurrentUser(ConcurrentUserType,ChannelID,LoginUser,LogoutUser,NormalLogoutUser,ConcurrentUser,BasePeriod) "
                   "VALUES(1,2,10,8,8,55,'20330101 10:00')")
    sets = call_named(cursor, "GetGameConcurrentUser", RqDate="20330101")[2]
    need(len(sets[0]) == 1 and len(sets[0][0]) == 7 and sets[0][0][5] == 55, f"GetGameConcurrentUser {sets}")
    sets = call_named(cursor, "RSP_DW_GetRaycityLog", BasePeriod=datetime.datetime(2033, 1, 1))[2]
    need(len(sets[0]) == 1 and len(sets[0][0]) == 7, "RSP_DW_GetRaycityLog")
    cursor.execute("INSERT dbo.RC627_GameDayReport(ReportDate,PeakUser,AvgUser,LoginUser,PlayMinutes,NewUser,CashMinutes,RaceCount) "
                   "VALUES('20330101',55,40,10,1000,2,300,7)")
    cursor.execute("INSERT dbo.RC627_GameSummaryReport(CountryCode,ReportDate,PeakUser,LoginUser,NormalLogoutUser,PeriodBegin,PeriodEnd,Kind) "
                   "VALUES(N'KR','20330101',55,10,8,'20330101','20330102',1)")
    d1, d2 = datetime.datetime(2033, 1, 1), datetime.datetime(2033, 1, 2)
    sets = call_named(cursor, "GetGameDayReport", startDate=d1, endDate=d2)[2]
    need(len(sets[0]) == 1 and len(sets[0][0]) == 13 and sets[0][0][4] == 1000, f"GetGameDayReport {sets}")
    sets = call_named(cursor, "GetDayReport", startDate=d1, endDate=d2)[2]
    need(len(sets[0][0]) == 8, "GetDayReport")
    sets = call_named(cursor, "GetGameSummaryReport", startDate=d1, endDate=d2)[2]
    need(len(sets[0]) == 1 and len(sets[0][0]) == 7, "GetGameSummaryReport")
    return {"reports": "concurrent users, day report 13 columns, summary 7 columns, DW log 7 columns"}


def verify_global(cursor):
    cursor.execute("INSERT dbo.RC627_CashCharge(AccountID,Amount,ChargedAt) VALUES(5,1000,'20330101 12:00')")
    need(call_named(cursor, "GetCashChargeAmount", RqDate="20330101")[2][0] == [(5, 1000)], "GetCashChargeAmount")
    cursor.execute("INSERT dbo.RC627_CashLog(AccountID,CharacterID,StockID,Price,Kind,Publisher,BalanceAfter,LoggedAt) "
                   "VALUES(5,6,12345,300,'T','AS',700,'20330101 12:30')")
    cursor.execute("INSERT dbo.RC627_CashLog(AccountID,CharacterID,StockID,Price,Kind,Publisher,BalanceAfter,LoggedAt) "
                   "VALUES(5,6,12345,300,'T','AS',400,'20330101 12:31')")
    sets = call_named(cursor, "GetCashItemAmount", RqDate="20330101")[2]
    need(len(sets[0]) == 1 and len(sets[0][0]) == 6 and sets[0][0][0] == 12345 and sets[0][0][2] == 2 and sets[0][0][3] == 600,
         f"GetCashItemAmount {sets}")
    return {"cash_reports": "charge and item amount per day"}


def verify_event(cursor):
    cursor.execute("INSERT GameCoupon.dbo.RC627_CouponUse(IssueCouponIDX,AccountID,CharacterID,UsedAt) VALUES(31,5,6,'20330101 08:00')")
    need(call_named(cursor, "GetCouponRewardAmount", RqDate="20330101")[2][0] == [(31, 1)], "GetCouponRewardAmount")
    if scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_CharacterTrack") == 0:  # never delete real ranking rows, even in a rollback
        cursor.execute("INSERT dbo.RC627_CharacterTrack(CharacterID,TrackID,Duration,MaxSpeed,AvgSpeed) VALUES(7,1,100,200,150)")
        need(call_named(cursor, "ResetTrackRanking")[0] == 0, "ResetTrackRanking")
        need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_CharacterTrack") == 0, "ranking emptied")
        need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_CharacterTrackArchive WHERE CharacterID=7") == 1, "ranking archived")
    cursor.execute("INSERT dbo.RC627_EventApplication(EventID,AccountID,CharacterID,EventApplyType,AppliedAt,ItemID,Price) VALUES(77,1,2,1,GETDATE(),3,0)")
    code, out, _ = call_named(cursor, "SetEventReset", EventID=77)
    need(code == 0 and out["Result"] == 0, f"SetEventReset {out}")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_EventApplicationArchive WHERE EventID=77") == 1, "applications archived")
    return {"event": "coupon amounts, track reset archive, event reset archive"}


def verify_gamedb(cursor):
    racer, account = new_racer(cursor, money=5000)
    # one application per account and per racer
    code, out, _ = call_named(cursor, "SetApplyEventFromItem", AccountID=account, CharacterID=racer, EventID=900, EventApplyType=1, ChkAccount=1)
    need(code == 0 and out["Result"] == 0, f"first application {out}")
    code, out, _ = call_named(cursor, "SetApplyEventFromItem", AccountID=account, CharacterID=racer, EventID=900, EventApplyType=1, ChkAccount=1)
    need(out["Result"] == 1, f"second application must be refused {out}")
    code, out, _ = call_named(cursor, "SetApplyEventFromItem", AccountID=1, CharacterID=-9, EventID=900, EventApplyType=1)
    need(out["Result"] == 2, "unknown racer")
    # item transform with expiry: a source item is consumed, money paid, a reward with the given expiry appears
    cursor.execute("""INSERT dbo.RC_GetInventoryItem(CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,ExpireDate,
                      ItemOption1,ItemOption2,ItemOption3,Bonding) VALUES(?,5,1,0,3125,10,10,'20790606',0,0,0,0)""", racer)
    # no OUTPUT without INTO: RC_GetInventoryItem has the RC627_InventoryItemIDXFill trigger (itemidx-fix627.sql)
    source = int(cursor.execute("SELECT CONVERT(bigint,SCOPE_IDENTITY())").fetchval())
    expire = datetime.datetime(2031, 5, 5, 0, 0)
    code, out, _ = call_named(cursor, "SetItemTransformExpireDate", CharacterID=racer, ReqMoney=1200, RwdCarInventoryIDX=5,
                              _MA_SrcCarInventoryItemIDX=source, _00_RwdInventoryCellNo=2, _00_RewAmount=2, _00_RwdItemID=11948,
                              _00_RwdEndurance=7, _00_RwdExpireDate=expire)
    need(code == 0 and out == {"CharacterMoney": 3800, "Result": 0}, f"SetItemTransformExpireDate {out}")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?", source) == 0, "source consumed")
    got = rows(cursor, "SELECT ItemID,CONVERT(varchar(10),ExpireDate,120) FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND InventoryCellNo=2", racer)
    need(got == [(11948, "2031-05-05")] * 2, f"reward rows with expiry {got}")
    code, out, _ = call_named(cursor, "SetItemTransformExpireDate", CharacterID=racer, ReqMoney=999999, RwdCarInventoryIDX=5,
                              _MA_SrcCarInventoryItemIDX=0)
    need(out["Result"] == 2, f"too expensive {out}")
    return {"event_item": "application limits, transform with expiry"}


SMOKE_SKIP_SHARED = {"ResetTrackRanking"}
VERIFIERS = {"GameStat": verify_stat, "GlobalAccount": verify_global, "GameEvent": verify_event, "GameDB00": verify_gamedb}
