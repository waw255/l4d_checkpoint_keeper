// Cache entries are scoped to one map and one match. A team restore
// invalidates entries for the abandoned timeline, even on the same map.
void ResetReconnectCache()
{
	delete g_ReconnectCache;
	g_ReconnectCache = new StringMap();
	g_LastCacheWrite = 0;
}

void RememberPlayer(int matchId, const SavedPlayer player)
{
	char key[64];
	Format(key, sizeof(key), "%d:%s", matchId, player.steamid);
	if (!g_ReconnectCache.ContainsKey(key) && g_ReconnectCache.Size >= MAX_RECONNECT_CACHE_ENTRIES)
	{
		StringMapSnapshot keys = g_ReconnectCache.Snapshot();
		char candidate[64], oldestKey[64];
		int oldestAt;
		bool foundOldest;
		for (int i = 0; i < keys.Length; i++)
		{
			keys.GetKey(i, candidate, sizeof(candidate));
			SavedPlayer cached;
			if (!g_ReconnectCache.GetArray(candidate, cached, sizeof(cached)))
				continue;
			if (!foundOldest || cached.capturedAt < oldestAt)
			{
				oldestAt = cached.capturedAt;
				foundOldest = true;
				strcopy(oldestKey, sizeof(oldestKey), candidate);
			}
		}
		delete keys;
		if (oldestKey[0] != '\0')
			g_ReconnectCache.Remove(oldestKey);
	}
	g_ReconnectCache.SetArray(key, player, sizeof(player));
}

bool TryRestoreCachedPlayer(int client, int matchId, const char[] steamid)
{
	char key[64];
	Format(key, sizeof(key), "%d:%s", matchId, steamid);
	SavedPlayer player;
	if (!g_ReconnectCache.GetArray(key, player, sizeof(player)))
		return false;
	if (!CanApplyReconnectSnapshot(player))
	{
		DebugMessage("跳过重连玩家 %N 的上一章节内存快照，跨章节恢复已关闭。", client);
		return false;
	}
	return ApplyReconnectPlayer(client, player);
}

public Action Timer_LiveCache(Handle timer)
{
	if (!g_DatabaseReady || !g_CvarEnabled.BoolValue || g_RestoreInProgress || g_RescuePending)
		return Plugin_Continue;
	EnsureCurrentMatch();
	if (g_CurrentMatchId <= 0 || !HasEnoughPlayers())
		return Plugin_Continue;
	char mode[16];
	g_CvarWriteMode.GetString(mode, sizeof(mode));
	int interval = StrEqual(mode, "batch", false) ? g_CvarBatchWriteSeconds.IntValue : g_CvarLiveCacheSeconds.IntValue;
	if (GetTime() - g_LastCacheWrite < interval)
		return Plugin_Continue;
	g_LastCacheWrite = GetTime();
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsHumanClient(client) && !g_ReconnectPending[client] && CapturePlayerState(client, 0))
			RememberPlayer(g_CurrentMatchId, g_SavedPlayers[0]);
	}
	return Plugin_Continue;
}

bool CacheDisconnectState(int client)
{
	if (!IsHumanClient(client) || !g_CvarEnabled.BoolValue || g_CurrentMatchId <= 0 || g_ReconnectPending[client])
		return false;
	if (!CapturePlayerState(client, 0))
		return false;
	RememberPlayer(g_CurrentMatchId, g_SavedPlayers[0]);
	return g_SavedPlayers[0].incapacitated;
}

public Action Timer_RestoreReconnect(Handle timer, any userid)
{
	int client = GetClientOfUserId(userid);
	if (client <= 0 || !g_ReconnectPending[client])
		return Plugin_Stop;
	if (g_RescuePending)
		return Plugin_Continue;
	if (g_RestoreIntroPending)
	{
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	if (g_SuppressReconnectRestore)
	{
		if (g_CarryReconnectCache)
			return Plugin_Continue;
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	if (!IsClientInGame(client))
		return Plugin_Continue;
	if (!g_DatabaseReady || !g_CvarEnabled.BoolValue)
	{
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	// Reconnects commonly enter as spectators and only later take over an AI.
	// Keep the request pending until the human is actually a survivor.
	int team = GetClientTeam(client);
	if (team != 1 && team != 2)
		return Plugin_Continue;
	if (IsFakeClient(client))
		return Plugin_Continue;
	EnsureCurrentMatch();
	if (g_CurrentMatchId <= 0)
	{
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	char steamid[32];
	if (!GetClientAuthId(client, AuthId_SteamID64, steamid, sizeof(steamid), true))
		return Plugin_Continue;
	strcopy(g_StatsSteamId[client], sizeof(g_StatsSteamId[]), steamid);
	char query[512];
	char disconnectKey[96];
	char escapedDisconnectKey[192];
	Format(disconnectKey, sizeof(disconnectKey), "disconnect_%d_%s", g_CurrentMatchId, steamid);
	SQL_EscapeString(g_Database, disconnectKey, escapedDisconnectKey, sizeof(escapedDisconnectKey));
	Format(query, sizeof(query), "SELECT 1 FROM keeper_state WHERE key='%s'", escapedDisconnectKey);
	DBResultSet disconnectState = SQL_Query(g_Database, query);
	bool leftAsDead = disconnectState != null && disconnectState.FetchRow();
	if (disconnectState != null)
		disconnectState.Close();
	if (leftAsDead)
	{
		Format(query, sizeof(query), "DELETE FROM keeper_state WHERE key='%s'", escapedDisconnectKey);
		SQL_FastQuery(g_Database, query);
		g_ReconnectPending[client] = false;
		if (IsPlayerAlive(client))
			ForcePlayerSuicide(client);
		SendKeeperMessage(client, false, "chat.reconnect.death_policy", "{prefix}掉线策略要求你以死亡状态继续本局。");
		return Plugin_Stop;
	}
	if (!g_CvarReconnectRestore.BoolValue)
	{
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	if (TryRestoreCachedPlayer(client, g_CurrentMatchId, steamid))
	{
		g_ReconnectPending[client] = false;
		SendKeeperMessage(client, false, "chat.reconnect.memory_restored", "{prefix}已从内存恢复你在本局的个人状态。");
		return Plugin_Stop;
	}
	// Keep automatic reconnect scoped to live in-memory state while the
	// cross-chapter option is disabled. Never fall back to durable checkpoints.
	if (!g_CvarReconnectCrossChapter.BoolValue)
	{
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	char escaped[64];
	SQL_EscapeString(g_Database, steamid, escaped, sizeof(escaped));
	char escapedMap[128];
	SQL_EscapeString(g_Database, g_CurrentMap, escapedMap, sizeof(escapedMap));
	// This database fallback is only available when cross-chapter restore is
	// enabled. Prefer the current map, then the latest earlier chapter.
	Format(query, sizeof(query), "SELECT p.seq FROM player_states p JOIN checkpoints c USING(match_id,seq) WHERE p.match_id=%d AND p.steamid='%s' ORDER BY CASE WHEN COALESCE(NULLIF(p.state_map,''),c.map)='%s' THEN 0 ELSE 1 END,p.seq DESC LIMIT 1", g_CurrentMatchId, escaped, escapedMap);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
		return Plugin_Continue;
	int sequence;
	if (result.FetchRow())
		sequence = result.FetchInt(0);
	result.Close();
	if (sequence <= 0)
	{
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	if (RestoreSinglePlayer(client, g_CurrentMatchId, sequence))
	{
		g_ReconnectPending[client] = false;
		return Plugin_Stop;
	}
	return Plugin_Continue;
}

bool RestoreSinglePlayer(int client, int matchId, int sequence)
{
	// This function reads durable checkpoint state. Keep the guard here as well
	// as in Timer_RestoreReconnect so no caller can accidentally bypass the
	// setting and replay a formal checkpoint while it is disabled.
	if (!g_CvarReconnectRestore.BoolValue || !g_CvarReconnectCrossChapter.BoolValue)
	{
		DebugMessage("跳过重连玩家 %N 的正式记录点恢复，跨章节记录点恢复已关闭。", client);
		return false;
	}
	char steamid[32];
	GetClientAuthId(client, AuthId_SteamID64, steamid, sizeof(steamid), true);
	char escaped[64];
	SQL_EscapeString(g_Database, steamid, escaped, sizeof(escaped));
	char query[1024];
	if (sequence <= 0)
		return false;
	Format(query, sizeof(query), "SELECT x,y,z,pitch,yaw,velx,vely,velz,health,buffer_health,buffer_time,alive,weapon0,weapon1,weapon2,weapon3,weapon4,COALESCE(NULLIF(p.state_map,''),c.map),COALESCE(NULLIF(p.captured_at,0),c.created_at),p.clip0,p.clip1,p.clip2,p.clip3,p.clip4,p.reserve0,p.upgrade0,p.upgraded_loaded0,p.incap_count,p.incapacitated,p.game_stats,p.weapon1_script,p.weapon1_dual,p.hanging,p.pre_incap_health,p.pre_incap_buffer,p.pinned_class,p.charger_pummel,p.pin_x,p.pin_y,p.pin_z,p.boomed_remaining,p.third_strike,p.going_to_die FROM player_states p JOIN checkpoints c ON c.match_id=p.match_id AND c.seq=p.seq WHERE p.match_id=%d AND p.seq=%d AND p.steamid='%s'", matchId, sequence, escaped);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null || !result.FetchRow())
	{
		if (result != null)
			result.Close();
		return false;
	}
	bool restored = RestoreSinglePlayerRow(client, result);
	result.Close();
	if (restored && g_CvarReconnectCrossChapter.BoolValue)
		SendKeeperMessage(client, false, "chat.reconnect.checkpoint_restored", "{prefix}已恢复你在最近一个正式记录点的状态。");
	return restored;
}

bool RestoreSinglePlayerRow(int client, DBResultSet result)
{
	SavedPlayer player;
	char snapshotMap[64];
	result.FetchString(17, snapshotMap, sizeof(snapshotMap));
	strcopy(player.map, sizeof(player.map), snapshotMap);
	for (int i = 0; i < 3; i++)
	{
		player.origin[i] = result.FetchFloat(i);
		player.velocity[i] = result.FetchFloat(5 + i);
	}
	player.angles[0] = result.FetchFloat(3);
	player.angles[1] = result.FetchFloat(4);
	player.health = result.FetchInt(8);
	player.bufferHealth = result.FetchFloat(9);
	player.alive = result.FetchInt(11);
	result.FetchString(12, player.weapon0, sizeof(player.weapon0));
	result.FetchString(13, player.weapon1, sizeof(player.weapon1));
	result.FetchString(14, player.weapon2, sizeof(player.weapon2));
	result.FetchString(15, player.weapon3, sizeof(player.weapon3));
	result.FetchString(16, player.weapon4, sizeof(player.weapon4));
	player.capturedAt = result.FetchInt(18);
	for (int slot = 0; slot < 5; slot++)
		player.clips[slot] = result.FetchInt(19 + slot);
	player.reserveAmmo = result.FetchInt(24);
	player.weaponUpgrades = result.FetchInt(25);
	player.upgradedAmmoLoaded = result.FetchInt(26);
	player.incapCount = result.FetchInt(27);
	player.incapacitated = result.FetchInt(28) != 0;
	result.FetchString(29, player.gameStats, sizeof(player.gameStats));
	result.FetchString(30, player.meleeScript, sizeof(player.meleeScript));
	player.dualPistols = result.FetchInt(31);
	player.hanging = result.FetchInt(32) != 0;
	player.preIncapHealth = result.FetchInt(33);
	player.preIncapBuffer = result.FetchInt(34);
	player.pinnedClass = result.FetchInt(35);
	player.chargerPummel = result.FetchInt(36) != 0;
	for (int i = 0; i < 3; i++)
		player.pinnedOrigin[i] = result.FetchFloat(37 + i);
	player.boomedRemaining = result.FetchFloat(40);
	player.thirdStrike = result.FetchInt(41) != 0;
	player.goingToDie = result.FetchInt(42) != 0;
	return ApplyReconnectPlayer(client, player);
}

bool ApplyReconnectPlayer(int client, SavedPlayer player)
{
	if (!IsClientInGame(client) || IsFakeClient(client))
		return false;
	if (!CanApplyReconnectSnapshot(player))
	{
		DebugMessage("跳过重连玩家 %N 的跨章节内存快照，跨章节恢复已关闭。", client);
		return false;
	}
	if (GetClientTeam(client) != 2)
	{
		if (GetClientTeam(client) != 1)
			return false;
		ChangeClientTeam(client, 2);
		if (GetClientTeam(client) != 2)
			return false;
		DebugMessage("重连玩家 %N 没有可接管的 AI，已加入幸存者队伍并尝试复活。", client);
	}
	CancelRestoreSurvivorConditionTimers(client);
	bool sameMap = player.map[0] == '\0' || StrEqual(player.map, g_CurrentMap, false);
	if (player.gameStats[0] == '\0')
		CaptureGameStatistics(client, player.gameStats, sizeof(player.gameStats));
	if (!player.alive)
	{
		DebugMessage("重连玩家 %N 的缓存状态为死亡，执行处死。", client);
		if (sameMap)
			TeleportEntity(client, player.origin, player.angles, NULL_VECTOR);
		if (IsPlayerAlive(client))
			ForcePlayerSuicide(client);
		RestoreGameStatistics(client, player.gameStats);
		return true;
	}
	if (!IsPlayerAlive(client))
		L4D_RespawnPlayer(client);
	if (!IsPlayerAlive(client))
	{
		RestoreGameStatistics(client, player.gameStats);
		DebugMessage("重连玩家 %N 暂未成功复活，保留个人恢复请求等待重试。", client);
		return false;
	}
	SetEntProp(client, Prop_Send, "m_currentReviveCount", player.incapCount);
	g_RestoreHanging[client] = sameMap && player.hanging;
	g_RestorePreIncapHealth[client] = player.preIncapHealth;
	g_RestorePreIncapBuffer[client] = player.preIncapBuffer;
	char reconnectPosition[16];
	g_CvarReconnectPosition.GetString(reconnectPosition, sizeof(reconnectPosition));
	if (!sameMap)
	{
		// Chapter-local coordinates, ledges and attackers are invalid in the
		// next map. Keep the takeover position and carry only personal state.
		// Leave the new chapter’s spawn position, view and velocity untouched.
		player.pinnedClass = 0;
		player.boomedRemaining = 0.0;
	}
	else if (StrEqual(reconnectPosition, "teammate", false))
	{
		GetNearestSurvivorOrigin(client, player.origin);
		TeleportToValidRestorePosition(client, player.origin, player.angles, NULL_VECTOR);
	}
	else
		TeleportToValidRestorePosition(client, player.origin, player.angles, player.velocity);
	RestoreSurvivorCondition(client, player.incapacitated);
	if (!IsPlayerAlive(client))
	{
		RestoreGameStatistics(client, player.gameStats);
		SendKeeperMessage(client, false, "chat.reconnect.already_dead", "{prefix}恢复个人状态时玩家已死亡，本局保留当前死亡状态。");
		return true;
	}
	SetEntProp(client, Prop_Send, "m_currentReviveCount", player.incapCount);
	SetEntityHealth(client, player.health);
	SetEntPropFloat(client, Prop_Send, "m_healthBuffer", player.bufferHealth);
	SetEntPropFloat(client, Prop_Send, "m_healthBufferTime", GetGameTime());
	RestoreExtendedDeathState(client, player.thirdStrike, player.goingToDie);
	RestoreReconnectInventory(client, player);
	RestoreBoomedState(client, player.boomedRemaining);
	if (sameMap && player.pinnedClass > 0)
		RestorePinnedPlayer(client, player.pinnedClass, player.chargerPummel, player.pinnedOrigin);
	RestoreGameStatistics(client, player.gameStats);
	ScheduleRestoreSurvivorCondition(client, player.incapacitated, player.thirdStrike, player.goingToDie, 0.2);
	if (!sameMap)
		DebugMessage("重连玩家 %N 使用上一章节个人状态，保留新章节接管位置。", client);
	return true;
}

bool CanApplyReconnectSnapshot(const SavedPlayer player)
{
	if (!g_CvarReconnectRestore.BoolValue)
		return false;
	if (g_CvarReconnectCrossChapter.BoolValue)
		return true;
	// A missing map tag cannot be proven to belong to this chapter. Treat it
	// as ineligible so older or incomplete cache entries cannot cross maps.
	return player.map[0] != '\0' && StrEqual(player.map, g_CurrentMap, false);
}

void GetNearestSurvivorOrigin(int client, float origin[3])
{
	float clientOrigin[3];
	GetClientAbsOrigin(client, clientOrigin);
	float nearestDistance = 999999999.0;
	for (int teammate = 1; teammate <= MaxClients; teammate++)
	{
		if (teammate == client || !IsClientInGame(teammate) || GetClientTeam(teammate) != 2 || !IsPlayerAlive(teammate))
			continue;
		float teammateOrigin[3];
		GetClientAbsOrigin(teammate, teammateOrigin);
		float distance = GetVectorDistance(clientOrigin, teammateOrigin, true);
		if (distance < nearestDistance)
		{
			nearestDistance = distance;
			for (int axis = 0; axis < 3; axis++)
				origin[axis] = teammateOrigin[axis];
		}
	}
}

void RestoreReconnectInventory(int client, const SavedPlayer player)
{
	for (int slot = 0; slot < 5; slot++)
	{
		int entity = GetPlayerWeaponSlot(client, slot);
		if (entity > MaxClients && IsValidEntity(entity))
		{
			RemovePlayerItem(client, entity);
			RemoveEntity(entity);
		}
	}
	char classname[64];
	for (int slot = 0; slot < 5; slot++)
	{
		GetSavedWeapon(player, slot, classname, sizeof(classname));
		if (classname[0] != '\0' && StrContains(classname, "weapon_", false) == 0)
		{
			char meleeScript[64];
			meleeScript[0] = '\0';
			if (slot == 1)
				strcopy(meleeScript, sizeof(meleeScript), player.meleeScript);
			int weapon = GiveSavedWeapon(client, classname, meleeScript, slot == 1 ? player.dualPistols : 0);
			if (weapon > MaxClients && IsValidEntity(weapon))
				RestoreWeaponState(client, weapon, player.clips[slot], player.reserveAmmo, player.weaponUpgrades, player.upgradedAmmoLoaded, slot == 0);
		}
	}
}
