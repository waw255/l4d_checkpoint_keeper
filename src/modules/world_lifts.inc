// Online checkpoint slots inside a passenger lift are mapped relative to the
// actual platform origin after chapter reload, before any inputs are replayed.
int g_RestorePointLift[MAXPLAYERS + 1];
int g_RestoreClientLift[MAXPLAYERS + 1];

void CaptureLiftDestination(int entity, SavedWorldEntity row)
{
	// CFuncElevator::PhysicsSimulate changes Z directly. Its absolute
	// velocity can remain zero for the entire ride.
	if (!WorldSendPropIs(entity, "m_isMoving", PropField_Integer)
		|| !WorldSendPropIs(entity, "m_destinationFloorPosition", PropField_Float))
		return;
	float destination = row.origin[2];
	int direction;
	if (GetEntProp(entity, Prop_Send, "m_isMoving") != 0)
	{
		destination = GetEntPropFloat(entity, Prop_Send, "m_destinationFloorPosition");
		float from = row.origin[2];
		if (WorldSendPropIs(entity, "m_movementStartZ", PropField_Float))
			from = GetEntPropFloat(entity, Prop_Send, "m_movementStartZ");
		if (FloatAbs(destination - from) > 0.01)
			direction = destination > from ? 1 : -1;
	}
	row.Set(WorldPropDirection, direction);
	row.Set(WorldPropLiftTargetZ, view_as<int>(destination));
}

// A moving car often has no nav area. Check the actual brush floor and headroom.
static bool FindLiftLanding(int platform, const float start[3], const float delta[3], float landing[3])
{
	static const float mins[3] = {-16.0, -16.0, 0.0};
	static const float maxs[3] = {16.0, 16.0, 72.0};
	for (int attempt = 0; attempt < 3; attempt++)
	{
		float from[3], to[3], normal[3];
		float scale = 1.0 - float(attempt) * 0.5;
		from[0] = start[0] + delta[0] * scale;
		from[1] = start[1] + delta[1] * scale;
		from[2] = start[2] + delta[2] + 8.0;
		to = from;
		to[2] -= 80.0;
		Handle trace = TR_TraceHullFilterEx(from, to, mins, maxs, MASK_PLAYERSOLID, TraceIgnoreClients);
		bool clear = TR_DidHit(trace) && !TR_StartSolid(trace) && !TR_AllSolid(trace);
		if (clear)
		{
			int floor = TR_GetEntityIndex(trace);
			TR_GetPlaneNormal(trace, normal);
			clear = normal[2] >= 0.7 && (floor == platform || IsLiftAssemblyChild(floor, platform));
			TR_GetEndPosition(landing, trace);
		}
		delete trace;
		if (clear)
		{
			landing[2] += 1.0;
			return true;
		}
	}
	return false;
}

// Only the initial pass maps riders. The later verification passes reuse
// the exclusion set and never stop an elevator the players have restarted.
void FindOccupiedPassengerLifts(DBResultSet rows, StringMap live)
{
	while (rows.FetchRow())
	{
		char classname[64];
		rows.FetchString(1, classname, sizeof(classname));
		if (GetMechanismKind(classname) != MechanismElevator
			|| (rows.FetchInt(2) & (WORLD_TYPED | WORLD_REMOVED)) != WORLD_TYPED)
			continue;
		int hammerId = rows.FetchInt(0);
		char key[16];
		IntToString(hammerId, key, sizeof(key));
		int platform = LookupMechanism(live, key, classname);
		float start[3], mins[3], maxs[3], saved[3];
		if (platform == -1 || !ReadWorldVector(platform, "m_vecOrigin", start)
			|| !ReadWorldVector(platform, "m_vecMins", mins)
			|| !ReadWorldVector(platform, "m_vecMaxs", maxs))
			continue;
		// The saved origin and rider positions must use the same coordinate space.
		if (HasEntProp(platform, Prop_Data, "m_hMoveParent")
			&& GetEntPropEnt(platform, Prop_Data, "m_hMoveParent") != -1)
			continue;
		for (int axis = 0; axis < 3; axis++)
			saved[axis] = rows.FetchFloat(WorldPropCount + 3 + axis);

		int riders;
		for (int slot = 0; slot < g_RestorePointCount; slot++)
		{
			if (!g_RestorePointAlive[slot] || g_RestorePointLift[slot] != 0)
				continue;
			float delta[3];
			MakeVectorFromPoints(saved, g_RestorePointOrigins[slot], delta);
			if (delta[0] < mins[0] || delta[0] > maxs[0]
				|| delta[1] < mins[1] || delta[1] > maxs[1]
				|| delta[2] < mins[2] - 2.0 || delta[2] > maxs[2] + 64.0)
				continue;
			float landing[3];
			if (!FindLiftLanding(platform, start, delta, landing))
			{
				DebugMessage("电梯 Hammer ID=%d 未找到可站立的轿厢地板，改用常规落点校验。", hammerId);
				continue;
			}
			if (riders == 0 && !CollectPassengerLiftGroup(platform, hammerId, g_RestoreLiftExclusions))
				break;
			g_RestorePointLift[slot] = WorldReference(platform);
			g_RestorePointOrigins[slot] = landing;
			riders++;
		}
		if (riders > 0)
			DebugMessage("乘客电梯 Hammer ID=%d，平台高度 %.1f → %.1f，乘客 %d 名，保留地图初始机关，等待玩家操作。", hammerId, saved[2], start[2], riders);
	}
}

bool LandLiftPassenger(int client, int slot)
{
	if (g_RestorePointLift[slot] == 0 || ResolveWorldReference(g_RestorePointLift[slot]) == -1)
		return false;
	float stopped[3] = {0.0, 0.0, 0.0};
	TeleportEntity(client, g_RestorePointOrigins[slot], g_RestorePointAngles[slot], stopped);
	g_RestoreClientLift[client] = g_RestorePointLift[slot];
	return true;
}
