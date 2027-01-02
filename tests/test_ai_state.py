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
        self.assertIn("地图机关快照实际保存 %d 项，识别候选 %d 项，配置容量 %d 项。", world)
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

    def test_passenger_lift_resets_to_map_start_with_riders(self):
        world = (MODULES / "world_mechanisms.inc").read_text(encoding="utf-8")
        lift = (MODULES / "world_lifts.inc").read_text(encoding="utf-8")
        restore = (MODULES / "restore.inc").read_text(encoding="utf-8")
        links = (MODULES / "world_lift_links.inc").read_text(encoding="utf-8")
        self.assertIn("CaptureLiftDestination(entity, row)", world)
        self.assertIn('entry.Get(i, key, sizeof(key), value, sizeof(value))', links)
        self.assertIn('CollectPassengerLiftGroup(platform, hammerId, g_RestoreLiftExclusions)', lift)
        self.assertIn('link.target == root', links)
        self.assertIn('!g_RestorePointAlive[slot]', lift)
        self.assertIn('FindLiftLanding(platform, start, delta, landing)', lift)
        self.assertIn('ReadWorldVector(platform, "m_vecOrigin", start)', lift)
        self.assertNotIn('TeleportEntity(platform,', lift)
        progress = (MODULES / "world_progress.inc").read_text(encoding="utf-8")
        self.assertIn('g_RestoreInProgress && g_CvarLandingDirection.IntValue == 1', progress)
        self.assertLess(progress.index('FindOccupiedPassengerLifts(result, live)'), progress.index('result.Rewind()'))
        apply = progress.split('void RestoreWorldProgress(', 1)[1]
        self.assertLess(apply.index('g_RestoreLiftExclusions.ContainsKey(key)'), apply.index('RestoreMechanism(entity, kind, row)'))
        self.assertIn("if (!LandLiftPassenger(client, slot))", restore)
        self.assertNotIn("FinishLiftArrivals();", restore)
        self.assertIn("RestoreWorldProgress(matchId, sequence);", restore)
        self.assertIn("WORLD_OUTPUT_FIRED", progress)
        self.assertNotIn("QueueMechanismOutput", progress)
        self.assertNotIn("ReplayPendingMechanismOutputs", progress)
        self.assertNotIn("elevator_door_button1", progress)
        mechanisms = (MODULES / "world_mechanisms.inc").read_text(encoding="utf-8")
        self.assertNotIn("QueueMechanismOutput", mechanisms)
        self.assertNotIn('AcceptEntityInput(entity, "Press"', progress)
        self.assertNotIn("RestoreLinkedAreaPortals", mechanisms)

    def test_occupied_lift_relays_are_excluded_before_any_replay(self):
        progress = (MODULES / "world_progress.inc").read_text(encoding="utf-8")
        apply = progress.split("void RestoreWorldProgress(", 1)[1]
        replay = progress.split("void ReplaySavedLogicRelays(", 1)[1].split("int MechanismPriority(", 1)[0]
        self.assertLess(apply.index("FindOccupiedPassengerLifts(result, live)"),
                        apply.index("ReplaySavedLogicRelays(matchId, sequence, live)"))
        self.assertRegex(apply, r"if \(g_RestoreInProgress && result\.RowCount > 0\)\s+ReplaySavedLogicRelays\(")
        exclusion = replay.index("g_RestoreLiftExclusions.ContainsKey(key)")
        self.assertLess(exclusion, replay.index('AcceptEntityInput(relay, "Trigger")'))
        self.assertLess(exclusion, replay.index("g_RestoreWorldOutputUntil"))
        self.assertIn("ReadMechanismDisabled(relay, currentDisabled)", replay)

    def test_lift_network_heights_are_float_and_never_forced_on_reload(self):
        lift = (MODULES / "world_lifts.inc").read_text(encoding="utf-8")
        registry = (MODULES / "world_registry.inc").read_text(encoding="utf-8")
        for prop in ("m_movementStartZ", "m_destinationFloorPosition"):
            self.assertIn(f'WorldSendPropIs(entity, "{prop}", PropField_Float)', lift)
            self.assertIn(f'GetEntPropFloat(entity, Prop_Send, "{prop}")', lift)
            self.assertNotRegex(lift, rf'(?:WriteWorldInt|SetEntProp\w*)\([^\n]*"{prop}"')
        self.assertIn("FindSendPropInfo(netclass, property, type) != -1 && type == expected", registry)
        self.assertEqual(registry.count("WorldSendPropIs(entity, property, PropField_Integer)"), 2)

    def test_rechecks_do_not_queue_or_replay_map_outputs(self):
        progress = (MODULES / "world_progress.inc").read_text(encoding="utf-8")
        passes = progress.split("void RestoreWorldProgress(", 1)[1]
        self.assertNotIn("g_RestorePendingMechanisms", passes)
        self.assertNotIn("ReplayPendingMechanismOutputs", progress)
        self.assertEqual(progress.count("delete g_RestoreLiftExclusions;"), 1)

    def test_periodic_saves_wait_for_checkpoint_restore(self):
        checkpoints = (MODULES / "checkpoints.inc").read_text(encoding="utf-8")
        timer = checkpoints.split("public Action Timer_PeriodicSnapshot", 1)[1].split("void EnsureCurrentMatch", 1)[0]
        self.assertIn("g_RestoreInProgress", timer)
        self.assertIn("g_RestoreIntroPending", timer)
        self.assertIn("g_RescuePending", timer)
        checks = (MODULES / "snapshot_checks.inc").read_text(encoding="utf-8")
        self.assertIn('"记录点恢复尚未完成，请稍后再保存。"', checks)

    def test_one_shot_outputs_and_logic_relay_chains_are_restored_generically(self):
        lifecycle = (MODULES / "lifecycle.inc").read_text(encoding="utf-8")
        for classname, output in (
            ("trigger_once", "OnTrigger"),
            ("func_breakable", "OnBreak"),
            ("logic_relay", "OnTrigger"),
        ):
            self.assertEqual(lifecycle.count(f'HookEntityOutput("{classname}", "{output}", OnTrackedMechanismOutput);'), 1)
        self.assertIn('HookEntityOutput("func_button", "OnPressed", OnObservedMapOutput);', lifecycle)
        self.assertIn('HookEntityOutput("logic_auto", "OnMapSpawn", OnObservedMapOutput);', lifecycle)
        self.assertIn('HookEntityOutput("logic_timer", "OnTimer", OnObservedMapOutput);', lifecycle)
        self.assertIn('HookEntityOutput("logic_case", "OnCase16", OnObservedMapOutput);', lifecycle)
        self.assertIn('HookEntityOutput("trigger_hurt", "OnHurt", OnObservedMapOutput);', lifecycle)
        registry = (MODULES / "world_registry.inc").read_text(encoding="utf-8")
        self.assertIn("g_FiredMechanismOutputs.SetValue(key, true)", registry)
        self.assertIn("g_FiredMechanismOutputOrder.SetValue", registry)
        self.assertIn("g_WorldPendingOutputUntil", registry)
        self.assertIn("void TrackPendingWorldOutput(float delay)", registry)
        progress = (MODULES / "world_progress.inc").read_text(encoding="utf-8")
        self.assertNotIn('AcceptEntityInput(entity, "StartTouch"', progress)
        self.assertNotIn('AcceptEntityInput(entity, "Break"', progress)
        self.assertIn("ShouldSaveMechanismOutput(kind, row.classname, key)", progress)
        self.assertIn("ReplaySavedLogicRelays(matchId, sequence, live)", progress)
        self.assertIn('AcceptEntityInput(relay, "Trigger")', progress)
        self.assertIn("g_RestoreReplayedOutputs", progress)
        self.assertIn("row.Set(WorldPropDisabled, 1)", progress)
        restore = (MODULES / "restore.inc").read_text(encoding="utf-8")
        self.assertIn("g_RestoreWorldOutputUntil", restore)
        self.assertIn("CreateRestoreReapplyTimer(matchId, sequence, remainingDelay + 0.25)", restore)
        self.assertIn("remainingOutput > 0.15 && outputWaitLeft > 0.0", restore)
        self.assertIn("g_RestoreWorldOutputCapUntil = GetGameTime() + 20.0", restore)

    def test_collision_state_uses_entity_inputs_and_tracks_brush_semantics(self):
        registry = (MODULES / "world_registry.inc").read_text(encoding="utf-8")
        collision = registry.split("void RestoreCollisionState(", 1)[1].split("bool ReadWorldVector", 1)[0]
        self.assertIn('AcceptEntityInput(entity, notSolid ? "DisableCollision" : "EnableCollision")', collision)
        self.assertNotIn("WriteWorldInt", collision)
        self.assertNotIn("SetEntProp", collision)
        self.assertNotIn('"m_nSolidType"', collision)
        self.assertNotIn('"m_CollisionGroup"', collision)
        mechanisms = (MODULES / "world_mechanisms.inc").read_text(encoding="utf-8")
        self.assertIn('StrEqual(classname, "func_brush")', mechanisms)
        self.assertIn('StrEqual(classname, "func_clip_vphysics")', mechanisms)
        self.assertIn('AcceptEntityInput(entity, disabled ? "Disable" : "Enable")', mechanisms)
        restore_code = mechanisms.split("void RestoreMechanism(", 1)[1]
        counter_restore = restore_code.split("if (kind == MechanismCounter", 1)[1].split("if (kind == MechanismBreakable", 1)[0]
        self.assertIn('AcceptEntityInput(entity, "SetValueNoFire")', counter_restore)
        self.assertNotIn('AcceptEntityInput(entity, "SetValue")', counter_restore)
    def test_world_door_state_is_not_tracked_or_restored(self):
        registry = (MODULES / "world_registry.inc").read_text(encoding="utf-8")
        for classname in ("func_door", "func_door_rotating", "prop_door_rotating", "prop_door_rotating_checkpoint"):
            self.assertNotIn(classname, registry)
        self.assertNotIn("MechanismBrushDoor", registry)
        self.assertNotIn("MechanismPropDoor", registry)
        mechanisms = (MODULES / "world_mechanisms.inc").read_text(encoding="utf-8")
        self.assertNotIn("RestoreDoorState", mechanisms)
        self.assertNotIn("m_eDoorState", mechanisms)
        self.assertNotIn("RestoreLinkedAreaPortals", mechanisms)
        restore = (MODULES / "restore.inc").read_text(encoding="utf-8")
        self.assertNotIn("Timer_RestoreDoorSettle", restore)
        self.assertNotIn("AnyRestoreDoorMoving", restore)
        lifecycle = (MODULES / "lifecycle.inc").read_text(encoding="utf-8")
        self.assertNotIn('HookEntityOutput("func_door"', lifecycle)
        self.assertNotIn('HookEntityOutput("prop_door_rotating"', lifecycle)

    def test_mechanism_restore_has_no_map_or_named_assembly_special_case(self):
        for path in MODULES.glob("world_*.inc"):
            source = path.read_text(encoding="utf-8")
            self.assertNotRegex(source, r'(?i)\bc\d+m\d+_\w+')
            self.assertNotRegex(source, r'(?:StrEqual|StrContains)\([^\n]*(?:g_CurrentMap|rootName|childName)')
            self.assertNotIn("GetCurrentMap(", source)
            self.assertNotIn("FindNamedMechanism", source)
        self.assertFalse((MODULES / "world_bridge.inc").exists())
        lifecycle = (MODULES / "lifecycle.inc").read_text(encoding="utf-8")
        bots = (MODULES / "restore_bots.inc").read_text(encoding="utf-8")
        self.assertIn('HookEntityOutput("trigger_once", "OnTrigger", OnTrackedMechanismOutput);', lifecycle)
        self.assertIn("FindBotLanding(bot, origin, landing, platform)", bots)
        self.assertIn("floor == platform || IsLiftAssemblyChild(floor, platform)", bots)


if __name__ == "__main__":
    unittest.main()
