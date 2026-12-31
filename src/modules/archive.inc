// SQLite removes snapshot rows through their ON DELETE CASCADE constraints.
// Keep all trimming in the same transaction as the new checkpoint.
void AddFifoQueries(Transaction transaction, int matchId, const char[] capacity)
{
	char query[256];
	Format(query, sizeof(query), "DELETE FROM checkpoints WHERE match_id=%d AND special=0 AND seq IN (SELECT seq FROM checkpoints WHERE match_id=%d AND special=0 ORDER BY seq DESC LIMIT -1 OFFSET %s)", matchId, matchId, capacity);
	transaction.AddQuery(query);
}

// Select using the current row numbers, never the (possibly sparse) seq.
// Map each row to the nearest sample slot, then back to its ideal row.
// The rank products fit in SQLite int64 for the existing 32-bit seq.
// A single sample always keeps the newest point.
void AddSampleQueries(Transaction transaction, int matchId, const char[] capacity, const char[] keep)
{
	char query[1024];
	Format(query, sizeof(query), "WITH ranked AS (SELECT seq,ROW_NUMBER() OVER(ORDER BY seq)-1 AS i,COUNT(*) OVER()-1 AS last FROM checkpoints WHERE match_id=%d AND special=0 AND archive_tier<>3), bounds AS (SELECT %s AS cap,%s-1 AS steps) DELETE FROM checkpoints WHERE match_id=%d AND special=0 AND archive_tier<>3 AND seq IN (SELECT seq FROM ranked,bounds WHERE last+1>=cap AND i<>CASE WHEN steps=0 THEN last ELSE (((i*steps+last/2)/last)*last+steps/2)/steps END)", matchId, capacity, keep, matchId);
	transaction.AddQuery(query);
}

// Tier 0 holds the uncompressed tail. Mark the non-representatives as
// tier 2 inside this transaction and discard them before it commits.
void AddLayeredQueries(Transaction transaction, int matchId, const char[] capacity, const char[] groupSize)
{
	char query[1024];
	Format(query, sizeof(query), "UPDATE checkpoints SET archive_tier=1 WHERE match_id=%d AND special=0 AND archive_tier=0 AND ((flags & %d)<>0 OR ((flags & %d)<>0 AND %d=1))", matchId, SNAPSHOT_FLAG_SAFE_ROOM, SNAPSHOT_FLAG_ADMIN, g_CvarManualArchive.BoolValue ? 1 : 0);
	transaction.AddQuery(query);
	Format(query, sizeof(query), "WITH ranked AS (SELECT seq,ROW_NUMBER() OVER(ORDER BY seq) AS i,COUNT(*) OVER() AS n FROM checkpoints WHERE match_id=%d AND special=0 AND archive_tier=0), groupsize AS (SELECT %s AS k) UPDATE checkpoints SET archive_tier=(SELECT CASE WHEN (i-1)%%k=0 THEN 1 ELSE 2 END FROM ranked,groupsize WHERE ranked.seq=checkpoints.seq) WHERE match_id=%d AND special=0 AND seq IN (SELECT seq FROM ranked,groupsize WHERE i<=n-n%%k)", matchId, groupSize, matchId);
	transaction.AddQuery(query);
	Format(query, sizeof(query), "DELETE FROM checkpoints WHERE match_id=%d AND special=0 AND archive_tier=2", matchId);
	transaction.AddQuery(query);
	Format(query, sizeof(query), "DELETE FROM checkpoints WHERE match_id=%d AND special=0 AND seq IN (SELECT seq FROM checkpoints WHERE match_id=%d AND special=0 AND archive_tier=1 ORDER BY seq DESC LIMIT -1 OFFSET MAX(1,%s-%s))", matchId, matchId, capacity, groupSize);
	transaction.AddQuery(query);
}

void AddArchiveQueries(Transaction transaction, int matchId, bool special)
{
	char capacity[16], groupSize[16];
	GetArchiveBounds(capacity, sizeof(capacity), groupSize, sizeof(groupSize));
	char query[256], specialLimit[16];
	if (!special)
	{
		switch (g_CvarArchiveStrategy.IntValue)
		{
			case 1: AddSampleQueries(transaction, matchId, capacity, groupSize);
			case 2: AddFifoQueries(transaction, matchId, capacity);
			default: AddLayeredQueries(transaction, matchId, capacity, groupSize);
		}
		Format(query, sizeof(query), "DELETE FROM checkpoints WHERE match_id=%d AND special=0 AND seq IN (SELECT seq FROM checkpoints WHERE match_id=%d AND special=0 ORDER BY seq ASC LIMIT -1 OFFSET %s)", matchId, matchId, capacity);
		transaction.AddQuery(query);
	}
	ReadCapacity(g_CvarSpecialPointLimit, specialLimit, sizeof(specialLimit));
	Format(query, sizeof(query), "DELETE FROM checkpoints WHERE match_id=%d AND special=1 AND seq IN (SELECT seq FROM checkpoints WHERE match_id=%d AND special=1 ORDER BY seq ASC LIMIT -1 OFFSET %s)", matchId, matchId, specialLimit);
	transaction.AddQuery(query);
}
