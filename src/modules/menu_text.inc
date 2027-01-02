// The chapter ID (c5m5_bridge) and the mission title (The Parish) are
// distinct. Read the mounted mission metadata, including workshop campaigns.
static StringMap g_CampaignKeys;
static StringMap g_CampaignTitles;
static KeyValues g_CampaignChinese;

void IndexCampaignNames()
{
	delete g_CampaignKeys;
	delete g_CampaignTitles;
	delete g_CampaignChinese;
	g_CampaignKeys = new StringMap();
	g_CampaignTitles = new StringMap();
	// Prefer the Chinese name even if the server default language is English.
	char phrases[PLATFORM_MAX_PATH];
	BuildPath(Path_SM, phrases, sizeof(phrases), "translations/chi/missions.phrases.txt");
	if (FileExists(phrases))
	{
		g_CampaignChinese = new KeyValues("Phrases");
		if (!g_CampaignChinese.ImportFromFile(phrases))
			delete g_CampaignChinese;
	}
	DirectoryListing missions = OpenDirectory("missions", true);
	if (missions == null)
		return;

	FileType type;
	char file[PLATFORM_MAX_PATH], path[PLATFORM_MAX_PATH];
	while (missions.GetNext(file, sizeof(file), type))
	{
		int length = strlen(file);
		if (type != FileType_File || length < 5 || !StrEqual(file[length - 4], ".txt", false))
			continue;
		Format(path, sizeof(path), "missions/%s", file);
		IndexCampaignFile(path);
	}
	delete missions;
}

static void IndexCampaignFile(const char[] path)
{
	File file = OpenFile(path, "rb", true);
	if (file == null)
		return;
	static char text[65536];
	int size = file.Size();
	if (size < 1 || size >= sizeof(text) || file.ReadString(text, sizeof(text), size) != size)
	{
		delete file;
		return;
	}
	delete file;
	text[size] = '\0';
	KeyValues mission = new KeyValues("mission");
	int offset = (text[0] == 0xEF && text[1] == 0xBB && text[2] == 0xBF) ? 3 : 0;
	if (!mission.ImportFromString(text[offset], path))
	{
		delete mission;
		return;
	}
	char key[128], title[192], map[64];
	mission.GetString("Name", key, sizeof(key));
	mission.GetString("DisplayTitle", title, sizeof(title));
	if (mission.JumpToKey("modes") && mission.JumpToKey("coop") && mission.GotoFirstSubKey())
	{
		do
		{
			mission.GetString("Map", map, sizeof(map));
			if (map[0] == '\0')
				continue;
			NormalizeMapKey(map);
			if (key[0] != '\0')
				g_CampaignKeys.SetString(map, key, false);
			if (title[0] != '\0' && title[0] != '#')
				g_CampaignTitles.SetString(map, title, false);
		}
		while (mission.GotoNextKey());
	}
	delete mission;
}

static void NormalizeMapKey(char[] map)
{
	for (int i = 0; map[i] != '\0'; i++)
		map[i] = CharToLower(map[i]);
}

void GetCampaignTitle(int client, const char[] map, char[] output, int maxlength)
{
	static const char official[][] =
	{
		"", "死亡中心", "黑色狂欢节", "沼泽激战", "暴风骤雨", "教区", "短暂时刻", "牺牲",
		"毫不留情", "坠机险途", "死亡丧钟", "静寂时分", "血腥收获", "刺骨寒溪", "临死一搏"
	};
	char key[128], lookup[64];
	strcopy(lookup, sizeof(lookup), map);
	NormalizeMapKey(lookup);
	bool known = g_CampaignKeys.GetString(lookup, key, sizeof(key));
	int number;
	int digits = lookup[0] == 'c' ? StringToIntEx(lookup[1], number) : 0;
	bool standard = digits > 0 && lookup[digits + 1] == 'm' && IsCharNumeric(lookup[digits + 2])
		&& number > 0 && number < sizeof(official);
	if (!known && StrEqual(map, "c1m1_hotel_short", false))
		strcopy(key, sizeof(key), "L4D2C1Short");
	else if (!known && standard)
		Format(key, sizeof(key), "L4D2C%d", number);
	if (key[0] != '\0' && g_CampaignChinese != null && g_CampaignChinese.JumpToKey(key))
	{
		g_CampaignChinese.GetString("chi", output, maxlength);
		g_CampaignChinese.Rewind();
		if (output[0] != '\0')
			return;
	}
	if (standard && (!known || StrContains(key, "L4D2C", false) == 0) && !StrEqual(key, "L4D2C1Short", false))
		strcopy(output, maxlength, official[number]);
	else if (key[0] != '\0' && TranslationPhraseExists(key))
		Format(output, maxlength, "%T", key, client);
	else if (!g_CampaignTitles.GetString(lookup, output, maxlength))
		strcopy(output, maxlength, known ? key : map);
}

// Budget menu lines by both code points and UTF-8 bytes. Never split a
// multibyte character or let a player name insert extra lines or menu colors.
void ShortMenuText(const char[] source, char[] output, int maxlength, int limit)
{
	int length = strlen(source);
	int used, characters;
	output[0] = '\0';
	for (int i = 0; i < length; )
	{
		int bytes = GetCharBytes(source[i]);
		if (bytes < 1 || bytes > 4 || i + bytes > length)
			bytes = 1;
		bool last = i + bytes >= length;
		if (characters >= limit || used + bytes + (last ? 1 : 4) > maxlength)
		{
			StrCat(output, maxlength, "…");
			break;
		}
		if (bytes == 1 && (source[i] < 32 || source[i] == 127))
			output[used++] = ' ';
		else
		{
			for (int j = 0; j < bytes; j++)
				output[used++] = source[i + j];
		}
		output[used] = '\0';
		characters++;
		i += bytes;
	}
	TrimString(output);
	if (output[0] == '\0')
		FormatKeeperMessage(output, maxlength, "menu.item.unnamed", "未命名");
}

void FormatMatchAge(int timestamp, int now, char[] output, int maxlength)
{
	int age = timestamp > 0 && timestamp < now ? now - timestamp : 0;
	if (age < 60)
		FormatKeeperMessage(output, maxlength, "menu.age.seconds", "{value:%d}秒前", age);
	else if (age < 3600)
		FormatKeeperMessage(output, maxlength, "menu.age.minutes", "{value:%d}分钟前", age / 60);
	else if (age < 86400)
		FormatKeeperMessage(output, maxlength, "menu.age.hours", "{value:%d}小时前", age / 3600);
	else
	{
		// Count completed calendar months, including month-end anniversaries.
		char start[24], end[24];
		FormatTime(start, sizeof(start), "%Y%m%d%H%M%S", timestamp);
		FormatTime(end, sizeof(end), "%Y%m%d%H%M%S", now);
		char startClock[8], endClock[8];
		strcopy(startClock, sizeof(startClock), start[8]);
		strcopy(endClock, sizeof(endClock), end[8]);
		int remainder = strcmp(startClock, endClock);
		start[8] = end[8] = '\0';
		int a = StringToInt(start);
		int b = StringToInt(end);
		int year = b / 10000;
		int month = (b / 100) % 100;
		int months = (year - a / 10000) * 12 + month - (a / 100) % 100;
		static const int monthDays[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
		int days = monthDays[month];
		if (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))
			days++;
		int day = a % 100 < days ? a % 100 : days;
		if (b % 100 < day || (b % 100 == day && remainder > 0))
			months--;
		if (months >= 12)
			FormatKeeperMessage(output, maxlength, "menu.age.years", "{value:%d}年前", months / 12);
		else if (months > 0)
			FormatKeeperMessage(output, maxlength, "menu.age.months", "{value:%d}月前", months);
		else
			FormatKeeperMessage(output, maxlength, "menu.age.days", "{value:%d}天前", age / 86400);
	}
}
