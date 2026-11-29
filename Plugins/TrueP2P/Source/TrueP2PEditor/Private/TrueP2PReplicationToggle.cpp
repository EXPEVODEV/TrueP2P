#include "TrueP2PReplicationToggle.h"

#include "Engine/Blueprint.h"
#include "GameFramework/Actor.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "Styling/AppStyle.h"
#include "TrueP2PSubsystem.h"

#define LOCTEXT_NAMESPACE "TrueP2PReplicationToggle" // TRUEP2P-ALLOW: 6.name UEのローカライズの仕組みが決めた名前

FDelegateHandle FTrueP2PReplicationToggle::RowExtensionHandle;

namespace TrueP2P::ReplicationToggle
{
	/** 行を足す対象のプロパティ。AActor の bReplicates。 */
	const FName ReplicatesName(TEXT("bReplicates"));

	static TArray<UObject*> OuterObjects(const TWeakPtr<IPropertyHandle>& WeakHandle)
	{
		TArray<UObject*> Objects;
		if (const TSharedPtr<IPropertyHandle> Handle = WeakHandle.Pin())
		{
			Handle->GetOuterObjects(Objects);
		}
		return Objects;
	}

	static bool AllEnabled(const TArray<UObject*>& Objects)
	{
		return Objects.Num() > 0 && Objects.FindByPredicate([](const UObject* Object) { return !FTrueP2PReplicationToggle::IsEnabled(Object); }) == nullptr;
	}

	static bool AllReplicated(const TArray<UObject*>& Objects)
	{
		// Replicates がオフのときは操作できない見た目にする。
		return Objects.Num() > 0 && Objects.FindByPredicate([](const UObject* Object) { const AActor* Actor = Cast<AActor>(Object); return !Actor || !Actor->GetIsReplicated(); }) == nullptr;
	}
}

void FTrueP2PReplicationToggle::Register()
{
	FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	RowExtensionHandle = PropertyModule.GetGlobalRowExtensionDelegate().AddStatic(&FTrueP2PReplicationToggle::HandleRowExtension);
}

void FTrueP2PReplicationToggle::Unregister()
{
	if (FPropertyEditorModule* PropertyModule = FModuleManager::GetModulePtr<FPropertyEditorModule>(TEXT("PropertyEditor")))
	{
		PropertyModule->GetGlobalRowExtensionDelegate().Remove(RowExtensionHandle);
	}
}

bool FTrueP2PReplicationToggle::IsEnabled(const UObject* Object)
{
	const AActor* Actor = Cast<AActor>(Object);
	return Actor && !Actor->ActorHasTag(UTrueP2PSubsystem::OffTag);
}

void FTrueP2PReplicationToggle::SetEnabled(const TArray<UObject*>& Objects, bool bEnabled)
{
	for (UObject* Object : Objects)
	{
		AActor* Actor = Cast<AActor>(Object);
		if (!Actor)
		{
			continue;
		}
		Actor->Modify();
		if (bEnabled)
		{
			Actor->Tags.Remove(UTrueP2PSubsystem::OffTag);
		}
		else
		{
			Actor->Tags.AddUnique(UTrueP2PSubsystem::OffTag);
		}
		UBlueprint* Blueprint = Actor->HasAnyFlags(RF_ClassDefaultObject) ? Cast<UBlueprint>(Actor->GetClass()->ClassGeneratedBy) : nullptr;
		if (Blueprint)
		{
			FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
		}
		Actor->MarkPackageDirty();
	}
}

void FTrueP2PReplicationToggle::HandleRowExtension(const FOnGenerateGlobalRowExtensionArgs& Args, TArray<FPropertyRowExtensionButton>& OutExtensions)
{
	using namespace TrueP2P::ReplicationToggle;
	const FProperty* Property = Args.PropertyHandle.IsValid() ? Args.PropertyHandle->GetProperty() : nullptr;
	if (!Property || Property->GetFName() != ReplicatesName || Property->GetOwnerClass() != AActor::StaticClass())
	{
		return;
	}
	const TWeakPtr<IPropertyHandle> WeakHandle = Args.PropertyHandle;
	FPropertyRowExtensionButton& Button = OutExtensions.AddDefaulted_GetRef();
	Button.Label = LOCTEXT("Label", "TrueP2P Replication");
	Button.ToolTip = LOCTEXT("ToolTip", "Replicates this actor through TrueP2P. Turn off to keep it local to each peer. Saved as the TrueP2P.Off tag.");
	Button.Icon = TAttribute<FSlateIcon>::CreateLambda([WeakHandle]()
	{
		return FSlateIcon(FAppStyle::GetAppStyleSetName(), AllEnabled(OuterObjects(WeakHandle)) ? "Icons.Check" : "Icons.X");
	});
	Button.UIAction = FUIAction(
		FExecuteAction::CreateLambda([WeakHandle]() { const TArray<UObject*> Objects = OuterObjects(WeakHandle); SetEnabled(Objects, !AllEnabled(Objects)); }),
		FCanExecuteAction::CreateLambda([WeakHandle]() { return AllReplicated(OuterObjects(WeakHandle)); }));
}

#undef LOCTEXT_NAMESPACE
