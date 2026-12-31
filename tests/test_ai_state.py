"""Validate separate AI rows and opt-in restore behavior."""
from pathlib import Path
import re
import sqlite3
import unittest


ROOT = Path(__file__).resolve().parents[1]
MODULES = ROOT / "src/modules"


class AIStateTests(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.addCleanup(self.db.close)
        self.db.execute("PRAGMA foreign_keys=ON")
        source = (MODULES / "database.inc").read_text(encoding="utf-8")
        statements = re.findall(r'"(CREATE TABLE IF NOT EXISTS [^"]+;)"', source)
        for statement in statements:
            self.db.execute(statement)

    def test_ai_states_are_separate_and_cascade_with_checkpoint(self):
        tables = {row[0] for row in self.db.execute(
            "SELECT name FROM sqlite_master WHERE type='table'")}
        self.assertIn("ai_states", tables)
        columns = {row[1] for row in self.db.execute("PRAGMA table_info(ai_states)")}
        self.assertIn("bot_ordinal", columns)
        self.assertIn("character", columns)
        self.assertNotIn("steamid", columns)
        schema = (MODULES / "database.inc").read_text(encoding="utf-8")
        ai_table, = re.findall(r'"(CREATE TABLE IF NOT EXISTS ai_states [^"]+;)"', schema)
        self.assertIn("FOREIGN KEY(match_id,seq)", ai_table)
        checkpoints = re.search(r'"(CREATE TABLE IF NOT EXISTS checkpoints [^"]+;)"', schema).group(1)
        self.db.execute(checkpoints)
        self.db.execute("INSERT INTO matches(id,created_at,map) VALUES(24,1,'c6m3_port')")
        self.db.execute("INSERT INTO checkpoints(match_id,seq,created_at,map) "
                        "VALUES(24,3,10,'c6m3_port')")
        self.db.execute(
            "INSERT INTO ai_states(match_id,seq,character,bot_ordinal,name,x,y,z,"
            "pitch,yaw,velx,vely,velz,health,buffer_health,buffer_time,incap_count,"
            "alive,incapacitated,captured_at) "
            "VALUES(24,3,0,0,'Coach',1,2,3,0,0,0,0,0,42,10,4,2,1,1,11)")
        self.assertEqual(self.db.execute(
            "SELECT health,incapacitated FROM ai_states").fetchone(), (42, 1))
        self.db.execute("DELETE FROM checkpoints WHERE match_id=24 AND seq=3")
        self.assertEqual(self.db.execute("SELECT count(*) FROM ai_states").fetchone()[0], 0)

    def test_option_is_off_by_default_and_separate_from_player_capture(self):
        config = (ROOT / "configs/l4d_checkpoint_keeper.cfg").read_text(encoding="utf-8")
        self.assertRegex(config, r'(?m)^lck_save_ai_state "0"$')
        source = (MODULES / "checkpoints.inc").read_text(encoding="utf-8")
        capture = source.split("void CaptureBotStates()", 1)[1].split(
            "\nint CapturePlayerStates", 1)[0]
        self.assertIn("if (!g_CvarSaveAI.BoolValue)", capture)
        self.assertIn("m_survivorCharacter", capture)
        storage = (MODULES / "player_storage.inc").read_text(encoding="utf-8")
        ai_insert = storage.split("void AddCheckpointBots", 1)[1]
        self.assertIn("INSERT OR REPLACE INTO ai_states", ai_insert)
        self.assertNotIn("INSERT OR REPLACE INTO participant_roster", ai_insert)

    def test_player_takeover_uses_existing_personal_reconnect_lookup(self):
        source = (MODULES / "restore_bots.inc").read_text(encoding="utf-8")
        lifecycle = (MODULES / "lifecycle.inc").read_text(encoding="utf-8")
        self.assertIn('HookEvent("bot_player_replace", Event_BotPlayerReplace', lifecycle)
        self.assertNotIn('HookEvent("player_bot_replace", Event_BotPlayerReplace', lifecycle)
        self.assertRegex(source, r"Event_BotPlayerReplace[\s\S]*?CreateTimer\(0\.2,\s*Timer_RestoreReconnect")
        self.assertRegex(source, r"character=%d AND bot_ordinal=%d")
        reconnect = (MODULES / "reconnect.inc").read_text(encoding="utf-8")
        self.assertIn("TryRestoreCachedPlayer(client, g_CurrentMatchId, steamid)", reconnect)
        self.assertIn("L4D_RespawnPlayer(client)", reconnect)

    def test_currently_dead_ai_are_skipped(self):
        source = (MODULES / "restore_bots.inc").read_text(encoding="utf-8")
        apply_bots = source.split("void BringSurvivorBotsToTeam", 1)[1].split(
            "void RestoreSavedBotStatus", 1)[0]
        self.assertIn("|| !IsPlayerAlive(bot)", apply_bots)
        self.assertIn("ForcePlayerSuicide(bot)", source)


if __name__ == "__main__":
    unittest.main()
