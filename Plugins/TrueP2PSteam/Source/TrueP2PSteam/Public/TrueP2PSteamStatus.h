// Steamのソケットが使えるかの判定と、自分のSteamID、中継の状態の説明。
#pragma once

#include "CoreMinimal.h"

class TRUEP2PSTEAM_API FTrueP2PSteamStatus
{
public:
	/**
	 * Steamのソケットが使えるか。SteamSocketsのISocketSubsystemが登録され、Steamにログインしているときだけtrue。
	 * SteamSocketsはパッケージ化したゲームでだけ登録される。エディタのウィンドウや、Steamが動いていないときはfalse。falseのときは理由を返す。
	 */
	static bool IsAvailable(FString& OutReason);

	/** 自分のSteamIDの64ビット値。Steamにログインしていなければ0。 */
	static uint64 GetLocalSteamId64();

	/** Steam Datagram Relayの状態を1行にしたもの。接続できないときの原因を見るため。 */
	static FString DescribeRelay();
};
