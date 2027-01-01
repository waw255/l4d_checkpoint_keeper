// The team snapshot owns the active slots. Disconnected survivors keep their
// original capture time and must never create extra team landing positions.
void AddCheckpointPlayers(Transaction transaction, int sequence)
{
	StringMap online = new StringMap();
	for (int i = 0; i < g_SavedPlayerCount; i++)
	{
		if (!online.SetValue(g_SavedPlayers[i].steamid, 1, false))
			continue;
		AddCheckpointPlayer(transaction, sequence, g_SavedPlayers[i], false);
		RememberPlayer(g_CurrentMatchId, g_SavedPlayers[i]);
	}

	StringMapSnapshot keys = g_ReconnectCache.Snapshot();
	char key[64], prefix[24];
	Format(prefix, sizeof(prefix), "%d:", g_CurrentMatchId);
	int offline;
	for (int i = 0; i < keys.Length; i++)
	{
		keys.GetKey(i, key, sizeof(key));
		if (StrContains(key, prefix) != 0)
			continue;
		SavedPlayer player;
		if (!g_ReconnectCache.GetArray(key, player, sizeof(player)) || online.ContainsKey(player.steamid))
			continue;
		AddCheckpointPlayer(transaction, sequence, player, true);
		offline++;
	}
	delete keys;
	delete online;
	if (offline > 0)
		DebugMessage("记录点 #%d 附带 %d 份离线快照，仅用于个人重连。", sequence, offline);
}

void AddCheckpointPlayer(Transaction transaction, int sequence, const SavedPlayer player, bool cacheOnly)
{
	char query[8192];
	char escapedId[64];
	char escapedName[256];
	SQL_EscapeString(g_Database, player.steamid, escapedId, sizeof(escapedId));
	SQL_EscapeString(g_Database, player.name, escapedName, sizeof(escapedName));
	Format(query, sizeof(query), "INSERT OR REPLACE INTO participant_roster(match_id,steamid,name) VALUES(%d,'%s','%s')", g_CurrentMatchId, escapedId, escapedName);
	transaction.AddQuery(query);
	char weapon[64];
	char escapedWeapons[5][128];
	for (int slot = 0; slot < 5; slot++)
	{
		GetSavedWeapon(player, slot, weapon, sizeof(weapon));
		SQL_EscapeString(g_Database, weapon, escapedWeapons[slot], sizeof(escapedWeapons[]));
	}

	char escapedMelee[128];
	SQL_EscapeString(g_Database, player.meleeScript, escapedMelee, sizeof(escapedMelee));
	char escapedStateMap[128];
	SQL_EscapeString(g_Database, player.map, escapedStateMap, sizeof(escapedStateMap));
	Format(query, sizeof(query), "INSERT INTO player_states(match_id,seq,steamid,name,x,y,z,pitch,yaw,velx,vely,velz,health,buffer_health,buffer_time,incap_count,revive_count,alive,weapon0,weapon1,weapon2,weapon3,weapon4,clip0,clip1,clip2,clip3,clip4,reserve0,upgrade0,upgraded_loaded0,game_stats,cache_only,captured_at,state_map,incapacitated,weapon1_script,weapon1_dual,hanging,pre_incap_health,pre_incap_buffer,pinned_class,charger_pummel,pin_x,pin_y,pin_z,boomed_remaining,third_strike,going_to_die) VALUES(%d,%d,'%s','%s',%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%d,%d,%d,'%s','%s','%s','%s','%s',%d,%d,%d,%d,%d,%d,%d,%d,'%s',%d,%d,'%s',%d,'%s',%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%d,%d)", g_CurrentMatchId, sequence, escapedId, escapedName, player.origin[0], player.origin[1], player.origin[2], player.angles[0], player.angles[1], player.velocity[0], player.velocity[1], player.velocity[2], player.health, player.bufferHealth, player.bufferTime, player.incapCount, player.incapCount, player.alive, escapedWeapons[0], escapedWeapons[1], escapedWeapons[2], escapedWeapons[3], escapedWeapons[4], player.clips[0], player.clips[1], player.clips[2], player.clips[3], player.clips[4], player.reserveAmmo, player.weaponUpgrades, player.upgradedAmmoLoaded, player.gameStats, cacheOnly ? 1 : 0, player.capturedAt, escapedStateMap, player.incapacitated ? 1 : 0, escapedMelee, player.dualPistols, player.hanging ? 1 : 0, player.preIncapHealth, player.preIncapBuffer, player.pinnedClass, player.chargerPummel ? 1 : 0, player.pinnedOrigin[0], player.pinnedOrigin[1], player.pinnedOrigin[2], player.boomedRemaining, player.thirdStrike ? 1 : 0, player.goingToDie ? 1 : 0);
	transaction.AddQuery(query);
}


void AddCheckpointBots(Transaction transaction, int sequence)
{
	char clear[128];
	Format(clear, sizeof(clear), "DELETE FROM ai_states WHERE match_id=%d AND seq=%d", g_CurrentMatchId, sequence);
	transaction.AddQuery(clear);
	if (!g_CvarSaveAI.BoolValue)
		return;
	char query[8192], escapedName[256], escapedWeapon[5][128], weapon[64];
	for (int i = 0; i < g_SavedBotCount; i++)
	{
		SavedPlayer player;
		player = g_SavedBots[i];
		SQL_EscapeString(g_Database, player.name, escapedName, sizeof(escapedName));
		for (int slot = 0; slot < 5; slot++)
		{
			GetSavedWeapon(player, slot, weapon, sizeof(weapon));
			SQL_EscapeString(g_Database, weapon, escapedWeapon[slot], sizeof(escapedWeapon[]));
		}
		char escapedMelee[128];
		SQL_EscapeString(g_Database, player.meleeScript, escapedMelee, sizeof(escapedMelee));
		Format(query, sizeof(query), "INSERT OR REPLACE INTO ai_states(match_id,seq,character,bot_ordinal,name,x,y,z,pitch,yaw,velx,vely,velz,health,buffer_health,buffer_time,incap_count,alive,incapacitated,weapon0,weapon1,weapon2,weapon3,weapon4,clip0,clip1,clip2,clip3,clip4,reserve0,upgrade0,upgraded_loaded0,captured_at,weapon1_script,weapon1_dual,hanging,pre_incap_health,pre_incap_buffer,boomed_remaining,game_stats,third_strike,going_to_die) VALUES(%d,%d,%d,%d,'%s',%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%d,%d,%d,'%s','%s','%s','%s','%s',%d,%d,%d,%d,%d,%d,%d,%d,%d,'%s',%d,%d,%d,%d,%.3f,'%s',%d,%d)", g_CurrentMatchId, sequence, g_SavedBotCharacter[i], g_SavedBotOrdinal[i], escapedName, player.origin[0], player.origin[1], player.origin[2], player.angles[0], player.angles[1], player.velocity[0], player.velocity[1], player.velocity[2], player.health, player.bufferHealth, player.bufferTime, player.incapCount, player.alive, player.incapacitated ? 1 : 0, escapedWeapon[0], escapedWeapon[1], escapedWeapon[2], escapedWeapon[3], escapedWeapon[4], player.clips[0], player.clips[1], player.clips[2], player.clips[3], player.clips[4], player.reserveAmmo, player.weaponUpgrades, player.upgradedAmmoLoaded, player.capturedAt, escapedMelee, player.dualPistols, player.hanging ? 1 : 0, player.preIncapHealth, player.preIncapBuffer, player.boomedRemaining, player.gameStats, player.thirdStrike ? 1 : 0, player.goingToDie ? 1 : 0);
		transaction.AddQuery(query);
	}
}

void AddCheckpointStatistics(Transaction transaction, int sequence)
{
	char query[2048];
	Format(query, sizeof(query), "INSERT INTO checkpoint_statistics(match_id,seq,steamid,name,common_kills,special_kills,tank_kills,witch_kills,headshots,damage_done,damage_taken,friendly_damage,infected_damage,environment_damage,fire_damage,fall_damage,shots,hits,medkits_used,medkits_shared,pills_used,adrenaline_used,defibs_used,revives,rescued,incaps) SELECT match_id,%d,steamid,name,common_kills,special_kills,tank_kills,witch_kills,headshots,damage_done,damage_taken,friendly_damage,infected_damage,environment_damage,fire_damage,fall_damage,shots,hits,medkits_used,medkits_shared,pills_used,adrenaline_used,defibs_used,revives,rescued,incaps FROM player_statistics WHERE match_id=%d", sequence, g_CurrentMatchId);
	transaction.AddQuery(query, 4);
}
