// 失敗の種類と、失敗1件を表す値。
// 種類の名前と番号が公開している失敗の一覧と一致することは、TrueP2P.Core.Error のテストで確かめる。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PPeerId.h"
#include "TrueP2PError.generated.h"

/** 失敗の種類。 */
// Pythonでは構造体と同じ名前になるので、列挙の側に別の名前を付ける。
UENUM(BlueprintType, meta = (ScriptName = "TrueP2PErrorCode"))
enum class ETrueP2PError : uint8
{
	WrongState,
	NotRepresentative,
	InvalidArgument,
	ListenFailed,
	ConnectFailed,
	VersionMismatch,
	ModeMismatch,
	SessionFull,
	Banned,
	MeshIncomplete,
	PeerTimeout,
	BadMessage,
	HandoverFailed,
	TravelFailed,
	ConnectorError,
	SettingOutOfRange,
	Count UMETA(Hidden)
};

/**
 * 失敗1件。番号と名前は Code から決まる。説明の文と、関係するピアのIDを持つ。
 * すべての失敗は、呼び出し元へ返すか、OnError と TRUEP2P_ERROR のログへ出す。
 */
USTRUCT(BlueprintType)
struct TRUEP2PCORE_API FTrueP2PError
{
	GENERATED_BODY()

	/** 失敗の種類。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Kind of failure. See the error table of the plugin reference."))
	ETrueP2PError Code = ETrueP2PError::WrongState;

	/** 関係するピア。無ければ無効なID。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Peer related to the failure, or an invalid id."))
	FTrueP2PPeerId PeerId;

	/** 説明の文。種類ごとの決まった文に、場面の詳細を足したもの。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Description of the failure."))
	FString Description;

	static FTrueP2PError Make(ETrueP2PError InCode, FTrueP2PPeerId InPeerId = FTrueP2PPeerId(), const FString& Detail = FString());

	/** 失敗の一覧での名前。 */
	FString GetName() const;

	/** 失敗の一覧での番号。0から順に振る。 */
	int32 GetNumber() const { return static_cast<int32>(Code); }
};

namespace TrueP2P
{
	/** 種類の名前。範囲の外なら空の文字列。 */
	TRUEP2PCORE_API FString GetErrorName(ETrueP2PError Code);

	/** 種類ごとの決まった説明の文。 */
	TRUEP2PCORE_API FString GetErrorSummary(ETrueP2PError Code);

	/** 相手のピアや回線のせいで何かを捨てたが、セッションは続く種類か。ログの重さを決めるのに使う。 */
	TRUEP2PCORE_API bool IsErrorRecoverable(ETrueP2PError Code);
}
