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
		if (g_CvarRestoreNativePause.BoolValue)
			SetRestoreGamePaused(true);
		FreezeAllEntities(true);
		FreezeHostiles(true);
		PauseProtectedProjectileTimers();
		StopSurvivorMovement();
		g_ProtectionEndTime = GetTime() + g_CvarProtectionSeconds.IntValue;
		g_ProtectionLastCountdown = g_CvarProtectionSeconds.IntValue + 1;
		for (int client = 1; client <= MaxClients; client++)
			if (IsHumanClient(client))
				g_ProtectionClientEndTime[client] = g_ProtectionEndTime;
		SendKeeperMessage(0, false, "chat.protection.lock_started", "{prefix}恢复保护已启用，幸存者移动已锁定 {seconds:%d} 秒。", g_CvarProtectionSeconds.IntValue);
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
		SendKeeperMessage(0, false, "chat.protection.safezone_started", "{prefix}集结区内只能移动，首位真人幸存者离开后全队解除限制，最长 {seconds:%d} 秒。", g_CvarSafeZoneTimeout.IntValue);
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
		FreezeAllEntities(true);
		FreezeHostiles(true);
		PauseProtectedProjectileTimers();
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
		SendKeeperMessage(0, false, "chat.protection.left", "{prefix}{player:%N} 已离开集结区，恢复点保护解除。", leavingClient);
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
	SendKeeperMessage(0, false, "chat.protection.countdown", "{prefix}恢复保护倒计时：{seconds:%d} 秒。", remaining);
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
	{
		SetEntityFrozen(entity, freeze);
		SetNextBotFrozen(entity, FL_FROZEN, freeze);
	}
	entity = -1;
	while ((entity = FindEntityByClassname(entity, "witch")) != -1)
	{
		SetEntityFrozen(entity, freeze);
		SetNextBotFrozen(entity, FL_FROZEN, freeze);
	}
	entity = -1;
	while ((entity = FindEntityByClassname(entity, "witch_bride")) != -1)
	{
		SetEntityFrozen(entity, freeze);
		SetNextBotFrozen(entity, FL_FROZEN, freeze);
	}
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && GetClientTeam(client) == 3)
		{
			SetEntityFrozen(client, freeze);
			SetNextBotFrozen(client, FL_FREEZING, freeze);
		}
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

int FindPauseCommandClient()
{
	int bot;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsClientInGame(client))
			continue;
		if (!IsFakeClient(client))
			return client;
		if (bot == 0)
			bot = client;
	}
	return bot;
}

void SetRestoreGamePaused(bool pause)
{
	if (g_ProtectionGamePaused == pause)
		return;
	ConVar pausable = FindConVar("sv_pausable");
	if (pausable == null)
	{
		DebugMessage("找不到 sv_pausable，无法切换原生暂停状态。");
		return;
	}
	int client = FindPauseCommandClient();
	bool previousPausable = pausable.BoolValue;
	pausable.BoolValue = true;
	if (client > 0)
	{
		if (pause)
			FakeClientCommand(client, "setpause");
		else
			FakeClientCommand(client, "unpause");
	}
	else if (!pause)
	{
		// The game accepts this server-side fallback on map shutdown after clients leave.
		ServerCommand("unpause");
		ServerExecute();
	}
	else
	{
		pausable.BoolValue = previousPausable;
		DebugMessage("没有可执行暂停命令的客户端，跳过原生暂停。");
		return;
	}
	pausable.BoolValue = previousPausable;
	g_ProtectionGamePaused = pause;
	DebugMessage(pause ? "已使用游戏原生暂停锁定世界，服务器配置已恢复。" : "已解除游戏原生暂停，服务器配置已恢复。");
}

void PauseProtectedProjectileTimers()
{
	float now = GetGameTime();
	static const char classes[][] = {"pipe_bomb_projectile", "molotov_projectile", "vomitjar_projectile", "grenade_launcher_projectile", "spitter_projectile"};
	for (int classIndex = 0; classIndex < sizeof(classes); classIndex++)
	{
		int entity = -1;
		while ((entity = FindEntityByClassname(entity, classes[classIndex])) != -1)
		{
			if (entity <= MaxClients || entity >= MAX_TRACKED_ENTITIES || !IsValidEntity(entity))
				continue;
			PropType propertyType;
			if (HasEntProp(entity, Prop_Send, "m_flDetonateTime"))
				propertyType = Prop_Send;
			else if (HasEntProp(entity, Prop_Data, "m_flDetonateTime"))
				propertyType = Prop_Data;
			else
				continue;
			float detonateAt = GetEntPropFloat(entity, propertyType, "m_flDetonateTime");
			if (!g_ProtectionProjectileTimerPaused[entity])
			{
				if (detonateAt <= now)
					continue;
				g_ProtectionProjectileTimerRemaining[entity] = detonateAt - now;
				g_ProtectionProjectileTimerPaused[entity] = true;
			}
			else if (detonateAt > now + g_ProtectionProjectileTimerRemaining[entity] + 0.5)
			{
				// Keep any fuse extension applied by the game or another plugin.
				g_ProtectionProjectileTimerRemaining[entity] = detonateAt - now;
			}
			SetEntPropFloat(entity, propertyType, "m_flDetonateTime", now + g_ProtectionProjectileTimerRemaining[entity]);
		}
	}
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

void SetNextBotFrozen(int entity, int freezeFlag, bool freeze)
{
	if (entity <= 0 || entity >= MAX_TRACKED_ENTITIES || !IsValidEntity(entity)
		|| !HasEntProp(entity, Prop_Data, "m_fFlags"))
		return;

	int flags = GetEntProp(entity, Prop_Data, "m_fFlags");
	bool flagIsSet = (flags & freezeFlag) != 0;
	if (freeze)
	{
		// An existing game or plugin freeze belongs to its owner. Only clear a
		// bit that this protection instance added itself.
		if (flagIsSet)
			return;
		SetEntProp(entity, Prop_Data, "m_fFlags", flags | freezeFlag);
		g_EntityNextBotFreezeFlagSaved[entity] = true;
		g_EntityNextBotFreezeFlag[entity] = freezeFlag;
	}
	else if (g_EntityNextBotFreezeFlagSaved[entity] && g_EntityNextBotFreezeFlag[entity] == freezeFlag)
	{
		if (flagIsSet)
			SetEntProp(entity, Prop_Data, "m_fFlags", flags & ~freezeFlag);
		g_EntityNextBotFreezeFlagSaved[entity] = false;
		g_EntityNextBotFreezeFlag[entity] = 0;
	}
}

void ClearOwnedNextBotFreezeFlags()
{
	for (int entity = 1; entity < MAX_TRACKED_ENTITIES; entity++)
	{
		if (!g_EntityNextBotFreezeFlagSaved[entity])
			continue;
		if (IsValidEntity(entity) && HasEntProp(entity, Prop_Data, "m_fFlags"))
		{
			int flag = g_EntityNextBotFreezeFlag[entity];
			int flags = GetEntProp(entity, Prop_Data, "m_fFlags");
			if ((flags & flag) != 0)
				SetEntProp(entity, Prop_Data, "m_fFlags", flags & ~flag);
		}
		g_EntityNextBotFreezeFlagSaved[entity] = false;
		g_EntityNextBotFreezeFlag[entity] = 0;
	}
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
	if (g_ProtectionMode == ProtectionLock)
		PauseProtectedProjectileTimers();
	PauseTemporaryHealthDecay();
	PauseBoomedTimers();
	g_ProtectionActive = false;
	SetMissionClockPaused(false);
	g_ProtectionLastCountdown = 0;
	SetDirectorSpawningAllowed(true);
	FreezeHostiles(false);
	FreezeAllEntities(false);
	FreezeSurvivorBots(false);
	ClearOwnedNextBotFreezeFlags();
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
	for (int entity = 0; entity < MAX_TRACKED_ENTITIES; entity++)
	{
		g_ProtectionProjectileTimerPaused[entity] = false;
		g_ProtectionProjectileTimerRemaining[entity] = 0.0;
	}
	if (announce)
	{
		SendKeeperMessage(0, false, "chat.protection.ended", "{prefix}恢复保护已结束，游戏操作已恢复。");
		EmitSoundToAll("ui/gift_pickup.wav");
	}
	SetRestoreGamePaused(false);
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
