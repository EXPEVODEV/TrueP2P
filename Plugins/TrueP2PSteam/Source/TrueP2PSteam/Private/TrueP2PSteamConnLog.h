// Steamの接続の状態の変わり目を、診断の行に出す。閉じた理由と、閉じた側が分かる。
#pragma once

#include "CoreMinimal.h"

namespace TrueP2P::SteamConnLog
{
	/** Steamの接続の状態の通知のコールバックを、まだ作っていなければ作る。SteamSocketsのコールバックとは別に、同じ通知を受ける。 */
	void Ensure();
}
