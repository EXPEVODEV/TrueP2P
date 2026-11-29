// 制御の手続きの、設定、出力、使う側へのイベント。FTrueP2PProtocol が使う。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PError.h"
#include "TrueP2PIntegrityMessages.h"
#include "TrueP2PMessages.h"
#include "TrueP2PSessionTypes.h"

namespace TrueP2P
{
	/** IDをもらう前に参加先とつながらなくなったとき、再接続する時間と間隔。代表ピアがマップを移って開き直すのを待つ長さ。 */
	constexpr double EntranceRetrySeconds = 5.0;
	constexpr double EntranceRetryIntervalSeconds = 0.5;
}

/** 手続きの設定。TrueP2PCoreが使う値。 */
struct FTrueP2PProtocolConfig
{
	ETrueP2PNetMode Mode = ETrueP2PNetMode::ClientToClient;
	int32 MaxPlayers = 12;
	double JoinTimeoutSeconds = 20.0;
	double PeerTimeoutSeconds = 4.0;
	double PartitionGraceSeconds = 2.0;
	double TimeSyncIntervalSeconds = 2.0;
	double IntegrityValueIntervalSeconds = 5.0;
	FTrueP2PIntegrityConfig Integrity;
	/**
	  * 相手のピアがハンドシェイクで伝えた接続先を、こちらで見た送り元で直す。IPのコネクターは、送り元のIPアドレスと伝えられたポートを合わせる。
	 * 空なら、ハンドシェイクで伝えられた接続先をそのまま使う。
	 */
	TFunction<FString(const FString& Advertised, const FString& ObservedRemoteHost)> ResolveAddress;
};

/** コネクターへ頼むこと。 */
enum class ETrueP2PProtocolActionType : uint8
{
	/** 接続先へつなぐ。結果は HandleLinkOpened か HandleConnectFailed で返す。 */
	Connect,
	/** 接続でメッセージを送る。 */
	Send,
	/** 接続を切る。 */
	Close,
};

struct FTrueP2PProtocolAction
{
	ETrueP2PProtocolActionType Type = ETrueP2PProtocolActionType::Send;
	int32 LinkId = INDEX_NONE;
	int32 ConnectId = INDEX_NONE;
	FString Address;
	TArray<uint8> Bytes;
};

/** 使う側とコネクターへ知らせること。 */
enum class ETrueP2PProtocolEventType : uint8
{
	StateChanged,
	SessionReady,
	PeerJoined,
	PeerLeft,
	PeerKicked,
	RepresentativeChanged,
	SessionEnded,
	Error,
	InquiryRejected,
	MembersChanged,
	/** 接続がどのピアのものか分かった。 */
	LinkIdentified,
	/** 全ピアでマップを移る。コネクターがマップを開き、開けたら HandleMapOpened を呼ぶ。 */
	TravelRequested,
	/** TrueP2PCoreが扱わない種類のメッセージが届いた。コネクターが読む。引き継ぎのマッピング、レベルの見え方、計測。 */
	ExternalMessage,
	/** ネットワーク分断を判断した。Continuing と Removed に結果。 */
	PartitionDecided,
	/** 違反の照会の経過。Step に inquiry、answer、decided。ログに出すためだけに使う。 */
	IntegrityStep,
};

struct FTrueP2PProtocolEvent
{
	ETrueP2PProtocolEventType Type = ETrueP2PProtocolEventType::Error;
	FTrueP2PPeerId PeerId;
	FTrueP2PPeerId OtherPeerId;
	ETrueP2PSessionState FromState = ETrueP2PSessionState::Idle;
	ETrueP2PSessionState ToState = ETrueP2PSessionState::Idle;
	ETrueP2PSessionEndReason EndReason = ETrueP2PSessionEndReason::Left;
	ETrueP2PPeerLeftReason LeftReason = ETrueP2PPeerLeftReason::Left;
	FTrueP2PError Error;
	FName Kind;
	FString Map;
	FString Options;
	int32 LinkId = INDEX_NONE;
	TArray<uint8> Bytes;
	/** 違反の照会の経過の名前と、答えが達しているか。 */
	FName Step;
	bool bReached = false;
	/** ネットワーク分断の判断で、自分が続けるか。 */
	bool bContinue = false;
	/** ネットワーク分断の判断で、続けるピアと外れるピア。自分が続けないときは空。 */
	TArray<FTrueP2PPeerId> Continuing;
	TArray<FTrueP2PPeerId> Removed;
};

struct FTrueP2PProtocolOutput
{
	TArray<FTrueP2PProtocolAction> Actions;
	TArray<FTrueP2PProtocolEvent> Events;
};
