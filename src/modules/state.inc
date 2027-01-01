#define PLUGIN_VERSION "0.6.25"
#define DATABASE_NAME "l4d_checkpoint_keeper"
#define MAX_SHARED_SUPPLIES 128
#define MAX_TRACKED_ENTITIES 2048
#define MAX_RECONNECT_CACHE_ENTRIES 256
#define MAX_WORLD_STATE_ENTITIES 1000000
#define MAX_GAME_STATS_SERIALIZED 6144
#define GAME_STAT_VALUE_COUNT 512
#define GAME_STAT_SCALAR_COUNT 56
#define MAX_GAME_STAT_ARRAY_LENGTH 160
#define SNAPSHOT_FLAG_SAFE_ROOM (1 << 0)
#define SNAPSHOT_FLAG_ADMIN (1 << 1)
#define SNAPSHOT_FLAG_PERIODIC (1 << 2)
#define SNAPSHOT_FLAG_STATS_COMPLETE (1 << 3)
#define SNAPSHOT_FLAG_SPECIAL (1 << 4)
#define SNAPSHOT_FLAG_COMMON_CAPTURED (1 << 5)
#define SNAPSHOT_FLAG_SPECIAL_CAPTURED (1 << 6)

enum RestoreVoteMode
{
	VoteMode_Menu = 0,
	VoteMode_Native
}

enum KeeperVoteAction
{
	KeeperVoteRestore = 0,
	KeeperVoteRescue,
	KeeperVoteSave
}

enum RestoreProtectionMode
{
	ProtectionNone = 0,
	ProtectionLock,
	ProtectionSafeZone
}

// Keep p0..p11 in the v8 table. Only tagged rows use the typed adapters.
#define WORLD_TYPED (1 << 16)
#define WORLD_REMOVED (1 << 17)
#define WORLD_OUTPUT_FIRED (1 << 18)
#define WORLD_COLLISION_PACKED (1 << 31)

enum
{
	WorldPropHealth = 0,
	WorldPropToggleState,
	WorldPropLocked,
	WorldPropDisabled,
	WorldPropLegacyReserved,
	WorldPropDoorState,
	WorldPropBranch,
	WorldPropFraction,
	WorldPropDirection,
	WorldPropCollision,
	WorldPropCounter,
	WorldPropLiftTargetZ,
	WorldPropGasCanPours = WorldPropLiftTargetZ,
	WorldPropFinaleStage = WorldPropFraction,
	WorldPropFinaleScavengeScore = WorldPropDirection,
	WorldPropFinaleScavengeScoreIndex = WorldPropCollision,
	WorldPropCount = 12
}

enum StatCounter
{
	StatCommonKills = 0,
	StatSpecialKills,
	StatTankKills,
	StatWitchKills,
	StatHeadshots,
	StatDamageDone,
	StatDamageTaken,
	StatFriendlyDamage,
	StatInfectedDamage,
	StatEnvironmentDamage,
	StatFireDamage,
	StatFallDamage,
	StatShots,
	StatHits,
	StatMedkitsUsed,
	StatMedkitsShared,
	StatPillsUsed,
	StatAdrenalineUsed,
	StatDefibsUsed,
	StatRevives,
	StatRescued,
	StatIncaps,
	StatCounterCount
}

enum struct SavedPlayer
{
	char steamid[32];
	char name[128];
	char map[64];
	char weapon0[64];
	char weapon1[64];
	char weapon2[64];
	char weapon3[64];
	char weapon4[64];
	char meleeScript[64];
	char gameStats[MAX_GAME_STATS_SERIALIZED];
	int clips[5];
	int reserveAmmo;
	int weaponUpgrades;
	int upgradedAmmoLoaded;
	int dualPistols;
	int capturedAt;
	float origin[3];
	float angles[3];
	float velocity[3];
	float bufferHealth;
	float bufferTime;
	int health;
	int incapCount;
	int alive;
	bool incapacitated;
	bool thirdStrike;
	bool goingToDie;
	bool hanging;
	int preIncapHealth;
	int preIncapBuffer;
	int pinnedClass;
	bool chargerPummel;
	float pinnedOrigin[3];
	float boomedRemaining;
}

enum struct SavedEntity
{
	char classname[64];
	float origin[3];
	float angles[3];
	float velocity[3];
	float remaining;
	int extra;
}

enum struct SavedWorldEntity
{
	char classname[64];
	float origin[3];
	float angles[3];
	int hammerId;
	int propertyMask;
	int properties[WorldPropCount];

	void Set(int field, int value)
	{
		this.propertyMask |= 1 << field;
		this.properties[field] = value;
	}

	bool Has(int field)
	{
		return (this.propertyMask & (1 << field)) != 0;
	}
}


Database g_Database;
bool g_DatabaseReady;
bool g_SnapshotInFlight;
bool g_StatsRestoreInFlight;
bool g_RoundStatsSealed;
bool g_CampaignShotCoverage;
bool g_LatePluginLoad;
bool g_ReconnectRestoreDamage[MAXPLAYERS + 1];
bool g_NaturalTransition;
// Keep personal snapshots across natural campaign chapter changes only.
bool g_CarryReconnectCache;
// Natural chapter changes must not be mistaken for a reconnect that should
// load the newest personal checkpoint on the next map.
bool g_SuppressReconnectRestore;
// Keep natural chapter transitions from being mistaken for personal reconnects.
// The guard is released after a real disconnect in the newly loaded chapter.
bool g_ChapterTransitionRestoreBlock;
bool g_ChapterTransitionMapReady;
bool g_RestoreInProgress;
bool g_RestoreIntroPending;
bool g_RestoreIntroGateInitialized;
bool g_RestoreIntroReady;
bool g_RestoreIntroObserved;
bool g_RestoreIntroSkipIssued;
bool g_RestoreIntroPositionGuardActive;
bool g_RestoreLateForcePending;
int g_RestoreIntroSkipAttempts;
int g_RestoreIntroPositionGuardToken;
int g_RestoreIntroPositionGuardMatch;
float g_RestoreIntroPositionGuardUntil;
bool g_RestoreVoteInProgress;
bool g_VoteSaveSpecial;
int g_VoteSaveInitiator;
bool g_ModeWarningIssued;
bool g_ProtectionActive;
bool g_RestoreHanging[MAXPLAYERS + 1];
int g_RestorePreIncapHealth[MAXPLAYERS + 1];
int g_RestorePreIncapBuffer[MAXPLAYERS + 1];
bool g_DirectorNoSpecialsPrevious;
bool g_DirectorNoSpecialsSavedForRun;
bool g_EntityMoveTypeSaved[MAX_TRACKED_ENTITIES];
bool g_EntityFreezeYielded[MAX_TRACKED_ENTITIES];
bool g_EntityNextBotFreezeFlagSaved[MAX_TRACKED_ENTITIES];
int g_EntityNextBotFreezeFlag[MAX_TRACKED_ENTITIES];
bool g_SurvivorDamageSaved[MAXPLAYERS + 1];
bool g_SurvivorDamageYielded[MAXPLAYERS + 1];
bool g_ProtectionBufferPaused[MAXPLAYERS + 1];
bool g_ProtectionPlayerWasInside[MAXPLAYERS + 1];
bool g_ProtectionITPaused[MAXPLAYERS + 1];
bool g_ProtectionGamePaused;
bool g_ProtectionProjectileTimerPaused[MAX_TRACKED_ENTITIES];
int g_ProtectionClientEndTime[MAXPLAYERS + 1];
int g_SurvivorPreviousDamage[MAXPLAYERS + 1];
int g_EntityPreviousMoveType[MAX_TRACKED_ENTITIES];
float g_ProtectionITRemaining[MAXPLAYERS + 1];
float g_ProtectionProjectileTimerRemaining[MAX_TRACKED_ENTITIES];
RestoreProtectionMode g_ProtectionMode;
int g_ProtectionEndTime;
int g_ProtectionLastCountdown;
int g_BeamSprite;
bool g_MissionDurationOverrideActive;
int g_MissionDurationOverrideBase;
float g_MissionClockGameStart;
int g_MissionDurationResourceRef = INVALID_ENT_REFERENCE;
int g_MissionWipes = -1;
int g_MissionClockMatch;
bool g_MissionClockPaused;
bool g_MissionHasWipes;
float g_MissionDurationSearchAfter;
float g_ProtectionCenter[3];
float g_ProtectionHalfWidth;
float g_ProtectionHalfDepth;
KeeperVoteAction g_ActiveVoteAction;
bool g_ReconnectPending[MAXPLAYERS + 1];
bool g_StatsDirty[MAXPLAYERS + 1];
int g_StatsPending[MAXPLAYERS + 1][StatCounterCount];
char g_StatsSteamId[MAXPLAYERS + 1][32];
char g_StatsName[MAXPLAYERS + 1][128];
int g_CurrentMatchId;
int g_VoteMatchId;
int g_VoteSequence;
int g_VoteInitiator;
char g_VoteMap[64];
int g_EligibleVoters;
int g_LastSnapshotAt;
int g_LastSnapshotAttemptAt;
int g_SnapshotAttemptSerial;
int g_SnapshotInFlightId;
int g_LastCooldownDebugAttemptAt;
int g_LastCacheWrite;
int g_LastRescueVoteAt;
bool g_RescuePending;
int g_RescueMatchId;
char g_RescueMap[64];
char g_CurrentMap[64];
char g_RestoreMap[64];
SavedPlayer g_SavedPlayers[MAXPLAYERS + 1];
SavedPlayer g_SavedBots[MAXPLAYERS + 1];
int g_SavedBotCharacter[MAXPLAYERS + 1];
int g_SavedBotOrdinal[MAXPLAYERS + 1];
int g_SavedBotCount;
ArrayList g_SavedEntities;
SavedEntity g_SavedSharedSupplies[MAX_SHARED_SUPPLIES];
ArrayList g_SavedWorldEntities;
StringMap g_ReconnectCache;
int g_SavedPlayerCount;
int g_SavedEntityCount;
int g_SavedSharedSupplyCount;
int g_SavedWorldEntityCount;
int g_MenuIntent[MAXPLAYERS + 1];
bool g_MenuSpecial[MAXPLAYERS + 1];
bool g_MenuAdmin[MAXPLAYERS + 1];
int g_MenuMatchId[MAXPLAYERS + 1];
int g_MenuSequence[MAXPLAYERS + 1];
int g_MenuChapter[MAXPLAYERS + 1];
char g_MenuChapterMap[MAXPLAYERS + 1][64];
int g_RestorePointCount;
bool g_RestorePointAlive[MAXPLAYERS + 1];
StringMap g_RestoreLiftExclusions;
int g_GasCanPourCount;
int g_RestoreGasCanPourTarget;
int g_RestoreFinaleStage;
int g_RestoreFinaleScavengeScore;
int g_RestoreFinaleScavengeScoreIndex;
bool g_RestoreFinaleProgressFound;
bool g_RestoreFinaleScavengeScoreFound;
bool g_RestoreFinaleProgressApplied;
bool g_RestoreGasCanEventReplay;
int g_RestoreOldCount;
int g_RestoreConnectedCount;
int g_RestoreOldClients[MAXPLAYERS + 1];
int g_RestoreOldTargetIndices[MAXPLAYERS + 1];
int g_RestoreConnectedClients[MAXPLAYERS + 1];
int g_RestorePositionUserIds[MAXPLAYERS + 1];
bool g_RestorePositionTargetSaved[MAXPLAYERS + 1];
float g_RestorePointOrigins[MAXPLAYERS + 1][3];
float g_RestorePointAngles[MAXPLAYERS + 1][3];
float g_RestorePointVelocities[MAXPLAYERS + 1][3];
float g_RestorePositionTargets[MAXPLAYERS + 1][3];
float g_RestorePositionTargetAngles[MAXPLAYERS + 1][3];
int g_RestoreReapplyToken;
int g_RestoreReapplyTokens[8];
int g_RestoreReapplyMatch[8];
int g_RestoreReapplySequence[8];
int g_RestorePinToken;
int g_RestorePinTokens[8];
int g_RestorePinMatch[8];
int g_RestorePinSequence[8];
int g_RestoreConditionToken;
int g_RestoreConditionTokens[128];
int g_RestoreConditionUserIds[128];
bool g_RestoreConditionTargetsIncapacitated[128];
bool g_RestoreConditionThirdStrike[128];
bool g_RestoreConditionGoingToDie[128];

ConVar g_CvarEnabled;
ConVar g_CvarDebug;
ConVar g_CvarSaveAI;
ConVar g_CvarPointSafeRoom;
ConVar g_CvarManualArchive;
ConVar g_CvarPlayerSaveVote;
ConVar g_CvarSpecialSaveEnabled;
ConVar g_CvarSpecialAdminOnly;
ConVar g_CvarSpecialPointLimit;
ConVar g_CvarStorage;
ConVar g_CvarMissionDurationState;
ConVar g_CvarMatchLimit;
ConVar g_CvarMinPlayers;
ConVar g_CvarPointAuto;
ConVar g_CvarSnapshotSeconds;
ConVar g_CvarSnapshotCooldownSeconds;
ConVar g_CvarLiveCacheSeconds;
ConVar g_CvarPointLimit;
ConVar g_CvarVoteMode;
ConVar g_CvarVoteMajority;
ConVar g_CvarZombieLimit;
ConVar g_CvarSpecialZombieLimit;
ConVar g_CvarVoteDuration;
ConVar g_CvarReconnectRestore;
ConVar g_CvarReconnectCrossChapter;
ConVar g_CvarGameMode;
ConVar g_CvarLandingDirection;
ConVar g_CvarTempHealthDecay;
ConVar g_CvarRescueVoteCooldown;
ConVar g_CvarArchiveStrategy;
ConVar g_CvarArchiveLimit;
ConVar g_CvarCombatStats;
ConVar g_CvarDamageStats;
ConVar g_CvarMedicalStats;
ConVar g_CvarMatchInfoTemplate;
ConVar g_CvarProtectionMode;
ConVar g_CvarProtectionSeconds;
ConVar g_CvarRestoreNativePause;
ConVar g_CvarSafeZoneTimeout;
ConVar g_CvarSafeZoneWidth;
ConVar g_CvarSafeZoneDepth;
ConVar g_CvarDisconnectPolicy;
ConVar g_CvarDisconnectDownedPolicy;
ConVar g_CvarWriteMode;
ConVar g_CvarBatchWriteSeconds;
ConVar g_CvarReconnectPosition;
ConVar g_CvarSaveSharedSupplies;
ConVar g_CvarRestoreSharedSupplies;
ConVar g_CvarSharedSupplyLimit;
ConVar g_CvarSaveWorldProgress;
ConVar g_CvarRestoreWorldProgress;
ConVar g_CvarRestoreSkipIntro;
ConVar g_CvarWorldProgressLimit;
