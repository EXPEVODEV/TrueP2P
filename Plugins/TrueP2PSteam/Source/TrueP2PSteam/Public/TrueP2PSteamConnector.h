// Steamのコネクター。参加先のアドレスの形は「steam.<SteamID64>:<仮想ポート>」。
// 相手のピアの場所はIPアドレスでなくSteamIDで表す。Steam Datagram RelayがNATを越える。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PConnector.h"
#include "TrueP2PSteamConnector.generated.h"

UCLASS(BlueprintType, Blueprintable, meta = (DisplayName = "TrueP2P Steam Connector"))
class TRUEP2PSTEAM_API UTrueP2PSteamConnector : public UObject, public ITrueP2PConnector
{
	GENERATED_BODY()

public:
	virtual int32 GetInterfaceVersion_Implementation() const override { return CurrentInterfaceVersion; }
	virtual TSubclassOf<UNetDriver> GetNetDriverClass_Implementation() const override;
	virtual FString GetLocalAddress_Implementation(int32 ListenPort) const override;
	virtual FString MakeURL_Implementation(const FString& Address) const override;
	virtual bool UsesNamedSockets_Implementation() const override { return false; }

	/** 最後に答えた自分の参加先のアドレスと、その仮想ポート。まだリッスンしていなければ空と -1。ロビーに載せる値。 */
	const FString& GetLastLocalAddress() const { return LastLocalAddress; }
	int32 GetLastListenPort() const { return LastListenPort; }

	/** 参加先のアドレスの文字列を作る。 */
	static FString MakeAddress(uint64 SteamId64, int32 VirtualPort);

	/** 参加先のアドレスの文字列から、SteamIDと仮想ポートを取り出す。形が合わなければfalse。 */
	static bool ParseAddress(const FString& Address, uint64& OutSteamId64, int32& OutVirtualPort);

private:
	/** 値を返すのはconstの関数なので、覚える値はmutableにする。 */
	mutable FString LastLocalAddress;
	mutable int32 LastListenPort = INDEX_NONE;
};
