// 公開API。GameInstanceのサブシステム。
// TrueP2PCoreのFTrueP2PProtocolを動かし、プロトコルが要求する接続と送信をBeaconで行い、プロトコルのイベントを使う側のイベントとログに変える。
// Actorの結び付け、レプリカのLedger、オーナーの引き継ぎ、関連性のビュー位置、マップ移動もここで行う。
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TrueP2PConnector.h"
#include "TrueP2PError.h"
#include "TrueP2PLedger.h"
#include "TrueP2PMeasurement.h"
#include "TrueP2PPeerId.h"
#include "TrueP2PProtocol.h"
#include "TrueP2PSessionTypes.h"
#include "TrueP2PSubsystem.generated.h"

class AGameModeBase;
class AController;
class AOnlineBeaconHostObject;
class APawn;
class APlayerController;
class ATrueP2PLatencyProbe;
class ATrueP2PPeerBeaconClient;
class ATrueP2PPeerBeaconHost;
class ATrueP2PPeerBeaconHostObject;
class UActorChannel;
class ULevel;
class UNetConnection;
class UNetDriver;
struct FActorsInitializedParams;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTrueP2POnSessionReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTrueP2POnPeerJoined, FTrueP2PPeerId, PeerId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTrueP2POnPeerLeft, FTrueP2PPeerId, PeerId, ETrueP2PPeerLeftReason, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTrueP2POnPeerKicked, FTrueP2PPeerId, PeerId, FName, Kind);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTrueP2POnRepresentativeChanged, FTrueP2PPeerId, PreviousPeerId, FTrueP2PPeerId, NewPeerId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTrueP2POnIntegrityInquiryRejected, FTrueP2PPeerId, PeerId, FName, Kind);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTrueP2POnSessionEnded, ETrueP2PSessionEndReason, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTrueP2POnError, const FTrueP2PError&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTrueP2POnMeasurementFinished, const TArray<FTrueP2PMeasurementResult>&, Summary);

UCLASS()
class TRUEP2P_API UTrueP2PSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** プラグインの複製を切るActorのタグ。 */
	static const FName OffTag;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// 公開関数。戻り値は受け付けたか。結果はイベントで届く。

	/** 最初のピアとして始める。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Starts a session as the first peer."))
	bool StartSession(ETrueP2PNetMode Mode, TScriptInterface<ITrueP2PConnector> Connector);

	/** 参加先のアドレスへ参加する。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Joins a session through the entrance address."))
	bool JoinSession(ETrueP2PNetMode Mode, TScriptInterface<ITrueP2PConnector> Connector, const FString& Address);

	/** 離脱する。他のピアのセッションは続く。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Leaves the session. The match continues for the others."))
	bool LeaveSession();

	/** 全ピアで同じマップへ移る。呼べるのは代表ピアだけ。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Moves everyone to the same map. Representative only."))
	bool TravelToMap(const FString& Map, const FString& Options);

	/** そのピアから受けた値が、あり得なかった。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Reports that a value received from the peer was impossible."))
	bool ReportViolation(FTrueP2PPeerId PeerId, FName Kind);

	/** そのピアから受けた値が、あり得た。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Reports that a value received from the peer was possible."))
	bool ReportValid(FTrueP2PPeerId PeerId, FName Kind);

	/** 全ピアで一致するはずの値を出す。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Submits a value that every peer should compute the same way."))
	bool SubmitIntegrityValue(FName Name, int64 Value);

	/** 計測を始める。全ピアで始まる。呼べるのは代表ピアだけ。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Starts a latency measurement on every peer. Representative only."))
	bool StartMeasurement(float DurationSeconds);

	/** 計測を途中で止める。 */
	UFUNCTION(BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Stops the running latency measurement. Representative only."))
	bool StopMeasurement();

	// 問い合わせ。

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Current net mode. Off when not in a session."))
	ETrueP2PNetMode GetNetMode() const;

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Current session state. Idle when not in a session."))
	ETrueP2PSessionState GetSessionState() const { return Protocol.GetState(); }

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "True when this peer is the representative."))
	bool IsRepresentative() const;

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Peer id of this peer. Invalid when not in a session."))
	FTrueP2PPeerId GetLocalPeerId() const { return Protocol.GetLocalPeerId(); }

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Peer id of the representative."))
	FTrueP2PPeerId GetRepresentativePeerId() const { return Protocol.GetRepresentative(); }

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Peers in join order."))
	TArray<FTrueP2PPeerId> GetPeers() const { return Protocol.GetJoinedPeers(); }

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Peer that owns the actor. Invalid when unknown."))
	FTrueP2PPeerId GetPeerIdOf(const AActor* Actor) const;

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Peer that called the running Run on Server event. Invalid outside of one."))
	FTrueP2PPeerId GetRpcSender() const;

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Time shared by every peer, in seconds."))
	double GetSharedTimeSeconds() const;

	UFUNCTION(BlueprintPure, Category = "TrueP2P", meta = (ToolTip = "Round trip time to the peer in milliseconds. Negative when unknown."))
	double GetPingMs(FTrueP2PPeerId PeerId) const;

	// イベント。

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnSessionReady OnSessionReady;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnPeerJoined OnPeerJoined;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnPeerLeft OnPeerLeft;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnPeerKicked OnPeerKicked;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnRepresentativeChanged OnRepresentativeChanged;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnIntegrityInquiryRejected OnIntegrityInquiryRejected;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnSessionEnded OnSessionEnded;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnMeasurementFinished OnMeasurementFinished;

	UPROPERTY(BlueprintAssignable, Category = "TrueP2P")
	FTrueP2POnError OnError;

	/** 今の計測。無ければ空。プローブが使う。 */
	FTrueP2PMeasurement* GetActiveMeasurement() const { return Measurement.Get(); }

	/** 標準のListen Serverのクライアントで、プローブが届いた。自分のプローブなら計測を始める。 */
	void HandleStandardProbe(ATrueP2PLatencyProbe* Probe);

	// BeaconとNetDriverから呼ばれる。
	void HandleOutgoingConnected(ATrueP2PPeerBeaconClient* Beacon);
	void HandleOutgoingFailed(ATrueP2PPeerBeaconClient* Beacon);
	void HandleIncomingConnected(ATrueP2PPeerBeaconClient* Beacon, const FString& RemoteHost);
	void HandleIncomingClosed(ATrueP2PPeerBeaconClient* Beacon);
	void HandleControlBytes(ATrueP2PPeerBeaconClient* Beacon, const TArray<uint8>& Bytes);
	void HandleReplicaOpened(UNetDriver* Driver, UActorChannel* Channel, AActor* Actor);
	bool IsReplicatedByPlugin(const AActor* Actor) const;
	/** レプリカを残すか。オーナーでないピアの接続から閉じられたか、接続そのものの後始末なら残す。 */
	bool ShouldKeepReplica(const AActor* Actor, const UNetConnection* ClosingConnection) const;

	// Actorへの参照のPackageMapから呼ばれる。TrueP2PSubsystemReferences.cpp。
	/** 送るNetDriverでは通じない参照を、オーナーのIDとオーナー側のNetGUIDの組にする。組にしたら真。 */
	bool FindGlobalReference(const UObject* Object, const UNetDriver* SendingDriver, FTrueP2PPeerId& OutOwner, FNetworkGUID& OutGuid) const;
	/** オーナーのIDとオーナー側のNetGUIDの組から、ローカルのActorを引く。まだ届いていなければ空。 */
	UObject* ResolveGlobalReference(FTrueP2PPeerId Owner, const FNetworkGUID& Guid) const;

	// 診断のコマンドから呼ばれる。
	FString DescribeStatus() const;
#if !UE_BUILD_SHIPPING
	void DebugDisconnect(FTrueP2PPeerId PeerId);
	void DebugFakeViolation(FTrueP2PPeerId PeerId, FName Kind);
#endif

private:
	/** PIEの自動接続が、画面ごとのリッスンのポートを決める。 */
	friend class FTrueP2PPieAutoConnect;

	/** 閉じる前に、送ったものが出ていくのを待つ時間。確実に届くRPCの再送を数回含む。 */
	static constexpr double CloseFlushSeconds = 0.5;
	/** Worldが破棄される直前に、離脱の通知が出ていくのを待つ長さ。通信の側がキューを実際に送るのに足りる短さ。 */
	static constexpr double LeaveFlushWaitSeconds = 0.2;

	// 公開関数の共通の手続き。TrueP2PSubsystem.cpp。
	bool AcceptRequest(const FTrueP2PStatus& Status);
	void PrepareNewSession();
	bool ValidateConnector(const TScriptInterface<ITrueP2PConnector>& Connector);
	FTrueP2PProtocolConfig MakeProtocolConfig(ETrueP2PNetMode Mode, const TScriptInterface<ITrueP2PConnector>& Connector) const;
	void ReportError(const FTrueP2PError& Error);
	bool Tick(float DeltaSeconds);
	void ProcessOutput();
	void HandleProtocolEvent(const FTrueP2PProtocolEvent& Event);
	void HandlePeerEvent(const FTrueP2PProtocolEvent& Event);
	void HandleSessionReady();
	void HandleSessionEnded(ETrueP2PSessionEndReason Reason);
	void LogMembers() const;
	static double NowSeconds();

	// リッスンと接続。TrueP2PSubsystemLinks.cpp。
	FName EnsureDriverDefinition();
	void OpenListen();
	bool TryListenOn(int32 Port);
	void ApplyAction(const FTrueP2PProtocolAction& Action);
	void ConnectTo(int32 ConnectId, const FString& Address);
	void CloseLink(int32 LinkId);
	void CloseBeacon(ATrueP2PPeerBeaconClient* Beacon, double DelaySeconds);
	void FlushPendingCloses(double Now);
	void DestroyTransport();
	/** 全部の接続の送信キューを、今この場で出す。離脱の通知を、接続を閉じる前に出し切るため。 */
	void FlushAllLinks();
	/** 離脱の通知を出した後、Worldやゲームが破棄されて接続が消える前に呼ぶ。出し切って、短く待つ。1回の離脱につき1回だけ働く。 */
	void FlushLeaveBeforeTeardown();
	void HandlePreLoadMap(const FString& MapName);
	void HandleLinkIdentified(int32 LinkId, FTrueP2PPeerId PeerId);
	ATrueP2PPeerBeaconClient* FindOutgoingBeacon(FTrueP2PPeerId PeerId) const;
	ATrueP2PPeerBeaconClient* FindAnyBeacon(FTrueP2PPeerId PeerId) const;
	FTrueP2PPeerId FindPeerOfDriver(const UNetDriver* Driver) const;
#if !UE_BUILD_SHIPPING
	bool IsBlockedPeerAddress(const FString& Address) const;
	bool IsBlockedHello(const TArray<uint8>& Bytes) const;
#endif

	// Actor。TrueP2PSubsystemActors.cpp。
	void HandleWorldInitializedActors(const FActorsInitializedParams& Params);
	void HandleActorSpawned(AActor* Actor);
	void AttachToWorld(UWorld* World);
	void DemotePlacedActors(UWorld* World);
	bool IsSharedActor(const AActor* Actor) const;
	bool ShouldBindAsOwner(const AActor* Actor) const;
	void BindAsOwner(AActor* Actor);
	void BindOwnedActors();
	void ReplaceLocalGameState(AActor* Replica);
	/** 再接続した接続で届いた新しいレプリカに置き換え、前の接続の古いレプリカをLedgerから外して破棄する。 */
	void RemoveStaleReplica(AActor& Previous, AActor& Replacement);
	void SendViewLocation();
	void HandleOrphans();
	void TakeOverActors(const TArray<AActor*>& Actors, FTrueP2PPeerId PreviousOwner);
	void NotifyAuthorityChanged(AActor* Actor);
	void HandleLevelAdded(ULevel* Level, UWorld* World);
	void HandleLevelRemoved(ULevel* Level, UWorld* World);
	void SendLevelVisibility(FTrueP2PPeerId PeerId, const ULevel* Level, bool bVisible);
	void SendVisibleLevels(FTrueP2PPeerId PeerId);
	void HandleLevelVisibility(FTrueP2PPeerId From, const FTrueP2PLevelVisibilityMessage& Message);
	/** 相手のピアが見えているLevelを、相手のピアから自分への接続に入れる。ローカルで読み込んでいるLevelだけ。 */
	void ApplyLevelVisibility(FTrueP2PPeerId From, const ULevel* Level, bool bVisible);
	UNetConnection* FindIncomingConnection(FTrueP2PPeerId From) const;

	// 計測。TrueP2PSubsystemMeasure.cpp。
	bool IsStandardListenServerHost() const;
	FTrueP2PStatus CheckMeasurementCaller() const;
	void SendExternal(FTrueP2PPeerId PeerId, const TTrueP2PResult<TArray<uint8>>& Bytes);
	void HandleMeasureMessage(FTrueP2PPeerId From, const FTrueP2PMessage& Message);
	void StartStandardMeasurement(uint32 RunId, float DurationSeconds);
	TArray<FString> MakeMeasurementHeader(const FString& Mode, int32 LocalPeer) const;
	void BeginMeasurement(uint32 RunId, float DurationSeconds);
	void BeginMeasurementWith(uint32 RunId, float DurationSeconds, int32 LocalPeer, ATrueP2PLatencyProbe* Probe, const FString& Mode);
	double GetMeasurementClock() const;
	TArray<int32> MeasurementPeers() const;
	void TickMeasurement(double Now);
	void RecordConnection(int32 Peer, const UNetConnection* Main, double InBytes, double OutBytes, double Now);
	void SampleConnections(FTrueP2PPeerId PeerId, double Now);
	void SampleStandardConnections(double Now);
	void EndMeasurement();

	// 引き継ぎとマップ移動。TrueP2PSubsystemHandover.cpp。
	void HandleExternalMessage(const FTrueP2PProtocolEvent& Event);
	void SendHandoverMap(FTrueP2PPeerId PreviousOwner, const TArray<FTrueP2PHandoverEntry>& Entries);
	void HandleHandoverMap(FTrueP2PPeerId From, const FTrueP2PHandoverMapMessage& Map);
	void HandleHandoverAck(FTrueP2PPeerId From);
	void TickHandover(double Now);
	void FinishPendingBinds();
	void StartTravel(const FString& Map, const FString& Options);
	void TickTravel(double Now);
	void HandlePostLoadMap(UWorld* World);

	FTrueP2PProtocol Protocol;
	FTrueP2PLedger Ledger;

	UPROPERTY()
	TScriptInterface<ITrueP2PConnector> ActiveConnector;

	UPROPERTY()
	TObjectPtr<ATrueP2PPeerBeaconHost> Host;

	UPROPERTY()
	TObjectPtr<ATrueP2PPeerBeaconHostObject> HostObject;

	/** 開いている接続。接続の番号からBeaconのActor。 */
	UPROPERTY()
	TMap<int32, TObjectPtr<ATrueP2PPeerBeaconClient>> Links;

	/** 接続しに行って、まだ開いていない接続。 */
	UPROPERTY()
	TArray<TObjectPtr<ATrueP2PPeerBeaconClient>> PendingBeacons;

	/** 送り終えるのを待ってから閉じるBeaconと、閉じる時刻。 */
	TArray<TPair<TWeakObjectPtr<ATrueP2PPeerBeaconClient>, double>> PendingCloses;

	TWeakObjectPtr<UWorld> AttachedWorld;
	FName DriverDefinitionName;
	int32 ListenPort = INDEX_NONE;
	/** リッスンの基準のポートを、設定と起動引数より優先して決める。PIEの自動接続だけが使う。 */
	int32 PreferredBasePort = INDEX_NONE;
	/** セッションが終わった後、リッスンを閉じる時刻。0なら予定なし。 */
	double TransportCloseAtSeconds = 0.0;
	int32 NextLinkId = 1;
	bool bProcessingOutput = false;
	double NextViewLocationSeconds = 0.0;

	/** 引き継いで、返事を待ってから複製を始めるActor。 */
	TArray<TWeakObjectPtr<AActor>> PendingBinds;

	/** 相手のピアごとの、相手のピアが見えているLevel。PIEのプレフィックスを除いた名前。ローカルでまだ読み込んでいないLevelも覚え、読み込んだときに入れる。 */
	TMap<FTrueP2PPeerId, TSet<FString>> RemoteVisibleLevels;
	/** 引き継ぎのマッピングの、返事を待つ数。ピアごと。 */
	TMap<FTrueP2PPeerId, int32> PendingHandoverAcks;
	double HandoverDeadlineSeconds = 0.0;

	/** 1フレームあたりのプラグインの処理の時間。直近の最大36000フレーム。TrueP2P.Statusで出す。 */
	FTrueP2PLatencyStats FrameCost;

	TUniquePtr<FTrueP2PMeasurement> Measurement;
	uint32 MeasurementRunCounter = 0;
	/** 標準のListen Serverで、ホストがスポーンしたプローブ。 */
	TArray<TWeakObjectPtr<ATrueP2PLatencyProbe>> StandardProbes;
	double NextMeasureSampleSeconds = 0.0;

	bool bTravelPending = false;
	double TravelAtSeconds = 0.0;
	FString TravelMap;
	FString TravelOptions;

#if !UE_BUILD_SHIPPING
	/** テストのコマンドで切った相手のピア。再接続しない。 */
	TSet<FTrueP2PPeerId> BlockedPeers;
#endif

	FTSTicker::FDelegateHandle TickerHandle;
	FDelegateHandle ActorsInitializedHandle;
	FDelegateHandle PostLoadMapHandle;
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle ActorSpawnedHandle;
	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;
};
