#include "TrueP2PSteamDiag.h"

#include "TrueP2PLog.h"

FTrueP2PSteamOnDiag& FTrueP2PSteamDiag::OnLine()
{
	static FTrueP2PSteamOnDiag Delegate;
	return Delegate;
}

void FTrueP2PSteamDiag::Emit(const FString& Fields)
{
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_STEAM %s"), *Fields);
	OnLine().Broadcast(Fields);
}
