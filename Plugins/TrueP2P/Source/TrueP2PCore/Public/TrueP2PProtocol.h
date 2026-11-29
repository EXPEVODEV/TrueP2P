// 制御の手続き。参加、離脱、生存監視、ネットワーク分断、時刻合わせ、マップ移動、違反の照会を進める。
// 自分で通信も時計の読み出しもしない。接続の出来事と届いたバイト列と今の時刻を受け、コネクターへ頼むことと、使う側へのイベントを返す。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PClockSync.h"
#include "TrueP2PIntegrity.h"
#include "TrueP2PIntegrityValues.h"
#include "TrueP2PMemberListAssembler.h"
#include "TrueP2PMembership.h"
#include "TrueP2PMessageCodec.h"
#include "TrueP2PProtocolTypes.h"
#include "TrueP2PSession.h"

/**
 * 1ピアの、セッションの手続き。
 *
 * 接続。ピアどうしは、向きの違う接続を2本持つ。自分がつないだ接続と、相手のピアがつないできた接続。
 * 制御のメッセージは、自分がつないだ接続があればそれで、無ければ相手のピアがつないできた接続で送る。
 * 接続は、最初に Hello でハンドシェイクし、Welcome で受け入れられて、どのピアのものかが決まる。
 *
 */
class TRUEP2PCORE_API FTrueP2PProtocol
{
public:
	// API。呼べない段階なら WrongState。
	FTrueP2PStatus RequestStart(const FTrueP2PProtocolConfig& InConfig, double NowSeconds);
	FTrueP2PStatus RequestJoin(const FTrueP2PProtocolConfig& InConfig, const FString& EntranceAddress, double NowSeconds);
	FTrueP2PStatus RequestLeave(double NowSeconds);
	FTrueP2PStatus RequestTravel(const FString& Map, const FString& Options, double NowSeconds);
	FTrueP2PStatus ReportViolation(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds);
	FTrueP2PStatus ReportValid(FTrueP2PPeerId PeerId, FName Kind);
	FTrueP2PStatus SubmitIntegrityValue(FName Name, int64 Value);

	/** コネクターが作ったメッセージを、そのピアへ送る。引き継ぎのマッピングやレベルの見え方。 */
	FTrueP2PStatus SendToPeer(FTrueP2PPeerId PeerId, const TArray<uint8>& Bytes);

	/** コネクターが作ったメッセージを、参加の済んだ全ピアへ送る。 */
	FTrueP2PStatus SendToAll(const TArray<uint8>& Bytes);

	// コネクターからの出来事。
	void HandleListenOpened(const FString& InLocalAddress, double NowSeconds);
	void HandleListenFailed(const FString& Detail, double NowSeconds);
	void HandleLinkOpened(int32 LinkId, int32 ConnectId, const FString& RemoteHost, double NowSeconds);
	/** つなげなかった。Reason は、参加をあきらめるときに出すエラー。モードの違うリッスンに断られたときは ModeMismatch。 */
	void HandleConnectFailed(int32 ConnectId, double NowSeconds, ETrueP2PError Reason = ETrueP2PError::ConnectFailed);
	void HandleLinkClosed(int32 LinkId, double NowSeconds);
	void HandleBytes(int32 LinkId, TConstArrayView<uint8> Bytes, double NowSeconds);
	void HandleMapOpened(double NowSeconds);
	void Tick(double NowSeconds);

	/** たまった頼みごととイベントを取り出す。 */
	FTrueP2PProtocolOutput ConsumeOutput();

	// 問い合わせ。
	ETrueP2PSessionState GetState() const { return Stage.GetState(); }
	ETrueP2PNetMode GetMode() const { return GetState() == ETrueP2PSessionState::Idle ? ETrueP2PNetMode::Off : Config.Mode; }
	FTrueP2PPeerId GetLocalPeerId() const;
	FTrueP2PPeerId GetRepresentative() const;
	bool IsRepresentative() const;
	/** 参加の済んだピア。自分を含む。IDの小さい順。 */
	TArray<FTrueP2PPeerId> GetJoinedPeers() const;
	double GetSharedSeconds(double LocalSeconds) const { return Clock.GetSharedSeconds(LocalSeconds); }
	/** その接続の相手のピア。分かっていなければ無効なID。 */
	FTrueP2PPeerId GetPeerOfLink(int32 LinkId) const;
	/** そのピアへの、自分がつないだ接続。無ければ INDEX_NONE。 */
	int32 GetOutgoingLinkOf(FTrueP2PPeerId PeerId) const;
	const FTrueP2PMemberList& GetMemberList() const { return Membership.GetList(); }
	uint32 GetTravelGeneration() const { return TravelGeneration; }

private:
	struct FTrueP2PLink
	{
		int32 LinkId = INDEX_NONE;
		bool bOutgoing = false;
		FTrueP2PPeerId PeerId;
		FString RemoteHost;
		FString TargetAddress;
		bool bWelcomed = false;
		/** まだIDの無い新しいピアがつないできた接続。参加先として受けた。 */
		bool bNewcomer = false;
		FString NewcomerAddress;
	};

	struct FTrueP2PPendingJoin
	{
		FTrueP2PPeerId PeerId;
		FString Address;
		FTrueP2PMemberList AdmittedIn;
		double AdmittedAtSeconds = 0.0;
		bool bGranted = false;
	};

	// 段階と出力。
	void ChangeState(ETrueP2PSessionInput Input);
	void Emit(const FTrueP2PProtocolEvent& Event) { Output.Events.Add(Event); }
	void EmitError(const FTrueP2PError& Error);
	void EndSession(ETrueP2PSessionEndReason Reason);
	void ResetSession();

	// 接続と送信。
	int32 RequestConnect(const FString& Address);
	void SendBytes(int32 LinkId, TArray<uint8> Bytes);
	template<typename MessageType>
	void SendMessage(int32 LinkId, const MessageType& Message)
	{
		const TTrueP2PResult<TArray<uint8>> Encoded = TrueP2P::EncodeMessage(Message);
		// 自分が作ったメッセージが規約に合わないのは、手続きの誤り。
		checkf(Encoded.IsOk(), TEXT("%s"), *Encoded.GetError().Description);
		SendBytes(LinkId, Encoded.GetValue());
	}

	template<typename MessageType>
	void SendToMember(FTrueP2PPeerId PeerId, const MessageType& Message)
	{
		const int32 LinkId = FindLinkTo(PeerId);
		if (LinkId != INDEX_NONE)
		{
			SendMessage(LinkId, Message);
		}
	}

	template<typename MessageType>
	void SendToJoinedExcept(FTrueP2PPeerId Excluded, const MessageType& Message)
	{
		for (const FTrueP2PPeerId PeerId : GetJoinedPeers())
		{
			if (PeerId != GetLocalPeerId() && PeerId != Excluded)
			{
				SendToMember(PeerId, Message);
			}
		}
	}

	template<typename MessageType>
	void SendToJoined(const MessageType& Message) { SendToJoinedExcept(GetLocalPeerId(), Message); }
	void SendMemberList(int32 LinkId);
	void BroadcastMemberList();
	int32 FindLinkTo(FTrueP2PPeerId PeerId) const;
	void CloseLinksOf(FTrueP2PPeerId PeerId);
	void ConnectToMissingMembers(double NowSeconds);
	void InitializeJoiner(double NowSeconds);
	void AnnounceDeparted(FTrueP2PPeerId PeerId, ETrueP2PPeerLeftReason Reason, const FString& Address = FString());
	void ResendJoinReadyIfForgotten();

	// 受信。
	void Dispatch(FTrueP2PLink& Link, const FTrueP2PMessage& Message, double NowSeconds);
	void HandleHello(FTrueP2PLink& Link, const FTrueP2PHelloMessage& Hello, double NowSeconds);
	void HandleWelcome(FTrueP2PLink& Link, const FTrueP2PWelcomeMessage& Welcome);
	void HandleReject(FTrueP2PLink& Link, const FTrueP2PRejectMessage& Reject, double NowSeconds);
	/** IDをもらう前に参加先とつながらなくなった。再接続する時間の内なら、少し後に再接続して真を返す。 */
	bool ScheduleEntranceRetry(double NowSeconds);
	void SyncMemberListTo(int32 LinkId, FTrueP2PPeerId PeerId);
	void TickEntranceRetry(double NowSeconds);
	void HandleJoinRequest(FTrueP2PLink& Link, const FTrueP2PJoinRequestMessage& Request, double NowSeconds);
	void HandleJoinGrant(FTrueP2PLink& Link, const FTrueP2PJoinGrantMessage& Grant, double NowSeconds);
	void HandleMemberList(FTrueP2PLink& Link, const FTrueP2PMemberListMessage& Part, double NowSeconds);
	void HandleMemberListAck(FTrueP2PLink& Link, const FTrueP2PMemberListAckMessage& Ack, double NowSeconds);
	void HandleJoinReady(FTrueP2PLink& Link, double NowSeconds);
	void HandleJoinComplete(FTrueP2PLink& Link, const FTrueP2PJoinCompleteMessage& Complete, double NowSeconds);
	/** 参加の済んだピアが、知らせの世代のマップへ後から移ると覚える。世代が0なら移らないので覚えない。 */
	void MarkFollowing(FTrueP2PPeerId PeerId, uint32 Generation, double NowSeconds);
	void HandleLeave(FTrueP2PLink& Link, double NowSeconds);
	void HandleVisibility(FTrueP2PLink& Link, const FTrueP2PVisibilityMessage& Visibility, double NowSeconds);
	void HandleTravel(FTrueP2PLink& Link, const FTrueP2PTravelMessage& Travel, double NowSeconds);
	/** 代表ピアの移動に従う。移動の知らせと、参加の済んだ知らせの両方から呼ぶ。 */
	void FollowTravel(FTrueP2PPeerId From, const FString& Map, const FString& Options, uint32 Generation);
	void HandleTimeRequest(FTrueP2PLink& Link, const FTrueP2PTimeRequestMessage& Request, double NowSeconds);
	void HandleTimeReply(FTrueP2PLink& Link, const FTrueP2PTimeReplyMessage& Reply, double NowSeconds);
	void HandleIntegrityMessage(FTrueP2PLink& Link, const FTrueP2PMessage& Message, double NowSeconds);

	// ピアの一覧。
	void AdoptMemberList(const FTrueP2PMemberList& List, double NowSeconds);
	void AfterListChanged(const FTrueP2PMemberList& Previous, double NowSeconds);
	void AdmitNewcomer(const FString& Address, double NowSeconds);
	void TryGrantPending(double NowSeconds);
	bool IsAckedByAll(const FTrueP2PMemberList& Required) const;
	void DepartPeers(const TArray<FTrueP2PPeerId>& PeerIds, ETrueP2PPeerLeftReason Reason, double NowSeconds);
	void AfterRepresentativeMaybeChanged(double NowSeconds);
	bool HasOutgoingTo(const FString& Address) const;
	bool IsMeshComplete() const;
	void CheckMeshComplete(double NowSeconds);
	void BecomeReady(double NowSeconds);

	// 生存監視、ネットワーク分断、時刻、違反。
	void TickWatch(double NowSeconds);
	TArray<FTrueP2PPeerId> FindInvisiblePeers(double NowSeconds);
	FTrueP2PVisibilityReport MakeOwnReport(double NowSeconds);
	void RequestLeaveLinks();
	void HandleKick(FTrueP2PLink& Link, const FTrueP2PKickMessage& Kick);
	void HandleIntegrityValues(FTrueP2PLink& Link, const FTrueP2PIntegrityValuesMessage& Part);
	void ForwardExternal(FTrueP2PLink& Link, const FTrueP2PMessage& Message);
	void TickPartition(double NowSeconds);
	bool IsWaitingForReports(const TArray<FTrueP2PPeerId>& Invisible, double NowSeconds) const;
	void TickTimeSync(double NowSeconds);
	void TickJoinTimeouts(double NowSeconds);
	void TickIntegrity(double NowSeconds);
	void SendVisibility(double NowSeconds);
	void ApplyIntegrityOutput(const FTrueP2PIntegrityOutput& IntegrityOutput, double NowSeconds);
	void KickPeer(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds);
	void EmitIntegrityStep(FName Step, FTrueP2PPeerId Suspect, FTrueP2PPeerId Initiator, FName Kind, bool bReached);
	bool IsActiveStage() const;

	void DropLink(int32 LinkId);

	FTrueP2PProtocolConfig Config;
	FTrueP2PSession Stage;
	FTrueP2PMembership Membership;
	FTrueP2PClockSync Clock;
	FTrueP2PIntegrity Integrity;
	FTrueP2PIntegrityValues Values;
	FTrueP2PMemberListAssembler Assembler;
	FTrueP2PProtocolOutput Output;

	FString LocalAddress;
	FString EntranceAddress;
	bool bMembershipReady = false;
	bool bJoinReadySent = false;
	FTrueP2PPeerId GrantedPeerId;
	TOptional<FTrueP2PMemberList> PendingInitialList;
	double JoinStartedAtSeconds = 0.0;
	/** 参加先へ再接続する時刻。負なら再接続しない。 */
	double EntranceRetryAtSeconds = -1.0;
	/** この時刻までは、参加先が閉じても断られても、再接続する。 */
	double EntranceRetryUntilSeconds = 0.0;
	double MeshWaitStartedAtSeconds = 0.0;

	TMap<int32, FTrueP2PLink> Links;
	/** 自分が切った接続。切った後に届いたものを、誤りとして扱わない。 */
	TSet<int32> ClosedLinkIds;
	TMap<int32, FString> PendingConnects;
	TMap<FString, double> NextConnectAttemptSeconds;
	int32 NextConnectId = 1;

	TMap<FTrueP2PPeerId, FTrueP2PMemberList> Acked;
	TArray<FTrueP2PPendingJoin> PendingJoins;
	TMap<FTrueP2PPeerId, double> JoiningSince;
	TSet<FTrueP2PPeerId> AnnouncedJoined;
	TMap<FTrueP2PPeerId, ETrueP2PPeerLeftReason> LeftReasons;
	TSet<FString> BannedAddresses;

	TMap<FTrueP2PPeerId, double> LastHeardSeconds;
	/** 接続が全部閉じたピア。受信の途絶えを待たずに、見えないピアとして扱う。 */
	TSet<FTrueP2PPeerId> LinkLostPeers;
	/**
	 * 参加が済んでから、ひとりで代表ピアのマップへ移っているピアと、待つ上限の時刻。移る間は接続が全部閉じるが、見えないピアとして扱わない。
	 * 上限を過ぎたら、いつもどおりに監視する。戻っていなければ見えないピアになる。
	 */
	TMap<FTrueP2PPeerId, double> FollowingPeers;
	TMap<FTrueP2PPeerId, FTrueP2PVisibilityReport> Reports;
	uint32 VisibilitySequence = 0;
	double NextVisibilitySeconds = 0.0;
	double PartitionSuspectSinceSeconds = -1.0;

	double NextTimeRequestSeconds = 0.0;
	uint32 TravelGeneration = 0;
	/** 最後に移ったマップ。参加の済んだ知らせに入れる。 */
	FString TravelMap;
	FString TravelOptions;
	FTrueP2PPeerId LastRepresentative;
};
