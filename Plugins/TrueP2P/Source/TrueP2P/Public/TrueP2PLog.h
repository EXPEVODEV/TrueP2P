// ログのカテゴリーと、決まった名前の行を出す関数。
// 自動テストはTRUEP2P_で始まる行で合否を決める。名前は一度決めたら変えない。
#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"
#include "TrueP2PError.h"

TRUEP2P_API DECLARE_LOG_CATEGORY_EXTERN(LogTrueP2P, Log, All);

namespace TrueP2P
{
	/**
	 * 失敗をTRUEP2P_ERRORの1行で出す。
	 * セッションが続けられないか参加が失敗したものはError、相手のピアやネットワークのせいで何かを捨てたものはWarning。
	 */
	TRUEP2P_API void LogError(const FTrueP2PError& Error);
}
