// コネクターのインターフェース。BlueprintでもC++でも実装できる。
#pragma once

#include "CoreMinimal.h"
#include "Engine/NetDriver.h"
#include "UObject/Interface.h"
#include "TrueP2PConnector.generated.h"

UINTERFACE(BlueprintType, Blueprintable, meta = (DisplayName = "TrueP2P Connector"))
class TRUEP2P_API UTrueP2PConnector : public UInterface
{
	GENERATED_BODY()
};

/**
 * 接続先の文字列は、プラグインにとって中身の分からないトークン。そのまま他のピアへ渡し、そのままコネクターへ返す。長さは256文字まで。
 * 任意の関数は、実装しなければ何もしないデフォルトの動きになる。
 */
class TRUEP2P_API ITrueP2PConnector
{
	GENERATED_BODY()

public:
	/** 今のインターフェースのバージョン。 */
	static constexpr int32 CurrentInterfaceVersion = 1;

	/** インターフェースのバージョン。今は1。必須。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Version of the connector interface. Currently 1."))
	int32 GetInterfaceVersion() const;

	/** 接続に使うNetDriverのクラス。プラグインのオーバーライドを持つ派生クラスを返す。必須。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Net driver class used for connections. Must be a TrueP2P driver."))
	TSubclassOf<UNetDriver> GetNetDriverClass() const;

	/** 他のピアが自分へ接続するための接続先の文字列。必須。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Address other peers use to connect to this peer."))
	FString GetLocalAddress(int32 ListenPort) const;

	/** 接続先の文字列から、接続に使うURLの文字列を作る。必須。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Builds a connection URL from an address."))
	FString MakeURL(const FString& Address) const;

	/** ピアごとに名前を分ける必要があるか。EOSだけ真。必須。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "True when each seat needs its own net driver definition name."))
	bool UsesNamedSockets() const;

	/** 参加済みのセッションから、参加先のアドレスを取り出す。任意。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Gets the entrance address from a joined online session. Optional."))
	FString AddressFromSession(FName SessionName) const;

	/** 代表ピアが替わった。任意。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Called when the representative changes. Optional."))
	void OnRepresentativeChanged(const FString& Address);

	/** 違反が確定した。任意。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Called when a violation is confirmed. Optional."))
	void OnViolationConfirmed(const FString& Address, FName Kind);

	// デフォルトの動き。宣言しておくと、UHTが空の本体を作らない。TrueP2PConnector.cpp。
	virtual int32 GetInterfaceVersion_Implementation() const;
	virtual TSubclassOf<UNetDriver> GetNetDriverClass_Implementation() const;
	virtual FString GetLocalAddress_Implementation(int32 ListenPort) const;
	virtual FString MakeURL_Implementation(const FString& Address) const;
	virtual bool UsesNamedSockets_Implementation() const;
	virtual FString AddressFromSession_Implementation(FName SessionName) const;
	virtual void OnRepresentativeChanged_Implementation(const FString& Address);
	virtual void OnViolationConfirmed_Implementation(const FString& Address, FName Kind);
};
