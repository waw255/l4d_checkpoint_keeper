// Use the game's same-map restart. Confirm the new round before counting
// a restart, and never generate artificial player death events.
void RestartChapterForRescue()
{
	if (g_RescuePending || g_RestoreInProgress || !g_CvarEnabled.BoolValue || !IsSupportedGameMode()
		|| GetFeatureStatus(FeatureType_Native, "L4D_RestartScenarioFromVote") != FeatureStatus_Available)
		return;
	EnsureCurrentMatch();
	FlushAllStatistics();
	EndRestoreProtection(false);
	g_RescueMatchId = g_CurrentMatchId;
	strcopy(g_RescueMap, sizeof(g_RescueMap), g_CurrentMap);
	g_RescuePending = true;
	SendKeeperMessage(0, false, "chat.rescue.vote_passed", "{prefix}救援投票通过，正在重开当前章节。");
	if (!L4D_RestartScenarioFromVote(g_CurrentMap))
	{
		g_RescuePending = false;
		SendKeeperMessage(0, false, "chat.rescue.restart_rejected", "{prefix}游戏未接受重开请求。");
		return;
	}
	// A rescue reloads this chapter. Seal the live counters before OnMapStart
	// so their campaign totals survive the map reset and can be reapplied.
	SealCampaignRound();
	CreateTimer(60.0, Timer_RescueTimeout, g_LastRescueVoteAt);
}

public Action Timer_RescueTimeout(Handle timer, any voteTime)
{
	if (g_RescuePending && voteTime == g_LastRescueVoteAt)
	{
		g_RescuePending = false;
		LogError("未收到本章重开事件，已解除等待状态，本次未计入重启次数。");
	}
	return Plugin_Stop;
}

public void Event_KeeperRoundStart(Event event, const char[] name, bool dontBroadcast)
{
	BeginWorldRound();
	g_RoundStatsSealed = false;
	CreateTimer(0.5, Timer_ApplyCampaignTotals, g_CampaignGeneration, TIMER_FLAG_NO_MAPCHANGE);
	// A normal chapter transition is not a player reconnect. The transition
	// guard remains until a real disconnect in this chapter.
	if (!g_RescuePending)
		g_SuppressReconnectRestore = false;
	if (!g_RescuePending)
		return;
	g_RescuePending = false;
	g_SuppressReconnectRestore = false;
	g_ChapterTransitionRestoreBlock = false;
	g_ChapterTransitionMapReady = false;
	if (!StrEqual(g_RescueMap, g_CurrentMap, false))
		return;

	ResetReconnectCache();
	CreateTimer(0.5, Timer_ApplyCampaignTotals, g_CampaignGeneration, TIMER_FLAG_NO_MAPCHANGE);
	g_LastSnapshotAt = GetTime();
	g_LastSnapshotAttemptAt = 0;
	for (int client = 1; client <= MaxClients; client++)
		g_ReconnectPending[client] = false;
	if (g_RescueMatchId <= 0 || !g_DatabaseReady)
		return;
	char query[256];
	Format(query, sizeof(query), "INSERT INTO rescue_statistics(match_id,restarts) VALUES(%d,1) ON CONFLICT(match_id) DO UPDATE SET restarts=restarts+1", g_RescueMatchId);
	if (!SQL_FastQuery(g_Database, query))
	{
		LogError("无法记录对局 %d 的救援重启次数。", g_RescueMatchId);
		return;
	}
	Format(query, sizeof(query), "SELECT restarts FROM rescue_statistics WHERE match_id=%d", g_RescueMatchId);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result != null && result.FetchRow())
		SendKeeperMessage(0, false, "chat.rescue.restarted", "{prefix}本章已重开，本局已救援重启 {count:%d} 次。", result.FetchInt(0));
	delete result;
}
