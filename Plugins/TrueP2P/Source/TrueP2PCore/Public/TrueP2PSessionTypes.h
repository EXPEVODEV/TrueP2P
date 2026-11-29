// セッションの段階、モード、終わった理由、離脱した理由。Blueprintにも出す値の型。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PSessionTypes.generated.h"

/** プラグインのモード。 */
UENUM(BlueprintType)
enum class ETrueP2PNetMode : uint8
{
	Off,
	ClientToClient UMETA(DisplayName = "Client to Client"),
};

/** セッションの段階。 */
UENUM(BlueprintType)
enum class ETrueP2PSessionState : uint8
{
	Idle,
	Starting,
	Joining,
	Connecting,
	Ready,
	Traveling,
};

/** 自分がセッションから外れた理由。 */
UENUM(BlueprintType)
enum class ETrueP2PSessionEndReason : uint8
{
	Left,
	Isolated,
	Kicked,
	IntegrityFailure,
	JoinFailed,
	ConnectionLost,
};

/** 他のピアが離脱した理由。 */
UENUM(BlueprintType)
enum class ETrueP2PPeerLeftReason : uint8
{
	Left,
	Timeout,
	Isolated,
	Kicked,
};

namespace TrueP2P
{
	/** ログに出す段階の名前。 */
	TRUEP2PCORE_API const TCHAR* GetSessionStateName(ETrueP2PSessionState State);
}
