bool CreateDatabaseSchema()
{
	static const char queries[][] =
	{
		"PRAGMA foreign_keys=ON;",
		"PRAGMA journal_mode=WAL;",
		"PRAGMA synchronous=FULL;",
		"PRAGMA busy_timeout=5000;",
		"CREATE TABLE IF NOT EXISTS matches (id INTEGER PRIMARY KEY AUTOINCREMENT, created_at INTEGER NOT NULL, map TEXT NOT NULL, campaign TEXT NOT NULL DEFAULT '', chapter INTEGER NOT NULL DEFAULT 0, participants TEXT NOT NULL DEFAULT '', active INTEGER NOT NULL DEFAULT 1, natural_transition INTEGER NOT NULL DEFAULT 0, last_seq INTEGER NOT NULL DEFAULT 0);",
		"CREATE TABLE IF NOT EXISTS rescue_statistics (match_id INTEGER PRIMARY KEY,restarts INTEGER NOT NULL DEFAULT 0,FOREIGN KEY(match_id) REFERENCES matches(id) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS checkpoints (match_id INTEGER NOT NULL, seq INTEGER NOT NULL, created_at INTEGER NOT NULL, map TEXT NOT NULL, chapter INTEGER NOT NULL DEFAULT 0, flags INTEGER NOT NULL DEFAULT 0, player_count INTEGER NOT NULL DEFAULT 0, archive_tier INTEGER NOT NULL DEFAULT 0, route_percent INTEGER NOT NULL DEFAULT -1, special INTEGER NOT NULL DEFAULT 0, mission_duration INTEGER NOT NULL DEFAULT -1, mission_wipes INTEGER NOT NULL DEFAULT -1, PRIMARY KEY (match_id, seq), FOREIGN KEY (match_id) REFERENCES matches(id) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS player_states (match_id INTEGER NOT NULL, seq INTEGER NOT NULL, steamid TEXT NOT NULL, name TEXT NOT NULL, x REAL NOT NULL, y REAL NOT NULL, z REAL NOT NULL, pitch REAL NOT NULL, yaw REAL NOT NULL, velx REAL NOT NULL, vely REAL NOT NULL, velz REAL NOT NULL, health INTEGER NOT NULL, buffer_health REAL NOT NULL, buffer_time REAL NOT NULL, incap_count INTEGER NOT NULL, revive_count INTEGER NOT NULL, alive INTEGER NOT NULL, weapon0 TEXT NOT NULL DEFAULT '', weapon1 TEXT NOT NULL DEFAULT '', weapon2 TEXT NOT NULL DEFAULT '', weapon3 TEXT NOT NULL DEFAULT '', weapon4 TEXT NOT NULL DEFAULT '', clip0 INTEGER NOT NULL DEFAULT 0, clip1 INTEGER NOT NULL DEFAULT 0, clip2 INTEGER NOT NULL DEFAULT 0, clip3 INTEGER NOT NULL DEFAULT 0, clip4 INTEGER NOT NULL DEFAULT 0, reserve0 INTEGER NOT NULL DEFAULT 0, upgrade0 INTEGER NOT NULL DEFAULT 0, upgraded_loaded0 INTEGER NOT NULL DEFAULT 0, game_stats TEXT NOT NULL DEFAULT '', cache_only INTEGER NOT NULL DEFAULT 0,captured_at INTEGER NOT NULL DEFAULT 0,state_map TEXT NOT NULL DEFAULT '',incapacitated INTEGER NOT NULL DEFAULT 0,weapon1_script TEXT NOT NULL DEFAULT '',weapon1_dual INTEGER NOT NULL DEFAULT 0,hanging INTEGER NOT NULL DEFAULT 0,pre_incap_health INTEGER NOT NULL DEFAULT 0,pre_incap_buffer INTEGER NOT NULL DEFAULT 0,pinned_class INTEGER NOT NULL DEFAULT 0,charger_pummel INTEGER NOT NULL DEFAULT 0,pin_x REAL NOT NULL DEFAULT 0,pin_y REAL NOT NULL DEFAULT 0,pin_z REAL NOT NULL DEFAULT 0,boomed_remaining REAL NOT NULL DEFAULT 0,third_strike INTEGER NOT NULL DEFAULT 0,going_to_die INTEGER NOT NULL DEFAULT 0,PRIMARY KEY (match_id, seq, steamid), FOREIGN KEY (match_id, seq) REFERENCES checkpoints(match_id, seq) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS ai_states (match_id INTEGER NOT NULL,seq INTEGER NOT NULL,character INTEGER NOT NULL,bot_ordinal INTEGER NOT NULL,name TEXT NOT NULL,x REAL NOT NULL,y REAL NOT NULL,z REAL NOT NULL,pitch REAL NOT NULL,yaw REAL NOT NULL,velx REAL NOT NULL,vely REAL NOT NULL,velz REAL NOT NULL,health INTEGER NOT NULL,buffer_health REAL NOT NULL,buffer_time REAL NOT NULL,incap_count INTEGER NOT NULL,alive INTEGER NOT NULL,incapacitated INTEGER NOT NULL,weapon0 TEXT NOT NULL DEFAULT '',weapon1 TEXT NOT NULL DEFAULT '',weapon2 TEXT NOT NULL DEFAULT '',weapon3 TEXT NOT NULL DEFAULT '',weapon4 TEXT NOT NULL DEFAULT '',clip0 INTEGER NOT NULL DEFAULT 0,clip1 INTEGER NOT NULL DEFAULT 0,clip2 INTEGER NOT NULL DEFAULT 0,clip3 INTEGER NOT NULL DEFAULT 0,clip4 INTEGER NOT NULL DEFAULT 0,reserve0 INTEGER NOT NULL DEFAULT 0,upgrade0 INTEGER NOT NULL DEFAULT 0,upgraded_loaded0 INTEGER NOT NULL DEFAULT 0,captured_at INTEGER NOT NULL,weapon1_script TEXT NOT NULL DEFAULT '',weapon1_dual INTEGER NOT NULL DEFAULT 0,hanging INTEGER NOT NULL DEFAULT 0,pre_incap_health INTEGER NOT NULL DEFAULT 0,pre_incap_buffer INTEGER NOT NULL DEFAULT 0,boomed_remaining REAL NOT NULL DEFAULT 0,game_stats TEXT NOT NULL DEFAULT '',third_strike INTEGER NOT NULL DEFAULT 0,going_to_die INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(match_id,seq,character,bot_ordinal),FOREIGN KEY(match_id,seq) REFERENCES checkpoints(match_id,seq) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS entities (match_id INTEGER NOT NULL, seq INTEGER NOT NULL, entity_index INTEGER NOT NULL, classname TEXT NOT NULL, x REAL NOT NULL, y REAL NOT NULL, z REAL NOT NULL, pitch REAL NOT NULL, yaw REAL NOT NULL, velx REAL NOT NULL DEFAULT 0, vely REAL NOT NULL DEFAULT 0, velz REAL NOT NULL DEFAULT 0, remaining REAL NOT NULL DEFAULT 0, extra INTEGER NOT NULL DEFAULT 0, PRIMARY KEY (match_id, seq, entity_index), FOREIGN KEY (match_id, seq) REFERENCES checkpoints(match_id, seq) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS world_entity_states (match_id INTEGER NOT NULL,seq INTEGER NOT NULL,hammer_id INTEGER NOT NULL,classname TEXT NOT NULL,x REAL NOT NULL,y REAL NOT NULL,z REAL NOT NULL,pitch REAL NOT NULL,yaw REAL NOT NULL,property_mask INTEGER NOT NULL,p0 INTEGER NOT NULL DEFAULT 0,p1 INTEGER NOT NULL DEFAULT 0,p2 INTEGER NOT NULL DEFAULT 0,p3 INTEGER NOT NULL DEFAULT 0,p4 INTEGER NOT NULL DEFAULT 0,p5 INTEGER NOT NULL DEFAULT 0,p6 INTEGER NOT NULL DEFAULT 0,p7 INTEGER NOT NULL DEFAULT 0,p8 INTEGER NOT NULL DEFAULT 0,p9 INTEGER NOT NULL DEFAULT 0,p10 INTEGER NOT NULL DEFAULT 0,p11 INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(match_id,seq,hammer_id),FOREIGN KEY(match_id,seq) REFERENCES checkpoints(match_id,seq) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS participant_roster (match_id INTEGER NOT NULL, steamid TEXT NOT NULL, name TEXT NOT NULL, PRIMARY KEY(match_id,steamid), FOREIGN KEY(match_id) REFERENCES matches(id) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS player_statistics (match_id INTEGER NOT NULL,steamid TEXT NOT NULL,name TEXT NOT NULL,common_kills INTEGER NOT NULL DEFAULT 0,special_kills INTEGER NOT NULL DEFAULT 0,tank_kills INTEGER NOT NULL DEFAULT 0,witch_kills INTEGER NOT NULL DEFAULT 0,headshots INTEGER NOT NULL DEFAULT 0,damage_done INTEGER NOT NULL DEFAULT 0,damage_taken INTEGER NOT NULL DEFAULT 0,friendly_damage INTEGER NOT NULL DEFAULT 0,infected_damage INTEGER NOT NULL DEFAULT 0,environment_damage INTEGER NOT NULL DEFAULT 0,fire_damage INTEGER NOT NULL DEFAULT 0,fall_damage INTEGER NOT NULL DEFAULT 0,shots INTEGER NOT NULL DEFAULT 0,hits INTEGER NOT NULL DEFAULT 0,medkits_used INTEGER NOT NULL DEFAULT 0,medkits_shared INTEGER NOT NULL DEFAULT 0,pills_used INTEGER NOT NULL DEFAULT 0,adrenaline_used INTEGER NOT NULL DEFAULT 0,defibs_used INTEGER NOT NULL DEFAULT 0,revives INTEGER NOT NULL DEFAULT 0,rescued INTEGER NOT NULL DEFAULT 0,incaps INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(match_id,steamid),FOREIGN KEY(match_id) REFERENCES matches(id) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS checkpoint_statistics (match_id INTEGER NOT NULL,seq INTEGER NOT NULL,steamid TEXT NOT NULL,name TEXT NOT NULL,common_kills INTEGER NOT NULL DEFAULT 0,special_kills INTEGER NOT NULL DEFAULT 0,tank_kills INTEGER NOT NULL DEFAULT 0,witch_kills INTEGER NOT NULL DEFAULT 0,headshots INTEGER NOT NULL DEFAULT 0,damage_done INTEGER NOT NULL DEFAULT 0,damage_taken INTEGER NOT NULL DEFAULT 0,friendly_damage INTEGER NOT NULL DEFAULT 0,infected_damage INTEGER NOT NULL DEFAULT 0,environment_damage INTEGER NOT NULL DEFAULT 0,fire_damage INTEGER NOT NULL DEFAULT 0,fall_damage INTEGER NOT NULL DEFAULT 0,shots INTEGER NOT NULL DEFAULT 0,hits INTEGER NOT NULL DEFAULT 0,medkits_used INTEGER NOT NULL DEFAULT 0,medkits_shared INTEGER NOT NULL DEFAULT 0,pills_used INTEGER NOT NULL DEFAULT 0,adrenaline_used INTEGER NOT NULL DEFAULT 0,defibs_used INTEGER NOT NULL DEFAULT 0,revives INTEGER NOT NULL DEFAULT 0,rescued INTEGER NOT NULL DEFAULT 0,incaps INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(match_id,seq,steamid),FOREIGN KEY(match_id,seq) REFERENCES checkpoints(match_id,seq) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS live_states (match_id INTEGER NOT NULL,steamid TEXT NOT NULL,name TEXT NOT NULL,map TEXT NOT NULL,x REAL NOT NULL,y REAL NOT NULL,z REAL NOT NULL,pitch REAL NOT NULL,yaw REAL NOT NULL,velx REAL NOT NULL,vely REAL NOT NULL,velz REAL NOT NULL,health INTEGER NOT NULL,buffer_health REAL NOT NULL,buffer_time REAL NOT NULL,alive INTEGER NOT NULL,weapon0 TEXT NOT NULL DEFAULT '',weapon1 TEXT NOT NULL DEFAULT '',weapon2 TEXT NOT NULL DEFAULT '',weapon3 TEXT NOT NULL DEFAULT '',weapon4 TEXT NOT NULL DEFAULT '',updated_at INTEGER NOT NULL,clip0 INTEGER NOT NULL DEFAULT 0,clip1 INTEGER NOT NULL DEFAULT 0,clip2 INTEGER NOT NULL DEFAULT 0,clip3 INTEGER NOT NULL DEFAULT 0,clip4 INTEGER NOT NULL DEFAULT 0,reserve0 INTEGER NOT NULL DEFAULT 0,upgrade0 INTEGER NOT NULL DEFAULT 0,upgraded_loaded0 INTEGER NOT NULL DEFAULT 0,incap_count INTEGER NOT NULL DEFAULT 0,incapacitated INTEGER NOT NULL DEFAULT 0,game_stats TEXT NOT NULL DEFAULT '',PRIMARY KEY(match_id,steamid),FOREIGN KEY(match_id) REFERENCES matches(id) ON DELETE CASCADE);",
		"CREATE TABLE IF NOT EXISTS keeper_state (key TEXT PRIMARY KEY, value TEXT NOT NULL DEFAULT '');",
		"CREATE INDEX IF NOT EXISTS idx_checkpoints_match_time ON checkpoints(match_id, created_at DESC);",
		"CREATE INDEX IF NOT EXISTS idx_checkpoints_chapter ON checkpoints(match_id,map,chapter,seq DESC);",
		"CREATE INDEX IF NOT EXISTS idx_player_states_steam ON player_states(steamid, match_id, seq);"
	};

	for (int i = 0; i < sizeof(queries); i++)
	{
		if (!SQL_FastQuery(g_Database, queries[i]))
		{
			LogError("初始化数据库失败，语句 %d：%s", i + 1, queries[i]);
			return false;
		}
	}
	return true;
}

bool MigrateDatabase()
{
	DBResultSet version = SQL_Query(g_Database, "PRAGMA user_version");
	if (version == null || !version.FetchRow())
	{
		delete version;
		return false;
	}
	int previousVersion = version.FetchInt(0);
	delete version;
	if (previousVersion > 18)
	{
		LogError("数据库版本 %d 高于插件支持的版本 18，已停止加载。", previousVersion);
		return false;
	}
	if (!TableHasColumn("matches", "last_seq") && !SQL_FastQuery(g_Database, "ALTER TABLE matches ADD COLUMN last_seq INTEGER NOT NULL DEFAULT 0"))
		return false;
	if (previousVersion < 18 && !SQL_FastQuery(g_Database, "UPDATE matches SET last_seq=MAX(last_seq,COALESCE((SELECT MAX(seq) FROM checkpoints WHERE match_id=matches.id),0))"))
		return false;
	if (!TableHasColumn("checkpoints", "mission_wipes") && !SQL_FastQuery(g_Database, "ALTER TABLE checkpoints ADD COLUMN mission_wipes INTEGER NOT NULL DEFAULT -1"))
		return false;
	if (!TableHasColumn("entities", "match_id"))
	{
		char backupTable[64];
		char query[256];
		bool foundBackupName;
		for (int suffix = 0; suffix < 100; suffix++)
		{
			Format(backupTable, sizeof(backupTable), "entities_legacy_%d", GetTime() + suffix);
			if (!TableExists(backupTable))
			{
				foundBackupName = true;
				break;
			}
		}
		if (!foundBackupName)
		{
			LogError("entities 表缺少 match_id，且找不到可用的旧表备份名。");
			return false;
		}
		Format(query, sizeof(query), "ALTER TABLE entities RENAME TO %s", backupTable);
		if (!SQL_FastQuery(g_Database, query))
		{
			LogError("entities 表缺少 match_id，无法备份旧表：%s", query);
			return false;
		}
		if (!SQL_FastQuery(g_Database, "CREATE TABLE entities (match_id INTEGER NOT NULL, seq INTEGER NOT NULL, entity_index INTEGER NOT NULL, classname TEXT NOT NULL, x REAL NOT NULL, y REAL NOT NULL, z REAL NOT NULL, pitch REAL NOT NULL, yaw REAL NOT NULL, PRIMARY KEY (match_id, seq, entity_index), FOREIGN KEY (match_id, seq) REFERENCES checkpoints(match_id, seq) ON DELETE CASCADE)"))
		{
			LogError("已将旧 entities 表保留为 %s，但创建新表失败。", backupTable);
			return false;
		}
		LogMessage("entities 表缺少 match_id。旧表已保留为 %s，新记录点实体表已重建。", backupTable);
	}

	bool hasEntityIndex;
	DBResultSet columns = SQL_Query(g_Database, "PRAGMA table_info(entities)");
	if (columns == null)
		return false;
	char fieldName[64];
	while (columns.FetchRow())
	{
		columns.FetchString(1, fieldName, sizeof(fieldName));
		if (StrEqual(fieldName, "entity_index", false))
			hasEntityIndex = true;
	}
	columns.Close();
	if (!hasEntityIndex)
	{
		static const char entityMigration[][] =
		{
			"BEGIN IMMEDIATE;",
			"ALTER TABLE entities RENAME TO entities_version1;",
			"CREATE TABLE entities (match_id INTEGER NOT NULL, seq INTEGER NOT NULL, entity_index INTEGER NOT NULL, classname TEXT NOT NULL, x REAL NOT NULL, y REAL NOT NULL, z REAL NOT NULL, pitch REAL NOT NULL, yaw REAL NOT NULL, PRIMARY KEY(match_id,seq,entity_index), FOREIGN KEY(match_id,seq) REFERENCES checkpoints(match_id,seq) ON DELETE CASCADE);",
			"INSERT INTO entities(match_id,seq,entity_index,classname,x,y,z,pitch,yaw) SELECT match_id,seq,rowid,classname,x,y,z,pitch,yaw FROM entities_version1;",
			"DROP TABLE entities_version1;",
			"COMMIT;"
		};
		for (int i = 0; i < sizeof(entityMigration); i++)
		{
			if (!SQL_FastQuery(g_Database, entityMigration[i]))
			{
				LogError("执行 SQLite 实体迁移语句 %d 失败：%s", i + 1, entityMigration[i]);
				SQL_FastQuery(g_Database, "ROLLBACK;");
				return false;
			}
		}
	}

	if (!TableHasColumn("checkpoints", "archive_tier"))
	{
		if (!SQL_FastQuery(g_Database, "ALTER TABLE checkpoints ADD COLUMN archive_tier INTEGER NOT NULL DEFAULT 0"))
		{
			LogError("无法为 checkpoints 添加 archive_tier 列。");
			return false;
		}
	}
	if (!TableHasColumn("checkpoints", "mission_duration") && !SQL_FastQuery(g_Database, "ALTER TABLE checkpoints ADD COLUMN mission_duration INTEGER NOT NULL DEFAULT -1"))
	{
		LogError("无法为 checkpoints 添加 mission_duration 列。");
		return false;
	}
	if (!TableHasColumn("ai_states", "game_stats") && !SQL_FastQuery(g_Database, "ALTER TABLE ai_states ADD COLUMN game_stats TEXT NOT NULL DEFAULT ''"))
	{
		LogError("无法为 ai_states 添加 game_stats 列。");
		return false;
	}
	if (!TableHasColumn("live_states", "incap_count") && !SQL_FastQuery(g_Database, "ALTER TABLE live_states ADD COLUMN incap_count INTEGER NOT NULL DEFAULT 0"))
		return false;
	if (!TableHasColumn("live_states", "incapacitated") && !SQL_FastQuery(g_Database, "ALTER TABLE live_states ADD COLUMN incapacitated INTEGER NOT NULL DEFAULT 0"))
		return false;
	if (!TableHasColumn("player_states", "game_stats") && !SQL_FastQuery(g_Database, "ALTER TABLE player_states ADD COLUMN game_stats TEXT NOT NULL DEFAULT ''"))
		return false;
	if (!TableHasColumn("live_states", "game_stats") && !SQL_FastQuery(g_Database, "ALTER TABLE live_states ADD COLUMN game_stats TEXT NOT NULL DEFAULT ''"))
		return false;
	char statsFlagMigration[512];
	Format(statsFlagMigration, sizeof(statsFlagMigration), "UPDATE checkpoints SET flags=flags|%d WHERE EXISTS (SELECT 1 FROM checkpoint_statistics WHERE checkpoint_statistics.match_id=checkpoints.match_id AND checkpoint_statistics.seq=checkpoints.seq)", SNAPSHOT_FLAG_STATS_COMPLETE);
	if (previousVersion < 16 && !SQL_FastQuery(g_Database, statsFlagMigration))
		return false;
	if (!TableHasColumn("player_states", "cache_only") && !SQL_FastQuery(g_Database, "ALTER TABLE player_states ADD COLUMN cache_only INTEGER NOT NULL DEFAULT 0"))
		return false;
	if (!TableHasColumn("player_states", "captured_at") && !SQL_FastQuery(g_Database, "ALTER TABLE player_states ADD COLUMN captured_at INTEGER NOT NULL DEFAULT 0"))
		return false;
	if (!TableHasColumn("player_states", "state_map") && !SQL_FastQuery(g_Database, "ALTER TABLE player_states ADD COLUMN state_map TEXT NOT NULL DEFAULT ''"))
		return false;
	if (!TableHasColumn("player_states", "incapacitated") && !SQL_FastQuery(g_Database, "ALTER TABLE player_states ADD COLUMN incapacitated INTEGER NOT NULL DEFAULT 0"))
		return false;
	if (!TableHasColumn("checkpoints", "route_percent") && !SQL_FastQuery(g_Database, "ALTER TABLE checkpoints ADD COLUMN route_percent INTEGER NOT NULL DEFAULT -1"))
		return false;
	if (!TableHasColumn("checkpoints", "special") && !SQL_FastQuery(g_Database, "ALTER TABLE checkpoints ADD COLUMN special INTEGER NOT NULL DEFAULT 0"))
		return false;
	if (!EnsureWeaponColumns("player_states") || !EnsureWeaponColumns("ai_states") || !EnsureWeaponColumns("live_states"))
		return false;
	if (!EnsureRestoreStateColumns("player_states", true) || !EnsureRestoreStateColumns("ai_states", false))
		return false;
	if (!EnsureEntityEffectColumns())
		return false;
	char manualTierMigration[256];
	Format(manualTierMigration, sizeof(manualTierMigration), "UPDATE checkpoints SET archive_tier=3 WHERE archive_tier=0 AND (flags & %d)<>0 AND (flags & %d)=0", SNAPSHOT_FLAG_ADMIN, SNAPSHOT_FLAG_SAFE_ROOM);
	if (previousVersion < 16 && !SQL_FastQuery(g_Database, manualTierMigration))
		return false;
	return SQL_FastQuery(g_Database, "PRAGMA user_version=18;");
}

bool EnsureRestoreStateColumns(const char[] table, bool playerTable)
{
	char query[192];
	static const char playerFields[][] = {"hanging INTEGER NOT NULL DEFAULT 0", "pre_incap_health INTEGER NOT NULL DEFAULT 0", "pre_incap_buffer INTEGER NOT NULL DEFAULT 0", "pinned_class INTEGER NOT NULL DEFAULT 0", "charger_pummel INTEGER NOT NULL DEFAULT 0", "pin_x REAL NOT NULL DEFAULT 0", "pin_y REAL NOT NULL DEFAULT 0", "pin_z REAL NOT NULL DEFAULT 0", "boomed_remaining REAL NOT NULL DEFAULT 0", "third_strike INTEGER NOT NULL DEFAULT 0", "going_to_die INTEGER NOT NULL DEFAULT 0"};
	static const char aiFields[][] = {"hanging INTEGER NOT NULL DEFAULT 0", "pre_incap_health INTEGER NOT NULL DEFAULT 0", "pre_incap_buffer INTEGER NOT NULL DEFAULT 0", "boomed_remaining REAL NOT NULL DEFAULT 0", "third_strike INTEGER NOT NULL DEFAULT 0", "going_to_die INTEGER NOT NULL DEFAULT 0"};
	for (int i = 0; i < (playerTable ? sizeof(playerFields) : sizeof(aiFields)); i++)
	{
		char field[96];
		strcopy(field, sizeof(field), playerTable ? playerFields[i] : aiFields[i]);
		int space = FindCharInString(field, ' ');
		if (space <= 0)
			return false;
		field[space] = '\0';
		if (!TableHasColumn(table, field))
		{
			Format(query, sizeof(query), "ALTER TABLE %s ADD COLUMN %s", table, playerTable ? playerFields[i] : aiFields[i]);
			if (!SQL_FastQuery(g_Database, query))
			{
				LogError("无法为 %s 添加状态列 %s。", table, field);
				return false;
			}
		}
	}
	return true;
}

bool EnsureEntityEffectColumns()
{
	static const char fields[][] = {"velx REAL NOT NULL DEFAULT 0", "vely REAL NOT NULL DEFAULT 0", "velz REAL NOT NULL DEFAULT 0", "remaining REAL NOT NULL DEFAULT 0", "extra INTEGER NOT NULL DEFAULT 0"};
	char field[64], query[160];
	for (int i = 0; i < sizeof(fields); i++)
	{
		strcopy(field, sizeof(field), fields[i]);
		int space = FindCharInString(field, ' ');
		field[space] = '\0';
		if (!TableHasColumn("entities", field))
		{
			Format(query, sizeof(query), "ALTER TABLE entities ADD COLUMN %s", fields[i]);
			if (!SQL_FastQuery(g_Database, query))
			{
				LogError("无法为 entities 添加状态列 %s。", field);
				return false;
			}
		}
	}
	return true;
}

bool EnsureWeaponColumns(const char[] table)
{
	char field[32];
	char query[128];
	for (int slot = 0; slot < 5; slot++)
	{
		Format(field, sizeof(field), "clip%d", slot);
		if (!TableHasColumn(table, field))
		{
			Format(query, sizeof(query), "ALTER TABLE %s ADD COLUMN %s INTEGER NOT NULL DEFAULT 0", table, field);
			if (!SQL_FastQuery(g_Database, query))
				return false;
		}
	}
	static const char extraFields[][] = {"reserve0", "upgrade0", "upgraded_loaded0", "weapon1_script", "weapon1_dual"};
	for (int i = 0; i < sizeof(extraFields); i++)
	{
		if (!TableHasColumn(table, extraFields[i]))
		{
			if (StrEqual(extraFields[i], "weapon1_script"))
				Format(query, sizeof(query), "ALTER TABLE %s ADD COLUMN %s TEXT NOT NULL DEFAULT ''", table, extraFields[i]);
			else
				Format(query, sizeof(query), "ALTER TABLE %s ADD COLUMN %s INTEGER NOT NULL DEFAULT 0", table, extraFields[i]);
			if (!SQL_FastQuery(g_Database, query))
				return false;
		}
	}
	return true;
}

bool TableHasColumn(const char[] table, const char[] expected)
{
	char query[128];
	Format(query, sizeof(query), "PRAGMA table_info(%s)", table);
	DBResultSet columns = SQL_Query(g_Database, query);
	if (columns == null)
		return false;
	char name[64];
	bool found;
	while (columns.FetchRow())
	{
		columns.FetchString(1, name, sizeof(name));
		if (StrEqual(name, expected, false))
		{
			found = true;
			break;
		}
	}
	columns.Close();
	return found;
}

bool TableExists(const char[] table)
{
	char query[192];
	Format(query, sizeof(query), "SELECT 1 FROM sqlite_master WHERE type='table' AND name='%s' LIMIT 1", table);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
		return false;
	bool exists = result.FetchRow();
	result.Close();
	return exists;
}

void ResumeOrCreateMatch()
{
	if (!g_DatabaseReady || !g_CvarEnabled.BoolValue)
		return;
	if (!IsSupportedGameMode())
	{
		if (!g_ModeWarningIssued)
		{
			LogMessage("当前游戏模式不在支持范围内。首版仅记录 coop 与 realism。当前地图不会创建存档。");
			g_ModeWarningIssued = true;
		}
		return;
	}
	DBResultSet pending = SQL_Query(g_Database, "SELECT value FROM keeper_state WHERE key='pending_restore'");
	if (pending != null)
	{
		char pendingValue[24];
		bool hasPending;
		if (pending.FetchRow())
		{
			pending.FetchString(0, pendingValue, sizeof(pendingValue));
			hasPending = StringToInt(pendingValue) > 0;
		}
		pending.Close();
		if (hasPending)
			return;
	}

	char escapedMap[128];
	SQL_EscapeString(g_Database, g_CurrentMap, escapedMap, sizeof(escapedMap));
	char query[512];
	Format(query, sizeof(query), "SELECT id, map, natural_transition FROM matches WHERE active=1 ORDER BY id DESC LIMIT 1");
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		LogError("读取当前对局失败：%s", query);
		return;
	}

	if (result.FetchRow())
	{
		int existingId = result.FetchInt(0);
		char existingMap[64];
		result.FetchString(1, existingMap, sizeof(existingMap));
		bool naturalTransition = result.FetchInt(2) != 0;

		if (StrEqual(existingMap, g_CurrentMap, false) || naturalTransition)
		{
			g_CurrentMatchId = existingId;
			LoadMissionDurationOverride();

			char update[512];
			Format(update, sizeof(update), "UPDATE matches SET map='%s', chapter=%d, natural_transition=0 WHERE id=%d", escapedMap, GetCurrentChapterSafe(), g_CurrentMatchId);
			SQL_FastQuery(g_Database, update);
			result.Close();
			return;
		}

		char closeQuery[256];
		Format(closeQuery, sizeof(closeQuery), "UPDATE matches SET active=0 WHERE id=%d", existingId);
		SQL_FastQuery(g_Database, closeQuery);
	}
	result.Close();
	// If this map starts a new tracked campaign, discard any display-time
	// override left by a previously closed campaign.
	ClearMissionDurationOverride();

	int humans = CountHumanPlayers();
	if (humans < g_CvarMinPlayers.IntValue)
		return;

	char campaign[64];
	GetCampaignFromMap(g_CurrentMap, campaign, sizeof(campaign));
	char escapedCampaign[128];
	char participants[512];
	char escapedParticipants[1024];
	SQL_EscapeString(g_Database, campaign, escapedCampaign, sizeof(escapedCampaign));
	BuildParticipantList(participants, sizeof(participants));
	SQL_EscapeString(g_Database, participants, escapedParticipants, sizeof(escapedParticipants));
	Format(query, sizeof(query), "INSERT INTO matches(created_at,map,campaign,chapter,participants,active) VALUES(%d,'%s','%s',%d,'%s',1)", GetTime(), escapedMap, escapedCampaign, GetCurrentChapterSafe(), escapedParticipants);
	if (!SQL_FastQuery(g_Database, query))
	{
		LogError("创建对局失败：%s", query);
		return;
	}
	g_CurrentMatchId = SQL_GetInsertId(g_Database);

	TrimMatchHistory();
}

void TrimMatchHistory()
{
	char query[512], capacity[16];
	ReadCapacity(g_CvarMatchLimit, capacity, sizeof(capacity));
	static const char childTables[][] = {"entities", "world_entity_states", "player_states", "ai_states", "checkpoint_statistics", "checkpoints", "live_states", "player_statistics", "participant_roster"};
	for (int i = 0; i < sizeof(childTables); i++)
	{
		Format(query, sizeof(query), "DELETE FROM %s WHERE match_id NOT IN (SELECT id FROM matches ORDER BY id DESC LIMIT %s)", childTables[i], capacity);
		if (!SQL_FastQuery(g_Database, query))
		{
			LogError("清理旧对局子表失败：%s", query);
			return;
		}
	}
	Format(query, sizeof(query), "DELETE FROM matches WHERE id NOT IN (SELECT id FROM matches ORDER BY id DESC LIMIT %s)", capacity);
	if (!SQL_FastQuery(g_Database, query))
		LogError("清理旧对局失败：%s", query);
}

bool IsSupportedGameMode()
{
	if (g_CvarGameMode == null)
		return false;
	char mode[32];
	g_CvarGameMode.GetString(mode, sizeof(mode));
	return StrEqual(mode, "coop", false) || StrEqual(mode, "realism", false);
}

void CloseActiveMatch()
{
	if (g_CurrentMatchId <= 0)
		return;
	char query[256];
	Format(query, sizeof(query), "UPDATE matches SET active=0, natural_transition=0 WHERE id=%d", g_CurrentMatchId);
	SQL_FastQuery(g_Database, query);
	g_CurrentMatchId = 0;
	ClearMissionDurationOverride();
}

public void Event_EnteredCheckpoint(Event event, const char[] name, bool dontBroadcast)
{
	if (!g_DatabaseReady || !g_CvarEnabled.BoolValue || !g_CvarPointSafeRoom.BoolValue)
		return;
	EnsureCurrentMatch();
	if (g_CvarPointSafeRoom.BoolValue && HasEnoughPlayers())
		CreateRecordPoint(SNAPSHOT_FLAG_SAFE_ROOM);
}

public void Event_LeftSafeArea(Event event, const char[] name, bool dontBroadcast)
{
	if (g_CurrentMatchId <= 0)
		EnsureCurrentMatch();
}

public void Event_MapTransition(Event event, const char[] name, bool dontBroadcast)
{
	if (g_CurrentMatchId <= 0 || !g_DatabaseReady)
		return;
	// Capture the live human state at the chapter boundary. The normal cache
	// timer may have run seconds before the automatic bot takeover.
	int captured;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client) || g_ReconnectPending[client] || !CapturePlayerState(client, 0))
			continue;
		RememberPlayer(g_CurrentMatchId, g_SavedPlayers[0]);
		captured++;
	}
	if (captured > 0)
		DebugMessage("自然切章前已更新 %d 名真人的个人内存快照。", captured);
	SealCampaignRound();
	g_CarryReconnectCache = true;
	g_NaturalTransition = true;
	g_SuppressReconnectRestore = true;
	g_ChapterTransitionRestoreBlock = true;
	g_ChapterTransitionMapReady = false;
	char query[256];
	Format(query, sizeof(query), "UPDATE matches SET natural_transition=1 WHERE id=%d", g_CurrentMatchId);
	SQL_FastQuery(g_Database, query);
}
