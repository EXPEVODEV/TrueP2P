// プロジェクト設定。範囲の外の値は、起動時にSettingOutOfRangeを出してデフォルトに戻す。
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TrueP2PError.h"
#include "TrueP2PSettings.generated.h"

/** 離脱したピアのActorの扱い。 */
UENUM(BlueprintType)
enum class ETrueP2PDepartedActorPolicy : uint8
{
	/** 全ピアのローカルで破棄する。 */
	Destroy,
	/** 代表ピアのActorとして続ける。 */
	RepresentativeTakesOver,
};

UCLASS(config = Game, defaultconfig, meta = (DisplayName = "TrueP2P"))
class TRUEP2P_API UTrueP2PSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTrueP2PSettings(const FObjectInitializer& ObjectInitializer);

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P", meta = (ClampMin = "2", ClampMax = "12", ToolTip = "Maximum number of peers in a session."))
	int32 MaxPlayers = 12;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P", meta = (ClampMin = "1024", ClampMax = "65519", ToolTip = "First listen port for the IP connector."))
	int32 IpBasePort = 7790;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P", meta = (ClampMin = "5", ClampMax = "120", ToolTip = "Seconds to connect to every peer when joining."))
	float JoinTimeoutSeconds = 20.0f;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P", meta = (ClampMin = "1", ClampMax = "30", ToolTip = "Seconds without receiving before a peer is treated as unreachable."))
	float PeerTimeoutSeconds = 4.0f;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Client to Client", meta = (ClampMin = "0.5", ClampMax = "10", ToolTip = "Seconds to collect reports before deciding a partition."))
	float PartitionGraceSeconds = 2.0f;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P", meta = (ClampMin = "0.5", ClampMax = "30", ToolTip = "Seconds between shared time requests."))
	float TimeSyncIntervalSeconds = 2.0f;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Client to Client", meta = (ToolTip = "What happens to the actors of a peer who left."))
	ETrueP2PDepartedActorPolicy DepartedActorPolicy = ETrueP2PDepartedActorPolicy::Destroy;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Client to Client", meta = (ToolTip = "Per class overrides of the departed actor policy."))
	TMap<TSoftClassPtr<AActor>, ETrueP2PDepartedActorPolicy> DepartedActorPolicyOverrides;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Integrity", meta = (ClampMin = "2", ClampMax = "100", ToolTip = "Consecutive violations before an inquiry."))
	int32 IntegrityThreshold = 5;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Integrity", meta = (ClampMin = "0", ClampMax = "600", ToolTip = "Seconds after joining during which violations are not counted."))
	float IntegrityGraceSeconds = 60.0f;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Integrity", meta = (ClampMin = "1", ClampMax = "10", ToolTip = "Seconds to collect answers to an inquiry."))
	float IntegrityAnswerSeconds = 2.0f;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Integrity", meta = (ClampMin = "5", ClampMax = "600", ToolTip = "Minimum seconds between inquiries on the same peer and kind."))
	float IntegrityInquiryIntervalSeconds = 30.0f;

	UPROPERTY(config, EditAnywhere, Category = "TrueP2P|Integrity", meta = (ClampMin = "1", ClampMax = "60", ToolTip = "Seconds between integrity value comparisons."))
	float IntegrityValueIntervalSeconds = 5.0f;

	/** 範囲の外の値をデフォルトに戻し、戻した項目ごとの失敗を返す。 */
	TArray<FTrueP2PError> ValidateAndReset();

	/** その種類のActorのオーナーが離脱したときの扱い。 */
	ETrueP2PDepartedActorPolicy GetDepartedActorPolicyFor(const UClass* Class) const;
};
