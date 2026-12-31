static const char g_GameStatIntProps[GAME_STAT_INT_COUNT][] =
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

void CaptureGameStatistics(int client, char[] output, int maxlength)
{
	output[0] = '\0';
	for (int i = 0; i < sizeof(g_GameStatIntProps); i++)
	{
		int value;
		if (HasEntProp(client, Prop_Send, g_GameStatIntProps[i]))
			value = GetEntProp(client, Prop_Send, g_GameStatIntProps[i]);
		char item[20];
		Format(item, sizeof(item), i == 0 ? "%d" : ",%d", value);
		StrCat(output, maxlength, item);
	}

	float maximumDeadDuration;
	float totalDeadDuration;
	if (HasEntProp(client, Prop_Send, "m_maxDeadDuration"))
		maximumDeadDuration = GetEntPropFloat(client, Prop_Send, "m_maxDeadDuration");
	if (HasEntProp(client, Prop_Send, "m_totalDeadDuration"))
		totalDeadDuration = GetEntPropFloat(client, Prop_Send, "m_totalDeadDuration");
	Format(output[strlen(output)], maxlength - strlen(output), ",%.3f,%.3f", maximumDeadDuration, totalDeadDuration);
}

void RestoreGameStatistics(int client, const char[] serialized)
{
	if (serialized[0] == '\0')
		return;

	char values[GAME_STAT_VALUE_COUNT][20];
	int count = ExplodeString(serialized, ",", values, sizeof(values), sizeof(values[]));
	int intCount = count < GAME_STAT_INT_COUNT ? count : GAME_STAT_INT_COUNT;
	for (int i = 0; i < intCount; i++)
	{
		if (HasEntProp(client, Prop_Send, g_GameStatIntProps[i]))
			SetEntProp(client, Prop_Send, g_GameStatIntProps[i], StringToInt(values[i]));
	}
	if (count > GAME_STAT_INT_COUNT && HasEntProp(client, Prop_Send, "m_maxDeadDuration"))
		SetEntPropFloat(client, Prop_Send, "m_maxDeadDuration", StringToFloat(values[GAME_STAT_INT_COUNT]));
	if (count > GAME_STAT_INT_COUNT + 1 && HasEntProp(client, Prop_Send, "m_totalDeadDuration"))
		SetEntPropFloat(client, Prop_Send, "m_totalDeadDuration", StringToFloat(values[GAME_STAT_INT_COUNT + 1]));
}
