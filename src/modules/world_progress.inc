#include "world_registry.inc"
#include "world_lifts.inc"
#include "world_mechanisms.inc"
#include "world_bridge.inc"

StringMap g_RestoreReplayedButtons;

void ResetRestoreButtonReplay()
{
	delete g_RestoreReplayedButtons;
	g_RestoreReplayedButtons = new StringMap();
}

public Action Command_WorldPreview(int client, int args)
{
	if (!g_CvarEnabled.BoolValue || !g_CvarSaveWorldProgress.BoolValue || g_CvarWorldProgressLimit.IntValue <= 0)
	{
		ReplyToCommand(client, "[存档] 机关记录未启用，请检查插件开关、lck_save_world_progress 和 lck_world_progress_limit。");
		return Plugin_Handled;
	}
	if (g_SnapshotInFlight || g_RestoreInProgress)
	{
		ReplyToCommand(client, "[存档] 正在保存或恢复，请稍后查看。");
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
	ReplyToCommand(client, "[存档] %s 机关预览：可保存 %d 项，含已消耗 %d 项，上限 %d，恢复开关 %d。", g_CurrentMap, g_SavedWorldEntityCount, removed, g_CvarWorldProgressLimit.IntValue, g_CvarRestoreWorldProgress.IntValue);
	if (StrEqual(g_CurrentMap, "c5m5_bridge", false))
	{
		SavedWorldEntity row;
		if (g_SavedWorldEntityCount > 0)
			g_SavedWorldEntities.GetArray(0, row, sizeof(row));
		if (g_SavedWorldEntityCount > 0 && row.Has(WorldPropBridge))
		{
			static const char labels[][] = {"无线电未使用", "无线电已使用", "大桥下降或坡道展开中", "已开放通行"};
			ReplyToCommand(client, "[存档] 大桥：%s，桥面高度 %.1f。", labels[row.properties[WorldPropBridge]], row.origin[2]);
		}
		else
			ReplyToCommand(client, "[存档] 未识别到可记录的大桥。");
	}
	return Plugin_Handled;
}

bool TracksRemoval(MechanismKind kind, const char[] classname)
{
	return kind == MechanismButton || kind == MechanismBarrier || kind == MechanismBreakable
		|| kind == MechanismNav || kind == MechanismBrushDoor || kind == MechanismPropDoor
		// Named dynamic models are registered by IndexWorldMechanisms and may
		// represent doors or obstacles that map I/O removes with Kill.
		|| kind == MechanismModel
		|| StrEqual(classname, "trigger_once") || StrEqual(classname, "logic_relay");
}

void RestoreRemovedButton(int entity, int hammerId)
{
	char key[16];
	IntToString(hammerId, key, sizeof(key));
	bool replayed;
	if (g_RestoreReplayedButtons != null && g_RestoreReplayedButtons.GetValue(key, replayed))
		return;
	if (g_RestoreReplayedButtons == null)
		g_RestoreReplayedButtons = new StringMap();
	g_RestoreReplayedButtons.SetValue(key, true);

	// Replay the map's own output chain so related doors, clips and triggers
	// reach the state captured by the checkpoint. Lock immediately to keep
	// delayed restore passes from firing the one-shot button twice.
	SetMechanismLock(entity, false);
	AcceptEntityInput(entity, "Press");
	SetMechanismLock(entity, true);
	DebugMessage("已重放记录点中已消耗按钮 %d 的 Press 输出。", hammerId);
}

int MechanismPriority(int entity, MechanismKind kind, SavedWorldEntity initial, SavedWorldEntity row)
{
	if (row.propertyMask != initial.propertyMask)
		return 0;
	for (int field = 0; field < WorldPropCount; field++)
	{
		if (row.Has(field) && row.properties[field] != initial.properties[field])
			return 0;
	}
	if (kind == MechanismButton || kind == MechanismElevator || kind == MechanismLinear || kind == MechanismBranch || kind == MechanismCounter)
		return 1;
	if (kind == MechanismBrushDoor || kind == MechanismPropDoor)
		return 2;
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

	SavedWorldEntity bridge;
	int bridgeHammerId = -1;
	if (CaptureBridge(bridge))
	{
		g_SavedWorldEntities.PushArray(bridge, sizeof(bridge));
		g_SavedWorldEntityCount++;
		bridgeHammerId = bridge.hammerId;
	}

	StringMap live = IndexWorldMechanisms(true);
	StringMapSnapshot keys = g_ObservedMechanisms.Snapshot();
	ArrayList groups[5];
	for (int i = 0; i < sizeof(groups); i++)
		groups[i] = new ArrayList(sizeof(SavedWorldEntity));
	int candidates = g_SavedWorldEntityCount;
	char key[16];
	for (int i = 0; i < keys.Length; i++)
	{
		keys.GetKey(i, key, sizeof(key));
		SavedWorldEntity initial;
		if (!g_ObservedMechanisms.GetArray(key, initial, sizeof(initial)) || initial.hammerId <= 0 || initial.hammerId == bridgeHammerId)
			continue;
		MechanismKind kind = GetMechanismKind(initial.classname);
		int entity = LookupMechanism(live, key, initial.classname);
		SavedWorldEntity row;
		row.hammerId = initial.hammerId;
		row.propertyMask = WORLD_TYPED;
		strcopy(row.classname, sizeof(row.classname), initial.classname);
		int priority;
		if (entity == -1)
		{
			// A missing row is only meaningful after a positive observation
			// this round. Never infer deletion from a limit or duplicate ID.
			if (live.Size == 0 || live.ContainsKey(key) || !TracksRemoval(kind, row.classname))
				continue;
			row.propertyMask |= WORLD_REMOVED;
			priority = 0;
		}
		else
		{
			if (!CaptureMechanism(entity, kind, row))
				continue;
			priority = MechanismPriority(entity, kind, initial, row);
		}
		groups[priority].PushArray(row, sizeof(row));
		candidates++;
	}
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
	if (candidates > maximum)
		DebugMessage("地图机关按变化和类型优先级保存 %d/%d 项，可调整 lck_world_progress_limit。", g_SavedWorldEntityCount, candidates);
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
	char query[320];
	Format(query, sizeof(query), "SELECT hammer_id,classname,property_mask,p0,p1,p2,p3,p4,p5,p6,p7,p8,p9,p10,p11,x,y,z,pitch,yaw FROM world_entity_states WHERE match_id=%d AND seq=%d ORDER BY hammer_id", matchId, sequence);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		LogError("读取对局 %d 记录点 %d 的机关状态失败。", matchId, sequence);
		return;
	}
	StringMap live = IndexWorldMechanisms(false);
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
		if (row.Has(WorldPropBridge))
		{
			if (RestoreBridge(row))
				processed++;
			else
			{
				missing++;
				PrintToChatAll("\x04[存档]\x01大桥联动未能完整恢复，请用 !ck_world 检查当前阶段。");
			}
			continue;
		}
		char key[16];
		IntToString(row.hammerId, key, sizeof(key));
		int entity = LookupMechanism(live, key, row.classname);
		MechanismKind kind = GetMechanismKind(row.classname);
		if ((row.propertyMask & WORLD_REMOVED) != 0 && TracksRemoval(kind, row.classname))
		{
			if (entity != -1)
			{
				if (kind == MechanismButton)
					RestoreRemovedButton(entity, row.hammerId);
				else if (kind == MechanismNav)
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
		PrintToChatAll("\x04[存档]\x01该记录点没有新版机关数据，保留当前地图机关状态。");
}
