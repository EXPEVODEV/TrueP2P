// レイテンシ計測のプローブ。計測の間だけ、各ピアが1つずつスポーンする。オーナーはスポーンしたピア。
// 使うのは標準のRun on ServerとMulticastとReplicatedの変数だけ。ゲームのイベントと同じ経路を通る。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TrueP2PLatencyProbe.generated.h"

class FTrueP2PMeasurement;

UCLASS(notplaceable)
class TRUEP2P_API ATrueP2PLatencyProbe : public AActor
{
	GENERATED_BODY()

public:
	ATrueP2PLatencyProbe(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** M1を1回始める。自分のプローブの上で呼ぶ。 */
	void StartPing(int32 Sequence, int32 TargetPeer);

	/** M2を1回始める。自分のプローブの上で呼ぶ。 */
	void StartBump(int32 Sequence);

	/** スポーンしたピアのID。オーナーが書く。 */
	UPROPERTY(Replicated)
	int32 OwnerPeer = -1;

	/** 標準のListen Serverで、計測の番号と長さを複製する。クライアントは自分のプローブが届いたら計測を始める。 */
	UPROPERTY(Replicated)
	int32 RunId = 0;

	UPROPERTY(Replicated)
	float DurationSeconds = 0.0f;

	/** 標準のListen Serverで、ホストのプローブか。 */
	UPROPERTY(Replicated)
	bool bHostProbe = false;

	/** M2でオーナーが書き換える値。 */
	UPROPERTY(ReplicatedUsing = OnRep_Counter)
	int32 Counter = 0;

	UFUNCTION()
	void OnRep_Counter();

	/** オーナーのピアで動き、全ピアへ複製する。bReturnは送り返し。HoldMsは受けてから送り返すまでの時間。 */
	UFUNCTION(Server, Reliable)
	void ServerPing(int32 Sequence, int32 FromPeer, int32 TargetPeer, bool bReturn, float HoldMs);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPing(int32 Sequence, int32 FromPeer, int32 TargetPeer, bool bReturn, float HoldMs);

	/** オーナーのピアで動き、Counterを書き換える。 */
	UFUNCTION(Server, Reliable)
	void ServerBump(int32 Sequence);

private:
	FTrueP2PMeasurement* FindMeasurement() const;
	void ReportCounter();
};
