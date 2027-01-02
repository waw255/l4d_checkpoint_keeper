public Action Timer_PeriodicSnapshot(Handle timer)
{
	// The selected map and current match are intentionally unavailable until
	// a pending checkpoint restore finishes. Do not retry match creation or
	// report "match not ready" during that window.
	if (!g_DatabaseReady || !g_CvarEnabled.BoolValue || g_RestoreInProgress
		|| g_RestoreIntroPending || g_RescuePending)
		return Plugin_Continue;
	EnsureCurrentMatch();
	if (!g_CvarPointAuto.BoolValue || !HasEnoughPlayers())
		return Plugin_Continue;

	int interval = g_CvarSnapshotSeconds.IntValue;
	if (GetTime() - g_LastSnapshotAt >= interval)
	{
		if (CreateRecordPoint(SNAPSHOT_FLAG_PERIODIC))
			g_LastSnapshotAt = GetTime();
	}
	return Plugin_Continue;
}

void EnsureCurrentMatch()
{
	if (g_CurrentMatchId <= 0 && g_DatabaseReady && g_CvarEnabled.BoolValue)
		ResumeOrCreateMatch();
}

bool HasEnoughPlayers()
{
	return CountHumanPlayers() >= g_CvarMinPlayers.IntValue;
}

int CountHumanPlayers()
{
	int count;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsHumanClient(client))
			count++;
	}
	return count;
}

int GetCurrentChapterSafe()
{
	if (GetFeatureStatus(FeatureType_Native, "L4D_GetCurrentChapter") == FeatureStatus_Available)
		return L4D_GetCurrentChapter();
	return 0;
}

void GetCampaignFromMap(const char[] map, char[] output, int maxlength)
{
	strcopy(output, maxlength, map);
	int mapLength = strlen(output);
	for (int i = mapLength - 1; i > 0; i--)
	{
		if (output[i] == 'm' && i > 0 && output[i - 1] >= '0' && output[i - 1] <= '9')
		{
			output[i] = '\0';
			return;
		}
	}
}

void BuildParticipantList(char[] output, int maxlength)
{
	output[0] = '\0';
	char id[32];
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client))
			continue;
		if (!GetClientAuthId(client, AuthId_SteamID64, id, sizeof(id), true))
			strcopy(id, sizeof(id), "unknown");
		if (strlen(output) > 0)
			StrCat(output, maxlength, ",");
		StrCat(output, maxlength, id);
	}
}

int GetSnapshotCooldownRemaining()
{
	if (g_CvarSnapshotCooldownSeconds == null || g_CvarSnapshotCooldownSeconds.IntValue <= 0 || g_LastSnapshotAttemptAt <= 0)
		return 0;
	int remaining = g_CvarSnapshotCooldownSeconds.IntValue - (GetTime() - g_LastSnapshotAttemptAt);
	return remaining > 0 ? remaining : 0;
}

bool CreateRecordPoint(int flags, int departing = 0, int requester = -1)
{
	char source[32] = "自动";
	if (flags & SNAPSHOT_FLAG_SPECIAL)
		strcopy(source, sizeof(source), "特殊手动");
	else if (flags & SNAPSHOT_FLAG_ADMIN)
		strcopy(source, sizeof(source), requester >= 0 ? "手动" : "回档前");
	else if (flags & SNAPSHOT_FLAG_SAFE_ROOM)
		strcopy(source, sizeof(source), "安全屋");
	char reason[192];
	if ((flags & SNAPSHOT_FLAG_SPECIAL) && !g_CvarSpecialSaveEnabled.BoolValue)
	{
		FormatKeeperMessage(reason, sizeof(reason), "save.reject.special_disabled", "特殊记录点功能已关闭。");
		return RejectSnapshot(requester, flags, source, reason);
	}
	if ((flags & SNAPSHOT_FLAG_SPECIAL) && requester > 0 && !CheckCommandAccess(requester, "sm_ck_save_special", ADMFLAG_GENERIC))
	{
		FormatKeeperMessage(reason, sizeof(reason), "save.reject.special_permission", "只有管理员可以创建特殊记录点。");
		return RejectSnapshot(requester, flags, source, reason);
	}

	GetSnapshotBlockReason(departing, reason, sizeof(reason));
	if (reason[0] != '\0')
		return RejectSnapshot(requester, flags, source, reason);
	int remainingCooldown = (flags & SNAPSHOT_FLAG_SAFE_ROOM) ? GetSnapshotCooldownRemaining() : 0;
	if (remainingCooldown > 0)
	{
		DebugCooldown(source, remainingCooldown);
		return false;
	}

	if (flags & SNAPSHOT_FLAG_SAFE_ROOM)
		g_LastSnapshotAttemptAt = GetTime();
	DebugMessage("开始%s记录点，对局=%d，地图=%s，在场幸存者=%d。", source, g_CurrentMatchId, g_CurrentMap, CountHumanPlayers());

	FlushAllStatistics();
	int percent = CapturePlayerStates(departing);
	CaptureBotStates();
	CaptureEntities();
	if (g_SavedPlayerCount <= 0)
	{
		FormatKeeperMessage(reason, sizeof(reason), "save.reject.no_human_survivors", "没有可保存的真人幸存者，请检查 Steam 身份验证。");
		return RejectSnapshot(requester, flags, source, reason);
	}
	DebugMessage("记录点状态已捕获：玩家=%d，感染者及投掷效果实体=%d，共享补给=%d，地图机关=%d。", g_SavedPlayerCount, g_SavedEntityCount, g_SavedSharedSupplyCount, g_SavedWorldEntityCount);

	char query[2048];
	Format(query, sizeof(query), "SELECT last_seq+1 FROM matches WHERE id=%d", g_CurrentMatchId);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null || !result.FetchRow())
	{
		if (result != null)
			result.Close();
		LogError("无法为对局 %d 分配记录点编号。", g_CurrentMatchId);
		FormatKeeperMessage(reason, sizeof(reason), "save.reject.sequence_query_failed", "无法读取记录点编号，请查看服务器错误日志。");
		return RejectSnapshot(requester, flags, source, reason);
	}
	int sequence = result.FetchInt(0);
	result.Close();
	if (sequence <= 0)
	{
		LogError("对局 %d 已达到记录点序号上限，停止创建新记录点，保留现有记录。", g_CurrentMatchId);
		FormatKeeperMessage(reason, sizeof(reason), "save.reject.sequence_limit", "本局记录点编号已达上限。");
		return RejectSnapshot(requester, flags, source, reason);
	}
	char route[32];
	FormatRoutePercent(percent, route, sizeof(route));
	DebugMessage("记录点事务已排队：对局=%d，记录点=#%d，%s。", g_CurrentMatchId, sequence, route);

	Transaction transaction = SQL_CreateTransaction();
	char escapedMap[128];
	SQL_EscapeString(g_Database, g_CurrentMap, escapedMap, sizeof(escapedMap));
	bool special = (flags & SNAPSHOT_FLAG_SPECIAL) != 0;
	int archiveTier = !special && (flags & SNAPSHOT_FLAG_ADMIN) != 0 && !g_CvarManualArchive.BoolValue ? 3 : 0;
	// Keep the statistics copy in the same SQLite transaction as the point.
	// A normal restart or archive cleanup can then never leave a point whose
	// durable statistics transaction is still pending.
	int checkpointFlags = flags | SNAPSHOT_FLAG_STATS_COMPLETE;
	if (CommonInfectedLimit() > 0)
		checkpointFlags |= SNAPSHOT_FLAG_COMMON_CAPTURED;
	if (g_CvarSpecialZombieLimit.IntValue > 0)
		checkpointFlags |= SNAPSHOT_FLAG_SPECIAL_CAPTURED;
	int missionDuration = GetMissionDurationForSnapshot();
	Format(query, sizeof(query), "INSERT INTO checkpoints(match_id,seq,created_at,map,chapter,flags,player_count,route_percent,archive_tier,special,mission_duration,mission_wipes) VALUES(%d,%d,%d,'%s',%d,%d,%d,%d,%d,%d,%d,%d)", g_CurrentMatchId, sequence, GetTime(), escapedMap, GetCurrentChapterSafe(), checkpointFlags, g_SavedPlayerCount, percent, archiveTier, special ? 1 : 0, missionDuration, GetMissionWipesForSnapshot());
	transaction.AddQuery(query);
	// The layered archive may discard the point that completed a group.
	// Keep sequence allocation monotone even after compression or deletion.
	Format(query, sizeof(query), "UPDATE matches SET last_seq=%d WHERE id=%d", sequence, g_CurrentMatchId);
	transaction.AddQuery(query);

	AddCheckpointPlayers(transaction, sequence);
	AddCheckpointBots(transaction, sequence);
	AddCheckpointStatistics(transaction, sequence);
	AddInfectedQueries(transaction, sequence);
	for (int i = 0; i < g_SavedSharedSupplyCount; i++)
	{
		char escapedClass[128];
		SQL_EscapeString(g_Database, g_SavedSharedSupplies[i].classname, escapedClass, sizeof(escapedClass));
		Format(query, sizeof(query), "INSERT INTO entities(match_id,seq,entity_index,classname,x,y,z,pitch,yaw) VALUES(%d,%d,%d,'%s',%.3f,%.3f,%.3f,%.3f,%.3f)", g_CurrentMatchId, sequence, -i - 1, escapedClass, g_SavedSharedSupplies[i].origin[0], g_SavedSharedSupplies[i].origin[1], g_SavedSharedSupplies[i].origin[2], g_SavedSharedSupplies[i].angles[0], g_SavedSharedSupplies[i].angles[1]);
		transaction.AddQuery(query, 2);
	}
	AddWorldProgressQuery(transaction, g_CurrentMatchId, sequence);

	AddArchiveQueries(transaction, g_CurrentMatchId, special);
	g_SnapshotInFlight = true;
	g_SnapshotInFlightId = ++g_SnapshotAttemptSerial;
	DataPack snapshotData = new DataPack();
	snapshotData.WriteCell(g_CurrentMatchId);
	snapshotData.WriteCell(sequence);
	snapshotData.WriteCell(g_SnapshotInFlightId);
	snapshotData.WriteCell(requester > 0 ? GetClientUserId(requester) : 0);
	snapshotData.Reset();
	SQL_ExecuteTransaction(g_Database, transaction, OnSnapshotSuccess, OnSnapshotFailure, snapshotData);
	return true;
}


float GetRemainingBufferHealth(int client)
{
	float buffer = GetEntPropFloat(client, Prop_Send, "m_healthBuffer");
	if (g_ProtectionActive && g_ProtectionBufferPaused[client])
		return buffer;
	if (buffer <= 0.0)
		return 0.0;
	// Match CTerrorPlayer::GetHealthBuffer at capture time only.
	float elapsed = GetGameTime() - GetEntPropFloat(client, Prop_Send, "m_healthBufferTime");
	float rate = g_CvarTempHealthDecay != null ? g_CvarTempHealthDecay.FloatValue : 0.27;
	buffer -= elapsed * rate;
	return buffer > 0.0 ? buffer : 0.0;
}

void CaptureBotStates()
{
	g_SavedBotCount = 0;
	if (!g_CvarSaveAI.BoolValue)
		return;
	int ordinal[9];
	for (int bot = 1; bot <= MaxClients; bot++)
	{
		if (!IsClientInGame(bot) || !IsFakeClient(bot) || GetClientTeam(bot) != 2 || GetEntProp(bot, Prop_Send, "m_survivorCharacter") < 0 || GetEntProp(bot, Prop_Send, "m_survivorCharacter") > 7)
			continue;
		int character = GetEntProp(bot, Prop_Send, "m_survivorCharacter");
		SavedPlayer snapshot;
		snapshot.capturedAt = GetTime();
		GetClientName(bot, snapshot.name, sizeof(snapshot.name));
		GetClientAbsOrigin(bot, snapshot.origin);
		GetClientAbsAngles(bot, snapshot.angles);
		GetEntPropVector(bot, Prop_Data, "m_vecVelocity", snapshot.velocity);
		snapshot.health = GetClientHealth(bot);
		snapshot.bufferHealth = GetRemainingBufferHealth(bot);
		snapshot.bufferTime = GetGameTime();
		snapshot.incapCount = GetEntProp(bot, Prop_Send, "m_currentReviveCount");
		snapshot.alive = IsPlayerAlive(bot) ? 1 : 0;
		snapshot.incapacitated = GetEntProp(bot, Prop_Send, "m_isIncapacitated") != 0;
		CaptureExtendedPlayerState(bot, snapshot);
		for (int slot = 0; slot < 5; slot++)
		{
			int weapon = GetPlayerWeaponSlot(bot, slot);
			if (weapon <= MaxClients || !IsValidEntity(weapon))
				continue;
			switch (slot)
			{
				case 0: GetEntityClassname(weapon, snapshot.weapon0, sizeof(snapshot.weapon0));
				case 1: GetEntityClassname(weapon, snapshot.weapon1, sizeof(snapshot.weapon1));
				case 2: GetEntityClassname(weapon, snapshot.weapon2, sizeof(snapshot.weapon2));
				case 3: GetEntityClassname(weapon, snapshot.weapon3, sizeof(snapshot.weapon3));
				case 4: GetEntityClassname(weapon, snapshot.weapon4, sizeof(snapshot.weapon4));
			}
			if (HasEntProp(weapon, Prop_Send, "m_iClip1"))
				snapshot.clips[slot] = GetEntProp(weapon, Prop_Send, "m_iClip1");
			if (slot == 1)
			{
				char weaponClass[64];
				GetEntityClassname(weapon, weaponClass, sizeof(weaponClass));
				if (StrEqual(weaponClass, "weapon_melee", false) && HasEntProp(weapon, Prop_Data, "m_strMapSetScriptName"))
					GetEntPropString(weapon, Prop_Data, "m_strMapSetScriptName", snapshot.meleeScript, sizeof(snapshot.meleeScript));
				else if (StrEqual(weaponClass, "weapon_pistol", false))
					snapshot.dualPistols = GetDualPistolState(weapon);
			}
			if (slot != 0 || !HasEntProp(weapon, Prop_Send, "m_iPrimaryAmmoType"))
				continue;
			int ammo = GetEntProp(weapon, Prop_Send, "m_iPrimaryAmmoType");
			if (ammo >= 0 && HasEntProp(bot, Prop_Send, "m_iAmmo"))
				snapshot.reserveAmmo = GetEntProp(bot, Prop_Send, "m_iAmmo", _, ammo);
			snapshot.weaponUpgrades = L4D2_GetWeaponUpgrades(weapon);
			snapshot.upgradedAmmoLoaded = L4D2_GetWeaponUpgradeAmmoCount(weapon);
		}
		CaptureGameStatistics(bot, snapshot.gameStats, sizeof(snapshot.gameStats));
		g_SavedBots[g_SavedBotCount] = snapshot;
		g_SavedBotCharacter[g_SavedBotCount] = character;
		g_SavedBotOrdinal[g_SavedBotCount] = ordinal[character]++;
		g_SavedBotCount++;
	}
	DebugMessage("采集幸存者 AI：%d 名（开关=%d）。", g_SavedBotCount, g_CvarSaveAI.BoolValue ? 1 : 0);
}

int CapturePlayerStates(int departing)
{
	g_SavedPlayerCount = 0;
	float total = GetRouteLength();
	int furthest = -1;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client))
			continue;
		if (client == departing || g_ReconnectPending[client])
			continue;
		if (!CapturePlayerState(client, g_SavedPlayerCount))
			continue;
		g_SavedPlayerCount++;
		int percent = GetPlayerRoutePercent(client, total);
		if (percent > furthest)
			furthest = percent;
	}
	for (int i = 0; i < g_SavedPlayerCount; i++)
		DebugMessage("采集玩家 %s：存活=%d，倒地=%d，黑白=%d，临终=%d，主武器=%s，副武器=%s，近战脚本=%s，双持=%d。", g_SavedPlayers[i].name, g_SavedPlayers[i].alive, g_SavedPlayers[i].incapacitated, g_SavedPlayers[i].thirdStrike, g_SavedPlayers[i].goingToDie, g_SavedPlayers[i].weapon0, g_SavedPlayers[i].weapon1, g_SavedPlayers[i].meleeScript, g_SavedPlayers[i].dualPistols);
	return furthest;
}

bool CapturePlayerState(int client, int playerIndex)
{
	SavedPlayer snapshot;
	snapshot.capturedAt = GetTime();
	strcopy(snapshot.map, sizeof(snapshot.map), g_CurrentMap);
	if (!GetClientAuthId(client, AuthId_SteamID64, snapshot.steamid, sizeof(snapshot.steamid), true))
		return false;
	strcopy(g_StatsSteamId[client], sizeof(g_StatsSteamId[]), snapshot.steamid);
	GetClientName(client, snapshot.name, sizeof(snapshot.name));
	strcopy(g_StatsName[client], sizeof(g_StatsName[]), snapshot.name);
	GetClientAbsOrigin(client, snapshot.origin);
	GetClientAbsAngles(client, snapshot.angles);
	GetEntPropVector(client, Prop_Data, "m_vecVelocity", snapshot.velocity);
	snapshot.health = GetClientHealth(client);
	snapshot.bufferHealth = GetRemainingBufferHealth(client);
	snapshot.bufferTime = GetGameTime();
	snapshot.incapCount = GetEntProp(client, Prop_Send, "m_currentReviveCount");
	snapshot.alive = IsPlayerAlive(client) ? 1 : 0;
	snapshot.incapacitated = GetEntProp(client, Prop_Send, "m_isIncapacitated") != 0;
	CaptureExtendedPlayerState(client, snapshot);
	CaptureGameStatistics(client, snapshot.gameStats, sizeof(snapshot.gameStats));
	g_SavedPlayers[playerIndex] = snapshot;
	g_SavedPlayers[playerIndex].reserveAmmo = 0;
	g_SavedPlayers[playerIndex].weaponUpgrades = 0;
	g_SavedPlayers[playerIndex].upgradedAmmoLoaded = 0;
	for (int slot = 0; slot < 5; slot++)
	{
		g_SavedPlayers[playerIndex].clips[slot] = 0;
		int weapon = GetPlayerWeaponSlot(client, slot);
		if (weapon <= MaxClients || !IsValidEntity(weapon))
			continue;

		SetSavedWeapon(playerIndex, slot, weapon);
		if (HasEntProp(weapon, Prop_Send, "m_iClip1"))
			g_SavedPlayers[playerIndex].clips[slot] = GetEntProp(weapon, Prop_Send, "m_iClip1");
		if (slot == 1)
		{
			char weaponClass[64];
			GetEntityClassname(weapon, weaponClass, sizeof(weaponClass));
			if (StrEqual(weaponClass, "weapon_melee", false) && HasEntProp(weapon, Prop_Data, "m_strMapSetScriptName"))
				GetEntPropString(weapon, Prop_Data, "m_strMapSetScriptName", g_SavedPlayers[playerIndex].meleeScript, sizeof(g_SavedPlayers[].meleeScript));
			else if (StrEqual(weaponClass, "weapon_pistol", false))
				g_SavedPlayers[playerIndex].dualPistols = GetDualPistolState(weapon);
		}
		if (slot != 0 || !HasEntProp(weapon, Prop_Send, "m_iPrimaryAmmoType") || !HasEntProp(client, Prop_Send, "m_iAmmo"))
			continue;

		int ammoType = GetEntProp(weapon, Prop_Send, "m_iPrimaryAmmoType");
		if (ammoType >= 0)
			g_SavedPlayers[playerIndex].reserveAmmo = GetEntProp(client, Prop_Send, "m_iAmmo", _, ammoType);
		g_SavedPlayers[playerIndex].weaponUpgrades = L4D2_GetWeaponUpgrades(weapon);
		g_SavedPlayers[playerIndex].upgradedAmmoLoaded = L4D2_GetWeaponUpgradeAmmoCount(weapon);
	}
	return true;
}

void CaptureExtendedPlayerState(int client, SavedPlayer player)
{
	player.hanging = HasEntProp(client, Prop_Send, "m_isHangingFromLedge") && GetEntProp(client, Prop_Send, "m_isHangingFromLedge") != 0;
	player.thirdStrike = HasEntProp(client, Prop_Send, "m_bIsOnThirdStrike") && GetEntProp(client, Prop_Send, "m_bIsOnThirdStrike") != 0;
	player.goingToDie = HasEntProp(client, Prop_Send, "m_isGoingToDie") && GetEntProp(client, Prop_Send, "m_isGoingToDie") != 0;
	if (GetFeatureStatus(FeatureType_Native, "L4D2Direct_GetPreIncapHealth") == FeatureStatus_Available)
		player.preIncapHealth = L4D2Direct_GetPreIncapHealth(client);
	if (GetFeatureStatus(FeatureType_Native, "L4D2Direct_GetPreIncapHealthBuffer") == FeatureStatus_Available)
		player.preIncapBuffer = L4D2Direct_GetPreIncapHealthBuffer(client);
	player.pinnedClass = 0;
	player.chargerPummel = false;
	player.pinnedOrigin[0] = 0.0;
	player.pinnedOrigin[1] = 0.0;
	player.pinnedOrigin[2] = 0.0;
	int attacker;
	if (HasEntProp(client, Prop_Send, "m_pummelAttacker") && GetEntPropEnt(client, Prop_Send, "m_pummelAttacker") > 0)
	{
		attacker = GetEntPropEnt(client, Prop_Send, "m_pummelAttacker");
		player.pinnedClass = 6;
		player.chargerPummel = true;
	}
	else if (HasEntProp(client, Prop_Send, "m_carryAttacker") && GetEntPropEnt(client, Prop_Send, "m_carryAttacker") > 0)
	{
		attacker = GetEntPropEnt(client, Prop_Send, "m_carryAttacker");
		player.pinnedClass = 6;
	}
	else if (HasEntProp(client, Prop_Send, "m_tongueOwner") && GetEntPropEnt(client, Prop_Send, "m_tongueOwner") > 0)
	{
		attacker = GetEntPropEnt(client, Prop_Send, "m_tongueOwner");
		player.pinnedClass = 1;
	}
	else if (HasEntProp(client, Prop_Send, "m_pounceAttacker") && GetEntPropEnt(client, Prop_Send, "m_pounceAttacker") > 0)
	{
		attacker = GetEntPropEnt(client, Prop_Send, "m_pounceAttacker");
		player.pinnedClass = 3;
	}
	else if (HasEntProp(client, Prop_Send, "m_jockeyAttacker") && GetEntPropEnt(client, Prop_Send, "m_jockeyAttacker") > 0)
	{
		attacker = GetEntPropEnt(client, Prop_Send, "m_jockeyAttacker");
		player.pinnedClass = 5;
	}
	if (attacker > 0 && IsClientInGame(attacker))
		GetClientAbsOrigin(attacker, player.pinnedOrigin);
	player.boomedRemaining = 0.0;
	if (HasEntProp(client, Prop_Send, "m_itTimer"))
	{
		float expiry = GetEntPropFloat(client, Prop_Send, "m_itTimer", 1);
		if (expiry > GetGameTime())
			player.boomedRemaining = expiry - GetGameTime();
	}
}

int GetDualPistolState(int weapon)
{
	int dual;
	if (HasEntProp(weapon, Prop_Send, "m_isDualWielding"))
		dual = GetEntProp(weapon, Prop_Send, "m_isDualWielding");
	if (dual == 0 && HasEntProp(weapon, Prop_Send, "m_hasDualWeapons"))
		dual = GetEntProp(weapon, Prop_Send, "m_hasDualWeapons");
	return dual;
}

void SetSavedWeapon(int playerIndex, int slot, int entity)
{
	switch (slot)
	{
		case 0: GetEntityClassname(entity, g_SavedPlayers[playerIndex].weapon0, sizeof(g_SavedPlayers[0].weapon0));
		case 1: GetEntityClassname(entity, g_SavedPlayers[playerIndex].weapon1, sizeof(g_SavedPlayers[0].weapon1));
		case 2: GetEntityClassname(entity, g_SavedPlayers[playerIndex].weapon2, sizeof(g_SavedPlayers[0].weapon2));
		case 3: GetEntityClassname(entity, g_SavedPlayers[playerIndex].weapon3, sizeof(g_SavedPlayers[0].weapon3));
		case 4: GetEntityClassname(entity, g_SavedPlayers[playerIndex].weapon4, sizeof(g_SavedPlayers[0].weapon4));
	}
}

void GetSavedWeapon(const SavedPlayer player, int slot, char[] output, int maxlength)
{
	switch (slot)
	{
		case 0: strcopy(output, maxlength, player.weapon0);
		case 1: strcopy(output, maxlength, player.weapon1);
		case 2: strcopy(output, maxlength, player.weapon2);
		case 3: strcopy(output, maxlength, player.weapon3);
		case 4: strcopy(output, maxlength, player.weapon4);
		default: output[0] = '\0';
	}
}

public void OnSnapshotSuccess(Database database, any data, int numQueries, DBResultSet[] results, any[] queryData)
{
	DataPack snapshotData = view_as<DataPack>(data);
	snapshotData.Reset();
	int matchId = snapshotData.ReadCell();
	int sequence = snapshotData.ReadCell();
	int attemptId = snapshotData.ReadCell();
	int requesterId = snapshotData.ReadCell();
	delete snapshotData;

	// Participant metadata is not part of restore data, so it can be updated
	// asynchronously after the durable checkpoint transaction commits.
	char query[2048];
	Format(query, sizeof(query), "UPDATE matches SET participants=(SELECT group_concat(steamid) FROM participant_roster WHERE match_id=%d) WHERE id=%d", matchId, matchId);
	SQL_TQuery(g_Database, OnQueryFinished, query);
	if (g_SnapshotInFlightId == attemptId)
		g_SnapshotInFlight = false;
	PrintToServer("[Checkpoint Keeper] 对局 %d 的记录点 #%d 已安全写入。", matchId, sequence);
	DebugMessage("核心记录点事务成功：对局=%d，记录点=#%d。", matchId, sequence);
	if (requesterId > 0)
	{
		int requester = GetClientOfUserId(requesterId);
		if (requester > 0 && IsClientInGame(requester))
			SendKeeperMessage(requester, false, "chat.save.success", "{prefix}已保存对局 #{match_id:%d} 的记录点 #{sequence:%d}。", matchId, sequence);
	}

}

public void OnSnapshotFailure(Database database, any data, int numQueries, const char[] error, int failIndex, any[] queryData)
{
	DataPack snapshotData = view_as<DataPack>(data);
	snapshotData.Reset();
	int matchId = snapshotData.ReadCell();
	int sequence = snapshotData.ReadCell();
	int attemptId = snapshotData.ReadCell();
	int requesterId = snapshotData.ReadCell();
	delete snapshotData;
	bool ownsSnapshotSlot = g_SnapshotInFlightId == attemptId;
	if (ownsSnapshotSlot)
		g_SnapshotInFlight = false;
	char queryKind[32] = "其他写入";
	if (failIndex >= 0 && failIndex < numQueries)
	{
		if (queryData[failIndex] == 1)
			strcopy(queryKind, sizeof(queryKind), "感染者及投掷效果实体");
		else if (queryData[failIndex] == 2)
			strcopy(queryKind, sizeof(queryKind), "共享补给实体");
		else if (queryData[failIndex] == 3)
			strcopy(queryKind, sizeof(queryKind), "地图机关");
		else if (queryData[failIndex] == 4)
			strcopy(queryKind, sizeof(queryKind), "统计快照");
	}
	LogError("对局 %d 记录点 #%d 事务失败（查询 %d，%s）：%s", matchId, sequence, failIndex, queryKind, error);
	SendKeeperMessage(0, false, "chat.save.database_failed", "{prefix}记录点没有写入成功，插件保留上一个可恢复记录。");
	DebugMessage("核心记录点事务失败：对局=%d，记录点=#%d，查询=%d（%s），错误=%s。", matchId, sequence, failIndex, queryKind, error);
	if (requesterId > 0)
	{
		int requester = GetClientOfUserId(requesterId);
		if (requester > 0 && IsClientInGame(requester))
			SendKeeperMessage(requester, false, "chat.save.query_failed", "{prefix}保存失败，SQLite 在{query_kind:%s}写入失败，请查看服务器错误日志。", queryKind);
	}
}

public void OnQueryFinished(Database database, DBResultSet results, const char[] error, any data)
{
	if (results == null && error[0] != '\0')
		LogError("SQLite 查询失败：%s", error);
}
