#include "TrueP2PSession.h"

namespace TrueP2P
{
	const TCHAR* GetSessionStateName(ETrueP2PSessionState State)
	{
		switch (State)
		{
			case ETrueP2PSessionState::Idle: return TEXT("Idle");
			case ETrueP2PSessionState::Starting: return TEXT("Starting");
			case ETrueP2PSessionState::Joining: return TEXT("Joining");
			case ETrueP2PSessionState::Connecting: return TEXT("Connecting");
			case ETrueP2PSessionState::Ready: return TEXT("Ready");
			case ETrueP2PSessionState::Traveling: return TEXT("Traveling");
		}
		return TEXT("Unknown");
	}

	namespace SessionTable
	{
		using EState = ETrueP2PSessionState;
		using EInput = ETrueP2PSessionInput;

		struct FTrueP2PSessionEdge
		{
			EState From;
			EInput Input;
			EState To;
		};

		// 状態遷移図の遷移。この表に無い遷移は起こさない。
		static const FTrueP2PSessionEdge Edges[] = {
			{ EState::Idle, EInput::Start, EState::Starting },
			{ EState::Idle, EInput::Join, EState::Joining },
			{ EState::Starting, EInput::ListenOpened, EState::Ready },
			{ EState::Joining, EInput::MemberListReceived, EState::Connecting },
			{ EState::Connecting, EInput::MeshComplete, EState::Ready },
			{ EState::Ready, EInput::Travel, EState::Traveling },
			{ EState::Traveling, EInput::MapOpened, EState::Connecting },
			{ EState::Ready, EInput::Leave, EState::Idle },
			{ EState::Ready, EInput::Ended, EState::Idle },
			{ EState::Starting, EInput::Leave, EState::Idle },
			{ EState::Starting, EInput::Ended, EState::Idle },
			{ EState::Joining, EInput::Leave, EState::Idle },
			{ EState::Joining, EInput::Ended, EState::Idle },
			{ EState::Connecting, EInput::Leave, EState::Idle },
			{ EState::Connecting, EInput::Ended, EState::Idle },
			{ EState::Traveling, EInput::Leave, EState::Idle },
			{ EState::Traveling, EInput::Ended, EState::Idle },
		};
	}
}

TOptional<ETrueP2PSessionState> FTrueP2PSession::FindNextState(ETrueP2PSessionState From, ETrueP2PSessionInput Input)
{
	for (const TrueP2P::SessionTable::FTrueP2PSessionEdge& Edge : TrueP2P::SessionTable::Edges)
	{
		if (Edge.From == From && Edge.Input == Input)
		{
			return Edge.To;
		}
	}
	return TOptional<ETrueP2PSessionState>();
}

FTrueP2PStatus FTrueP2PSession::Apply(ETrueP2PSessionInput Input)
{
	const TOptional<ETrueP2PSessionState> Next = FindNextState(State, Input);
	if (!Next.IsSet())
	{
		return FTrueP2PError::Make(ETrueP2PError::WrongState, FTrueP2PPeerId(),
			FString::Printf(TEXT("state=%s input=%d"), TrueP2P::GetSessionStateName(State), static_cast<int32>(Input)));
	}
	Changes.Add({ State, Next.GetValue() });
	State = Next.GetValue();
	return FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PSession::RequireReady() const
{
	if (State != ETrueP2PSessionState::Ready)
	{
		return FTrueP2PError::Make(ETrueP2PError::WrongState, FTrueP2PPeerId(), FString::Printf(TEXT("state=%s"), TrueP2P::GetSessionStateName(State)));
	}
	return FTrueP2PStatus::Ok();
}

TArray<FTrueP2PStateChange> FTrueP2PSession::ConsumeChanges()
{
	TArray<FTrueP2PStateChange> Out = MoveTemp(Changes);
	Changes.Reset();
	return Out;
}
