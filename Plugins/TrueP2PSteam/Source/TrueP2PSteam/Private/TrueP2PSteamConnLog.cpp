#include "TrueP2PSteamConnLog.h"

#include "TrueP2PSteamDiag.h"

THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

namespace TrueP2P::SteamConnLog
{
	static const TCHAR* StateName(ESteamNetworkingConnectionState State)
	{
		switch (State)
		{
		case k_ESteamNetworkingConnectionState_None: return TEXT("none");
		case k_ESteamNetworkingConnectionState_Connecting: return TEXT("connecting");
		case k_ESteamNetworkingConnectionState_FindingRoute: return TEXT("finding_route");
		case k_ESteamNetworkingConnectionState_Connected: return TEXT("connected");
		case k_ESteamNetworkingConnectionState_ClosedByPeer: return TEXT("closed_by_peer");
		case k_ESteamNetworkingConnectionState_ProblemDetectedLocally: return TEXT("problem_detected_locally");
		default: return TEXT("other");
		}
	}

	class FReceiver
	{
	public:
		FReceiver() = default;

	private:
		STEAM_CALLBACK(FReceiver, OnStatusChanged, SteamNetConnectionStatusChangedCallback_t);
	};

	void FReceiver::OnStatusChanged(SteamNetConnectionStatusChangedCallback_t* Param)
	{
		// 受けた側の接続は、リッスンソケットのハンドルを持つ。接続した側の接続は持たない。
		const bool bIncoming = Param->m_info.m_hListenSocket != k_HSteamListenSocket_Invalid;
		const uint64 Remote = Param->m_info.m_identityRemote.GetSteamID64();
		// closed_by_peerは相手のピアが閉じた。problem_detected_locallyはこちらが閉じたか、経路が見つからないなどでこちらが接続を断念した。
		FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=steam_conn conn=%u dir=%s old=%s new=%s remote=%llu end_reason=%d end_debug=\"%s\" description=\"%s\""),
			static_cast<uint32>(Param->m_hConn), bIncoming ? TEXT("in") : TEXT("out"), StateName(Param->m_eOldState), StateName(Param->m_info.m_eState), Remote,
			static_cast<int32>(Param->m_info.m_eEndReason), UTF8_TO_TCHAR(Param->m_info.m_szEndDebug), UTF8_TO_TCHAR(Param->m_info.m_szConnectionDescription)));
	}

	void Ensure()
	{
		static TUniquePtr<FReceiver> Receiver;
		if (!Receiver.IsValid() && SteamUser())
		{
			Receiver = MakeUnique<FReceiver>();
		}
	}
}
