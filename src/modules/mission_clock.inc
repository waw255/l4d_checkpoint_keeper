int FindMissionDurationResource()
{
	int resource = EntRefToEntIndex(g_MissionDurationResourceRef);
	if (resource > MaxClients && IsValidEntity(resource))
		return resource;
	float now = GetEngineTime();
	if (now < g_MissionDurationSearchAfter)
		return -1;
	g_MissionDurationSearchAfter = now + 1.0;
	resource = FindEntityByClassname(-1, "terror_player_manager");
	if (resource <= MaxClients || !IsValidEntity(resource) || !HasEntProp(resource, Prop_Send, "m_missionDuration"))
		return -1;
	g_MissionDurationResourceRef = EntIndexToEntRef(resource);
	g_MissionHasWipes = HasEntProp(resource, Prop_Send, "m_missionWipes");
	SDKHook(resource, SDKHook_ThinkPost, OnMissionResourceThinkPost);
	return resource;
}

public void OnMissionResourceThinkPost(int entity)
{
	if (g_MissionDurationOverrideActive && entity == EntRefToEntIndex(g_MissionDurationResourceRef))
		ApplyMissionDurationOverride();
}

// CTerrorPlayerResource refreshes these fields from the director every
// 0.1 s. The networked values can change even within the same game second.
int GetMissionDurationForSnapshot()
{
	if (g_MissionDurationOverrideActive)
	{
		float elapsed = GetGameTime() - g_MissionClockGameStart;
		if (g_MissionClockPaused || elapsed <= 0.0)
			return g_MissionDurationOverrideBase;
		return g_MissionDurationOverrideBase + RoundToFloor(elapsed);
	}
	int resource = FindMissionDurationResource();
	return resource > MaxClients ? GetEntProp(resource, Prop_Send, "m_missionDuration") : -1;
}

int GetMissionWipesForSnapshot()
{
	if (g_MissionDurationOverrideActive && g_MissionWipes >= 0)
		return g_MissionWipes;
	int resource = FindMissionDurationResource();
	return resource > MaxClients && g_MissionHasWipes ? GetEntProp(resource, Prop_Send, "m_missionWipes") : -1;
}

void PersistMissionClock()
{
	if (!g_MissionDurationOverrideActive || g_CvarMissionDurationState == null)
		return;
	char value[96];
	Format(value, sizeof(value), "v2:%d:%d:%.3f:%d", g_MissionClockMatch, GetMissionDurationForSnapshot(), GetGameTime(), g_MissionWipes);
	g_CvarMissionDurationState.SetString(value);
}

void SetMissionClockPaused(bool paused)
{
	if (!g_MissionDurationOverrideActive || g_MissionClockPaused == paused)
		return;
	g_MissionDurationOverrideBase = GetMissionDurationForSnapshot();
	g_MissionClockGameStart = GetGameTime();
	g_MissionClockPaused = paused;
	PersistMissionClock();
}

void StartMissionDurationOverride(int seconds, int wipes)
{
	if (seconds < 0)
	{
		ClearMissionDurationOverride();
		return;
	}
	g_MissionClockMatch = g_CurrentMatchId;
	g_MissionDurationOverrideBase = seconds;
	g_MissionClockGameStart = GetGameTime();
	g_MissionDurationOverrideActive = true;
	g_MissionClockPaused = false;
	g_MissionWipes = wipes;
	PersistMissionClock();
	ApplyMissionDurationOverride();
}

// Called only after the current match has been identified. Never carry a
// display override into another game just because it uses the same map.
void LoadMissionDurationOverride()
{
	if (g_MissionDurationOverrideActive)
	{
		if (g_MissionClockMatch != g_CurrentMatchId)
			ClearMissionDurationOverride();
		else if (!g_ProtectionActive)
			SetMissionClockPaused(false);
		return;
	}
	char value[96], parts[5][24];
	g_CvarMissionDurationState.GetString(value, sizeof(value));
	if (value[0] == '\0')
		return;
	int count = ExplodeString(value, ":", parts, sizeof(parts), sizeof(parts[]));
	if (count == 5 && StrEqual(parts[0], "v2") && StringToInt(parts[1]) == g_CurrentMatchId)
	{
		float elapsed = GetGameTime() - StringToFloat(parts[3]);
		StartMissionDurationOverride(StringToInt(parts[2]) + (elapsed > 0.0 ? RoundToFloor(elapsed) : 0), StringToInt(parts[4]));
		return;
	}
	ClearMissionDurationOverride();
}

void ClearMissionDurationOverride()
{
	g_MissionDurationOverrideActive = false;
	g_MissionClockPaused = false;
	g_MissionClockMatch = 0;
	g_MissionWipes = -1;
	g_MissionDurationOverrideBase = 0;
	g_MissionClockGameStart = 0.0;
	if (g_CvarMissionDurationState != null)
		g_CvarMissionDurationState.SetString("");
}

public void Event_MissionLost(Event event, const char[] name, bool dontBroadcast)
{
	if (!g_RescuePending)
		SealCampaignRound();
	if (g_MissionDurationOverrideActive && g_MissionWipes >= 0 && g_CurrentMatchId == g_MissionClockMatch && !g_RescuePending)
	{
		g_MissionWipes++;
		PersistMissionClock();
	}
}

void ApplyMissionDurationOverride()
{
	if (!g_MissionDurationOverrideActive || g_MissionClockMatch != g_CurrentMatchId || !g_CvarEnabled.BoolValue)
		return;
	int resource = FindMissionDurationResource();
	if (resource <= MaxClients)
		return;
	int duration = GetMissionDurationForSnapshot();
	if (GetEntProp(resource, Prop_Send, "m_missionDuration") != duration)
		SetEntProp(resource, Prop_Send, "m_missionDuration", duration);
	if (g_MissionWipes >= 0 && g_MissionHasWipes && GetEntProp(resource, Prop_Send, "m_missionWipes") != g_MissionWipes)
		SetEntProp(resource, Prop_Send, "m_missionWipes", g_MissionWipes);
}
