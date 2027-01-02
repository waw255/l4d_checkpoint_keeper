// Use the actual in-game navigation flow at capture time. Only players
// in this checkpoint's active SteamID roster contribute to the maximum.
float GetRouteLength()
{
	if (GetFeatureStatus(FeatureType_Native, "L4D2Direct_GetMapMaxFlowDistance") != FeatureStatus_Available
		|| GetFeatureStatus(FeatureType_Native, "L4D_GetLastKnownArea") != FeatureStatus_Available
		|| GetFeatureStatus(FeatureType_Native, "L4D2Direct_GetTerrorNavAreaFlow") != FeatureStatus_Available)
		return 0.0;

	float total = L4D2Direct_GetMapMaxFlowDistance();
	return total > 0.0 && total < 100000000.0 ? total : 0.0;
}

int GetPlayerRoutePercent(int client, float total)
{
	if (total <= 0.0 || !IsPlayerAlive(client))
		return -1;
	Address area = view_as<Address>(L4D_GetLastKnownArea(client));
	if (area == Address_Null)
		return -1;
	float flow = L4D2Direct_GetTerrorNavAreaFlow(area);
	if (!(flow >= 0.0 && flow < 100000000.0))
		return -1;
	return flow >= total ? 100 : RoundToNearest(flow / total * 100.0);
}

void FormatRoutePercent(int percent, char[] output, int maxlength)
{
	if (percent < 0 || percent > 100)
		FormatKeeperMessage(output, maxlength, "menu.route.unknown", "路程未知");
	else
		FormatKeeperMessage(output, maxlength, "menu.route.percent", "路程 {percent:%d}%", percent);
}
