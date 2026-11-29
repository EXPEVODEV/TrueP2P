// シートごとの名前。EOSのP2Pでは、NetDriverの定義名がソケットの名前になり、名前から決まるチャンネルで受信する。
#pragma once

#include "CoreMinimal.h"

class TRUEP2PEOS_API FTrueP2PEOSSeats
{
public:
	/** シートの数。最大のピア数と同じ。 */
	static constexpr int32 NumSeats = 12;

	/**
	 * シート0から順に名前を決める。シートnはTrueP2PSeat<n>。チャンネル番号が前のシートとぶつかる名前には、末尾に _0、_1と数字を足し、
	 * ぶつからなくなった最初の名前を使う。全ピアが同じ規則で計算するので、全ピアで同じ名前になる。
	 */
	static TArray<FName> MakeSeatNames(int32 Count = NumSeats);

	/** その名前のソケットが受信するチャンネル番号。EOSのソケットと同じ計算。SocketEOS.cppのGetTypeHashをSocketNameに適用し、8ビットに切る処理。 */
	static uint8 ChannelOf(const FString& SocketName);

	/** シートごとのNetDriverの定義を、エンジンの定義の一覧へ足す。 */
	static void RegisterDefinitions();
};
