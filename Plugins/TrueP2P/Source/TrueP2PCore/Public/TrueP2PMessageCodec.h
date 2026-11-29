// 制御のメッセージを、種類の1バイトと中身のバイト列にする。受けたバイト列は、読んで検査してから渡す。
#pragma once

#include "CoreMinimal.h"
#include "Misc/TVariant.h"
#include "TrueP2PMessages.h"
#include "TrueP2PResult.h"

/** 届いたメッセージ1通。種類ごとの型のどれか。 */
using FTrueP2PMessage = TVariant<
	FTrueP2PHelloMessage, FTrueP2PWelcomeMessage, FTrueP2PRejectMessage, FTrueP2PJoinRequestMessage, FTrueP2PJoinGrantMessage,
	FTrueP2PMemberListMessage, FTrueP2PMemberListAckMessage, FTrueP2PJoinReadyMessage, FTrueP2PJoinCompleteMessage, FTrueP2PLeaveMessage,
	FTrueP2PVisibilityMessage, FTrueP2PTravelMessage, FTrueP2PTimeRequestMessage, FTrueP2PTimeReplyMessage, FTrueP2PHandoverMapMessage,
	FTrueP2PHandoverAckMessage, FTrueP2PIntegrityInquiryMessage, FTrueP2PIntegrityAnswerMessage, FTrueP2PKickMessage, FTrueP2PIntegrityValuesMessage,
	FTrueP2PLevelVisibilityMessage, FTrueP2PMeasureStartMessage, FTrueP2PMeasureStopMessage>;

namespace TrueP2P
{
	/** 送るメッセージをバイト列にする。中身が検査に通らないか、1000バイトを超えたら InvalidArgument。 */
	template<typename MessageType>
	TTrueP2PResult<TArray<uint8>> EncodeMessage(const MessageType& Message)
	{
		const FTrueP2PStatus Valid = Message.Validate();
		if (Valid.IsError())
		{
			return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, FTrueP2PPeerId(), Valid.GetError().Description);
		}
		FTrueP2PWireArchive Ar = FTrueP2PWireArchive::MakeWriter();
		uint8 TypeByte = static_cast<uint8>(MessageType::Type);
		Ar.SerializeUInt8(TypeByte);
		MessageType Copy = Message;
		Copy.Serialize(Ar);
		if (Ar.HasFailed() || Ar.GetBytes().Num() > MaxMessageBytes)
		{
			return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, FTrueP2PPeerId(),
				FString::Printf(TEXT("encode type=%d bytes=%d %s"), TypeByte, Ar.GetBytes().Num(), Ar.HasFailed() ? *Ar.GetFailure() : TEXT("")));
		}
		return TTrueP2PResult<TArray<uint8>>::Ok(Ar.GetBytes());
	}

	/** 受けたバイト列を読む。長さ、範囲、種類の検査に通らなければ BadMessage。どんなバイト列でも止まらない。 */
	TRUEP2PCORE_API TTrueP2PResult<FTrueP2PMessage> DecodeMessage(TConstArrayView<uint8> Bytes, FTrueP2PPeerId From);

	/** メッセージの種類の名前。ログに使う。 */
	TRUEP2PCORE_API const TCHAR* GetMessageTypeName(ETrueP2PMessageType Type);

	/** 一覧を、1000バイトに収まる部分に分ける。 */
	TRUEP2PCORE_API TArray<FTrueP2PMemberListMessage> SplitMemberList(const FTrueP2PMemberList& List);

	/** 値の照合の値を、1000バイトに収まる部分に分ける。値が無くても部分を1つ作る。 */
	TRUEP2PCORE_API TArray<FTrueP2PIntegrityValuesMessage> SplitIntegrityValues(const FTrueP2PIntegrityValueBatch& Batch);
}
