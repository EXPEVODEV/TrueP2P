// 値の照合。オーナーが自分で書ける値を守るためのインターフェース。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PPeerId.h"
#include "TrueP2PStatus.h"

/** 名前と値の組。 */
struct FTrueP2PIntegrityValueEntry
{
	FName Name;
	int64 Value = 0;

	bool operator==(const FTrueP2PIntegrityValueEntry& Other) const { return Name == Other.Name && Value == Other.Value; }
};

/** 1つの時刻の区切りで、1ピアが出した値の全部。区切りの番号は、全ピアでそろえた時刻を間隔で割った整数。 */
struct FTrueP2PIntegrityValueBatch
{
	int64 Bucket = 0;
	TArray<FTrueP2PIntegrityValueEntry> Entries;
};

/** 照合の結果。違えば ReportViolation、合えば ReportValid に渡す。種類は値の名前。 */
struct FTrueP2PIntegrityValueVerdict
{
	FTrueP2PPeerId PeerId;
	FName Name;
	bool bViolation = false;
};

/**
 * 決まった間隔ごとに、自分が出した値を全ピアへ送り、同じ名前、同じ区切りの値を比べる。
 * 3ピア以上が出していて、多数の値と違う値を出したピアが少数なら、多数の側のピアが少数のピアの違反を1回数える。
 * 出来事が届く途中では値が一時的にずれる。連続の回数のしきい値が、これを吸収する。
 */
class TRUEP2PCORE_API FTrueP2PIntegrityValues
{
public:
	/** 比べるのに要る、値を出したピアの最小の数。 */
	static constexpr int32 MinSubmitters = 3;
	/** この数の区切りを過ぎても全ピアの分がそろわなければ、届いた分だけで比べる。 */
	static constexpr int64 WaitBuckets = 2;
	/** 1回に送る値の数の上限。1メッセージを1000バイトに収めるため。 */
	static constexpr int32 MaxEntriesPerBatch = 32;
	/** 名前の長さの上限。 */
	static constexpr int32 MaxNameLength = 64;

	void Initialize(FTrueP2PPeerId InLocalPeerId, double InIntervalSeconds);

	/** 値を出す。同じ区切りで同じ名前を何度出しても、最後の値を使う。区切りあたりの数が上限を超えたら InvalidArgument。 */
	FTrueP2PStatus Submit(FName Name, int64 Value);

	/** 時刻を進める。区切りが変わったら、終わった区切りの自分の値を返す。全ピアへ送る。値が無くても送る。 */
	TOptional<FTrueP2PIntegrityValueBatch> Advance(double SharedSeconds);

	/** 他のピアの値を受けた。検査に通らなければ BadMessage。 */
	FTrueP2PStatus ReceiveBatch(FTrueP2PPeerId From, const FTrueP2PIntegrityValueBatch& Batch);

	/** 比べられる区切りを比べて、結果を返す。比べた区切りは捨てる。Participants は自分を含む今のピア。 */
	TArray<FTrueP2PIntegrityValueVerdict> Compare(TConstArrayView<FTrueP2PPeerId> Participants);

	/** そのピアの分を捨てる。離脱したピアの値で比べないため。 */
	void RemovePeer(FTrueP2PPeerId PeerId);

private:
	using FTrueP2PBucketValues = TMap<FTrueP2PPeerId, TMap<FName, int64>>;

	TArray<FTrueP2PIntegrityValueVerdict> CompareBucket(const FTrueP2PBucketValues& Values) const;
	TArray<FTrueP2PIntegrityValueVerdict> CompareName(FName Name, const FTrueP2PBucketValues& Values) const;

	FTrueP2PPeerId LocalPeerId;
	double IntervalSeconds = 5.0;
	int64 CurrentBucket = INDEX_NONE;
	TMap<FName, int64> Current;
	TMap<int64, FTrueP2PBucketValues> Received;
};
