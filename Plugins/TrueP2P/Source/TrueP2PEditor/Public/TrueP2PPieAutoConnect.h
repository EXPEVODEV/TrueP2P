// PIE での自動接続。
#pragma once

#include "CoreMinimal.h"

/**
 * PIE が始まったら、立ち上がったウィンドウの番号を見て、番号0が開始し、他が番号0へ参加する。コネクターは IP。
 * リッスンするポートは、基準のポートに番号を足した値。
 */
class TRUEP2PEDITOR_API FTrueP2PPieAutoConnect
{
public:
	static void Register();
	static void Unregister();

	/** 今の PIE のウィンドウを接続する。PIE の開始通知から呼ぶ。テストからも呼べる。戻り値は接続したウィンドウの数。 */
	static int32 ConnectPlayWindows();

private:
	static void HandlePostPieStarted(bool bSimulating);
	static FDelegateHandle PostPieStartedHandle;
};
