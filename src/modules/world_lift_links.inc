// Group passenger lifts from Hammer parent links and I/O relationships.
// This works on the map entity lump, so template controls remain discoverable
// after the live button that started the ride has removed itself.
enum
{
	LiftPartMember = 1,
	LiftPartControl = 2,
	LiftPartLogic = 4,
	LiftPartButton = 8,
	LiftPartPlatform = 16
}

enum LiftLinkKind
{
	LiftLinkParent,
	LiftLinkTravel,
	LiftLinkSignal,
	LiftLinkOther
}

enum struct LiftLink
{
	int source;
	int target;
	LiftLinkKind kind;
}

enum struct LiftPart
{
	int hammerId;
	int token;
}

static int GetLiftNameToken(StringMap names, ArrayList roles, char[] name)
{
	if (name[0] == '\0')
		return roles.Push(0);
	for (int i = 0; name[i]; i++)
		name[i] = CharToLower(name[i]);
	int token;
	if (!names.GetValue(name, token))
	{
		token = roles.Push(0);
		names.SetValue(name, token);
	}
	return token;
}

static LiftLinkKind GetLiftLinkKind(const char[] input)
{
	if (StrEqual(input, "MoveToFloor", false) || StrEqual(input, "SetPosition", false)
		|| StrEqual(input, "Open", false) || StrEqual(input, "Close", false))
		return LiftLinkTravel;
	if (StrEqual(input, "Trigger", false) || StrEqual(input, "InValue", false)
		|| StrEqual(input, "HowAngry", false) || StrEqual(input, "Test", false))
		return LiftLinkSignal;
	return LiftLinkOther;
}

static void ReadLiftEntity(EntityLumpEntry entry, StringMap names, ArrayList roles, ArrayList parts, ArrayList links)
{
	char classname[64], name[128], id[16];
	entry.GetNextKey("classname", classname, sizeof(classname));
	bool logic = StrContains(classname, "logic_", false) == 0 || StrEqual(classname, "math_counter", false);
	MechanismKind kind = GetMechanismKind(classname);
	if (!logic && kind == MechanismNone && !StrEqual(classname, "point_template", false))
		return;

	entry.GetNextKey("hammerid", id, sizeof(id));
	entry.GetNextKey("targetname", name, sizeof(name));
	LiftPart part;
	part.hammerId = StringToInt(id);
	part.token = GetLiftNameToken(names, roles, name);
	parts.PushArray(part, sizeof(part));
	int role = roles.Get(part.token);
	if (logic)
		role |= LiftPartLogic;
	if (kind == MechanismButton)
		role |= LiftPartButton;
	if (kind == MechanismElevator)
		role |= LiftPartPlatform;
	roles.Set(part.token, role);

	LiftLink link;
	link.source = part.token;
	char key[64], value[384], input[96];
	for (int i = 0; i < entry.Length; i++)
	{
		entry.Get(i, key, sizeof(key), value, sizeof(value));
		if (StrEqual(key, "parentname", false))
		{
			int separator = FindCharInString(value, ',');
			if (separator >= 0)
				value[separator] = '\0';
			link.kind = LiftLinkParent;
		}
		else if (StrContains(key, "On", false) == 0 || StrContains(key, "Out", false) == 0)
		{
			int separator = FindCharInString(value, 27) >= 0 ? 27 : ',';
			int targetEnd = FindCharInString(value, separator);
			if (targetEnd <= 0)
				continue;
			value[targetEnd] = '\0';
			int inputEnd = FindCharInString(value[targetEnd + 1], separator);
			if (inputEnd < 0 || inputEnd >= sizeof(input))
				continue;
			value[targetEnd + 1 + inputEnd] = '\0';
			strcopy(input, sizeof(input), value[targetEnd + 1]);
			TrimString(input);
			link.kind = GetLiftLinkKind(input);
		}
		else
			continue;
		TrimString(value);
		if (!value[0] || value[0] == '!' || FindCharInString(value, '*') >= 0 || strlen(value) >= sizeof(name))
			continue;
		link.target = GetLiftNameToken(names, roles, value);
		if (link.target != link.source)
			links.PushArray(link, sizeof(link));
	}
}

static void ExpandPassengerLift(ArrayList links, ArrayList roles, int root)
{
	roles.Set(root, roles.Get(root) | LiftPartMember | LiftPartControl);
	// Limit propagation on large or cyclic third-party I/O graphs.
	for (int pass = 0; pass < 24; pass++)
	{
		bool changed;
		for (int i = 0; i < links.Length; i++)
		{
			LiftLink link;
			links.GetArray(i, link, sizeof(link));
			int sourceRole = roles.Get(link.source);
			int targetRole = roles.Get(link.target);
			if ((link.source != root && (sourceRole & LiftPartPlatform))
				|| (link.target != root && (targetRole & LiftPartPlatform)))
				continue;
			int sourceAdd, targetAdd;
			if (link.kind == LiftLinkParent && (targetRole & LiftPartMember))
			{
				sourceAdd = LiftPartMember;
				if (sourceRole & LiftPartButton)
					sourceAdd |= LiftPartControl;
			}
			else if ((link.kind == LiftLinkTravel && link.target == root)
				|| (link.kind == LiftLinkSignal && (targetRole & LiftPartControl)
					&& (sourceRole & (LiftPartButton | LiftPartLogic))))
			{
				sourceAdd = LiftPartMember | LiftPartControl;
			}
			if ((sourceRole | sourceAdd) != sourceRole)
			{
				roles.Set(link.source, sourceRole | sourceAdd);
				sourceRole |= sourceAdd;
				changed = true;
			}
			if ((sourceRole & LiftPartControl) && link.kind != LiftLinkParent)
			{
				targetAdd |= LiftPartMember;
				if (link.kind == LiftLinkSignal && (targetRole & LiftPartLogic))
					targetAdd |= LiftPartControl;
			}
			if ((targetRole | targetAdd) != targetRole)
			{
				roles.Set(link.target, targetRole | targetAdd);
				changed = true;
			}
		}
		if (!changed)
			break;
	}
}

bool IsLiftAssemblyChild(int entity, int platform)
{
	for (int depth = 0; depth < 16 && entity > MaxClients; depth++)
	{
		if (!HasEntProp(entity, Prop_Data, "m_hMoveParent"))
			return false;
		entity = GetEntPropEnt(entity, Prop_Data, "m_hMoveParent");
		if (entity == platform)
			return true;
	}
	return false;
}

static bool HasPassengerControl(int platform)
{
	static const char buttonClasses[][] = {"func_button", "func_rot_button", "func_button_timed"};
	for (int kind = 0; kind < sizeof(buttonClasses); kind++)
	{
		int button = -1;
		while ((button = FindEntityByClassname(button, buttonClasses[kind])) != -1)
			if (IsLiftAssemblyChild(button, platform))
				return true;
	}
	return false;
}

// Build a group only for a platform that actually overlaps a saved survivor.
// Using fresh roles for each platform prevents unrelated elevators from merging.
bool CollectPassengerLiftGroup(int platform, int hammerId, StringMap excluded)
{
	StringMap names = new StringMap();
	ArrayList roles = new ArrayList();
	ArrayList parts = new ArrayList(sizeof(LiftPart));
	ArrayList links = new ArrayList(sizeof(LiftLink));
	int length = EntityLump.Length();
	for (int i = 0; i < length; i++)
	{
		EntityLumpEntry entry = EntityLump.Get(i);
		ReadLiftEntity(entry, names, roles, parts, links);
		delete entry;
	}
	delete names;

	int root = -1;
	LiftPart part;
	for (int i = 0; i < parts.Length; i++)
	{
		parts.GetArray(i, part, sizeof(part));
		if (part.hammerId == hammerId)
		{
			root = part.token;
			break;
		}
	}
	bool controlled = HasPassengerControl(platform);
	if (root != -1)
	{
		ExpandPassengerLift(links, roles, root);
		for (int i = 0; !controlled && i < roles.Length; i++)
			controlled = (roles.Get(i) & (LiftPartButton | LiftPartControl)) == (LiftPartButton | LiftPartControl);
	}
	delete links;

	if (controlled)
	{
		char key[16];
		IntToString(hammerId, key, sizeof(key));
		excluded.SetValue(key, true);
		for (int i = 0; i < parts.Length; i++)
		{
			parts.GetArray(i, part, sizeof(part));
			if (part.hammerId <= 0 || !(roles.Get(part.token) & LiftPartMember))
				continue;
			IntToString(part.hammerId, key, sizeof(key));
			excluded.SetValue(key, true);
		}
		// Runtime parenting covers spawned templates whose original names changed.
		int limit = GetMaxEntities();
		for (int entity = MaxClients + 1; entity < limit; entity++)
		{
			if (!IsValidEntity(entity) || !IsLiftAssemblyChild(entity, platform))
				continue;
			int childId;
			if (!ReadWorldInt(entity, "m_iHammerID", childId) || childId <= 0)
				continue;
			IntToString(childId, key, sizeof(key));
			excluded.SetValue(key, true);
		}
	}
	delete parts;
	delete roles;
	return controlled;
}
