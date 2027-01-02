bool IsSafeMapName(const char[] map)
{
	int length = strlen(map);
	if (length == 0 || length >= 64)
		return false;
	if (map[0] == '/' || map[length - 1] == '/')
		return false;
	bool previousSlash;
	for (int i = 0; i < length; i++)
	{
		int character = map[i];
		if ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z')
			|| (character >= '0' && character <= '9') || character == '_' || character == '-')
		{
			previousSlash = false;
			continue;
		}
		if (character == '/' && !previousSlash)
		{
			previousSlash = true;
			continue;
		}
		return false;
	}
	return true;
}

void StartRestore(int matchId, const char[] map, int client, int sequence)
{
	if (!g_DatabaseReady || matchId <= 0 || g_RestoreInProgress || g_RescuePending)
		return;
	if (g_RestoreVoteInProgress)
	{
		if (IsHumanClient(client))
			SendKeeperMessage(client, true, "command.restore.vote_busy", "{prefix}当前有投票正在进行，请结束后再强制恢复。");
		return;
	}
	if (!IsSafeMapName(map))
	{
		LogError("拒绝恢复不安全的地图名称。对局=%d，记录点=%d。", matchId, sequence);
		SendKeeperMessage(0, false, "chat.restore.map_invalid", "{prefix}目标地图名称无效，已取消恢复。");
		return;
	}
	// A point can be archived while the vote is running. Check it before
	// closing the current match or scheduling a level change.
	char query[512], escapedMap[128];
	SQL_EscapeString(g_Database, map, escapedMap, sizeof(escapedMap));
	Format(query, sizeof(query), "SELECT 1 FROM checkpoints c WHERE c.match_id=%d AND c.seq=%d AND c.map='%s' AND EXISTS (SELECT 1 FROM player_states p WHERE p.match_id=c.match_id AND p.seq=c.seq AND p.cache_only=0)", matchId, sequence, escapedMap);
	DBResultSet target = SQL_Query(g_Database, query);
	bool available = target != null && target.FetchRow();
	delete target;
	if (!available)
	{
		SendKeeperMessage(0, false, "chat.restore.point_invalid", "{prefix}目标记录点已不可用，恢复已取消，请重新选择。");
		return;
	}
	strcopy(g_RestoreMap, sizeof(g_RestoreMap), map);
	g_RestoreInProgress = true;
	g_RestoreIntroPending = true;
	g_RestoreIntroGateInitialized = false;
	g_RestoreIntroReady = false;
	g_RestoreIntroObserved = false;
	g_RestoreIntroSkipIssued = false;
	g_RestoreIntroSkipAttempts = 0;
	if (g_CurrentMatchId > 0 && HasEnoughPlayers() && g_CurrentMatchId != matchId)
		CreateRecordPoint(SNAPSHOT_FLAG_ADMIN);
	FlushAllStatistics();

	Format(query, sizeof(query), "INSERT OR REPLACE INTO keeper_state(key,value) VALUES('pending_restore','%d:%d')", matchId, sequence);
	if (!SQL_FastQuery(g_Database, query))
	{
		LogError("保存待恢复目标失败：%s", query);
		g_RestoreIntroPending = false;
		g_RestoreInProgress = false;
		return;
	}
	Format(query, sizeof(query), "UPDATE matches SET active=0 WHERE id=%d AND id<>%d", g_CurrentMatchId, matchId);
	SQL_FastQuery(g_Database, query);
	bool sameMap = StrEqual(map, g_CurrentMap, false);
	if (!sameMap)
	{
		SendKeeperMessage(0, false, "chat.restore.switching_map", "{prefix}正在切换到历史地图 {map:%s}。", map);
		g_SuppressReconnectRestore = true;
		g_ChapterTransitionRestoreBlock = true;
		g_CurrentMatchId = 0;
		ServerCommand("changelevel %s", map);
		if (IsHumanClient(client))
			SendKeeperMessage(client, true, "chat.restore.requested", "{prefix}已提交历史恢复请求，地图加载完成后应用记录点。");
		return;
	}
	// Reinitialise the map before a same-chapter restore. This lets the map's
	// own outputs recreate buttons, clips, nav blockers and one-shot logic in
	// a known baseline before the saved transitions are replayed.
	SendKeeperMessage(0, false, "chat.restore.reloading_map", "{prefix}正在重载本章并重新模拟机关状态。");
	g_SuppressReconnectRestore = true;
	g_ChapterTransitionRestoreBlock = true;
	g_CurrentMatchId = 0;
	ServerCommand("changelevel %s", map);
	if (IsHumanClient(client))
		SendKeeperMessage(client, true, "chat.restore.reloaded", "{prefix}已提交历史恢复请求，地图重载完成后应用记录点。");
	return;
}

bool IsRestoreIntroPlaying()
{
	if (GetFeatureStatus(FeatureType_Native, "L4D_IsInIntro") != FeatureStatus_Available)
		return false;
	return L4D_IsInIntro() != 0;
}

bool IsRestoreFirstMap()
{
	if (GetFeatureStatus(FeatureType_Native, "L4D_IsFirstMapInScenario") == FeatureStatus_Available)
		return L4D_IsFirstMapInScenario();
	return IsRestoreIntroPlaying();
}

bool HasRestoreIntroEntities()
{
	if (FindEntityByClassname(-1, "point_viewcontrol_survivor") != -1
		|| FindEntityByClassname(-1, "point_viewcontrol_multiplayer") != -1)
		return true;
	int relay = -1;
	char name[64];
	while ((relay = FindEntityByClassname(relay, "logic_relay")) != -1)
	{
		GetMechanismName(relay, name, sizeof(name));
		if (StrEqual(name, "relay_intro_start", false))
			return true;
	}
	return false;
}

void TrySkipRestoreIntro()
{
	if (!g_RestoreIntroPending || g_RestoreIntroReady || !g_CvarRestoreSkipIntro.BoolValue || g_RestoreIntroSkipIssued)
		return;
	// Do not fire intro inputs before the director actually enters its intro
	// state. On first-map reloads this can begin several frames after entities
	// have spawned, and premature FinishIntro calls can disturb normal setup.
	if (!IsRestoreIntroPlaying() && !g_RestoreIntroObserved)
		return;
	int director = FindEntityByClassname(-1, "info_director");
	if (director == -1)
		return;

	int controls;
	for (int kind = 0; kind < 2; kind++)
	{
		int entity = -1;
		while ((entity = FindEntityByClassname(entity, kind == 0 ? "point_viewcontrol_survivor" : "point_viewcontrol_multiplayer")) != -1)
		{
			controls++;
			// StartMovement restarts the camera animation. Disable the active
			// camera before asking the director to end and release the intro.
			AcceptEntityInput(entity, "Disable");
		}
	}
	// Release through the director even when view controls exist. A player can
	// remain parented to an info_survivor_position after the camera is skipped.
	// CTerrorPlayer::SetPlayerPositionEntity(NULL) teleports to that position
	// entity, so a later map release would otherwise overwrite our saved origin.
	AcceptEntityInput(director, "FinishIntro");
	AcceptEntityInput(director, "ReleaseSurvivorPositions");
	g_RestoreIntroSkipIssued = true;
	DebugMessage("恢复时关闭开场镜头并结束 intro，第 %d 次，镜头实体 %d 个；等待导演释放幸存者位置。", g_RestoreIntroSkipAttempts, controls);
}

public void Event_RestoreIntroStarted(Event event, const char[] name, bool dontBroadcast)
{
	if (!g_RestoreIntroPending)
		return;
	g_RestoreIntroObserved = true;
	g_RestoreIntroReady = false;
	g_RestoreIntroSkipIssued = false;
	DebugMessage("收到实际开场动画开始事件，清除过早释放状态并重新尝试跳过。");
	TrySkipRestoreIntro();
}

public Action Timer_RestoreIntroSkip(Handle timer)
{
	if (!g_RestoreIntroPending || g_RestoreIntroReady)
		return Plugin_Stop;
	g_RestoreIntroSkipAttempts++;
	if (IsRestoreIntroPlaying() && !g_RestoreIntroObserved)
	{
		g_RestoreIntroObserved = true;
		g_RestoreIntroReady = false;
		g_RestoreIntroSkipIssued = false;
		DebugMessage("检测到导演实际进入 intro，开始跳过并等待最终释放。");
	}
	TrySkipRestoreIntro();
	// The normal path is L4D_OnReleaseSurvivorPositions. This fallback covers
	// maps whose intro entities do not call that forward after being skipped.
	bool introPlaying = IsRestoreIntroPlaying();
	bool hasIntroEntities = HasRestoreIntroEntities();
	bool actualIntroObserved = g_RestoreIntroObserved || introPlaying;
	if (g_RestoreIntroSkipAttempts >= 25 && !introPlaying
		&& (!IsRestoreFirstMap() || !hasIntroEntities || actualIntroObserved)
		&& (actualIntroObserved || !hasIntroEntities))
	{
		g_RestoreIntroReady = true;
		DebugMessage("开场动画已结束但没有收到释放位置回调，使用安全回退继续恢复。\x01");
		return Plugin_Stop;
	}
	if (g_RestoreIntroSkipAttempts == 25 && !IsRestoreIntroPlaying() && HasRestoreIntroEntities())
		DebugMessage("检测到开场镜头实体，仍未确认开场结束，继续等待释放位置回调。");
	return Plugin_Continue;
}

public void L4D_OnFinishIntro()
{
	if (!g_RestoreIntroPending)
		return;
	// The map can call FinishIntro during startup before it starts the actual
	// first-map camera sequence. Only gameinstructor_nodraw or IsInIntro marks
	// that sequence as observed.
	DebugMessage("Left 4 DHooks 报告 intro 结束，仍等待确认实际开场已开始并释放位置。");
}

public void L4D_OnForceSurvivorPositions_Pre()
{
	if (!g_RestoreIntroPositionGuardActive)
		return;
	if (g_CurrentMatchId != g_RestoreIntroPositionGuardMatch || GetGameTime() >= g_RestoreIntroPositionGuardUntil)
	{
		g_RestoreIntroPositionGuardActive = false;
		g_RestoreLateForcePending = false;
		return;
	}
	g_RestoreLateForcePending = true;
	DebugMessage("恢复后的地图开场又固定了幸存者位置，将在导演释放后重新应用记录点坐标。");
	CreateTimer(0.1, Timer_CancelLateIntroPositionForce, g_RestoreIntroPositionGuardToken, TIMER_FLAG_NO_MAPCHANGE);
}

public void L4D_OnReleaseSurvivorPositions()
{
	if (g_RestoreIntroPositionGuardActive && g_RestoreLateForcePending
		&& g_CurrentMatchId == g_RestoreIntroPositionGuardMatch
		&& GetGameTime() < g_RestoreIntroPositionGuardUntil)
	{
		g_RestoreLateForcePending = false;
		CreateTimer(0.1, Timer_ReapplyRestoredPositions, g_RestoreIntroPositionGuardToken, TIMER_FLAG_NO_MAPCHANGE);
	}
	if (!g_RestoreIntroPending)
		return;
	if (IsRestoreFirstMap() && HasRestoreIntroEntities()
		&& (!g_RestoreIntroObserved || IsRestoreIntroPlaying()))
	{
		DebugMessage("忽略实际开场开始前或 intro 仍播放时的位置释放回调。");
		return;
	}
	g_RestoreIntroGateInitialized = true;
	g_RestoreIntroReady = true;
	DebugMessage("导演已释放幸存者位置，记录点恢复可以开始。");
}

public Action Timer_ReapplyRestoredPositions(Handle timer, any token)
{
	if (!g_RestoreIntroPositionGuardActive || token != g_RestoreIntroPositionGuardToken
		|| g_CurrentMatchId != g_RestoreIntroPositionGuardMatch
		|| GetGameTime() >= g_RestoreIntroPositionGuardUntil)
		return Plugin_Stop;
	int restored = ReapplyRestoredPlayerPositions();
	DebugMessage("地图开场再次释放幸存者后，记录点位置复核完成，重新安置 %d 名玩家。", restored);
	return Plugin_Stop;
}

public Action Timer_CancelLateIntroPositionForce(Handle timer, any token)
{
	if (!g_RestoreIntroPositionGuardActive || token != g_RestoreIntroPositionGuardToken
		|| !g_RestoreLateForcePending || g_CurrentMatchId != g_RestoreIntroPositionGuardMatch
		|| GetGameTime() >= g_RestoreIntroPositionGuardUntil)
		return Plugin_Stop;
	int director = FindEntityByClassname(-1, "info_director");
	if (director == -1)
	{
		DebugMessage("检测到地图再次固定起始位置，但找不到 info_director，等待地图释放回调。");
		return Plugin_Stop;
	}
	AcceptEntityInput(director, "FinishIntro");
	AcceptEntityInput(director, "ReleaseSurvivorPositions");
	DebugMessage("已再次结束延迟开场并释放起始位置绑定。");
	return Plugin_Stop;
}

public Action Timer_EndRestoreIntroPositionGuard(Handle timer, any token)
{
	if (token != g_RestoreIntroPositionGuardToken)
		return Plugin_Stop;
	g_RestoreIntroPositionGuardActive = false;
	g_RestoreLateForcePending = false;
	g_RestoreIntroPositionGuardMatch = 0;
	return Plugin_Stop;
}

public Action Timer_PendingRestore(Handle timer)
{
	if (!g_DatabaseReady || g_RestoreInProgress)
		return Plugin_Continue;
	char query[128];
	Format(query, sizeof(query), "SELECT value FROM keeper_state WHERE key='pending_restore'");
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
		return Plugin_Continue;
	int matchId;
	int sequence;
	if (result.FetchRow())
	{
		char value[24];
		result.FetchString(0, value, sizeof(value));
		char parts[2][16];
		int partCount = ExplodeString(value, ":", parts, sizeof(parts), sizeof(parts[]));
		matchId = StringToInt(parts[0]);
		if (partCount > 1)
			sequence = StringToInt(parts[1]);
	}
	result.Close();
	if (matchId <= 0)
		return Plugin_Stop;
	if (!g_RestoreIntroGateInitialized)
	{
		g_RestoreIntroGateInitialized = true;
		if (!g_RestoreIntroReady)
			g_RestoreIntroReady = !IsRestoreFirstMap() && !IsRestoreIntroPlaying();
		DebugMessage("恢复开场门控初始化：首章=%d，动画中=%d，已就绪=%d。", IsRestoreFirstMap(), IsRestoreIntroPlaying(), g_RestoreIntroReady);
	}
	if (!g_RestoreIntroReady)
		return Plugin_Continue;
	if (CountHumanPlayers() <= 0)
		return Plugin_Continue;
	g_RestoreInProgress = true;
	ApplyLatestCheckpoint(matchId, sequence);
	return Plugin_Stop;
}

void ApplyLatestCheckpoint(int matchId, int requestedSequence)
{
	if (requestedSequence <= 0)
	{
		LogError("拒绝执行没有明确记录点序号的自动恢复，对局=%d。", matchId);
		ClearPendingRestore();
		g_RestoreIntroPending = false;
		g_RestoreInProgress = false;
		return;
	}
	char query[512];
	Format(query, sizeof(query), "SELECT seq,map,mission_duration,mission_wipes FROM checkpoints WHERE match_id=%d AND seq=%d", matchId, requestedSequence);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null || !result.FetchRow())
	{
		if (result != null)
			result.Close();
		LogError("无法读取对局 %d 的最新记录点。", matchId);
		ClearPendingRestore();
		g_RestoreIntroPending = false;
		g_RestoreInProgress = false;
		return;
	}
	int sequence = result.FetchInt(0);
	char snapshotMap[64];
	result.FetchString(1, snapshotMap, sizeof(snapshotMap));
	int missionDuration = result.FetchInt(2);
	int missionWipes = result.FetchInt(3);
	result.Close();
	if (!IsSafeMapName(snapshotMap))
	{
		LogError("拒绝恢复记录点中的不安全地图名称。对局=%d，记录点=%d。", matchId, sequence);
		ClearPendingRestore();
		g_RestoreIntroPending = false;
		g_RestoreInProgress = false;
		return;
	}
	if (!StrEqual(snapshotMap, g_CurrentMap, false))
	{
		char escaped[128];
		SQL_EscapeString(g_Database, snapshotMap, escaped, sizeof(escaped));
		char matchQuery[256];
		Format(matchQuery, sizeof(matchQuery), "UPDATE matches SET map='%s' WHERE id=%d", escaped, matchId);
		SQL_FastQuery(g_Database, matchQuery);
		strcopy(g_RestoreMap, sizeof(g_RestoreMap), snapshotMap);
		ServerCommand("changelevel %s", snapshotMap);
		return;
	}
	bool guardLateIntroPositions = g_RestoreIntroPending
		&& (g_RestoreIntroObserved || IsRestoreIntroPlaying());

	DBResultSet players = QueryRestorePlayers(matchId, sequence);
	if (players == null || players.RowCount == 0)
	{
		delete players;
		ClearPendingRestore();
		g_RestoreIntroPending = false;
		g_RestoreInProgress = false;
			SendKeeperMessage(0, false, "chat.restore.player_data_failed", "{prefix}记录点 #{sequence:%d} 的玩家数据无法读取，已取消恢复。", sequence);
		return;
	}
	RestorePlayerStates(players);
	delete players;
	if (g_RestorePointCount == 0)
	{
		ClearPendingRestore();
		g_RestoreIntroPending = false;
		g_RestoreInProgress = false;
		SendKeeperMessage(0, false, "chat.restore.no_online_player", "{prefix}当前在线玩家不在记录点中，已取消恢复。");
		return;
	}
	ResetReconnectCache();
	ResetCampaignTotals();
	// Any permitted explicit restore applies the selected team checkpoint.
	// Offline personal snapshots remain stored, while only people saved online
	// can provide team landing positions.
	ResetRestoreMechanismState();
	// Match the original online roster to lifts once, before placing anyone.
	RestoreWorldProgress(matchId, sequence);
	PlaceRestoredPlayers();
	BringSurvivorBotsToTeam(matchId, sequence);
	RestoreCheckpointStatistics(matchId, sequence);
	RestoreEntities(matchId, sequence);
	if (guardLateIntroPositions)
	{
		g_RestoreIntroPositionGuardToken++;
		g_RestoreIntroPositionGuardActive = true;
		g_RestoreLateForcePending = false;
		g_RestoreIntroPositionGuardMatch = matchId;
		g_RestoreIntroPositionGuardUntil = GetGameTime() + 15.0;
		CreateTimer(15.0, Timer_EndRestoreIntroPositionGuard, g_RestoreIntroPositionGuardToken, TIMER_FLAG_NO_MAPCHANGE);
		DebugMessage("开场位置复核已启用 15 秒，用于处理地图延迟执行的起始位置输出。");
	}
	ScheduleRestoreReapply(matchId, sequence);
	SchedulePinnedPlayerRestore(matchId, sequence, 1.2);
	SchedulePinnedPlayerRestore(matchId, sequence, 2.4);
	// The explicit restore has consumed the reload guard. Later genuine
	// reconnects in this chapter may use their personal cached checkpoint.
	g_ChapterTransitionRestoreBlock = false;
	g_ChapterTransitionMapReady = false;
	g_SuppressReconnectRestore = false;
	g_RestoreIntroPending = false;
	g_RestoreIntroReady = true;
	char update[256];
	Format(update, sizeof(update), "UPDATE matches SET active=1,map='%s',natural_transition=0 WHERE id=%d", g_CurrentMap, matchId);
	SQL_FastQuery(g_Database, update);
	Format(update, sizeof(update), "DELETE FROM keeper_state WHERE key='pending_restore'");
	SQL_FastQuery(g_Database, update);
	g_CurrentMatchId = matchId;
	StartMissionDurationOverride(missionDuration, missionWipes);
	g_RestoreInProgress = false;
	LiftRestoredSurvivors();
	StartRestoreProtection();
	SendKeeperMessage(0, false, "chat.restore.success", "{prefix}已恢复对局 #{match_id:%d} 的记录点 #{sequence:%d}。", matchId, sequence);
}

void ScheduleRestoreReapply(int matchId, int sequence)
{
	g_RestoreWorldOutputCapUntil = GetGameTime() + 20.0;
	CreateRestoreReapplyTimer(matchId, sequence, 0.8);
	CreateRestoreReapplyTimer(matchId, sequence, 2.0);
	float remainingDelay = g_WorldPendingOutputUntil - GetGameTime();
	if (g_RestoreWorldOutputUntil > g_WorldPendingOutputUntil)
		remainingDelay = g_RestoreWorldOutputUntil - GetGameTime();
	if (remainingDelay > 1.75)
	{
		if (remainingDelay > 19.5)
			remainingDelay = 19.5;
		CreateRestoreReapplyTimer(matchId, sequence, remainingDelay + 0.25);
		DebugMessage("机关最终状态复核将等待地图输出队列 %.2f 秒后执行。", remainingDelay + 0.25);
	}
}

void CreateRestoreReapplyTimer(int matchId, int sequence, float delay)
{
	// Use a small validated token instead of a DataPack.  CreateDataTimer's
	// ownership wrapper can close or advance a pack while a map change is
	// pending, which used to produce ReadCell out of bounds here.
	int token = ++g_RestoreReapplyToken;
	int slot = token % sizeof(g_RestoreReapplyMatch);
	if (slot < 0)
		slot += sizeof(g_RestoreReapplyMatch);
	g_RestoreReapplyTokens[slot] = token;
	g_RestoreReapplyMatch[slot] = matchId;
	g_RestoreReapplySequence[slot] = sequence;
	CreateTimer(delay, Timer_RestoreReapply, token, TIMER_FLAG_NO_MAPCHANGE);
}

public Action Timer_RestoreReapply(Handle timer, any token)
{
	int slot = token % sizeof(g_RestoreReapplyMatch);
	if (slot < 0)
		slot += sizeof(g_RestoreReapplyMatch);
	int matchId = g_RestoreReapplyMatch[slot];
	int sequence = g_RestoreReapplySequence[slot];
	if (g_RestoreReapplyTokens[slot] != token || matchId <= 0 || sequence <= 0)
	{
		DebugMessage("忽略过期机关复核令牌 %d（对局=%d，记录点=%d）。", token, matchId, sequence);
		return Plugin_Stop;
	}
	if (!g_DatabaseReady || g_CurrentMatchId != matchId || g_RestoreInProgress || g_RescuePending)
		return Plugin_Stop;
	float outputUntil = g_WorldPendingOutputUntil;
	if (g_RestoreWorldOutputUntil > outputUntil)
		outputUntil = g_RestoreWorldOutputUntil;
	float remainingOutput = outputUntil - GetGameTime();
	float outputWaitLeft = g_RestoreWorldOutputCapUntil - GetGameTime();
	if (remainingOutput > 0.15 && outputWaitLeft > 0.0)
	{
		float nextCheck = remainingOutput + 0.25;
		if (nextCheck > outputWaitLeft)
			nextCheck = outputWaitLeft;
		CreateRestoreReapplyTimer(matchId, sequence, nextCheck);
		DebugMessage("机关输出链仍有延迟事件，终态复核延后 %.2f 秒。", nextCheck);
		return Plugin_Stop;
	}
	if (g_CvarRestoreWorldProgress.BoolValue)
	{
		RestoreWorldProgress(matchId, sequence);
		ReplaySavedFinaleProgress();
	}
	RestoreEntities(matchId, sequence, false);
	DebugMessage("记录点 #%d 已完成延迟机关和感染者复核。", sequence);
	return Plugin_Stop;
}
void SchedulePinnedPlayerRestore(int matchId, int sequence, float delay)
{
	int token = ++g_RestorePinToken;
	int slot = token % sizeof(g_RestorePinTokens);
	if (slot < 0)
		slot += sizeof(g_RestorePinTokens);
	g_RestorePinTokens[slot] = token;
	g_RestorePinMatch[slot] = matchId;
	g_RestorePinSequence[slot] = sequence;
	CreateTimer(delay, Timer_RestorePinnedPlayers, token, TIMER_FLAG_NO_MAPCHANGE);
}

public Action Timer_RestorePinnedPlayers(Handle timer, any token)
{
	int slot = token % sizeof(g_RestorePinTokens);
	if (slot < 0)
		slot += sizeof(g_RestorePinTokens);
	int matchId = g_RestorePinMatch[slot];
	int sequence = g_RestorePinSequence[slot];
	if (g_RestorePinTokens[slot] != token || matchId <= 0 || sequence <= 0 || !g_DatabaseReady || g_CurrentMatchId != matchId)
		return Plugin_Stop;
	char query[512];
	Format(query, sizeof(query), "SELECT steamid,pinned_class,charger_pummel,pin_x,pin_y,pin_z FROM player_states WHERE match_id=%d AND seq=%d AND cache_only=0 AND pinned_class>0", matchId, sequence);
	DBResultSet rows = SQL_Query(g_Database, query);
	if (rows == null)
		return Plugin_Stop;
	int restored;
	while (rows.FetchRow())
	{
		char steamid[32];
		rows.FetchString(0, steamid, sizeof(steamid));
		int victim = FindClientBySteamId(steamid);
		if (victim <= 0 || !IsPlayerAlive(victim) || IsClientPinned(victim))
			continue;
		int zombieClass = rows.FetchInt(1);
		bool pummel = rows.FetchInt(2) != 0;
		float origin[3];
		for (int axis = 0; axis < 3; axis++)
			origin[axis] = rows.FetchFloat(axis + 3);
		if (RestorePinnedPlayer(victim, zombieClass, pummel, origin))
		{
			restored++;
			DebugMessage("尝试恢复玩家 %N 的特感控制状态，感染者类别=%d。", victim, zombieClass);
		}
	}
	rows.Close();
	if (restored > 0)
		DebugMessage("本次恢复了 %d 名被特感控制的真人玩家。", restored);
	return Plugin_Stop;
}

bool RestorePinnedPlayer(int victim, int zombieClass, bool pummel, const float origin[3])
{
	if (victim <= 0 || !IsPlayerAlive(victim) || zombieClass <= 0 || IsClientPinned(victim))
		return false;
	int attacker = FindRestorePinnedAttacker(zombieClass, origin);
	if (attacker <= 0)
		return false;
	if (zombieClass == 1 && GetFeatureStatus(FeatureType_Native, "L4D_ForceSmokerVictim") == FeatureStatus_Available)
	{
		L4D_ForceSmokerVictim(victim, attacker);
		return true;
	}
	if (zombieClass == 3 && GetFeatureStatus(FeatureType_Native, "L4D_ForceHunterVictim") == FeatureStatus_Available)
	{
		L4D_ForceHunterVictim(victim, attacker);
		return true;
	}
	if (zombieClass == 5 && GetFeatureStatus(FeatureType_Native, "L4D2_ForceJockeyVictim") == FeatureStatus_Available)
	{
		L4D2_ForceJockeyVictim(victim, attacker);
		return true;
	}
	if (zombieClass == 6)
	{
		if (pummel && GetFeatureStatus(FeatureType_Native, "L4D2_Charger_PummelVictim") == FeatureStatus_Available)
		{
			L4D2_Charger_PummelVictim(victim, attacker);
			return true;
		}
		if (!pummel && GetFeatureStatus(FeatureType_Native, "L4D2_Charger_StartCarryingVictim") == FeatureStatus_Available)
		{
			L4D2_Charger_StartCarryingVictim(victim, attacker);
			return true;
		}
	}
	return false;
}

bool IsClientPinned(int client)
{
	static const char props[][] = {"m_tongueOwner", "m_pounceAttacker", "m_jockeyAttacker", "m_carryAttacker", "m_pummelAttacker"};
	for (int i = 0; i < sizeof(props); i++)
		if (HasEntProp(client, Prop_Send, props[i]) && GetEntPropEnt(client, Prop_Send, props[i]) > 0)
			return true;
	return false;
}

int FindRestorePinnedAttacker(int zombieClass, const float origin[3])
{
	int nearest;
	float distance = 999999999.0;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsClientInGame(client) || GetClientTeam(client) != 3 || !IsPlayerAlive(client) || !HasEntProp(client, Prop_Send, "m_zombieClass") || GetEntProp(client, Prop_Send, "m_zombieClass") != zombieClass)
			continue;
		float position[3];
		GetClientAbsOrigin(client, position);
		float current = GetVectorDistance(origin, position, true);
		if (current < distance)
		{
			distance = current;
			nearest = client;
		}
	}
	return nearest;
}

void RestoreCheckpointStatistics(int matchId, int sequence)
{
	char query[1024];
	Format(query, sizeof(query), "SELECT flags FROM checkpoints WHERE match_id=%d AND seq=%d", matchId, sequence);
	DBResultSet checkpoint = SQL_Query(g_Database, query);
	if (checkpoint == null)
	{
		LogError("无法读取对局 %d 记录点 %d 的统计状态标记。", matchId, sequence);
		return;
	}
	if (!checkpoint.FetchRow() || (checkpoint.FetchInt(0) & SNAPSHOT_FLAG_STATS_COMPLETE) == 0)
	{
		checkpoint.Close();
		LogMessage("对局 %d 记录点 %d 没有完整统计快照，保留当前统计。", matchId, sequence);
		return;
	}
	checkpoint.Close();
	Transaction transaction = SQL_CreateTransaction();
	Format(query, sizeof(query), "DELETE FROM player_statistics WHERE match_id=%d", matchId);
	transaction.AddQuery(query);
	Format(query, sizeof(query), "INSERT INTO player_statistics(match_id,steamid,name,common_kills,special_kills,tank_kills,witch_kills,headshots,damage_done,damage_taken,friendly_damage,infected_damage,environment_damage,fire_damage,fall_damage,shots,hits,medkits_used,medkits_shared,pills_used,adrenaline_used,defibs_used,revives,rescued,incaps) SELECT match_id,steamid,name,common_kills,special_kills,tank_kills,witch_kills,headshots,damage_done,damage_taken,friendly_damage,infected_damage,environment_damage,fire_damage,fall_damage,shots,hits,medkits_used,medkits_shared,pills_used,adrenaline_used,defibs_used,revives,rescued,incaps FROM checkpoint_statistics WHERE match_id=%d AND seq=%d", matchId, sequence);
	transaction.AddQuery(query);
	g_StatsRestoreInFlight = true;
	SQL_ExecuteTransaction(g_Database, transaction, OnRestoreStatisticsSuccess, OnRestoreStatisticsFailure, matchId);
}

public void OnRestoreStatisticsSuccess(Database database, any data, int numQueries, DBResultSet[] results, any[] queryData)
{
	g_StatsRestoreInFlight = false;
	LogMessage("对局 %d 的统计已回退到所选记录点。", data);
}

public void OnRestoreStatisticsFailure(Database database, any data, int numQueries, const char[] error, int failIndex, any[] queryData)
{
	g_StatsRestoreInFlight = false;
	LogError("对局 %d 的统计快照事务失败（查询 %d）：%s", data, failIndex, error);
}

DBResultSet QueryRestorePlayers(int matchId, int sequence)
{
	char query[768];
	Format(query, sizeof(query), "SELECT steamid,x,y,z,pitch,yaw,velx,vely,velz,health,buffer_health,buffer_time,incap_count,revive_count,alive,weapon0,weapon1,weapon2,weapon3,weapon4,clip0,clip1,clip2,clip3,clip4,reserve0,upgrade0,upgraded_loaded0,game_stats,weapon1_script,weapon1_dual,incapacitated,hanging,pre_incap_health,pre_incap_buffer,pinned_class,charger_pummel,boomed_remaining,pin_x,pin_y,pin_z,third_strike,going_to_die FROM player_states WHERE match_id=%d AND seq=%d AND cache_only=0 ORDER BY steamid", matchId, sequence);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		char error[256];
		SQL_GetError(g_Database, error, sizeof(error));
		LogError("读取对局 %d 记录点 %d 的玩家数据失败，%s", matchId, sequence, error);
	}
	return result;
}

void RestorePlayerStates(DBResultSet result)
{
	g_RestorePointCount = 0;
	g_RestoreOldCount = 0;
	g_RestoreConnectedCount = 0;
	for (int client = 1; client <= MaxClients; client++)
	{
		g_RestorePositionUserIds[client] = 0;
		g_RestorePositionTargetSaved[client] = false;
		g_RestoreClientLift[client] = 0;
	}
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client))
			continue;
		g_RestoreConnectedClients[g_RestoreConnectedCount] = client;
		g_RestoreConnectedCount++;
	}

	char steamid[32];
	while (g_RestorePointCount < MAXPLAYERS && result.FetchRow())
	{
		result.FetchString(0, steamid, sizeof(steamid));
		int client = FindClientBySteamId(steamid);
		if (client <= 0)
			continue;
		CancelRestoreSurvivorConditionTimers(client);
		// An explicitly chosen checkpoint takes precedence over live reconnect data.
		g_ReconnectPending[client] = false;
		int targetIndex = g_RestorePointCount++;
		g_RestorePointLift[targetIndex] = 0;
		g_RestorePointAlive[targetIndex] = result.FetchInt(14) != 0;
		for (int i = 0; i < 3; i++)
			g_RestorePointOrigins[targetIndex][i] = result.FetchFloat(i + 1);
		g_RestorePointAngles[targetIndex][0] = result.FetchFloat(4);
		g_RestorePointAngles[targetIndex][1] = result.FetchFloat(5);
		g_RestorePointAngles[targetIndex][2] = 0.0;
		for (int i = 0; i < 3; i++)
			g_RestorePointVelocities[targetIndex][i] = result.FetchFloat(i + 6);

		char gameStats[MAX_GAME_STATS_SERIALIZED];
		result.FetchString(28, gameStats, sizeof(gameStats));
		if (gameStats[0] == '\0')
		{
			CaptureGameStatistics(client, gameStats, sizeof(gameStats));
			DebugMessage("旧记录点未保存游戏结算统计，玩家 %N 暂保留当前游戏统计。", client);
		}
		g_RestoreOldClients[g_RestoreOldCount] = client;
		g_RestoreOldTargetIndices[g_RestoreOldCount++] = targetIndex;
		bool shouldBeAlive = g_RestorePointAlive[targetIndex];
		bool shouldBeIncapacitated = result.FetchInt(31) != 0;
		bool shouldBeHanging = result.FetchInt(32) != 0;
		int savedPreIncapHealth = result.FetchInt(33);
		int savedPreIncapBuffer = result.FetchInt(34);
		float boomedRemaining = result.FetchFloat(37);
		bool thirdStrike = result.FetchInt(41) != 0;
		bool goingToDie = result.FetchInt(42) != 0;
		DebugMessage("恢复玩家 %s（客户端=%d）：目标存活=%d，目标倒地=%d，当前存活=%d，当前血量=%d。", steamid, client, shouldBeAlive, shouldBeIncapacitated, IsPlayerAlive(client), IsPlayerAlive(client) ? GetClientHealth(client) : 0);
		if (shouldBeAlive && !IsPlayerAlive(client))
			L4D_RespawnPlayer(client);
		if (!shouldBeAlive && IsPlayerAlive(client))
		{
			DebugMessage("恢复玩家 %N 为死亡状态，执行处死。", client);
			ForcePlayerSuicide(client);
			RestoreGameStatistics(client, gameStats);
			continue;
		}
		if (!IsPlayerAlive(client))
		{
			RestoreGameStatistics(client, gameStats);
			continue;
		}
		g_RestoreHanging[client] = shouldBeHanging;
		g_RestorePreIncapHealth[client] = savedPreIncapHealth;
		g_RestorePreIncapBuffer[client] = savedPreIncapBuffer;
		RestoreSurvivorCondition(client, shouldBeIncapacitated);
		SetEntProp(client, Prop_Send, "m_currentReviveCount", result.FetchInt(12));
		SetEntityHealth(client, result.FetchInt(9));
		SetEntPropFloat(client, Prop_Send, "m_healthBuffer", result.FetchFloat(10));
		SetEntPropFloat(client, Prop_Send, "m_healthBufferTime", GetGameTime());
		RestoreExtendedDeathState(client, thirdStrike, goingToDie);
		RestoreInventory(client, result);
		RestoreBoomedState(client, boomedRemaining);
		RestoreGameStatistics(client, gameStats);
		ScheduleRestoreSurvivorCondition(client, shouldBeIncapacitated, thirdStrike, goingToDie, 0.2);
		ScheduleRestoreSurvivorCondition(client, shouldBeIncapacitated, thirdStrike, goingToDie, 0.8);
	}
}

void PlaceRestoredPlayers()
{
	if (g_RestorePointCount <= 0)
		return;

	if (g_CvarLandingDirection.IntValue == 2)
	{
		float start[3];
		if (!GetStartingSafeRoomPosition(start))
		{
			SendKeeperMessage(0, false, "chat.restore.start_room_missing", "{prefix}无法确认本章起始安全屋，保留游戏当前位置。");
			return;
		}
		Address area = view_as<Address>(L4D_GetNearestNavArea(start, 180.0, false, false, true, 2));
		for (int i = 0; i < g_RestoreConnectedCount; i++)
		{
			float position[3];
			position = start;
			if (area != Address_Null)
				L4D_FindRandomSpot(area, position);
			TeleportToValidRestorePosition(g_RestoreConnectedClients[i], position, NULL_VECTOR, NULL_VECTOR);
			StoreRestoredPlayerPosition(g_RestoreConnectedClients[i]);
		}
		return;
	}

	int guest;
	for (int i = 0; i < g_RestoreConnectedCount; i++)
	{
		int client = g_RestoreConnectedClients[i];
		int oldIndex = FindRestoreOldIndex(client);
		int slot;
		if (oldIndex >= 0)
			slot = g_RestoreOldTargetIndices[oldIndex];
		else
		{
			slot = g_RestoreOldCount > 0 ? g_RestoreOldTargetIndices[guest % g_RestoreOldCount] : guest % g_RestorePointCount;
			guest++;
		}
		if (!LandLiftPassenger(client, slot))
			TeleportToValidRestorePosition(client, g_RestorePointOrigins[slot], g_RestorePointAngles[slot], oldIndex >= 0 ? g_RestorePointVelocities[slot] : NULL_VECTOR);
		StoreRestoredPlayerPosition(client);
	}
}

void StoreRestoredPlayerPosition(int client)
{
	if (!IsClientInGame(client))
		return;
	g_RestorePositionUserIds[client] = GetClientUserId(client);
	g_RestorePositionTargetSaved[client] = true;
	GetClientAbsOrigin(client, g_RestorePositionTargets[client]);
	GetClientAbsAngles(client, g_RestorePositionTargetAngles[client]);
}

int ReapplyRestoredPlayerPositions()
{
	int restored;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!g_RestorePositionTargetSaved[client] || !IsClientInGame(client)
			|| GetClientUserId(client) != g_RestorePositionUserIds[client] || GetClientTeam(client) != 2)
			continue;
		if (g_RestoreClientLift[client] != 0 && ResolveWorldReference(g_RestoreClientLift[client]) != -1)
		{
			float stopped[3];
			TeleportEntity(client, g_RestorePositionTargets[client], g_RestorePositionTargetAngles[client], stopped);
		}
		else
			TeleportToValidRestorePosition(client, g_RestorePositionTargets[client], g_RestorePositionTargetAngles[client], NULL_VECTOR);
		StoreRestoredPlayerPosition(client);
		restored++;
	}
	return restored;
}

void RestoreExtendedDeathState(int client, bool thirdStrike, bool goingToDie)
{
	if (!IsPlayerAlive(client))
		return;
	if (HasEntProp(client, Prop_Send, "m_bIsOnThirdStrike"))
		SetEntProp(client, Prop_Send, "m_bIsOnThirdStrike", thirdStrike ? 1 : 0);
	if (HasEntProp(client, Prop_Send, "m_isGoingToDie"))
		SetEntProp(client, Prop_Send, "m_isGoingToDie", goingToDie ? 1 : 0);
	DebugMessage("恢复玩家 %N 的黑白与临终标记：黑白=%d，临终=%d。", client, thirdStrike, goingToDie);
}

void RestoreSurvivorCondition(int client, bool incapacitated)
{
	if (!IsPlayerAlive(client))
		return;
	ClearLedgeState(client);
	bool current = L4D_IsPlayerIncapacitated(client);
	if (incapacitated)
	{
		if (!current)
		{
			// L4D_SetPlayerIncappedDamage deals 100 damage.  Calling it while
			// the old low health is still present can kill the survivor instead
			// of incapacitating them, which caused rare restore deaths.
			SetEntityHealth(client, 100);
			if (HasEntProp(client, Prop_Send, "m_healthBuffer"))
				SetEntPropFloat(client, Prop_Send, "m_healthBuffer", 0.0);
			if (HasEntProp(client, Prop_Send, "m_isIncapacitated"))
				SetEntProp(client, Prop_Send, "m_isIncapacitated", 1);
			current = L4D_IsPlayerIncapacitated(client);
		}
		if (!current && IsPlayerAlive(client))
		{
			g_ReconnectRestoreDamage[client] = true;
			L4D_SetPlayerIncappedDamage(client);
			g_ReconnectRestoreDamage[client] = false;
		}
		// Damage based incap is the normal game path. The direct write is the
		// final fallback for maps that intercept the damage event.
		if (IsPlayerAlive(client) && !L4D_IsPlayerIncapacitated(client))
			L4D_SetPlayerIncapped(client, true);
	}
	else if (current)
	{
		L4D_ReviveSurvivor(client);
		if (L4D_IsPlayerIncapacitated(client))
			L4D_SetPlayerIncapped(client, false);
	}
	// The engine can restore the old incapacitated netprop during a teleport
	// or a revive event. Write the requested final state after both paths.
	if (IsPlayerAlive(client) && HasEntProp(client, Prop_Send, "m_isIncapacitated"))
		SetEntProp(client, Prop_Send, "m_isIncapacitated", incapacitated ? 1 : 0);
	if (IsPlayerAlive(client) && g_RestoreHanging[client])
		RestoreHangingState(client, g_RestorePreIncapHealth[client], g_RestorePreIncapBuffer[client]);
	int resultIncap = IsPlayerAlive(client) && L4D_IsPlayerIncapacitated(client) ? 1 : 0;
	DebugMessage("恢复玩家 %N 倒地状态：目标=%d，结果存活=%d，结果倒地=%d。", client, incapacitated, IsPlayerAlive(client), resultIncap);
}

void ClearLedgeState(int client)
{
	static const char props[][] = {"m_isHangingFromLedge", "m_isFallingFromLedge", "m_isGettingUp"};
	for (int i = 0; i < sizeof(props); i++)
	{
		if (HasEntProp(client, Prop_Send, props[i]))
			SetEntProp(client, Prop_Send, props[i], 0);
	}
}

void ScheduleRestoreSurvivorCondition(int client, bool incapacitated, bool thirdStrike, bool goingToDie, float delay)
{
	int token = ++g_RestoreConditionToken;
	int slot = token % sizeof(g_RestoreConditionTokens);
	if (slot < 0)
		slot += sizeof(g_RestoreConditionTokens);
	g_RestoreConditionTokens[slot] = token;
	g_RestoreConditionUserIds[slot] = GetClientUserId(client);
	g_RestoreConditionTargetsIncapacitated[slot] = incapacitated;
	g_RestoreConditionThirdStrike[slot] = thirdStrike;
	g_RestoreConditionGoingToDie[slot] = goingToDie;
	CreateTimer(delay, Timer_RestoreSurvivorCondition, token, TIMER_FLAG_NO_MAPCHANGE);
}

void CancelRestoreSurvivorConditionTimers(int client)
{
	if (client <= 0 || client > MaxClients)
		return;
	int userid = GetClientUserId(client);
	if (userid <= 0)
		return;
	for (int slot = 0; slot < sizeof(g_RestoreConditionTokens); slot++)
		if (g_RestoreConditionUserIds[slot] == userid)
			g_RestoreConditionTokens[slot] = 0;
}

public Action Timer_RestoreSurvivorCondition(Handle timer, any token)
{
	int slot = token % sizeof(g_RestoreConditionTokens);
	if (slot < 0)
		slot += sizeof(g_RestoreConditionTokens);
	if (g_RestoreConditionTokens[slot] != token)
		return Plugin_Stop;
	int client = GetClientOfUserId(g_RestoreConditionUserIds[slot]);
	if (client <= 0 || !IsClientInGame(client) || !IsPlayerAlive(client))
	{
		g_RestoreConditionTokens[slot] = 0;
		return Plugin_Stop;
	}
	RestoreSurvivorCondition(client, g_RestoreConditionTargetsIncapacitated[slot]);
	RestoreExtendedDeathState(client, g_RestoreConditionThirdStrike[slot], g_RestoreConditionGoingToDie[slot]);
	if (!IsPlayerAlive(client))
		g_RestoreHanging[client] = false;
	g_RestoreConditionTokens[slot] = 0;
	return Plugin_Stop;
}

void RestoreHangingState(int client, int preIncapHealth, int preIncapBuffer)
{
	if (!IsPlayerAlive(client))
		return;
	if (!L4D_IsPlayerIncapacitated(client))
	{
		SetEntityHealth(client, 100);
		L4D_SetPlayerIncapped(client, true);
	}
	ClearLedgeState(client);
	if (HasEntProp(client, Prop_Send, "m_isIncapacitated"))
		SetEntProp(client, Prop_Send, "m_isIncapacitated", 1);
	if (HasEntProp(client, Prop_Send, "m_isHangingFromLedge"))
		SetEntProp(client, Prop_Send, "m_isHangingFromLedge", 1);
	if (HasEntProp(client, Prop_Send, "m_isFallingFromLedge"))
		SetEntProp(client, Prop_Send, "m_isFallingFromLedge", 0);
	if (HasEntProp(client, Prop_Send, "m_isGettingUp"))
		SetEntProp(client, Prop_Send, "m_isGettingUp", 0);
	if (preIncapHealth > 0 && GetFeatureStatus(FeatureType_Native, "L4D2Direct_SetPreIncapHealth") == FeatureStatus_Available)
		L4D2Direct_SetPreIncapHealth(client, preIncapHealth);
	if (preIncapBuffer > 0 && GetFeatureStatus(FeatureType_Native, "L4D2Direct_SetPreIncapHealthBuffer") == FeatureStatus_Available)
		L4D2Direct_SetPreIncapHealthBuffer(client, preIncapBuffer);
	DebugMessage("恢复玩家 %N 的挂边标记，落点=%s。", client, L4D_IsPlayerIncapacitated(client) ? "已倒地" : "未能倒地");
}

void RestoreBoomedState(int client, float remaining)
{
	if (!IsPlayerAlive(client))
		return;
	if (HasEntProp(client, Prop_Send, "m_itTimer") && GetFeatureStatus(FeatureType_Native, "L4D_OnITExpired") == FeatureStatus_Available)
	{
		float oldExpiry = GetEntPropFloat(client, Prop_Send, "m_itTimer", 1);
		if (oldExpiry > GetGameTime())
			L4D_OnITExpired(client);
	}
	if (remaining <= 0.0 || GetFeatureStatus(FeatureType_Native, "L4D_CTerrorPlayer_OnVomitedUpon") != FeatureStatus_Available)
		return;
	L4D_CTerrorPlayer_OnVomitedUpon(client, client);
	if (HasEntProp(client, Prop_Send, "m_itTimer"))
		SetEntPropFloat(client, Prop_Send, "m_itTimer", GetGameTime() + remaining, 1);
	DebugMessage("恢复玩家 %N 的 Boomer 染色，剩余约 %.1f 秒。", client, remaining);
}

int FindRestoreOldIndex(int client)
{
	for (int i = 0; i < g_RestoreOldCount; i++)
	{
		if (g_RestoreOldClients[i] == client)
			return i;
	}
	return -1;
}

bool GetStartingSafeRoomPosition(float origin[3])
{
	int door = L4D_GetCheckpointFirst();
	bool haveDoor = door > 0 && IsValidEntity(door);
	float doorOrigin[3];
	if (haveDoor)
		GetEntPropVector(door, Prop_Send, "m_vecOrigin", doorOrigin);
	Address nearestAreaAddress = Address_Null;
	float nearestDistance = 999999999.0;
	ArrayList areas = new ArrayList();
	L4D_GetAllNavAreas(areas);
	for (int i = 0; i < areas.Length; i++)
	{
		Address area = view_as<Address>(areas.Get(i));
		int spawnFlags = L4D_GetNavArea_SpawnAttributes(area);
		if ((spawnFlags & NAV_SPAWN_PLAYER_START) == 0 && (!haveDoor || (spawnFlags & NAV_SPAWN_CHECKPOINT) == 0))
			continue;

		float center[3];
		L4D_GetNavAreaCenter(area, center);
		float distance = haveDoor ? GetVectorDistance(doorOrigin, center, true) : 0.0;
		if (distance < nearestDistance)
		{
			nearestDistance = distance;
			nearestAreaAddress = area;
		}
	}
	delete areas;

	if (nearestAreaAddress != Address_Null && nearestDistance <= 1600.0 * 1600.0)
	{
		L4D_GetNavAreaCenter(nearestAreaAddress, origin);
		return true;
	}

	if (!haveDoor)
		return false;
	Address nearbyArea = view_as<Address>(L4D_GetNearestNavArea(doorOrigin, 1200.0, false, false, true, 2));
	if (nearbyArea == Address_Null)
		return false;
	L4D_GetNavAreaCenter(nearbyArea, origin);
	return true;
}

bool GetValidRestorePosition(const float requested[3], float output[3])
{
	if (FloatAbs(requested[0]) > 100000.0 || FloatAbs(requested[1]) > 100000.0 || FloatAbs(requested[2]) > 100000.0)
		return GetStartingSafeRoomPosition(output);

	Address area = view_as<Address>(L4D_GetNearestNavArea(requested, 180.0, false, false, true, 2));
	if (area == Address_Null)
		return GetStartingSafeRoomPosition(output);

	float center[3];
	L4D_GetNavAreaCenter(area, center);
	if (GetVectorDistance(requested, center, true) <= 4096.0)
	{
		for (int axis = 0; axis < 3; axis++)
			output[axis] = requested[axis];
	}
	else
	{
		for (int axis = 0; axis < 3; axis++)
			output[axis] = center[axis];
	}
	return true;
}

void TeleportToValidRestorePosition(int client, const float requested[3], const float angles[3], const float velocity[3])
{
	float origin[3];
	if (!GetValidRestorePosition(requested, origin))
	{
		DebugMessage("恢复玩家 %N 时找不到可用导航落点，保留引擎当前位置。", client);
		return;
	}
	TeleportEntity(client, origin, angles, velocity);
	DebugMessage("玩家 %N 已传送到记录点校验坐标 (%.1f, %.1f, %.1f)。", client, origin[0], origin[1], origin[2]);
}

void RestoreInventory(int client, DBResultSet result)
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
		result.FetchString(15 + slot, classname, sizeof(classname));
		if (classname[0] != '\0' && StrContains(classname, "weapon_", false) == 0)
		{
			char meleeScript[64];
			meleeScript[0] = '\0';
			if (slot == 1)
				result.FetchString(29, meleeScript, sizeof(meleeScript));
			int dualPistols = slot == 1 ? result.FetchInt(30) : 0;
			int weapon = GiveSavedWeapon(client, classname, meleeScript, dualPistols);
			if (weapon > MaxClients && IsValidEntity(weapon))
				RestoreWeaponState(client, weapon, result.FetchInt(20 + slot), result.FetchInt(25), result.FetchInt(26), result.FetchInt(27), slot == 0);
		}
	}
}

int GiveSavedWeapon(int client, const char[] classname, const char[] meleeScript, int dualPistols)
{
	int weapon;
	if (StrEqual(classname, "weapon_melee", false))
	{
		char script[64];
		strcopy(script, sizeof(script), meleeScript);
		// v12 stores the exact melee script. Older records only stored the
		// classname, so use a valid fallback to keep the secondary slot usable.
		if (script[0] == '\0')
			strcopy(script, sizeof(script), "fireaxe");
		weapon = CreateEntityByName("weapon_melee");
		if (weapon > MaxClients && IsValidEntity(weapon))
		{
			DispatchKeyValue(weapon, "solid", "6");
			DispatchKeyValue(weapon, "melee_script_name", script);
			DispatchSpawn(weapon);
			// The game's Use input equips weapon_melee reliably. EquipPlayerWeapon
			// alone can leave the entity on the ground after a map reload.
			AcceptEntityInput(weapon, "Use", client);
			if (GetPlayerWeaponSlot(client, 1) <= MaxClients)
				EquipPlayerWeapon(client, weapon);
		}
	}
	else if (StrEqual(classname, "weapon_pistol", false) && dualPistols > 0)
	{
		// Dual pistols are represented by two weapon entities. Setting only
		// m_isDualWielding on one newly given pistol loses the second weapon.
		weapon = CreateEntityByName("weapon_pistol");
		if (weapon > MaxClients && IsValidEntity(weapon))
		{
			DispatchSpawn(weapon);
			AcceptEntityInput(weapon, "Use", client);
			int offhand = CreateEntityByName("weapon_pistol");
			if (offhand > MaxClients && IsValidEntity(offhand))
			{
				DispatchSpawn(offhand);
				AcceptEntityInput(offhand, "Use", client);
			}
			int equipped = GetPlayerWeaponSlot(client, 1);
			if (equipped > MaxClients && IsValidEntity(equipped))
				weapon = equipped;
		}
	}
	else
		weapon = GivePlayerItem(client, classname);
	if (weapon > MaxClients && IsValidEntity(weapon) && dualPistols > 0)
	{
		if (HasEntProp(weapon, Prop_Send, "m_isDualWielding"))
			SetEntProp(weapon, Prop_Send, "m_isDualWielding", dualPistols);
		if (HasEntProp(weapon, Prop_Send, "m_hasDualWeapons"))
			SetEntProp(weapon, Prop_Send, "m_hasDualWeapons", dualPistols);
	}
	if (weapon <= MaxClients || !IsValidEntity(weapon))
		DebugMessage("恢复玩家 %N 的副武器失败：%s。", client, classname);
	return weapon;
}

void RestoreWeaponState(int client, int weapon, int clip, int reserve, int upgrades, int loaded, bool primary)
{
	if (HasEntProp(weapon, Prop_Send, "m_iClip1"))
		SetEntProp(weapon, Prop_Send, "m_iClip1", clip);
	if (primary && HasEntProp(weapon, Prop_Send, "m_iPrimaryAmmoType") && HasEntProp(client, Prop_Send, "m_iAmmo"))
	{
		int ammoType = GetEntProp(weapon, Prop_Send, "m_iPrimaryAmmoType");
		if (ammoType >= 0)
			SetEntProp(client, Prop_Send, "m_iAmmo", reserve, _, ammoType);
	}
	if (primary)
	{
		L4D2_SetWeaponUpgrades(weapon, upgrades);
		L4D2_SetWeaponUpgradeAmmoCount(weapon, loaded);
	}
}

int FindClientBySteamId(const char[] steamid)
{
	char current[32];
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client))
			continue;
		if (GetClientAuthId(client, AuthId_SteamID64, current, sizeof(current), true) && StrEqual(current, steamid, false))
			return client;
	}
	return 0;
}

bool IsHumanClient(int client)
{
	return client > 0 && client <= MaxClients && IsClientInGame(client) && !IsFakeClient(client) && GetClientTeam(client) == 2;
}

void ClearPendingRestore()
{
	SQL_FastQuery(g_Database, "DELETE FROM keeper_state WHERE key='pending_restore'");
}
