void StartRestoreProtection()
{
	EndRestoreProtection(false);
	char requestedMode[24];
	g_CvarProtectionMode.GetString(requestedMode, sizeof(requestedMode));
	if (StrEqual(requestedMode, "lock", false))
		g_ProtectionMode = ProtectionLock;
	else if (StrEqual(requestedMode, "safezone", false))
		g_ProtectionMode = ProtectionSafeZone;
	else
		g_ProtectionMode = ProtectionNone;

	if (g_ProtectionMode == ProtectionNone)
		return;

	g_ProtectionCenter[0] = 0.0;
	g_ProtectionCenter[1] = 0.0;
	g_ProtectionCenter[2] = 0.0;
	int survivorCount;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client))
			continue;
		float origin[3];
		GetClientAbsOrigin(client, origin);
		for (int axis = 0; axis < 3; axis++)
			g_ProtectionCenter[axis] += origin[axis];
		survivorCount++;
	}
	if (survivorCount <= 0)
		return;
	for (int axis = 0; axis < 3; axis++)
		g_ProtectionCenter[axis] /= float(survivorCount);

	g_ProtectionActive = true;
	PauseTemporaryHealthDecay();
	PauseBoomedTimers();
	SetMissionClockPaused(true);
	SetSurvivorDamageProtection(true);
	if (g_ProtectionMode == ProtectionLock)
	{
		PauseHostSimulation();
		FreezeAllEntities(true);
		StopSurvivorMovement();
		g_ProtectionEndTime = GetTime() + g_CvarProtectionSeconds.IntValue;
		g_ProtectionLastCountdown = g_CvarProtectionSeconds.IntValue + 1;
		for (int client = 1; client <= MaxClients; client++)
			if (IsHumanClient(client))
				g_ProtectionClientEndTime[client] = g_ProtectionEndTime;
		PrintToChatAll("\x04[存档]\x01恢复保护已启用，幸存者移动已锁定 %d 秒。", g_CvarProtectionSeconds.IntValue);
	}
	else
	{
		FreezeHostiles(true);
		g_ProtectionHalfWidth = g_CvarSafeZoneWidth.FloatValue * 0.5;
		g_ProtectionHalfDepth = g_CvarSafeZoneDepth.FloatValue * 0.5;
		g_ProtectionEndTime = GetTime() + g_CvarSafeZoneTimeout.IntValue;
		for (int client = 1; client <= MaxClients; client++)
		{
			g_ProtectionPlayerWasInside[client] = false;
			if (!IsHumanClient(client))
				continue;
			float origin[3];
			GetClientAbsOrigin(client, origin);
			g_ProtectionPlayerWasInside[client] = IsInsideSafeZone(origin);
		}
		PrintToChatAll("\x04[存档]\x01集结区内只能移动，首位真人幸存者离开后全队解除限制，最长 %d 秒。", g_CvarSafeZoneTimeout.IntValue);
		CreateTimer(1.0, Timer_DrawSafeZone, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
	}
	SetDirectorSpawningAllowed(false);
	CreateTimer(0.25, Timer_RestoreProtection, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
}

public Action Timer_RestoreProtection(Handle timer)
{
	if (!g_ProtectionActive)
		return Plugin_Stop;

	PauseTemporaryHealthDecay();
	PauseBoomedTimers();
	SetSurvivorDamageProtection(true);
	if (g_ProtectionMode == ProtectionLock)
	{
		PauseHostSimulation();
		FreezeAllEntities(true);
		for (int client = 1; client <= MaxClients; client++)
		{
			if (!IsHumanClient(client) || g_ProtectionClientEndTime[client] > 0)
				continue;
			g_ProtectionClientEndTime[client] = GetTime() + g_CvarProtectionSeconds.IntValue;
			if (g_ProtectionClientEndTime[client] > g_ProtectionEndTime)
			{
				g_ProtectionEndTime = g_ProtectionClientEndTime[client];
				g_ProtectionLastCountdown = g_ProtectionEndTime - GetTime() + 1;
			}
		}
		if (HasPendingHumanLoad())
			return Plugin_Continue;
		AnnounceProtectionCountdown();
		if (GetTime() >= g_ProtectionEndTime)
		{
			EndRestoreProtection(true);
			return Plugin_Stop;
		}
		return Plugin_Continue;
	}

	FreezeHostiles(true);
	int leavingClient = FindHumanLeavingSafeZone();
	if (leavingClient > 0)
	{
		PrintToChatAll("\x04[存档]\x01%N 已离开集结区，恢复点保护解除。", leavingClient);
		EndRestoreProtection(true);
		return Plugin_Stop;
	}
	if (GetTime() >= g_ProtectionEndTime)
	{
		EndRestoreProtection(true);
		return Plugin_Stop;
	}
	return Plugin_Continue;
}

void StopSurvivorMovement()
{
	float zeroVelocity[3] = {0.0, 0.0, 0.0};
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsHumanClient(client) && IsPlayerAlive(client))
			TeleportEntity(client, NULL_VECTOR, NULL_VECTOR, zeroVelocity);
	}
}

public Action Timer_DrawSafeZone(Handle timer)
{
	if (!g_ProtectionActive || g_ProtectionMode != ProtectionSafeZone)
		return Plugin_Stop;
	DrawSafeZoneBorder();
	return Plugin_Continue;
}

int FindHumanLeavingSafeZone()
{
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client) || !IsPlayerAlive(client))
			continue;
		float origin[3];
		GetClientAbsOrigin(client, origin);
		if (IsInsideSafeZone(origin))
			g_ProtectionPlayerWasInside[client] = true;
		else if (g_ProtectionPlayerWasInside[client])
			return client;
	}
	return 0;
}

void AnnounceProtectionCountdown()
{
	int remaining = g_ProtectionEndTime - GetTime();
	if (remaining <= 0 || remaining >= g_ProtectionLastCountdown)
		return;
	g_ProtectionLastCountdown = remaining;
	PrintToChatAll("\x04[存档]\x01恢复保护倒计时：%d 秒。", remaining);
	if (remaining <= 5 || remaining % 5 == 0)
		EmitSoundToAll("buttons/blip1.wav");
}

bool IsInsideSafeZone(const float origin[3])
{
	return FloatAbs(origin[0] - g_ProtectionCenter[0]) <= g_ProtectionHalfWidth && FloatAbs(origin[1] - g_ProtectionCenter[1]) <= g_ProtectionHalfDepth;
}

bool HasPendingHumanLoad()
{
	for (int client = 1; client <= MaxClients; client++)
		if (IsClientConnected(client) && !IsFakeClient(client) && !IsClientInGame(client))
			return true;
	return false;
}

void PauseTemporaryHealthDecay()
{
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsClientInGame(client) || GetClientTeam(client) != 2 || !IsPlayerAlive(client) || !HasEntProp(client, Prop_Send, "m_healthBufferTime"))
			continue;
		if (!g_ProtectionBufferPaused[client])
		{
			SetEntPropFloat(client, Prop_Send, "m_healthBuffer", GetRemainingBufferHealth(client));
			g_ProtectionBufferPaused[client] = true;
		}
		SetEntPropFloat(client, Prop_Send, "m_healthBufferTime", GetGameTime());
	}
}

void FreezeHostiles(bool freeze)
{
	int entity = -1;
	while ((entity = FindEntityByClassname(entity, "infected")) != -1)
		SetEntityFrozen(entity, freeze);
	entity = -1;
	while ((entity = FindEntityByClassname(entity, "witch")) != -1)
		SetEntityFrozen(entity, freeze);
	entity = -1;
	while ((entity = FindEntityByClassname(entity, "witch_bride")) != -1)
		SetEntityFrozen(entity, freeze);
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && GetClientTeam(client) == 3)
			SetEntityFrozen(client, freeze);
	}
}

void FreezeAllEntities(bool freeze)
{
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && IsPlayerAlive(client))
			SetEntityFrozen(client, freeze);
	}
	int maximum = GetMaxEntities();
	if (maximum > MAX_TRACKED_ENTITIES)
		maximum = MAX_TRACKED_ENTITIES;
	for (int entity = MaxClients + 1; entity < maximum; entity++)
	{
		if (IsValidEntity(entity))
			SetEntityFrozen(entity, freeze);
	}
}

void PauseHostSimulation()
{
	if (g_ProtectionHostTimescaleYielded)
		return;
	ConVar hostTimescale = FindConVar("host_timescale");
	if (hostTimescale == null)
		return;
	float current = hostTimescale.FloatValue;
	if (g_ProtectionHostTimescaleSaved)
	{
		if (FloatAbs(current - 0.0001) <= 0.00001)
			return;
		g_ProtectionHostTimescaleSaved = false;
		g_ProtectionHostTimescaleYielded = true;
		DebugMessage("检测到其他插件或管理员修改 host_timescale，恢复锁定让出全局模拟速度。");
		return;
	}
	if (FloatAbs(current - 0.0001) <= 0.00001 || (current > 0.0 && FloatAbs(current - 1.0) > 0.00001))
	{
		g_ProtectionHostTimescaleYielded = true;
		DebugMessage("host_timescale 当前为 %.4f，保留其他插件或服务器设置。", current);
		return;
	}
	hostTimescale.GetString(g_ProtectionPreviousHostTimescale, sizeof(g_ProtectionPreviousHostTimescale));
	hostTimescale.SetFloat(0.0001);
	g_ProtectionHostTimescaleSaved = true;
	DebugMessage("恢复锁定期间将 host_timescale 暂停到 0.0001，冻结实体、投掷物和酸液的游戏时间。");
}

void RestoreHostSimulation()
{
	if (!g_ProtectionHostTimescaleSaved)
	{
		g_ProtectionHostTimescaleYielded = false;
		return;
	}
	ConVar hostTimescale = FindConVar("host_timescale");
	if (hostTimescale != null && FloatAbs(hostTimescale.FloatValue - 0.0001) <= 0.00001)
		hostTimescale.SetString(g_ProtectionPreviousHostTimescale);
	else
		DebugMessage("解除锁定时 host_timescale 已被外部修改，保留外部设置。");
	g_ProtectionHostTimescaleSaved = false;
	g_ProtectionHostTimescaleYielded = false;
	g_ProtectionPreviousHostTimescale[0] = '\0';
}

void PauseBoomedTimers()
{
	float now = GetGameTime();
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsClientInGame(client) || (GetClientTeam(client) != 2 && GetClientTeam(client) != 3)
			|| !IsPlayerAlive(client) || !HasEntProp(client, Prop_Send, "m_itTimer"))
			continue;
		float expiry = GetEntPropFloat(client, Prop_Send, "m_itTimer", 1);
		if (!g_ProtectionITPaused[client])
		{
			if (expiry <= now)
				continue;
			g_ProtectionITRemaining[client] = expiry - now;
			g_ProtectionITPaused[client] = true;
		}
		else if (expiry > now + g_ProtectionITRemaining[client] + 0.5)
		{
			// Preserve a fresh bile application that occurs during protection.
			g_ProtectionITRemaining[client] = expiry - now;
		}
		else if (expiry <= now && GetEntPropFloat(client, Prop_Send, "m_itTimer", 1) == 0.0)
		{
			g_ProtectionITPaused[client] = false;
			g_ProtectionITRemaining[client] = 0.0;
			continue;
		}
		SetEntPropFloat(client, Prop_Send, "m_itTimer", now + g_ProtectionITRemaining[client], 1);
	}
}

void LiftRestoredSurvivors()
{
	static const float mins[3] = {-16.0, -16.0, 0.0};
	static const float maxs[3] = {16.0, 16.0, 72.0};
	static const float scanHeights[] = {64.0, 48.0, 32.0, 16.0};
	int lifted;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsClientInGame(client) || GetClientTeam(client) != 2 || !IsPlayerAlive(client))
			continue;
		float origin[3], start[3], end[3], target[3], normal[3];
		GetClientAbsOrigin(client, origin);
		for (int scan = 0; scan < sizeof(scanHeights); scan++)
		{
			start = origin;
			end = origin;
			start[2] += scanHeights[scan];
			end[2] -= 48.0;
			Handle trace = TR_TraceHullFilterEx(start, end, mins, maxs, MASK_PLAYERSOLID, TraceIgnoreLiftedSurvivor, client);
			bool valid = !TR_StartSolid(trace) && !TR_AllSolid(trace) && TR_DidHit(trace);
			if (valid)
			{
				TR_GetPlaneNormal(trace, normal);
				TR_GetEndPosition(target, trace);
				valid = normal[2] >= 0.65 && target[2] > origin[2] - 48.0 && target[2] < origin[2] + scanHeights[scan];
			}
			delete trace;
			if (!valid)
				continue;
			float clearanceStart[3], raised[3];
			clearanceStart = target;
			raised = target;
			clearanceStart[2] += 1.0;
			raised[2] += 8.0;
			Handle clearance = TR_TraceHullFilterEx(clearanceStart, raised, mins, maxs, MASK_PLAYERSOLID, TraceIgnoreLiftedSurvivor, client);
			bool canLift = !TR_StartSolid(clearance) && !TR_AllSolid(clearance) && !TR_DidHit(clearance);
			delete clearance;
			if (!canLift)
				continue;
			// Leave enough headroom for a visible, natural fall after protection ends.
			target = raised;
			TeleportEntity(client, target, NULL_VECTOR, NULL_VECTOR);
			lifted++;
			break;
		}
	}
	if (lifted > 0)
		DebugMessage("恢复落点已给 %d 名存活幸存者留出下落空间。", lifted);
}

public bool TraceIgnoreLiftedSurvivor(int entity, int mask, any client)
{
	return entity != client && (entity <= 0 || entity > MaxClients);
}

void FreezeSurvivorBots(bool freeze)
{
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && IsFakeClient(client) && GetClientTeam(client) == 2)
			SetEntityFrozen(client, freeze);
	}
}

void SetSurvivorDamageProtection(bool protect)
{
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsClientInGame(client) || GetClientTeam(client) != 2 || !HasEntProp(client, Prop_Data, "m_takedamage"))
			continue;
		if (protect)
		{
			if (g_SurvivorDamageYielded[client])
				continue;
			int currentDamage = GetEntProp(client, Prop_Data, "m_takedamage");
			if (g_SurvivorDamageSaved[client] && currentDamage != 0)
			{
				// Another plugin changed the damage state while we were active.
				g_SurvivorDamageSaved[client] = false;
				g_SurvivorDamageYielded[client] = true;
				continue;
			}
			if (!g_SurvivorDamageSaved[client] && currentDamage != 0)
			{
				g_SurvivorPreviousDamage[client] = currentDamage;
				g_SurvivorDamageSaved[client] = true;
				SetEntProp(client, Prop_Data, "m_takedamage", 0);
			}
			else if (!g_SurvivorDamageSaved[client])
				g_SurvivorDamageYielded[client] = true;
		}
		else if (g_SurvivorDamageSaved[client])
		{
			if (GetEntProp(client, Prop_Data, "m_takedamage") == 0)
				SetEntProp(client, Prop_Data, "m_takedamage", g_SurvivorPreviousDamage[client]);
			g_SurvivorDamageSaved[client] = false;
			g_SurvivorDamageYielded[client] = false;
		}
	}
}

void SetEntityFrozen(int entity, bool freeze)
{
	if (entity <= 0 || entity >= MAX_TRACKED_ENTITIES || !IsValidEntity(entity))
		return;
	if (freeze)
	{
		if (g_EntityFreezeYielded[entity])
			return;
		if (!g_EntityMoveTypeSaved[entity])
		{
			MoveType currentMoveType = GetEntityMoveType(entity);
			if (currentMoveType == MOVETYPE_NONE)
			{
				g_EntityFreezeYielded[entity] = true;
				return;
			}
			g_EntityPreviousMoveType[entity] = view_as<int>(currentMoveType);
			g_EntityMoveTypeSaved[entity] = true;
		}
		else if (GetEntityMoveType(entity) != MOVETYPE_NONE)
		{
			// A different plugin took over movement after our freeze.
			g_EntityMoveTypeSaved[entity] = false;
			g_EntityFreezeYielded[entity] = true;
			return;
		}
		if (GetEntityMoveType(entity) != MOVETYPE_NONE)
			SetEntityMoveType(entity, MOVETYPE_NONE);
	}
	else if (g_EntityMoveTypeSaved[entity])
	{
		if (GetEntityMoveType(entity) == MOVETYPE_NONE)
			SetEntityMoveType(entity, view_as<MoveType>(g_EntityPreviousMoveType[entity]));
		g_EntityMoveTypeSaved[entity] = false;
	}
	if (!freeze)
		g_EntityFreezeYielded[entity] = false;
}

void DrawSafeZoneBorder()
{
	if (g_BeamSprite <= 0)
		return;
	float left = g_ProtectionCenter[0] - g_ProtectionHalfWidth;
	float right = g_ProtectionCenter[0] + g_ProtectionHalfWidth;
	float front = g_ProtectionCenter[1] - g_ProtectionHalfDepth;
	float back = g_ProtectionCenter[1] + g_ProtectionHalfDepth;
	float z = g_ProtectionCenter[2] + 8.0;
	float top = z + 112.0;
	float start[3];
	float finish[3];

	start[0] = left; start[1] = front; start[2] = z;
	finish[0] = right; finish[1] = front; finish[2] = z;
	DrawWhiteBeam(start, finish);
	start[1] = back; finish[1] = back;
	DrawWhiteBeam(start, finish);
	start[0] = left; start[1] = front; finish[0] = left; finish[1] = back;
	DrawWhiteBeam(start, finish);
	start[0] = right; finish[0] = right;
	DrawWhiteBeam(start, finish);

	// A raised frame makes the safe area visible from behind props and players.
	start[0] = left; start[1] = front; start[2] = top;
	finish[0] = right; finish[1] = front; finish[2] = top;
	DrawWhiteBeam(start, finish);
	start[1] = back; finish[1] = back;
	DrawWhiteBeam(start, finish);
	start[0] = left; start[1] = front; finish[0] = left; finish[1] = back;
	DrawWhiteBeam(start, finish);
	start[0] = right; finish[0] = right;
	DrawWhiteBeam(start, finish);

	start[0] = left; start[1] = front; start[2] = z;
	finish[0] = left; finish[1] = front; finish[2] = top;
	DrawWhiteBeam(start, finish);
	start[0] = right; finish[0] = right;
	DrawWhiteBeam(start, finish);
	start[1] = back; finish[1] = back;
	DrawWhiteBeam(start, finish);
	start[0] = left; finish[0] = left;
	DrawWhiteBeam(start, finish);

	for (float offset = -g_ProtectionHalfWidth; offset <= g_ProtectionHalfWidth; offset += 64.0)
	{
		start[0] = g_ProtectionCenter[0] + offset - 8.0;
		start[1] = front - 8.0;
		start[2] = z + 1.0;
		finish[0] = start[0] + 16.0;
		finish[1] = front + 8.0;
		finish[2] = z + 1.0;
		DrawWhiteBeam(start, finish);
		start[1] = back - 8.0;
		finish[1] = back + 8.0;
		DrawWhiteBeam(start, finish);
	}
	for (float offset = -g_ProtectionHalfDepth; offset <= g_ProtectionHalfDepth; offset += 64.0)
	{
		start[0] = left - 8.0;
		start[1] = g_ProtectionCenter[1] + offset - 8.0;
		start[2] = z + 1.0;
		finish[0] = left + 8.0;
		finish[1] = start[1] + 16.0;
		finish[2] = z + 1.0;
		DrawWhiteBeam(start, finish);
		start[0] = right - 8.0;
		finish[0] = right + 8.0;
		DrawWhiteBeam(start, finish);
	}
}

void DrawWhiteBeam(const float start[3], const float finish[3])
{
	int color[4] = {255, 255, 255, 220};
	TE_SetupBeamPoints(start, finish, g_BeamSprite, 0, 0, 0, 1.2, 3.0, 3.0, 0, 0.0, color, 0);
	TE_SendToAll();
}

void EndRestoreProtection(bool announce)
{
	if (!g_ProtectionActive)
		return;
	PauseTemporaryHealthDecay();
	PauseBoomedTimers();
	g_ProtectionActive = false;
	SetMissionClockPaused(false);
	g_ProtectionLastCountdown = 0;
	SetDirectorSpawningAllowed(true);
	FreezeHostiles(false);
	FreezeAllEntities(false);
	FreezeSurvivorBots(false);
	SetSurvivorDamageProtection(false);
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && GetClientTeam(client) == 2)
			SetEntityFrozen(client, false);
		g_ProtectionPlayerWasInside[client] = false;
		g_ProtectionClientEndTime[client] = 0;
		g_ProtectionBufferPaused[client] = false;
		g_ProtectionITPaused[client] = false;
		g_ProtectionITRemaining[client] = 0.0;
		g_SurvivorDamageSaved[client] = false;
		g_SurvivorDamageYielded[client] = false;
	}
	if (announce)
	{
		PrintToChatAll("\x04[存档]\x01恢复保护已结束，游戏操作已恢复。\x01");
		EmitSoundToAll("buttons/button14.wav");
	}
	RestoreHostSimulation();
}

void SetDirectorSpawningAllowed(bool allowed)
{
	ConVar directorCvar = FindConVar("director_no_specials");
	if (directorCvar == null)
		return;
	if (!allowed)
	{
		if (!g_DirectorNoSpecialsSavedForRun)
		{
			g_DirectorNoSpecialsPrevious = directorCvar.BoolValue;
			g_DirectorNoSpecialsSavedForRun = true;
		}
		directorCvar.BoolValue = true;
	}
	else if (g_DirectorNoSpecialsSavedForRun)
	{
		if (directorCvar.BoolValue)
			directorCvar.BoolValue = g_DirectorNoSpecialsPrevious;
		g_DirectorNoSpecialsSavedForRun = false;
	}
}
