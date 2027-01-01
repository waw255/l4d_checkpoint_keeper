// Called once after an explicit team restore. Personal reconnects and AI
// takeovers do not enter this path. Incapacitated survivors are still alive.
void BringSurvivorBotsToTeam(int matchId, int sequence)
{
	if (g_RestorePointCount <= 0)
		return;
	int humans[MAXPLAYERS], count;
	for (int i = 0; i < g_RestoreConnectedCount; i++)
	{
		int client = g_RestoreConnectedClients[i];
		if (IsHumanClient(client) && IsPlayerAlive(client))
			humans[count++] = client;
	}
	int moved, down, shared;
	float stopped[3] = {0.0, 0.0, 0.0};
	for (int bot = 1; bot <= MaxClients; bot++)
	{
		if (!IsClientInGame(bot) || !IsFakeClient(bot) || GetClientTeam(bot) != 2 || !IsPlayerAlive(bot))
			continue;
		RestoreSavedBotStatus(bot, matchId, sequence);
		// A saved dead state may have just killed this currently alive bot.
		if (!IsPlayerAlive(bot))
			continue;
		// AI game-panel statistics and survivor status still need restoration
		// when the checkpoint has no living human to use as a landing anchor.
		if (count == 0)
			continue;
		int anchor = humans[moved % count];
		float origin[3], landing[3];
		GetClientAbsOrigin(anchor, origin);
		int platform = g_RestoreClientLift[anchor] != 0 ? ResolveWorldReference(g_RestoreClientLift[anchor]) : -1;
		if (!FindBotLanding(bot, origin, landing, platform))
		{
			// In a tight room prefer the actual human's position over a
			// different nav area that may be on the other side of a wall.
			landing = origin;
			shared++;
		}
		if (GetEntProp(bot, Prop_Send, "m_isIncapacitated") != 0)
			down++;
		TeleportEntity(bot, landing, NULL_VECTOR, stopped);
		if (platform == -1 && IsPlayerAlive(bot) && GetEntProp(bot, Prop_Send, "m_isIncapacitated") == 0)
			L4D_WarpToValidPositionIfStuck(bot);
		moved++;
	}
	if (moved > 0)
		DebugMessage("已传送 %d 名幸存者 AI 到真人附近，含倒地 %d 名，复用真人落点 %d 名。", moved, down, shared);
}

void RestoreSavedBotStatus(int bot, int matchId, int sequence)
{
	if (!g_CvarSaveAI.BoolValue)
		return;
	char query[640];
	int character = GetEntProp(bot, Prop_Send, "m_survivorCharacter");
	int ordinal;
	for (int other = 1; other < bot; other++)
	{
		if (IsClientInGame(other) && IsFakeClient(other) && GetClientTeam(other) == 2 && GetEntProp(other, Prop_Send, "m_survivorCharacter") == character)
			ordinal++;
	}
	Format(query, sizeof(query), "SELECT name,health,buffer_health,buffer_time,incap_count,alive,incapacitated,weapon0,weapon1,weapon2,weapon3,weapon4,clip0,clip1,clip2,clip3,clip4,reserve0,upgrade0,upgraded_loaded0,captured_at,weapon1_script,weapon1_dual,hanging,pre_incap_health,pre_incap_buffer,boomed_remaining,game_stats,third_strike,going_to_die FROM ai_states WHERE match_id=%d AND seq=%d AND character=%d AND bot_ordinal=%d", matchId, sequence, character, ordinal);
	DBResultSet row = SQL_Query(g_Database, query);
	if (row == null || !row.FetchRow())
	{
		delete row;
		return;
	}
	int health = row.FetchInt(1);
	bool alive = row.FetchInt(5) != 0;
	bool incapacitated = row.FetchInt(6) != 0;
	char gameStats[MAX_GAME_STATS_SERIALIZED];
	row.FetchString(27, gameStats, sizeof(gameStats));
	g_RestoreHanging[bot] = row.FetchInt(23) != 0;
	g_RestorePreIncapHealth[bot] = row.FetchInt(24);
	g_RestorePreIncapBuffer[bot] = row.FetchInt(25);
	if (!alive)
	{
		DebugMessage("幸存者 AI %N 在目标记录点已死亡，执行处死。", bot);
		if (IsPlayerAlive(bot))
			ForcePlayerSuicide(bot);
		RestoreGameStatistics(bot, gameStats);
		delete row;
		DebugMessage("幸存者 AI %N 在目标记录点已死亡，恢复为死亡状态。", bot);
		return;
	}
	RestoreSurvivorCondition(bot, incapacitated);
	if (IsPlayerAlive(bot) && (!incapacitated || L4D_IsPlayerIncapacitated(bot)))
	{
		SetEntProp(bot, Prop_Send, "m_currentReviveCount", row.FetchInt(4));
		SetEntityHealth(bot, health);
		SetEntPropFloat(bot, Prop_Send, "m_healthBuffer", row.FetchFloat(2));
		SetEntPropFloat(bot, Prop_Send, "m_healthBufferTime", GetGameTime());
		RestoreExtendedDeathState(bot, row.FetchInt(28) != 0, row.FetchInt(29) != 0);
		RestoreBotInventory(bot, row);
		RestoreBoomedState(bot, row.FetchFloat(26));
	}
	RestoreGameStatistics(bot, gameStats);
	delete row;
}

void RestoreBotInventory(int bot, DBResultSet row)
{
	for (int slot = 0; slot < 5; slot++)
	{
		int existing = GetPlayerWeaponSlot(bot, slot);
		if (existing > MaxClients && IsValidEntity(existing))
		{
			RemovePlayerItem(bot, existing);
			RemoveEntity(existing);
		}
	}
	char classname[64];
	for (int slot = 0; slot < 5; slot++)
	{
		row.FetchString(7 + slot, classname, sizeof(classname));
		if (classname[0] == '\0' || StrContains(classname, "weapon_", false) != 0)
			continue;
		char meleeScript[64];
		meleeScript[0] = '\0';
		if (slot == 1)
			row.FetchString(21, meleeScript, sizeof(meleeScript));
		int dualPistols = slot == 1 ? row.FetchInt(22) : 0;
		int weapon = GiveSavedWeapon(bot, classname, meleeScript, dualPistols);
		if (weapon <= MaxClients || !IsValidEntity(weapon))
			continue;
		int clip = row.FetchInt(12 + slot);
		RestoreWeaponState(bot, weapon, clip, row.FetchInt(17), row.FetchInt(18), row.FetchInt(19), slot == 0);
	}
}

public void Event_BotPlayerReplace(Event event, const char[] name, bool dontBroadcast)
{
	int client = GetClientOfUserId(event.GetInt("player"));
	if (client <= 0 || !IsClientInGame(client) || IsFakeClient(client) || !g_CvarReconnectRestore.BoolValue || !g_CvarEnabled.BoolValue)
		return;
	if (g_RestoreIntroPending || (g_SuppressReconnectRestore && !g_CarryReconnectCache))
	{
		g_ReconnectPending[client] = false;
		return;
	}
	// Only reconnects that already have a pending request are personal restores.
	// A normal chapter takeover must not replay an old checkpoint by itself.
	if (!g_ReconnectPending[client])
		return;
	CreateTimer(0.2, Timer_RestoreReconnect, GetClientUserId(client), TIMER_FLAG_NO_MAPCHANGE);
}

static bool FindBotLanding(int bot, const float anchor[3], float landing[3], int platform)
{
	static const float offsets[][] = {
		{48.0, 0.0}, {-48.0, 0.0}, {0.0, 48.0}, {0.0, -48.0},
		{48.0, 48.0}, {-48.0, -48.0}, {-48.0, 48.0}, {48.0, -48.0}
	};
	static const float mins[3] = {-16.0, -16.0, 0.0};
	static const float maxs[3] = {16.0, 16.0, 72.0};
	float from[3], start[3], end[3], normal[3];
	from = anchor;
	from[2] += 18.0;
	for (int i = 0; i < sizeof(offsets); i++)
	{
		start = from;
		start[0] += offsets[i][0];
		start[1] += offsets[i][1];
		// Check the path from the human first, ignoring teammates.
		Handle trace = TR_TraceHullFilterEx(from, start, mins, maxs, MASK_PLAYERSOLID, TraceIgnoreClients);
		bool blocked = TR_StartSolid(trace) || TR_DidHit(trace);
		delete trace;
		if (blocked)
			continue;

		// Test the floor and headroom with other players included. Avoid
		// stacking bots or placing one over a drop or on a steep slope.
		end = start;
		end[2] = anchor[2] - 32.0;
		trace = TR_TraceHullFilterEx(start, end, mins, maxs, MASK_PLAYERSOLID, TraceIgnoreMovingBot, bot);
		bool valid = !TR_StartSolid(trace) && !TR_AllSolid(trace) && TR_DidHit(trace);
		if (valid)
		{
			int floor = TR_GetEntityIndex(trace);
			TR_GetPlaneNormal(trace, normal);
			TR_GetEndPosition(landing, trace);
			valid = (floor == 0 || floor > MaxClients) && normal[2] >= 0.7;
			if (valid && platform != -1)
				valid = floor == platform || IsLiftAssemblyChild(floor, platform);
		}
		delete trace;
		if (!valid)
			continue;
		landing[2] += 1.0;
		if (platform != -1 || view_as<Address>(L4D_GetNearestNavArea(landing, 64.0, false, true, true, 2)) != Address_Null)
			return true;
	}
	return false;
}

public bool TraceIgnoreClients(int entity, int mask, any data)
{
	return entity <= 0 || entity > MaxClients;
}

public bool TraceIgnoreMovingBot(int entity, int mask, any bot)
{
	return entity != bot;
}
