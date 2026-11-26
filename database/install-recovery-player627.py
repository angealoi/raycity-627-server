"""Exercise reconstructed player progression, inventory and mission writes on local SQL."""

from contextlib import closing
from importlib import import_module
import re

installer = import_module("install-recovered-procedures")
RACER = 12579


def garage(cursor):
    inventory, size = cursor.execute("""
        SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """, RACER).fetchone()
    occupied = {item[0] for item in cursor.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """, RACER, inventory)}
    return inventory, size, next(slot for slot in range(size) if slot not in occupied)


def verify_core(cursor):
    character_exp, lifetime = cursor.execute("""
        SELECT CharacterExp,AccumulatedRP FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """, RACER).fetchone()
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CurrentRP=100 WHERE CharacterID=?", RACER)
    convert = """
        DECLARE @exp int,@rp int,@lifetime int,@status tinyint;
        EXEC dbo.ConvertRP2CharacterExp ?,?,?,@exp OUTPUT,@rp OUTPUT,@lifetime OUTPUT,@status OUTPUT;
        SELECT @exp,@rp,@lifetime,@status;
    """
    actual = cursor.execute(convert, RACER, 25, 100).fetchone()
    if tuple(actual) != (character_exp + 100, 75, lifetime, 0):
        raise RuntimeError("Character RP conversion or lifetime RP failed")
    car, car_exp, trunk, cap = cursor.execute("""
        SELECT TOP(1) V.CarIDX,V.CarExp,I.InventoryItemIDX,V.CarInventorySize
        FROM dbo.RC_CarInfo AS V JOIN dbo.RC_CarInventoryList AS I ON I.CarIDX=V.CarIDX AND I.CharacterID=V.CharacterID
        WHERE V.CharacterID=? AND V.CarType<>3 AND I.InventoryType=2 ORDER BY V.CarIDX
    """, RACER).fetchone()
    convert = """
        DECLARE @exp int,@rp int,@lifetime int,@status tinyint;
        EXEC dbo.ConvertRP2CarExp ?,?,?,?,@exp OUTPUT,@rp OUTPUT,@lifetime OUTPUT,@status OUTPUT;
        SELECT @exp,@rp,@lifetime,@status;
    """
    actual = cursor.execute(convert, RACER, car, 50, 300).fetchone()
    bad_rp = cursor.execute(convert, RACER, car, 26, 300).fetchone()
    bad_car = cursor.execute(convert, RACER, -1, 1, 300).fetchone()
    if tuple(actual) != (car_exp + 300, 25, lifetime, 0) or bad_rp[-1]!=1 or bad_car[-1]!=1:
        raise RuntimeError("Vehicle RP conversion did not preserve funds and ownership")
    inv, size, slot = garage(cursor)
    cursor.execute("EXEC dbo.SetMaxInventorySize ?,1,?", inv, size+1)
    cursor.execute("""
        DECLARE @status tinyint;
        EXEC dbo.SetQuestReward_InventorySize ?,10,9,@status OUTPUT;
        SELECT @status;
    """, trunk)
    if cursor.fetchval()!=0 or cursor.execute("SELECT CarInventorySize FROM dbo.RC_CarInfo WHERE CarIDX=?",car).fetchval()!=max(cap,9):
        raise RuntimeError("The quest trunk size cap was bypassed")
    if cursor.execute("SELECT InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RACER).fetchval() != size+1:
        raise RuntimeError("Garage capacity was not persisted")
    item = 15274
    if cursor.execute("""
        DECLARE @money int,@status tinyint;
        EXEC dbo.BuyItem ?,?,?,1,0,?,0,0,0,0,0,0,@money OUTPUT,@status OUTPUT;
        SELECT @status;
    """, RACER,inv,slot,item).fetchval()!=0:
        raise RuntimeError("Could not prepare the resale fixture")
    row = cursor.execute("""
        SELECT InventoryItemIDX FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
    """, RACER,inv,slot).fetchval()
    prior = cursor.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RACER).fetchval()
    sell = """
        DECLARE @money int,@status tinyint;
        EXEC dbo.SellCarInventoryItem ?,?,?,?,?,20,@money OUTPUT,@status OUTPUT;
        SELECT @money,@status;
    """
    denied = cursor.execute(sell,RACER,row,inv,slot,item+1).fetchone()
    accepted = cursor.execute(sell,RACER,row,inv,slot,item).fetchone()
    replay = cursor.execute(sell,RACER,row,inv,slot,item).fetchone()
    if (denied[-1],tuple(accepted),replay[-1]) != (1,(prior+20,0),1):
        raise RuntimeError("Inventory resale or replay protection failed")
    if cursor.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RACER).fetchval()!=prior+20:
        raise RuntimeError("Inventoried item paid more than once")
    return {"rp_spent_once_with_lifetime_unchanged": True, "garage_and_trunk_sizes": True,
            "sale_requires_matching_item": True, "sale_consumes_once": True}


def verify_service(cursor):
    cursor.execute("""
        INSERT dbo.RC_GetServiceItem (test1,ItemID,duration,createDate,CharacterID)
        VALUES (-627001,15274,60,'20390601',?),(-627002,15274,120,'20390601',?)
    """, RACER, RACER+1)
    own = [row for row in cursor.execute("EXEC dbo.GetServiceItem ?", RACER) if row[0]<0]
    if len(own)!=1 or tuple(own[0][:3])!=(-627001,15274,60):
        raise RuntimeError("Service item query did not isolate the racer")
    command = """
        DECLARE @status tinyint;
        EXEC dbo.DelServiceItem -627001,@status OUTPUT;
        SELECT @status;
    """
    if [cursor.execute(command).fetchval() for _ in range(2)] != [0,1]:
        raise RuntimeError("Service item could not be consumed exactly once")
    if any(row[0]==-627001 for row in cursor.execute("EXEC dbo.GetServiceItem ?",RACER)):
        raise RuntimeError("Consumed service item remained available")
    return {"per_character_query": True, "service_item_consumption_once": True}


def verify_mission_reward(cursor):
    inventory, _, slot = garage(cursor)
    mission = cursor.execute("SELECT TOP(1) MissionID FROM GameDefinition.dbo.MissionList ORDER BY MissionID").fetchval()
    grant = """
        DECLARE @row bigint,@status tinyint;
        EXEC dbo.SetMissionReward_Item ?,?,?,?,1,15274,0,0,0,0,0,0,@row OUTPUT,@status OUTPUT;
        SELECT @row,@status;
    """
    invalid = cursor.execute(grant,RACER,-1,inventory,slot).fetchone()
    valid = cursor.execute(grant,RACER,mission,inventory,slot).fetchone()
    if tuple(invalid)!=(0,1) or valid[0]<=0 or valid[1]!=0:
        raise RuntimeError("Mission reward did not return its stored item")
    item = cursor.execute("""
        SELECT CharacterID,CarInventoryIDX,InventoryCellNo,ItemID
        FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?
    """, valid[0]).fetchone()
    if tuple(item)!=(RACER,inventory,slot,15274) or cursor.execute(grant,RACER,mission,inventory,slot).fetchone()[1]!=1:
        raise RuntimeError("Mission item reward did not persist or respect capacity")
    return {"item_reward_id_resolves_to_player_inventory": True,"unknown_mission_rejected":True,
            "existing_slot_constraints_applied":True,"actual_client_mission_finish":"untested"}



def verify_use_rp_store(cursor):
    storage, _, slot=garage(cursor)
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CurrentRP=70 WHERE CharacterID=?",RACER)
    lifetime=cursor.execute("SELECT AccumulatedRP FROM dbo.RC_CharacterInfo WHERE CharacterID=?",RACER).fetchval()
    buy="""
        DECLARE @rp int,@lifetime int,@status tinyint;
        EXEC dbo.BuyRpItem ?,?,?,1,?,15274,0,0,0,0,0,0,@rp OUTPUT,@lifetime OUTPUT,@status OUTPUT;
        SELECT @rp,@lifetime,@status;
    """
    refuse=cursor.execute(buy,RACER,storage,slot,71).fetchone()
    accepted=cursor.execute(buy,RACER,storage,slot,35).fetchone()
    retry=cursor.execute(buy,RACER,storage,slot,35).fetchone()
    if (tuple(refuse),tuple(accepted),tuple(retry))!=((70,lifetime,1),(35,lifetime,0),(35,lifetime,1)):
        raise RuntimeError("RP purchase debited funds before inventory acceptance")
    row,instance=cursor.execute("""
        SELECT InventoryItemIDX,ItemIDX FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
    """,RACER,storage,slot).fetchone()
    use="""
        DECLARE @status tinyint;
        EXEC dbo.SetItemUsing ?,?,?,15274,4,@status OUTPUT;
        SELECT @status;
    """
    if [cursor.execute(use,RACER,row,index).fetchval() for index in (0,instance,instance)] != [1,0,1]:
        raise RuntimeError("Use should consume one exact inventory instance")
    if cursor.execute("SELECT UsingSource FROM dbo.RC627_ItemUse WHERE InventoryItemIDX=?",row).fetchval()!=4:
        raise RuntimeError("Item consumption did not persist the native use source")
    return {"rp_store_atomically_charges_and_grants":True,"item_instance_consumed_once":True}


def verify_grants(cursor):
    skill=cursor.execute("""
        SELECT TOP(1) SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=0 AND SkillID>0
        ORDER BY SkillID DESC
    """).fetchval()
    cursor.execute("EXEC dbo.AddSkill ?,?,0,3",RACER,skill)
    cursor.execute("EXEC dbo.SetQuestReward_Skill ?,?,0,4",RACER,skill)
    cursor.execute("EXEC dbo.AddSkill ?,?,0,1",RACER,skill)
    rows=dict(cursor.execute("EXEC dbo.GetSkillList ?",RACER).fetchall())
    if rows[skill]!=4:
        raise RuntimeError("Quest skill rank did not persist and read back")
    legend=cursor.execute("""
        SELECT TOP(1) SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2 AND SkillID>0
        ORDER BY SkillID DESC
    """).fetchval()
    if legend is None:
        raise RuntimeError("Expected a restored definition for a legend skill")
    cursor.execute("EXEC dbo.SetQuestReward_Skill ?,?,2,1",RACER,legend)
    cursor.execute("EXEC dbo.SetQuestReward_Skill ?,?,2,1",RACER,legend)
    rows=[tuple(row) for row in cursor.execute("EXEC dbo.GetSkillImproveList ?",RACER) if row[0]==legend]
    if set(rows)!={(legend,n,1) for n in range(7)} or len(rows)!=7:
        raise RuntimeError("Legend skill improvements were duplicated or missing")
    return {"player_skill_readback":True,"quest_level_is_not_downgraded":True,
            "legend_improvement_slots_unduplicated":True}


def relax_sql():
    sql=(installer.RUN/"relax-gauge627.sql").read_text(encoding="utf-8-sig")
    local=import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        cursor=connection.cursor()
        cursor.execute("USE GameDB00")
        row=cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.GetCharacterInfo',N'P'))").fetchval()
    old=r"@RelaxGauge\s*=\s*0(?=,)"
    new="@RelaxGauge = COALESCE((SELECT G.RelaxGauge FROM dbo.RC627_CharacterRelax AS G WHERE G.CharacterID=t.CharacterID),0)"
    if new not in row:
        row,count=re.subn(old,new,row,flags=re.I)
        if count!=1:
            raise RuntimeError("Could not identify the existing RelaxGauge assignment")
    row=re.sub(r"^\s*(CREATE|ALTER)\s+PROCEDURE\s+(?:\[dbo\]\.\[GetCharacterInfo\]|dbo\.GetCharacterInfo)", "ALTER PROCEDURE dbo.GetCharacterInfo",row,count=1,flags=re.I)
    if not row.startswith("ALTER PROCEDURE dbo.GetCharacterInfo"):
        raise RuntimeError("Unexpected GetCharacterInfo header")
    # Normalize the header installed by SQL Server on a subsequent run.
    return sql+"\nGO\n"+row


def verify_relax(cursor):
    setter="""
        DECLARE @gauge int;
        EXEC dbo.SetRelaxGauge ?,?,5000,@gauge OUTPUT; SELECT @gauge;
    """
    observed=[cursor.execute(setter,RACER,x).fetchval() for x in (6000,-650)]
    if observed!=[5000,4350]:
        raise RuntimeError("Relax gauge clamp or subtraction failed")
    names=[row[0] for row in cursor.execute("""
        SELECT name FROM sys.parameters WHERE object_id=OBJECT_ID(N'dbo.GetCharacterInfo') ORDER BY parameter_id
    """)]
    args=["@CharacterID=?", "@RelaxGauge=@gauge OUTPUT"]
    args.extend(name+"=NULL" for name in names if name not in ("@CharacterID","@RelaxGauge"))
    gauge=cursor.execute("DECLARE @gauge int; EXEC dbo.GetCharacterInfo "+",".join(args)+"; SELECT @gauge;",RACER).fetchval()
    if gauge!=4350 or cursor.execute(setter,RACER,-8000).fetchval()!=0:
        raise RuntimeError("The login query did not read the stored relaxation gauge")
    return {"lower_and_upper_limits":True,"same_login_procedure_reads_persistent_gauge":True}


if __name__ == "__main__":
    installer.install("core-progression627.sql","GameDB00",verify_core,"core-progression.json")
    installer.install("service-items627.sql","GlobalAccount",verify_service,"service-items.json")
    installer.install("mission-item-reward627.sql","GameDB00",verify_mission_reward,"mission-item-reward.json")
    installer.install("item-use-rp-store627.sql","GameDB00",verify_use_rp_store,"item-use-rp-store.json")
    installer.install("skill-grants627.sql","GameDB00",verify_grants,"skill-grants.json")
    installer.install(relax_sql,"GameDB00",verify_relax,"relax-gauge.json",preserve_parameters=("GetCharacterInfo",))
