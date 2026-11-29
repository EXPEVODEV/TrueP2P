#include "TrueP2PEOSSeats.h"

#include "Engine/Engine.h"
#include "TrueP2PEOSNetDriver.h"

TArray<FName> FTrueP2PEOSSeats::MakeSeatNames(int32 Count)
{
	TArray<FName> Names;
	TSet<uint8> UsedChannels;
	for (int32 Seat = 0; Seat < Count; ++Seat)
	{
		const FString Base = FString::Printf(TEXT("TrueP2PSeat%d"), Seat);
		FString Name = Base;
		// 8ビットの番号は256通りなので、12個なら必ずぶつからない名前が見つかる。
		for (int32 Suffix = 0; UsedChannels.Contains(ChannelOf(Name)); ++Suffix)
		{
			Name = FString::Printf(TEXT("%s_%d"), *Base, Suffix);
		}
		UsedChannels.Add(ChannelOf(Name));
		Names.Add(FName(*Name));
	}
	return Names;
}

uint8 FTrueP2PEOSSeats::ChannelOf(const FString& SocketName)
{
	return static_cast<uint8>(GetTypeHash(SocketName));
}

void FTrueP2PEOSSeats::RegisterDefinitions()
{
	check(GEngine);
	const FName DriverClassName(*UTrueP2PEOSNetDriver::StaticClass()->GetPathName());
	for (const FName& Name : MakeSeatNames())
	{
		const bool bExists = GEngine->NetDriverDefinitions.ContainsByPredicate([Name](const FNetDriverDefinition& Each) { return Each.DefName == Name; });
		if (!bExists)
		{
			FNetDriverDefinition Definition;
			Definition.DefName = Name;
			Definition.DriverClassName = DriverClassName;
			Definition.DriverClassNameFallback = DriverClassName;
			GEngine->NetDriverDefinitions.Add(Definition);
		}
	}
}
