// Explicitly list the classes we can interpret. FindEntityByClassname also
// returns server-only entities that are outside the networked edict range.
enum MechanismKind
{
	MechanismNone,
	MechanismButton,
	MechanismBrushDoor,
	MechanismPropDoor,
	MechanismElevator,
	MechanismLinear,
	MechanismBranch,
	MechanismCounter,
	MechanismSwitch,
	MechanismBarrier,
	MechanismBreakable,
	MechanismNav,
	MechanismModel
}

static const char g_MechanismClasses[][] =
{
	"func_button", "func_rot_button", "func_button_timed",
	"func_elevator", "func_movelinear", "func_door", "func_door_rotating",
	"prop_door_rotating", "prop_door_rotating_checkpoint",
	"logic_branch", "math_counter", "logic_relay", "logic_timer",
	"trigger_once", "trigger_multiple", "trigger_finale", "trigger_hurt", "trigger_push",
	"point_prop_use_target", "weapon_scavenge_item_spawn",
	"func_brush", "func_playerinfected_clip", "func_clip_vphysics",
	"func_nav_blocker", "func_breakable", "prop_dynamic", "prop_dynamic_override"
};

MechanismKind GetMechanismKind(const char[] classname)
{
	if (StrEqual(classname, "func_button") || StrEqual(classname, "func_rot_button") || StrEqual(classname, "func_button_timed"))
		return MechanismButton;
	if (StrEqual(classname, "func_door") || StrEqual(classname, "func_door_rotating"))
		return MechanismBrushDoor;
	if (StrEqual(classname, "prop_door_rotating") || StrEqual(classname, "prop_door_rotating_checkpoint"))
		return MechanismPropDoor;
	if (StrEqual(classname, "func_elevator"))
		return MechanismElevator;
	if (StrEqual(classname, "func_movelinear"))
		return MechanismLinear;
	if (StrEqual(classname, "logic_branch"))
		return MechanismBranch;
	if (StrEqual(classname, "math_counter"))
		return MechanismCounter;
	if (StrEqual(classname, "logic_timer") || StrEqual(classname, "logic_relay") || StrContains(classname, "trigger_") == 0)
		return MechanismSwitch;
	if (StrEqual(classname, "point_prop_use_target") || StrEqual(classname, "weapon_scavenge_item_spawn"))
		return MechanismSwitch;
	if (StrEqual(classname, "func_brush") || StrEqual(classname, "func_playerinfected_clip") || StrEqual(classname, "func_clip_vphysics"))
		return MechanismBarrier;
	if (StrEqual(classname, "func_nav_blocker"))
		return MechanismNav;
	if (StrEqual(classname, "func_breakable"))
		return MechanismBreakable;
	if (StrEqual(classname, "prop_dynamic") || StrEqual(classname, "prop_dynamic_override"))
		return MechanismModel;
	return MechanismNone;
}

StringMap g_ObservedMechanisms;
StringMap g_FiredMechanismOutputs;
StringMap g_FiredMechanismOutputOrder;
StringMap g_FiredMechanismOutputDelay;
StringMap g_FiredMechanismOutputCount;
StringMap g_RestoreReplayedOutputs;
int g_MechanismOutputSequence;
float g_WorldPendingOutputUntil;
float g_RestoreWorldOutputUntil;
float g_RestoreWorldOutputCapUntil;

void ResetWorldTracking()
{
	delete g_ObservedMechanisms;
	g_ObservedMechanisms = new StringMap();
	delete g_FiredMechanismOutputs;
	g_FiredMechanismOutputs = new StringMap();
	delete g_FiredMechanismOutputOrder;
	g_FiredMechanismOutputOrder = new StringMap();
	delete g_FiredMechanismOutputDelay;
	g_FiredMechanismOutputDelay = new StringMap();
	delete g_FiredMechanismOutputCount;
	g_FiredMechanismOutputCount = new StringMap();
	g_MechanismOutputSequence = 0;
	g_GasCanPourCount = 0;
	g_RestoreGasCanPourTarget = 0;
	g_RestoreFinaleStage = 0;
	g_RestoreFinaleScavengeScore = 0;
	g_RestoreFinaleScavengeScoreIndex = 0;
	g_RestoreFinaleProgressFound = false;
	g_RestoreFinaleScavengeScoreFound = false;
	g_RestoreFinaleProgressApplied = false;
	g_RestoreGasCanEventReplay = false;
	delete g_SavedWorldEntities;
	g_SavedWorldEntities = null;
	g_SavedWorldEntityCount = 0;
	delete g_RestoreLiftExclusions;
}

void ResetWorldOutputRestore()
{
	delete g_RestoreReplayedOutputs;
	g_RestoreReplayedOutputs = new StringMap();
	g_RestoreWorldOutputUntil = 0.0;
	g_RestoreWorldOutputCapUntil = 0.0;
}

void ResetWorldOutputWindow()
{
	g_WorldPendingOutputUntil = 0.0;
}

public void OnTrackedMechanismOutput(const char[] output, int caller, int activator, float delay)
{
	if (!g_CvarEnabled.BoolValue || !g_CvarSaveWorldProgress.BoolValue || !IsValidEntity(caller))
		return;
	TrackPendingWorldOutput(delay);
	int hammerId;
	if (!ReadWorldInt(caller, "m_iHammerID", hammerId) || hammerId <= 0)
		return;
	char key[16];
	IntToString(hammerId, key, sizeof(key));
	if (g_ObservedMechanisms == null || g_FiredMechanismOutputs == null)
		return;
	char callerClass[64];
	if (!GetEntityClassname(caller, callerClass, sizeof(callerClass)))
		return;
	// A template may spawn and consume a control between two snapshots.
	// Track just the caller here, never rescan the map inside an output hook.
	if (!g_ObservedMechanisms.ContainsKey(key) && g_ObservedMechanisms.Size < MAX_TRACKED_ENTITIES)
	{
		SavedWorldEntity initial;
		initial.hammerId = hammerId;
		initial.propertyMask = WORLD_TYPED;
		strcopy(initial.classname, sizeof(initial.classname), callerClass);
		for (int axis = 0; axis < 3; axis++)
		{
			initial.origin[axis] = 0.0;
			initial.angles[axis] = 0.0;
		}
		for (int field = 0; field < WorldPropCount; field++)
			initial.properties[field] = 0;
		if (StrEqual(callerClass, "point_prop_use_target")
			|| StrEqual(callerClass, "weapon_scavenge_item_spawn"))
		{
			ReadWorldVector(caller, "m_vecOrigin", initial.origin);
			ReadWorldVector(caller, "m_angRotation", initial.angles);
		}
		g_ObservedMechanisms.SetArray(key, initial, sizeof(initial));
	}
	if (g_ObservedMechanisms.ContainsKey(key))
	{
		SavedWorldEntity observed;
		if (!g_ObservedMechanisms.GetArray(key, observed, sizeof(observed))
			|| observed.classname[0] == '\0' || !StrEqual(observed.classname, callerClass))
			return;
		g_MechanismOutputSequence++;
		if (g_MechanismOutputSequence <= 0)
			g_MechanismOutputSequence = 1;
		g_FiredMechanismOutputs.SetValue(key, true);
		g_FiredMechanismOutputOrder.SetValue(key, g_MechanismOutputSequence);
		int outputCount;
		g_FiredMechanismOutputCount.GetValue(key, outputCount);
		if (outputCount < 2147483647)
			outputCount++;
		g_FiredMechanismOutputCount.SetValue(key, outputCount);
		int delayMs = RoundToCeil((delay > 0.0 ? delay : 0.0) * 1000.0);
		int previousDelay;
		if (!g_FiredMechanismOutputDelay.GetValue(key, previousDelay) || delayMs > previousDelay)
			g_FiredMechanismOutputDelay.SetValue(key, delayMs);
		DebugMessage("捕获交互机关输出：%s，Hammer ID=%d，实体=%d，延迟=%.3f 秒。", output, hammerId, caller, delay);
	}
}

public void Event_GasCanPourCompleted(Event event, const char[] name, bool dontBroadcast)
{
	if (g_RestoreGasCanEventReplay)
		return;
	if (g_GasCanPourCount < 2147483647)
		g_GasCanPourCount++;
}

public void OnObservedMapOutput(const char[] output, int caller, int activator, float delay)
{
	if (!g_CvarEnabled.BoolValue || !g_CvarSaveWorldProgress.BoolValue)
		return;
	TrackPendingWorldOutput(delay);
}

void TrackPendingWorldOutput(float delay)
{
	float pendingUntil = GetGameTime() + (delay > 0.0 ? delay : 0.0);
	if (pendingUntil > g_WorldPendingOutputUntil)
		g_WorldPendingOutputUntil = pendingUntil;
}

void BeginWorldRound()
{
	ResetWorldTracking();
	ObserveWorldMechanisms();
}

bool WorldSendPropIs(int entity, const char[] property, PropFieldType expected)
{
	char netclass[64];
	PropFieldType type;
	return GetEntityNetClass(entity, netclass, sizeof(netclass))
		&& FindSendPropInfo(netclass, property, type) != -1 && type == expected;
}

bool ReadWorldInt(int entity, const char[] property, int &value)
{
	PropFieldType type;
	if (FindDataMapInfo(entity, property, type) != -1 && type == PropField_Integer)
	{
		value = GetEntProp(entity, Prop_Data, property);
		return true;
	}
	if (WorldSendPropIs(entity, property, PropField_Integer))
	{
		value = GetEntProp(entity, Prop_Send, property);
		return true;
	}
	return false;
}

bool WriteWorldInt(int entity, const char[] property, int value)
{
	PropFieldType type;
	if (FindDataMapInfo(entity, property, type) != -1 && type == PropField_Integer)
	{
		SetEntProp(entity, Prop_Data, property, value);
		return true;
	}
	if (WorldSendPropIs(entity, property, PropField_Integer))
	{
		SetEntProp(entity, Prop_Send, property, value);
		return true;
	}
	return false;
}

bool ReadWorldBool(int entity, const char[] property, int &value)
{
	if (HasEntProp(entity, Prop_Data, property))
	{
		value = GetEntProp(entity, Prop_Data, property);
		return true;
	}
	if (HasEntProp(entity, Prop_Send, property))
	{
		value = GetEntProp(entity, Prop_Send, property);
		return true;
	}
	return false;
}

#define COLLISION_NOT_SOLID 4

int CaptureCollisionState(int entity)
{
	int flags;
	if (!ReadWorldInt(entity, "m_usSolidFlags", flags))
		return 0;
	// Keep only the public solid/not-solid meaning. The engine's solid type,
	// collision group, physics object and partition links must stay engine-owned.
	return WORLD_COLLISION_PACKED | (flags & COLLISION_NOT_SOLID);
}

void RestoreCollisionState(int entity, int packed)
{
	bool notSolid = (packed & WORLD_COLLISION_PACKED) != 0
		? (packed & COLLISION_NOT_SOLID) != 0
		: packed == 0;
	int currentFlags;
	if (ReadWorldInt(entity, "m_usSolidFlags", currentFlags)
		&& ((currentFlags & COLLISION_NOT_SOLID) != 0) == notSolid)
		return;
	AcceptEntityInput(entity, notSolid ? "DisableCollision" : "EnableCollision");
}

bool ReadWorldVector(int entity, const char[] property, float output[3])
{
	PropFieldType type;
	if (FindDataMapInfo(entity, property, type) != -1 && type == PropField_Vector)
		GetEntPropVector(entity, Prop_Data, property, output);
	else if (WorldSendPropIs(entity, property, PropField_Vector))
		GetEntPropVector(entity, Prop_Send, property, output);
	else
		return false;
	return true;
}

void GetMechanismName(int entity, char[] name, int maxlength)
{
	name[0] = '\0';
	if (HasEntProp(entity, Prop_Data, "m_iName"))
		GetEntPropString(entity, Prop_Data, "m_iName", name, maxlength);
}

// Store entity references rather than indexes. Earlier inputs can destroy or
// replace another target. Duplicate Hammer IDs from templates are ambiguous.
int WorldReference(int entity)
{
	// SourceMod already returns a serialised reference for server-only entities.
	return entity < -1 ? entity : EntIndexToEntRef(entity);
}

int ResolveWorldReference(int ref)
{
	if (ref == INVALID_ENT_REFERENCE || !IsValidEntity(ref))
		return -1;
	int index = EntRefToEntIndex(ref);
	return index >= 0 && index < GetMaxEntities() ? index : ref;
}

StringMap IndexWorldMechanisms(bool observe)
{
	StringMap live = new StringMap();
	char key[16], name[128];
	for (int i = 0; i < sizeof(g_MechanismClasses); i++)
	{
		MechanismKind kind = GetMechanismKind(g_MechanismClasses[i]);
		int entity = -1;
		while ((entity = FindEntityByClassname(entity, g_MechanismClasses[i])) != -1)
		{
			int hammerId;
			if (!ReadWorldInt(entity, "m_iHammerID", hammerId) || hammerId <= 0)
				continue;
			GetMechanismName(entity, name, sizeof(name));
			if (name[0] == '\0' && (kind == MechanismModel || kind == MechanismBreakable))
				continue;

			IntToString(hammerId, key, sizeof(key));
			SavedWorldEntity initial;
			if (!live.SetValue(key, WorldReference(entity), false))
			{
				live.SetValue(key, INVALID_ENT_REFERENCE);
				if (observe && (g_ObservedMechanisms.ContainsKey(key) || g_ObservedMechanisms.Size < MAX_TRACKED_ENTITIES))
				{
					initial.classname[0] = '\0';
					initial.hammerId = 0;
					initial.propertyMask = 0;
					for (int axis = 0; axis < 3; axis++)
					{
						initial.origin[axis] = 0.0;
						initial.angles[axis] = 0.0;
					}
					for (int field = 0; field < WorldPropCount; field++)
						initial.properties[field] = 0;
					g_ObservedMechanisms.SetArray(key, initial, sizeof(initial));
				}
				continue;
			}
			if (observe && !g_ObservedMechanisms.ContainsKey(key))
			{
				if (g_ObservedMechanisms.Size >= MAX_TRACKED_ENTITIES)
					continue;
				initial.hammerId = hammerId;
				initial.propertyMask = WORLD_TYPED;
				strcopy(initial.classname, sizeof(initial.classname), g_MechanismClasses[i]);
				CaptureMechanism(entity, kind, initial);
				g_ObservedMechanisms.SetArray(key, initial, sizeof(initial));
			}
		}
	}
	return live;
}

void ObserveWorldMechanisms()
{
	if (!g_CvarEnabled.BoolValue || !g_CvarSaveWorldProgress.BoolValue || g_CvarWorldProgressLimit.IntValue == 0)
		return;
	StringMap live = IndexWorldMechanisms(true);
	delete live;
}

int LookupMechanism(StringMap live, const char[] key, const char[] classname)
{
	int ref;
	if (!live.GetValue(key, ref) || ref == INVALID_ENT_REFERENCE)
		return -1;
	int entity = ResolveWorldReference(ref);
	if (entity == -1)
		return -1;
	char actual[64];
	GetEntityClassname(entity, actual, sizeof(actual));
	return StrEqual(actual, classname) ? entity : -1;
}
