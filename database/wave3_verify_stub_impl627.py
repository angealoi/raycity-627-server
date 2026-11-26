"""Behavior checks of stub-impl627.sql (run by install-recovery-wave3.py in a rolled-back savepoint, per database)."""
import datetime

from wave3_common import call, call_named, need, new_car, new_racer, rows, scalar


def verify_global(cursor):
    report = {}
    account = 988001
    cursor.execute("INSERT dbo.RC_Account(EmailID,Password,Gender,AccountState,BirthYear,CashBalance,CreateDate,LastTutorial,Ban,Session) "
                   "VALUES(N'w3stub',N'x',0,5,1990,0,GETDATE(),0,0,0)")
    account = scalar(cursor, "SELECT AccountID FROM dbo.RC_Account WHERE EmailID=N'w3stub'")
    code, out, _ = call_named(cursor, "Login", AccountID=account, ClientIPPrv="10.0.0.1", ClientIPPub="1.2.3.4", PCBangID="pc", CurConnServerID=3)
    need(code == 0 and scalar(cursor, "SELECT Session FROM dbo.RC_Account WHERE AccountID=?", account) == 1, "Login sets Session")
    need(scalar(cursor, "SELECT LogoutAt FROM dbo.RC627_AccountSession WHERE AccountID=?", account) is None, "session row open")
    code, _, _ = call_named(cursor, "LogOut", AccountID=account, TodayPlayTime=70, TodayOfflineTime=5)
    need(code == 0 and scalar(cursor, "SELECT Session FROM dbo.RC_Account WHERE AccountID=?", account) == 0, "LogOut clears Session")
    need(rows(cursor, "SELECT TodayPlayTime,TodayOfflineTime FROM dbo.RC627_AntiAddict WHERE AccountID=?", account) == [(70, 5)], "anti addict")
    code, _, _ = call(cursor, "LogOut", [("int", account), ("int", 0), ("int", 0)])
    need(code == 0, "LogOut with zero times")
    report["login_logout_antiaddict"] = "ok"

    now = datetime.datetime.now()
    cursor.execute("INSERT dbo.RC627_BonusTime(BonusName,StartsAt,EndsAt,ExpRate) VALUES(N'w3 exp x2',?,?,2000)",
                   now - datetime.timedelta(hours=1), now + datetime.timedelta(hours=1))
    cursor.execute("INSERT dbo.RC627_BonusTime(BonusName,StartsAt,EndsAt,ExpRate) VALUES(N'w3 old',?,?,3000)",
                   now - datetime.timedelta(days=3), now - datetime.timedelta(days=2))
    code, _, sets = call_named(cursor, "GetBonusTime")
    need(len(sets[0]) == 1 and len(sets[0][0]) == 13 and sets[0][0][8] == 2000, f"GetBonusTime {sets}")
    report["GetBonusTime"] = "active window only, 13 columns"
    cursor.execute("INSERT dbo.RC627_ICafeIP(IPAddress,Grade) VALUES('9.9.9.9',2)")
    code, _, sets = call_named(cursor, "GetIPList")
    need(("9.9.9.9", 2) in sets[0], "GetIPList")
    # guild point reservation recovery needs GameDB00.IDX_GuildInfo_Table (a table of another database)
    cursor.execute("""INSERT GameDB00.dbo.IDX_GuildInfo_Table(GuildIDX,GuildName,GuildMessage,MaxGuildMember,CurGuildMember,RemainNextItemCount,GuildLevel,GuildExp,AccumulateGP,CurrentGP)
                      VALUES(-777,N'w3guild',N'',10,1,0,1,0,0,100)""")
    cursor.execute("INSERT dbo.RC627_GuildPointReservation(GuildIDX,DecreasePoint,DecreaseType) VALUES(-777,-30,1)")
    need(call_named(cursor, "RecoveryGuildPointDecrease")[0] == 0, "RecoveryGuildPointDecrease")
    need(scalar(cursor, "SELECT CurrentGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=-777") == 130, "GP refunded")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_GuildPointReservation WHERE GuildIDX=-777 AND ClosedAt IS NULL") == 0, "reservation closed")
    report["RecoveryGuildPointDecrease"] = "refund 30 GP and closes the reservation"
    return report


def verify_definition(cursor):
    report = {}
    code, out, _ = call_named(cursor, "GetCountryRelease", CountryCode="KR")
    need(out == {"MaxLevel": 50, "MaxCarLevel": 200, "InitGuildCount": 0, "MaxGuildCount": 0}, f"GetCountryRelease {out}")
    code, _, sets = call_named(cursor, "GetCarSkill")
    need(len(sets[0]) >= 1 and all(len(r) == 2 for r in sets[0]), "GetCarSkill")
    code, _, sets = call_named(cursor, "GetDealItemList")
    need(len(sets[0]) >= 1 and len(sets[0][0]) == 8, f"GetDealItemList {sets}")
    code, _, sets = call_named(cursor, "GetDealShopList")
    need(len(sets[0]) == 1 and sets[0][0][0] == 1677 and len(sets[0][0]) == 8, f"GetDealShopList {sets}")
    code, _, sets = call_named(cursor, "GetDealSellItemList", DealShopID=1677)
    need([r[0] for r in sets[0]] == [3494, 3496, 3508], f"GetDealSellItemList {sets}")
    code, _, sets = call_named(cursor, "GetDealShopPolList", DealShopID=1677)
    need(len(sets[0]) == 1, "GetDealShopPolList")
    code, _, sets = call_named(cursor, "GetDealItemReward", DealItemID=3494)
    need(sets[0] == [(1, 1)], "GetDealItemReward")
    code, _, sets = call_named(cursor, "GetOJTLevelRatioList", LevelType=1)
    need(len(sets[0]) == 50 and sets[0][0] == (1, 100), "GetOJTLevelRatioList")
    for name in ("GetJunctionList", "GetJunctionChainList"):
        need(call_named(cursor, name)[0] == 0, name)
    cursor.execute("INSERT dbo.RC627_Junction(JunctionID,JunctionName) VALUES(-5,N'w3')")
    cursor.execute("INSERT dbo.RC627_JunctionSpline(JunctionID,SplineNo,Points) VALUES(-5,0,N'0 0 0')")
    need(call_named(cursor, "GetJunctionSpline", JunctionID=-5)[2][0] == [(0, "0 0 0")], "GetJunctionSpline")
    report["definition_procs"] = "country release 50/200, deal shop 1677, OJT ratios, junction tables"
    return report


def verify_gamedb(cursor):
    report = {}
    racer, account = new_racer(cursor, money=1000)
    # ability points
    code, out, _ = call_named(cursor, "AddAbilityPoint", CharacterID=racer, CarIDX=1, CarLevel=2, AbilityPointType=2, AbilityPointAmount=5)
    need(code == 0 and out == {"Result": 0, "CurrentAP": 5}, f"AddAbilityPoint {out}")
    code, out, _ = call_named(cursor, "AddAbilityPointFromQuest", CharacterID=racer, CarIDX=1, QuestID=9, AbilityPointType=2, AbilityPointAmount=3)
    need(out == {"Result": 0, "CurrentAP": 8}, f"AddAbilityPointFromQuest {out}")
    need(call_named(cursor, "AddAbilityPoint", CharacterID=racer, CarIDX=1, CarLevel=2, AbilityPointType=9, AbilityPointAmount=1)[1]["Result"] == 1, "bad type")
    need(scalar(cursor, "SELECT ImprovePoint FROM dbo.RC_CharacterState WHERE CharacterID=?", racer) == 8, "ImprovePoint stored")
    # logs and flags
    call_named(cursor, "AddMission", CharacterID=racer, MissionID=240, MissionResult=1, S_Money=100)
    call_named(cursor, "SetTutorialLog", CharacterID=racer, TutorialID=1, StepID=2, Duration=3, Result=2)
    call_named(cursor, "LeaveGame", AccountID=account, CharacterID=racer, ConnLogKey=5)
    call_named(cursor, "SetGameOption_Tip", CharacterID=racer, TipLevel=3)
    call_named(cursor, "SetGameOption_Tip", CharacterID=racer, TipLevel=4)
    call_named(cursor, "SetInventoryErrorState", CharacterID=racer)
    call_named(cursor, "SetInventoryErrorState", CharacterID=racer)
    need(scalar(cursor, "SELECT TipLevel FROM dbo.RC627_GameOption WHERE CharacterID=?", racer) == 4, "tip level upsert")
    need(scalar(cursor, "SELECT ErrorCount FROM dbo.RC627_InventoryError WHERE CharacterID=?", racer) == 2, "error count")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_MissionLog WHERE CharacterID=?", racer) == 1, "mission log")
    # rename flag
    need(call_named(cursor, "GetCharacterStateRename", CharacterID=racer)[1]["CharacterState"] == 0, "rename 0")
    cursor.execute("INSERT dbo.RC627_RenameRequired(CharacterID) VALUES(?)", racer)
    need(call_named(cursor, "GetCharacterStateRename", CharacterID=racer)[1]["CharacterState"] == 255, "rename 255")
    # deal
    idx = call_named(cursor, "SetQuestReward_DealClient", CharacterID=racer, DealClientID=77)[1]["DealClientIDX"]
    need(call_named(cursor, "SetQuestReward_DealClient", CharacterID=racer, DealClientID=77)[1]["DealClientIDX"] == idx, "deal client idempotent")
    need(call_named(cursor, "GetDealClientList", CharacterID=racer)[2][0] == [(idx, 77)], "GetDealClientList")
    cursor.execute("INSERT dbo.RC627_DealInventory(CharacterID,DealItemID,Amount) VALUES(?,3494,4)", racer)
    need(call_named(cursor, "GetDealItemList", CharacterID=racer)[2][0] == [(3494, 4)], "GetDealItemList (character)")
    need(len(call_named(cursor, "GetDealInventory", CharacterID=racer)[2][0][0]) == 3, "GetDealInventory 3 columns")
    # cars
    car = new_car(cursor, racer, car_id=1001)
    need(call_named(cursor, "ChkExistCarID", CharacterID=racer, CarID=1001)[1]["Result"] == 1, "ChkExistCarID owned")
    need(call_named(cursor, "ChkExistCarID", CharacterID=racer, CarID=1002)[1]["Result"] == 0, "ChkExistCarID free")
    cursor.execute("INSERT dbo.RC627_CarExt(CarIDX,CharacterID,RentCarExpireDate,RentState) VALUES(?,?,DATEADD(day,5,GETDATE()),1)", car, racer)
    need(call_named(cursor, "DelExpireRentCar", CharacterID=racer, CarIDX=car, CarID=1001)[1]["Result"] == 1, "rental not expired is kept")
    cursor.execute("UPDATE dbo.RC627_CarExt SET RentCarExpireDate=DATEADD(day,-1,GETDATE()) WHERE CarIDX=?", car)
    need(call_named(cursor, "DelExpireRentCar", CharacterID=racer, CarIDX=car, CarID=1001)[1]["Result"] == 0, "expired rental removed")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_CarInfo WHERE CarIDX=?", car) == 0, "car deleted")
    # paid skill
    code, out, _ = call_named(cursor, "AddSkillUsingWithMoney", CharacterID=racer, SkillID=701, SpentSP=1, Amount=400)
    need(code == 0 and out["Result"] == 0 and out["RetCharacterMoney"] == 600 and out["SkillUsingIDX"] > 0, f"AddSkillUsingWithMoney {out}")
    need(scalar(cursor, "SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == 600, "money paid")
    import pyodbc
    cursor.execute("SAVE TRANSACTION NoMoney")
    try:
        call_named(cursor, "AddSkillUsingWithMoney", CharacterID=racer, SkillID=702, SpentSP=1, Amount=9999)
        raise RuntimeError("an unaffordable skill must fail")
    except pyodbc.Error:
        pass
    cursor.execute("ROLLBACK TRANSACTION NoMoney")
    # capsule reward chain (tables of worklist-new627-a.sql, GameEvent)
    cursor.execute("INSERT GameEvent.dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1) "
                   "OUTPUT INSERTED.RCRIDX VALUES(?,1,1,1,1,11948,2,0)", racer)
    reward = cursor.fetchone()[0]
    need(call_named(cursor, "ChkExistRandomCapsuleReward", RCRIDX=reward)[1]["Result"] == 0, "reward waiting")
    code, out, _ = call_named(cursor, "SetCapsuleReward_Item", CharacterID=racer, StockID=1, RCRIDX=reward, CarInventoryIDX=7,
                              InventoryCellNo=3, MaxStackCnt=5, ItemID=11948, Endurance=100)
    need(code == 0 and out["Result"] == 0 and out["CarInventoryItemIDX"] > 0, f"SetCapsuleReward_Item {out}")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND InventoryCellNo=3 AND ItemID=11948", racer) == 2, "2 pieces")
    need(call_named(cursor, "ChkExistRandomCapsuleReward", RCRIDX=reward)[1]["Result"] == 1, "reward claimed")
    cursor.execute("INSERT GameEvent.dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1) "
                   "OUTPUT INSERTED.RCRIDX VALUES(?,1,1,1,2,0,1,5000)", racer)
    rain = cursor.fetchone()[0]
    code, out, _ = call_named(cursor, "SetCapsuleReward_Item", CharacterID=racer, StockID=1, RCRIDX=rain, RandomType=2)
    need(out["Result"] == 0 and out["RetCharacterMoney"] == 5600, f"rain reward {out}")
    report["capsule_reward"] = "item pieces, rain money, claimed state"
    # coupon: money + item reward, then the second use is refused with 8
    before = scalar(cursor, "SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer)
    args = dict(CharacterID=racer, IssueCouponIDX=9001, Reward_ON_Money=1, RewardMoney=777, Reward_ON_Item=1,
                _01_CarInventoryIDX=7, _01_InventoryCellNo=9, _01_MaxStackCnt=1, _01_Amount=1, _01_ItemID=11949, _01_Endurance=50)
    code, out, _ = call_named(cursor, "SetUseCoupon", **args)
    need(code == 0 and out["Result"] == 0 and out["CharacterMoney"] == before + 777, f"SetUseCoupon {out}")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND ItemID=11949", racer) == 1, "coupon item")
    code, out, _ = call_named(cursor, "SetUseCoupon", **args)
    need(code == 0 and out["Result"] == 8, f"second use must give 8: {out}")
    need(scalar(cursor, "SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == before + 777, "no second grant")
    report["SetUseCoupon"] = "money+item once, then Result 8"
    # auction recovery
    cursor.execute("""INSERT dbo.RC627_Auction(SellerID,SellerName,ItemID,ItemAmount,SellPrice,RegistrationTax,EndsAt,State,BuyerID,ClosedAt)
                      OUTPUT INSERTED.AuctionIDX VALUES(?,N'w3',11948,1,500,0,DATEADD(day,1,GETDATE()),4,?,NULL)""", racer, racer + 1)
    auction = cursor.fetchone()[0]
    sets = call_named(cursor, "GetAuctionSellLog", MaxDate=datetime.datetime.now() + datetime.timedelta(days=10))[2]
    need(len(sets[0][0]) == 8 and any(r[0] == auction for r in sets[0]), "GetAuctionSellLog row")
    need(call_named(cursor, "GetAuctionBuyLog", AuctionIDX=auction, SellCharacterID=racer, SellItemID=11948, SellItemCount=1,
                    BuyCharacterID=racer + 1)[1]["Result"] == 0, "GetAuctionBuyLog")
    need(scalar(cursor, "SELECT State FROM dbo.RC627_Auction WHERE AuctionIDX=?", auction) == 1, "reservation undone")
    report["auction_recovery"] = "State 4 -> 1"
    return report


def verify_event(cursor):
    from wave3_common import call_named as cn
    cursor.execute("INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1) "
                   "OUTPUT INSERTED.RCRIDX VALUES(424242,1,1,1,1,11948,1,0)")
    reward = cursor.fetchone()[0]
    sets = cn(cursor, "GetRandomCapsuleRewardList", CharacterID=424242)[2]
    need(len(sets[0]) == 1 and len(sets[0][0]) == 8 and sets[0][0][0] == reward, f"reward list {sets}")
    need(cn(cursor, "DelRandomCapsuleReward", RCRIDX=reward)[1]["Result"] == 0, "Del")
    need(cn(cursor, "GetRandomCapsuleRewardList", CharacterID=424242)[2][0] == [], "claimed rewards are not listed")
    sets = cn(cursor, "GetRandomCapsuleCount")[2]
    need(len(sets[0][0]) == 6, f"GetRandomCapsuleCount {sets}")
    need(cn(cursor, "InitRandomCapsuleMachine", CountryCode="KR")[0] == 0, "InitRandomCapsuleMachine")
    return {"capsule": "list, claim, count"}


def verify_stat(cursor):
    cursor.execute("INSERT dbo.Rc_GameConcurrentUser(ConcurrentUserType,ChannelID,LoginUser,LogoutUser,NormalLogoutUser,ConcurrentUser,BasePeriod) "
                   "VALUES(1,1,10,8,8,55,DATEADD(day,-1,GETDATE()))")
    need(call_named(cursor, "UpdateGameDayReport")[0] == 0, "UpdateGameDayReport")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_GameDayReport WHERE PeakUser>=55") >= 1, "day report row")
    need(call_named(cursor, "UpdateGameSummaryReport", CountryCode="KR")[0] == 0, "UpdateGameSummaryReport")
    return {"reports": "day row from samples, summary row"}


VERIFIERS = {"GlobalAccount": verify_global, "GameDefinition": verify_definition, "GameDB00": verify_gamedb,
             "GameEvent": verify_event, "GameStat": verify_stat}
