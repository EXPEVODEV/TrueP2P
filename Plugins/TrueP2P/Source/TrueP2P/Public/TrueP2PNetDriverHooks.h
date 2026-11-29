// NetDriverのオーバーライドの共通の中身。トランスポートごとのNetDriverの派生クラスは、これを呼ぶだけにする。
#pragma once

#include "CoreMinimal.h"
#include "Engine/NetDriver.h"

class AActor;
class UActorChannel;
class UFunction;
class UNetConnection;
struct FFrame;
struct FOutParmRec;
struct FReplicationFlags;

/**
 * Steamなど、他のトランスポートのNetDriverを足す場合は、4つのオーバーライドからここを呼ぶ。
 * Run on Serverをオーナーへ送る部分は、NetDriverのprotectedの関数を呼ぶので、派生クラスから関数を渡してもらう。
 * 派生クラスは、InitBaseでbTickingThrottleEnabledを偽にする。protectedのため、ここからは変えられない。
 */
class TRUEP2P_API FTrueP2PNetDriverHooks
{
public:
	/** 送る側。オーナーでないピアのRun on Serverなら、所有する接続を探さずに相手のピアへの接続で送る。送ったら真。 */
	static bool ShouldSendToServerConnection(const UNetDriver* Driver, const AActor* Actor, const UFunction* Function);

	/** 受ける側。プラグインの複製に乗るActorのRun on Serverは、所有の検査で断らない。 */
	static TOptional<bool> ShouldCallRemoteFunction(const UNetDriver* Driver, UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags);

	/** 届いたレプリカを、届いた接続のNetDriverへ結び付ける。 */
	static void NotifyActorChannelOpen(UNetDriver* Driver, UActorChannel* Channel, AActor* Actor);

	/** オーナーが閉じたのでなく、接続が閉じただけなら、Ledgerにあるレプリカを残す。破棄を止めたら偽を返す。 */
	static TOptional<bool> ShouldClientDestroyActor(const UNetDriver* Driver, AActor* Actor, EChannelCloseReason CloseReason);

	/** 受けたパケットを処理している間だけ、その接続を覚える。GetRpcSenderに使う。 */
	static void BeginReceive(UNetConnection* Connection);
	static void EndReceive(UNetConnection* Previous);
	static UNetConnection* GetReceivingConnection();

	/** プラグインのNetDriverの処理にかかった時間を足す。1フレームあたりの負荷を見るため。ゲームスレッドだけで使う。 */
	static void AddCost(double Seconds);

	/** 足した時間を取り出して0に戻す。 */
	static double TakeCost();
};
