public Action Command_OpenMenu(int client, int args)
{
	if (!IsHumanClient(client))
		return Plugin_Handled;
	ShowManagementMenu(client, false);
	return Plugin_Handled;
}

public Action Command_OpenAdminMenu(int client, int args)
{
	if (!IsHumanClient(client) || !CheckCommandAccess(client, "sm_cpkk", ADMFLAG_GENERIC))
		return Plugin_Handled;
	ShowManagementMenu(client, true);
	return Plugin_Handled;
}

void ShowManagementMenu(int client, bool admin)
{
	Menu menu = new Menu(Menu_Root);
	menu.SetTitle(admin ? "管理员对局菜单" : "玩家对局菜单");
	menu.AddItem("restore", "恢复普通记录点");
	if (!g_CvarSpecialAdminOnly.BoolValue || admin)
		menu.AddItem("special", "恢复特殊记录点");
	menu.AddItem("rescue", "投票重开本章");
	if (admin)
	{
		menu.AddItem("save", "手动保存记录点");
		if (g_CvarSpecialSaveEnabled.BoolValue)
			menu.AddItem("special_save", "保存特殊记录点");
		menu.AddItem("force_group", "直接恢复记录点");
		menu.AddItem("delete_point_group", "删除记录点");
		menu.AddItem("delete", "删除整场对局");
	}
	else if (g_CvarPlayerSaveVote.BoolValue)
		menu.AddItem("save_vote", "投票保存记录点");
	menu.ExitButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
	g_MenuAdmin[client] = admin;
}

public int Menu_Root(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;
	char info[32];
	menu.GetItem(item, info, sizeof(info));
	if (StrEqual(info, "restore"))
		ShowMatchMenu(client, false, false, false);
	else if (StrEqual(info, "special"))
		ShowMatchMenu(client, false, false, true);
	else if (StrEqual(info, "rescue"))
		Command_Rescue(client, 0);
	else if (StrEqual(info, "save"))
		Command_Save(client, 0);
	else if (StrEqual(info, "save_vote"))
		StartCheckpointSaveVote(client, false);
	else if (StrEqual(info, "special_save"))
		Command_SaveSpecial(client, 0);
	else if (StrEqual(info, "force_group"))
		ShowCheckpointGroupMenu(client, false);
	else if (StrEqual(info, "delete_point_group"))
		ShowCheckpointGroupMenu(client, true);
	else if (StrEqual(info, "delete"))
		ShowMatchMenu(client, false, true, false);
	return 0;
}

public Action Command_Restore(int client, int args)
{
	if (!IsHumanClient(client))
		return Plugin_Handled;
	ShowMatchMenu(client, false, false, false);
	return Plugin_Handled;
}

public Action Command_Rescue(int client, int args)
{
	if (!IsHumanClient(client))
		return Plugin_Handled;
	StartRescueVote(client);
	return Plugin_Handled;
}

public Action Command_ForceRestore(int client, int args)
{
	if (!IsHumanClient(client))
		return Plugin_Handled;
	ShowMatchMenu(client, true, false, false);
	return Plugin_Handled;
}

public Action Command_Save(int client, int args)
{
	CreateRecordPoint(SNAPSHOT_FLAG_ADMIN, 0, client);
	return Plugin_Handled;
}

public Action Command_SaveSpecial(int client, int args)
{
	if (!IsHumanClient(client) || !CheckCommandAccess(client, "sm_ck_save_special", ADMFLAG_GENERIC))
		return Plugin_Handled;
	CreateRecordPoint(SNAPSHOT_FLAG_ADMIN | SNAPSHOT_FLAG_SPECIAL, 0, client);
	return Plugin_Handled;
}

public Action Command_Delete(int client, int args)
{
	if (!IsHumanClient(client))
		return Plugin_Handled;
	ShowMatchMenu(client, false, true, false);
	return Plugin_Handled;
}

public Action Command_Crash(int client, int args)
{
	if (!IsHumanClient(client) || !CheckCommandAccess(client, "sm_ck_crash", ADMFLAG_ROOT))
		return Plugin_Handled;

	ReplyToCommand(client, "[存档] 即将执行 Source 引擎崩溃命令，服务器进程将退出。");
	PrintToChatAll("\x04[存档]\x01管理员启动了崩溃恢复测试。");
	CreateTimer(1.0, Timer_ExecuteCrash, _, TIMER_FLAG_NO_MAPCHANGE);
	return Plugin_Handled;
}

public Action Timer_ExecuteCrash(Handle timer)
{
	int flags = GetCommandFlags("crash");
	if (flags != -1)
		SetCommandFlags("crash", flags & ~FCVAR_CHEAT);
	ServerCommand("crash");
	return Plugin_Stop;
}

void StartRestoreVote(int initiator, int matchId, const char[] map, int sequence, const char[] campaign, int chapter)
{
	if (g_RestoreVoteInProgress || g_RestoreInProgress || g_RescuePending || (!IsNativeVoteMode() && IsVoteInProgress()))
	{
		ReplyToCommand(initiator, "[存档] 已经有一场恢复投票正在进行。");
		return;
	}
	g_VoteMatchId = matchId;
	g_VoteSequence = sequence;
	g_VoteInitiator = GetClientUserId(initiator);
	strcopy(g_VoteMap, sizeof(g_VoteMap), map);
	g_RestoreVoteInProgress = true;
	g_ActiveVoteAction = KeeperVoteRestore;
	if (IsNativeVoteMode())
	{
		if (GetFeatureStatus(FeatureType_Native, "L4D2NativeVote_IsAllowNewVote") != FeatureStatus_Available || !L4D2NativeVote_IsAllowNewVote())
		{
			g_RestoreVoteInProgress = false;
			ReplyToCommand(initiator, "[存档] NativeVotes 当前不可用或有其他投票正在进行，请稍后重试。");
			return;
		}
		int clients[MAXPLAYERS];
		int count;
		for (int client = 1; client <= MaxClients; client++)
		{
			if (IsHumanClient(client))
				clients[count++] = client;
		}
		if (count == 0)
		{
			g_RestoreVoteInProgress = false;
			return;
		}
		L4D2NativeVote vote = L4D2NativeVote(NativeVote_Handler);
		vote.Initiator = initiator;
		vote.SetTitle("恢复记录点 #%d？", sequence);
		vote.SetDisplayText("%s 第 %d 章，地图 %s", campaign, chapter, map);
		vote.SetInfo("%d", g_VoteMatchId);
		if (!vote.DisplayVote(clients, count, g_CvarVoteDuration.IntValue))
		{
			g_RestoreVoteInProgress = false;
			ReplyToCommand(initiator, "[存档] NativeVotes 没有接受这次投票，请稍后重试。");
		}
		return;
	}

	g_EligibleVoters = CountHumanPlayers();
	if (g_EligibleVoters <= 0)
	{
		g_RestoreVoteInProgress = false;
		return;
	}
	Menu voteMenu = new Menu(Menu_RestoreVote);
	voteMenu.SetTitle("恢复 %s 第 %d 章记录点 #%d？", campaign, chapter, sequence);
	voteMenu.AddItem("yes", "赞成恢复");
	voteMenu.AddItem("no", "反对恢复");
	voteMenu.ExitButton = false;
	if (!DisplaySurvivorVote(voteMenu))
	{
		delete voteMenu;
		g_RestoreVoteInProgress = false;
		ReplyToCommand(initiator, "[存档] 无法发起菜单投票，请稍后再试。");
		return;
	}
}

void StartCheckpointSaveVote(int initiator, bool special)
{
	if (!IsHumanClient(initiator) || !g_CvarEnabled.BoolValue || (special && (!g_CvarSpecialSaveEnabled.BoolValue || !CheckCommandAccess(initiator, "sm_ck_save_special", ADMFLAG_GENERIC))))
	{
		ReplyToCommand(initiator, "[存档] 当前无法保存%s记录点。", special ? "特殊" : "");
		return;
	}
	if (!special && !g_CvarPlayerSaveVote.BoolValue)
	{
		ReplyToCommand(initiator, "[存档] 普通玩家手动保存投票已关闭。");
		return;
	}
	if (g_RestoreVoteInProgress || g_RestoreInProgress || g_RescuePending || (!IsNativeVoteMode() && IsVoteInProgress()))
	{
		ReplyToCommand(initiator, "[存档] 已经有一场投票或恢复正在进行。");
		return;
	}
	g_RestoreVoteInProgress = true;
	g_ActiveVoteAction = KeeperVoteSave;
	g_VoteSaveInitiator = GetClientUserId(initiator);
	g_VoteSaveSpecial = special;
	if (IsNativeVoteMode())
	{
		if (GetFeatureStatus(FeatureType_Native, "L4D2NativeVote_IsAllowNewVote") != FeatureStatus_Available || !L4D2NativeVote_IsAllowNewVote())
		{
			g_RestoreVoteInProgress = false;
			ReplyToCommand(initiator, "[存档] NativeVotes 当前不可用或有其他投票正在进行，请稍后重试。");
			return;
		}
		int clients[MAXPLAYERS];
		int count;
		for (int client = 1; client <= MaxClients; client++)
		{
			if (IsHumanClient(client))
				clients[count++] = client;
		}
		if (count == 0)
		{
			g_RestoreVoteInProgress = false;
			return;
		}
		L4D2NativeVote vote = L4D2NativeVote(NativeVote_Handler);
		vote.Initiator = initiator;
		vote.SetTitle(special ? "保存特殊记录点？" : "保存手动记录点？");
		vote.SetDisplayText("通过后将保存当前章节和在场玩家状态。");
		vote.SetInfo("checkpoint_save");
		if (!vote.DisplayVote(clients, count, g_CvarVoteDuration.IntValue))
		{
			g_RestoreVoteInProgress = false;
			ReplyToCommand(initiator, "[存档] NativeVotes 没有接受这次投票，请稍后重试。");
		}
		return;
	}
	g_EligibleVoters = CountHumanPlayers();
	if (g_EligibleVoters <= 0)
	{
		g_RestoreVoteInProgress = false;
		return;
	}
	Menu voteMenu = new Menu(Menu_RestoreVote);
	voteMenu.SetTitle(special ? "保存特殊记录点？" : "保存手动记录点？");
	voteMenu.AddItem("yes", "赞成保存");
	voteMenu.AddItem("no", "反对保存");
	voteMenu.ExitButton = false;
	if (!DisplaySurvivorVote(voteMenu))
	{
		delete voteMenu;
		g_RestoreVoteInProgress = false;
		ReplyToCommand(initiator, "[存档] 无法发起菜单投票，请稍后重试。");
	}
}

bool DisplaySurvivorVote(Menu menu)
{
	int clients[MAXPLAYERS];
	g_EligibleVoters = 0;
	for (int client = 1; client <= MaxClients; client++)
		if (IsHumanClient(client))
			clients[g_EligibleVoters++] = client;
	return g_EligibleVoters > 0 && menu.DisplayVote(clients, g_EligibleVoters, g_CvarVoteDuration.IntValue);
}

void CompleteAcceptedVote()
{
	if (!g_CvarEnabled.BoolValue || !IsSupportedGameMode() || g_NaturalTransition || g_RestoreIntroPending)
		return;
	if (g_ActiveVoteAction == KeeperVoteRescue)
	{
		RestartChapterForRescue();
		return;
	}
	if (g_ActiveVoteAction == KeeperVoteSave)
	{
		int initiator = GetClientOfUserId(g_VoteSaveInitiator);
		if (!IsHumanClient(initiator) || (!g_VoteSaveSpecial && !g_CvarPlayerSaveVote.BoolValue))
		{
			PrintToChatAll("\x04[存档]\x01发起人已离开或保存投票已关闭，本次保存取消。");
			return;
		}
		int flags = SNAPSHOT_FLAG_ADMIN | (g_VoteSaveSpecial ? SNAPSHOT_FLAG_SPECIAL : 0);
		PrintToChatAll("\x04[存档]\x01保存记录点投票通过，正在写入数据库。");
		CreateRecordPoint(flags, 0, initiator);
		return;
	}
	PrintToChatAll("\x04[存档]\x01恢复投票通过。正在准备地图切换。");
	StartRestore(g_VoteMatchId, g_VoteMap, GetClientOfUserId(g_VoteInitiator), g_VoteSequence);
}

void StartRescueVote(int initiator)
{
	if (!g_CvarEnabled.BoolValue || !IsSupportedGameMode() || GetFeatureStatus(FeatureType_Native, "L4D_RestartScenarioFromVote") != FeatureStatus_Available)
	{
		ReplyToCommand(initiator, "[存档] 当前无法重开章节，请检查游戏模式、插件开关和 Left 4 DHooks。");
		return;
	}
	if (g_RestoreVoteInProgress || g_RestoreInProgress || g_RescuePending || (!IsNativeVoteMode() && IsVoteInProgress()))
	{
		ReplyToCommand(initiator, "[存档] 已经有一场投票正在进行。");
		return;
	}
	if (g_LastRescueVoteAt > 0 && GetTime() - g_LastRescueVoteAt < g_CvarRescueVoteCooldown.IntValue)
	{
		int remaining = g_CvarRescueVoteCooldown.IntValue - (GetTime() - g_LastRescueVoteAt);
		ReplyToCommand(initiator, "[存档] 救援投票还在冷却中，请等待 %d 秒。", remaining);
		return;
	}

	g_RestoreVoteInProgress = true;
	g_ActiveVoteAction = KeeperVoteRescue;
	if (IsNativeVoteMode())
	{
		if (GetFeatureStatus(FeatureType_Native, "L4D2NativeVote_IsAllowNewVote") != FeatureStatus_Available || !L4D2NativeVote_IsAllowNewVote())
		{
			g_RestoreVoteInProgress = false;
			ReplyToCommand(initiator, "[存档] NativeVotes 当前不可用或有其他投票正在进行，请稍后重试。");
			return;
		}
		int clients[MAXPLAYERS];
		int count;
		for (int client = 1; client <= MaxClients; client++)
		{
			if (IsHumanClient(client))
				clients[count++] = client;
		}
		if (count == 0)
		{
			g_RestoreVoteInProgress = false;
			return;
		}
		L4D2NativeVote vote = L4D2NativeVote(NativeVote_Handler);
		vote.Initiator = initiator;
		vote.SetTitle("是否重开当前章节？");
		vote.SetDisplayText("从起始安全屋重新开始，重置本章进度。");
		vote.SetInfo("checkpoint_rescue");
		if (!vote.DisplayVote(clients, count, g_CvarVoteDuration.IntValue))
		{
			g_RestoreVoteInProgress = false;
			ReplyToCommand(initiator, "[存档] NativeVotes 没有接受这次投票，请稍后重试。");
		}
		else
		{
			g_LastRescueVoteAt = GetTime();
		}
		return;
	}

	g_EligibleVoters = CountHumanPlayers();
	if (g_EligibleVoters <= 0)
	{
		g_RestoreVoteInProgress = false;
		return;
	}
	Menu voteMenu = new Menu(Menu_RestoreVote);
	voteMenu.SetTitle("重开当前章节，重置本章进度？");
	voteMenu.AddItem("yes", "赞成救援");
	voteMenu.AddItem("no", "反对救援");
	voteMenu.ExitButton = false;
	if (!DisplaySurvivorVote(voteMenu))
	{
		delete voteMenu;
		g_RestoreVoteInProgress = false;
		ReplyToCommand(initiator, "[存档] 无法发起菜单投票，请稍后再试。");
		return;
	}
	g_LastRescueVoteAt = GetTime();
}

public void NativeVote_Handler(L4D2NativeVote vote, VoteAction action, int param1, int param2)
{
	if (action != VoteAction_End)
		return;
	g_RestoreVoteInProgress = false;
	int threshold = vote.PlayerCount * g_CvarVoteMajority.IntValue / 100;
	if (vote.YesCount <= threshold)
	{
		vote.SetFail();
		PrintToChatAll("\x04[存档]\x01投票未达到在场玩家多数。\x05同意 %d / 在场 %d", vote.YesCount, vote.PlayerCount);
		return;
	}
	if (g_ActiveVoteAction == KeeperVoteRescue)
		vote.SetPass("正在重开本章");
	else if (g_ActiveVoteAction == KeeperVoteSave)
		vote.SetPass("正在保存记录点");
	else
		vote.SetPass("正在恢复记录");
	CompleteAcceptedVote();
}

public int Menu_RestoreVote(Menu menu, MenuAction action, int param1, int param2)
{
	if (action == MenuAction_VoteEnd)
	{
		g_RestoreVoteInProgress = false;
		int eligible = g_EligibleVoters;
		int threshold = eligible * g_CvarVoteMajority.IntValue / 100;
		int winningVotes, totalVotes;
		GetMenuVoteInfo(param2, winningVotes, totalVotes);
		if (param1 == 0 && totalVotes > 0 && winningVotes > threshold)
		{
			CompleteAcceptedVote();
		}
		else
		{
			PrintToChatAll("\x04[存档]\x01投票未达到在场玩家多数。");
		}
	}
	else if (action == MenuAction_VoteCancel)
	{
		g_RestoreVoteInProgress = false;
	}
	else if (action == MenuAction_End)
	{
		delete menu;
	}
	return 0;
}

bool IsNativeVoteMode()
{
	char mode[16];
	g_CvarVoteMode.GetString(mode, sizeof(mode));
	return StrEqual(mode, "native", false);
}
