// The order of scalar fields is part of the v4 snapshot format.
char g_GameStatScalarProps[GAME_STAT_SCALAR_COUNT][] =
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

#include "campaign_totals.inc"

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
	strcopy(output, maxlength, "v4");
	CampaignTotals totals;
	bool carried = ReadCampaignTotals(client, totals);
	bool known = carried ? totals.hasShotHistory : g_CampaignShotCoverage;
	int fired = totals.fired + g_ShotCounts[client][0];
	int hits = totals.hits + g_ShotCounts[client][1];
	int heads = totals.headshots + g_ShotCounts[client][2];
	for (int i = 0; i < sizeof(g_GameStatScalarProps); i++)
	{
		int value;
		int checkpoint = g_CheckpointCounter[i];
		if (checkpoint >= 0 && HasEntProp(client, Prop_Send, g_GameStatScalarProps[i])
			&& HasEntProp(client, Prop_Send, g_GameStatScalarProps[checkpoint]))
		{
			int base = carried ? totals.counters[i] : GetEntProp(client, Prop_Send, g_GameStatScalarProps[i]);
			value = base + GetEntProp(client, Prop_Send, g_GameStatScalarProps[checkpoint]);
		}
		else if (known && fired > 0 && hits <= fired && StrEqual(g_GameStatScalarProps[i], "m_missionAccuracy"))
			value = hits * 100 / fired;
		else if (known && hits > 0 && hits <= fired && StrEqual(g_GameStatScalarProps[i], "m_missionHeadshotAccuracy"))
			value = heads * 100 / hits;
		else if (HasEntProp(client, Prop_Send, g_GameStatScalarProps[i]))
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
		{
			int value;
			if (array == 1 || array == 3)
			{
				int base;
				if (carried)
					base = array == 1 ? totals.awards[element] : totals.kills[element];
				else if (HasEntProp(client, Prop_Send, g_GameStatArrayProps[array]))
					base = GetEntProp(client, Prop_Send, g_GameStatArrayProps[array], _, element);
				char checkpointArray[32];
				strcopy(checkpointArray, sizeof(checkpointArray), array == 1 ? "m_checkpointAwardCounts" : "m_checkpointZombieKills");
				if (HasEntProp(client, Prop_Send, checkpointArray) && element < GetEntPropArraySize(client, Prop_Send, checkpointArray))
					base += GetEntProp(client, Prop_Send, checkpointArray, _, element);
				value = base;
			}
			else if (HasEntProp(client, Prop_Send, g_GameStatArrayProps[array]))
				value = GetEntProp(client, Prop_Send, g_GameStatArrayProps[array], _, element);
			if (array == 4 && carried)
				value = totals.spawns[element];
			AppendGameStatInt(output, maxlength, value);
		}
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
	AppendGameStatInt(output, maxlength, known ? fired : -1);
	AppendGameStatInt(output, maxlength, known ? hits : -1);
	AppendGameStatInt(output, maxlength, known ? heads : -1);
}

void RestoreGameStatistics(int client, const char[] serialized)
{
	if (serialized[0] == '\0')
		return;

	char values[GAME_STAT_VALUE_COUNT][24];
	int count = ExplodeString(serialized, ",", values, sizeof(values), sizeof(values[]));
	// Current snapshots use one explicit format. Older serialized statistics
	// are intentionally ignored instead of keeping legacy field mappings.
	if (count <= 1 || !StrEqual(values[0], "v4", false))
		return;

	int index = 1;
	for (int i = 0; i < sizeof(g_GameStatScalarProps) && index < count; i++, index++)
		if (HasEntProp(client, Prop_Send, g_GameStatScalarProps[i]))
			SetEntProp(client, Prop_Send, g_GameStatScalarProps[i], StringToInt(values[index]));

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
			if (element < liveLength)
				SetEntProp(client, Prop_Send, g_GameStatArrayProps[array], StringToInt(values[index]), _, element);
			index++;
		}
	}

	if (index < count && HasEntProp(client, Prop_Send, "m_maxDeadDuration"))
		SetEntPropFloat(client, Prop_Send, "m_maxDeadDuration", StringToFloat(values[index]));
	index++;
	if (index < count && HasEntProp(client, Prop_Send, "m_totalDeadDuration"))
		SetEntPropFloat(client, Prop_Send, "m_totalDeadDuration", StringToFloat(values[index]));
	index++;
	if (index + 2 < count)
		RegisterRestoredCampaign(client, StringToInt(values[index]), StringToInt(values[index + 1]), StringToInt(values[index + 2]));
}
