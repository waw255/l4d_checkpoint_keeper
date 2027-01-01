public APLRes AskPluginLoad2(Handle myself, bool late, char[] error, int maxlength)
{
	g_LatePluginLoad = late;
	MarkNativeAsOptional("L4D2NativeVote_IsAllowNewVote");
	MarkNativeAsOptional("L4D2NativeVote.L4D2NativeVote");
	MarkNativeAsOptional("L4D2NativeVote.SetDisplayText");
	MarkNativeAsOptional("L4D2NativeVote.SetTitle");
	MarkNativeAsOptional("L4D2NativeVote.SetInfoString");
	MarkNativeAsOptional("L4D2NativeVote.SetInfo");
	MarkNativeAsOptional("L4D2NativeVote.Initiator.set");
	MarkNativeAsOptional("L4D2NativeVote.DisplayVote");
	MarkNativeAsOptional("L4D2NativeVote.YesCount.get");
	MarkNativeAsOptional("L4D2NativeVote.NoCount.get");
	MarkNativeAsOptional("L4D2NativeVote.PlayerCount.get");
	MarkNativeAsOptional("L4D2NativeVote.SetPass");
	MarkNativeAsOptional("L4D2NativeVote.SetFail");
	RegPluginLibrary("l4d_checkpoint_keeper");
	return APLRes_Success;
}

public void OnPluginStart()
{
	CreateConVars();
	InitCampaignTotals();
	AutoExecConfig(true, "l4d_checkpoint_keeper");
	char chaptersTranslation[PLATFORM_MAX_PATH];
	BuildPath(Path_SM, chaptersTranslation, sizeof(chaptersTranslation), "translations/chapters.phrases.txt");
	if (FileExists(chaptersTranslation))
		LoadTranslations("chapters.phrases");
	BuildPath(Path_SM, chaptersTranslation, sizeof(chaptersTranslation), "translations/missions.phrases.txt");
	if (FileExists(chaptersTranslation))
		LoadTranslations("missions.phrases");

	RegConsoleCmd("sm_cpk", Command_OpenMenu, "打开玩家对局记录菜单");
	RegAdminCmd("sm_cpkk", Command_OpenAdminMenu, ADMFLAG_GENERIC, "打开管理员对局记录菜单");
	RegConsoleCmd("sm_ck_restore", Command_Restore, "查看历史对局并发起恢复投票");
	RegConsoleCmd("sm_ck_rescue", Command_Rescue, "投票重开当前章节");
	RegAdminCmd("sm_ck_save", Command_Save, ADMFLAG_GENERIC, "立即保存当前对局");
	RegAdminCmd("sm_ck_save_special", Command_SaveSpecial, ADMFLAG_GENERIC, "立即保存当前对局到特殊记录列表");
	RegAdminCmd("sm_ck_world", Command_WorldPreview, ADMFLAG_GENERIC, "预览当前可保存的地图机关，不写入记录点");
	RegAdminCmd("sm_ck_force_restore", Command_ForceRestore, ADMFLAG_GENERIC, "管理员强制恢复历史对局");
	RegAdminCmd("sm_ck_delete", Command_Delete, ADMFLAG_GENERIC, "删除历史对局");
	RegAdminCmd("sm_ck_crash", Command_Crash, ADMFLAG_ROOT, "崩溃测试。仅 Root 管理员可用，执行后服务端进程立即退出");

	HookEvent("player_entered_checkpoint", Event_EnteredCheckpoint, EventHookMode_PostNoCopy);
	HookEvent("player_left_safe_area", Event_LeftSafeArea, EventHookMode_PostNoCopy);
	HookEvent("mission_lost", Event_MissionLost, EventHookMode_PostNoCopy);
	HookEvent("map_transition", Event_MapTransition, EventHookMode_PostNoCopy);
	HookEvent("round_start", Event_KeeperRoundStart, EventHookMode_PostNoCopy);
	HookEvent("gameinstructor_nodraw", Event_RestoreIntroStarted, EventHookMode_PostNoCopy);
	// Observe one-shot entities that may disappear before a checkpoint is
	// captured. Restoration records their consumed state without replaying I/O.
	HookEntityOutput("trigger_once", "OnTrigger", OnTrackedMechanismOutput);
	HookEntityOutput("func_breakable", "OnBreak", OnTrackedMechanismOutput);
	HookEntityOutput("logic_relay", "OnTrigger", OnTrackedMechanismOutput);
	HookEntityOutput("point_prop_use_target", "OnUseFinished", OnTrackedMechanismOutput);
	HookEntityOutput("weapon_scavenge_item_spawn", "OnItemPickedUp", OnTrackedMechanismOutput);
	HookEntityOutput("logic_relay", "OnSpawn", OnObservedMapOutput);
	HookEntityOutput("trigger_finale", "FirstUseStart", OnObservedMapOutput);
	HookEntityOutput("trigger_finale", "UseStart", OnObservedMapOutput);
	HookEntityOutput("trigger_finale", "FinaleStart", OnObservedMapOutput);
	// Track delayed map I/O that can overwrite the restored final state after
	// players have already been placed. These hooks are map-agnostic and only
	// observe the output queue, they do not run or suppress map outputs.
	HookEntityOutput("logic_auto", "OnMapSpawn", OnObservedMapOutput);
	HookEntityOutput("logic_timer", "OnTimer", OnObservedMapOutput);
	HookEntityOutput("logic_timer", "OnTimerHigh", OnObservedMapOutput);
	HookEntityOutput("logic_timer", "OnTimerLow", OnObservedMapOutput);
	HookEntityOutput("logic_branch", "OnTrue", OnObservedMapOutput);
	HookEntityOutput("logic_branch", "OnFalse", OnObservedMapOutput);
	HookEntityOutput("math_counter", "OnHitMin", OnObservedMapOutput);
	HookEntityOutput("math_counter", "OnHitMax", OnObservedMapOutput);
	HookEntityOutput("math_counter", "OnGetValue", OnObservedMapOutput);
	HookEntityOutput("math_counter", "OutValue", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase01", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase02", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase03", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase04", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase05", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase06", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase07", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase08", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase09", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase10", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase11", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase12", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase13", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase14", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase15", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnCase16", OnObservedMapOutput);
	HookEntityOutput("logic_case", "OnDefault", OnObservedMapOutput);
	HookEntityOutput("trigger_multiple", "OnTrigger", OnObservedMapOutput);
	HookEntityOutput("trigger_once", "OnStartTouch", OnObservedMapOutput);
	HookEntityOutput("trigger_once", "OnEndTouch", OnObservedMapOutput);
	HookEntityOutput("trigger_multiple", "OnStartTouch", OnObservedMapOutput);
	HookEntityOutput("trigger_multiple", "OnEndTouch", OnObservedMapOutput);
	HookEntityOutput("trigger_hurt", "OnHurt", OnObservedMapOutput);
	HookEntityOutput("trigger_hurt", "OnHurtPlayer", OnObservedMapOutput);
	HookEntityOutput("func_breakable", "OnHealthChanged", OnObservedMapOutput);
	HookEntityOutput("func_button", "OnPressed", OnObservedMapOutput);
	HookEntityOutput("func_button", "OnUseLocked", OnObservedMapOutput);
	HookEntityOutput("func_button", "OnDamaged", OnObservedMapOutput);
	HookEntityOutput("func_button", "OnIn", OnObservedMapOutput);
	HookEntityOutput("func_button", "OnOut", OnObservedMapOutput);
	HookEntityOutput("func_rot_button", "OnPressed", OnObservedMapOutput);
	HookEntityOutput("func_rot_button", "OnUseLocked", OnObservedMapOutput);
	HookEntityOutput("func_rot_button", "OnIn", OnObservedMapOutput);
	HookEntityOutput("func_rot_button", "OnOut", OnObservedMapOutput);
	HookEntityOutput("func_door", "OnOpen", OnObservedMapOutput);
	HookEntityOutput("func_door", "OnClose", OnObservedMapOutput);
	HookEntityOutput("func_door", "OnFullyOpen", OnObservedMapOutput);
	HookEntityOutput("func_door", "OnFullyClosed", OnObservedMapOutput);
	HookEntityOutput("func_door", "OnBlockedOpening", OnObservedMapOutput);
	HookEntityOutput("func_door", "OnBlockedClosing", OnObservedMapOutput);
	HookEntityOutput("func_door_rotating", "OnOpen", OnObservedMapOutput);
	HookEntityOutput("func_door_rotating", "OnClose", OnObservedMapOutput);
	HookEntityOutput("func_door_rotating", "OnFullyOpen", OnObservedMapOutput);
	HookEntityOutput("func_door_rotating", "OnFullyClosed", OnObservedMapOutput);
	HookEntityOutput("func_door_rotating", "OnBlockedOpening", OnObservedMapOutput);
	HookEntityOutput("func_door_rotating", "OnBlockedClosing", OnObservedMapOutput);
	HookEntityOutput("prop_door_rotating", "OnOpen", OnObservedMapOutput);
	HookEntityOutput("prop_door_rotating", "OnClose", OnObservedMapOutput);
	HookEntityOutput("prop_door_rotating", "OnFullyOpen", OnObservedMapOutput);
	HookEntityOutput("prop_door_rotating", "OnFullyClosed", OnObservedMapOutput);
	HookEntityOutput("prop_door_rotating", "OnBlockedOpening", OnObservedMapOutput);
	HookEntityOutput("prop_door_rotating", "OnBlockedClosing", OnObservedMapOutput);
	HookEntityOutput("func_movelinear", "OnFullyOpen", OnObservedMapOutput);
	HookEntityOutput("func_movelinear", "OnFullyClosed", OnObservedMapOutput);
	HookEvent("infected_hurt", Event_InfectedHurt, EventHookMode_Post);
	HookEvent("finale_win", Event_FinaleWin, EventHookMode_PostNoCopy);
	HookEvent("gascan_pour_completed", Event_GasCanPourCompleted, EventHookMode_Post);
	HookEvent("infected_death", Event_InfectedDeath, EventHookMode_Post);
	HookEvent("player_death", Event_PlayerDeath, EventHookMode_Post);
	HookEvent("tank_killed", Event_TankKilled, EventHookMode_Post);
	HookEvent("witch_killed", Event_WitchKilled, EventHookMode_Post);
	HookEvent("player_hurt", Event_PlayerHurt, EventHookMode_Post);
	HookEvent("weapon_fire", Event_WeaponFire, EventHookMode_Post);
	HookEvent("heal_success", Event_HealSuccess, EventHookMode_Post);
	HookEvent("revive_success", Event_ReviveSuccess, EventHookMode_Post);
	HookEvent("pills_used", Event_PillsUsed, EventHookMode_Post);
	HookEvent("adrenaline_used", Event_AdrenalineUsed, EventHookMode_Post);
	HookEvent("defibrillator_used", Event_DefibrillatorUsed, EventHookMode_Post);
	HookEvent("player_incapacitated", Event_PlayerIncapacitated, EventHookMode_Post);
	// This event fires when a human takes over a survivor bot.
	HookEvent("bot_player_replace", Event_BotPlayerReplace, EventHookMode_Post);

	if (GetFeatureStatus(FeatureType_Native, "L4D_GetCurrentChapter") == FeatureStatus_Unavailable)
	{
		SetFailState("缺少 Left 4 DHooks。请安装与当前 SourceMod 匹配的版本后重启插件。");
		return;
	}

	char storage[16];
	g_CvarStorage.GetString(storage, sizeof(storage));
	if (!StrEqual(storage, "sqlite", false))
	{
		SetFailState("当前版本仅支持 SQLite。已拒绝切换到未实现的 JSON 后端。");
		return;
	}

	char error[512];
	g_Database = SQLite_UseDatabase(DATABASE_NAME, error, sizeof(error));
	if (g_Database == null)
	{
		SetFailState("打开 SQLite 数据库失败：%s", error);
		return;
	}

	if (!CreateDatabaseSchema())
	{
		SetFailState("创建 SQLite 数据表失败。请查看 SourceMod error log 中的 SQL 错误。");
		return;
	}
	if (!MigrateDatabase())
	{
		SetFailState("SQLite 数据库迁移失败。为避免损坏记录，插件停止加载。");
		return;
	}

	// A pending cross-map restore is valid only inside the process that received
	// the player's vote or administrator command. A restarted server must wait
	// for a fresh human request instead of replaying it during startup.
	SQL_FastQuery(g_Database, "DELETE FROM keeper_state WHERE key='pending_restore'");

	g_DatabaseReady = true;
	PrintToServer("[Checkpoint Keeper] v%s 已加载，SQLite 数据库：%s", PLUGIN_VERSION, DATABASE_NAME);
}

public void OnMapStart()
{
	g_MissionDurationResourceRef = INVALID_ENT_REFERENCE;
	g_MissionDurationSearchAfter = 0.0;
	bool carryReconnectCache = g_CarryReconnectCache;
	g_CarryReconnectCache = false;
	g_ProtectionActive = false;
	g_ProtectionGamePaused = false;
	g_RestoreIntroPositionGuardActive = false;
	g_RestoreLateForcePending = false;
	g_RestoreIntroPositionGuardMatch = 0;
	g_RestoreIntroPositionGuardUntil = 0.0;
	for (int entity = 0; entity < MAX_TRACKED_ENTITIES; entity++)
	{
		g_EntityMoveTypeSaved[entity] = false;
		g_EntityFreezeYielded[entity] = false;
		g_EntityNextBotFreezeFlagSaved[entity] = false;
		g_EntityNextBotFreezeFlag[entity] = 0;
		g_ProtectionProjectileTimerPaused[entity] = false;
		g_ProtectionProjectileTimerRemaining[entity] = 0.0;
	}
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!carryReconnectCache)
			g_ReconnectPending[client] = false;
		g_ProtectionPlayerWasInside[client] = false;
		g_RestorePositionUserIds[client] = 0;
		g_RestorePositionTargetSaved[client] = false;
		g_ProtectionClientEndTime[client] = 0;
		g_ProtectionBufferPaused[client] = false;
		g_ProtectionITPaused[client] = false;
		g_ProtectionITRemaining[client] = 0.0;
		g_SurvivorDamageSaved[client] = false;
		g_SurvivorDamageYielded[client] = false;
		g_EntityMoveTypeSaved[client] = false;
		g_EntityFreezeYielded[client] = false;
		g_EntityNextBotFreezeFlagSaved[client] = false;
		g_EntityNextBotFreezeFlag[client] = 0;
	}
	g_LastSnapshotAt = GetTime();
	g_LastSnapshotAttemptAt = 0;
	g_LastCooldownDebugAttemptAt = 0;
	g_NaturalTransition = false;
	// Event_MapTransition sets the guard before the engine loads the next map.
	// Keep it through round_start so carried-over clients cannot consume a
	// personal checkpoint automatically.
	g_ChapterTransitionMapReady = g_ChapterTransitionRestoreBlock;
	if (carryReconnectCache)
		g_SuppressReconnectRestore = false;
	else if (!g_ChapterTransitionMapReady)
		g_SuppressReconnectRestore = false;
	g_RestoreInProgress = false;
	g_RestoreIntroGateInitialized = false;
	g_RestoreIntroReady = false;
	g_RestoreIntroSkipAttempts = 0;
	g_RestoreIntroObserved = false;
	g_ModeWarningIssued = false;
	GetCurrentMap(g_CurrentMap, sizeof(g_CurrentMap));
	IndexCampaignNames();
	bool preserveCampaignTotals = g_RescuePending && StrEqual(g_RescueMap, g_CurrentMap, false);
	if (g_RescuePending && !StrEqual(g_RescueMap, g_CurrentMap, false))
		g_RescuePending = false;
	ResetWorldTracking();
	if (!carryReconnectCache)
	{
		ResetReconnectCache();
	}
	if (!carryReconnectCache && !preserveCampaignTotals)
		ResetCampaignTotals();
	g_RoundStatsSealed = false;
	g_BeamSprite = PrecacheModel("materials/sprites/laserbeam.vmt", true);
	PrecacheSound("buttons/blip1.wav", true);
	PrecacheSound("ui/gift_pickup.wav", true);

	if (g_DatabaseReady)
	{
		CreateTimer(2.0, Timer_PendingRestore, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
		CreateTimer(1.0, Timer_LiveCache, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
		CreateTimer(1.0, Timer_PeriodicSnapshot, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
		if (carryReconnectCache)
		{
			for (int client = 1; client <= MaxClients; client++)
			{
				if (g_ReconnectPending[client] && IsClientConnected(client))
					CreateTimer(3.0, Timer_RestoreReconnect, GetClientUserId(client), TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
			}
		}
		if (g_RestoreIntroPending)
			CreateTimer(0.2, Timer_RestoreIntroSkip, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
	}
}

public void OnConfigsExecuted()
{
	// Left 4 DHooks initializes the chapter pointer during map startup.
	if (GetCurrentChapterSafe() > 1)
		g_CampaignShotCoverage = false;
	ResumeOrCreateMatch();
	ObserveWorldMechanisms();
	ApplyMissionDurationOverride();
}

public void OnGameFrame()
{
	// Retry only until the manager entity is discovered and hooked.
	if (g_MissionDurationOverrideActive && g_MissionDurationResourceRef == INVALID_ENT_REFERENCE)
		ApplyMissionDurationOverride();
}

public void OnMapEnd()
{
	EndRestoreProtection(false);
	ResetWorldOutputWindow();
	SetMissionClockPaused(true);
	if (g_RescuePending || !g_DatabaseReady || g_CurrentMatchId <= 0)
		return;

	FlushAllStatistics();
	if (!g_NaturalTransition)
		CloseActiveMatch();
}

public void OnPluginEnd()
{
	EndRestoreProtection(false);
	PersistMissionClock();
	FlushAllStatistics();
}

public void OnClientPutInServer(int client)
{
	if (client > 0 && client <= MaxClients)
	{
		ResetClientStatistics(client);
		ResetShotCounts(client);
		g_ReconnectRestoreDamage[client] = false;
		g_RestoreHanging[client] = false;
		g_RestorePreIncapHealth[client] = 0;
		g_RestorePreIncapBuffer[client] = 0;
		g_ProtectionPlayerWasInside[client] = false;
		g_RestorePositionUserIds[client] = 0;
		g_RestorePositionTargetSaved[client] = false;
		g_ProtectionClientEndTime[client] = 0;
		g_ProtectionBufferPaused[client] = false;
		g_ProtectionITPaused[client] = false;
		g_ProtectionITRemaining[client] = 0.0;
		g_SurvivorDamageSaved[client] = false;
		g_SurvivorDamageYielded[client] = false;
		g_EntityMoveTypeSaved[client] = false;
		g_EntityFreezeYielded[client] = false;
		g_EntityNextBotFreezeFlagSaved[client] = false;
		g_EntityNextBotFreezeFlag[client] = 0;
		g_RestorePositionUserIds[client] = 0;
		g_RestorePositionTargetSaved[client] = false;
	}
	if (client > 0 && !IsFakeClient(client) && !g_RescuePending)
	{
		g_StatsSteamId[client][0] = '\0';
		if ((g_SuppressReconnectRestore && !g_CarryReconnectCache) || g_RestoreIntroPending)
		{
			g_ReconnectPending[client] = false;
			return;
		}
		g_ReconnectPending[client] = true;
		CreateTimer(3.0, Timer_RestoreReconnect, GetClientUserId(client), TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
	}
}

public void OnClientDisconnect(int client)
{
	// Disconnect callbacks during the old map must not release the guard. Once
	// the new chapter is ready, one real leave is enough to permit later manual
	// reconnect restoration in that chapter.
	if (client > 0 && client <= MaxClients && !IsFakeClient(client) && g_ChapterTransitionMapReady)
	{
		g_ChapterTransitionRestoreBlock = false;
		g_ChapterTransitionMapReady = false;
		g_SuppressReconnectRestore = false;
	}
	if (client > 0 && client <= MaxClients)
	{
		g_ReconnectRestoreDamage[client] = false;
		g_RestoreHanging[client] = false;
		g_RestorePreIncapHealth[client] = 0;
		g_RestorePreIncapBuffer[client] = 0;
		g_SurvivorDamageSaved[client] = false;
		g_SurvivorDamageYielded[client] = false;
		g_EntityMoveTypeSaved[client] = false;
		g_EntityFreezeYielded[client] = false;
		g_ProtectionPlayerWasInside[client] = false;
		g_ProtectionClientEndTime[client] = 0;
		g_ProtectionBufferPaused[client] = false;
		g_ProtectionITPaused[client] = false;
		g_ProtectionITRemaining[client] = 0.0;
		g_RestorePositionUserIds[client] = 0;
		g_RestorePositionTargetSaved[client] = false;
	}
	if (client <= 0 || client > MaxClients || IsFakeClient(client) || g_RescuePending || !g_DatabaseReady || g_CurrentMatchId <= 0)
		return;
	char departingId[32];
	if (GetClientAuthId(client, AuthId_SteamID64, departingId, sizeof(departingId), true))
		strcopy(g_StatsSteamId[client], sizeof(g_StatsSteamId[]), departingId);
	if (IsClientInGame(client))
		GetClientName(client, g_StatsName[client], sizeof(g_StatsName[]));

	bool disconnectedIncapacitated = CacheDisconnectState(client);
	g_ReconnectPending[client] = false;
	FlushStatisticsForClient(client);
	char disconnectPolicy[16];
	g_CvarDisconnectPolicy.GetString(disconnectPolicy, sizeof(disconnectPolicy));
	bool shouldKeepDeath = StrEqual(disconnectPolicy, "death", false);
	if (!shouldKeepDeath && disconnectedIncapacitated)
	{
		char downedPolicy[16];
		g_CvarDisconnectDownedPolicy.GetString(downedPolicy, sizeof(downedPolicy));
		shouldKeepDeath = StrEqual(downedPolicy, "death", false);
	}
	if (shouldKeepDeath && g_StatsSteamId[client][0] != '\0')
	{
		char disconnectKey[96];
		char escapedDisconnectKey[192];
		Format(disconnectKey, sizeof(disconnectKey), "disconnect_%d_%s", g_CurrentMatchId, g_StatsSteamId[client]);
		SQL_EscapeString(g_Database, disconnectKey, escapedDisconnectKey, sizeof(escapedDisconnectKey));
		char query[256];
		Format(query, sizeof(query), "INSERT OR REPLACE INTO keeper_state(key,value) VALUES('%s','1')", escapedDisconnectKey);
		SQL_FastQuery(g_Database, query);
	}
	if (IsHumanClient(client) && HasEnoughPlayers() && !g_ReconnectPending[client] && !g_RestoreInProgress)
	{
		// Keep a manual team restore target when the final human leaves.
		int departing = CountHumanPlayers() == 1 ? 0 : client;
		CreateRecordPoint(SNAPSHOT_FLAG_PERIODIC, departing);
	}
}

public Action OnPlayerRunCmd(int client, int &buttons, int &impulse, float movement[3], float angles[3], int &weapon)
{
	if (!g_ProtectionActive || !IsClientInGame(client))
		return Plugin_Continue;
	if (g_ProtectionMode == ProtectionLock)
	{
		buttons = 0;
		impulse = 0;
		weapon = 0;
		movement[0] = 0.0;
		movement[1] = 0.0;
		movement[2] = 0.0;
		return Plugin_Changed;
	}
	if (GetClientTeam(client) != 2)
		return Plugin_Continue;
	if (GetEntityMoveType(client) == MOVETYPE_NONE)
		return Plugin_Continue;

	static const int movementButtons = IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP | IN_DUCK | IN_SPEED;
	if (g_ProtectionMode == ProtectionSafeZone)
	{
		buttons &= movementButtons;
		impulse = 0;
		weapon = 0;
	}
	else
		return Plugin_Continue;

	return Plugin_Changed;
}

public void OnEntityDestroyed(int entity)
{
	if (entity > MaxClients && g_MissionDurationResourceRef != INVALID_ENT_REFERENCE
		&& EntRefToEntIndex(g_MissionDurationResourceRef) == entity)
	{
		g_MissionDurationResourceRef = INVALID_ENT_REFERENCE;
		g_MissionDurationSearchAfter = 0.0;
	}
	if (entity > 0 && entity < MAX_TRACKED_ENTITIES)
	{
		g_EntityMoveTypeSaved[entity] = false;
		g_EntityFreezeYielded[entity] = false;
		g_EntityNextBotFreezeFlagSaved[entity] = false;
		g_EntityNextBotFreezeFlag[entity] = 0;
		g_ProtectionProjectileTimerPaused[entity] = false;
		g_ProtectionProjectileTimerRemaining[entity] = 0.0;
	}
}
