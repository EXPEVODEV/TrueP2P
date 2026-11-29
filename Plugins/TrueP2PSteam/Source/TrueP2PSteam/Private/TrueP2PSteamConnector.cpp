#include "TrueP2PSteamConnector.h"

#include "TrueP2PSteamDiag.h"
#include "TrueP2PSteamNetDriver.h"
#include "TrueP2PSteamStatus.h"

namespace TrueP2P::SteamConnector
{
	/** 参加先のアドレスの頭。エンジンのSteamのアドレスの書き方steam.<ID>に合わせる。FURLが「steam.」の点を見て、ホスト名として扱う。 */
	static const TCHAR* Prefix = TEXT("steam.");
}

TSubclassOf<UNetDriver> UTrueP2PSteamConnector::GetNetDriverClass_Implementation() const
{
	return UTrueP2PSteamNetDriver::StaticClass();
}

FString UTrueP2PSteamConnector::GetLocalAddress_Implementation(int32 ListenPort) const
{
	const uint64 SteamId = FTrueP2PSteamStatus::GetLocalSteamId64();
	LastLocalAddress = SteamId != 0 ? MakeAddress(SteamId, ListenPort) : FString();
	LastListenPort = ListenPort;
	FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=local_address address=%s vport=%d"), LastLocalAddress.IsEmpty() ? TEXT("none") : *LastLocalAddress, ListenPort));
	return LastLocalAddress;
}

FString UTrueP2PSteamConnector::MakeURL_Implementation(const FString& Address) const
{
	uint64 SteamId = 0;
	int32 Port = 0;
	const bool bValid = ParseAddress(Address, SteamId, Port);
	FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=connect_target address=%s valid=%d steamid=%llu vport=%d"), *Address, bValid ? 1 : 0, SteamId, Port));
	return Address;
}

FString UTrueP2PSteamConnector::MakeAddress(uint64 SteamId64, int32 VirtualPort)
{
	return FString::Printf(TEXT("%s%llu:%d"), TrueP2P::SteamConnector::Prefix, SteamId64, VirtualPort);
}

bool UTrueP2PSteamConnector::ParseAddress(const FString& Address, uint64& OutSteamId64, int32& OutVirtualPort)
{
	FString Rest = Address;
	if (!Rest.RemoveFromStart(TrueP2P::SteamConnector::Prefix))
	{
		return false;
	}
	FString IdText;
	FString PortText;
	if (!Rest.Split(TEXT(":"), &IdText, &PortText, ESearchCase::IgnoreCase, ESearchDir::FromEnd) || !IdText.IsNumeric() || !PortText.IsNumeric())
	{
		return false;
	}
	OutSteamId64 = FCString::Strtoui64(*IdText, nullptr, 10);
	OutVirtualPort = FCString::Atoi(*PortText);
	return OutSteamId64 != 0;
}
