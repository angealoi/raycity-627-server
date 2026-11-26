"""Supply archived Korean names and descriptions for skills, options and car classes."""

import argparse
from collections import defaultdict
from contextlib import closing
import csv
from importlib import import_module
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent
SEEDS = RUN.parent / "627-original-analysis/db-seeds"
THAI = re.compile(r"[\u0e01-\u0e59]{2}")


def source(name):
    with (SEEDS / name).open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def install(sql):
    defs = [
        (int(row["skill_id"]), int(row["category"]),
         *(row[f"text_{i}"] for i in range(1, 5)))
        for row in source("skills.csv")
    ]
    by_level = {}
    conflicts = set()
    by_signature = defaultdict(set)
    by_skill = defaultdict(set)
    for row in source("skill-instances.csv"):
        key = int(row["skill_id"]), int(row["wire_word"])
        value = row["text_1"], row["text_2"]
        by_skill[key[0]].add(value)
        signature = (key[0], *(int(row[f"int_{i}"]) for i in range(1, 4)),
                     *(round(float(row[f"float_{i}"]), 6) for i in range(1, 5)))
        by_signature[signature].add(value)
        if key in by_level and by_level[key] != value:
            conflicts.add(key)
        by_level[key] = value
    instances = [(*key, *value) for key, value in by_level.items() if key not in conflicts]
    rank_texts = []
    for row in sql.execute("""
        SELECT SkillID, unknow1, SkillLevel, needSP, unknow3, unknow4, unknow5, unknow6,
               unknow7, unknow8, SkillListDescription, SkillListPreDesc
          FROM dbo.RC_GetSkillInstanceList
    """):
        skill, rank, level = row[:3]
        if not any(THAI.search(text or "") for text in row[10:]):
            continue
        signature = (skill, *row[3:6], *(round(float(value), 6) for value in row[6:10]))
        choices = by_signature.get(signature, set())
        if len(choices) != 1:
            choices = by_skill.get(skill, set())
        if len(choices) == 1:
            rank_texts.append((skill, rank, level, *next(iter(choices))))
    options = [
        (int(row["option_group_id"]), row["text_1"], row["text_2"])
        for row in source("option-groups.csv")
    ]
    classes = [(int(row["class_id"]), row["class_name"]) for row in source("car-classes.csv")]
    definitions = {
        "RC627_SkillText": (
            "SkillID smallint, SkillType tinyint, Name nvarchar(512), Icon nvarchar(512), "
            "Shortcut nvarchar(1024), Description nvarchar(2000), PRIMARY KEY(SkillID, SkillType)", defs,
        ),
        "RC627_SkillInstanceText": (
            "SkillID smallint, SkillLevel smallint, Description nvarchar(2000), "
            "Prerequisite nvarchar(2000), PRIMARY KEY(SkillID, SkillLevel)", instances,
        ),
        "RC627_SkillRankText": (
            "SkillID smallint, SkillRank smallint, SkillLevel smallint, Description nvarchar(2000), "
            "Prerequisite nvarchar(2000), PRIMARY KEY(SkillID, SkillRank, SkillLevel)", rank_texts,
        ),
        "RC627_OptionText": (
            "OptionID int PRIMARY KEY, FirstText nvarchar(512), SecondText nvarchar(512)", options,
        ),
        "RC627_CarClassText": ("ClassID tinyint PRIMARY KEY, Name nvarchar(128)", classes),
    }
    for table, (schema, rows) in definitions.items():
        sql.execute(f"IF OBJECT_ID('dbo.{table}', 'U') IS NULL CREATE TABLE dbo.{table} ({schema})")
        sql.execute(f"DELETE FROM dbo.{table}")
        if rows:
            args = ",".join("?" for _ in rows[0])
            sql.executemany(f"INSERT INTO dbo.{table} VALUES ({args})", rows)

    sql.execute("""
        ALTER PROCEDURE dbo.GetSkillList AS
        BEGIN
           SET NOCOUNT ON;
           SELECT L.SkillID, COALESCE(K.Name,L.SkillName) AS SkillName, L.SkillType,
                  COALESCE(K.Icon,L.imgSkill) AS imgSkill,
                  COALESCE(K.Shortcut,L.SkillListShortCut) AS SkillListShortCut,
                  COALESCE(K.Description,L.SkillDesc) AS SkillDesc
             FROM dbo.RC_GetSkillList AS L LEFT JOIN dbo.RC627_SkillText AS K
               ON K.SkillID=L.SkillID AND K.SkillType=L.SkillType;
        END;
    """)
    sql.execute("""
        ALTER PROCEDURE dbo.GetSkillInstanceList @SkillID smallint AS
        BEGIN
           SET NOCOUNT ON;
           SELECT L.SkillID,L.unknow1,L.needSP,L.unknow3,L.unknow4,
                  L.unknow5,L.unknow6,L.unknow7,L.unknow8,
                  COALESCE(R.Description,K.Description,L.SkillListDescription) AS SkillListDescription,
                  L.SkillLevel,
                  COALESCE(R.Prerequisite,K.Prerequisite,L.SkillListPreDesc) AS SkillListPreDesc,
                  L.SkillPrice
             FROM dbo.RC_GetSkillInstanceList AS L
             LEFT JOIN dbo.RC627_SkillInstanceText AS K ON K.SkillID=L.SkillID AND K.SkillLevel=L.SkillLevel
             LEFT JOIN dbo.RC627_SkillRankText AS R ON R.SkillID=L.SkillID AND R.SkillRank=L.unknow1
                                                  AND R.SkillLevel=L.SkillLevel
            WHERE L.SkillID=@SkillID;
        END;
    """)
    sql.execute("""
        ALTER PROCEDURE dbo.GetOptionList AS
        BEGIN
           SET NOCOUNT ON;
           SELECT L.PerfOptionGroupIDX, COALESCE(K.FirstText,L.nameun1) AS nameun1,
                  COALESCE(K.SecondText,L.nameun2) AS nameun2
             FROM dbo.RC_GetOptionList AS L LEFT JOIN dbo.RC627_OptionText AS K ON K.OptionID=L.PerfOptionGroupIDX;
        END;
    """)
    sql.execute("""
        ALTER PROCEDURE dbo.GetCarClass AS
        BEGIN
           SET NOCOUNT ON;
           SELECT ClassID, Name FROM dbo.RC627_CarClassText ORDER BY ClassID;
        END;
    """)
    expected = {(skill, kind): (name, icon, shortcut, desc) for skill, kind, name, icon, shortcut, desc in defs}
    skill_rows = [tuple(row) for row in sql.execute("EXEC dbo.GetSkillList")]
    if any((row[1], *row[3:]) != expected[row[0], row[2]] for row in skill_rows if (row[0], row[2]) in expected):
        raise RuntimeError("Archived skill texts do not survive through GetSkillList")
    if not any(row[0] == 201 and row[2] == 8 and "부스터" in row[5] for row in skill_rows):
        raise RuntimeError("The RedRPM description is absent")
    option_result = {row[0]: tuple(row)[1:] for row in sql.execute("EXEC dbo.GetOptionList")}
    if any(option_result[k] != (left, right) for k, left, right in options if k in option_result):
        raise RuntimeError("Archived option texts do not survive through GetOptionList")
    if [tuple(row) for row in sql.execute("EXEC dbo.GetCarClass")] != classes:
        raise RuntimeError("Archived car classes do not survive through GetCarClass")
    return {
        "skill_definitions_matched": sum((row[0], row[2]) in expected for row in skill_rows),
        "skill_instance_texts": len(instances), "conflicting_instance_keys": len(conflicts),
        "skill_texts_matched_by_effect": len(rank_texts),
        "option_definitions_matched": len(option_result.keys() & {row[0] for row in options}),
        "car_classes": len(classes),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != (
            "GameDefinition", 1
        ):
            raise RuntimeError("Expected the restored local definition database")
        try:
            evidence = install(sql)
            if args.apply:
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, **evidence}))


if __name__ == "__main__":
    main()
