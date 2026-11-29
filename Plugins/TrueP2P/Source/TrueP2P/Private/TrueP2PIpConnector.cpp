#include "TrueP2PIpConnector.h"

#include "SocketSubsystem.h"
#include "TrueP2PIpNetDriver.h"

TSubclassOf<UNetDriver> UTrueP2PIpConnector::GetNetDriverClass_Implementation() const
{
	return UTrueP2PIpNetDriver::StaticClass();
}

FString UTrueP2PIpConnector::GetLocalAddress_Implementation(int32 ListenPort) const
{
	// ローカルのLANのアドレス。複数のNICを持つマシンでは違うNICのことがあるので、参加先のピアが送り元で直す。
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	// どのプラットフォームにもデフォルトのソケットサブシステムがある。無いのはエンジンのビルド構成の誤り。
	check(Sockets);
	bool bCanBind = false;
	const TSharedRef<FInternetAddr> Local = Sockets->GetLocalHostAddr(*GLog, bCanBind);
	return FString::Printf(TEXT("%s:%d"), *Local->ToString(false), ListenPort);
}

FString UTrueP2PIpConnector::ResolveAddress(const FString& Advertised, const FString& ObservedRemoteHost)
{
	const int32 Port = ParsePort(Advertised);
	if (Port < 0 || ObservedRemoteHost.IsEmpty())
	{
		return Advertised;
	}
	FString Host = ObservedRemoteHost;
	FString HostPart;
	FString Ignored;
	// 送り元が「IPアドレス:ポート」の形なら、IPアドレスだけを使う。
	if (Host.Split(TEXT(":"), &HostPart, &Ignored, ESearchCase::IgnoreCase, ESearchDir::FromEnd) && !HostPart.Contains(TEXT(":")))
	{
		Host = HostPart;
	}
	return FString::Printf(TEXT("%s:%d"), *Host, Port);
}

int32 UTrueP2PIpConnector::ParsePort(const FString& Address)
{
	FString Host;
	FString PortText;
	if (!Address.Split(TEXT(":"), &Host, &PortText, ESearchCase::IgnoreCase, ESearchDir::FromEnd) || !PortText.IsNumeric())
	{
		return INDEX_NONE;
	}
	return FCString::Atoi(*PortText);
}
