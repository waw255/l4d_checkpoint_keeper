#include "world_registry.inc"
#include "world_lifts.inc"
#include "world_mechanisms.inc"
#include "world_lift_links.inc"

void ResetRestoreMechanismState()
{
	delete g_RestoreLiftExclusions;
	g_RestoreLiftExclusions = new StringMap();
	ResetWorldOutputRestore();
}

public Action Command_WorldPreview(int client, int args)
{
	if (!g_CvarEnabled.BoolValue || !g_CvarSaveWorldProgress.BoolValue || g_CvarWorldProgressLimit.IntValue <= 0)
	{
		SendKeeperMessage(client, true, "command.world.disabled", "{prefix}机关记录未启用，请检查插件开关、lck_save_world_progress 和 lck_world_progress_limit。");
		return Plugin_Handled;
	}
	if (g_SnapshotInFlight || g_RestoreInProgress)
	{
		SendKeeperMessage(client, true, "command.world.busy", "{prefix}正在保存或恢复，请稍后查看。");
		return Plugin_Handled;
	}
	CaptureWorldProgress();
	int removed;
	for (int i = 0; i < g_SavedWorldEntityCount; i++)
	{
		SavedWorldEntity row;
		g_SavedWorldEntities.GetArray(i, row, sizeof(row));
		if (row.propertyMask & WORLD_REMOVED)
			removed++;
	}
	SendKeeperMessage(client, true, "command.world.preview", "{prefix}{map:%s} 机关预览：可保存 {available_count:%d} 项，含已消耗 {consumed_count:%d} 项，上限 {limit:%d}，恢复开关 {restore_enabled:%d}。", g_CurrentMap, g_SavedWorldEntityCount, removed, g_CvarWorldProgressLimit.IntValue, g_CvarRestoreWorldProgress.IntValue);
	return Plugin_Handled;
}

bool TracksRemoval(MechanismKind kind, const char[] classname)
{
	return kind == MechanismButton || kind == MechanismBarrier || kind == MechanismBreakable
		|| kind == MechanismNav
		// Named dynamic models are registered by IndexWorldMechanisms and may
		// represent obstacles that map I/O removes with Kill.
		|| kind == MechanismModel
		|| StrEqual(classname, "trigger_once") || StrEqual(classname, "logic_relay")
		|| StrEqual(classname, "weapon_scavenge_item_spawn");
}

bool HasFiredMechanismOutput(const char[] key)
{
	bool fired;
	return g_FiredMechanismOutputs != null && g_FiredMechanismOutputs.GetValue(key, fired) && fired;
}

bool ShouldSaveMechanismOutput(MechanismKind kind, const char[] classname, const char[] key)
{
	if (!HasFiredMechanismOutput(key))
		return false;
	return kind == MechanismBreakable || StrEqual(classname, "trigger_once")
		|| (kind == MechanismSwitch && (StrEqual(classname, "logic_relay")
			|| StrEqual(classname, "point_prop_use_target")
			|| StrEqual(classname, "weapon_scavenge_item_spawn")));
}

void CaptureMechanismOutputState(const char[] key, SavedWorldEntity row)
{
	if (!HasFiredMechanismOutput(key))
		return;
	row.propertyMask |= WORLD_OUTPUT_FIRED;
	g_FiredMechanismOutputOrder.GetValue(key, row.properties[WorldPropLegacyReserved]);
	g_FiredMechanismOutputDelay.GetValue(key, row.properties[WorldPropCounter]);
	int outputCount;
	if (g_FiredMechanismOutputCount.GetValue(key, outputCount))
		row.Set(WorldPropGasCanPours, outputCount);
}

void InitializeSavedWorldEntity(SavedWorldEntity row, int hammerId, const char[] classname)
{
	row.hammerId = hammerId;
	row.propertyMask = WORLD_TYPED;
	strcopy(row.classname, sizeof(row.classname), classname);
	for (int axis = 0; axis < 3; axis++)
	{
		row.origin[axis] = 0.0;
		row.angles[axis] = 0.0;
	}
	for (int field = 0; field < WorldPropCount; field++)
		row.properties[field] = 0;
}

bool ReadFinaleScavengeScore(int &score, int &index)
{
	if (!IsSupportedGameMode())
		return false;
	int round = GameRules_GetProp("m_nRoundNumber");
	if (round < 1)
		round = 1;
	if (round > 5)
		return false;
	// CTerrorGameRules::IncrementScavengeTeamScore uses the survivor team
	// slot in coop and realism, with two slots reserved per round.
	index = (round - 1) * 2;
	score = GameRules_GetProp("m_iScavengeTeamScore", 4, index);
	return true;
}

void CaptureFinaleProgressRow(ArrayList rows)
{
	int stage = -1;
	if (GetFeatureStatus(FeatureType_Native, "L4D2_GetCurrentFinaleStage") == FeatureStatus_Available)
	{
		int currentStage = L4D2_GetCurrentFinaleStage();
		// Left 4 DHooks reports FINALE_NONE (18) outside an active finale.
		if (currentStage != 18)
			stage = currentStage;
	}
	int scavengeScore, scavengeScoreIndex;
	bool hasScavengeScore = ReadFinaleScavengeScore(scavengeScore, scavengeScoreIndex);
	if (stage < 0 && g_GasCanPourCount <= 0 && (!hasScavengeScore || scavengeScore <= 0))
		return;

	SavedWorldEntity row;
	InitializeSavedWorldEntity(row, -1, "lck_finale_progress");
	if (g_GasCanPourCount > 0)
		row.Set(WorldPropGasCanPours, g_GasCanPourCount);
	if (stage >= 0)
		row.Set(WorldPropFinaleStage, stage);
	if (hasScavengeScore)
	{
		row.Set(WorldPropFinaleScavengeScore, scavengeScore);
		row.Set(WorldPropFinaleScavengeScoreIndex, scavengeScoreIndex);
	}
	rows.PushArray(row, sizeof(row));
}

void RemoveGasCanNearSpawner(const float origin[3])
{
	int match = -1;
	float nearest = 80.0 * 80.0;
	int entity = -1;
	while ((entity = FindEntityByClassname(entity, "weapon_gascan")) != -1)
	{
		if (!IsValidEntity(entity))
			continue;
		int owner = -1;
		if (HasEntProp(entity, Prop_Send, "m_hOwnerEntity"))
			owner = GetEntPropEnt(entity, Prop_Send, "m_hOwnerEntity");
		else if (HasEntProp(entity, Prop_Data, "m_hOwnerEntity"))
			owner = GetEntPropEnt(entity, Prop_Data, "m_hOwnerEntity");
		if (owner > 0 && owner <= MaxClients)
			continue;
		float position[3];
		if (!ReadWorldVector(entity, "m_vecOrigin", position))
			continue;
		float distance = GetVectorDistance(position, origin, true);
		if (distance < nearest)
		{
			nearest = distance;
			match = entity;
		}
	}
	if (match != -1 && IsValidEntity(match))
		RemoveEntity(match);
}

void RestoreConsumedScavengeSpawn(int entity, SavedWorldEntity row)
{
	RemoveGasCanNearSpawner(row.origin);
	if (entity != -1 && IsValidEntity(entity))
		RemoveEntity(entity);
	DebugMessage("油桶生成点 Hammer ID=%d 已按记录点拾取次数 %d 标记为消耗。", row.hammerId,
		row.Has(WorldPropGasCanPours) ? row.properties[WorldPropGasCanPours] : 1);
}

void ReplaySavedLogicRelays(int matchId, int sequence, StringMap live)
{
	char query[448];
	Format(query, sizeof(query), "SELECT hammer_id,property_mask,p3,p4,p10 FROM world_entity_states WHERE match_id=%d AND seq=%d AND classname='logic_relay' AND (property_mask & %d)<>0 ORDER BY p4,hammer_id", matchId, sequence, WORLD_OUTPUT_FIRED);
	DBResultSet rows = SQL_Query(g_Database, query);
	if (rows == null)
	{
		LogError("读取记录点 #%d 的逻辑中继事件失败，保留当前地图输出状态。", sequence);
		return;
	}
	int replayed;
	while (rows.FetchRow())
	{
		int hammerId = rows.FetchInt(0);
		int flags = rows.FetchInt(1);
		int savedDisabled = rows.FetchInt(2);
		int savedDelayMs = rows.FetchInt(4);
		char key[16];
		IntToString(hammerId, key, sizeof(key));
		if (g_RestoreLiftExclusions != null && g_RestoreLiftExclusions.ContainsKey(key))
			continue;
		bool alreadyReplayed;
		if (g_RestoreReplayedOutputs != null && g_RestoreReplayedOutputs.GetValue(key, alreadyReplayed))
			continue;
		int relay = LookupMechanism(live, key, "logic_relay");
		if (relay == -1)
		{
			DebugMessage("已触发逻辑中继 %d 在当前地图不存在，无法重建其输出链。", hammerId);
			continue;
		}
		// A saved one-shot relay may have removed itself. Run its native Trigger
		// input once on the freshly loaded map so its generic I/O graph can rebuild
		// dependent entities. Final typed states are applied after this pass.
		int currentDisabled;
		if (ReadMechanismDisabled(relay, currentDisabled) && currentDisabled != 0)
			AcceptEntityInput(relay, "Enable");
		AcceptEntityInput(relay, "Trigger");
		if (savedDisabled != 0 && IsValidEntity(relay))
			AcceptEntityInput(relay, "Disable");
		if (savedDelayMs > 0)
		{
			float pendingUntil = GetGameTime() + float(savedDelayMs) / 1000.0;
			if (pendingUntil > g_RestoreWorldOutputUntil)
				g_RestoreWorldOutputUntil = pendingUntil;
		}
		if (g_RestoreReplayedOutputs == null)
			g_RestoreReplayedOutputs = new StringMap();
		g_RestoreReplayedOutputs.SetValue(key, true);
		replayed++;
		DebugMessage("按存档顺序重放逻辑中继 %d 的原生 Trigger 输出，存档标记=%d。", hammerId, flags);
	}
	rows.Close();
	if (replayed > 0)
		DebugMessage("本次按通用逻辑中继接口重放 %d 条输出链。", replayed);
}

int MechanismPriority(int entity, MechanismKind kind, SavedWorldEntity initial, SavedWorldEntity row)
{
	if (kind == MechanismElevator || row.propertyMask != initial.propertyMask)
		return 0;
	for (int field = 0; field < WorldPropCount; field++)
	{
		if (row.Has(field) && row.properties[field] != initial.properties[field])
			return 0;
	}
	if (kind == MechanismButton || kind == MechanismLinear || kind == MechanismBranch || kind == MechanismCounter)
		return 1;
	char name[128];
	GetMechanismName(entity, name, sizeof(name));
	if (name[0] != '\0' && kind == MechanismBarrier)
		return 2;
	if (name[0] != '\0' && kind != MechanismModel)
		return 3;
	return 4;
}

void CaptureWorldProgress()
{
	g_SavedWorldEntityCount = 0;
	if (g_SavedWorldEntities == null)
		g_SavedWorldEntities = new ArrayList(sizeof(SavedWorldEntity));
	else
		g_SavedWorldEntities.Clear();
	int maximum = g_CvarWorldProgressLimit.IntValue;
	if (!g_CvarSaveWorldProgress.BoolValue || maximum <= 0)
		return;

	StringMap live = IndexWorldMechanisms(true);
	StringMapSnapshot keys = g_ObservedMechanisms.Snapshot();
	ArrayList groups[5];
	for (int i = 0; i < sizeof(groups); i++)
		groups[i] = new ArrayList(sizeof(SavedWorldEntity));
	int candidates;
	char key[16];
	for (int i = 0; i < keys.Length; i++)
	{
		keys.GetKey(i, key, sizeof(key));
		SavedWorldEntity initial;
		if (!g_ObservedMechanisms.GetArray(key, initial, sizeof(initial)) || initial.hammerId <= 0)
			continue;
		MechanismKind kind = GetMechanismKind(initial.classname);
		int entity = LookupMechanism(live, key, initial.classname);
		SavedWorldEntity row;
		InitializeSavedWorldEntity(row, initial.hammerId, initial.classname);
		row.origin = initial.origin;
		row.angles = initial.angles;
		int priority;
		if (entity == -1)
		{
			// A missing row is only meaningful after a positive observation
			// this round. Never infer deletion from a limit or duplicate ID.
			if (live.Size == 0 || live.ContainsKey(key) || !TracksRemoval(kind, row.classname))
				continue;
			row.propertyMask |= WORLD_REMOVED;
			if (ShouldSaveMechanismOutput(kind, row.classname, key))
				CaptureMechanismOutputState(key, row);
			priority = 0;
		}
		else
		{
			bool capturedState = CaptureMechanism(entity, kind, row);
			bool outputFired = ShouldSaveMechanismOutput(kind, row.classname, key);
			if (outputFired)
				CaptureMechanismOutputState(key, row);
			if (kind == MechanismBreakable && outputFired)
				row.propertyMask |= WORLD_REMOVED;
			else if (StrEqual(row.classname, "trigger_once") && outputFired)
				row.Set(WorldPropDisabled, 1);
			if (!capturedState && (row.propertyMask & WORLD_OUTPUT_FIRED) == 0)
				continue;
			priority = MechanismPriority(entity, kind, initial, row);
		}
		groups[priority].PushArray(row, sizeof(row));
		candidates++;
	}
	ArrayList finaleProgress = new ArrayList(sizeof(SavedWorldEntity));
	CaptureFinaleProgressRow(finaleProgress);
	if (finaleProgress.Length > 0)
	{
		SavedWorldEntity row;
		finaleProgress.GetArray(0, row, sizeof(row));
		groups[0].PushArray(row, sizeof(row));
		candidates++;
	}
	delete finaleProgress;
	delete keys;
	delete live;
	for (int group = 0; group < sizeof(groups); group++)
	{
		for (int i = 0; i < groups[group].Length && g_SavedWorldEntityCount < maximum; i++)
		{
			SavedWorldEntity row;
			groups[group].GetArray(i, row, sizeof(row));
			g_SavedWorldEntities.PushArray(row, sizeof(row));
			g_SavedWorldEntityCount++;
		}
		delete groups[group];
	}
	DebugMessage("地图机关快照实际保存 %d 项，识别候选 %d 项，配置容量 %d 项。", g_SavedWorldEntityCount, candidates, maximum);
	if (candidates > maximum)
		DebugMessage("机关候选超过容量，仍有 %d 项未保存，可调整 lck_world_progress_limit。", candidates - maximum);
}

void AddWorldProgressQuery(Transaction transaction, int matchId, int sequence)
{
	char query[1024];
	for (int i = 0; i < g_SavedWorldEntityCount; i++)
	{
		SavedWorldEntity row;
		g_SavedWorldEntities.GetArray(i, row, sizeof(row));
		char escapedClass[128];
		SQL_EscapeString(g_Database, row.classname, escapedClass, sizeof(escapedClass));
		Format(query, sizeof(query), "INSERT INTO world_entity_states(match_id,seq,hammer_id,classname,x,y,z,pitch,yaw,property_mask,p0,p1,p2,p3,p4,p5,p6,p7,p8,p9,p10,p11) VALUES(%d,%d,%d,'%s',%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d)", matchId, sequence, row.hammerId, escapedClass, row.origin[0], row.origin[1], row.origin[2], row.angles[0], row.angles[1], row.propertyMask, row.properties[0], row.properties[1], row.properties[2], row.properties[3], row.properties[4], row.properties[5], row.properties[6], row.properties[7], row.properties[8], row.properties[9], row.properties[10], row.properties[11]);
		transaction.AddQuery(query, 3);
	}
}

void RestoreWorldProgress(int matchId, int sequence)
{
	if (!g_CvarRestoreWorldProgress.BoolValue)
		return;
	g_RestoreGasCanPourTarget = 0;
	g_RestoreFinaleStage = -1;
	g_RestoreFinaleScavengeScore = 0;
	g_RestoreFinaleScavengeScoreIndex = 0;
	g_RestoreFinaleProgressFound = false;
	g_RestoreFinaleScavengeScoreFound = false;
	char query[320];
	Format(query, sizeof(query), "SELECT hammer_id,classname,property_mask,p0,p1,p2,p3,p4,p5,p6,p7,p8,p9,p10,p11,x,y,z,pitch,yaw FROM world_entity_states WHERE match_id=%d AND seq=%d ORDER BY hammer_id", matchId, sequence);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		LogError("读取对局 %d 记录点 %d 的机关状态失败。", matchId, sequence);
		return;
	}
	StringMap live = IndexWorldMechanisms(false);
	// Inspect all platforms before applying any component, regardless of Hammer ID.
	if (g_RestoreInProgress && g_CvarLandingDirection.IntValue == 1 && result.RowCount > 0)
	{
		FindOccupiedPassengerLifts(result, live);
		if (!result.Rewind())
		{
			delete live;
			delete result;
			LogError("记录点 #%d 的机关结果集无法重读，保留地图初始状态。", sequence);
			return;
		}
	}
	// Keep occupied lifts idle. Later checks only reconcile final states and
	// must never start another output chain or extend the recorded delay.
	if (g_RestoreInProgress && result.RowCount > 0)
		ReplaySavedLogicRelays(matchId, sequence, live);
	int processed, missing, legacy;
	while (result.FetchRow())
	{
		SavedWorldEntity row;
		row.hammerId = result.FetchInt(0);
		result.FetchString(1, row.classname, sizeof(row.classname));
		row.propertyMask = result.FetchInt(2);
		if ((row.propertyMask & WORLD_TYPED) == 0)
		{
			legacy++;
			continue;
		}
		for (int field = 0; field < WorldPropCount; field++)
			row.properties[field] = result.FetchInt(field + 3);
		for (int axis = 0; axis < 3; axis++)
			row.origin[axis] = result.FetchFloat(WorldPropCount + 3 + axis);
		row.angles[0] = result.FetchFloat(WorldPropCount + 6);
		row.angles[1] = result.FetchFloat(WorldPropCount + 7);
		row.angles[2] = 0.0;
		if (StrEqual(row.classname, "lck_finale_progress"))
		{
			if (row.Has(WorldPropGasCanPours))
				g_RestoreGasCanPourTarget = row.properties[WorldPropGasCanPours];
			if (row.Has(WorldPropFinaleStage))
				g_RestoreFinaleStage = row.properties[WorldPropFinaleStage];
			if (row.Has(WorldPropFinaleScavengeScore) && row.Has(WorldPropFinaleScavengeScoreIndex))
			{
				g_RestoreFinaleScavengeScore = row.properties[WorldPropFinaleScavengeScore];
				g_RestoreFinaleScavengeScoreIndex = row.properties[WorldPropFinaleScavengeScoreIndex];
				g_RestoreFinaleScavengeScoreFound = g_RestoreFinaleScavengeScoreIndex >= 0
					&& g_RestoreFinaleScavengeScoreIndex < 10;
			}
			g_RestoreFinaleProgressFound = true;
			processed++;
			continue;
		}
		char key[16];
		IntToString(row.hammerId, key, sizeof(key));
		int entity = LookupMechanism(live, key, row.classname);
		MechanismKind kind = GetMechanismKind(row.classname);
		if (StrEqual(row.classname, "weapon_scavenge_item_spawn")
			&& (row.propertyMask & WORLD_OUTPUT_FIRED) != 0)
		{
			RestoreConsumedScavengeSpawn(entity, row);
			processed++;
			continue;
		}
		if (g_RestoreLiftExclusions != null && g_RestoreLiftExclusions.ContainsKey(key))
		{
			processed++;
			continue;
		}
		if ((row.propertyMask & WORLD_REMOVED) != 0 && TracksRemoval(kind, row.classname))
		{
			if (kind == MechanismSwitch && StrEqual(row.classname, "logic_relay")
				&& (row.propertyMask & WORLD_OUTPUT_FIRED) != 0)
			{
				// ReplaySavedLogicRelays already fired the native output. A self-
				// removing relay should be gone now. Remove it only if it survived.
				if (entity != -1)
					RemoveEntity(entity);
				processed++;
				continue;
			}
			if (entity != -1)
			{
				if (kind == MechanismNav)
					AcceptEntityInput(entity, "UnblockNav");
				else
					RemoveEntity(entity);
			}
			else if (live.ContainsKey(key))
			{
				missing++;
				continue;
			}
			processed++;
			continue;
		}
		if (entity == -1 || kind == MechanismNone)
		{
			missing++;
			continue;
		}
		RestoreMechanism(entity, kind, row);
		processed++;
	}
	delete live;
	delete result;
	DebugMessage("记录点 #%d 机关匹配 %d 项，缺失或冲突 %d 项，旧格式跳过 %d 项。", sequence, processed, missing, legacy);
	if (processed == 0 && missing == 0)
		SendKeeperMessage(0, false, "chat.world.no_data", "{prefix}该记录点没有新版机关数据，保留当前地图机关状态。");
}

void ReplaySavedFinaleProgress()
{
	if (g_RestoreFinaleProgressApplied || !g_RestoreFinaleProgressFound)
		return;

	if (g_RestoreFinaleStage >= 0
		&& GetFeatureStatus(FeatureType_Native, "L4D2_GetCurrentFinaleStage") == FeatureStatus_Available
		&& GetFeatureStatus(FeatureType_Native, "L4D2_ChangeFinaleStage") == FeatureStatus_Available)
	{
		int currentStage = L4D2_GetCurrentFinaleStage();
		if (currentStage != g_RestoreFinaleStage)
		{
			L4D2_ChangeFinaleStage(g_RestoreFinaleStage, "");
			DebugMessage("终章阶段已从 %d 恢复到记录点阶段 %d。", currentStage, g_RestoreFinaleStage);
		}
	}

	if (g_RestoreGasCanPourTarget > 0)
	{
		int userId;
		for (int candidate = 1; candidate <= MaxClients; candidate++)
		{
			if (IsClientInGame(candidate) && GetClientTeam(candidate) == 2)
			{
				userId = GetClientUserId(candidate);
				break;
			}
		}

		int replayed;
		g_RestoreGasCanEventReplay = true;
		for (int i = 0; i < g_RestoreGasCanPourTarget; i++)
		{
			Event event = CreateEvent("gascan_pour_completed", true);
			if (event == null)
				break;
			event.SetInt("userid", userId);
			// Keep the event server-side so map scripts can rebuild their progress
			// without replaying client achievements or HUD notifications.
			FireEvent(event, true);
			replayed++;
		}
		g_RestoreGasCanEventReplay = false;
		DebugMessage("终章已重放 %d/%d 次已完成灌油事件。", replayed, g_RestoreGasCanPourTarget);
	}
	if (g_RestoreFinaleScavengeScoreFound)
	{
		int currentScore = GameRules_GetProp("m_iScavengeTeamScore", 4, g_RestoreFinaleScavengeScoreIndex);
		if (currentScore != g_RestoreFinaleScavengeScore)
		{
			GameRules_SetProp("m_iScavengeTeamScore", g_RestoreFinaleScavengeScore, 4,
				g_RestoreFinaleScavengeScoreIndex, true);
			DebugMessage("原版灌油计数已从 %d 恢复为 %d（分数槽 %d）。", currentScore,
				g_RestoreFinaleScavengeScore, g_RestoreFinaleScavengeScoreIndex);
		}
	}
	g_RestoreFinaleProgressApplied = true;
}
