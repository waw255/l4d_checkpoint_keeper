// Keep the legacy list in its original order so existing SQLite snapshots
// remain readable after the richer array-aware format was introduced.
static const char g_LegacyGameStatIntProps[][] =
{
	"m_checkpointAwardCounts",
	"m_missionAwardCounts",
	"m_checkpointZombieKills",
	"m_missionZombieKills",
	"m_checkpointSurvivorDamage",
	"m_missionSurvivorDamage",
	"m_classSpawnCount",
	"m_checkpointMedkitsUsed",
	"m_checkpointPillsUsed",
	"m_missionMedkitsUsed",
	"m_checkpointMolotovsUsed",
	"m_missionMolotovsUsed",
	"m_checkpointPipebombsUsed",
	"m_missionPipebombsUsed",
	"m_missionPillsUsed",
	"m_checkpointDamageTaken",
	"m_missionDamageTaken",
	"m_checkpointReviveOtherCount",
	"m_missionReviveOtherCount",
	"m_checkpointFirstAidShared",
	"m_missionFirstAidShared",
	"m_checkpointIncaps",
	"m_missionIncaps",
	"m_checkpointDamageToTank",
	"m_checkpointDamageToWitch",
	"m_missionAccuracy",
	"m_checkpointHeadshots",
	"m_checkpointHeadshotAccuracy",
	"m_missionHeadshotAccuracy",
	"m_checkpointDeaths",
	"m_missionDeaths",
	"m_checkpointPZIncaps",
	"m_checkpointPZTankDamage",
	"m_checkpointPZHunterDamage",
	"m_checkpointPZSmokerDamage",
	"m_checkpointPZBoomerDamage",
	"m_checkpointPZKills",
	"m_checkpointPZPounces",
	"m_checkpointPZPushes",
	"m_checkpointPZTankPunches",
	"m_checkpointPZTankThrows",
	"m_checkpointPZHung",
	"m_checkpointPZPulled",
	"m_checkpointPZBombed",
	"m_checkpointPZVomited",
	"m_checkpointBoomerBilesUsed",
	"m_missionBoomerBilesUsed",
	"m_checkpointAdrenalinesUsed",
	"m_missionAdrenalinesUsed",
	"m_checkpointDefibrillatorsUsed",
	"m_missionDefibrillatorsUsed",
	"m_checkpointMeleeKills",
	"m_missionMeleeKills",
	"m_checkpointPZJockeyDamage",
	"m_checkpointPZSpitterDamage",
	"m_checkpointPZChargerDamage",
	"m_checkpointPZHighestDmgPounce",
	"m_checkpointPZLongestSmokerGrab",
	"m_checkpointPZLongestJockeyRide",
	"m_checkpointPZNumChargeVictims"
};

static const char g_GameStatScalarProps[][] =
{
	"m_checkpointSurvivorDamage",
	"m_missionSurvivorDamage",
	"m_checkpointMedkitsUsed",
	"m_checkpointPillsUsed",
	"m_missionMedkitsUsed",
	"m_missionPillsUsed",
	"m_checkpointMolotovsUsed",
	"m_missionMolotovsUsed",
	"m_checkpointPipebombsUsed",
	"m_missionPipebombsUsed",
	"m_checkpointBoomerBilesUsed",
	"m_missionBoomerBilesUsed",
	"m_checkpointAdrenalinesUsed",
	"m_missionAdrenalinesUsed",
	"m_checkpointDefibrillatorsUsed",
	"m_missionDefibrillatorsUsed",
	"m_checkpointDamageTaken",
	"m_missionDamageTaken",
	"m_checkpointReviveOtherCount",
	"m_missionReviveOtherCount",
	"m_checkpointFirstAidShared",
	"m_missionFirstAidShared",
	"m_checkpointIncaps",
	"m_missionIncaps",
	"m_checkpointDamageToTank",
	"m_checkpointDamageToWitch",
	"m_checkpointAccuracy",
	"m_missionAccuracy",
	"m_checkpointHeadshots",
	"m_checkpointHeadshotAccuracy",
	"m_missionHeadshotAccuracy",
	"m_checkpointDeaths",
	"m_missionDeaths",
	"m_checkpointMeleeKills",
	"m_missionMeleeKills",
	"m_checkpointPZIncaps",
	"m_checkpointPZTankDamage",
	"m_checkpointPZHunterDamage",
	"m_checkpointPZSmokerDamage",
	"m_checkpointPZBoomerDamage",
	"m_checkpointPZJockeyDamage",
	"m_checkpointPZSpitterDamage",
	"m_checkpointPZChargerDamage",
	"m_checkpointPZKills",
	"m_checkpointPZPounces",
	"m_checkpointPZPushes",
	"m_checkpointPZTankPunches",
	"m_checkpointPZTankThrows",
	"m_checkpointPZHung",
	"m_checkpointPZPulled",
	"m_checkpointPZBombed",
	"m_checkpointPZVomited",
	"m_checkpointPZHighestDmgPounce",
	"m_checkpointPZLongestSmokerGrab",
	"m_checkpointPZLongestJockeyRide",
	"m_checkpointPZNumChargeVictims"
};

static const char g_GameStatArrayProps[][] =
{
	"m_checkpointAwardCounts",
	"m_missionAwardCounts",
	"m_checkpointZombieKills",
	"m_missionZombieKills",
	"m_classSpawnCount"
};

void AppendGameStatToken(char[] output, int maxlength, const char[] token)
{
	if (strlen(output) + strlen(token) + 2 >= maxlength)
		return;
	StrCat(output, maxlength, ",");
	StrCat(output, maxlength, token);
}

void AppendGameStatInt(char[] output, int maxlength, int value)
{
	char token[16];
	IntToString(value, token, sizeof(token));
	AppendGameStatToken(output, maxlength, token);
}

void CaptureGameStatistics(int client, char[] output, int maxlength)
{
	strcopy(output, maxlength, "v3");
	for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
	{
		int value;
		if (HasEntProp(client, Prop_Send, g_GameStatScalarProps[i]))
			value = GetEntProp(client, Prop_Send, g_GameStatScalarProps[i]);
		AppendGameStatInt(output, maxlength, value);
	}

	for (int array = 0; array < sizeof(g_GameStatArrayProps); array++)
	{
		int length;
		if (HasEntProp(client, Prop_Send, g_GameStatArrayProps[array]))
			length = GetEntPropArraySize(client, Prop_Send, g_GameStatArrayProps[array]);
		if (length < 0 || length > MAX_GAME_STAT_ARRAY_LENGTH)
			length = 0;
		AppendGameStatInt(output, maxlength, length);
		for (int element = 0; element < length; element++)
			AppendGameStatInt(output, maxlength, GetEntProp(client, Prop_Send, g_GameStatArrayProps[array], _, element));
	}

	float maximumDeadDuration;
	float totalDeadDuration;
	if (HasEntProp(client, Prop_Send, "m_maxDeadDuration"))
		maximumDeadDuration = GetEntPropFloat(client, Prop_Send, "m_maxDeadDuration");
	if (HasEntProp(client, Prop_Send, "m_totalDeadDuration"))
		totalDeadDuration = GetEntPropFloat(client, Prop_Send, "m_totalDeadDuration");
	char token[32];
	Format(token, sizeof(token), "%.3f", maximumDeadDuration);
	AppendGameStatToken(output, maxlength, token);
	Format(token, sizeof(token), "%.3f", totalDeadDuration);
	AppendGameStatToken(output, maxlength, token);
}

void RestoreGameStatistics(int client, const char[] serialized)
{
	if (serialized[0] == '\0')
		return;

	char values[GAME_STAT_VALUE_COUNT][24];
	int count = ExplodeString(serialized, ",", values, sizeof(values), sizeof(values[]));
	if (count <= 1)
		return;

	bool exactArrayFormat = StrEqual(values[0], "v3", false);
	if (exactArrayFormat || StrEqual(values[0], "v2", false))
	{
		int index = 1;
		for (int i = 0; i < sizeof(g_GameStatScalarProps) && index < count; i++, index++)
		{
			if (HasEntProp(client, Prop_Send, g_GameStatScalarProps[i]))
				SetEntProp(client, Prop_Send, g_GameStatScalarProps[i], StringToInt(values[index]));
		}

		for (int array = 0; array < sizeof(g_GameStatArrayProps) && index < count; array++)
		{
			int savedLength = StringToInt(values[index++]);
			if (savedLength < 0 || savedLength > MAX_GAME_STAT_ARRAY_LENGTH)
				return;
			int liveLength;
			if (HasEntProp(client, Prop_Send, g_GameStatArrayProps[array]))
				liveLength = GetEntPropArraySize(client, Prop_Send, g_GameStatArrayProps[array]);
			for (int element = 0; element < savedLength; element++)
			{
				if (index >= count)
					return;
				// v2 array values were read and written with the element index in
				// the byte-width argument. Their contents cannot be trusted. Keep
				// the current arrays for old snapshots, while still restoring the
				// scalar statistics and duration fields below.
				if (exactArrayFormat && element < liveLength)
					SetEntProp(client, Prop_Send, g_GameStatArrayProps[array], StringToInt(values[index]), _, element);
				index++;
			}
		}

		if (index < count && HasEntProp(client, Prop_Send, "m_maxDeadDuration"))
			SetEntPropFloat(client, Prop_Send, "m_maxDeadDuration", StringToFloat(values[index]));
		index++;
		if (index < count && HasEntProp(client, Prop_Send, "m_totalDeadDuration"))
			SetEntPropFloat(client, Prop_Send, "m_totalDeadDuration", StringToFloat(values[index]));
		return;
	}

	// v1 snapshots stored only element zero for array properties. Keep that
	// behavior when loading existing rows, then future saves use the full arrays.
	int intCount = count < sizeof(g_LegacyGameStatIntProps) ? count : sizeof(g_LegacyGameStatIntProps);
	for (int i = 0; i < intCount; i++)
	{
		if (HasEntProp(client, Prop_Send, g_LegacyGameStatIntProps[i]))
			SetEntProp(client, Prop_Send, g_LegacyGameStatIntProps[i], StringToInt(values[i]));
	}
	if (count > sizeof(g_LegacyGameStatIntProps) && HasEntProp(client, Prop_Send, "m_maxDeadDuration"))
		SetEntPropFloat(client, Prop_Send, "m_maxDeadDuration", StringToFloat(values[sizeof(g_LegacyGameStatIntProps)]));
	if (count > sizeof(g_LegacyGameStatIntProps) + 1 && HasEntProp(client, Prop_Send, "m_totalDeadDuration"))
		SetEntPropFloat(client, Prop_Send, "m_totalDeadDuration", StringToFloat(values[sizeof(g_LegacyGameStatIntProps) + 1]));
}

int FindMissionDurationResource()
{
	int resource = EntRefToEntIndex(g_MissionDurationResourceRef);
	if (resource > MaxClients && IsValidEntity(resource) && HasEntProp(resource, Prop_Send, "m_missionDuration"))
		return resource;
	float now = GetEngineTime();
	if (now < g_MissionDurationSearchAfter)
		return -1;
	g_MissionDurationSearchAfter = now + 1.0;
	resource = FindEntityByClassname(-1, "terror_player_manager");
	if (resource <= MaxClients || !IsValidEntity(resource) || !HasEntProp(resource, Prop_Send, "m_missionDuration"))
		return -1;
	g_MissionDurationResourceRef = EntIndexToEntRef(resource);
	g_MissionDurationLastApplied = -1;
	return resource;
}

int GetMissionDurationForSnapshot()
{
	if (g_MissionDurationOverrideActive)
		return g_MissionDurationOverrideBase + RoundToFloor(GetEngineTime() - g_MissionDurationOverrideEngineStart);
	int resource = FindMissionDurationResource();
	if (resource <= MaxClients)
		return -1;
	return GetEntProp(resource, Prop_Send, "m_missionDuration");
}

void StartMissionDurationOverride(int seconds)
{
	if (seconds < 0)
	{
		ClearMissionDurationOverride();
		return;
	}
	g_MissionDurationOverrideBase = seconds;
	g_MissionDurationOverrideEngineStart = GetEngineTime();
	g_MissionDurationOverrideActive = true;
	char value[64];
	Format(value, sizeof(value), "%d:%.3f", seconds, g_MissionDurationOverrideEngineStart);
	g_CvarMissionDurationState.SetString(value);
	ApplyMissionDurationOverride();
}

void LoadMissionDurationOverride()
{
	if (g_CvarMissionDurationState == null)
		return;
	char value[64], parts[2][32];
	g_CvarMissionDurationState.GetString(value, sizeof(value));
	if (value[0] == '\0')
		return;
	if (ExplodeString(value, ":", parts, sizeof(parts), sizeof(parts[])) != 2)
		return;
	float startedAt = StringToFloat(parts[1]);
	float now = GetEngineTime();
	if (startedAt < 0.0 || now < startedAt)
	{
		g_CvarMissionDurationState.SetString("");
		return;
	}
	g_MissionDurationOverrideBase = StringToInt(parts[0]);
	g_MissionDurationOverrideEngineStart = startedAt;
	g_MissionDurationOverrideActive = true;
	ApplyMissionDurationOverride();
}

void ClearMissionDurationOverride()
{
	g_MissionDurationOverrideActive = false;
	g_MissionDurationOverrideBase = 0;
	g_MissionDurationOverrideEngineStart = 0.0;
	g_MissionDurationResourceRef = INVALID_ENT_REFERENCE;
	if (g_CvarMissionDurationState != null)
		g_CvarMissionDurationState.SetString("");
}

void ApplyMissionDurationOverride()
{
	if (!g_MissionDurationOverrideActive)
		return;
	int resource = FindMissionDurationResource();
	if (resource <= MaxClients)
		return;
	int elapsed = RoundToFloor(GetEngineTime() - g_MissionDurationOverrideEngineStart);
	if (elapsed < 0)
		elapsed = 0;
	int duration = g_MissionDurationOverrideBase + elapsed;
	if (duration == g_MissionDurationLastApplied)
		return;
	if (GetEntProp(resource, Prop_Send, "m_missionDuration") != duration)
		SetEntProp(resource, Prop_Send, "m_missionDuration", duration);
	g_MissionDurationLastApplied = duration;
}
