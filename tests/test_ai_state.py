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

    def test_ai_buffer_snapshot_preserves_remaining_health(self):
        capture = (MODULES / "checkpoints.inc").read_text(encoding="utf-8")
        self.assertIn("GetRemainingBufferHealth(bot)", capture)
        self.assertIn("buffer -= elapsed * rate", capture)
        restore = (MODULES / "restore_bots.inc").read_text(encoding="utf-8")
        self.assertIn('SetEntPropFloat(bot, Prop_Send, "m_healthBuffer", row.FetchFloat(2))', restore)
        self.assertNotIn("DecayBufferHealth", restore)
        for module in ("restore.inc", "reconnect.inc"):
            source = (MODULES / module).read_text(encoding="utf-8")
            self.assertIn('SetEntPropFloat(client, Prop_Send, "m_healthBufferTime", GetGameTime())', source)

    def test_currently_dead_ai_are_skipped(self):
        source = (MODULES / "restore_bots.inc").read_text(encoding="utf-8")
        apply_bots = source.split("void BringSurvivorBotsToTeam", 1)[1].split(
            "void RestoreSavedBotStatus", 1)[0]
        self.assertIn("|| !IsPlayerAlive(bot)", apply_bots)
        self.assertIn("ForcePlayerSuicide(bot)", source)

    def test_campaign_init_waits_for_chapter_native(self):
        source = (MODULES / "campaign_totals.inc").read_text(encoding="utf-8")
        reset = source.split("void ResetCampaignTotals()", 1)[1].split(
            "\nvoid InitCampaignTotals()", 1)[0]
        self.assertNotIn("GetCurrentChapterSafe()", reset)
        lifecycle = (MODULES / "lifecycle.inc").read_text(encoding="utf-8")
        config_callback = lifecycle.split("public void OnConfigsExecuted()", 1)[1].split(
            "\npublic void OnGameFrame()", 1)[0]
        self.assertIn("GetCurrentChapterSafe()", config_callback)

    def test_rescue_restart_preserves_campaign_statistics(self):
        lifecycle = (MODULES / "lifecycle.inc").read_text(encoding="utf-8")
        self.assertIn("bool preserveCampaignTotals = g_RescuePending && StrEqual(g_RescueMap, g_CurrentMap, false)", lifecycle)
        self.assertIn("if (!carryReconnectCache && !preserveCampaignTotals)", lifecycle)
        rescue = (MODULES / "rescue.inc").read_text(encoding="utf-8")
        accepted_restart = rescue.split("if (!L4D_RestartScenarioFromVote(g_CurrentMap))", 1)[1]
        self.assertIn("SealCampaignRound();", accepted_restart.split("CreateTimer(60.0", 1)[0])
        campaign = (MODULES / "campaign_totals.inc").read_text(encoding="utf-8")
        self.assertIn("int spawns[MAX_GAME_STAT_ARRAY_LENGTH];", campaign)
        self.assertIn('WriteCounterArray(client, "m_classSpawnCount", totals.spawns);', campaign)
        stats = (MODULES / "game_stats.inc").read_text(encoding="utf-8")
        self.assertIn("if (array == 4 && carried)", stats)

    def test_restore_lock_pauses_simulation_and_lifts_survivors(self):
        protection = (MODULES / "protection.inc").read_text(encoding="utf-8")
        lock = protection.split("if (g_ProtectionMode == ProtectionLock)", 1)[1].split(
            "else", 1)[0]
        self.assertIn("SetRestoreGamePaused(true);", lock)
        self.assertIn("FreezeAllEntities(true);", lock)
        self.assertIn("PauseBoomedTimers();", protection)
        self.assertIn('FindConVar("sv_pausable")', protection)
        self.assertIn('FakeClientCommand(client, "setpause");', protection)
        self.assertNotIn("host_timescale", protection)
        self.assertIn("PauseProtectedProjectileTimers();", protection)
        self.assertIn('EmitSoundToAll("ui/gift_pickup.wav");', protection)
        self.assertIn("TR_TraceHullFilterEx(start, end", protection)
        self.assertIn("raised[2] += 8.0;", protection)
        self.assertIn("TR_TraceHullFilterEx(clearanceStart, raised", protection)
        restore = (MODULES / "restore.inc").read_text(encoding="utf-8")
        self.assertIn("LiftRestoredSurvivors();", restore)
        lifecycle = (MODULES / "lifecycle.inc").read_text(encoding="utf-8")
        lock_input = lifecycle.split("public Action OnPlayerRunCmd", 1)[1].split(
            "public void OnEntityDestroyed", 1)[0]
        self.assertIn("buttons = 0;", lock_input)
        self.assertIn("movement[2] = 0.0;", lock_input)

    def test_native_pause_is_optional_and_off_by_default(self):
        config = (ROOT / "configs/l4d_checkpoint_keeper.cfg").read_text(encoding="utf-8-sig")
        self.assertRegex(config, r'(?m)^lck_restore_native_pause "0"$')
        protection = (MODULES / "protection.inc").read_text(encoding="utf-8")
        self.assertIn("if (g_CvarRestoreNativePause.BoolValue)", protection)
        self.assertIn('FindEntityByClassname(entity, classes[classIndex])', protection)

    def test_world_state_limit_uses_bounded_dynamic_storage(self):
        state = (MODULES / "state.inc").read_text(encoding="utf-8")
        self.assertIn("#define MAX_WORLD_STATE_ENTITIES 1000000", state)
        self.assertIn("ArrayList g_SavedWorldEntities;", state)
        self.assertNotIn("SavedWorldEntity g_SavedWorldEntities[", state)
        world = (MODULES / "world_progress.inc").read_text(encoding="utf-8")
        self.assertIn("g_SavedWorldEntities = new ArrayList(sizeof(SavedWorldEntity));", world)
        registry = (MODULES / "world_registry.inc").read_text(encoding="utf-8")
        self.assertIn("delete g_SavedWorldEntities;", registry)

    def test_team_query_fits_buffer_and_uses_only_online_slots(self):
        source = (MODULES / "restore.inc").read_text(encoding="utf-8")
        loader = source.split("DBResultSet QueryRestorePlayers(", 1)[1].split(
            "void RestorePlayerStates(", 1)[0]
        size = int(re.search(r"char query\[(\d+)\]", loader).group(1))
        template = re.search(r'"(SELECT steamid,x,y,z,[^"]+)"', loader).group(1)
        key = (2147483647, 2147483647)
        statement = template % key
        self.assertLess(len(statement.encode()), size)
        self.db.execute("INSERT INTO matches(id,created_at,map) VALUES(?,1,'chapter')", key[:1])
        self.db.execute("INSERT INTO checkpoints(match_id,seq,created_at,map) "
                        "VALUES(?,?,2,'chapter')", key)
        values = {row[1]: 0 for row in self.db.execute("PRAGMA table_info(player_states)")
                  if row[3] and row[4] is None}
        values.update(match_id=key[0], seq=key[1], x=10, y=20, z=30)
        for cached in (0, 1):
            values.update(steamid=str(cached), cache_only=cached)
            self.db.execute(f"INSERT INTO player_states({','.join(values)}) "
                            f"VALUES({','.join('?' for _ in values)})", tuple(values.values()))
        # A database with extra columns left by the former platform build
        # must yield the same positions and result indexes as a clean one.
        for extra in (False, True):
            if extra:
                self.db.execute("ALTER TABLE player_states ADD COLUMN ground_dx REAL DEFAULT 0")
            rows = self.db.execute(statement).fetchall()
            self.assertEqual([row[:4] for row in rows], [("0", 10, 20, 30)])
            self.assertEqual(len(rows[0]), 43)
        self.assertIn("players == null || players.RowCount == 0", source)

    def test_lift_arrival_uses_world_snapshot_and_final_pass(self):
        world = (MODULES / "world_mechanisms.inc").read_text(encoding="utf-8")
        lift = (MODULES / "world_lifts.inc").read_text(encoding="utf-8")
        restore = (MODULES / "restore.inc").read_text(encoding="utf-8")
        self.assertIn("CaptureLiftDestination(entity, row)", world)
        self.assertIn('"m_destinationFloorPosition"', lift)
        self.assertIn('row.Set(WorldPropLiftTargetZ, view_as<int>(destination))', lift)
        self.assertIn("height = view_as<float>(row.properties[WorldPropLiftTargetZ])", lift)
        self.assertIn("g_RestorePointOrigins[slot][2] = target[2] + delta[2]", lift)
        self.assertIn("LiftSlotForReference(ref) != slot", lift)
        self.assertIn('FireEntityOutput(entity, "OnReachedBottom", entity)', lift)
        self.assertIn('FireEntityOutput(entity, "OnReachedTop", entity)', lift)
        self.assertNotIn("SQL_Query", lift)
        self.assertIn("if (!LandLiftPassenger(client, slot))", restore)
        self.assertRegex(restore, r"token == g_RestoreReapplyToken[^\n]*\n\s*FinishLiftArrivals\(\)")


if __name__ == "__main__":
    unittest.main()
