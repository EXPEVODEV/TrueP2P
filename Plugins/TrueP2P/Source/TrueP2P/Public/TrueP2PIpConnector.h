// IPのコネクター。LANと、同じPCでの自動テストに使う。NAT越えはしない。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PConnector.h"
#include "TrueP2PIpConnector.generated.h"

/** 接続先の形は「IPアドレス:ポート」。 */
UCLASS(BlueprintType, Blueprintable, meta = (DisplayName = "TrueP2P IP Connector"))
class TRUEP2P_API UTrueP2PIpConnector : public UObject, public ITrueP2PConnector
{
	GENERATED_BODY()

public:
	virtual int32 GetInterfaceVersion_Implementation() const override { return CurrentInterfaceVersion; }
	virtual TSubclassOf<UNetDriver> GetNetDriverClass_Implementation() const override;
	virtual FString GetLocalAddress_Implementation(int32 ListenPort) const override;
	virtual FString MakeURL_Implementation(const FString& Address) const override { return Address; }
	virtual bool UsesNamedSockets_Implementation() const override { return false; }

	/**
	 * 相手のピアが通知した接続先を、こちらで見た送り元のIPアドレスで直す。ポートは通知されたものを使う。
	 * 自分のIPアドレスは、自分では分からないことがあるため。
	 */
	static FString ResolveAddress(const FString& Advertised, const FString& ObservedRemoteHost);

	/** 「IPアドレス:ポート」からポートを取り出す。形が合わなければ -1。 */
	static int32 ParsePort(const FString& Address);
};
