"""Exercise the menu and restore SQL on a disposable SQLite database."""
from pathlib import Path
import re
import sqlite3
import unittest


MODULES = Path(__file__).resolve().parents[1] / "src/modules"


def sql(module, prefix, occurrence=0):
    source = (MODULES / f"{module}.inc").read_text(encoding="utf-8")
    statements = re.findall(r'"(' + re.escape(prefix) + r'[^"]*)"', source)
    return statements[occurrence]


class RestoreMenuTests(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.addCleanup(self.db.close)
        self.db.execute("PRAGMA foreign_keys=ON")
        schema = (MODULES / "database.inc").read_text(encoding="utf-8")
        for stmt in re.findall(r'"(CREATE TABLE IF NOT EXISTS [^"]+;)"', schema):
            self.db.execute(stmt)
        self.db.executemany(
            "INSERT INTO matches (id,created_at,map) VALUES (?,?,'start')",
            [(18, 1), (23, 2), (24, 3), (25, 4)])
        self.insert = sql("checkpoints", "INSERT INTO checkpoints(")
        for point in [
            (18, 1, 10, "c5m4_quarter", 4, 1, 1, 100),
            (18, 2, 20, "c5m5_bridge", 5, 2, 2, 0),
            (18, 8, 40, "c5m5_bridge", 5, 2, 2, 13),
            (18, 9, 40, "c5m5_bridge", 5, 2, 2, 26),
            (23, 8, 30, "c7m3_port", 3, 2, 1, -1),
            (24, 8, 30, "c6m3_port", 3, 2, 1, -1),
        ]:
            self.db.execute(self.insert % (*point, 0, 0, 0, 0))

    def test_last_save_order_and_stable_ids(self):
        matches = sql("restore_menu", "SELECT m.id,", 1)
        rows = self.db.execute(matches % (0, 0, "70")).fetchall()
        self.assertEqual([r[:4] for r in rows], [
            (18, "c5m5_bridge", 40, 4),
            (24, "c6m3_port", 30, 1),
            (23, "c7m3_port", 30, 1)])
        self.assertEqual(self.db.execute(matches % (0, 0, "1")).fetchall(), rows[:1])
        deleting = sql("restore_menu", "SELECT m.id,")
        self.assertEqual(self.db.execute(deleting % "70").fetchall()[-1][0], 25)

    def test_chapter_totals_and_newest_first(self):
        chapters = sql("restore_menu", "SELECT map,chapter,COUNT(", 0)
        self.assertEqual(self.db.execute(chapters % (18, 0)).fetchall(),
                         [("c5m4_quarter", 4, 1), ("c5m5_bridge", 5, 3)])
        points = sql("restore_menu", "SELECT seq,created_at,route_percent")
        self.assertEqual([row[:3] for row in self.db.execute(points % (18, "c5m5_bridge", 5, 0)).fetchall()],
                         [(9, 40, 26), (8, 40, 13), (2, 20, 0)])
        self.assertEqual(self.db.execute(points % (18, "c5m5_bridge", 4, 0)).fetchall(), [])

    def test_v9_points_stay_unknown_after_upgrade(self):
        db = sqlite3.connect(":memory:")
        self.addCleanup(db.close)
        schema = sql("database", "CREATE TABLE IF NOT EXISTS checkpoints ")
        db.execute(schema.replace(", route_percent INTEGER NOT NULL DEFAULT -1", ""))
        db.execute("INSERT INTO checkpoints(match_id,seq,created_at,map,chapter,flags,player_count,archive_tier) VALUES (18,7,123,'c5m5_bridge',5,2,1,1)")
        db.execute(sql("database", "ALTER TABLE checkpoints ADD COLUMN route_percent"))
        db.execute(self.insert % (18, 8, 456, "c5m5_bridge", 5, 2, 1, 13, 0, 0, 0, 0))
        self.assertEqual(db.execute(
            "SELECT seq,route_percent FROM checkpoints ORDER BY seq").fetchall(),
            [(7, -1), (8, 13)])

    def test_infected_counts_exclude_supplies_and_other_snapshots(self):
        preview = sql("restore_confirm", "SELECT c.map,c.chapter,")
        self.assertEqual(self.db.execute(preview % (18, 8)).fetchone()[4:], (0, 0, 0, 0))
        entities = ["infected", "infected", "special_1", "special_6",
                    "special_8", "witch", "witch_bride", "special_7"]
        self.db.executemany(
            "INSERT INTO entities(match_id,seq,entity_index,classname,x,y,z,pitch,yaw) VALUES (?,?,?,?,1,2,3,0,0)",
            [(18, 8, i, name) for i, name in enumerate(entities)] +
            [(18, 8, -1, "infected"), (18, 9, 0, "special_8"), (23, 8, 0, "witch")])
        self.assertEqual(self.db.execute(preview % (18, 8)).fetchone(),
                         ("c5m5_bridge", 5, 40, 13, 2, 2, 1, 3))

    def test_roster_and_recheck_after_pruning(self):
        names = sql("restore_confirm", "SELECT name FROM player_states")
        target = sql("restore", "SELECT 1 FROM checkpoints c WHERE")
        self.db.executemany(
            "INSERT INTO player_states(match_id,seq,steamid,name,x,y,z,pitch,yaw,"
            "velx,vely,velz,health,buffer_health,buffer_time,incap_count,revive_count,"
            "alive,cache_only) VALUES(?,?,?,?,0,0,0,0,0,0,0,0,80,0,0,0,0,1,?)",
            [(18, 8, "1", "甲", 0), (18, 8, "2", "乙", 0), (18, 8, "3", "离线", 1),
             (18, 9, "4", "其他点", 0), (23, 8, "5", "其他局", 0),
             (18, 2, "6", "缓存", 1)])
        self.assertEqual(self.db.execute(names % (18, 8)).fetchall(), [("甲",), ("乙",)])
        valid = target % (18, 8, "c5m5_bridge")
        self.assertEqual(self.db.execute(valid).fetchone(), (1,))
        self.assertIsNone(self.db.execute(target % (18, 8, "c5m4_quarter")).fetchone())
        self.assertIsNone(self.db.execute(target % (18, 2, "c5m5_bridge")).fetchone())
        self.db.execute("DELETE FROM checkpoints WHERE match_id=18 AND seq=8")
        self.assertIsNone(self.db.execute(valid).fetchone())
        self.assertEqual(self.db.execute(names % (18, 8)).fetchall(), [])
