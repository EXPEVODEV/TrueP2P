// ピアのID。最初の1ピアが0で、参加の順に代表ピアが1ずつ増やして割り当てる。離脱したピアの番号は再利用しない。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PPeerId.generated.h"

/** ピアのID。中身は32ビットの整数1つ。無効なIDは-1。 */
USTRUCT(BlueprintType)
struct TRUEP2PCORE_API FTrueP2PPeerId
{
	GENERATED_BODY()

	/** IDの値。無効なIDは-1。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Peer id value. -1 means invalid."))
	int32 Value = InvalidValue;

	static constexpr int32 InvalidValue = -1;

	FTrueP2PPeerId() = default;

	explicit FTrueP2PPeerId(int32 InValue)
		: Value(InValue)
	{
	}

	static FTrueP2PPeerId Invalid() { return FTrueP2PPeerId(); }

	bool IsValid() const { return Value >= 0; }

	bool operator==(const FTrueP2PPeerId& Other) const { return Value == Other.Value; }
	bool operator!=(const FTrueP2PPeerId& Other) const { return Value != Other.Value; }
	bool operator<(const FTrueP2PPeerId& Other) const { return Value < Other.Value; }

	friend uint32 GetTypeHash(const FTrueP2PPeerId& Id) { return ::GetTypeHash(Id.Value); }

	FString ToString() const { return FString::FromInt(Value); }
};
