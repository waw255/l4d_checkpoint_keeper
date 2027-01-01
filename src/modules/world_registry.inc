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

void ResetWorldTracking()
{
	delete g_ObservedMechanisms;
	g_ObservedMechanisms = new StringMap();
	delete g_SavedWorldEntities;
	g_SavedWorldEntities = null;
	g_SavedWorldEntityCount = 0;
	ResetBridgeTracking();
}

void BeginWorldRound()
{
	ResetWorldTracking();
	ObserveWorldMechanisms();
}

bool ReadWorldInt(int entity, const char[] property, int &value)
{
	PropFieldType type;
	if (FindDataMapInfo(entity, property, type) != -1 && type == PropField_Integer)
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

bool WriteWorldInt(int entity, const char[] property, int value)
{
	PropFieldType type;
	if (FindDataMapInfo(entity, property, type) != -1 && type == PropField_Integer)
	{
		SetEntProp(entity, Prop_Data, property, value);
		return true;
	}
	if (HasEntProp(entity, Prop_Send, property))
	{
		SetEntProp(entity, Prop_Send, property, value);
		return true;
	}
	return false;
}

#define COLLISION_FLAGS_MASK 0xFFFF
#define COLLISION_TYPE_SHIFT 16
#define COLLISION_GROUP_SHIFT 20
#define COLLISION_EFFECTS_SHIFT 28

int CaptureCollisionState(int entity)
{
	int flags, solidType, group, effects;
	bool haveFlags = ReadWorldInt(entity, "m_usSolidFlags", flags);
	bool haveType = ReadWorldInt(entity, "m_nSolidType", solidType);
	bool haveGroup = ReadWorldInt(entity, "m_CollisionGroup", group);
	bool haveEffects = ReadWorldInt(entity, "m_fEffects", effects);
	if (!haveFlags && !haveType && !haveGroup && !haveEffects)
		return 0;
	int packed = WORLD_COLLISION_PACKED;
	if (haveFlags)
		packed |= flags & COLLISION_FLAGS_MASK;
	if (haveType)
		packed |= (solidType & 0xF) << COLLISION_TYPE_SHIFT;
	if (haveGroup)
		packed |= (group & 0xFF) << COLLISION_GROUP_SHIFT;
	if (haveEffects && (effects & 32) != 0)
		packed |= 1 << COLLISION_EFFECTS_SHIFT;
	return packed;
}

void RestoreCollisionState(int entity, int packed)
{
	if ((packed & WORLD_COLLISION_PACKED) == 0)
	{
		// Rows written before the packed format only stored a solid boolean.
		int flags;
		if (ReadWorldInt(entity, "m_usSolidFlags", flags))
			WriteWorldInt(entity, "m_usSolidFlags", packed != 0 ? flags & ~4 : flags | 4);
		return;
	}
	WriteWorldInt(entity, "m_usSolidFlags", packed & COLLISION_FLAGS_MASK);
	WriteWorldInt(entity, "m_nSolidType", (packed >> COLLISION_TYPE_SHIFT) & 0xF);
	WriteWorldInt(entity, "m_CollisionGroup", (packed >> COLLISION_GROUP_SHIFT) & 0xFF);
	int effects;
	if (ReadWorldInt(entity, "m_fEffects", effects))
	{
		if ((packed & (1 << COLLISION_EFFECTS_SHIFT)) != 0)
			effects |= 32;
		else
			effects &= ~32;
		WriteWorldInt(entity, "m_fEffects", effects);
	}
}

bool ReadWorldVector(int entity, const char[] property, float output[3])
{
	PropFieldType type;
	if (FindDataMapInfo(entity, property, type) == -1 || type != PropField_Vector)
		return false;
	GetEntPropVector(entity, Prop_Data, property, output);
	return true;
}

void GetMechanismName(int entity, char[] name, int maxlength)
{
	name[0] = '\0';
	if (HasEntProp(entity, Prop_Data, "m_iName"))
		GetEntPropString(entity, Prop_Data, "m_iName", name, maxlength);
}

int FindNamedMechanism(const char[] classname, const char[] targetname, int after = -1)
{
	char name[128];
	while ((after = FindEntityByClassname(after, classname)) != -1)
	{
		GetMechanismName(after, name, sizeof(name));
		if (StrEqual(name, targetname, false))
			return after;
	}
	return -1;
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
			if (IsBridgePart(name))
				continue;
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
