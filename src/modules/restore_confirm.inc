enum struct RestorePreview
{
	int matchId;
	int sequence;
	int timestamp;
	int chapter;
	int percent;
	int players;
	int common;
	int special;
	int tanks;
	int witches;
	char map[64];
	char campaign[192];
	char names[192];
}

// Count only the entities recorded in this checkpoint. A negative entity
// index is a shared supply. Bosses have their own counters.
bool ReadRestorePreview(int client, RestorePreview preview)
{
	preview.matchId = g_MenuMatchId[client];
	preview.sequence = g_MenuSequence[client];
	char query[1024];
	Format(query, sizeof(query), "SELECT c.map,c.chapter,c.created_at,c.route_percent,COUNT(CASE WHEN e.classname='infected' THEN 1 END),COUNT(CASE WHEN e.classname GLOB 'special_[1-6]' THEN 1 END),COUNT(CASE WHEN e.classname='special_8' THEN 1 END),COUNT(CASE WHEN e.classname IN ('witch','witch_bride','special_7') THEN 1 END) FROM checkpoints c LEFT JOIN entities e ON c.match_id=e.match_id AND c.seq=e.seq AND e.entity_index>=0 WHERE c.match_id=%d AND c.seq=%d GROUP BY c.match_id,c.seq", preview.matchId, preview.sequence);
	DBResultSet rows = SQL_Query(g_Database, query);
	if (rows == null || !rows.FetchRow())
	{
		delete rows;
		return false;
	}
	rows.FetchString(0, preview.map, sizeof(preview.map));
	preview.chapter = rows.FetchInt(1);
	preview.timestamp = rows.FetchInt(2);
	preview.percent = rows.FetchInt(3);
	preview.common = rows.FetchInt(4);
	preview.special = rows.FetchInt(5);
	preview.tanks = rows.FetchInt(6);
	preview.witches = rows.FetchInt(7);
	delete rows;
	if (preview.chapter != g_MenuChapter[client] || !StrEqual(preview.map, g_MenuChapterMap[client], false))
		return false;
	GetCampaignTitle(client, preview.map, preview.campaign, sizeof(preview.campaign));

	rows = QueryCheckpointNames(preview.matchId, preview.sequence);
	if (rows == null)
		return false;
	char raw[128], name[40];
	preview.players = rows.RowCount;
	while (rows.FetchRow())
	{
		rows.FetchString(0, raw, sizeof(raw));
		ShortMenuText(raw, name, sizeof(name), 10);
		if (strlen(preview.names) + strlen(name) + 8 >= sizeof(preview.names))
		{
			StrCat(preview.names, sizeof(preview.names), "…");
			break;
		}
		if (preview.names[0] != '\0')
			StrCat(preview.names, sizeof(preview.names), "、");
		StrCat(preview.names, sizeof(preview.names), name);
	}
	delete rows;
	return preview.players > 0;
}

DBResultSet QueryCheckpointNames(int matchId, int sequence)
{
	char query[256];
	Format(query, sizeof(query), "SELECT name FROM player_states WHERE match_id=%d AND seq=%d AND cache_only=0 ORDER BY steamid", matchId, sequence);
	return SQL_Query(g_Database, query);
}

void ReturnToCheckpointList(int client)
{
	ShowRestoreCheckpointMenu(client, g_MenuMatchId[client], g_MenuChapter[client], g_MenuChapterMap[client], g_MenuIntent[client] == 1, g_MenuSpecial[client]);
}

bool CanConfirmRestore(int client)
{
	if (!IsHumanClient(client) || !g_DatabaseReady || !g_CvarEnabled.BoolValue)
		return false;
	if (g_MenuIntent[client] == 0)
		return true;
	if (g_MenuIntent[client] == 1 && CheckCommandAccess(client, "sm_ck_force_restore", ADMFLAG_GENERIC))
		return true;
	SendKeeperMessage(client, false, "chat.restore.permission", "{prefix}没有直接恢复权限。");
	return false;
}

void ShowRestoreConfirmation(int client)
{
	if (!CanConfirmRestore(client))
		return;
	RestorePreview point;
	if (!ReadRestorePreview(client, point))
	{
		SendKeeperMessage(client, false, "chat.restore.point_unavailable", "{prefix}该记录点已清理或没有在场玩家快照，请重新选择。");
		ReturnToCheckpointList(client);
		return;
	}
	char campaign[32], map[36], route[32], date[32], title[256], names[72];
	ShortMenuText(point.campaign, campaign, sizeof(campaign), 10);
	ShortMenuText(point.map, map, sizeof(map), 32);
	FormatRoutePercent(point.percent, route, sizeof(route));
	FormatTime(date, sizeof(date), "%Y-%m-%d | %H:%M:%S", point.timestamp);
	// Keep the title below the radio menu's byte limit. Longer rosters
	// are available in a separate paginated list.
	FormatKeeperMessage(title, sizeof(title), "menu.restore.title", "确认恢复对局 #{match_id:%d} | 记录点 #{sequence:%d}\n{campaign:%s} | 第{chapter:%d}章 | {map:%s}\n{route:%s} | {saved_at:%s}\n僵尸 {zombie_count:%d} | 特感 {special_count:%d} | Tank {tank_count:%d} | Witch {witch_count:%d}\n当时{player_count:%d}人  ",
		point.matchId, point.sequence, campaign, point.chapter, map, route, date,
		point.common, point.special, point.tanks, point.witches, point.players);
	int space = sizeof(title) - strlen(title);
	if (space > sizeof(names))
		space = sizeof(names);
	if (space >= 8)
	{
		ShortMenuText(point.names, names, space, 34);
		StrCat(title, sizeof(title), names);
	}

	Menu menu = new Menu(Menu_ConfirmRestore);
	menu.SetTitle("%s", title);
	AddKeeperMenuItem(menu, "confirm", g_MenuIntent[client] == 1 ? "menu.restore.confirm_force" : "menu.restore.confirm_vote", g_MenuIntent[client] == 1 ? "确认直接恢复（跳过投票）" : "确认发起恢复投票");
	if (!StrEqual(point.names, names) || point.players > 1 || StrContains(names, "…") != -1)
		AddKeeperMenuItem(menu, "players", "menu.restore.players", "查看玩家名单");
	AddKeeperMenuItem(menu, "cancel", "menu.restore.cancel", "取消恢复");
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_ConfirmRestore(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
	{
		ReturnToCheckpointList(client);
		return 0;
	}
	if (action != MenuAction_Select || !CanConfirmRestore(client))
		return 0;
	char choice[16];
	menu.GetItem(item, choice, sizeof(choice));
	if (StrEqual(choice, "players"))
		ShowCheckpointNames(client);
	else if (StrEqual(choice, "confirm"))
		ConfirmCheckpoint(client);
	return 0;
}

void ShowCheckpointNames(int client)
{
	DBResultSet rows = QueryCheckpointNames(g_MenuMatchId[client], g_MenuSequence[client]);
	if (rows == null || rows.RowCount == 0)
	{
		delete rows;
		SendKeeperMessage(client, false, "chat.restore.names_unavailable", "{prefix}该记录点的玩家名单已不可用。");
		return;
	}
	Menu menu = new Menu(Menu_CheckpointNames);
	SetKeeperMenuTitle(menu, "menu.players.title", "记录点 #{sequence:%d} - 在场玩家（{player_count:%d} 人）", g_MenuSequence[client], rows.RowCount);
	char raw[128], name[64];
	while (rows.FetchRow())
	{
		rows.FetchString(0, raw, sizeof(raw));
		ShortMenuText(raw, name, sizeof(name), 18);
		menu.AddItem("", name, ITEMDRAW_DISABLED);
	}
	delete rows;
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_CheckpointNames(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
		delete menu;
	else if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
		ShowRestoreConfirmation(client);
	return 0;
}

void ConfirmCheckpoint(int client)
{
	// A periodic snapshot can prune a point while the menu is open.
	RestorePreview point;
	if (!ReadRestorePreview(client, point))
	{
		SendKeeperMessage(client, false, "chat.restore.point_expired", "{prefix}该记录点已不可用，请重新选择。");
		ReturnToCheckpointList(client);
		return;
	}
	if (g_RestoreVoteInProgress || g_RestoreInProgress || g_RescuePending)
	{
		SendKeeperMessage(client, false, "chat.restore.busy", "{prefix}已有投票或恢复正在进行，请稍后再试。");
		return;
	}
	bool force = g_MenuIntent[client] == 1;
	PrintMatchInfo(point.map, point.chapter, point.sequence, point.timestamp, point.players, point.names);
	if (force)
		StartRestore(point.matchId, point.map, client, point.sequence);
	else
		StartRestoreVote(client, point.matchId, point.map, point.sequence, point.campaign, point.chapter);
}
