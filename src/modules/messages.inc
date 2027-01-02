#define KEEPER_MESSAGE_TEMPLATE_MAX 768
#define KEEPER_MESSAGE_OUTPUT_MAX 1024
#define KEEPER_MESSAGE_NAMED_ARG_MAX 16
#define KEEPER_MESSAGE_ARG_NAME_MAX 48
#define KEEPER_MESSAGE_ARG_VALUE_MAX 256

StringMap g_KeeperMessageOverrides;
StringMap g_KeeperValidatedTemplateResults;

bool LoadKeeperMessages()
{
	char path[PLATFORM_MAX_PATH];
	BuildPath(Path_SM, path, sizeof(path), "configs/cpk_messages.cfg");
	if (!FileExists(path))
	{
		LogError("找不到消息模板文件：%s。插件继续使用内置默认文本。", path);
		return false;
	}

	KeyValues config = new KeyValues("CPKMessages");
	config.SetEscapeSequences(true);
	if (!config.ImportFromFile(path))
	{
		delete config;
		LogError("无法读取消息模板文件：%s。保留当前已加载模板。", path);
		return false;
	}

	StringMap loaded = new StringMap();
	char key[128], value[KEEPER_MESSAGE_TEMPLATE_MAX];
	if (config.GotoFirstSubKey(false))
	{
		do
		{
			config.GetSectionName(key, sizeof(key));
			if (key[0] == '\0')
				continue;
			if (config.GetDataType(NULL_STRING) != KvData_String)
				continue;
			config.GetString(NULL_STRING, value, sizeof(value));
			loaded.SetString(key, value);
		}
		while (config.GotoNextKey(false));
	}
	delete config;

	if (loaded.Size == 0)
	{
		delete loaded;
		LogError("消息模板文件没有可读取的键值：%s。保留当前已加载模板。", path);
		return false;
	}

	delete g_KeeperMessageOverrides;
	g_KeeperMessageOverrides = loaded;
	delete g_KeeperValidatedTemplateResults;
	g_KeeperValidatedTemplateResults = new StringMap();
	LogMessage("已加载 %d 项玩家消息模板。", loaded.Size);
	return true;
}

static bool ReadKeeperNamedField(const char[] schema, int &position, char[] name, int nameMax, char[] specifier, int specifierMax)
{
	int length = strlen(schema);
	while (position < length)
	{
		if (schema[position] != '{')
		{
			position++;
			continue;
		}

		int nameStart = position + 1;
		int colon = nameStart;
		while (colon < length && schema[colon] != ':' && schema[colon] != '}')
			colon++;
		if (colon >= length || schema[colon] != ':')
		{
			position = colon + 1;
			continue;
		}

		int close = colon + 1;
		while (close < length && schema[close] != '}')
			close++;
		if (close >= length || schema[colon + 1] != '%')
		{
			position = close + 1;
			continue;
		}

		int nameLength = colon - nameStart;
		if (nameLength <= 0 || nameLength >= nameMax || close - colon <= 1 || close - colon >= specifierMax)
		{
			position = close + 1;
			continue;
		}

		for (int i = 0; i < nameLength; i++)
			name[i] = schema[nameStart + i];
		name[nameLength] = '\0';
		int specifierLength = close - colon - 1;
		for (int i = 0; i < specifierLength; i++)
			specifier[i] = schema[colon + 1 + i];
		specifier[specifierLength] = '\0';
		position = close + 1;
		return true;
	}
	return false;
}

static bool IsKeeperReservedToken(const char[] name)
{
	return StrEqual(name, "prefix")
		|| StrEqual(name, "default")
		|| StrEqual(name, "green")
		|| StrEqual(name, "olive");
}

static int GetKeeperNamedArgSchema(const char[] schema, char names[][KEEPER_MESSAGE_ARG_NAME_MAX], char specifiers[][32])
{
	int position;
	char name[KEEPER_MESSAGE_ARG_NAME_MAX], specifier[32];
	int count = 0;
	while (ReadKeeperNamedField(schema, position, name, sizeof(name), specifier, sizeof(specifier)))
	{
		if (count >= KEEPER_MESSAGE_NAMED_ARG_MAX)
			return -1;
		strcopy(names[count], KEEPER_MESSAGE_ARG_NAME_MAX, name);
		strcopy(specifiers[count], sizeof(specifiers[]), specifier);
		count++;
	}
	return count;
}

static bool KeeperSchemaHasField(const char[] schema, const char[] field)
{
	char names[KEEPER_MESSAGE_NAMED_ARG_MAX][KEEPER_MESSAGE_ARG_NAME_MAX];
	char specifiers[KEEPER_MESSAGE_NAMED_ARG_MAX][32];
	int count = GetKeeperNamedArgSchema(schema, names, specifiers);
	for (int i = 0; i < count; i++)
	{
		if (StrEqual(names[i], field))
			return true;
	}
	return false;
}

static bool KeeperNamedTemplateIsValid(const char[] configured, const char[] schema)
{
	for (int i = 0; configured[i] != '\0'; i++)
	{
		if (configured[i] != '{')
			continue;

		int close = i + 1;
		while (configured[close] != '\0' && configured[close] != '}')
			close++;
		if (configured[close] != '}')
			return false;

		char name[KEEPER_MESSAGE_ARG_NAME_MAX];
		int length = close - i - 1;
		int nameLength = 0;
		while (nameLength < length && configured[i + 1 + nameLength] != ':')
			nameLength++;
		if (nameLength <= 0 || nameLength >= sizeof(name))
			return false;
		for (int j = 0; j < nameLength; j++)
			name[j] = configured[i + 1 + j];
		name[nameLength] = '\0';

		if (!IsKeeperReservedToken(name) && !KeeperSchemaHasField(schema, name))
			return false;
		i = close;
	}
	return true;
}

void GetKeeperMessageTemplate(const char[] key, const char[] fallback, char[] output, int maxlength)
{
	if (g_KeeperMessageOverrides == null || !g_KeeperMessageOverrides.GetString(key, output, maxlength))
	{
		strcopy(output, maxlength, fallback);
		return;
	}

	int validationResult;
	if (g_KeeperValidatedTemplateResults == null
		|| !g_KeeperValidatedTemplateResults.GetValue(key, validationResult))
	{
		validationResult = KeeperNamedTemplateIsValid(output, fallback) ? 1 : 0;
		if (g_KeeperValidatedTemplateResults != null)
			g_KeeperValidatedTemplateResults.SetValue(key, validationResult);
		if (validationResult == 0)
			LogError("消息模板 %s 含有未知的命名占位符，当前使用内置文本。", key);
	}

	if (validationResult == 0)
		strcopy(output, maxlength, fallback);
}

static void ResolveKeeperMessagePrefix(char[] text, int maxlength)
{
	if (StrContains(text, "{prefix}") != -1)
	{
		char prefix[128] = "[存档]";
		if (g_KeeperMessageOverrides != null)
			g_KeeperMessageOverrides.GetString("prefix", prefix, sizeof(prefix));
		ReplaceString(text, maxlength, "{prefix}", prefix, false);
	}
}

static void ResolveKeeperMessageColors(char[] text, int maxlength)
{
	static const char colorTokens[][] =
	{
		"{default}", "{darkred}", "{green}", "{lightgreen}",
		"{red}", "{blue}", "{olive}", "{lime}",
		"{lightred}", "{purple}", "{grey}", "{yellow}",
		"{orange}", "{bluegrey}", "{lightblue}", "{darkblue}",
		"{grey2}", "{orchid}", "{lightred2}", "{teamcolor}"
	};
	static const char colorCodes[][] =
	{
		"\x01", "\x01", "\x04", "\x01",
		"\x01", "\x01", "\x05", "\x01",
		"\x01", "\x01", "\x01", "\x01",
		"\x01", "\x01", "\x01", "\x01",
		"\x01", "\x01", "\x01", "\x01"
	};
	for (int i = 0; i < sizeof(colorTokens); i++)
	{
		if (StrContains(text, colorTokens[i]) != -1)
			ReplaceString(text, maxlength, colorTokens[i], colorCodes[i], false);
	}
}

static void StripKeeperColorMarkers(char[] text, int maxlength)
{
	static const char colorTokens[][] =
	{
		"{default}", "{darkred}", "{green}", "{lightgreen}",
		"{red}", "{blue}", "{olive}", "{lime}",
		"{lightred}", "{purple}", "{grey}", "{yellow}",
		"{orange}", "{bluegrey}", "{lightblue}", "{darkblue}",
		"{grey2}", "{orchid}", "{lightred2}", "{teamcolor}"
	};
	for (int i = 0; i < sizeof(colorTokens); i++)
	{
		if (StrContains(text, colorTokens[i]) != -1)
			ReplaceString(text, maxlength, colorTokens[i], "", false);
	}
}

static void AppendKeeperMessageText(char[] output, int maxlength, int &position, const char[] value)
{
	for (int i = 0; value[i] != '\0' && position < maxlength - 1; i++)
		output[position++] = value[i];
	output[position] = '\0';
}

static void RenderKeeperNamedTemplate(char[] output, int maxlength, const char[] format, const char[][] names, const char[][] values, int fieldCount)
{
	char source[KEEPER_MESSAGE_OUTPUT_MAX];
	strcopy(source, sizeof(source), format);
	output[0] = '\0';
	int outputPosition = 0;
	for (int i = 0; source[i] != '\0' && outputPosition < maxlength - 1;)
	{
		if (source[i] != '{')
		{
			output[outputPosition++] = source[i++];
			continue;
		}

		int close = i + 1;
		while (source[close] != '\0' && source[close] != '}')
			close++;
		if (source[close] != '}')
		{
			output[outputPosition++] = source[i++];
			continue;
		}

		char field[KEEPER_MESSAGE_ARG_NAME_MAX];
		int fieldLength = 0;
		while (i + 1 + fieldLength < close && source[i + 1 + fieldLength] != ':')
			fieldLength++;
		bool replaced = false;
		if (fieldLength > 0 && fieldLength < sizeof(field))
		{
			for (int j = 0; j < fieldLength; j++)
				field[j] = source[i + 1 + j];
			field[fieldLength] = '\0';
			for (int j = 0; j < fieldCount; j++)
			{
				if (StrEqual(field, names[j]))
				{
					AppendKeeperMessageText(output, maxlength, outputPosition, values[j]);
					replaced = true;
					break;
				}
			}
		}
		if (!replaced)
		{
			for (int j = i; j <= close && outputPosition < maxlength - 1; j++)
				output[outputPosition++] = source[j];
			output[outputPosition] = '\0';
		}
		i = close + 1;
	}
	output[outputPosition] = '\0';
}

void FormatKeeperMessage(char[] output, int maxlength, const char[] key, const char[] fallback, any ...)
{
	char format[KEEPER_MESSAGE_TEMPLATE_MAX];
	char names[KEEPER_MESSAGE_NAMED_ARG_MAX][KEEPER_MESSAGE_ARG_NAME_MAX];
	char specifiers[KEEPER_MESSAGE_NAMED_ARG_MAX][32];
	char values[KEEPER_MESSAGE_NAMED_ARG_MAX][KEEPER_MESSAGE_ARG_VALUE_MAX];
	GetKeeperMessageTemplate(key, fallback, format, sizeof(format));
	int fieldCount = GetKeeperNamedArgSchema(fallback, names, specifiers);
	if (fieldCount < 0)
	{
		strcopy(output, maxlength, format);
		LogError("消息模板 %s 包含超过 %d 个命名参数。", key, KEEPER_MESSAGE_NAMED_ARG_MAX);
	}
	else
	{
		for (int i = 0; i < fieldCount; i++)
			VFormat(values[i], sizeof(values[]), specifiers[i], 5 + i);
		RenderKeeperNamedTemplate(output, maxlength, format, names, values, fieldCount);
	}
	ResolveKeeperMessagePrefix(output, maxlength);
	if (StrContains(key, "save.reject.", false) != 0)
		StripKeeperColorMarkers(output, maxlength);
}

void SendKeeperMessage(int client, bool commandReply, const char[] key, const char[] fallback, any ...)
{
	char format[KEEPER_MESSAGE_TEMPLATE_MAX];
	char message[KEEPER_MESSAGE_OUTPUT_MAX];
	char names[KEEPER_MESSAGE_NAMED_ARG_MAX][KEEPER_MESSAGE_ARG_NAME_MAX];
	char specifiers[KEEPER_MESSAGE_NAMED_ARG_MAX][32];
	char values[KEEPER_MESSAGE_NAMED_ARG_MAX][KEEPER_MESSAGE_ARG_VALUE_MAX];
	GetKeeperMessageTemplate(key, fallback, format, sizeof(format));
	int fieldCount = GetKeeperNamedArgSchema(fallback, names, specifiers);
	if (fieldCount < 0)
	{
		strcopy(message, sizeof(message), format);
		LogError("消息模板 %s 包含超过 %d 个命名参数。", key, KEEPER_MESSAGE_NAMED_ARG_MAX);
	}
	else
	{
		for (int i = 0; i < fieldCount; i++)
			VFormat(values[i], sizeof(values[]), specifiers[i], 5 + i);
		RenderKeeperNamedTemplate(message, sizeof(message), format, names, values, fieldCount);
	}
	ResolveKeeperMessagePrefix(message, sizeof(message));
	if (commandReply && client <= 0)
		StripKeeperColorMarkers(message, sizeof(message));
	else
		ResolveKeeperMessageColors(message, sizeof(message));

	if (commandReply)
		CReplyToCommand(client, "%s", message);
	else if (client <= 0)
		CPrintToChatAll("%s", message);
	else if (IsClientInGame(client))
		CPrintToChat(client, "%s", message);
}

void SetKeeperMenuTitle(Menu menu, const char[] key, const char[] fallback, any ...)
{
	char format[KEEPER_MESSAGE_TEMPLATE_MAX];
	char title[KEEPER_MESSAGE_OUTPUT_MAX];
	char names[KEEPER_MESSAGE_NAMED_ARG_MAX][KEEPER_MESSAGE_ARG_NAME_MAX];
	char specifiers[KEEPER_MESSAGE_NAMED_ARG_MAX][32];
	char values[KEEPER_MESSAGE_NAMED_ARG_MAX][KEEPER_MESSAGE_ARG_VALUE_MAX];
	GetKeeperMessageTemplate(key, fallback, format, sizeof(format));
	int fieldCount = GetKeeperNamedArgSchema(fallback, names, specifiers);
	if (fieldCount < 0)
	{
		strcopy(title, sizeof(title), format);
		LogError("消息模板 %s 包含超过 %d 个命名参数。", key, KEEPER_MESSAGE_NAMED_ARG_MAX);
	}
	else
	{
		for (int i = 0; i < fieldCount; i++)
			VFormat(values[i], sizeof(values[]), specifiers[i], 4 + i);
		RenderKeeperNamedTemplate(title, sizeof(title), format, names, values, fieldCount);
	}
	ResolveKeeperMessagePrefix(title, sizeof(title));
	StripKeeperColorMarkers(title, sizeof(title));
	menu.SetTitle("%s", title);
}

void AddKeeperMenuItem(Menu menu, const char[] info, const char[] key, const char[] fallback, int style = ITEMDRAW_DEFAULT)
{
	char label[KEEPER_MESSAGE_OUTPUT_MAX];
	FormatKeeperMessage(label, sizeof(label), key, fallback);
	menu.AddItem(info, label, style);
}

public Action Command_ReloadKeeperMessages(int client, int args)
{
	if (!LoadKeeperMessages())
	{
		SendKeeperMessage(client, true, "messages.reload_failed", "{prefix} 消息配置读取失败，继续使用上一次配置或内置文本。");
		return Plugin_Handled;
	}

	SendKeeperMessage(client, true, "messages.reload_success", "{prefix} 已重载 {count:%d} 项消息模板。", g_KeeperMessageOverrides.Size);
	return Plugin_Handled;
}
