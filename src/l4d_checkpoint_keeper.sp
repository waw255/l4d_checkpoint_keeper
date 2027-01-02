#pragma semicolon 1
#pragma newdecls required

#include <sourcemod>
#include <sdktools>
#include <sdkhooks>
#include <colors>
#include <left4dhooks>
#include <l4d2_nativevote>
#include "modules/state.inc"

public Plugin myinfo =
{
	name = "L4D Checkpoint Keeper",
	author = "l4d_checkpoint_keeper contributors",
	description = "持久化保存 L4D2 对局并提供人工恢复入口",
	version = PLUGIN_VERSION,
	url = ""
};

#include "modules/config.inc"
#include "modules/messages.inc"
#include "modules/lifecycle.inc"
#include "modules/debug.inc"
#include "modules/game_stats.inc"
#include "modules/mission_clock.inc"
#include "modules/database.inc"
#include "modules/statistics.inc"
#include "modules/archive.inc"
#include "modules/snapshot_checks.inc"
#include "modules/checkpoints.inc"
#include "modules/entities.inc"
#include "modules/world_progress.inc"
#include "modules/menu_text.inc"
#include "modules/route_progress.inc"
#include "modules/restore_menu.inc"
#include "modules/restore_confirm.inc"
#include "modules/voting.inc"
#include "modules/rescue.inc"
#include "modules/protection.inc"
#include "modules/restore_bots.inc"
#include "modules/restore.inc"
#include "modules/reconnect.inc"
#include "modules/player_storage.inc"
