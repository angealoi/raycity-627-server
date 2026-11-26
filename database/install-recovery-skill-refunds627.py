"""Verify full, legend, single-skill and individual tuning refunds."""

from importlib import import_module

installer=import_module("install-recovered-procedures")
maintenance=import_module("install-recovery-item-maintenance627")


def verify(sql):
    racer=maintenance.player.RACER
    inventory,capacity,_=maintenance.player.garage(sql)
    used={row[0] for row in sql.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """,racer,inventory)}
    slots=[index for index in range(capacity) if index not in used][:4]
    definitions=(12029,12029,12029,12028)
    if len(slots)!=len(definitions):
        raise RuntimeError("The skill refund fixture needs four empty inventory cells")
    tickets=[maintenance.inventory_item(sql,racer,inventory,slot,item) for slot,item in zip(slots,definitions)]
    normal,legend,other=205,705,208
    sql.execute("UPDATE dbo.RC_CharacterState SET AcquirePoint=10,LegendAcquirePoint=20,ImprovePoint=30 WHERE CharacterID=?",
                racer)
    for skill,kind in [(normal,1),(legend,2),(other,1)]:
        sql.execute("EXEC dbo.AddSkill ?,?,?,2",racer,skill,kind)
    sql.execute("UPDATE dbo.GetSkillImprove SET SkillLeve=3 WHERE CharacterID=? AND SkillID=? AND SkillType=4",
                racer,legend)
    tune="""
        DECLARE @result tinyint,@level smallint,@points smallint;
        EXEC dbo.UndoSkillImprove ?,?,?,?,6,@result OUTPUT,@level OUTPUT,@points OUTPUT;
        SELECT @result,@level,@points;
    """
    if tuple(sql.execute(tune,racer,tickets[0][0],legend,9).fetchone())!=(1,0,0):
        raise RuntimeError("An invalid tuning slot consumed a refund item")
    if tuple(sql.execute(tune,racer,tickets[0][0],legend,4).fetchone())!=(0,2,36):
        raise RuntimeError("Tuning refund did not remove exactly one level")
    leg="""
        DECLARE @status tinyint,@level smallint,@legend smallint,@improve smallint;
        EXEC dbo.UndoLegendSkill ?,?,?,18,5,1,@status OUTPUT,@level OUTPUT,@legend OUTPUT,@improve OUTPUT;
        SELECT @status,@level,@legend,@improve;
    """
    if tuple(sql.execute(leg,racer,tickets[1][0],legend).fetchone())!=(0,0,38,41):
        raise RuntimeError("Legend refund did not return legend and tuning points")
    if tuple(sql.execute(leg,racer,tickets[1][0],legend).fetchone())!=(1,0,0,0):
        raise RuntimeError("Legend refund replay reused the consumed ticket")
    one="""
        DECLARE @status tinyint,@level smallint,@acquire smallint,@improve smallint;
        EXEC dbo.UndoSkill ?,?,?,9,0,1,@status OUTPUT,@level OUTPUT,@acquire OUTPUT,@improve OUTPUT;
        SELECT @status,@level,@acquire,@improve;
    """
    if tuple(sql.execute(one,racer,tickets[2][0],normal).fetchone())!=(0,0,19,41):
        raise RuntimeError("Single-skill refund used the incorrect point currency")
    whole="""
        DECLARE @status tinyint,@acquire smallint,@legend smallint,@improve smallint;
        EXEC dbo.UndoAllSkill ?,?,2,3,2,1,?,12028,@status OUTPUT,@acquire OUTPUT,@legend OUTPUT,@improve OUTPUT;
        SELECT @status,@acquire,@legend,@improve;
    """
    if tuple(sql.execute(whole,racer,*tickets[3]).fetchone())!=(0,22,40,42):
        raise RuntimeError("All-skill refund did not persist all three ordinary outputs")
    if any(sql.execute("SELECT COUNT(*) FROM dbo."+table+" WHERE CharacterID=?",racer).fetchval()
           for table in ("RC_GetSkillListOwner","GetSkillImprove")):
        raise RuntimeError("The all-skill reset kept individually learned or improved skills")
    if any(sql.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?",row).fetchval()
           for row,_ in tickets):
        raise RuntimeError("A used refund ticket remained in inventory")
    if not list(sql.execute("EXEC dbo.GetSkillList ?",racer)):
        raise RuntimeError("The reset removed base game skills")
    return {"all_three_skill_point_balances":True,"base_skills_preserved":True,
            "owned_reset_tickets_consumed_once":True,"single_legend_and_tuning_updates":True,
            "client_skill_reset":"untested"}


if __name__=="__main__":
    installer.install("undo-skills627.sql","GameDB00",verify,"skill-refunds.json")
