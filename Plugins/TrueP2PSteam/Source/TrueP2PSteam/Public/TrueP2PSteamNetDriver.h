// Steamのコネクター用のNetDriver。SteamSocketsのNetDriverを継承し、相手のピアをSteamIDで表す。
// Steam Datagram RelayがNATを越える。オーバーライドの中身はFTrueP2PNetDriverHooksにある。
#pragma once

#include "CoreMinimal.h"
#include "SteamSocketsNetDriver.h"
#include "TrueP2PSteamNetDriver.generated.h"

/**
 * SteamSocketsのNetDriverは、接続をUSteamSocketsNetConnectionそのものとして作り、接続のクラスを差し替えられない。
 * NetConnectionClassを外側のオブジェクトとして渡しているため。SteamSocketsNetDriver.cppのInitConnectとOnConnectionCreated。
 * そのため次の2つは接続の派生クラスに頼らず、次の形で行う。
 * - Actorへの参照のPackageMap。標準のPackageMapで作られた接続を、受信の前にUTrueP2PPackageMapへ取り替える。クラスのデフォルト値の差し替えは、コンストラクターの値が勝つので効かない。
 * - 受信中の接続。TickDispatchの間、このNetDriverの接続を受信中の接続として覚える。接続が1本のNetDriverでだけ正しい。
 */
UCLASS(transient, config = Engine)
class TRUEP2PSTEAM_API UTrueP2PSteamNetDriver : public USteamSocketsNetDriver
{
	GENERATED_BODY()

public:
	UTrueP2PSteamNetDriver();

	virtual bool InitConnect(FNetworkNotify* InNotify, const FURL& ConnectURL, FString& Error) override;
	virtual bool InitListen(FNetworkNotify* InNotify, FURL& LocalURL, bool bReuseAddressAndPort, FString& Error) override;
	virtual void TickDispatch(float DeltaTime) override;
	virtual void TickFlush(float DeltaSeconds) override;
	/** 接続の無い送り先への送信。最初のハンドシェイクの返事を、返す相手のピアの接続へ直に出す。標準は宛先の表を引くので、同じ相手のピアへの別の接続と取り違える。 */
	virtual void LowLevelSend(TSharedPtr<const FInternetAddr> Address, void* Data, int32 CountBits, FOutPacketTraits& Traits) override;
	virtual void NotifyActorChannelOpen(UActorChannel* Channel, AActor* Actor) override;
	virtual void ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject = nullptr) override;
	virtual bool ShouldCallRemoteFunction(UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags) const override;
	virtual bool ShouldClientDestroyActor(AActor* Actor, EChannelCloseReason CloseReason) const override;

private:
	/** SteamSocketsの削除待ちのソケットを、今この場で消す。 */
	static void FlushPendingSocketRemovals();

	/** 持っている接続のPackageMapを、プラグインのものへ取り替える。取り替え済みの接続は触らない。 */
	void EnsurePackageMaps();

	/** 接続の状態の変わり目と、受けた相手のピアを診断の行に出す。 */
	void ReportConnectionChanges();

	/** 接続を始めた時刻。接続までにかかった時間を出すため。 */
	double ConnectStartSeconds = 0.0;
	EConnectionState LastServerState = USOCK_Invalid;
	/** 受けた相手のピア。消えたことを出すため、接続ごとに相手のピアの表記を覚える。 */
	struct FKnownClient
	{
		FString Remote;
		double AcceptedSeconds = 0.0;
		EConnectionState LastState = USOCK_Invalid;
		int32 InPackets = 0;
		int32 OutPackets = 0;
		double LastReceiveSeconds = 0.0;
	};
	TMap<TWeakObjectPtr<UNetConnection>, FKnownClient> KnownClients;
	int32 HandshakeRouteLogs = 0;
	int32 ListenVirtualPort = INDEX_NONE;
};
