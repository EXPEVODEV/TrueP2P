#include "TrueP2PIpConnection.h"

#include "Engine/NetDriver.h"
#include "SocketSubsystem.h"
#include "TrueP2PNetDriverHooks.h"
#include "TrueP2PPackageMap.h"

UTrueP2PIpConnection::UTrueP2PIpConnection(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	// 他のピアのActorへの参照を、全ピアで通じる名前で送るPackageMap。InitBaseで作られる。NetConnection.cppのUNetConnection::InitBase。
	PackageMapClass = UTrueP2PPackageMap::StaticClass();
}

void UTrueP2PIpConnection::InitLocalConnection(UNetDriver* InDriver, FSocket* InSocket, const FURL& InURL, EConnectionState InState, int32 InMaxPacket, int32 InPacketOverhead)
{
	// 標準は、相手のピアのアドレスを後から非同期で解決する。解決が終わるまで送信を捨てるので、すぐ出す最初のハンドシェイクが消え、1秒後の再送で通る。
	// IpConnection.cppのLowLevelSendとNetAddressResolution.cppのInitLocalConnection、StatelessConnectHandlerComponent.cppのTick。
	// 数字のアドレスなら解決する必要が無いので、その場でアドレスを決める。
	ISocketSubsystem* SocketSubsystem = InDriver ? InDriver->GetSocketSubsystem() : nullptr;
	bool bNumeric = false;
	if (SocketSubsystem)
	{
		SocketSubsystem->CreateInternetAddr()->SetIp(*InURL.Host, bNumeric);
	}
	if (bNumeric)
	{
		DisableAddressResolution();
	}
	Super::InitLocalConnection(InDriver, InSocket, InURL, InState, InMaxPacket, InPacketOverhead);
}

void UTrueP2PIpConnection::ReceivedRawPacket(void* Data, int32 Count)
{
	// パケットの中のRPCは、この呼び出しの中で実行される。NetConnection.cppのUNetConnection::ReceivedRawPacket。
	UNetConnection* Previous = FTrueP2PNetDriverHooks::GetReceivingConnection();
	FTrueP2PNetDriverHooks::BeginReceive(this);
	Super::ReceivedRawPacket(Data, Count);
	FTrueP2PNetDriverHooks::EndReceive(Previous);
}
