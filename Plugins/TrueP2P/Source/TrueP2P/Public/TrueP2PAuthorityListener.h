// オーナーが替わったことをActorが知るインターフェース。使うActorだけが実装する。
#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TrueP2PAuthorityListener.generated.h"

UINTERFACE(BlueprintType, Blueprintable, meta = (DisplayName = "TrueP2P Authority Listener"))
class TRUEP2P_API UTrueP2PAuthorityListener : public UInterface
{
	GENERATED_BODY()
};

class TRUEP2P_API ITrueP2PAuthorityListener
{
	GENERATED_BODY()

public:
	/** オーナーが替わった。新しいオーナーのピアで、NetRoleを上げた直後に真で呼ばれる。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "TrueP2P", meta = (ToolTip = "Called on the new owner right after it takes authority."))
	void OnAuthorityChanged(bool bHasAuthority);

	/** デフォルトは何もしない。宣言しておくと、UHTが空の本体を作らない。 */
	virtual void OnAuthorityChanged_Implementation(bool bHasAuthority);
};
