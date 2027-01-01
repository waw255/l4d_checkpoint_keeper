public void Event_InfectedDeath(Event event, const char[] name, bool dontBroadcast)
{
	int attacker = GetClientOfUserId(event.GetInt("attacker"));
	RecordStatistic(attacker, StatCommonKills, 1);
	if (event.GetBool("headshot"))
		RecordStatistic(attacker, StatHeadshots, 1);
}

public void Event_PlayerDeath(Event event, const char[] name, bool dontBroadcast)
{
	int attacker = GetClientOfUserId(event.GetInt("attacker"));
	int victim = GetClientOfUserId(event.GetInt("userid"));
	if (!IsHumanClient(attacker) || victim <= 0 || !IsClientInGame(victim) || GetClientTeam(victim) != 3)
		return;
	int zombieClass = GetEntProp(victim, Prop_Send, "m_zombieClass");
	if (zombieClass > 0 && zombieClass < 8)
		RecordStatistic(attacker, StatSpecialKills, 1);
	if (event.GetBool("headshot"))
		RecordStatistic(attacker, StatHeadshots, 1);
}

public void Event_TankKilled(Event event, const char[] name, bool dontBroadcast)
{
	int attacker = GetClientOfUserId(event.GetInt("attacker"));
	RecordStatistic(attacker, StatTankKills, 1);
}

public void Event_WitchKilled(Event event, const char[] name, bool dontBroadcast)
{
	int attacker = GetClientOfUserId(event.GetInt("userid"));
	RecordStatistic(attacker, StatWitchKills, 1);
	if (event.GetBool("oneshot"))
		RecordStatistic(attacker, StatHeadshots, 1);
}

public void Event_PlayerHurt(Event event, const char[] name, bool dontBroadcast)
{
	int attacker = GetClientOfUserId(event.GetInt("attacker"));
	int victim = GetClientOfUserId(event.GetInt("userid"));
	if (victim > 0 && victim <= MaxClients && g_ReconnectRestoreDamage[victim])
		return;
	if (victim > 0 && IsClientInGame(victim) && GetClientTeam(victim) == 3)
		TrackCampaignHit(event, attacker);
	int damage = event.GetInt("dmg_health");
	if (damage <= 0)
		return;
	if (IsHumanClient(attacker))
	{
		RecordStatistic(attacker, StatDamageDone, damage);
		RecordStatistic(attacker, StatHits, 1);
	}
	if (!IsHumanClient(victim))
		return;
	RecordStatistic(victim, StatDamageTaken, damage);
	if (attacker > 0 && IsClientInGame(attacker) && GetClientTeam(attacker) == 2)
		RecordStatistic(victim, StatFriendlyDamage, damage);
	else if (attacker > 0 && IsClientInGame(attacker) && GetClientTeam(attacker) == 3)
		RecordStatistic(victim, StatInfectedDamage, damage);
	else
		RecordStatistic(victim, StatEnvironmentDamage, damage);
	char weapon[64];
	event.GetString("weapon", weapon, sizeof(weapon));
	int damageType = event.GetInt("type");
	if ((damageType & (1 << 5)) != 0)
		RecordStatistic(victim, StatFallDamage, damage);
	if ((damageType & (1 << 3)) != 0 || StrContains(weapon, "inferno", false) >= 0 || StrContains(weapon, "fire", false) >= 0)
		RecordStatistic(victim, StatFireDamage, damage);
}

public void Event_WeaponFire(Event event, const char[] name, bool dontBroadcast)
{
	int client = GetClientOfUserId(event.GetInt("userid"));
	if (TrackSurvivorShot(client))
	{
		char weapon[48];
		event.GetString("weapon", weapon, sizeof(weapon));
		if (!StrEqual(weapon, "molotov") && !StrEqual(weapon, "pipe_bomb") && !StrEqual(weapon, "vomitjar"))
			g_ShotCounts[client][0]++;
	}
	RecordStatistic(client, StatShots, 1);
}

public void Event_HealSuccess(Event event, const char[] name, bool dontBroadcast)
{
	int healer = GetClientOfUserId(event.GetInt("userid"));
	int subject = GetClientOfUserId(event.GetInt("subject"));
	RecordStatistic(healer, StatMedkitsUsed, 1);
	if (subject > 0 && subject != healer)
		RecordStatistic(healer, StatMedkitsShared, 1);
}

public void Event_ReviveSuccess(Event event, const char[] name, bool dontBroadcast)
{
	int reviver = GetClientOfUserId(event.GetInt("userid"));
	int subject = GetClientOfUserId(event.GetInt("subject"));
	RecordStatistic(reviver, StatRevives, 1);
	RecordStatistic(subject, StatRescued, 1);
}

public void Event_PillsUsed(Event event, const char[] name, bool dontBroadcast)
{
	RecordStatistic(GetClientOfUserId(event.GetInt("userid")), StatPillsUsed, 1);
}

public void Event_AdrenalineUsed(Event event, const char[] name, bool dontBroadcast)
{
	RecordStatistic(GetClientOfUserId(event.GetInt("userid")), StatAdrenalineUsed, 1);
}

public void Event_DefibrillatorUsed(Event event, const char[] name, bool dontBroadcast)
{
	int reviver = GetClientOfUserId(event.GetInt("userid"));
	int subject = GetClientOfUserId(event.GetInt("subject"));
	RecordStatistic(reviver, StatDefibsUsed, 1);
	RecordStatistic(subject, StatRescued, 1);
}

public void Event_PlayerIncapacitated(Event event, const char[] name, bool dontBroadcast)
{
	int client = GetClientOfUserId(event.GetInt("userid"));
	if (client > 0 && client <= MaxClients && g_ReconnectRestoreDamage[client])
		return;
	RecordStatistic(client, StatIncaps, 1);
}

void RecordStatistic(int client, StatCounter counter, int amount)
{
	if (g_RescuePending || amount <= 0 || !g_DatabaseReady || !g_CvarEnabled.BoolValue)
		return;
	if ((counter <= StatHeadshots || (counter >= StatShots && counter <= StatHits)) && !g_CvarCombatStats.BoolValue)
		return;
	if (counter >= StatDamageDone && counter <= StatFallDamage && !g_CvarDamageStats.BoolValue)
		return;
	if (counter >= StatMedkitsUsed && !g_CvarMedicalStats.BoolValue)
		return;
	if (!IsHumanClient(client))
		return;
	EnsureCurrentMatch();
	if (g_CurrentMatchId <= 0 || !GetClientAuthId(client, AuthId_SteamID64, g_StatsSteamId[client], sizeof(g_StatsSteamId[]), true))
		return;
	GetClientName(client, g_StatsName[client], sizeof(g_StatsName[]));
	g_StatsPending[client][counter] += amount;
	g_StatsDirty[client] = true;
}

void ResetClientStatistics(int client)
{
	if (client <= 0 || client > MaxClients)
		return;
	if (g_StatsDirty[client] && g_StatsSteamId[client][0] != '\0')
		LogMessage("客户端槽位 %d 复用时，玩家 %s 仍有未落库统计。为防止归到新玩家名下，已清除该缓存。", client, g_StatsSteamId[client]);
	g_StatsDirty[client] = false;
	g_StatsSteamId[client][0] = '\0';
	g_StatsName[client][0] = '\0';
	for (int i = 0; i < view_as<int>(StatCounterCount); i++)
		g_StatsPending[client][i] = 0;
}

void FlushAllStatistics()
{
	if (!g_DatabaseReady || g_CurrentMatchId <= 0)
		return;
	for (int client = 1; client <= MaxClients; client++)
		FlushStatisticsForClient(client);
}

void FlushStatisticsForClient(int client)
{
	if (g_StatsRestoreInFlight || client <= 0 || client > MaxClients || !g_StatsDirty[client] || g_CurrentMatchId <= 0 || g_StatsSteamId[client][0] == '\0')
		return;
	char escapedId[64];
	char escapedName[256];
	SQL_EscapeString(g_Database, g_StatsSteamId[client], escapedId, sizeof(escapedId));
	SQL_EscapeString(g_Database, g_StatsName[client], escapedName, sizeof(escapedName));
	char query[4096];
	Format(query, sizeof(query), "INSERT OR REPLACE INTO participant_roster(match_id,steamid,name) VALUES(%d,'%s','%s')", g_CurrentMatchId, escapedId, escapedName);
	if (!SQL_FastQuery(g_Database, query))
	{
		LogError("保存玩家 %s 参与者信息失败。", g_StatsSteamId[client]);
		return;
	}
	Format(query, sizeof(query), "INSERT INTO player_statistics(match_id,steamid,name,common_kills,special_kills,tank_kills,witch_kills,headshots,damage_done,damage_taken,friendly_damage,infected_damage,environment_damage,fire_damage,fall_damage,shots,hits,medkits_used,medkits_shared,pills_used,adrenaline_used,defibs_used,revives,rescued,incaps) VALUES(%d,'%s','%s',%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d) ON CONFLICT(match_id,steamid) DO UPDATE SET name=excluded.name,common_kills=common_kills+excluded.common_kills,special_kills=special_kills+excluded.special_kills,tank_kills=tank_kills+excluded.tank_kills,witch_kills=witch_kills+excluded.witch_kills,headshots=headshots+excluded.headshots,damage_done=damage_done+excluded.damage_done,damage_taken=damage_taken+excluded.damage_taken,friendly_damage=friendly_damage+excluded.friendly_damage,infected_damage=infected_damage+excluded.infected_damage,environment_damage=environment_damage+excluded.environment_damage,fire_damage=fire_damage+excluded.fire_damage,fall_damage=fall_damage+excluded.fall_damage,shots=shots+excluded.shots,hits=hits+excluded.hits,medkits_used=medkits_used+excluded.medkits_used,medkits_shared=medkits_shared+excluded.medkits_shared,pills_used=pills_used+excluded.pills_used,adrenaline_used=adrenaline_used+excluded.adrenaline_used,defibs_used=defibs_used+excluded.defibs_used,revives=revives+excluded.revives,rescued=rescued+excluded.rescued,incaps=incaps+excluded.incaps", g_CurrentMatchId, escapedId, escapedName, g_StatsPending[client][StatCommonKills], g_StatsPending[client][StatSpecialKills], g_StatsPending[client][StatTankKills], g_StatsPending[client][StatWitchKills], g_StatsPending[client][StatHeadshots], g_StatsPending[client][StatDamageDone], g_StatsPending[client][StatDamageTaken], g_StatsPending[client][StatFriendlyDamage], g_StatsPending[client][StatInfectedDamage], g_StatsPending[client][StatEnvironmentDamage], g_StatsPending[client][StatFireDamage], g_StatsPending[client][StatFallDamage], g_StatsPending[client][StatShots], g_StatsPending[client][StatHits], g_StatsPending[client][StatMedkitsUsed], g_StatsPending[client][StatMedkitsShared], g_StatsPending[client][StatPillsUsed], g_StatsPending[client][StatAdrenalineUsed], g_StatsPending[client][StatDefibsUsed], g_StatsPending[client][StatRevives], g_StatsPending[client][StatRescued], g_StatsPending[client][StatIncaps]);
	if (!SQL_FastQuery(g_Database, query))
	{
		LogError("保存玩家 %s 统计数据失败。", g_StatsSteamId[client]);
		return;
	}
	g_StatsDirty[client] = false;
	for (int i = 0; i < view_as<int>(StatCounterCount); i++)
		g_StatsPending[client][i] = 0;
}
