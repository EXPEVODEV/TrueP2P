// 違反の照会、答え、キックの知らせの中身と、違反の検知の部品が返す「やること」。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PError.h"
#include "TrueP2PPeerId.h"

/** 違反の検知の設定。 */
struct FTrueP2PIntegrityConfig
{
	int32 Threshold = 5;
	double GraceSeconds = 60.0;
	double AnswerSeconds = 2.0;
	double InquiryIntervalSeconds = 30.0;
};

/** 照会。始めたピアが、疑われたピアを含む全ピアへ送る。始めたピアと番号の組で1つに決まる。 */
struct FTrueP2PIntegrityInquiry
{
	FTrueP2PPeerId Initiator;
	uint32 Number = 0;
	FTrueP2PPeerId Suspect;
	FName Kind;
};

/** 答え。答えたピアが、疑われたピアを含む全ピアへ送る。照会より先に届いてもよいように、疑われたピアと種類も持つ。 */
struct FTrueP2PIntegrityAnswer
{
	FTrueP2PPeerId Initiator;
	uint32 Number = 0;
	FTrueP2PPeerId Suspect;
	FName Kind;
	FTrueP2PPeerId Answerer;
	bool bReached = false;
};

/** キックの知らせ。違反と決めたピアが、疑われたピアへ送る。bEndMatch は2ピアのときにセッションを終える知らせ。 */
struct FTrueP2PIntegrityKick
{
	FTrueP2PPeerId Suspect;
	FName Kind;
	bool bEndMatch = false;
};

/** 自分が始めた照会が支持されなかった。OnIntegrityInquiryRejected に渡す。 */
struct FTrueP2PIntegrityRejection
{
	FTrueP2PPeerId Suspect;
	FName Kind;
};

/** 自分へのキックの知らせを数えた結果。 */
enum class ETrueP2PIntegrityKickResult : uint8
{
	/** まだ過半数の知らせが届いていない。 */
	Pending,
	/** 違反と決まり、自分が外れる。 */
	Kicked,
	/** 2ピアのときで、セッションが終わる。 */
	EndMatch,
};

/** 違反の検知の部品が返す、送るものと決まったこと。 */
struct FTrueP2PIntegrityOutput
{
	TArray<FTrueP2PIntegrityInquiry> Inquiries;
	TArray<FTrueP2PIntegrityAnswer> Answers;
	/** 違反と決まった。疑われたピアへ知らせを送り、接続を切る。bEndMatch なら自分もセッションを終える。 */
	TArray<FTrueP2PIntegrityKick> Kicks;
	TArray<FTrueP2PIntegrityRejection> Rejections;
	/** 相手のピアから来た値が検査に通らなかった。 */
	TArray<FTrueP2PError> Errors;

	void Append(FTrueP2PIntegrityOutput&& Other)
	{
		Inquiries.Append(MoveTemp(Other.Inquiries));
		Answers.Append(MoveTemp(Other.Answers));
		Kicks.Append(MoveTemp(Other.Kicks));
		Rejections.Append(MoveTemp(Other.Rejections));
		Errors.Append(MoveTemp(Other.Errors));
	}

	bool IsEmpty() const { return Inquiries.Num() == 0 && Answers.Num() == 0 && Kicks.Num() == 0 && Rejections.Num() == 0 && Errors.Num() == 0; }
};
