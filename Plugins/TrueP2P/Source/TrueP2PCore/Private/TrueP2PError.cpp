#include "TrueP2PError.h"

namespace TrueP2P
{
	namespace ErrorTable
	{
		struct FTrueP2PErrorRow
		{
			const TCHAR* Name;
			const TCHAR* Summary;
			bool bRecoverable;
		};

		// 失敗の種類の宣言と同じ並び。説明の文は、各種類が起きる場面を英語にしたもの。
		static const FTrueP2PErrorRow Rows[] = {
			{ TEXT("WrongState"), TEXT("The entry point was called in a state where it cannot be called."), false },
			{ TEXT("NotRepresentative"), TEXT("Only the representative can call this entry point."), false },
			{ TEXT("InvalidArgument"), TEXT("An argument does not follow the rules."), false },
			{ TEXT("ListenFailed"), TEXT("Could not open the listening socket."), false },
			{ TEXT("ConnectFailed"), TEXT("Could not connect to the entrance address."), false },
			{ TEXT("VersionMismatch"), TEXT("The protocol version does not match."), false },
			{ TEXT("ModeMismatch"), TEXT("The net mode does not match."), false },
			{ TEXT("SessionFull"), TEXT("The session already has the maximum number of peers."), false },
			{ TEXT("Banned"), TEXT("This peer was kicked from the session and cannot come back."), false },
			{ TEXT("MeshIncomplete"), TEXT("Could not connect to every peer in time."), false },
			{ TEXT("PeerTimeout"), TEXT("Nothing was received from the peer for too long."), true },
			{ TEXT("BadMessage"), TEXT("A message from the peer did not pass validation and was dropped."), true },
			{ TEXT("HandoverFailed"), TEXT("The peer did not answer the handover of ownership."), true },
			{ TEXT("TravelFailed"), TEXT("Could not open the map."), false },
			{ TEXT("ConnectorError"), TEXT("The connector returned a failure."), false },
			{ TEXT("SettingOutOfRange"), TEXT("A setting is out of range. The default value is used."), true },
		};
		static_assert(UE_ARRAY_COUNT(Rows) == static_cast<SIZE_T>(ETrueP2PError::Count), "The error table must cover every error.");

		static const FTrueP2PErrorRow* FindRow(ETrueP2PError Code)
		{
			const int32 Index = static_cast<int32>(Code);
			return Index >= 0 && Index < static_cast<int32>(UE_ARRAY_COUNT(Rows)) ? &Rows[Index] : nullptr;
		}
	}

	FString GetErrorName(ETrueP2PError Code)
	{
		const ErrorTable::FTrueP2PErrorRow* Row = ErrorTable::FindRow(Code);
		return Row ? FString(Row->Name) : FString();
	}

	FString GetErrorSummary(ETrueP2PError Code)
	{
		const ErrorTable::FTrueP2PErrorRow* Row = ErrorTable::FindRow(Code);
		return Row ? FString(Row->Summary) : FString();
	}

	bool IsErrorRecoverable(ETrueP2PError Code)
	{
		const ErrorTable::FTrueP2PErrorRow* Row = ErrorTable::FindRow(Code);
		return Row && Row->bRecoverable;
	}
}

FTrueP2PError FTrueP2PError::Make(ETrueP2PError InCode, FTrueP2PPeerId InPeerId, const FString& Detail)
{
	FTrueP2PError Error;
	Error.Code = InCode;
	Error.PeerId = InPeerId;
	Error.Description = Detail.IsEmpty() ? TrueP2P::GetErrorSummary(InCode) : FString::Printf(TEXT("%s %s"), *TrueP2P::GetErrorSummary(InCode), *Detail);
	return Error;
}

FString FTrueP2PError::GetName() const
{
	return TrueP2P::GetErrorName(Code);
}
