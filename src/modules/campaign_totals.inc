// The director rebuilds the mission fields from a private PlayerReport on
// victory. Keep completed chapters separate from the current checkpoint.
// A snapshot can then be applied repeatedly without adding a chapter twice.
enum struct CampaignTotals
{
	int counters[GAME_STAT_SCALAR_COUNT];
	int awards[MAX_GAME_STAT_ARRAY_LENGTH];
	int kills[MAX_GAME_STAT_ARRAY_LENGTH];
	int spawns[MAX_GAME_STAT_ARRAY_LENGTH];
	int fired;
	int hits;
	int headshots;
	bool restored;
	bool hasShotHistory;
}

StringMap g_CampaignTotals;
int g_CheckpointCounter[sizeof(g_GameStatScalarProps)];
int g_CampaignGeneration;
int g_ShotCounts[MAXPLAYERS + 1][3];
int g_LastHitTick[MAXPLAYERS + 1];
int g_LastHeadTick[MAXPLAYERS + 1];

void ResetShotCounts(int client)
{
	for (int i = 0; i < 3; i++)
		g_ShotCounts[client][i] = 0;
	g_LastHitTick[client] = -1;
	g_LastHeadTick[client] = -1;
}

void ResetCampaignTotals()
{
	delete g_CampaignTotals;
	g_CampaignTotals = new StringMap();
	g_CampaignGeneration++;
	g_RoundStatsSealed = false;
	// Do not query Left 4 DHooks during OnPluginStart. Its chapter pointer may
	// not exist until the map finishes loading.
	g_CampaignShotCoverage = !g_LatePluginLoad;
	for (int client = 1; client <= MaxClients; client++)
		ResetShotCounts(client);
}

void InitCampaignTotals()
{
	ResetCampaignTotals();
	for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
	{
		g_CheckpointCounter[i] = -1;
		// Survivor damage already accumulates live. Percentages are ratios.
		if (StrContains(g_GameStatScalarProps[i], "m_mission") != 0
			|| StrContains(g_GameStatScalarProps[i], "Accuracy") >= 0
			|| StrEqual(g_GameStatScalarProps[i], "m_missionSurvivorDamage"))
			continue;
		char partner[64];
		Format(partner, sizeof(partner), "m_checkpoint%s", g_GameStatScalarProps[i][9]);
		for (int j = 0; j < sizeof(g_GameStatScalarProps); j++)
			if (StrEqual(partner, g_GameStatScalarProps[j]))
				g_CheckpointCounter[i] = j;
	}
}

bool CampaignKey(int client, char[] key, int length)
{
	if (!IsFakeClient(client))
		return GetClientAuthId(client, AuthId_SteamID64, key, length, true);
	if (!g_CvarSaveAI.BoolValue)
		return false;
	int character = GetEntProp(client, Prop_Send, "m_survivorCharacter");
	int ordinal;
	for (int bot = 1; bot < client; bot++)
		if (IsClientInGame(bot) && IsFakeClient(bot) && GetClientTeam(bot) == 2
			&& GetEntProp(bot, Prop_Send, "m_survivorCharacter") == character)
			ordinal++;
	Format(key, length, "bot:%d:%d", character, ordinal);
	return true;
}

bool ReadCampaignTotals(int client, CampaignTotals totals)
{
	char key[40];
	return CampaignKey(client, key, sizeof(key)) && g_CampaignTotals.GetArray(key, totals, sizeof(totals));
}

void StoreCampaignTotals(int client, const CampaignTotals totals)
{
	char key[40];
	if (!CampaignKey(client, key, sizeof(key)))
		return;
	if (g_CampaignTotals.Size >= MAX_RECONNECT_CACHE_ENTRIES && !g_CampaignTotals.ContainsKey(key))
	{
		StringMapSnapshot keys = g_CampaignTotals.Snapshot();
		char victim[40];
		keys.GetKey(0, victim, sizeof(victim));
		delete keys;
		g_CampaignTotals.Remove(victim);
	}
	g_CampaignTotals.SetArray(key, totals, sizeof(totals));
}

void ReadCounterArray(int client, const char[] prop, int[] values, bool add)
{
	if (!HasEntProp(client, Prop_Send, prop))
		return;
	int length = GetEntPropArraySize(client, Prop_Send, prop);
	for (int i = 0; i < length && i < MAX_GAME_STAT_ARRAY_LENGTH; i++)
	{
		int value = GetEntProp(client, Prop_Send, prop, _, i);
		values[i] = add ? values[i] + value : value;
	}
}

void ReadCampaignBase(int client, CampaignTotals totals)
{
	for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
		if (g_CheckpointCounter[i] >= 0 && HasEntProp(client, Prop_Send, g_GameStatScalarProps[i]))
			totals.counters[i] = GetEntProp(client, Prop_Send, g_GameStatScalarProps[i]);
	ReadCounterArray(client, "m_missionAwardCounts", totals.awards, false);
	ReadCounterArray(client, "m_missionZombieKills", totals.kills, false);
	ReadCounterArray(client, "m_classSpawnCount", totals.spawns, false);
}

void SubtractCounterArray(int client, const char[] prop, int[] values)
{
	if (!HasEntProp(client, Prop_Send, prop))
		return;
	int length = GetEntPropArraySize(client, Prop_Send, prop);
	for (int i = 0; i < length && i < MAX_GAME_STAT_ARRAY_LENGTH; i++)
		values[i] -= GetEntProp(client, Prop_Send, prop, _, i);
}

void RegisterRestoredCampaign(int client, int fired, int hits, int heads)
{
	CampaignTotals totals;
	ReadCampaignBase(client, totals);
	SubtractCounterArray(client, "m_checkpointAwardCounts", totals.awards);
	SubtractCounterArray(client, "m_checkpointZombieKills", totals.kills);
	for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
	{
		int checkpoint = g_CheckpointCounter[i];
		if (checkpoint >= 0 && HasEntProp(client, Prop_Send, g_GameStatScalarProps[checkpoint]))
			totals.counters[i] -= GetEntProp(client, Prop_Send, g_GameStatScalarProps[checkpoint]);
	}
	totals.restored = true;
	totals.hasShotHistory = fired >= 0 && hits >= 0 && heads >= 0 && heads <= hits && hits <= fired;
	if (totals.hasShotHistory)
	{
		totals.fired = fired;
		totals.hits = hits;
		totals.headshots = heads;
	}
	ResetShotCounts(client);
	StoreCampaignTotals(client, totals);
}

void SealCampaignRound()
{
	if (g_RoundStatsSealed || g_CurrentMatchId <= 0 || !g_CvarEnabled.BoolValue || g_RestoreIntroPending)
		return;
	g_RoundStatsSealed = true;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsClientInGame(client) || GetClientTeam(client) != 2 || (IsFakeClient(client) && !g_CvarSaveAI.BoolValue))
			continue;
		CampaignTotals totals;
		if (!ReadCampaignTotals(client, totals))
		{
			ReadCampaignBase(client, totals);
			totals.hasShotHistory = g_CampaignShotCoverage;
		}
		totals.restored = true;
		for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
		{
			int checkpoint = g_CheckpointCounter[i];
			if (checkpoint >= 0 && HasEntProp(client, Prop_Send, g_GameStatScalarProps[checkpoint]))
				totals.counters[i] += GetEntProp(client, Prop_Send, g_GameStatScalarProps[checkpoint]);
		}
		ReadCounterArray(client, "m_checkpointAwardCounts", totals.awards, true);
		ReadCounterArray(client, "m_checkpointZombieKills", totals.kills, true);
		ReadCounterArray(client, "m_classSpawnCount", totals.spawns, false);
		totals.fired += g_ShotCounts[client][0];
		totals.hits += g_ShotCounts[client][1];
		totals.headshots += g_ShotCounts[client][2];
		StoreCampaignTotals(client, totals);
		ResetShotCounts(client);
	}
}

void WriteCounterArray(int client, const char[] prop, const int[] values)
{
	if (!HasEntProp(client, Prop_Send, prop))
		return;
	int length = GetEntPropArraySize(client, Prop_Send, prop);
	for (int i = 0; i < length && i < MAX_GAME_STAT_ARRAY_LENGTH; i++)
		if (GetEntProp(client, Prop_Send, prop, _, i) != values[i])
			SetEntProp(client, Prop_Send, prop, values[i], _, i);
}

public void Event_FinaleWin(Event event, const char[] name, bool dontBroadcast)
{
	SealCampaignRound();
	// The engine calls OnMissionWon after firing finale_win.
	RequestFrame(Frame_UpdateFinaleTotals, g_CampaignGeneration);
}

public void Frame_UpdateFinaleTotals(any generation)
{
	if (generation != g_CampaignGeneration || !g_RoundStatsSealed || !g_CvarEnabled.BoolValue || g_CurrentMatchId <= 0)
		return;
	for (int client = 1; client <= MaxClients; client++)
	{
		CampaignTotals totals;
		if (!IsClientInGame(client) || GetClientTeam(client) != 2 || !ReadCampaignTotals(client, totals) || !totals.restored)
			continue;
		for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
			if (g_CheckpointCounter[i] >= 0 && HasEntProp(client, Prop_Send, g_GameStatScalarProps[i]))
				SetEntProp(client, Prop_Send, g_GameStatScalarProps[i], totals.counters[i]);
		WriteCounterArray(client, "m_missionAwardCounts", totals.awards);
		WriteCounterArray(client, "m_missionZombieKills", totals.kills);
		WriteCounterArray(client, "m_classSpawnCount", totals.spawns);
		if (totals.hasShotHistory && totals.fired > 0 && totals.hits <= totals.fired)
		{
			if (HasEntProp(client, Prop_Send, "m_missionAccuracy"))
				SetEntProp(client, Prop_Send, "m_missionAccuracy", totals.hits * 100 / totals.fired);
			if (HasEntProp(client, Prop_Send, "m_missionHeadshotAccuracy"))
				SetEntProp(client, Prop_Send, "m_missionHeadshotAccuracy", totals.hits > 0 ? totals.headshots * 100 / totals.hits : 0);
		}
		DebugMessage("已衔接 %N 的战役结算统计，开火 %d，命中 %d，头部命中 %d。", client, totals.fired, totals.hits, totals.headshots);
	}
	ApplyMissionDurationOverride();
}

void ApplyCampaignTotals(int client)
{
	CampaignTotals totals;
	if (!ReadCampaignTotals(client, totals) || !totals.restored)
		return;
	for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
		if (g_CheckpointCounter[i] >= 0 && HasEntProp(client, Prop_Send, g_GameStatScalarProps[i]))
			SetEntProp(client, Prop_Send, g_GameStatScalarProps[i], totals.counters[i]);
	WriteCounterArray(client, "m_missionAwardCounts", totals.awards);
	WriteCounterArray(client, "m_missionZombieKills", totals.kills);
	WriteCounterArray(client, "m_classSpawnCount", totals.spawns);
	if (totals.hasShotHistory && totals.fired > 0 && totals.hits <= totals.fired)
	{
		if (HasEntProp(client, Prop_Send, "m_missionAccuracy"))
			SetEntProp(client, Prop_Send, "m_missionAccuracy", totals.hits * 100 / totals.fired);
		if (HasEntProp(client, Prop_Send, "m_missionHeadshotAccuracy"))
			SetEntProp(client, Prop_Send, "m_missionHeadshotAccuracy", totals.hits > 0 ? totals.headshots * 100 / totals.hits : 0);
	}
}

public Action Timer_ApplyCampaignTotals(Handle timer, any generation)
{
	if (generation != g_CampaignGeneration || !g_CvarEnabled.BoolValue || g_RescuePending || g_RestoreIntroPending)
		return Plugin_Stop;
	for (int client = 1; client <= MaxClients; client++)
		if (IsClientInGame(client) && GetClientTeam(client) == 2
			&& (!IsFakeClient(client) || g_CvarSaveAI.BoolValue))
			ApplyCampaignTotals(client);
	return Plugin_Stop;
}

bool TrackSurvivorShot(int client)
{
	return client > 0 && IsClientInGame(client) && GetClientTeam(client) == 2 && g_CvarEnabled.BoolValue
		&& !g_RoundStatsSealed && !g_RestoreIntroPending && !g_RescuePending && (!IsFakeClient(client) || g_CvarSaveAI.BoolValue);
}

void TrackCampaignHit(Event event, int attacker)
{
	if (!TrackSurvivorShot(attacker) || !(event.GetInt("type") & (DMG_BULLET | DMG_BUCKSHOT)))
		return;
	// Penetration and shotgun pellets can fire multiple hurt events per shot.
	int tick = GetGameTickCount();
	if (g_LastHitTick[attacker] != tick)
	{
		g_LastHitTick[attacker] = tick;
		g_ShotCounts[attacker][1]++;
	}
	if (event.GetInt("hitgroup") == 1 && g_LastHeadTick[attacker] != tick)
	{
		g_LastHeadTick[attacker] = tick;
		g_ShotCounts[attacker][2]++;
	}
}

public void Event_InfectedHurt(Event event, const char[] name, bool dontBroadcast)
{
	TrackCampaignHit(event, GetClientOfUserId(event.GetInt("attacker")));
}
