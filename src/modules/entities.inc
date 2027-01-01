void CaptureEntities()
{
	if (g_SavedEntities == null)
		g_SavedEntities = new ArrayList(sizeof(SavedEntity));
	g_SavedEntities.Clear();
	g_SavedEntityCount = 0;
	g_SavedSharedSupplyCount = 0;
	int commonLimit = CommonInfectedLimit();
	int specialLimit = g_CvarSpecialZombieLimit.IntValue;
	int entity = -1;
	while (g_SavedEntityCount < commonLimit && (entity = FindEntityByClassname(entity, "infected")) != -1)
		SaveEntitySnapshot(entity);

	int commonCount = g_SavedEntityCount;
	// Bosses compete only with other specials. Never spend the common budget.
	CollectSpecialClients(commonCount, specialLimit, true);
	static const char witches[][] = {"witch", "witch_bride"};
	for (int i = 0; i < sizeof(witches); i++)
	{
		entity = -1;
		while (g_SavedEntityCount - commonCount < specialLimit && (entity = FindEntityByClassname(entity, witches[i])) != -1)
			SaveEntitySnapshot(entity);
	}
	CollectSpecialClients(commonCount, specialLimit, false);
	int infectedSavedCount = g_SavedEntityCount;
	CaptureNearbyProjectiles();
	CaptureNearbyAcidPools();
	DebugMessage("感染者快照：普通 %d，特感及首领 %d。", commonCount, infectedSavedCount - commonCount);
	CaptureSharedSupplies();
	CaptureWorldProgress();
}

void CaptureNearbyAcidPools()
{
	int entity = -1;
	int saved;
	while ((entity = FindEntityByClassname(entity, "insect_swarm")) != -1 && g_SavedEntityCount < MAX_TRACKED_ENTITIES)
	{
		if (!IsValidEntity(entity) || !IsNearHumanSurvivor(entity, 1800.0))
			continue;
		SavedEntity snapshot;
		strcopy(snapshot.classname, sizeof(snapshot.classname), "restore_insect_swarm");
		GetEntPropVector(entity, Prop_Send, "m_vecOrigin", snapshot.origin);
		GetEntPropVector(entity, Prop_Send, "m_angRotation", snapshot.angles);
		// The engine does not expose a stable acid lifetime property on every build.
		// Keep a best-effort remaining lifetime when a known field is present.
		static const char expiryProps[][] = {"m_flExpireTime", "m_flTimeToDie", "m_flFadeOutTime"};
		for (int i = 0; i < sizeof(expiryProps); i++)
		{
			float expiry;
			if (HasEntProp(entity, Prop_Send, expiryProps[i]))
				expiry = GetEntPropFloat(entity, Prop_Send, expiryProps[i]);
			else if (HasEntProp(entity, Prop_Data, expiryProps[i]))
				expiry = GetEntPropFloat(entity, Prop_Data, expiryProps[i]);
			if (expiry > GetGameTime())
			{
				snapshot.remaining = expiry - GetGameTime();
				break;
			}
		}
		g_SavedEntities.PushArray(snapshot, sizeof(snapshot));
		g_SavedEntityCount++;
		saved++;
	}
	if (saved > 0)
		DebugMessage("附近酸液池快照：%d 个。", saved);
}

void CollectSpecialClients(int commonCount, int limit, bool tank)
{
	for (int client = 1; client <= MaxClients && g_SavedEntityCount - commonCount < limit; client++)
	{
		if (!IsClientInGame(client) || GetClientTeam(client) != 3 || !IsPlayerAlive(client))
			continue;
		int zombieClass = GetEntProp(client, Prop_Send, "m_zombieClass");
		if ((zombieClass == 8) != tank || GetEntProp(client, Prop_Send, "m_isGhost") != 0)
			continue;
		SaveSpecialSnapshot(client);
	}
}

void CaptureSharedSupplies()
{
	g_SavedSharedSupplyCount = 0;
	if (!g_CvarSaveSharedSupplies.BoolValue)
		return;
	int maximum = g_CvarSharedSupplyLimit.IntValue;
	if (maximum <= 0)
		return;
	static const char classes[][] =
	{
		"weapon_ammo_spawn",
		"weapon_first_aid_kit_spawn",
		"weapon_defibrillator_spawn",
		"weapon_pain_pills_spawn",
		"weapon_adrenaline_spawn",
		"weapon_pipe_bomb_spawn",
		"weapon_molotov_spawn",
		"weapon_vomitjar_spawn",
		"weapon_upgradepack_explosive_spawn",
		"weapon_upgradepack_incendiary_spawn",
		"weapon_gascan_spawn",
		"weapon_propanetank_spawn",
		"weapon_oxygentank_spawn"
	};
	for (int classIndex = 0; classIndex < sizeof(classes) && g_SavedSharedSupplyCount < maximum; classIndex++)
	{
		int entity = -1;
		while ((entity = FindEntityByClassname(entity, classes[classIndex])) != -1 && g_SavedSharedSupplyCount < maximum)
		{
			if (entity <= MaxClients || !IsValidEntity(entity))
				continue;
			SavedEntity snapshot;
			GetEntityClassname(entity, snapshot.classname, sizeof(snapshot.classname));
			GetEntPropVector(entity, Prop_Send, "m_vecOrigin", snapshot.origin);
			GetEntPropVector(entity, Prop_Send, "m_angRotation", snapshot.angles);
			g_SavedSharedSupplies[g_SavedSharedSupplyCount++] = snapshot;
		}
	}
}

void SaveSpecialSnapshot(int client)
{
	int zombieClass = GetEntProp(client, Prop_Send, "m_zombieClass");
	if (zombieClass < 1 || zombieClass > 8)
		return;
	SavedEntity snapshot;
	Format(snapshot.classname, sizeof(snapshot.classname), "special_%d", zombieClass);
	GetClientAbsOrigin(client, snapshot.origin);
	GetClientAbsAngles(client, snapshot.angles);
	g_SavedEntities.PushArray(snapshot, sizeof(snapshot));
	g_SavedEntityCount++;
}

void SaveEntitySnapshot(int entity)
{
	if (entity <= MaxClients || !IsValidEntity(entity))
		return;
	SavedEntity snapshot;
	GetEntityClassname(entity, snapshot.classname, sizeof(snapshot.classname));
	GetEntPropVector(entity, Prop_Send, "m_vecOrigin", snapshot.origin);
	GetEntPropVector(entity, Prop_Send, "m_angRotation", snapshot.angles);
	if (HasEntProp(entity, Prop_Data, "m_vecVelocity"))
		GetEntPropVector(entity, Prop_Data, "m_vecVelocity", snapshot.velocity);
	g_SavedEntities.PushArray(snapshot, sizeof(snapshot));
	g_SavedEntityCount++;
}

void CaptureNearbyProjectiles()
{
	static const char classes[][] = {"pipe_bomb_projectile", "molotov_projectile", "vomitjar_projectile", "grenade_launcher_projectile", "spitter_projectile"};
	int saved;
	for (int classIndex = 0; classIndex < sizeof(classes) && g_SavedEntityCount < MAX_TRACKED_ENTITIES; classIndex++)
	{
		int entity = -1;
		while ((entity = FindEntityByClassname(entity, classes[classIndex])) != -1 && g_SavedEntityCount < MAX_TRACKED_ENTITIES)
		{
			if (!IsValidEntity(entity) || !IsNearHumanSurvivor(entity, 1800.0))
				continue;
			SavedEntity snapshot;
			GetEntityClassname(entity, snapshot.classname, sizeof(snapshot.classname));
			GetEntPropVector(entity, Prop_Send, "m_vecOrigin", snapshot.origin);
			GetEntPropVector(entity, Prop_Send, "m_angRotation", snapshot.angles);
			if (HasEntProp(entity, Prop_Data, "m_vecVelocity"))
				GetEntPropVector(entity, Prop_Data, "m_vecVelocity", snapshot.velocity);
			float detonateAt;
			if (HasEntProp(entity, Prop_Send, "m_flDetonateTime"))
				detonateAt = GetEntPropFloat(entity, Prop_Send, "m_flDetonateTime");
			else if (HasEntProp(entity, Prop_Data, "m_flDetonateTime"))
				detonateAt = GetEntPropFloat(entity, Prop_Data, "m_flDetonateTime");
			if (detonateAt > GetGameTime())
				snapshot.remaining = detonateAt - GetGameTime();
			if (HasEntProp(entity, Prop_Send, "m_bIsIncendiary"))
				snapshot.extra = GetEntProp(entity, Prop_Send, "m_bIsIncendiary");
			g_SavedEntities.PushArray(snapshot, sizeof(snapshot));
			g_SavedEntityCount++;
			saved++;
		}
	}
	if (saved > 0)
		DebugMessage("附近活动投掷物快照：%d 个。", saved);
}

bool IsNearHumanSurvivor(int entity, float maximumDistance)
{
	float origin[3], playerOrigin[3];
	GetEntPropVector(entity, Prop_Send, "m_vecOrigin", origin);
	float maximumSquared = maximumDistance * maximumDistance;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (!IsHumanClient(client) || !IsPlayerAlive(client))
			continue;
		GetClientAbsOrigin(client, playerOrigin);
		if (GetVectorDistance(origin, playerOrigin, true) <= maximumSquared)
			return true;
	}
	return false;
}

void AddInfectedQueries(Transaction transaction, int sequence)
{
	char query[512];
	for (int i = 0; i < g_SavedEntityCount; i++)
	{
		SavedEntity snapshot;
		g_SavedEntities.GetArray(i, snapshot, sizeof(snapshot));
		char escapedClass[128];
		SQL_EscapeString(g_Database, snapshot.classname, escapedClass, sizeof(escapedClass));
		Format(query, sizeof(query), "INSERT INTO entities(match_id,seq,entity_index,classname,x,y,z,pitch,yaw,velx,vely,velz,remaining,extra) VALUES(%d,%d,%d,'%s',%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d)", g_CurrentMatchId, sequence, i, escapedClass, snapshot.origin[0], snapshot.origin[1], snapshot.origin[2], snapshot.angles[0], snapshot.angles[1], snapshot.velocity[0], snapshot.velocity[1], snapshot.velocity[2], snapshot.remaining, snapshot.extra);
		transaction.AddQuery(query, 1);
	}
}

void RestoreEntities(int matchId, int sequence, bool clearCurrent = true)
{
	char query[256];
	// Supplies are recreated only during the first pass. A delayed infected
	// recheck must never duplicate pickups that already spawned successfully.
	bool restoreSupplies = clearCurrent && g_CvarRestoreSharedSupplies.BoolValue && HasSavedSharedSupplies(matchId, sequence);
	int savedKinds = GetSavedInfectedKinds(matchId, sequence);
	int clearKinds = savedKinds;
	if (clearCurrent)
	{
		Format(query, sizeof(query), "SELECT flags FROM checkpoints WHERE match_id=%d AND seq=%d", matchId, sequence);
		DBResultSet checkpoint = SQL_Query(g_Database, query);
		if (checkpoint != null && checkpoint.FetchRow())
		{
			int flags = checkpoint.FetchInt(0);
			if ((flags & SNAPSHOT_FLAG_COMMON_CAPTURED) != 0)
				clearKinds |= 1;
			if ((flags & SNAPSHOT_FLAG_SPECIAL_CAPTURED) != 0)
				clearKinds |= 2;
		}
		delete checkpoint;
	}
	Format(query, sizeof(query), "SELECT entity_index,classname,x,y,z,pitch,yaw,velx,vely,velz,remaining,extra FROM entities WHERE match_id=%d AND seq=%d ORDER BY entity_index", matchId, sequence);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
		return;
	if (restoreSupplies)
		ClearCurrentSharedSupplies();
	if (clearCurrent && clearKinds != 0)
		ClearCurrentInfected(clearKinds);
	int targetCommon;
	int targetSpecial[9];
	int targetWitch;
	int currentCommon = clearCurrent ? 0 : CountCurrentInfected("infected");
	int currentWitch = clearCurrent ? 0 : CountCurrentInfected("witch") + CountCurrentInfected("witch_bride");
	int currentSpecial[9];
	for (int zombieClass = 0; zombieClass <= 8; zombieClass++)
	{
		targetSpecial[zombieClass] = 0;
		currentSpecial[zombieClass] = 0;
	}
	if (!clearCurrent)
	{
		for (int zombieClass = 1; zombieClass <= 8; zombieClass++)
			currentSpecial[zombieClass] = CountCurrentSpecial(zombieClass);
	}
	ConVar directorNoSpecials = FindConVar("director_no_specials");
	int previousDirectorNoSpecials = -1;
	if (directorNoSpecials != null)
	{
		previousDirectorNoSpecials = directorNoSpecials.IntValue;
		directorNoSpecials.IntValue = 0;
	}
	char classname[64];
	int requested;
	int spawned;
	while (result.FetchRow())
	{
		int entityIndex = result.FetchInt(0);
		result.FetchString(1, classname, sizeof(classname));
		float origin[3];
		float angles[3];
		for (int i = 0; i < 3; i++)
			origin[i] = result.FetchFloat(i + 2);
		angles[0] = result.FetchFloat(5);
		angles[1] = result.FetchFloat(6);
		angles[2] = 0.0;
		if (entityIndex < 0)
		{
			if (restoreSupplies && IsSharedSupplyClass(classname))
				SpawnSharedSupply(classname, origin, angles);
		}
		else if (StrEqual(classname, "infected", false))
		{
			targetCommon++;
			if (clearCurrent || currentCommon < targetCommon)
			{
				requested++;
				if (L4D_SpawnCommonInfected(origin, angles) > 0)
				{
					spawned++;
					currentCommon++;
				}
			}
		}
		else if (StrEqual(classname, "witch", false))
		{
			targetWitch++;
			if (clearCurrent || currentWitch < targetWitch)
			{
				requested++;
				if (SpawnRestoreWitch(classname, origin, angles) > 0)
				{
					spawned++;
					currentWitch++;
				}
			}
		}
		else if (StrEqual(classname, "witch_bride", false))
		{
			targetWitch++;
			if (clearCurrent || currentWitch < targetWitch)
			{
				requested++;
				if (SpawnRestoreWitch(classname, origin, angles) > 0)
				{
					spawned++;
					currentWitch++;
				}
			}
		}
		else if (StrContains(classname, "special_", false) == 0)
		{
			int zombieClass = StringToInt(classname[8]);
			if (zombieClass < 1 || zombieClass > 8)
				continue;
			targetSpecial[zombieClass]++;
			if (clearCurrent || currentSpecial[zombieClass] < targetSpecial[zombieClass])
			{
				requested++;
				if (SpawnRestoreSpecial(zombieClass, origin, angles) > 0)
				{
					spawned++;
					currentSpecial[zombieClass]++;
				}
			}
		}
		else if (clearCurrent && IsRestorableProjectile(classname))
		{
			float velocity[3];
			for (int i = 0; i < 3; i++)
				velocity[i] = result.FetchFloat(7 + i);
				float remaining = result.FetchFloat(10);
			int extra = result.FetchInt(11);
			requested++;
			if (SpawnSavedProjectile(classname, origin, angles, velocity, remaining, extra) > 0)
				spawned++;
		}
		else if (clearCurrent && StrEqual(classname, "restore_insect_swarm", false))
		{
			requested++;
			if (SpawnSavedAcidPool(origin) > 0)
				spawned++;
		}
	}
	result.Close();
	if (!clearCurrent)
		AdjustSavedAcidPoolLifetimes(matchId, sequence);
	if (previousDirectorNoSpecials >= 0)
		directorNoSpecials.IntValue = previousDirectorNoSpecials;
	DebugMessage("感染者及投掷效果恢复：请求 %d，成功 %d，未生成 %d。", requested, spawned, requested - spawned);
}

void AdjustSavedAcidPoolLifetimes(int matchId, int sequence)
{
	char query[256];
	Format(query, sizeof(query), "SELECT x,y,z,remaining FROM entities WHERE match_id=%d AND seq=%d AND classname='restore_insect_swarm' AND remaining>0", matchId, sequence);
	DBResultSet rows = SQL_Query(g_Database, query);
	if (rows == null)
		return;
	bool adjusted[MAX_TRACKED_ENTITIES];
	int changed;
	while (rows.FetchRow())
	{
		float origin[3];
		for (int axis = 0; axis < 3; axis++)
			origin[axis] = rows.FetchFloat(axis);
		float remaining = rows.FetchFloat(3);
		int best;
		float nearest = 128.0 * 128.0;
		int entity = -1;
		while ((entity = FindEntityByClassname(entity, "insect_swarm")) != -1)
		{
			if (entity >= MAX_TRACKED_ENTITIES || adjusted[entity] || !IsValidEntity(entity))
				continue;
			float position[3];
			GetEntPropVector(entity, Prop_Send, "m_vecOrigin", position);
			float distance = GetVectorDistance(origin, position, true);
			if (distance < nearest)
			{
				nearest = distance;
				best = entity;
			}
		}
		if (best <= 0)
			continue;
		adjusted[best] = true;
		static const char expiryProps[][] = {"m_flExpireTime", "m_flTimeToDie", "m_flFadeOutTime"};
		for (int i = 0; i < sizeof(expiryProps); i++)
		{
			if (HasEntProp(best, Prop_Send, expiryProps[i]))
			{
				SetEntPropFloat(best, Prop_Send, expiryProps[i], GetGameTime() + remaining);
				changed++;
				break;
			}
			if (HasEntProp(best, Prop_Data, expiryProps[i]))
			{
				SetEntPropFloat(best, Prop_Data, expiryProps[i], GetGameTime() + remaining);
				changed++;
				break;
			}
		}
	}
	rows.Close();
	if (changed > 0)
		DebugMessage("已调整 %d 个酸液池的剩余时间。", changed);
}

bool IsRestorableProjectile(const char[] classname)
{
	return StrEqual(classname, "pipe_bomb_projectile", false)
		|| StrEqual(classname, "molotov_projectile", false)
		|| StrEqual(classname, "vomitjar_projectile", false)
		|| StrEqual(classname, "grenade_launcher_projectile", false)
		|| StrEqual(classname, "spitter_projectile", false);
}

int SpawnSavedAcidPool(const float origin[3])
{
	if (GetFeatureStatus(FeatureType_Native, "L4D2_SpitterPrj") != FeatureStatus_Available)
		return -1;
	float start[3], angles[3], velocity[3];
	start = origin;
	start[2] += 24.0;
	angles[0] = 90.0;
	angles[1] = 0.0;
	angles[2] = 0.0;
	velocity[0] = 0.0;
	velocity[1] = 0.0;
	velocity[2] = -600.0;
	// Ask the game to create the acid from a real Spitter projectile so the
	// resulting pool has the normal damage trigger and particle effects.
	int projectile = L4D2_SpitterPrj(0, start, angles, velocity);
	if (projectile > MaxClients && IsValidEntity(projectile))
		return projectile;
	return -1;
}

int SpawnSavedProjectile(const char[] classname, const float origin[3], const float angles[3], const float velocity[3], float remaining, int extra)
{
	int entity = -1;
	if (StrEqual(classname, "pipe_bomb_projectile", false) && GetFeatureStatus(FeatureType_Native, "L4D_PipeBombPrj") == FeatureStatus_Available)
		entity = L4D_PipeBombPrj(0, origin, angles, true, velocity);
	else if (StrEqual(classname, "molotov_projectile", false) && GetFeatureStatus(FeatureType_Native, "L4D_MolotovPrj") == FeatureStatus_Available)
		entity = L4D_MolotovPrj(0, origin, angles, velocity);
	else if (StrEqual(classname, "vomitjar_projectile", false) && GetFeatureStatus(FeatureType_Native, "L4D2_VomitJarPrj") == FeatureStatus_Available)
		entity = L4D2_VomitJarPrj(0, origin, angles, velocity);
	else if (StrEqual(classname, "grenade_launcher_projectile", false) && GetFeatureStatus(FeatureType_Native, "L4D2_GrenadeLauncherPrj") == FeatureStatus_Available)
		entity = L4D2_GrenadeLauncherPrj(0, origin, angles, velocity, NULL_VECTOR, extra != 0);
	else if (StrEqual(classname, "spitter_projectile", false) && GetFeatureStatus(FeatureType_Native, "L4D2_SpitterPrj") == FeatureStatus_Available)
		entity = L4D2_SpitterPrj(0, origin, angles, velocity);
	if (entity > MaxClients && IsValidEntity(entity) && remaining > 0.0)
	{
		if (HasEntProp(entity, Prop_Send, "m_flDetonateTime"))
			SetEntPropFloat(entity, Prop_Send, "m_flDetonateTime", GetGameTime() + remaining);
		else if (HasEntProp(entity, Prop_Data, "m_flDetonateTime"))
			SetEntPropFloat(entity, Prop_Data, "m_flDetonateTime", GetGameTime() + remaining);
	}
	return entity;
}

int CountCurrentInfected(const char[] classname)
{
	int count;
	int entity = -1;
	while ((entity = FindEntityByClassname(entity, classname)) != -1)
	{
		if (IsValidEntity(entity))
			count++;
	}
	return count;
}

int CountCurrentSpecial(int zombieClass)
{
	int count;
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && GetClientTeam(client) == 3 && IsPlayerAlive(client)
			&& GetEntProp(client, Prop_Send, "m_zombieClass") == zombieClass)
			count++;
	}
	return count;
}

int FindRestoreSpawnTarget()
{
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsHumanClient(client) && IsPlayerAlive(client))
			return client;
	}
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && GetClientTeam(client) == 2 && IsPlayerAlive(client))
			return client;
	}
	return 0;
}

int SpawnRestoreSpecial(int zombieClass, const float origin[3], const float angles[3])
{
	int spawned;
	if (zombieClass == 8 && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnTank") == FeatureStatus_Available)
		spawned = L4D2_SpawnTank(origin, angles);
	else if (zombieClass > 0 && zombieClass < 8 && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnSpecial") == FeatureStatus_Available)
		spawned = L4D2_SpawnSpecial(zombieClass, origin, angles);
	if (spawned > 0)
		return spawned;

	int target = FindRestoreSpawnTarget();
	if (target <= 0 || GetFeatureStatus(FeatureType_Native, "L4D_GetRandomPZSpawnPosition") != FeatureStatus_Available)
		return 0;
	float fallback[3];
	if (!L4D_GetRandomPZSpawnPosition(target, zombieClass, 30, fallback))
		return 0;
	if (zombieClass == 8 && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnTank") == FeatureStatus_Available)
		return L4D2_SpawnTank(fallback, angles);
	if (zombieClass > 0 && zombieClass < 8 && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnSpecial") == FeatureStatus_Available)
		return L4D2_SpawnSpecial(zombieClass, fallback, angles);
	return 0;
}

int SpawnRestoreWitch(const char[] classname, const float origin[3], const float angles[3])
{
	int spawned;
	if (StrEqual(classname, "witch", false) && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnWitch") == FeatureStatus_Available)
		spawned = L4D2_SpawnWitch(origin, angles);
	else if (StrEqual(classname, "witch_bride", false) && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnWitchBride") == FeatureStatus_Available)
		spawned = L4D2_SpawnWitchBride(origin, angles);
	if (spawned > 0)
		return spawned;
	int target = FindRestoreSpawnTarget();
	if (target <= 0 || GetFeatureStatus(FeatureType_Native, "L4D_GetRandomPZSpawnPosition") != FeatureStatus_Available)
		return 0;
	float fallback[3];
	if (!L4D_GetRandomPZSpawnPosition(target, 1, 30, fallback))
		return 0;
	if (StrEqual(classname, "witch", false) && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnWitch") == FeatureStatus_Available)
		return L4D2_SpawnWitch(fallback, angles);
	if (StrEqual(classname, "witch_bride", false) && GetFeatureStatus(FeatureType_Native, "L4D2_SpawnWitchBride") == FeatureStatus_Available)
		return L4D2_SpawnWitchBride(fallback, angles);
	return 0;
}

int GetSavedInfectedKinds(int matchId, int sequence)
{
	char query[320];
	Format(query, sizeof(query), "SELECT MAX(classname='infected'),MAX(classname IN ('witch','witch_bride') OR classname GLOB 'special_[1-8]') FROM entities WHERE match_id=%d AND seq=%d AND entity_index>=0", matchId, sequence);
	DBResultSet rows = SQL_Query(g_Database, query);
	int kinds;
	if (rows != null && rows.FetchRow())
		kinds = rows.FetchInt(0) | (rows.FetchInt(1) << 1);
	delete rows;
	return kinds;
}

bool HasSavedSharedSupplies(int matchId, int sequence)
{
	char query[192];
	Format(query, sizeof(query), "SELECT 1 FROM entities WHERE match_id=%d AND seq=%d AND entity_index<0 LIMIT 1", matchId, sequence);
	DBResultSet result = SQL_Query(g_Database, query);
	bool found = result != null && result.FetchRow();
	if (result != null)
		result.Close();
	return found;
}

bool IsSharedSupplyClass(const char[] classname)
{
	static const char classes[][] =
	{
		"weapon_ammo_spawn",
		"weapon_first_aid_kit_spawn",
		"weapon_defibrillator_spawn",
		"weapon_pain_pills_spawn",
		"weapon_adrenaline_spawn",
		"weapon_pipe_bomb_spawn",
		"weapon_molotov_spawn",
		"weapon_vomitjar_spawn",
		"weapon_upgradepack_explosive_spawn",
		"weapon_upgradepack_incendiary_spawn",
		"weapon_gascan_spawn",
		"weapon_propanetank_spawn",
		"weapon_oxygentank_spawn"
	};
	for (int i = 0; i < sizeof(classes); i++)
	{
		if (StrEqual(classname, classes[i], false))
			return true;
	}
	return false;
}

void ClearCurrentSharedSupplies()
{
	static const char classes[][] =
	{
		"weapon_ammo_spawn",
		"weapon_first_aid_kit_spawn",
		"weapon_defibrillator_spawn",
		"weapon_pain_pills_spawn",
		"weapon_adrenaline_spawn",
		"weapon_pipe_bomb_spawn",
		"weapon_molotov_spawn",
		"weapon_vomitjar_spawn",
		"weapon_upgradepack_explosive_spawn",
		"weapon_upgradepack_incendiary_spawn",
		"weapon_gascan_spawn",
		"weapon_propanetank_spawn",
		"weapon_oxygentank_spawn"
	};
	for (int classIndex = 0; classIndex < sizeof(classes); classIndex++)
	{
		RemoveEntitiesByClass(classes[classIndex]);
	}
}

void SpawnSharedSupply(const char[] classname, const float origin[3], const float angles[3])
{
	int entity = CreateEntityByName(classname);
	if (entity == -1)
	{
		LogError("无法重建共享补给实体 %s。", classname);
		return;
	}
	DispatchSpawn(entity);
	TeleportEntity(entity, origin, angles, NULL_VECTOR);
}

void ClearCurrentInfected(int kinds)
{
	if (kinds & 1)
		RemoveEntitiesByClass("infected");
	if ((kinds & 2) == 0)
		return;
	RemoveEntitiesByClass("witch");
	RemoveEntitiesByClass("witch_bride");
	for (int client = 1; client <= MaxClients; client++)
	{
		if (IsClientInGame(client) && GetClientTeam(client) == 3 && IsPlayerAlive(client))
			ForcePlayerSuicide(client);
	}
}

void RemoveEntitiesByClass(const char[] classname)
{
	int current = FindEntityByClassname(-1, classname);
	while (current != -1)
	{
		int next = FindEntityByClassname(current, classname);
		RemoveEntity(current);
		current = next;
	}
}
