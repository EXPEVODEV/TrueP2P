#include "TrueP2PSteamStatus.h"

#include "SocketSubsystem.h"
#include "SteamSocketsTypes.h"

THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
#include "steam/isteamnetworkingutils.h"
THIRD_PARTY_INCLUDES_END

bool FTrueP2PSteamStatus::IsAvailable(FString& OutReason)
{
	if (!ISocketSubsystem::Get(STEAM_SOCKETS_SUBSYSTEM))
	{
		OutReason = TEXT("no SteamSockets subsystem. Editor window, OnlineSubsystemSteam disabled, or Steam client not running");
		return false;
	}
	ISteamUser* User = SteamUser();
	if (!User)
	{
		OutReason = TEXT("Steam API not initialized");
		return false;
	}
	if (!User->BLoggedOn())
	{
		OutReason = TEXT("Steam not logged on");
		return false;
	}
	return true;
}

uint64 FTrueP2PSteamStatus::GetLocalSteamId64()
{
	ISteamUser* User = SteamUser();
	return User ? User->GetSteamID().ConvertToUint64() : 0;
}

FString FTrueP2PSteamStatus::DescribeRelay()
{
	ISteamNetworkingUtils* Utils = SteamNetworkingUtils();
	if (!Utils)
	{
		return TEXT("relay=unavailable utils=none");
	}
	SteamRelayNetworkStatus_t Status;
	const ESteamNetworkingAvailability Overall = Utils->GetRelayNetworkStatus(&Status);
	return FString::Printf(TEXT("relay=%d any_relay=%d ping_measurement=%d config=%d debug=\"%s\""),
		static_cast<int32>(Overall), static_cast<int32>(Status.m_eAvailAnyRelay), static_cast<int32>(Status.m_bPingMeasurementInProgress),
		static_cast<int32>(Status.m_eAvailNetworkConfig), UTF8_TO_TCHAR(Status.m_debugMsg));
}
