// CBaseToggle uses AT_TOP=0, AT_BOTTOM=1, GOING_UP=2, GOING_DOWN=3.
// Prop doors use CLOSED=0, OPENING=1, OPEN=2, CLOSING=3, AJAR=4.
#define WORLD_AT_TOP 0
#define WORLD_AT_BOTTOM 1
#define WORLD_GOING_UP 2
#define WORLD_GOING_DOWN 3

bool ReadMechanismDisabled(int entity, int &value)
{
	char classname[64];
	if (GetEntityClassname(entity, classname, sizeof(classname)))
	{
		if (StrEqual(classname, "trigger_finale"))
			return ReadWorldBool(entity, "m_bDisabled", value);
		// CFuncBrush leaves m_iDisabled at StartDisabled after TurnOn. Its
		// effective state is the visibility flag, which TurnOn/TurnOff update.
		if (StrEqual(classname, "func_brush") || StrEqual(classname, "func_playerinfected_clip"))
		{
			int effects;
			if (ReadWorldInt(entity, "m_fEffects", effects))
			{
				value = (effects & 32) != 0;
				return true;
			}
		}
		// CFuncVPhysicsClip's Enable/Disable inputs update this field and its
		// VPhysics object together.
		if (StrEqual(classname, "func_clip_vphysics"))
			return ReadWorldInt(entity, "m_bDisabled", value);
	}
	return ReadWorldInt(entity, "m_bDisabled", value) || ReadWorldInt(entity, "m_iDisabled", value);
}

bool ReadTravel(int entity, bool elevator, float &fraction, int &direction)
{
	float start[3], end[3], position[3], path[3], offset[3], velocity[3];
	if (!ReadWorldVector(entity, "m_vecOrigin", position))
		return false;
	if (elevator)
	{
		if (!ReadWorldVector(entity, "m_bottomFloorPosition", start) || !ReadWorldVector(entity, "m_topFloorPosition", end))
			return false;
		// The floor markers do not have to be on the shaft centerline.
		start[0] = end[0] = position[0];
		start[1] = end[1] = position[1];
	}
	else if (!ReadWorldVector(entity, "m_vecPosition1", start) || !ReadWorldVector(entity, "m_vecPosition2", end))
		return false;
	MakeVectorFromPoints(start, end, path);
	MakeVectorFromPoints(start, position, offset);
	float lengthSquared = GetVectorDotProduct(path, path);
	if (lengthSquared < 0.01)
		return false;
	fraction = GetVectorDotProduct(offset, path) / lengthSquared;
	if (fraction < 0.0)
		fraction = 0.0;
	else if (fraction > 1.0)
		fraction = 1.0;
	direction = 0;
	if (ReadWorldVector(entity, "m_vecAbsVelocity", velocity))
	{
		float speed = GetVectorDotProduct(velocity, path);
		if (FloatAbs(speed) > 0.1)
			direction = speed > 0.0 ? 1 : -1;
	}
	return true;
}

bool ReadCounterValue(int entity, float &value)
{
	// CMathCounter initializes its OutValue output as a float.
	PropFieldType type;
	if (FindDataMapInfo(entity, "m_OutValue", type) == -1 || (type != PropField_Float && type != PropField_Variant))
		return false;
	value = GetEntPropFloat(entity, Prop_Data, "m_OutValue");
	return true;
}

bool CaptureMechanism(int entity, MechanismKind kind, SavedWorldEntity row)
{
	int value;
	if (StrEqual(row.classname, "trigger_finale"))
	{
		if (ReadWorldInt(entity, "m_triggerState", value))
			row.Set(WorldPropBranch, value);
		if (ReadWorldBool(entity, "m_bDisabled", value))
			row.Set(WorldPropDisabled, value);
	}
	if (StrEqual(row.classname, "point_prop_use_target")
		|| StrEqual(row.classname, "weapon_scavenge_item_spawn"))
	{
		ReadWorldVector(entity, "m_vecOrigin", row.origin);
		ReadWorldVector(entity, "m_angRotation", row.angles);
	}
	if (kind == MechanismButton || kind == MechanismBrushDoor || kind == MechanismPropDoor)
	{
		ReadWorldVector(entity, "m_vecOrigin", row.origin);
		ReadWorldVector(entity, "m_angRotation", row.angles);
		if (ReadWorldInt(entity, "m_bLocked", value))
			row.Set(WorldPropLocked, value);
		if (kind == MechanismPropDoor)
		{
			if (ReadWorldInt(entity, "m_eDoorState", value))
				row.Set(WorldPropDoorState, value);
		}
		else if (ReadWorldInt(entity, "m_toggle_state", value))
		{
			row.Set(WorldPropToggleState, value);
			if (kind == MechanismButton)
			{
				ReadWorldVector(entity, "m_vecOrigin", row.origin);
				ReadWorldVector(entity, "m_angRotation", row.angles);
			}
		}
	}
	if (kind == MechanismSwitch || kind == MechanismBarrier || kind == MechanismCounter || kind == MechanismButton || kind == MechanismNav)
	{
		if (ReadMechanismDisabled(entity, value))
			row.Set(WorldPropDisabled, value);
	}
	if (kind == MechanismCounter)
	{
		float counter;
		if (ReadCounterValue(entity, counter))
			row.Set(WorldPropCounter, view_as<int>(counter));
	}
	if (kind == MechanismBranch && ReadWorldInt(entity, "m_bInValue", value))
		row.Set(WorldPropBranch, value);

	if (kind == MechanismElevator || kind == MechanismLinear)
	{
		float fraction;
		int direction;
		if (ReadTravel(entity, kind == MechanismElevator, fraction, direction))
		{
			row.Set(WorldPropFraction, RoundToNearest(fraction * 10000.0));
			row.Set(WorldPropDirection, direction);
			ReadWorldVector(entity, "m_vecOrigin", row.origin);
			if (kind == MechanismElevator)
				CaptureLiftDestination(entity, row);
		}
	}
	if (kind == MechanismBreakable && ReadWorldInt(entity, "m_iHealth", value) && value > 0)
		row.Set(WorldPropHealth, value);
	if (kind == MechanismModel)
	{
		if (ReadWorldInt(entity, "m_fEffects", value))
			row.Set(WorldPropDisabled, (value & 32) != 0); // EF_NODRAW
		int collision = CaptureCollisionState(entity);
		if (collision != 0)
			row.Set(WorldPropCollision, collision);
	}
	return row.propertyMask != WORLD_TYPED;
}

void SetMechanismLock(int entity, bool lock)
{
	int current;
	if (ReadWorldInt(entity, "m_bLocked", current) && (current != 0) != lock)
		AcceptEntityInput(entity, lock ? "Lock" : "Unlock");
}

void RestoreDoorState(int entity, MechanismKind kind, SavedWorldEntity row)
{
	int current;
	if (kind == MechanismBrushDoor && row.Has(WorldPropToggleState) && ReadWorldInt(entity, "m_toggle_state", current))
	{
		int target = row.properties[WorldPropToggleState];
		if (target == WORLD_GOING_UP || target == WORLD_GOING_DOWN)
		{
			// Resume from a stable endpoint instead of leaving a door with a
			// moving state but no engine movement callback after a chapter reload.
			float first[3], second[3];
			bool haveEnds = ReadWorldVector(entity, "m_vecPosition1", first)
				&& ReadWorldVector(entity, "m_vecPosition2", second);
			if (haveEnds)
			{
				row.origin = target == WORLD_GOING_UP ? second : first;
				row.Set(WorldPropToggleState, target == WORLD_GOING_UP ? WORLD_AT_TOP : WORLD_AT_BOTTOM);
			}
			else
				row.Set(WorldPropToggleState, target == WORLD_GOING_UP ? WORLD_AT_TOP : WORLD_AT_BOTTOM);
			target = row.properties[WorldPropToggleState];
		}
		if (target == WORLD_AT_TOP || target == WORLD_AT_BOTTOM)
		{
			// Replaying Open/Close also fires map outputs and can toggle dependent
			// doors a second time. Restore the recorded terminal state and transform
			// without re-running the map's interaction graph.
			WriteWorldInt(entity, "m_toggle_state", target);
			TeleportSavedMechanismPosition(entity, row);
			RestoreLinkedAreaPortals(entity, target == WORLD_AT_TOP);
			DebugMessage("机关门 %d 状态 %d → %d，已恢复最终状态且未重放地图输出。", entity, current, target);
		}
	}
	if (kind == MechanismPropDoor && row.Has(WorldPropDoorState) && ReadWorldInt(entity, "m_eDoorState", current))
	{
		int target = row.properties[WorldPropDoorState];
		if (target >= 0 && target <= 4)
		{
			// Prop-door inputs emit OnOpen/OnClose immediately. Keep the model's
			// saved angle and state without firing another map transition.
			int stableTarget = target == 1 ? 2 : (target == 3 ? 0 : target);
			WriteWorldInt(entity, "m_eDoorState", stableTarget);
			TeleportSavedMechanismPosition(entity, row);
			DebugMessage("实体门 %d 状态 %d → %d，已恢复最终状态且未重放地图输出。", entity, current, stableTarget);
		}
	}
	if (IsValidEntity(entity) && row.Has(WorldPropLocked))
		SetMechanismLock(entity, row.properties[WorldPropLocked] != 0);
}

void RestoreLinkedAreaPortals(int door, bool open)
{
	char doorName[128];
	GetMechanismName(door, doorName, sizeof(doorName));
	if (doorName[0] == '\0')
		return;
	int portal = -1;
	char target[128];
	while ((portal = FindEntityByClassname(portal, "func_areaportal")) != -1)
	{
		if (!HasEntProp(portal, Prop_Data, "m_target"))
			continue;
		GetEntPropString(portal, Prop_Data, "m_target", target, sizeof(target));
		if (StrEqual(target, doorName))
			AcceptEntityInput(portal, open ? "Open" : "Close");
	}
}

void RestoreButtonState(int entity, SavedWorldEntity row)
{
	int current, flags = 0;
	if (!row.Has(WorldPropToggleState) || !ReadWorldInt(entity, "m_toggle_state", current))
	{
		if (row.Has(WorldPropLocked))
			SetMechanismLock(entity, row.properties[WorldPropLocked] != 0);
		return;
	}
	int target = row.properties[WorldPropToggleState];
	if (row.Has(WorldPropLocked))
		SetMechanismLock(entity, row.properties[WorldPropLocked] != 0);
	if (target == current || target < 0 || target > WORLD_AT_BOTTOM || current > WORLD_AT_BOTTOM)
		return;
	ReadWorldInt(entity, "m_spawnflags", flags);
	if (IsValidEntity(entity))
		WriteWorldInt(entity, "m_toggle_state", target);
	DebugMessage("按钮 %d 状态 %d → %d，已直接校正。", entity, current, target);
	if (!IsValidEntity(entity))
		return;
	int parent = HasEntProp(entity, Prop_Data, "m_hMoveParent") ? GetEntPropEnt(entity, Prop_Data, "m_hMoveParent") : -1;
	if (parent == -1 && (flags & 1) == 0)
	{
		float endpoint[3];
		if (StrEqual(row.classname, "func_rot_button"))
		{
			if (ReadWorldVector(entity, target == WORLD_AT_TOP ? "m_vecAngle2" : "m_vecAngle1", endpoint))
				TeleportEntity(entity, NULL_VECTOR, endpoint, NULL_VECTOR);
		}
		else if (ReadWorldVector(entity, target == WORLD_AT_TOP ? "m_vecPosition2" : "m_vecPosition1", endpoint))
			TeleportEntity(entity, endpoint, NULL_VECTOR, NULL_VECTOR);
	}
}

void RestoreTravel(int entity, bool elevator, SavedWorldEntity row)
{
	float current;
	int speed;
	if (!row.Has(WorldPropFraction) || !ReadTravel(entity, elevator, current, speed))
		return;
	float target = float(row.properties[WorldPropFraction]) / 10000.0;
	if (target < 0.0 || target > 1.0)
		return;
	// A direct move is stable across repeated restore passes and cannot fire a
	// map output that sends the mechanism back in the opposite direction.
	if (HasSavedMechanismPosition(row))
	{
		float stopped[3] = {0.0, 0.0, 0.0};
		TeleportEntity(entity, row.origin, NULL_VECTOR, stopped);
		return;
	}
	if (elevator)
	{
		// Named intermediate floors are map-specific. Use an endpoint only
		// when it was reached or the saved direction identifies it.
		int direction = row.properties[WorldPropDirection];
		if (direction == 0 && target > 0.001 && target < 0.999)
			return;
		bool top = direction != 0 ? direction > 0 : target >= 0.999;
		if (speed == 0 && (top ? current >= 0.999 : current <= 0.001))
			return;
		SetVariantString(top ? "top" : "bottom");
		AcceptEntityInput(entity, "MoveToFloor");
	}
	else if (FloatAbs(current - target) > 0.0001 || speed != 0)
	{
		SetVariantFloat(target);
		AcceptEntityInput(entity, "SetPosition");
	}
}

bool HasSavedMechanismPosition(SavedWorldEntity row)
{
	return FloatAbs(row.origin[0]) > 0.01 || FloatAbs(row.origin[1]) > 0.01 || FloatAbs(row.origin[2]) > 0.01;
}

void TeleportSavedMechanismPosition(int entity, SavedWorldEntity row)
{
	if (!HasSavedMechanismPosition(row))
		return;
	float stopped[3] = {0.0, 0.0, 0.0};
	TeleportEntity(entity, row.origin, row.angles, stopped);
}

void RestoreMechanism(int entity, MechanismKind kind, SavedWorldEntity row)
{
	int value;
	if (kind == MechanismBrushDoor || kind == MechanismPropDoor)
	{
		RestoreDoorState(entity, kind, row);
		return;
	}
	if (kind == MechanismButton)
		RestoreButtonState(entity, row);
	if (kind == MechanismElevator || kind == MechanismLinear)
		RestoreTravel(entity, kind == MechanismElevator, row);
	if (kind == MechanismBranch && row.Has(WorldPropBranch) && ReadWorldInt(entity, "m_bInValue", value) && value != row.properties[WorldPropBranch])
	{
		SetVariantInt(row.properties[WorldPropBranch]);
		AcceptEntityInput(entity, "SetValue");
		DebugMessage("逻辑分支 %d 已恢复为 %d，未重放地图输出。", entity, row.properties[WorldPropBranch]);
	}
	if (StrEqual(row.classname, "trigger_finale") && row.Has(WorldPropBranch))
	{
		int target = row.properties[WorldPropBranch];
		// The delayed callbacks and the player handle are not serialised. Resume
		// either delay at the ready-to-use state so the map can run its normal flow.
		if (target == 1)
			target = 2;
		else if (target == 3)
			target = 2;
		if (ReadWorldInt(entity, "m_triggerState", value) && value != target
			&& WriteWorldInt(entity, "m_triggerState", target))
			DebugMessage("终章触发器 %d 状态 %d → %d，已恢复为稳定阶段。", entity, value, target);
	}
	if (kind == MechanismCounter && row.Has(WorldPropCounter))
	{
		float current;
		float target = view_as<float>(row.properties[WorldPropCounter]);
		if (ReadCounterValue(entity, current) && current != target)
		{
			int disabled;
			bool wasDisabled = ReadMechanismDisabled(entity, disabled) && disabled != 0;
			if (wasDisabled)
				AcceptEntityInput(entity, "Enable");
			SetVariantFloat(target);
			// SetValueNoFire updates the stored value without firing outputs that
			// could replay an already completed map interaction.
			AcceptEntityInput(entity, "SetValueNoFire");
			if (wasDisabled)
				AcceptEntityInput(entity, "Disable");
			DebugMessage("逻辑计数器 %d 已恢复数值 %.1f，未重放地图输出。", entity, target);
		}
	}
	if (kind == MechanismBreakable && row.Has(WorldPropHealth) && row.properties[WorldPropHealth] > 0)
		SetEntProp(entity, Prop_Data, "m_iHealth", row.properties[WorldPropHealth]);
	if (kind == MechanismModel)
	{
		if (row.Has(WorldPropDisabled) && ReadWorldInt(entity, "m_fEffects", value))
		{
			bool currentHidden = (value & 32) != 0;
			bool targetHidden = row.properties[WorldPropDisabled] != 0;
			if (currentHidden != targetHidden)
				AcceptEntityInput(entity, targetHidden ? "TurnOff" : "TurnOn");
		}
		if (row.Has(WorldPropCollision))
			RestoreCollisionState(entity, row.properties[WorldPropCollision]);
		return;
	}
	if (row.Has(WorldPropDisabled))
	{
		int disabled = row.properties[WorldPropDisabled];
		int currentDisabled;
		bool haveCurrentDisabled = ReadMechanismDisabled(entity, currentDisabled);
		if (!haveCurrentDisabled || currentDisabled != disabled)
		{
			if (kind == MechanismNav)
				AcceptEntityInput(entity, disabled ? "UnblockNav" : "BlockNav");
			else
				AcceptEntityInput(entity, disabled ? "Disable" : "Enable");
			DebugMessage("机关 %d 禁用状态 %d → %d，已通过实体输入恢复。", entity, haveCurrentDisabled ? currentDisabled : -1, disabled);
		}
	}
}
