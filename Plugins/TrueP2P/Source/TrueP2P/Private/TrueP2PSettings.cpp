#include "TrueP2PSettings.h"

#include "GameFramework/Actor.h"

namespace TrueP2P::SettingsRange
{
	struct FTrueP2PFloatRange
	{
		const TCHAR* Name;
		float UTrueP2PSettings::* Field;
		float Min;
		float Max;
		float Default;
	};

	struct FTrueP2PIntRange
	{
		const TCHAR* Name;
		int32 UTrueP2PSettings::* Field;
		int32 Min;
		int32 Max;
		int32 Default;
	};

	// 範囲とデフォルト。
	static const FTrueP2PIntRange IntRanges[] = {
		{ TEXT("MaxPlayers"), &UTrueP2PSettings::MaxPlayers, 2, 12, 12 },
		{ TEXT("IpBasePort"), &UTrueP2PSettings::IpBasePort, 1024, 65519, 7790 },
		{ TEXT("IntegrityThreshold"), &UTrueP2PSettings::IntegrityThreshold, 2, 100, 5 },
	};

	static const FTrueP2PFloatRange FloatRanges[] = {
		{ TEXT("JoinTimeoutSeconds"), &UTrueP2PSettings::JoinTimeoutSeconds, 5.0f, 120.0f, 20.0f },
		{ TEXT("PeerTimeoutSeconds"), &UTrueP2PSettings::PeerTimeoutSeconds, 1.0f, 30.0f, 4.0f },
		{ TEXT("PartitionGraceSeconds"), &UTrueP2PSettings::PartitionGraceSeconds, 0.5f, 10.0f, 2.0f },
		{ TEXT("TimeSyncIntervalSeconds"), &UTrueP2PSettings::TimeSyncIntervalSeconds, 0.5f, 30.0f, 2.0f },
		{ TEXT("IntegrityGraceSeconds"), &UTrueP2PSettings::IntegrityGraceSeconds, 0.0f, 600.0f, 60.0f },
		{ TEXT("IntegrityAnswerSeconds"), &UTrueP2PSettings::IntegrityAnswerSeconds, 1.0f, 10.0f, 2.0f },
		{ TEXT("IntegrityInquiryIntervalSeconds"), &UTrueP2PSettings::IntegrityInquiryIntervalSeconds, 5.0f, 600.0f, 30.0f },
		{ TEXT("IntegrityValueIntervalSeconds"), &UTrueP2PSettings::IntegrityValueIntervalSeconds, 1.0f, 60.0f, 5.0f },
	};
}

UTrueP2PSettings::UTrueP2PSettings(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TArray<FTrueP2PError> UTrueP2PSettings::ValidateAndReset()
{
	using namespace TrueP2P::SettingsRange;
	TArray<FTrueP2PError> Errors;
	for (const FTrueP2PIntRange& Range : IntRanges)
	{
		int32& Value = this->*Range.Field;
		if (Value < Range.Min || Value > Range.Max)
		{
			Errors.Add(FTrueP2PError::Make(ETrueP2PError::SettingOutOfRange, FTrueP2PPeerId(), FString::Printf(TEXT("%s=%d range %d..%d"), Range.Name, Value, Range.Min, Range.Max)));
			Value = Range.Default;
		}
	}
	for (const FTrueP2PFloatRange& Range : FloatRanges)
	{
		float& Value = this->*Range.Field;
		if (!(Value >= Range.Min && Value <= Range.Max))
		{
			Errors.Add(FTrueP2PError::Make(ETrueP2PError::SettingOutOfRange, FTrueP2PPeerId(), FString::Printf(TEXT("%s=%.2f range %.2f..%.2f"), Range.Name, Value, Range.Min, Range.Max)));
			Value = Range.Default;
		}
	}
	return Errors;
}

ETrueP2PDepartedActorPolicy UTrueP2PSettings::GetDepartedActorPolicyFor(const UClass* Class) const
{
	for (const UClass* Current = Class; Current; Current = Current->GetSuperClass())
	{
		if (const ETrueP2PDepartedActorPolicy* Override = DepartedActorPolicyOverrides.Find(TSoftClassPtr<AActor>(Current)))
		{
			return *Override;
		}
	}
	return DepartedActorPolicy;
}
