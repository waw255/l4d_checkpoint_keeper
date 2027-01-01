"""Exercise the actual SQL emitted by the SourcePawn archive module in memory."""
from pathlib import Path
import re
import sqlite3
import unittest


MODULES = Path(__file__).resolve().parents[1] / "src/modules"


def statements(function):
    source = (MODULES / "archive.inc").read_text(encoding="utf-8")
    body = source.split("void " + function + "(", 1)[1].split("\n}", 1)[0]
    return re.findall(r'Format\(query, sizeof\(query\), "([^"]+)"', body)


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.addCleanup(self.db.close)
        self.db.execute("PRAGMA foreign_keys=ON")
        source = (MODULES / "database.inc").read_text(encoding="utf-8")
        for stmt in re.findall(r'"(CREATE TABLE IF NOT EXISTS [^"]+;)"', source):
            self.db.execute(stmt)
        self.db.executemany(
            "INSERT INTO matches (id,created_at,map) VALUES (?,1,'c5m5_bridge')",
            [(1,), (2,)])
        self.insert(1, match=2)

    def insert(self, seq, match=1, flags=4, tier=0, special=0):
        self.db.execute(
            "INSERT INTO checkpoints(match_id,seq,created_at,map,flags,archive_tier,special) "
            "VALUES (?,?,1,'c5m5_bridge',?,?,?)", (match, seq, flags, tier, special))
        self.db.execute(
            "INSERT INTO entities(match_id,seq,entity_index,classname,x,y,z,pitch,yaw) VALUES (?,?,0,'infected',1,2,3,0,0)", (match, seq))

    def points(self, match=1, special=0):
        return [row[0] for row in self.db.execute(
            "SELECT seq FROM checkpoints WHERE match_id=? AND special=? ORDER BY seq", (match, special))]

    def test_fifo(self):
        sql, = statements("AddFifoQueries")
        for i in range(1, 410):
            self.insert(i, tier=i % 2)
        self.db.execute(sql % (1, 1, 2147483647))
        self.assertEqual(len(self.points()), 409)
        self.db.execute(sql % (1, 1, 3))
        self.assertEqual(self.points(), [407, 408, 409])
        self.assertEqual(self.points(2), [1])
        self.assertEqual(self.db.execute("SELECT count(*) FROM entities").fetchone()[0], 4)
        self.assertEqual(self.db.execute("PRAGMA foreign_key_check").fetchall(), [])

    def apply_layers(self, capacity=60, group_size=4):
        sql = statements("AddLayeredQueries")
        self.assertEqual(len(sql), 4)
        for statement, args in zip(sql, [(1, 1, 2, 0), (1, group_size, 1), (1,), (1, 1, capacity, group_size)]):
            self.db.execute(statement % args)

    def test_sample_repeats_on_retained_points(self):
        sql, = statements("AddSampleQueries")
        for i in range(1, 117):
            self.insert(i)
            self.db.execute(sql % (1, 60, 4, 1))
            if i == 60:
                self.assertEqual(self.points(), [1, 21, 40, 60])
        self.assertEqual(self.points(), [1, 77, 96, 116])
        self.db.execute(sql % (1, 4, 1, 1))
        self.assertEqual(self.points(), [116])

    def test_layered_with_events(self):
        for i, flags in enumerate([4, 1, 4, 2, 4, 4, 4], 1):
            self.insert(i, flags=flags | 8)
            self.apply_layers(64, 4)
        self.assertEqual(self.points(), [1, 2, 6, 7])
        self.assertEqual(self.db.execute(
            "SELECT seq,archive_tier FROM checkpoints WHERE match_id=1 ORDER BY seq"
        ).fetchall(), [(1, 1), (2, 1), (6, 0), (7, 0)])
        self.assertEqual(self.points(2), [1])

    def test_rollover(self):
        for i in range(1, 249):
            self.insert(i)
            self.apply_layers(64, 4)
            if i == 243:
                self.assertEqual(self.points(), list(range(1, 241, 4)) + [241, 242, 243])
        self.assertEqual(self.points(), list(range(9, 249, 4)))

    def test_group_equals_capacity(self):
        for cap in (1, 2, 4, 60):
            for i in range(1, cap * 2 + 1):
                self.insert(i)
                self.apply_layers(cap, cap)
                self.assertLessEqual(len(self.points()), cap)
            self.assertEqual(self.points(), [cap + 1])
            self.db.execute("DELETE FROM checkpoints WHERE match_id=1")

    def test_change_strategy_mid_match(self):
        for i in range(1, 401):
            self.insert(i)
        self.apply_layers(60, 4)
        self.assertEqual(self.points(), list(range(177, 401, 4)))
        self.assertEqual(self.db.execute("PRAGMA foreign_key_check").fetchall(), [])

    def test_restart_counter_survives_archiving(self):
        source = (MODULES / 'rescue.inc').read_text(encoding='utf-8')
        sql = re.search(r'"(INSERT INTO rescue_statistics[^"]+)"', source).group(1)
        for _ in range(2):
            self.db.execute(sql % 1)
        self.assertEqual(self.db.execute("SELECT * FROM rescue_statistics").fetchall(), [(1, 2)])
        self.db.execute("DELETE FROM matches WHERE id=1")
        self.assertEqual(self.db.execute("SELECT * FROM rescue_statistics").fetchall(), [])

    def test_full_unsigned_capacity_without_large_allocations(self):
        maximum = 4294967295
        for i in range(1, 7):
            self.insert(i)
        self.apply_layers(maximum, maximum)
        sql, = statements("AddSampleQueries")
        self.db.execute(sql % (1, maximum, maximum, 1))
        sql, = statements("AddFifoQueries")
        self.db.execute(sql % (1, 1, maximum))
        self.assertEqual(self.points(), [1, 2, 3, 4, 5, 6])

    def test_special_points_have_separate_fifo_capacity(self):
        source = (MODULES / "archive.inc").read_text(encoding="utf-8")
        body = source.split("void AddArchiveQueries(", 1)[1].split("\n}", 1)[0]
        queries = re.findall(r'Format\(query, sizeof\(query\), "([^"]+)"', body)
        special_query = [q for q in queries if "special=1" in q][-1]
        for i in range(1, 6):
            self.insert(i, special=1)
        self.db.execute(special_query % (1, 1, 3))
        self.assertEqual(self.points(special=1), [3, 4, 5])
        self.assertEqual(self.points(), [])

    def test_manual_points_outside_strategy_still_count_toward_total_limit(self):
        sql, = statements("AddFifoQueries")
        for seq in range(1, 6):
            self.insert(seq, flags=2 if seq in (2, 4, 5) else 4, tier=3 if seq in (2, 4, 5) else 0)
        self.db.execute(sql % (1, 1, 3))
        self.assertEqual(self.points(), [3, 4, 5])

    def test_cached_players_never_add_team_slots(self):
        player_source = (MODULES / "player_storage.inc").read_text(encoding="utf-8")
        insert = re.search(r'"(INSERT INTO player_states[^"]+)"', player_source).group(1)
        team_source = (MODULES / "restore.inc").read_text(encoding="utf-8")
        team = re.search(r'"(SELECT steamid,x,y,z[^"]+)"', team_source).group(1)
        reconnect_source = (MODULES / "reconnect.inc").read_text(encoding="utf-8")
        reconnect = re.search(r'"(SELECT x,y,z[^"]+)"', reconnect_source).group(1)
        self.insert(1)
        for user, offline in [("111", 0), ("222", 1)]:
            self.db.execute(
                "INSERT INTO player_states(match_id,seq,steamid,name,x,y,z,pitch,yaw,velx,vely,velz,health,buffer_health,buffer_time,incap_count,revive_count,alive,weapon0,clip0,reserve0,game_stats,cache_only,captured_at,incapacitated) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                (1, 1, user, "Player", 1, 2, 3, 0, 0, 0, 0, 0, 50, 0, 0, 1, 1, 1, "weapon_smg", 30, 300, "1,2,3", offline, 123, offline))
        rows = self.db.execute(team % (1, 1)).fetchall()
        self.assertEqual([row[0] for row in rows], ["111"])
        row = self.db.execute(reconnect % (1, 1, "222")).fetchone()
        self.assertEqual((row[18], row[19], row[24], row[28], row[29]),
                         (123, 30, 300, 1, "1,2,3"))
        self.assertNotIn("INSERT OR REPLACE INTO live_states", reconnect_source)
        self.assertNotIn("FROM live_states", reconnect_source)
        self.db.execute("DELETE FROM checkpoints WHERE match_id=1")
        self.assertEqual(self.db.execute("SELECT count(*) FROM player_states").fetchone(), (0,))

    def test_infected_categories(self):
        source = (MODULES / "entities.inc").read_text(encoding="utf-8")
        query = re.search(r'"(SELECT MAX\(classname=[^"]+)"', source).group(1) % (1, 1)
        self.insert(1)
        self.assertEqual(self.db.execute(query).fetchone(), (1, 0))
        self.db.execute("UPDATE entities SET classname='witch_bride' WHERE match_id=1")
        self.assertEqual(self.db.execute(query).fetchone(), (0, 1))
        self.db.execute("INSERT INTO entities(match_id,seq,entity_index,classname,x,y,z,pitch,yaw) VALUES(1,1,1,'infected',0,0,0,0,0)")
        self.assertEqual(self.db.execute(query).fetchone(), (1, 1))

    def test_rank_rounding_and_sparse_ids(self):
        sql, = statements("AddSampleQueries")
        for count, keep in [(1, 1), (4, 3), (5, 2), (19, 7), (60, 60), (420, 24)]:
            self.db.execute("DELETE FROM checkpoints WHERE match_id=1")
            ids = [i * 4000000 + 3 for i in range(count)]
            for seq in ids:
                self.insert(seq)
            self.db.execute(sql % (1, count, keep, 1))
            expected = [ids[-1]] if keep == 1 else [
                ids[(2 * i * (count - 1) + keep - 1) // (2 * (keep - 1))]
                for i in range(keep)]
            self.assertEqual(self.points(), expected)
