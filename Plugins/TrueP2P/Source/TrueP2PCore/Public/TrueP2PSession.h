// セッションの段階の遷移。
// 段階ごとに呼んでよいAPIが決まる。呼べない段階で呼んだAPIは、何もせず WrongState を返す。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PSessionTypes.h"
#include "TrueP2PStatus.h"

/** 段階が変わったことの記録。ログの TRUEP2P_STATE の1行に出す。 */
struct FTrueP2PStateChange
{
	ETrueP2PSessionState From = ETrueP2PSessionState::Idle;
	ETrueP2PSessionState To = ETrueP2PSessionState::Idle;
};

/** セッションのAPIと、コネクターから届く出来事。段階の遷移を決める入力。 */
enum class ETrueP2PSessionInput : uint8
{
	/** API。StartSession。 */
	Start,
	/** API。JoinSession。 */
	Join,
	/** API。LeaveSession。 */
	Leave,
	/** API。TravelToMap。 */
	Travel,
	/** 出来事。リッスンが開いた。 */
	ListenOpened,
	/** 出来事。ピアのIDと一覧を受けた。 */
	MemberListReceived,
	/** 出来事。全ピアとつながった。 */
	MeshComplete,
	/** 出来事。マップを開いた。 */
	MapOpened,
	/** 出来事。失敗した、外れた、キックになった。 */
	Ended,
	Count,
};

/**
 * 段階を持ち、入力ごとに状態遷移図のとおりに進める。図に無い遷移は起こさない。
 * 遷移は記録し、コネクターが取り出してログとイベントに変える。
 */
class TRUEP2PCORE_API FTrueP2PSession
{
public:
	ETrueP2PSessionState GetState() const { return State; }

	/** 入力を当てる。図に無い遷移なら、段階を変えず WrongState を返す。 */
	FTrueP2PStatus Apply(ETrueP2PSessionInput Input);

	/** その段階でその入力を受けられるか。受けられるなら次の段階を返す。 */
	static TOptional<ETrueP2PSessionState> FindNextState(ETrueP2PSessionState From, ETrueP2PSessionInput Input);

	/** Ready の段階でだけ呼べるAPIに使う。ReportViolation、ReportValid、SubmitIntegrityValue、計測。 */
	FTrueP2PStatus RequireReady() const;

	/** たまった遷移を取り出す。 */
	TArray<FTrueP2PStateChange> ConsumeChanges();

private:
	ETrueP2PSessionState State = ETrueP2PSessionState::Idle;
	TArray<FTrueP2PStateChange> Changes;
};
