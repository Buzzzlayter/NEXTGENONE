#include "Gameplay/StateMachine/NGBuildingStateComponent.h"

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "AbilitySystem/NGAbilitySystem.h"
#include "Gameplay/Building/NGBuildBlockPickerWidget.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "HFSMLibrary.h"
#include "HFSMState.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "HAL/IConsoleManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#endif

UNGBuildingRouterStateComponent::UNGBuildingRouterStateComponent()
{
	bIsTickEnabled = true;
}

void UNGBuildingRouterStateComponent::Enter()
{
	if (auto* PC = ObservedController.Get())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::PawnChanged);
	}
	ObservedController.Reset();
	BindPawn(nullptr);

	bActive = true;
	bBuildingActive = false;
	Super::Enter();

	if (auto* PC = GetPlayerController())
	{
		ObservedController = PC;
		PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::PawnChanged);
		BindPawn(PC->GetPawn());
	}
	Route();
}

void UNGBuildingRouterStateComponent::BindPawn(APawn* NewPawn)
{
	if (auto* Prev = ObservedBuilding.Get())
	{
		Prev->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::Route);
	}
	const auto* Character = Cast<ANextgenoneCharacter>(NewPawn);
	ObservedBuilding = Character ? Character->Building.Get() : (NewPawn ? NewPawn->FindComponentByClass<UNGBuildComponent>() : nullptr);
	if (auto* Current = ObservedBuilding.Get())
	{
		Current->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::Route);
	}
}

void UNGBuildingRouterStateComponent::PawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindPawn(NewPawn);
	Route();
}

bool UNGBuildingRouterStateComponent::ShouldBeInBuildingState() const
{
	const auto* PC = GetPlayerController();
	const APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	const auto* Building = ObservedBuilding.Get();
	if (!PlayerPawn || !Building || Building->GetOwner() != PlayerPawn || !Building->IsBuilding())
	{
		return false;
	}
	if (const auto* Machine = PlayerPawn->FindComponentByClass<UNGCharacterStateMachineComponent>())
	{
		if (Machine->HasStateTag(TAG_NGDead) || Machine->HasResourceFailure())
		{
			return false;
		}
	}
	return true;
}

void UNGBuildingRouterStateComponent::Route()
{
	if (!bActive) return;

	const bool bShouldBuild = ShouldBeInBuildingState();
	if (bShouldBuild == bBuildingActive) return;

	bBuildingActive = bShouldBuild;
	const FName EventToSend = bBuildingActive ? EnterEvent : ExitEvent;
	if (!EventToSend.IsNone())
	{
		UHFSMLibrary::QueueNamedEvent(GetState(), EventToSend);
	}
}

void UNGBuildingRouterStateComponent::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bActive && bBuildingActive && !ShouldBeInBuildingState())
	{
		Route();
	}
}

void UNGBuildingRouterStateComponent::Exit(FName Event)
{
	bActive = false;
	bBuildingActive = false;
	if (auto* PC = ObservedController.Get())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::PawnChanged);
	}
	ObservedController.Reset();
	if (auto* Prev = ObservedBuilding.Get())
	{
		Prev->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::Route);
	}
	ObservedBuilding.Reset();
	Super::Exit(Event);
}

// -----------------------------------------------------------------------------
// UNGBuildingSessionStateComponent
// -----------------------------------------------------------------------------

void UNGBuildingSessionStateComponent::Enter()
{
	auto* PC = GetPlayerController();
	auto* Character = PC ? Cast<ANextgenoneCharacter>(PC->GetPawn()) : nullptr;
	SessionBuilding = Character ? Character->Building.Get() : nullptr;
	Super::Enter();
}

void UNGBuildingSessionStateComponent::Exit(FName Event)
{
	Super::Exit(Event);
	if (auto* Building = SessionBuilding.Get(); Building && Building->IsBuilding())
	{
		if (auto* Character = Cast<ANextgenoneCharacter>(Building->GetOwner()))
		{
			if (auto* ASC = Cast<UNGAbilitySystemComponent>(Character->GetAbilitySystemComponent()))
			{
				const FGameplayTag CloseTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Build.Close"), false);
				if (CloseTag.IsValid())
				{
					ASC->TryActivateAbilityByInputTag(CloseTag);
				}
			}
		}
	}
	SessionBuilding.Reset();
}

// -----------------------------------------------------------------------------
// UNGBuildBlockPickerStateComponent
// -----------------------------------------------------------------------------

UNGBuildBlockPickerStateComponent::UNGBuildBlockPickerStateComponent()
{
	WidgetClass = UNGBuildBlockPickerWidget::StaticClass();
}

void UNGBuildBlockPickerStateComponent::Enter()
{
	auto* PC = GetPlayerController();
	auto* Character = PC ? Cast<ANextgenoneCharacter>(PC->GetPawn()) : nullptr;
	Building = Character ? Character->Building.Get() : nullptr;
	CharacterInput = Character ? Character->GameplayInput.Get() : nullptr;

	if (auto* BuildComp = Building.Get())
	{
		BuildComp->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::HandleBuildStateChanged);
	}
	if (auto* InputComp = CharacterInput.Get())
	{
		InputComp->OnBuildCatalogRequested.AddUObject(this, &ThisClass::TogglePicker);
	}
}

void UNGBuildBlockPickerStateComponent::Exit(FName Event)
{
	ClosePicker();
	if (auto* BuildComp = Building.Get())
	{
		BuildComp->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::HandleBuildStateChanged);
	}
	if (auto* InputComp = CharacterInput.Get())
	{
		InputComp->OnBuildCatalogRequested.RemoveAll(this);
	}
	Building.Reset();
	CharacterInput.Reset();
}

void UNGBuildBlockPickerStateComponent::TogglePicker()
{
	if (!Building.IsValid() || !Building->IsBuilding()) return;

	if (auto* Existing = Cast<UNGBuildBlockPickerWidget>(GetWidget()); Existing && Existing->IsPickerOpen())
	{
		ClosePicker();
		return;
	}

	Super::Enter();
	if (auto* Picker = Cast<UNGBuildBlockPickerWidget>(GetWidget()))
	{
		Picker->SetHintConfig(PickerHints, HintWidgetClass);
		Picker->OnPickerClosed.BindUObject(this, &ThisClass::ClosePicker);
		Picker->OpenPicker(Building.Get());
	}
}

void UNGBuildBlockPickerStateComponent::ClosePicker()
{
	if (auto* Picker = Cast<UNGBuildBlockPickerWidget>(GetWidget()))
	{
		Picker->OnPickerClosed.Unbind();
		Picker->ClosePicker();
		Super::Exit(NAME_None);
	}
}

void UNGBuildBlockPickerStateComponent::HandleBuildStateChanged()
{
	if (!Building.IsValid() || !Building->IsBuilding())
	{
		ClosePicker();
		return;
	}
	if (auto* Picker = Cast<UNGBuildBlockPickerWidget>(GetWidget()); Picker && Picker->IsPickerOpen())
	{
		Picker->RefreshPicker();
	}
}

#if WITH_EDITOR
bool UNGBuildingRouterStateComponent::WireBuildingStateIntoGameRoot()
{
	UBlueprint* GameRootBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameRoot.FSMState_GameRoot"));
	UBlueprint* BuildingBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameBuilding.FSMState_GameBuilding"));
	if (!GameRootBP || !BuildingBP || !BuildingBP->GeneratedClass) return false;

	UEdGraph* EventGraph = nullptr;
	for (UEdGraph* Graph : GameRootBP->UbergraphPages)
	{
		if (Graph && Graph->GetFName() == TEXT("EventGraph"))
		{
			EventGraph = Graph;
			break;
		}
	}
	if (!EventGraph) return false;

	UClass* GCFSMStateNodeClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/GCFSMEditor.GCFSMStateNode"));
	if (!GCFSMStateNodeClass) return false;

	UEdGraphNode* RuntimeNode = nullptr;
	UEdGraphNode* KnotBackNode = nullptr;
	UEdGraphNode* ExistingBuildNode = nullptr;

	for (UEdGraphNode* Node : EventGraph->Nodes)
	{
		if (!Node) continue;
		if (Node->GetName() == TEXT("K2Node_Knot_2"))
		{
			KnotBackNode = Node;
		}
		if (Node->IsA(GCFSMStateNodeClass))
		{
			if (UEdGraphPin* ImplPin = Node->FindPin(TEXT("ImplementationClass"), EGPD_Input))
			{
				if (ImplPin->DefaultObject && ImplPin->DefaultObject->GetPathName().Contains(TEXT("FSMState_GameRuntime")))
				{
					RuntimeNode = Node;
				}
				else if (ImplPin->DefaultObject == BuildingBP->GeneratedClass)
				{
					ExistingBuildNode = Node;
				}
			}
		}
	}
	if (!RuntimeNode || !KnotBackNode) return false;

	auto EnsureTransitionEvent = [](UEdGraphNode* Node, const FName EventName)
	{
		if (FArrayProperty* ArrProp = FindFProperty<FArrayProperty>(Node->GetClass(), TEXT("transitionEvents")))
		{
			FScriptArrayHelper Helper(ArrProp, ArrProp->ContainerPtrToValuePtr<void>(Node));
			FNameProperty* InnerProp = CastField<FNameProperty>(ArrProp->Inner);
			if (InnerProp)
			{
				bool bFound = false;
				for (int32 i = 0; i < Helper.Num(); ++i)
				{
					if (InnerProp->GetPropertyValue(Helper.GetRawPtr(i)) == EventName)
					{
						bFound = true;
						break;
					}
				}
				if (!bFound)
				{
					const int32 Idx = Helper.AddValue();
					InnerProp->SetPropertyValue(Helper.GetRawPtr(Idx), EventName);
					Node->ReconstructNode();
				}
			}
		}
	};

	EventGraph->Modify();
	RuntimeNode->Modify();
	KnotBackNode->Modify();

	EnsureTransitionEvent(RuntimeNode, TEXT("Building"));

	UEdGraphNode* BuildNode = ExistingBuildNode;
	if (!BuildNode)
	{
		BuildNode = NewObject<UEdGraphNode>(EventGraph, GCFSMStateNodeClass, NAME_None, RF_Transactional);
		EventGraph->AddNode(BuildNode, false, false);
		BuildNode->CreateNewGuid();
		BuildNode->NodePosX = 1136;
		BuildNode->NodePosY = 1440;
		BuildNode->PostPlacedNewNode();
		BuildNode->AllocateDefaultPins();
	}

	BuildNode->Modify();
	EnsureTransitionEvent(BuildNode, TEXT("Back"));
	if (UEdGraphPin* ImplPin = BuildNode->FindPin(TEXT("ImplementationClass"), EGPD_Input))
	{
		ImplPin->DefaultObject = BuildingBP->GeneratedClass;
		BuildNode->PinDefaultValueChanged(ImplPin);
	}

	UEdGraphPin* RuntimeOutPin = RuntimeNode->FindPin(TEXT("Building"), EGPD_Output);
	UEdGraphPin* BuildInPin = BuildNode->FindPin(TEXT("execute"), EGPD_Input);
	UEdGraphPin* BuildBackPin = BuildNode->FindPin(TEXT("Back"), EGPD_Output);
	UEdGraphPin* KnotInPin = nullptr;
	for (UEdGraphPin* Pin : KnotBackNode->Pins)
	{
		if (Pin && Pin->Direction == EGPD_Input)
		{
			KnotInPin = Pin;
			break;
		}
	}

	if (!RuntimeOutPin || !BuildInPin || !BuildBackPin || !KnotInPin) return false;

	if (!RuntimeOutPin->LinkedTo.Contains(BuildInPin))
	{
		RuntimeOutPin->MakeLinkTo(BuildInPin);
	}
	if (!BuildBackPin->LinkedTo.Contains(KnotInPin))
	{
		BuildBackPin->MakeLinkTo(KnotInPin);
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(GameRootBP);
	FKismetEditorUtilities::CompileBlueprint(GameRootBP);
	GameRootBP->MarkPackageDirty();
	return true;
}

static FAutoConsoleCommand GNGWireBuildingGameRootCmd(
	TEXT("NG.WireBuildingGameRoot"),
	TEXT("Wires FSMState_GameBuilding into FSMState_GameRoot GCFSM EventGraph."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		const bool bOk = UNGBuildingRouterStateComponent::WireBuildingStateIntoGameRoot();
		UE_LOG(LogTemp, Display, TEXT("NG.WireBuildingGameRoot: %s"), bOk ? TEXT("SUCCESS") : TEXT("FAILED"));
	}));
#endif
