void ShowCheckpointGroupMenu(int client, bool deletingPoints)
{
	Menu menu = new Menu(Menu_CheckpointGroup);
	SetKeeperMenuTitle(menu, deletingPoints ? "menu.group.delete" : "menu.group.restore", deletingPoints ? "选择要删除的记录类型" : "选择要直接恢复的记录类型");
	AddKeeperMenuItem(menu, deletingPoints ? "delete_normal" : "force_normal", "menu.group.normal", "普通记录点");
	AddKeeperMenuItem(menu, deletingPoints ? "delete_special" : "force_special", "menu.group.special", "特殊记录点");
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_CheckpointGroup(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
	{
		ShowManagementMenu(client, true);
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;

	char info[24];
	menu.GetItem(item, info, sizeof(info));
	bool deletingPoints = StrContains(info, "delete_", false) == 0;
	bool special = StrEqual(info, "delete_special") || StrEqual(info, "force_special");
	ShowMatchMenu(client, !deletingPoints, false, special, deletingPoints);
	return 0;
}

void ShowMatchMenu(int client, bool force, bool deleting, bool special = false, bool deletingPoints = false)
{
	if (special && g_CvarSpecialAdminOnly.BoolValue && !CheckCommandAccess(client, "sm_cpkk", ADMFLAG_GENERIC))
	{
		SendKeeperMessage(client, true, "chat.restore.no_special_permission", "{prefix}特殊记录列表仅管理员可用。");
		return;
	}
	if (!g_DatabaseReady)
	{
		SendKeeperMessage(client, true, "chat.restore.database_not_ready", "{prefix}数据库尚未就绪。");
		return;
	}

	char query[768], capacity[16];
	ReadCapacity(g_CvarMatchLimit, capacity, sizeof(capacity));
	if (deleting)
		Format(query, sizeof(query), "SELECT m.id,COALESCE((SELECT map FROM checkpoints WHERE match_id=m.id ORDER BY created_at DESC,seq DESC LIMIT 1),m.map),COALESCE(MAX(c.created_at),m.created_at),COUNT(c.seq),m.active FROM matches m LEFT JOIN checkpoints c ON c.match_id=m.id GROUP BY m.id ORDER BY 3 DESC,m.id DESC LIMIT %s", capacity);
	else
	{
		int pointList = special ? 1 : 0;
		Format(query, sizeof(query), "SELECT m.id,COALESCE((SELECT map FROM checkpoints WHERE match_id=m.id AND special=%d ORDER BY created_at DESC,seq DESC LIMIT 1),m.map),COALESCE(MAX(c.created_at),m.created_at) AS updated,COUNT(c.seq),m.active FROM matches m LEFT JOIN checkpoints c ON c.match_id=m.id AND c.special=%d GROUP BY m.id HAVING COUNT(c.seq)>0 ORDER BY updated DESC,m.id DESC LIMIT %s", pointList, pointList, capacity);
	}
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		SendKeeperMessage(client, true, "chat.restore.matches_query_failed", "{prefix}读取历史对局失败，请查看服务器 error log。");
		return;
	}

	Menu menu = new Menu(Menu_Matches);
	char titleKey[64], titleFallback[128];
	if (deleting)
	{
		strcopy(titleKey, sizeof(titleKey), "menu.match.delete");
		strcopy(titleFallback, sizeof(titleFallback), "删除整场对局");
	}
	else if (deletingPoints && special)
	{
		strcopy(titleKey, sizeof(titleKey), "menu.match.delete_special");
		strcopy(titleFallback, sizeof(titleFallback), "删除特殊记录");
	}
	else if (deletingPoints)
	{
		strcopy(titleKey, sizeof(titleKey), "menu.match.delete_normal");
		strcopy(titleFallback, sizeof(titleFallback), "删除普通记录");
	}
	else if (special)
	{
		strcopy(titleKey, sizeof(titleKey), "menu.match.special");
		strcopy(titleFallback, sizeof(titleFallback), "选择特殊记录");
	}
	else if (force)
	{
		strcopy(titleKey, sizeof(titleKey), "menu.match.force");
		strcopy(titleFallback, sizeof(titleFallback), "选择战役（直接恢复）");
	}
	else
	{
		strcopy(titleKey, sizeof(titleKey), "menu.match.vote");
		strcopy(titleFallback, sizeof(titleFallback), "选择战役（投票恢复）");
	}
	SetKeeperMenuTitle(menu, titleKey, titleFallback);
	char info[16];
	char map[64];
	char campaign[192], shortName[52];
	char display[192];
	char age[32];
	int now = GetTime();
	int count;
	while (result.FetchRow())
	{
		int matchId = result.FetchInt(0);
		result.FetchString(1, map, sizeof(map));
		FormatMatchAge(result.FetchInt(2), now, age, sizeof(age));
		count = result.FetchInt(3);
		IntToString(matchId, info, sizeof(info));
		GetCampaignTitle(client, map, campaign, sizeof(campaign));
		ShortMenuText(campaign, shortName, sizeof(shortName), 16);
		FormatKeeperMessage(display, sizeof(display), "menu.match.item", "{name:%s} | {age:%s} | 总{point_count:%d}点 | #{match_id:%d}", shortName, age, count, matchId);
		if ((deleting && result.FetchInt(4) != 0) || (deletingPoints && result.FetchInt(4) != 0))
			menu.AddItem(info, display, ITEMDRAW_DISABLED);
		else
			menu.AddItem(info, display);
	}
	result.Close();
	if (menu.ItemCount == 0)
	{
		delete menu;
		SendKeeperMessage(client, true, "menu.match.empty", "{prefix}目前没有可用的历史对局。");
		return;
	}

	menu.ExitBackButton = false;
	menu.Display(client, MENU_TIME_FOREVER);
	g_MenuIntent[client] = deleting ? 2 : (deletingPoints ? 3 : (force ? 1 : 0));
	g_MenuSpecial[client] = special;
}

public int Menu_Matches(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;

	char info[16];
	menu.GetItem(item, info, sizeof(info));
	int matchId = StringToInt(info);
	if (g_MenuIntent[client] == 2)
		ShowDeleteConfirmation(client, matchId);
	else if (g_MenuIntent[client] == 3)
		ShowDeleteChapterMenu(client, matchId, g_MenuSpecial[client]);
	else
		ShowRestoreChapterMenu(client, matchId, g_MenuIntent[client] == 1, g_MenuSpecial[client]);
	return 0;
}

void ShowDeleteChapterMenu(int client, int matchId, bool special)
{
	char query[512];
	Format(query, sizeof(query), "SELECT map,chapter,COUNT(*) FROM checkpoints WHERE match_id=%d AND special=%d GROUP BY map,chapter ORDER BY chapter ASC,MAX(seq) DESC", matchId, special ? 1 : 0);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		SendKeeperMessage(client, true, "chat.restore.chapters_query_failed", "{prefix}读取记录章节失败。");
		return;
	}

	Menu menu = new Menu(Menu_DeleteChapters);
	SetKeeperMenuTitle(menu, special ? "menu.chapter.delete_special" : "menu.chapter.delete_normal", special ? "删除特殊记录章节" : "删除普通记录章节");
	char map[64], chapterText[16], info[96], display[192];
	while (result.FetchRow())
	{
		result.FetchString(0, map, sizeof(map));
		int chapter = result.FetchInt(1);
		int count = result.FetchInt(2);
		IntToString(chapter, chapterText, sizeof(chapterText));
		Format(info, sizeof(info), "%s|%s", chapterText, map);
		FormatKeeperMessage(display, sizeof(display), "menu.chapter.item", "{map:%s} | 第{chapter:%d}章 | 总{point_count:%d}点", map, chapter, count);
		menu.AddItem(info, display);
	}
	result.Close();
	if (menu.ItemCount == 0)
	{
		delete menu;
		SendKeeperMessage(client, true, "chat.restore.no_typed_checkpoints", "{prefix}该对局没有此类记录点。");
		return;
	}

	g_MenuMatchId[client] = matchId;
	g_MenuSpecial[client] = special;
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_DeleteChapters(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
	{
		ShowMatchMenu(client, false, false, g_MenuSpecial[client], true);
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;

	char info[96], parts[2][64];
	menu.GetItem(item, info, sizeof(info));
	if (ExplodeString(info, "|", parts, sizeof(parts), sizeof(parts[])) != 2)
	{
		SendKeeperMessage(client, true, "chat.restore.invalid_delete_chapter", "{prefix}章节标记无效，请重新打开删除菜单。");
		return 0;
	}
	g_MenuChapter[client] = StringToInt(parts[0]);
	strcopy(g_MenuChapterMap[client], sizeof(g_MenuChapterMap[]), parts[1]);
	ShowDeleteCheckpointMenu(client, g_MenuMatchId[client], g_MenuChapter[client], g_MenuChapterMap[client], g_MenuSpecial[client]);
	return 0;
}

void ShowDeleteCheckpointMenu(int client, int matchId, int chapter, const char[] map, bool special)
{
	char escapedMap[128], query[512];
	SQL_EscapeString(g_Database, map, escapedMap, sizeof(escapedMap));
	Format(query, sizeof(query), "SELECT seq,created_at,flags,archive_tier,special FROM checkpoints WHERE match_id=%d AND map='%s' AND chapter=%d AND special=%d ORDER BY created_at DESC,seq DESC", matchId, escapedMap, chapter, special ? 1 : 0);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		SendKeeperMessage(client, true, "chat.restore.points_query_failed", "{prefix}读取记录点失败。");
		return;
	}

	Menu menu = new Menu(Menu_DeleteCheckpoints);
	char shortMap[72], title[128];
	ShortMenuText(map, shortMap, sizeof(shortMap), 22);
	FormatKeeperMessage(title, sizeof(title), special ? "menu.checkpoint.title_special" : "menu.checkpoint.title", special ? "特殊记录 - {map:%s}" : "选择记录点 - {map:%s}", shortMap);
	menu.SetTitle("%s", title);
	char info[16], display[128], time[48], type[24];
	while (result.FetchRow())
	{
		int sequence = result.FetchInt(0);
		FormatTime(time, sizeof(time), "%Y-%m-%d | %H:%M:%S", result.FetchInt(1));
		GetCheckpointType(result.FetchInt(2), result.FetchInt(3), result.FetchInt(4) != 0, type, sizeof(type));
		IntToString(sequence, info, sizeof(info));
		FormatKeeperMessage(display, sizeof(display), "menu.checkpoint.item", "{type:%s} | {time:%s} | #{sequence:%d}", type, time, sequence);
		menu.AddItem(info, display);
	}
	result.Close();
	if (menu.ItemCount == 0)
	{
		delete menu;
		SendKeeperMessage(client, true, "chat.restore.no_typed_points", "{prefix}该章节没有此类记录点。");
		return;
	}

	g_MenuMatchId[client] = matchId;
	g_MenuChapter[client] = chapter;
	strcopy(g_MenuChapterMap[client], sizeof(g_MenuChapterMap[]), map);
	g_MenuSpecial[client] = special;
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_DeleteCheckpoints(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
	{
		ShowDeleteChapterMenu(client, g_MenuMatchId[client], g_MenuSpecial[client]);
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;

	char info[16];
	menu.GetItem(item, info, sizeof(info));
	g_MenuSequence[client] = StringToInt(info);
	ShowDeleteCheckpointConfirmation(client);
	return 0;
}

void ShowDeleteCheckpointConfirmation(int client)
{
	Menu menu = new Menu(Menu_DeleteCheckpointConfirm);
	char type[32];
	FormatKeeperMessage(type, sizeof(type), g_MenuSpecial[client] ? "menu.checkpoint.delete_special" : "menu.checkpoint.delete_normal", g_MenuSpecial[client] ? "特殊" : "普通");
	SetKeeperMenuTitle(menu, "menu.checkpoint.delete_title", "删除{type:%s}记录点 #{sequence:%d}？", type, g_MenuSequence[client]);
	AddKeeperMenuItem(menu, "confirm", "menu.checkpoint.delete_confirm", "确认永久删除此记录点");
	AddKeeperMenuItem(menu, "cancel", "menu.checkpoint.delete_back", "返回记录点列表");
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_DeleteCheckpointConfirm(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
	{
		ShowDeleteCheckpointMenu(client, g_MenuMatchId[client], g_MenuChapter[client], g_MenuChapterMap[client], g_MenuSpecial[client]);
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;

	char info[16];
	menu.GetItem(item, info, sizeof(info));
	if (StrEqual(info, "cancel"))
	{
		ShowDeleteCheckpointMenu(client, g_MenuMatchId[client], g_MenuChapter[client], g_MenuChapterMap[client], g_MenuSpecial[client]);
		return 0;
	}
	if (!CheckCommandAccess(client, "sm_ck_delete", ADMFLAG_GENERIC))
	{
		SendKeeperMessage(client, true, "chat.restore.delete_permission", "{prefix}没有删除记录点的权限。");
		return 0;
	}
	if (DeleteCheckpoint(g_MenuMatchId[client], g_MenuSequence[client], g_MenuSpecial[client]))
	{
		SendKeeperMessage(client, true, "chat.restore.checkpoint_deleted", "{prefix}已删除{type:%s}记录点 #{sequence:%d}。", g_MenuSpecial[client] ? "特殊" : "普通", g_MenuSequence[client]);
		ShowMatchMenu(client, false, false, g_MenuSpecial[client], true);
	}
	else
	{
		SendKeeperMessage(client, true, "chat.restore.checkpoint_delete_failed", "{prefix}删除失败，可能该对局正在进行或记录点已不可用。");
		ShowDeleteCheckpointMenu(client, g_MenuMatchId[client], g_MenuChapter[client], g_MenuChapterMap[client], g_MenuSpecial[client]);
	}
	return 0;
}

bool DeleteCheckpoint(int matchId, int sequence, bool special)
{
	char query[256];
	Format(query, sizeof(query), "SELECT m.active FROM matches m JOIN checkpoints c ON c.match_id=m.id WHERE m.id=%d AND c.seq=%d AND c.special=%d", matchId, sequence, special ? 1 : 0);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null || !result.FetchRow())
	{
		delete result;
		return false;
	}
	bool active = result.FetchInt(0) != 0;
	delete result;
	if (active)
		return false;
	Format(query, sizeof(query), "DELETE FROM checkpoints WHERE match_id=%d AND seq=%d AND special=%d", matchId, sequence, special ? 1 : 0);
	return SQL_FastQuery(g_Database, query);
}

void ShowRestoreChapterMenu(int client, int matchId, bool force, bool special = false)
{
	char query[512];
	Format(query, sizeof(query), "SELECT map,chapter,COUNT(*) FROM checkpoints WHERE match_id=%d AND special=%d GROUP BY map,chapter ORDER BY chapter ASC,MAX(seq) DESC", matchId, special ? 1 : 0);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		SendKeeperMessage(client, true, "chat.restore.match_chapters_query_failed", "{prefix}读取该局章节失败。");
		return;
	}

	Menu menu = new Menu(Menu_RestoreChapters);
	SetKeeperMenuTitle(menu, special ? "menu.chapter.select_special" : "menu.chapter.select", special ? "特殊记录章节" : "选择章节");
	char map[64];
	char chapterText[16];
	char info[96];
	char display[192];
	while (result.FetchRow())
	{
		result.FetchString(0, map, sizeof(map));
		int chapter = result.FetchInt(1);
		int count = result.FetchInt(2);
		IntToString(chapter, chapterText, sizeof(chapterText));
		Format(info, sizeof(info), "%s|%s", chapterText, map);
		FormatKeeperMessage(display, sizeof(display), "menu.chapter.item", "{map:%s} | 第{chapter:%d}章 | 总{point_count:%d}点", map, chapter, count);
		menu.AddItem(info, display);
	}
	result.Close();
	if (menu.ItemCount == 0)
	{
		delete menu;
		SendKeeperMessage(client, true, "chat.restore.no_chapters", "{prefix}该对局没有可用章节。");
		return;
	}

	g_MenuMatchId[client] = matchId;
	g_MenuIntent[client] = force ? 1 : 0;
	g_MenuSpecial[client] = special;
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_RestoreChapters(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
	{
		ShowMatchMenu(client, g_MenuIntent[client] == 1, false, g_MenuSpecial[client]);
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;

	char info[96];
	char parts[2][64];
	menu.GetItem(item, info, sizeof(info));
	if (ExplodeString(info, "|", parts, sizeof(parts), sizeof(parts[])) != 2)
	{
		SendKeeperMessage(client, true, "chat.restore.invalid_restore_chapter", "{prefix}章节标记无效，请重新打开恢复菜单。");
		return 0;
	}
	ShowRestoreCheckpointMenu(client, g_MenuMatchId[client], StringToInt(parts[0]), parts[1], g_MenuIntent[client] == 1, g_MenuSpecial[client]);
	return 0;
}

void ShowRestoreCheckpointMenu(int client, int matchId, int chapter, const char[] map, bool force, bool special = false)
{
	char escapedMap[128];
	SQL_EscapeString(g_Database, map, escapedMap, sizeof(escapedMap));
	char query[512];
	Format(query, sizeof(query), "SELECT seq,created_at,route_percent,flags,archive_tier,special FROM checkpoints WHERE match_id=%d AND map='%s' AND chapter=%d AND special=%d ORDER BY created_at DESC,seq DESC", matchId, escapedMap, chapter, special ? 1 : 0);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null)
	{
		SendKeeperMessage(client, true, "chat.restore.chapter_points_query_failed", "{prefix}读取章节记录点失败。");
		return;
	}

	Menu menu = new Menu(Menu_RestoreCheckpoints);
	char shortMap[72];
	ShortMenuText(map, shortMap, sizeof(shortMap), 22);
	char title[128];
	// Keep the title ASCII punctuation only. Some SourceMod menu renderers
	// replace the UTF-8 middle dot with a missing-glyph marker.
	FormatKeeperMessage(title, sizeof(title), special ? "menu.checkpoint.title_special" : "menu.checkpoint.title", special ? "特殊记录 - {map:%s}" : "选择记录点 - {map:%s}", shortMap);
	menu.SetTitle("%s", title);
	char info[16];
	char display[192];
	char time[48];
	char route[32], type[24];
	while (result.FetchRow())
	{
		int sequence = result.FetchInt(0);
		FormatTime(time, sizeof(time), "%Y-%m-%d | %H:%M:%S", result.FetchInt(1));
		FormatRoutePercent(result.FetchInt(2), route, sizeof(route));
		GetCheckpointType(result.FetchInt(3), result.FetchInt(4), result.FetchInt(5) != 0, type, sizeof(type));
		IntToString(sequence, info, sizeof(info));
		FormatKeeperMessage(display, sizeof(display), "menu.checkpoint.item_route", "{type:%s} | {route:%s} | {time:%s}", type, route, time);
		menu.AddItem(info, display);
	}
	result.Close();
	if (menu.ItemCount == 0)
	{
		delete menu;
		SendKeeperMessage(client, true, "chat.restore.no_checkpoints", "{prefix}该章节没有可用记录点。");
		return;
	}

	g_MenuMatchId[client] = matchId;
	g_MenuChapter[client] = chapter;
	if (!StrEqual(g_MenuChapterMap[client], map))
		strcopy(g_MenuChapterMap[client], sizeof(g_MenuChapterMap[]), map);
	g_MenuIntent[client] = force ? 1 : 0;
	g_MenuSpecial[client] = special;
	menu.ExitBackButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_RestoreCheckpoints(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action == MenuAction_Cancel && item == MenuCancel_ExitBack)
	{
		ShowRestoreChapterMenu(client, g_MenuMatchId[client], g_MenuIntent[client] == 1, g_MenuSpecial[client]);
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;

	char info[16];
	menu.GetItem(item, info, sizeof(info));
	g_MenuSequence[client] = StringToInt(info);
	ShowRestoreConfirmation(client);
	return 0;
}

void GetCheckpointType(int flags, int archiveTier, bool special, char[] output, int maxlength)
{
	if (special)
		FormatKeeperMessage(output, maxlength, "menu.checkpoint.type.manual", "手动保存");
	else if (archiveTier == 1)
		FormatKeeperMessage(output, maxlength, "menu.checkpoint.type.archive", "归档保存");
	else if ((flags & SNAPSHOT_FLAG_ADMIN) != 0)
		FormatKeeperMessage(output, maxlength, "menu.checkpoint.type.manual", "手动保存");
	else if ((flags & SNAPSHOT_FLAG_SAFE_ROOM) != 0)
		FormatKeeperMessage(output, maxlength, "menu.checkpoint.type.trigger", "触发保存");
	else
		FormatKeeperMessage(output, maxlength, "menu.checkpoint.type.auto", "自动保存");
}

void ShowDeleteConfirmation(int client, int matchId)
{
	Menu menu = new Menu(Menu_DeleteConfirm);
	SetKeeperMenuTitle(menu, "menu.confirm.match_delete", "删除对局 {match_id:%d}？此操作会删除该局所有记录点。", matchId);
	char info[16];
	IntToString(matchId, info, sizeof(info));
	AddKeeperMenuItem(menu, info, "menu.confirm.delete", "确认永久删除");
	AddKeeperMenuItem(menu, "cancel", "menu.confirm.back", "返回");
	menu.ExitButton = true;
	menu.Display(client, MENU_TIME_FOREVER);
}

public int Menu_DeleteConfirm(Menu menu, MenuAction action, int client, int item)
{
	if (action == MenuAction_End)
	{
		delete menu;
		return 0;
	}
	if (action != MenuAction_Select)
		return 0;
	char info[16];
	menu.GetItem(item, info, sizeof(info));
	int matchId = StringToInt(info);
	if (StrEqual(info, "cancel"))
		ShowMatchMenu(client, false, true);
	else if (matchId > 0 && CheckCommandAccess(client, "sm_ck_delete", ADMFLAG_GENERIC))
	{
		if (DeleteMatch(matchId))
			SendKeeperMessage(client, true, "chat.restore.match_deleted", "{prefix}已删除对局 #{match_id:%d}。", matchId);
		else
			SendKeeperMessage(client, true, "chat.restore.match_delete_failed", "{prefix}删除对局失败。");
	}
	return 0;
}

bool DeleteMatch(int matchId)
{
	char query[256];
	Format(query, sizeof(query), "SELECT active FROM matches WHERE id=%d", matchId);
	DBResultSet result = SQL_Query(g_Database, query);
	if (result == null || !result.FetchRow())
	{
		if (result != null)
			result.Close();
		return false;
	}
	bool active = result.FetchInt(0) != 0;
	result.Close();
	if (active)
		return false;

	static const char childTables[][] = {"entities", "world_entity_states", "player_states", "checkpoint_statistics", "checkpoints", "live_states", "player_statistics", "participant_roster"};
	for (int i = 0; i < sizeof(childTables); i++)
	{
		Format(query, sizeof(query), "DELETE FROM %s WHERE match_id=%d", childTables[i], matchId);
		if (!SQL_FastQuery(g_Database, query))
			return false;
	}
	Format(query, sizeof(query), "DELETE FROM matches WHERE id=%d AND active=0", matchId);
	return SQL_FastQuery(g_Database, query);
}

void PrintMatchInfo(const char[] map, int chapter, int sequence, int createdAt, int participantCount, const char[] participants)
{
	char date[64];
	FormatTime(date, sizeof(date), "%Y-%m-%d", createdAt);
	SendKeeperMessage(0, false, "chat.save.match_info", "{prefix}{map:%s} | {date:%s} | {player_count:%d} 人 | {players:%s}", map, date, participantCount, participants);
	SendKeeperMessage(0, false, "chat.restore.selected", "{prefix}已选择第 {chapter:%d} 章的记录点 #{sequence:%d}。", chapter, sequence);
}
