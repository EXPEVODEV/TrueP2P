#include "TrueP2PConnector.h"

// 任意の関数のデフォルトの動き。必須の関数のデフォルトは、バージョンだけを返し、ほかは空を返す。実装しないコネクターはStartSessionでConnectorErrorになる。
int32 ITrueP2PConnector::GetInterfaceVersion_Implementation() const
{
	return CurrentInterfaceVersion;
}

TSubclassOf<UNetDriver> ITrueP2PConnector::GetNetDriverClass_Implementation() const
{
	return nullptr;
}

FString ITrueP2PConnector::GetLocalAddress_Implementation(int32 ListenPort) const
{
	return FString();
}

FString ITrueP2PConnector::MakeURL_Implementation(const FString& Address) const
{
	return Address;
}

bool ITrueP2PConnector::UsesNamedSockets_Implementation() const
{
	return false;
}

FString ITrueP2PConnector::AddressFromSession_Implementation(FName SessionName) const
{
	return FString();
}

void ITrueP2PConnector::OnRepresentativeChanged_Implementation(const FString& Address)
{
}

void ITrueP2PConnector::OnViolationConfirmed_Implementation(const FString& Address, FName Kind)
{
}
