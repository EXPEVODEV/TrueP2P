// Steamのコネクターの診断の行。ShippingビルドはUE_LOGが消えるので、ゲームがこの通知を受けて自分の報告へ書けるようにする。
// 行は「項目=値」を空白で並べた形。ログにはTRUEP2P_STEAMの頭を付けて出す。
#pragma once

#include "CoreMinimal.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FTrueP2PSteamOnDiag, const FString& /*Fields*/);

class TRUEP2PSTEAM_API FTrueP2PSteamDiag
{
public:
	/** 診断の行を受けるデリゲート。ゲームが登録する。 */
	static FTrueP2PSteamOnDiag& OnLine();

	/** 診断の行を1つ出す。ログへ書き、登録されたデリゲートへ渡す。 */
	static void Emit(const FString& Fields);
};
