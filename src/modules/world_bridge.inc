// c5m5_bridge has a template-spawned finale, one-shot radio and a separate
// branch for the usable ramps. The elevator height alone is insufficient.
enum
{
	BridgeIdle,
	BridgeRadio,
	BridgeLowering,
	BridgeOpen
}

static bool g_BridgeUseStarted;

void ResetBridgeTracking()
{
	g_BridgeUseStarted = false;
}

public void OnBridgeUseStart(const char[] output, int caller, int activator, float delay)
{
	if (!StrEqual(g_CurrentMap, "c5m5_bridge", false) || caller == -1 || !IsValidEntity(caller))
		return;
	char name[64];
	GetMechanismName(caller, name, sizeof(name));
	if (StrEqual(name, "finale"))
		g_BridgeUseStarted = true;
}

bool IsBridgePart(const char[] name)
{
	if (name[0] == '\0' || !StrEqual(g_CurrentMap, "c5m5_bridge", false))
		return false;
	static const char parts[][] =
	{
		"drawbridge", "radio_fake_button", "gatehasopened", "gateopener", "gate_opened",
		"finale", "finale_fake", "rampgate", "rampgate2", "ramp_clip", "ramp_clip_bullet",
		"vphysicsclip_gates", "navblock_ramp", "drawbridge_1bulletblock1",
		"drawbridge_1bulletblock2", "drawbridge_1bulletblock3"
	};
	for (int i = 0; i < sizeof(parts); i++)
	{
		if (StrEqual(name, parts[i], false))
			return true;
	}
	return false;
}

int GetBridgeDeck(int &hammerId)
{
	if (!StrEqual(g_CurrentMap, "c5m5_bridge", false))
		return -1;
	int deck = FindNamedMechanism("func_elevator", "drawbridge");
	if (deck == -1 || !ReadWorldInt(deck, "m_iHammerID", hammerId) || hammerId <= 0)
		return -1;
	return deck;
}

int ReadBridgeStage(int deck, float position[3])
{
	if (!ReadWorldVector(deck, "m_vecOrigin", position))
		return -1;
	int branch = FindNamedMechanism("logic_branch", "gatehasopened");
	int opened;
	if (branch != -1 && ReadWorldInt(branch, "m_bInValue", opened) && opened)
		return BridgeOpen;
	float top[3], bottom[3];
	if (!ReadWorldVector(deck, "m_topFloorPosition", top) || !ReadWorldVector(deck, "m_bottomFloorPosition", bottom))
		return -1;
	if (FloatAbs(position[2] - bottom[2]) <= 1.0 && FindNamedMechanism("func_brush", "ramp_clip") == -1)
		return BridgeOpen;
	if (g_BridgeUseStarted || position[2] < top[2] - 0.5)
		return BridgeLowering;
	if (FindNamedMechanism("trigger_finale", "finale") != -1 || FindNamedMechanism("func_button", "radio_fake_button") == -1)
		return BridgeRadio;
	return BridgeIdle;
}

bool CaptureBridge(SavedWorldEntity row)
{
	int hammerId;
	int deck = GetBridgeDeck(hammerId);
	if (deck == -1)
		return false;
	int stage = ReadBridgeStage(deck, row.origin);
	if (stage == -1)
	{
		DebugMessage("大桥楼层属性不可读，本次跳过大桥联动。");
		return false;
	}
	strcopy(row.classname, sizeof(row.classname), "func_elevator");
	row.hammerId = hammerId;
	row.propertyMask = WORLD_TYPED;
	row.Set(WorldPropBridge, stage);
	DebugMessage("大桥阶段=%d（0未用 1无线电 2下降 3通行），桥面高度=%.1f。", stage, row.origin[2]);
	return true;
}

bool BridgeInput(const char[] classname, const char[] name, const char[] input, const char[] parameter = "")
{
	int entity = FindNamedMechanism(classname, name);
	if (entity == -1)
		return false;
	if (parameter[0] != '\0')
		SetVariantString(parameter);
	return AcceptEntityInput(entity, input);
}

void RemoveBridgeParts(const char[] classname, const char[] name)
{
	// Collect references before removal, since removed entities are no longer
	// valid search cursors. The map has several clips with the same name.
	ArrayList refs = new ArrayList();
	int entity = -1;
	while ((entity = FindNamedMechanism(classname, name, entity)) != -1)
		refs.Push(WorldReference(entity));
	for (int i = 0; i < refs.Length; i++)
	{
		entity = ResolveWorldReference(refs.Get(i));
		if (entity != INVALID_ENT_REFERENCE)
			RemoveEntity(entity);
	}
	delete refs;
}

bool PrepareBridgeRadio()
{
	if (FindNamedMechanism("trigger_finale", "finale") == -1)
	{
		BridgeInput("point_template", "ptemplate_finale", "ForceSpawn");
		if (FindNamedMechanism("trigger_finale", "finale") == -1)
			return false;
	}
	RemoveBridgeParts("func_button", "radio_fake_button");
	RemoveBridgeParts("info_game_event_proxy", "radio_game_event_pre");
	return true;
}

bool OpenBridge(int deck, bool alreadyOpen)
{
	float bottom[3], position[3];
	if (!ReadWorldVector(deck, "m_bottomFloorPosition", bottom) || !ReadWorldVector(deck, "m_vecOrigin", position))
		return false;
	int branch = FindNamedMechanism("logic_branch", "gatehasopened");
	if (branch == -1 || bottom[2] < 258.0 || bottom[2] > 260.0)
		return false;
	if (FloatAbs(position[2] - bottom[2]) > 0.5)
	{
		// Only move this verified, unparented deck. Its ladder is parented.
		float stopped[3];
		position[2] = bottom[2];
		TeleportEntity(deck, position, NULL_VECTOR, stopped);
	}
	SetVariantBool(true);
	if (!AcceptEntityInput(branch, "SetValue"))
		return false;
	if (!alreadyOpen)
	{
		if (FindNamedMechanism("func_brush", "drawbridge_1bulletblock1") == -1)
			BridgeInput("point_template", "drawbridge_1bulletblock_pt", "ForceSpawn");
		BridgeInput("prop_dynamic", "rampgate", "SetAnimation", "down");
		BridgeInput("prop_dynamic", "rampgate2", "SetAnimation", "down");
	}
	RemoveBridgeParts("func_brush", "ramp_clip");
	RemoveBridgeParts("func_playerinfected_clip", "ramp_clip");
	RemoveBridgeParts("func_brush", "ramp_clip_bullet");
	BridgeInput("func_nav_blocker", "navblock_ramp", "UnblockNav");
	RemoveBridgeParts("func_nav_blocker", "navblock_ramp");
	int clip = -1;
	while ((clip = FindNamedMechanism("func_clip_vphysics", "vphysicsclip_gates", clip)) != -1)
		// This clip is the pre-open air wall. Enabling it after restoring an
		// open bridge makes the second entry permanently impassable.
		AcceptEntityInput(clip, "Disable");
	// Do not restart a finale when the same open checkpoint is applied twice.
	return alreadyOpen || BridgeInput("trigger_finale", "finale", "ForceFinaleStart");
}

bool RestoreBridge(SavedWorldEntity row)
{
	int hammerId;
	int deck = GetBridgeDeck(hammerId);
	if (deck == -1 || row.hammerId != hammerId || !StrEqual(row.classname, "func_elevator"))
		return false;
	float position[3];
	int current = ReadBridgeStage(deck, position);
	int target = row.properties[WorldPropBridge];
	if (current < 0 || target < current || target > BridgeOpen)
		return false;
	DebugMessage("大桥恢复阶段 %d → %d（0未用 1无线电 2下降 3通行）。", current, target);
	if (target == BridgeIdle)
		return true;
	if (current == BridgeOpen)
		return OpenBridge(deck, true);
	// The radio kills itself two seconds before the original template spawns.
	// When both sides are already in that stage, leave the queued spawn alone.
	if (target == BridgeRadio && current == BridgeRadio)
		return true;
	if (!PrepareBridgeRadio())
		return false;
	if (target == BridgeRadio)
		return true;
	g_BridgeUseStarted = true;
	if (current < BridgeLowering)
	{
		RemoveBridgeParts("info_game_event_proxy", "event_explain_drawbridge_hint");
		BridgeInput("prop_dynamic", "finale_fake", "SetAnimation", "on");
		BridgeInput("logic_timer", "jet_flyby_timer", "Enable");
		BridgeInput("logic_timer", "distant_attack_explo_timer", "Disable");
		BridgeInput("logic_timer", "distant_attack_plane_timer", "Disable");
	}
	if (target == BridgeOpen)
		return OpenBridge(deck, false);
	if (current < BridgeLowering)
	{
		// Resume close to the saved height. Leave travel for the engine so
		// OnReachedBottom can still run the map's normal ramp sequence.
		float bottom[3], top[3];
		if (ReadWorldVector(deck, "m_bottomFloorPosition", bottom) && ReadWorldVector(deck, "m_topFloorPosition", top)
			&& row.origin[2] >= bottom[2] - 1.0 && row.origin[2] < top[2] - 1.0)
		{
			position[2] = row.origin[2] > bottom[2] + 2.0 ? row.origin[2] : bottom[2] + 2.0;
			TeleportEntity(deck, position, NULL_VECTOR, NULL_VECTOR);
		}
		SetVariantString("bottom");
		g_BridgeUseStarted = AcceptEntityInput(deck, "MoveToFloor");
		return g_BridgeUseStarted;
	}
	return true;
}
