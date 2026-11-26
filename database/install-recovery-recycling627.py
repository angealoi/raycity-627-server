"""Install the 627 item-regeneration recipes and native ten-material writer."""

import csv
import hashlib
from importlib import import_module

installer=import_module("install-recovered-procedures")
maintenance=import_module("install-recovery-item-maintenance627")
player=maintenance.player
RUN=installer.RUN
RECIPE_HASH="04caa3bba1166bdced48579bd63a9804e9eb873272f6c7f3d51233e64e03ee72"
MATERIAL_FIELDS=(("RawCarInventoryItemIDX","bigint"),("RawItemIDX","bigint"),("RawItemID","int"))
MATERIAL_SLOTS=range(1,11)


def recipes():
    source=RUN.parent/"627-original-analysis/db-seeds/item-recycling.csv"
    if hashlib.sha256(source.read_bytes()).hexdigest()!=RECIPE_HASH:
        raise RuntimeError("Item recipe export does not match the reviewed Korean resource")
    with source.open(encoding="utf-8-sig",newline="") as handle:
        return sorted(tuple(int(row[name]) for name in (
            "source_item_id","result_item_id","result_quantity","matches_580_auto_added_values"))
            for row in csv.DictReader(handle))


def rules_sql():
    script=(RUN/"recycling-rules627.sql").read_text(encoding="utf-8")
    content=recipes()
    for start in range(0,len(content),500):
        values=",\n".join("("+",".join(map(str,row))+")" for row in content[start:start+500])
        script+=f"""
GO
INSERT dbo.RC627_RepairRecipe(TargetItemID,MaterialItemID,MaterialCount,NativeDefault)
SELECT R.TargetItemID,R.MaterialItemID,R.MaterialCount,R.NativeDefault FROM (VALUES
{values}
) AS R(TargetItemID,MaterialItemID,MaterialCount,NativeDefault)
WHERE NOT EXISTS(
    SELECT 1 FROM dbo.RC627_RepairRecipe AS E WHERE E.TargetItemID=R.TargetItemID
);
"""
    return script


def writer_sql():
    script=(RUN/"recycling-item627.sql").read_text(encoding="utf-8")
    keys=[[f"@_{index:02d}_{field}" for field,_ in MATERIAL_FIELDS] for index in MATERIAL_SLOTS]
    parameters=",\n    ".join(", ".join(f"{key} {kind}" for key,(_,kind) in zip(row,MATERIAL_FIELDS)) for row in keys)
    values=",\n        ".join("("+",".join(row)+")" for row in keys)
    return script.replace("/* RAW_PARAMETERS */",parameters+",").replace("/* RAW_ROWS */",values)


def verify_rules(cursor):
    expected=recipes()
    stored=list(map(tuple,cursor.execute("""
        SELECT TargetItemID,MaterialItemID,MaterialCount,CONVERT(int,NativeDefault)
        FROM dbo.RC627_RepairRecipe ORDER BY TargetItemID
    """)))
    public=list(map(tuple,cursor.execute("EXEC dbo.GetItemRecyclingList")))
    if expected!=stored or public!=[row[:3] for row in expected if not row[3]]:
        raise RuntimeError("The original Korean item regeneration rules were changed")
    return {"korean_rules":len(stored),"explicit_rules":len(public),
            "recipes_above_native_parameter_capacity":sum(row[2]>10 for row in stored),
            "source_sha256":RECIPE_HASH}


def verify_writer(cursor):
    racer=player.RACER
    inventory,capacity,slot=player.garage(cursor)
    target,material,needed,maximum=cursor.execute("""
        SELECT TOP(1) R.TargetItemID,R.MaterialItemID,R.MaterialCount,I.EnduranceMax
        FROM GameDefinition.dbo.RC627_RepairRecipe AS R
        JOIN GameDefinition.dbo.RC_GetItemList AS I ON I.id=R.TargetItemID
        WHERE R.NativeDefault=0 AND R.MaterialCount BETWEEN 2 AND 3 AND I.EnduranceMax>30
          AND EXISTS(SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id=R.MaterialItemID)
        ORDER BY R.TargetItemID
    """).fetchone()
    target_row,instance=maintenance.inventory_item(cursor,racer,inventory,slot,target,maximum)
    cursor.execute("UPDATE dbo.RC_GetInventoryItem SET MaxEndurance=?,CurEndurance=20 WHERE InventoryItemIDX=?",
                   maximum-10,target_row)
    used={r[0] for r in cursor.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """,racer,inventory)}
    slots=[slot for slot in range(capacity) if slot not in used][:needed]
    materials=[(*maintenance.inventory_item(cursor,racer,inventory,position,material),material) for position in slots]
    if len(materials)!=needed:
        raise RuntimeError("The regeneration fixture could not acquire all materials")
    placeholders=",".join("?" for _ in range(4+30))
    sql=f"DECLARE @result tinyint; EXEC dbo.RecyclingItem {placeholders},@result OUTPUT; SELECT @result;"
    def use(items):
        args=[n for row in items for n in row]+[0]*(30-3*len(items))
        return cursor.execute(sql,inventory,target_row,instance,target,*args).fetchval()
    def remaining():
        return sum(cursor.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?",row)
                   .fetchval() for row,_,_ in materials)
    missing=list(materials)
    missing[-1]=(2147483626,materials[-1][1],material)
    if use(materials[:-1])!=1 or use(missing)!=1 or remaining()!=needed:
        raise RuntimeError("Failed regeneration consumed valid materials partially")
    if use(materials)!=0 or remaining()!=0 or use(materials)!=1:
        raise RuntimeError("Regeneration did not consume the specified materials once")
    after=cursor.execute("SELECT MaxEndurance,CurEndurance FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?",
                         target_row).fetchone()
    if tuple(after)!=(maximum,maximum):
        raise RuntimeError("Regeneration did not return the target to the catalog durability")
    return {"native_parameter_count":35,"owned_materials_consumed_once":True,
            "restore_catalog_endurance":True,"client_regeneration":"untested"}


if __name__=="__main__":
    installer.install(rules_sql,"GameDefinition",verify_rules,"recycling-rules.json")
    installer.install(writer_sql,"GameDB00",verify_writer,"recycling-item.json")
