// 制御のメッセージの型。プラグイン自身のやり取りで、BeaconのActorの確実に届くRPCで運ぶ。
// 形を変えたら ProtocolVersion を必ず上げる。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PError.h"
#include "TrueP2PIntegrityMessages.h"
#include "TrueP2PIntegrityValues.h"
#include "TrueP2PMemberList.h"
#include "TrueP2PSessionTypes.h"
#include "TrueP2PStatus.h"
#include "TrueP2PWireArchive.h"

namespace TrueP2P
{
	/** 通信のプロトコルのバージョン。Hello で比べ、合わなければ断る。 */
	constexpr int32 ProtocolVersion = 4;
	/** 1メッセージの上限。超えるものは分けて送る。 */
	constexpr int32 MaxMessageBytes = 1000;
	/** 接続先の文字列の上限。 */
	constexpr int32 MaxAddressLength = 256;
	/** 種類や値の名前の上限。 */
	constexpr int32 MaxNameLength = 64;
	/** マップとオプションの文字列の上限。 */
	constexpr int32 MaxMapLength = 256;
	/** 一覧の1つの部分に入れるピアの数。接続先が最長でも1000バイトに収まる数。 */
	constexpr int32 MaxMembersPerPart = 3;
	/** 値の照合の1つの部分に入れる値の数。名前が最長でも1000バイトに収まる数。 */
	constexpr int32 MaxIntegrityValuesPerPart = 10;
	/** 引き継ぎのマッピングの1つのメッセージに入れる数。1組16バイトで、1000バイトに収まる数。 */
	constexpr int32 MaxHandoverEntries = 50;
	/** ピアの上限。 */
	constexpr int32 MaxPeers = 12;
}

/** メッセージの種類。バイト列の先頭の1バイト。0は使わない。 */
enum class ETrueP2PMessageType : uint8
{
	Hello = 1,
	Welcome,
	Reject,
	JoinRequest,
	JoinGrant,
	MemberList,
	MemberListAck,
	JoinReady,
	JoinComplete,
	Leave,
	Visibility,
	Travel,
	TimeRequest,
	TimeReply,
	HandoverMap,
	HandoverAck,
	IntegrityInquiry,
	IntegrityAnswer,
	Kick,
	IntegrityValues,
	LevelVisibility,
	MeasureStart,
	MeasureStop,
	Count,
};

/** 接続の最初にハンドシェイクする。参加の前のピアは PeerId が -1。 */
struct TRUEP2PCORE_API FTrueP2PHelloMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::Hello;
	int32 ProtocolVersion = TrueP2P::ProtocolVersion;
	ETrueP2PNetMode Mode = ETrueP2PNetMode::ClientToClient;
	FTrueP2PPeerId PeerId;
	/** 自分へつなぐための接続先。IPのコネクターでは、受けた側が送り元のIPアドレスで直す。 */
	FString Address;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PHelloMessage& O) const { return ProtocolVersion == O.ProtocolVersion && Mode == O.Mode && PeerId == O.PeerId && Address == O.Address; }
};

/** ハンドシェイクを受け入れた。受けたピアのID。まだ参加していなければ -1。 */
struct TRUEP2PCORE_API FTrueP2PWelcomeMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::Welcome;
	FTrueP2PPeerId PeerId;

	void Serialize(FTrueP2PWireArchive& Ar) { Ar.SerializeInt32(PeerId.Value); }
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PWelcomeMessage& O) const { return PeerId == O.PeerId; }
};

/** ハンドシェイクを断った。理由は VersionMismatch、ModeMismatch、SessionFull、Banned、MeshIncomplete のどれか。 */
struct TRUEP2PCORE_API FTrueP2PRejectMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::Reject;
	ETrueP2PError Reason = ETrueP2PError::SessionFull;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PRejectMessage& O) const { return Reason == O.Reason; }
};

/** 参加先のピアが、新しいピアの参加の申し込みを代表ピアへ回す。 */
struct TRUEP2PCORE_API FTrueP2PJoinRequestMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::JoinRequest;
	FString Address;

	void Serialize(FTrueP2PWireArchive& Ar) { Ar.SerializeString(Address, TrueP2P::MaxAddressLength); }
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PJoinRequestMessage& O) const { return Address == O.Address; }
};

/** 代表ピアが新しいピアへ、IDを渡す。一覧は続けて MemberList で送る。 */
struct TRUEP2PCORE_API FTrueP2PJoinGrantMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::JoinGrant;
	FTrueP2PPeerId PeerId;

	void Serialize(FTrueP2PWireArchive& Ar) { Ar.SerializeInt32(PeerId.Value); }
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PJoinGrantMessage& O) const { return PeerId == O.PeerId; }
};

/** ピアの一覧の1つの部分。部分の数が1より多いときは、同じ代表ピアと版の部分を全部そろえてから使う。 */
struct TRUEP2PCORE_API FTrueP2PMemberListMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::MemberList;
	FTrueP2PPeerId Representative;
	int32 Version = 0;
	int32 NextPeerId = 0;
	int32 PartIndex = 0;
	int32 PartCount = 1;
	TArray<FTrueP2PMember> Members;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PMemberListMessage& O) const;
};

/** 一覧を受けたと、その一覧を出した代表ピアへ返す。 */
struct TRUEP2PCORE_API FTrueP2PMemberListAckMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::MemberListAck;
	FTrueP2PPeerId Representative;
	int32 Version = 0;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PMemberListAckMessage& O) const { return Representative == O.Representative && Version == O.Version; }
};

/** 新しいピアが全ピアとつながったと、代表ピアへ知らせる。参加が済んだフラグを付け直してほしいときにも送る。 */
struct TRUEP2PCORE_API FTrueP2PJoinReadyMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::JoinReady;
	void Serialize(FTrueP2PWireArchive&) {}
	FTrueP2PStatus Validate() const { return FTrueP2PStatus::Ok(); }
	bool operator==(const FTrueP2PJoinReadyMessage&) const { return true; }
};

/** 代表ピアが全ピアへ、そのピアの参加が済んだと送る。代表ピアの今のマップも入れる。参加の途中で代表ピアが移っても、遅れたピアが後から移るため。 */
struct TRUEP2PCORE_API FTrueP2PJoinCompleteMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::JoinComplete;
	FTrueP2PPeerId PeerId;
	/** 代表ピアが最後に移ったマップ。一度も移っていなければ空で、世代は0。 */
	FString Map;
	FString Options;
	uint32 Generation = 0;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PJoinCompleteMessage& O) const { return PeerId == O.PeerId && Map == O.Map && Options == O.Options && Generation == O.Generation; }
};

/** 離脱するピアが全ピアへ送る。送り主は接続から引く。 */
struct TRUEP2PCORE_API FTrueP2PLeaveMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::Leave;
	void Serialize(FTrueP2PWireArchive&) {}
	FTrueP2PStatus Validate() const { return FTrueP2PStatus::Ok(); }
	bool operator==(const FTrueP2PLeaveMessage&) const { return true; }
};

/** 1ピアの、見えているピアの報告。Sequence は報告したピアが増やす番号で、新しい報告だけを採る。 */
struct FTrueP2PVisibilityReport
{
	FTrueP2PPeerId Reporter;
	uint32 Sequence = 0;
	TArray<FTrueP2PPeerId> Visible;

	bool operator==(const FTrueP2PVisibilityReport& O) const { return Reporter == O.Reporter && Sequence == O.Sequence && Visible == O.Visible; }
};

/** 自分と、自分が知っている他のピアの、見えているピアの報告。つながっているピアを伝って同じまとまりの全ピアに届く。 */
struct TRUEP2PCORE_API FTrueP2PVisibilityMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::Visibility;
	TArray<FTrueP2PVisibilityReport> Reports;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PVisibilityMessage& O) const { return Reports == O.Reports; }
};

/** 代表ピアが全ピアへ、移動先と世代を送る。 */
struct TRUEP2PCORE_API FTrueP2PTravelMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::Travel;
	FString Map;
	FString Options;
	uint32 Generation = 0;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PTravelMessage& O) const { return Map == O.Map && Options == O.Options && Generation == O.Generation; }
};

/** 時刻の問い合わせ。 */
struct TRUEP2PCORE_API FTrueP2PTimeRequestMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::TimeRequest;
	double RequestLocalSeconds = 0.0;

	void Serialize(FTrueP2PWireArchive& Ar) { Ar.SerializeDouble(RequestLocalSeconds); }
	FTrueP2PStatus Validate() const { return FTrueP2PStatus::Ok(); }
	bool operator==(const FTrueP2PTimeRequestMessage& O) const { return RequestLocalSeconds == O.RequestLocalSeconds; }
};

/** 時刻の答え。問い合わせの時刻をそのまま返し、代表ピアの時刻を足す。 */
struct TRUEP2PCORE_API FTrueP2PTimeReplyMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::TimeReply;
	double RequestLocalSeconds = 0.0;
	double SharedSeconds = 0.0;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const { return FTrueP2PStatus::Ok(); }
	bool operator==(const FTrueP2PTimeReplyMessage& O) const { return RequestLocalSeconds == O.RequestLocalSeconds && SharedSeconds == O.SharedSeconds; }
};

/** オーナーの引き継ぎのマッピングの1組。元のオーナーの側のNetGUIDと、新しいオーナーの側のNetGUID。 */
struct FTrueP2PHandoverEntry
{
	/** UEの FNetworkGUID の ObjectId と同じ幅。 */
	uint64 PreviousNetGuid = 0;
	uint64 NewNetGuid = 0;

	bool operator==(const FTrueP2PHandoverEntry& O) const { return PreviousNetGuid == O.PreviousNetGuid && NewNetGuid == O.NewNetGuid; }
};

/** 新しいオーナーが他のピアへ送る、引き継ぎのマッピング。 */
struct TRUEP2PCORE_API FTrueP2PHandoverMapMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::HandoverMap;
	FTrueP2PPeerId PreviousOwner;
	TArray<FTrueP2PHandoverEntry> Entries;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PHandoverMapMessage& O) const { return PreviousOwner == O.PreviousOwner && Entries == O.Entries; }
};

/** マッピングを受けて登録した。 */
struct TRUEP2PCORE_API FTrueP2PHandoverAckMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::HandoverAck;
	FTrueP2PPeerId PreviousOwner;

	void Serialize(FTrueP2PWireArchive& Ar) { Ar.SerializeInt32(PreviousOwner.Value); }
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PHandoverAckMessage& O) const { return PreviousOwner == O.PreviousOwner; }
};

/** 違反の照会。 */
struct TRUEP2PCORE_API FTrueP2PIntegrityInquiryMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::IntegrityInquiry;
	FTrueP2PIntegrityInquiry Inquiry;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PIntegrityInquiryMessage& O) const;
};

/** 違反の照会への答え。 */
struct TRUEP2PCORE_API FTrueP2PIntegrityAnswerMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::IntegrityAnswer;
	FTrueP2PIntegrityAnswer Answer;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PIntegrityAnswerMessage& O) const;
};

/** キックの知らせ。 */
struct TRUEP2PCORE_API FTrueP2PKickMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::Kick;
	FTrueP2PIntegrityKick Kick;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PKickMessage& O) const;
};

/** 値の照合の1つの部分。 */
struct TRUEP2PCORE_API FTrueP2PIntegrityValuesMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::IntegrityValues;
	int64 Bucket = 0;
	int32 PartIndex = 0;
	int32 PartCount = 1;
	TArray<FTrueP2PIntegrityValueEntry> Entries;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PIntegrityValuesMessage& O) const { return Bucket == O.Bucket && PartIndex == O.PartIndex && PartCount == O.PartCount && Entries == O.Entries; }
};

/** 読み込んだレベル。受けた側が、送り主への接続の見え方を直す。 */
struct TRUEP2PCORE_API FTrueP2PLevelVisibilityMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::LevelVisibility;
	FString PackageName;
	bool bVisible = true;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PLevelVisibilityMessage& O) const { return PackageName == O.PackageName && bVisible == O.bVisible; }
};

/** 計測を始める。 */
struct TRUEP2PCORE_API FTrueP2PMeasureStartMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::MeasureStart;
	uint32 RunId = 0;
	double DurationSeconds = 0.0;

	void Serialize(FTrueP2PWireArchive& Ar);
	FTrueP2PStatus Validate() const;
	bool operator==(const FTrueP2PMeasureStartMessage& O) const { return RunId == O.RunId && DurationSeconds == O.DurationSeconds; }
};

/** 計測を止める。 */
struct TRUEP2PCORE_API FTrueP2PMeasureStopMessage
{
	static constexpr ETrueP2PMessageType Type = ETrueP2PMessageType::MeasureStop;
	uint32 RunId = 0;

	void Serialize(FTrueP2PWireArchive& Ar) { Ar.SerializeUInt32(RunId); }
	FTrueP2PStatus Validate() const { return FTrueP2PStatus::Ok(); }
	bool operator==(const FTrueP2PMeasureStopMessage& O) const { return RunId == O.RunId; }
};
