// Human survivors being restored or already dead can veto a team snapshot.
// Incapacitated survivors are valid snapshot members and retain their state.
// The last departing player is captured with departing=0 for solo restores.
void GetSnapshotBlockReason(int departing, char[] reason, int maxlength)
{
	reason[0] = '\0';
	if (g_RescuePending)
		FormatKeeperMessage(reason, maxlength, "save.reject.rescue_pending", "正在重开章节，请等新回合开始。");
	else if (!g_DatabaseReady)
		FormatKeeperMessage(reason, maxlength, "save.reject.database_not_ready", "数据库尚未就绪。");
	else if (!g_CvarEnabled.BoolValue)
		FormatKeeperMessage(reason, maxlength, "save.reject.disabled", "存档插件已关闭。");
	else if (!IsSupportedGameMode())
		FormatKeeperMessage(reason, maxlength, "save.reject.unsupported_mode", "当前游戏模式不支持保存。");
	else if (g_RestoreIntroPending || g_RestoreInProgress)
		FormatKeeperMessage(reason, maxlength, "save.reject.restore_pending", "记录点恢复尚未完成，请稍后再保存。");
	else if (g_NaturalTransition || g_RoundStatsSealed)
		FormatKeeperMessage(reason, maxlength, "save.reject.round_ended", "本回合已结束，请等待新回合。");
	else if (g_StatsRestoreInFlight)
		FormatKeeperMessage(reason, maxlength, "save.reject.stats_pending", "统计正在恢复，请稍后再试。");
	else if (g_SnapshotInFlight)
		FormatKeeperMessage(reason, maxlength, "save.reject.write_pending", "上一条记录点仍在写入，请稍后再试。");
	if (reason[0] != '\0')
		return;

	int count = CountHumanPlayers();
	if (count < g_CvarMinPlayers.IntValue)
	{
		FormatKeeperMessage(reason, maxlength, "save.reject.min_players", "在场真人幸存者 {player_count:%d} 人，至少需要 {required_count:%d} 人。", count, g_CvarMinPlayers.IntValue);
		return;
	}
	EnsureCurrentMatch();
	if (g_CurrentMatchId <= 0)
	{
		FormatKeeperMessage(reason, maxlength, "save.reject.match_not_ready", "当前对局尚未就绪。");
		return;
	}

	for (int client = 1; client <= MaxClients; client++)
	{
		if (client == departing || !IsHumanClient(client))
			continue;
		if (g_ReconnectPending[client])
			FormatKeeperMessage(reason, maxlength, "save.reject.player_restore_pending", "{player:%N} 正在恢复个人状态。", client);
		else if (!IsPlayerAlive(client))
			FormatKeeperMessage(reason, maxlength, "save.reject.player_dead", "{player:%N} 已死亡。", client);
		else
			continue;
		return;
	}
}

// A menu request needs an actionable answer even with debug turned off.
// Internal checkpoints have no requester. Suppress repeated trigger touches.
bool RejectSnapshot(int requester, int flags, const char[] source, const char[] reason)
{
	if (!g_CvarDebug.BoolValue)
	{
		if (requester >= 0)
		SendKeeperMessage(requester, true, "chat.save.validation_failed", "{prefix}保存失败，{reason:%s}", reason);
		return false;
	}
	if (flags & SNAPSHOT_FLAG_ADMIN)
	{
		DebugMessage("%s保存失败，%s", source, reason);
		return false;
	}
	static char lastReason[192];
	static int lastTime;
	int now = GetTime();
	if (!StrEqual(lastReason, reason) || now - lastTime >= 10)
	{
		strcopy(lastReason, sizeof(lastReason), reason);
		lastTime = now;
		DebugMessage("%s保存跳过，%s", source, reason);
	}
	return false;
}
