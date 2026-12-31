void DebugMessage(const char[] format, any ...)
{
	if (g_CvarDebug == null || !g_CvarDebug.BoolValue)
		return;

	char message[256];
	VFormat(message, sizeof(message), format, 2);
	PrintToServer("[Checkpoint Keeper DEBUG] %s", message);
	PrintToChatAll("\x04[存档调试]\x01%s", message);
}

void DebugCooldown(const char[] source, int remaining)
{
	if (g_CvarDebug == null || !g_CvarDebug.BoolValue || g_LastCooldownDebugAttemptAt == g_LastSnapshotAttemptAt)
		return;

	g_LastCooldownDebugAttemptAt = g_LastSnapshotAttemptAt;
	DebugMessage("%s保存请求被安全屋冷却拦截，剩余 %d 秒。", source, remaining);
}
