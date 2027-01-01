// These values belong to the selected checkpoint's online landing slots.
// No live player, moving parent or velocity is carried across map loads.
int g_RestorePointLift[MAXPLAYERS + 1];
float g_RestoreLiftEndZ[MAXPLAYERS + 1];
bool g_RestorePositionOnLift[MAXPLAYERS + 1];

void CaptureLiftDestination(int entity, SavedWorldEntity row)
{
	// CFuncElevator::PhysicsSimulate changes Z directly. Its absolute
	// velocity can remain zero for the entire ride.
	if (!HasEntProp(entity, Prop_Send, "m_isMoving")
		|| !HasEntProp(entity, Prop_Send, "m_destinationFloorPosition"))
		return;
	float destination = row.origin[2];
	int direction;
	if (GetEntProp(entity, Prop_Send, "m_isMoving") != 0)
	{
		destination = GetEntPropFloat(entity, Prop_Send, "m_destinationFloorPosition");
		float from = row.origin[2];
		if (HasEntProp(entity, Prop_Send, "m_movementStartZ"))
			from = GetEntPropFloat(entity, Prop_Send, "m_movementStartZ");
		if (FloatAbs(destination - from) > 0.01)
			direction = destination > from ? 1 : -1;
	}
	row.Set(WorldPropDirection, direction);
	row.Set(WorldPropLiftTargetZ, view_as<int>(destination));
}

static int FindLiftFloor(const float position[3], float tolerance, float &height)
{
	int floor = -1, best = -1;
	float point[3];
	while ((floor = FindEntityByClassname(floor, "info_elevator_floor")) != -1)
	{
		if (!ReadWorldVector(floor, "m_vecOrigin", point)
			|| FloatAbs(point[0] - position[0]) > 96.0 || FloatAbs(point[1] - position[1]) > 96.0)
			continue;
		float distance = FloatAbs(point[2] - position[2]);
		if (distance <= tolerance)
		{
			tolerance = distance;
			height = point[2];
			best = floor;
		}
	}
	return best;
}

static float LiftFloorFlow(const float point[3])
{
	Address area = view_as<Address>(L4D_GetNearestNavArea(point, 256.0, false, false, false, 2));
	if (area == Address_Null)
		return -1.0;
	float flow = L4D2Direct_GetTerrorNavAreaFlow(area);
	return flow >= 0.0 && flow < 100000000.0 ? flow : -1.0;
}

static bool LiftDestination(int entity, bool elevator, SavedWorldEntity row, float &height)
{
	float first[3], last[3];
	if (!ReadWorldVector(entity, elevator ? "m_bottomFloorPosition" : "m_vecPosition1", first)
		|| !ReadWorldVector(entity, elevator ? "m_topFloorPosition" : "m_vecPosition2", last))
		return false;
	int direction = row.properties[WorldPropDirection];
	if (!elevator)
	{
		// Exclude sliding doors, diagonal tracks and stationary platforms.
		if (!direction || FloatAbs(last[2] - first[2]) < 32.0
			|| FloatAbs(last[0] - first[0]) > 0.5 || FloatAbs(last[1] - first[1]) > 0.5)
			return false;
		height = direction > 0 ? last[2] : first[2];
		return true;
	}
	if (row.Has(WorldPropLiftTargetZ))
	{
		height = view_as<float>(row.properties[WorldPropLiftTargetZ]);
		return direction != 0 && FloatAbs(height) < 32768.0
			&& (height - row.origin[2]) * float(direction) >= -0.5;
	}

	// Older rows may have recorded no velocity. Only infer the forward
	// floor for an occupied lift well away from every known stop.
	if (!direction)
	{
		float unused;
		if (row.origin[2] <= first[2] + 8.0 || row.origin[2] >= last[2] - 8.0
			|| FindLiftFloor(row.origin, 2.0, unused) != -1)
			return false;
		first[0] = last[0] = row.origin[0];
		first[1] = last[1] = row.origin[1];
		if (GetFeatureStatus(FeatureType_Native, "L4D2Direct_GetTerrorNavAreaFlow") == FeatureStatus_Available)
		{
			float low = LiftFloorFlow(first);
			float high = LiftFloorFlow(last);
			if (low >= 0.0 && high >= 0.0 && FloatAbs(high - low) > 1.0)
				direction = high > low ? 1 : -1;
		}
		if (!direction)
		{
			float initial[3];
			if (!ReadWorldVector(entity, "m_vecOrigin", initial) || FloatAbs(initial[2] - row.origin[2]) < 1.0)
				return false;
			direction = row.origin[2] > initial[2] ? 1 : -1;
		}
		DebugMessage("旧电梯记录 %d 缺少方向，估算为%s。", row.hammerId, direction > 0 ? "上行" : "下行");
	}
	float marker[3];
	marker = row.origin;
	height = marker[2] = direction > 0 ? last[2] : first[2];
	FindLiftFloor(marker, 48.0, height);
	return true;
}

static int LiftSlotForReference(int ref)
{
	for (int slot = 0; slot < g_RestorePointCount; slot++)
		if (g_RestorePointLift[slot] == ref)
			return slot;
	return -1;
}

static void PlaceLift(int entity, bool elevator, const float target[3])
{
	if (elevator && HasEntProp(entity, Prop_Send, "m_isMoving"))
		SetEntProp(entity, Prop_Send, "m_isMoving", 0);
	float stopped[3];
	TeleportEntity(entity, target, NULL_VECTOR, stopped);
}

bool RestoreOccupiedLift(int entity, bool elevator, SavedWorldEntity row)
{
	if (entity <= MaxClients || !row.Has(WorldPropDirection)
		|| GetEntPropEnt(entity, Prop_Data, "m_hMoveParent") != -1)
		return false;
	int ref = EntIndexToEntRef(entity);
	float target[3];
	target = row.origin;
	if (!g_RestoreInProgress)
	{
		// A replayed button may issue a delayed MoveToFloor. Do not rewind
		// passengers or the lift to the middle of the shaft on either pass.
		int slot = LiftSlotForReference(ref);
		if (slot == -1)
			return false;
		target[2] = g_RestoreLiftEndZ[slot];
		PlaceLift(entity, elevator, target);
		return true;
	}

	float mins[3], maxs[3];
	if (!ReadWorldVector(entity, "m_vecMins", mins) || !ReadWorldVector(entity, "m_vecMaxs", maxs))
		return false;
	int riders;
	for (int slot = 0; slot < g_RestorePointCount; slot++)
	{
		if (g_RestorePointLift[slot] != 0)
			continue;
		float delta[3];
		MakeVectorFromPoints(row.origin, g_RestorePointOrigins[slot], delta);
		if (delta[0] < mins[0] || delta[0] > maxs[0] || delta[1] < mins[1] || delta[1] > maxs[1]
			|| delta[2] < mins[2] - 4.0 || delta[2] > maxs[2] + 64.0)
			continue;
		if (!riders && !LiftDestination(entity, elevator, row, target[2]))
			return false;
		g_RestorePointLift[slot] = ref;
		g_RestoreLiftEndZ[slot] = target[2];
		g_RestorePointOrigins[slot][2] = target[2] + delta[2];
		riders++;
	}
	if (!riders)
		return false;
	PlaceLift(entity, elevator, target);
	DebugMessage("电梯 %d 直达终点，高度 %.1f → %.1f，乘客落点 %d 个。", row.hammerId, row.origin[2], target[2], riders);
	return true;
}

// Door and clip snapshots still describe the moving state. Let the map run
// its arrival logic once per occupied lift after the last world correction.
void FinishLiftArrivals()
{
	for (int slot = 0; slot < g_RestorePointCount; slot++)
	{
		int ref = g_RestorePointLift[slot];
		if (!ref || LiftSlotForReference(ref) != slot)
			continue;
		int entity = EntRefToEntIndex(ref);
		if (entity > MaxClients)
			FireLiftArrival(entity, g_RestoreLiftEndZ[slot]);
	}
}

static void FireLiftArrival(int entity, float targetZ)
{
	float position[3], first[3], last[3];
	if (!ReadWorldVector(entity, "m_vecOrigin", position) || FloatAbs(position[2] - targetZ) > 0.5)
		return;
	if (ReadWorldVector(entity, "m_bottomFloorPosition", first) && ReadWorldVector(entity, "m_topFloorPosition", last))
	{
		if (position[2] >= last[2] - 0.1)
			FireEntityOutput(entity, "OnReachedTop", entity);
		else if (position[2] <= first[2] + 0.1)
			FireEntityOutput(entity, "OnReachedBottom", entity);
		else
		{
			float height;
			int floor = FindLiftFloor(position, 0.5, height);
			if (floor != -1)
				FireEntityOutput(floor, "OnReachedFloor", entity);
		}
	}
	else if (ReadWorldVector(entity, "m_vecPosition2", last))
		FireEntityOutput(entity, FloatAbs(position[2] - last[2]) < 0.5 ? "OnFullyOpen" : "OnFullyClosed", entity);
}

static bool TraceLiftLanding(const float requested[3], float landing[3])
{
	static const float mins[3] = {-16.0, -16.0, 0.0};
	static const float maxs[3] = {16.0, 16.0, 72.0};
	float start[3], end[3], normal[3];
	start = requested;
	end = requested;
	start[2] += 12.0;
	end[2] -= 72.0;
	Handle trace = TR_TraceHullFilterEx(start, end, mins, maxs, MASK_PLAYERSOLID, TraceIgnoreClients);
	bool valid = TR_DidHit(trace) && !TR_StartSolid(trace) && !TR_AllSolid(trace);
	if (valid)
	{
		TR_GetPlaneNormal(trace, normal);
		TR_GetEndPosition(landing, trace);
		valid = normal[2] >= 0.7;
	}
	delete trace;
	return valid;
}

bool LandLiftPassenger(int client, int slot)
{
	if (g_RestorePointLift[slot] == 0)
		return false;
	int entity = EntRefToEntIndex(g_RestorePointLift[slot]);
	float center[3], landing[3];
	if (entity <= MaxClients || !ReadWorldVector(entity, "m_vecOrigin", center))
		return false;
	center[2] = g_RestorePointOrigins[slot][2];
	if (!TraceLiftLanding(g_RestorePointOrigins[slot], landing) && !TraceLiftLanding(center, landing))
	{
		DebugMessage("电梯终点没有足够站立空间，玩家 %N 改用终点附近的导航。", client);
		return false;
	}
	float stopped[3];
	landing[2] += 1.0;
	TeleportEntity(client, landing, g_RestorePointAngles[slot], stopped);
	g_RestorePositionOnLift[client] = true;
	return true;
}
