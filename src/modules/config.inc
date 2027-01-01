void CreateConVars()
{
	g_CvarEnabled = CreateConVar("lck_enabled", "1", "启用对局记录与人工恢复。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarDebug = CreateConVar("lck_debug", "0", "输出记录点、安全屋冷却和数据库事务调试信息到控制台与聊天框。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarSaveAI = CreateConVar("lck_save_ai_state", "0", "是否随正式记录点单独保存幸存者 AI 状态。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarPointSafeRoom = CreateConVar("lck_point_safe_room", "0", "抵达安全屋时保存触发记录点。过关切图不再自动保存。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarManualArchive = CreateConVar("lck_manual_archive", "0", "手动记录点是否参加抽样和分层归档策略。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarPlayerSaveVote = CreateConVar("lck_player_save_vote", "0", "是否允许普通玩家从管理菜单发起手动保存投票。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarSpecialSaveEnabled = CreateConVar("lck_special_save_enabled", "1", "启用管理员手动创建的独立特殊记录点。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarSpecialAdminOnly = CreateConVar("lck_special_admin_only", "1", "是否仅允许管理员浏览和恢复特殊记录点。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarSpecialPointLimit = CreateConVar("lck_special_point_limit", "180", "每场对局独立保留的特殊记录点上限。", FCVAR_NOTIFY, true, 1.0);
	g_CvarStorage = CreateConVar("lck_storage", "sqlite", "存储后端。此版本仅实现 sqlite。", FCVAR_NOTIFY);
	g_CvarMissionDurationState = CreateConVar("lck_internal_mission_duration_state", "", "插件内部状态。", FCVAR_DONTRECORD);
	g_CvarMatchLimit = CreateConVar("lck_match_limit", "70", "最多保留的对局数。超出后清理最早的对局及记录点。", FCVAR_NOTIFY, true, 1.0);
	g_CvarMinPlayers = CreateConVar("lck_min_players", "1", "保存对局最少需要的真人人数，不计入 AI 和旁观者。", FCVAR_NOTIFY, true, 1.0, true, 32.0);
	g_CvarPointAuto = CreateConVar("lck_point_auto", "1", "自动保存记录点开关。0=禁用，1=启用。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarSnapshotSeconds = CreateConVar("lck_point_interval", "60", "自动保存记录点间隔，单位为秒。", FCVAR_NOTIFY, true, 1.0, true, 32767.0);
	g_CvarSnapshotCooldownSeconds = CreateConVar("lck_snapshot_cooldown_seconds", "10", "安全屋事件保存冷却，单位为秒。0=关闭冷却，自动和手动不受限制。", FCVAR_NOTIFY, true, 0.0, true, 32767.0);
	g_CvarLiveCacheSeconds = CreateConVar("lck_live_cache_seconds", "2", "在线玩家缓存周期，单位秒。", FCVAR_NOTIFY, true, 1.0, true, 10.0);
	g_CvarPointLimit = CreateConVar("lck_point_limit", "60", "每局累积的记录点上限。", FCVAR_NOTIFY, true, 1.0);
	g_CvarVoteMode = CreateConVar("lck_vote_mode", "native", "投票界面：menu 为 SourceMod 菜单，native 为 NativeVotes 原生界面。", FCVAR_NOTIFY);
	g_CvarVoteMajority = CreateConVar("lck_vote_majority", "50", "投票所需赞成票比例。必须超过该比例。", FCVAR_NOTIFY, true, 1.0, true, 100.0);
	g_CvarZombieLimit = CreateConVar("lck_zombie_limit", "128", "每个记录点最多保存的普通感染者数量。0=不保存普通感染者。", FCVAR_NOTIFY, true, 0.0);
	g_CvarSpecialZombieLimit = CreateConVar("lck_special_zombie_limit", "16", "每个记录点最多保存的特感数量，优先 Tank 和 Witch。0=不保存特感。", FCVAR_NOTIFY, true, 0.0, true, 32.0);
	g_CvarVoteDuration = CreateConVar("lck_vote_duration", "20", "恢复和救援投票的持续时间，单位为秒。", FCVAR_NOTIFY, true, 10.0, true, 32767.0);
	g_CvarReconnectRestore = CreateConVar("lck_reconnect_restore", "1", "重连同一对局时优先恢复内存快照，其次读取最近的正式记录点。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarReconnectCrossChapter = CreateConVar("lck_reconnect_cross_chapter", "0", "重连时是否启用正式记录点回退和跨章节状态恢复。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarLandingDirection = CreateConVar("lck_landing_direction", "1", "恢复落点。1=按存档分配，新玩家复用存档位置，2=全员回起始安全屋。", FCVAR_NOTIFY, true, 1.0, true, 2.0);
	g_CvarRescueVoteCooldown = CreateConVar("lck_rescue_vote_cooldown", "15", "两次发起卡关救援投票之间的冷却时间，单位为秒。0=关闭冷却。", FCVAR_NOTIFY, true, 0.0, true, 32767.0);
	g_CvarGameMode = FindConVar("mp_gamemode");
	g_CvarTempHealthDecay = FindConVar("pain_pills_decay_rate");
	g_CvarArchiveStrategy = CreateConVar("lck_archive_strategy", "3", "记录点策略。1=均匀抽样，2=先进先出，3=分层时间压缩。", FCVAR_NOTIFY, true, 1.0, true, 3.0);
	g_CvarArchiveLimit = CreateConVar("lck_archive_limit", "4", "策略 1 的抽样保留数或策略 3 的分组大小，最大为 lck_point_limit。", FCVAR_NOTIFY, true, 1.0);
	g_CvarCombatStats = CreateConVar("lck_stats_combat", "1", "保存击杀、爆头、射击和命中事件统计。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarDamageStats = CreateConVar("lck_stats_damage", "1", "保存输出伤害、受伤和受伤来源分类。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarMedicalStats = CreateConVar("lck_stats_medical", "1", "保存治疗、药物、复活和倒地统计。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarMatchInfoTemplate = CreateConVar("lck_match_info_template", "{map} | {date} | {player_count} 人 | {players}", "确认记录点后发送的对局信息模板。占位符：{map} {campaign} {chapter} {date} {time} {player_count} {players} {match_id}。", FCVAR_NOTIFY);
	g_CvarProtectionMode = CreateConVar("lck_restore_protection", "lock", "恢复保护方式：lock、safezone 或 none。", FCVAR_NOTIFY);
	g_CvarProtectionSeconds = CreateConVar("lck_protection_seconds", "10", "lock 模式恢复后锁定移动的秒数。", FCVAR_NOTIFY, true, 1.0, true, 120.0);
	g_CvarRestoreNativePause = CreateConVar("lck_restore_native_pause", "0", "lock 模式是否使用游戏原生暂停。0=关闭，1=启用。关闭时 Spitter 酸液内部计时仍按游戏时间运行。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarSafeZoneTimeout = CreateConVar("lck_safezone_timeout", "60", "safezone 模式从恢复完成开始计算的最长保护秒数。", FCVAR_NOTIFY, true, 1.0, true, 32767.0);
	g_CvarSafeZoneWidth = CreateConVar("lck_safezone_width", "512", "恢复安全区矩形宽度，单位 Hammer。", FCVAR_NOTIFY, true, 128.0, true, 4096.0);
	g_CvarSafeZoneDepth = CreateConVar("lck_safezone_depth", "384", "恢复安全区矩形深度，单位 Hammer。", FCVAR_NOTIFY, true, 128.0, true, 4096.0);
	g_CvarDisconnectPolicy = CreateConVar("lck_disconnect_policy", "keep", "玩家掉线处理：keep 保留状态，death 在重连时维持死亡状态。", FCVAR_NOTIFY);
	g_CvarDisconnectDownedPolicy = CreateConVar("lck_disconnect_downed_policy", "incap", "保留掉线状态时的倒地处理：incap 尝试重连后恢复倒地，death 以死亡状态继续。", FCVAR_NOTIFY);
	g_CvarWriteMode = CreateConVar("lck_write_mode", "cache", "玩家状态的内存缓存写入方式。cache=短周期，batch=分批。", FCVAR_NOTIFY);
	g_CvarBatchWriteSeconds = CreateConVar("lck_batch_write_seconds", "15", "batch 模式的内存缓存更新间隔，单位为秒。", FCVAR_NOTIFY, true, 15.0, true, 30.0);
	g_CvarReconnectPosition = CreateConVar("lck_reconnect_position", "origin", "重连玩家落点：origin 回到保存位置，teammate 传送到最近一名队友附近。", FCVAR_NOTIFY);
	g_CvarSaveSharedSupplies = CreateConVar("lck_save_shared_supplies", "0", "是否随记录点保存地图内可拾取的共享补给实体。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarRestoreSharedSupplies = CreateConVar("lck_restore_shared_supplies", "0", "是否在明确恢复记录点时重建记录点中的共享补给实体。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarSharedSupplyLimit = CreateConVar("lck_shared_supply_limit", "32", "单个记录点最多保存的共享补给实体数量。", FCVAR_NOTIFY, true, 0.0, true, 128.0);
	g_CvarSaveWorldProgress = CreateConVar("lck_save_world_progress", "0", "保存按钮、门、电梯、逻辑开关及地图障碍等机关状态？0=禁用，1=启用。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarRestoreWorldProgress = CreateConVar("lck_restore_world_progress", "0", "明确恢复记录点时恢复机关？同章节恢复会重载本章。0=禁用，1=启用。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarRestoreSkipIntro = CreateConVar("lck_restore_skip_intro", "1", "恢复记录点时是否跳过本章开头动画并等待导演释放幸存者位置。0=保留动画，1=跳过动画。", FCVAR_NOTIFY, true, 0.0, true, 1.0);
	g_CvarWorldProgressLimit = CreateConVar("lck_world_progress_limit", "512", "每个记录点最多保存的机关数，优先保留电梯平台和发生变化的机关。", FCVAR_NOTIFY, true, 256.0, true, float(MAX_WORLD_STATE_ENTITIES));

	// Existing ConVars keep the old engine bounds across a hot reload.
	RegisterCapacity(g_CvarMatchLimit);
	RegisterCapacity(g_CvarPointLimit);
	RegisterCapacity(g_CvarZombieLimit);
	RegisterCapacity(g_CvarArchiveLimit);
	RegisterCapacity(g_CvarSpecialPointLimit);
	g_CvarSnapshotCooldownSeconds.SetBounds(ConVarBound_Upper, true, 32767.0);
	g_CvarVoteDuration.SetBounds(ConVarBound_Upper, true, 32767.0);
	g_CvarRescueVoteCooldown.SetBounds(ConVarBound_Upper, true, 32767.0);
	g_CvarLandingDirection.SetBounds(ConVarBound_Lower, true, 1.0);
	g_CvarLandingDirection.SetBounds(ConVarBound_Upper, true, 2.0);
	g_CvarArchiveStrategy.SetBounds(ConVarBound_Lower, true, 1.0);
	g_CvarArchiveStrategy.SetBounds(ConVarBound_Upper, true, 3.0);
	g_CvarWorldProgressLimit.SetBounds(ConVarBound_Lower, true, 256.0);
	g_CvarWorldProgressLimit.SetBounds(ConVarBound_Upper, true, float(MAX_WORLD_STATE_ENTITIES));
}

#define CAPACITY_MAX "4294967295"

void RegisterCapacity(ConVar setting)
{
	setting.SetBounds(ConVarBound_Upper, false);
	setting.AddChangeHook(OnCapacityChanged);
}

bool DecimalLarger(const char[] value, const char[] maximum)
{
	int length = strlen(value);
	int digits = strlen(maximum);
	return length > digits || (length == digits && strcmp(value, maximum) > 0);
}

// A ConVar's float and signed integer accessors both lose values in the
// uint32 range. Only canonical decimal digits may reach SQL LIMIT/OFFSET.
bool ParseCapacity(const char[] raw, bool allowZero, char[] value, int size)
{
	int length = strlen(raw);
	if (length == 0)
		return false;
	int start;
	while (start < length - 1 && raw[start] == '0')
		start++;
	for (int i = start; i < length; i++)
	{
		if (raw[i] < '0' || raw[i] > '9')
			return false;
	}
	if (DecimalLarger(raw[start], CAPACITY_MAX))
		strcopy(value, size, CAPACITY_MAX);
	else if (!allowZero && raw[start] == '0')
		strcopy(value, size, "1");
	else
		strcopy(value, size, raw[start]);
	return true;
}

void ReadCapacity(ConVar setting, char[] value, int size)
{
	char raw[256];
	setting.GetString(raw, sizeof(raw));
	if (!ParseCapacity(raw, setting == g_CvarZombieLimit, value, size))
	{
		if (setting == g_CvarMatchLimit)
			strcopy(value, size, "70");
		else if (setting == g_CvarPointLimit)
			strcopy(value, size, "60");
		else if (setting == g_CvarArchiveLimit)
			strcopy(value, size, "4");
		else if (setting == g_CvarSpecialPointLimit)
			strcopy(value, size, "180");
		else
			strcopy(value, size, "64");
	}
}

void GetArchiveBounds(char[] capacity, int size, char[] groupSize, int groupLength)
{
	ReadCapacity(g_CvarPointLimit, capacity, size);
	ReadCapacity(g_CvarArchiveLimit, groupSize, groupLength);
	if (DecimalLarger(groupSize, capacity))
		strcopy(groupSize, groupLength, capacity);
}

public void OnCapacityChanged(ConVar setting, const char[] oldValue, const char[] newValue)
{
	static bool correcting;
	if (correcting)
		return;
	correcting = true;
	char value[16];
	if (!ParseCapacity(newValue, setting == g_CvarZombieLimit, value, sizeof(value))
		&& !ParseCapacity(oldValue, setting == g_CvarZombieLimit, value, sizeof(value)))
		ReadCapacity(setting, value, sizeof(value));
	if (!StrEqual(newValue, value))
		setting.SetString(value);
	if (setting == g_CvarPointLimit || setting == g_CvarArchiveLimit)
	{
		char capacity[16], groupSize[16];
		GetArchiveBounds(capacity, sizeof(capacity), groupSize, sizeof(groupSize));
		g_CvarArchiveLimit.GetString(value, sizeof(value));
		if (!StrEqual(value, groupSize))
			g_CvarArchiveLimit.SetString(groupSize);
	}
	correcting = false;
}

int CommonInfectedLimit()
{
	char value[16], available[16];
	ReadCapacity(g_CvarZombieLimit, value, sizeof(value));
	// Common infected are networked edicts. Do not allocate for a theoretical cap.
	int entities = GetMaxEntities();
	IntToString(entities, available, sizeof(available));
	return DecimalLarger(value, available) ? entities : StringToInt(value);
}
