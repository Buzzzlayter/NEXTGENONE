#include "Gameplay/StateMachine/NGBuildingStateComponent.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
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
#include "K2Node_Event.h"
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
// UNGBuildingSubstateRouterComponent
// -----------------------------------------------------------------------------

void UNGBuildingSubstateRouterComponent::Enter()
{
	auto* PC = GetPlayerController();
	auto* Character = PC ? Cast<ANextgenoneCharacter>(PC->GetPawn()) : nullptr;
	Building = Character ? Character->Building.Get() : nullptr;
	CharacterInput = Character ? Character->GameplayInput.Get() : nullptr;
	bLastDemolishMode = Building.IsValid() && Building->IsDemolishMode();

	if (auto* BuildComp = Building.Get())
	{
		BuildComp->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::HandleBuildStateChanged);
	}
	if (auto* InputComp = CharacterInput.Get())
	{
		InputComp->OnBuildCatalogRequested.AddUObject(this, &ThisClass::HandleCatalogRequested);
	}
	Super::Enter();
}

void UNGBuildingSubstateRouterComponent::Exit(FName Event)
{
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
	Super::Exit(Event);
}

void UNGBuildingSubstateRouterComponent::HandleCatalogRequested()
{
	if (!Building.IsValid() || !Building->IsBuilding()) return;
	if (!OpenPickerEvent.IsNone())
	{
		UHFSMLibrary::QueueNamedEvent(GetState(), OpenPickerEvent);
	}
}

void UNGBuildingSubstateRouterComponent::HandleBuildStateChanged()
{
	if (!Building.IsValid() || !Building->IsBuilding()) return;
	const bool bDemolish = Building->IsDemolishMode();
	if (bDemolish == bLastDemolishMode) return;
	bLastDemolishMode = bDemolish;
	const FName EventToSend = bDemolish ? DemolishEvent : BuildEvent;
	if (!EventToSend.IsNone())
	{
		UHFSMLibrary::QueueNamedEvent(GetState(), EventToSend);
	}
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
	bClosingFromExit = false;
	auto* PC = GetPlayerController();
	auto* Character = PC ? Cast<ANextgenoneCharacter>(PC->GetPawn()) : nullptr;
	Building = Character ? Character->Building.Get() : nullptr;

	Super::Enter();
	if (auto* Picker = Cast<UNGBuildBlockPickerWidget>(GetWidget()))
	{
		Picker->SetHintConfig(PickerHints, HintWidgetClass);
		Picker->OnPickerClosed.BindUObject(this, &ThisClass::HandlePickerClosed);
		if (Building.IsValid())
		{
			Building->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::HandleBuildStateChanged);
			Picker->OpenPicker(Building.Get());
		}
	}
}

void UNGBuildBlockPickerStateComponent::Exit(FName Event)
{
	bClosingFromExit = true;
	if (auto* BuildComp = Building.Get())
	{
		BuildComp->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::HandleBuildStateChanged);
	}
	if (auto* Picker = Cast<UNGBuildBlockPickerWidget>(GetWidget()))
	{
		Picker->OnPickerClosed.Unbind();
		Picker->ClosePicker();
	}
	Building.Reset();
	Super::Exit(Event);
	bClosingFromExit = false;
}

void UNGBuildBlockPickerStateComponent::HandlePickerClosed()
{
	if (bClosingFromExit) return;
	const bool bDemolish = Building.IsValid() && Building->IsDemolishMode();
	const FName EventToSend = (bDemolish && !DemolishEvent.IsNone()) ? DemolishEvent : CloseEvent;
	if (!EventToSend.IsNone())
	{
		UHFSMLibrary::QueueNamedEvent(GetState(), EventToSend);
	}
}

void UNGBuildBlockPickerStateComponent::HandleBuildStateChanged()
{
	if (auto* Picker = Cast<UNGBuildBlockPickerWidget>(GetWidget()); Picker && Picker->IsPickerOpen())
	{
		Picker->RefreshPicker();
	}
}

#if WITH_EDITOR
namespace
{
	void SetTransitionEvents(UEdGraphNode* Node, const TArray<FName>& Events)
	{
		if (FArrayProperty* ArrProp = FindFProperty<FArrayProperty>(Node->GetClass(), TEXT("transitionEvents")))
		{
			FScriptArrayHelper Helper(ArrProp, ArrProp->ContainerPtrToValuePtr<void>(Node));
			if (FNameProperty* InnerProp = CastField<FNameProperty>(ArrProp->Inner))
			{
				Helper.EmptyValues();
				for (const FName& Ev : Events)
				{
					const int32 Idx = Helper.AddValue();
					InnerProp->SetPropertyValue(Helper.GetRawPtr(Idx), Ev);
				}
				Node->ReconstructNode();
			}
		}
	}

	UEdGraphNode* CreateStateNode(UEdGraph* Graph, UClass* StateNodeClass, UClass* ImplClass, const TArray<FName>& Events, int32 X, int32 Y)
	{
		UEdGraphNode* Node = NewObject<UEdGraphNode>(Graph, StateNodeClass, NAME_None, RF_Transactional);
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->NodePosX = X;
		Node->NodePosY = Y;
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		SetTransitionEvents(Node, Events);
		if (UEdGraphPin* ImplPin = Node->FindPin(TEXT("ImplementationClass"), EGPD_Input))
		{
			ImplPin->DefaultObject = ImplClass;
			Node->PinDefaultValueChanged(ImplPin);
		}
		return Node;
	}
}

bool UNGBuildingRouterStateComponent::WireBuildingStateIntoGameRoot()
{
	UBlueprint* GameRootBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameRoot.FSMState_GameRoot"));
	UBlueprint* BuildingBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameBuilding.FSMState_GameBuilding"));
	if (!GameRootBP || !BuildingBP || !BuildingBP->GeneratedClass) return false;

	UEdGraph* EventGraph = nullptr;
	for (UEdGraph* Graph : GameRootBP->UbergraphPages)
	{
		if (Graph && Graph->GetFName() == TEXT("EventGraph")) { EventGraph = Graph; break; }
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
		if (Node->GetName() == TEXT("K2Node_Knot_2")) KnotBackNode = Node;
		if (Node->IsA(GCFSMStateNodeClass))
		{
			if (UEdGraphPin* ImplPin = Node->FindPin(TEXT("ImplementationClass"), EGPD_Input))
			{
				if (ImplPin->DefaultObject && ImplPin->DefaultObject->GetPathName().Contains(TEXT("FSMState_GameRuntime")))
					RuntimeNode = Node;
				else if (ImplPin->DefaultObject == BuildingBP->GeneratedClass)
					ExistingBuildNode = Node;
			}
		}
	}
	if (!RuntimeNode || !KnotBackNode) return false;

	EventGraph->Modify();
	RuntimeNode->Modify();
	KnotBackNode->Modify();

	if (FArrayProperty* ArrProp = FindFProperty<FArrayProperty>(RuntimeNode->GetClass(), TEXT("transitionEvents")))
	{
		FScriptArrayHelper Helper(ArrProp, ArrProp->ContainerPtrToValuePtr<void>(RuntimeNode));
		if (FNameProperty* InnerProp = CastField<FNameProperty>(ArrProp->Inner))
		{
			bool bHasBuilding = false;
			for (int32 i = 0; i < Helper.Num(); ++i)
			{
				if (InnerProp->GetPropertyValue(Helper.GetRawPtr(i)) == TEXT("Building")) { bHasBuilding = true; break; }
			}
			if (!bHasBuilding)
			{
				const int32 Idx = Helper.AddValue();
				InnerProp->SetPropertyValue(Helper.GetRawPtr(Idx), TEXT("Building"));
				RuntimeNode->ReconstructNode();
			}
		}
	}

	UEdGraphNode* BuildNode = ExistingBuildNode;
	if (!BuildNode)
	{
		BuildNode = CreateStateNode(EventGraph, GCFSMStateNodeClass, BuildingBP->GeneratedClass, {TEXT("Back")}, 1136, 1440);
	}
	else
	{
		BuildNode->Modify();
		SetTransitionEvents(BuildNode, {TEXT("Back")});
	}

	UEdGraphPin* RuntimeOutPin = RuntimeNode->FindPin(TEXT("Building"), EGPD_Output);
	UEdGraphPin* BuildInPin = BuildNode->FindPin(TEXT("execute"), EGPD_Input);
	UEdGraphPin* BuildBackPin = BuildNode->FindPin(TEXT("Back"), EGPD_Output);
	UEdGraphPin* KnotInPin = nullptr;
	for (UEdGraphPin* Pin : KnotBackNode->Pins)
	{
		if (Pin && Pin->Direction == EGPD_Input) { KnotInPin = Pin; break; }
	}
	if (!RuntimeOutPin || !BuildInPin || !BuildBackPin || !KnotInPin) return false;

	if (!RuntimeOutPin->LinkedTo.Contains(BuildInPin)) RuntimeOutPin->MakeLinkTo(BuildInPin);
	if (!BuildBackPin->LinkedTo.Contains(KnotInPin)) BuildBackPin->MakeLinkTo(KnotInPin);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(GameRootBP);
	FKismetEditorUtilities::CompileBlueprint(GameRootBP);
	GameRootBP->MarkPackageDirty();
	return true;
}

bool UNGBuildingRouterStateComponent::WireBuildingSubStates()
{
	UBlueprint* BuildingBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameBuilding.FSMState_GameBuilding"));
	UBlueprint* ActiveBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameBuildActive.FSMState_GameBuildActive"));
	UBlueprint* PickerBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameBuildPicker.FSMState_GameBuildPicker"));
	UBlueprint* DemolishBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Gameplay/UI/States/FSMState_GameBuildDemolish.FSMState_GameBuildDemolish"));
	if (!BuildingBP || !ActiveBP || !PickerBP || !DemolishBP) return false;
	if (!ActiveBP->GeneratedClass || !PickerBP->GeneratedClass || !DemolishBP->GeneratedClass) return false;

	UEdGraph* EventGraph = nullptr;
	for (UEdGraph* Graph : BuildingBP->UbergraphPages)
	{
		if (Graph && Graph->GetFName() == TEXT("EventGraph")) { EventGraph = Graph; break; }
	}
	if (!EventGraph) return false;

	UClass* LaunchNodeClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/GCFSMEditor.GCFSMLaunchNode"));
	UClass* StartNodeClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/GCFSMEditor.GCFSMStartNode"));
	UClass* StateNodeClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/GCFSMEditor.GCFSMStateNode"));
	if (!LaunchNodeClass || !StartNodeClass || !StateNodeClass) return false;

	EventGraph->Modify();

	// Remove any previous GCFSM nodes to rebuild cleanly and idempotently
	TArray<UEdGraphNode*> ToRemove;
	UEdGraphNode* OnEnterNode = nullptr;
	for (UEdGraphNode* Node : EventGraph->Nodes)
	{
		if (!Node) continue;
		if (Node->IsA(LaunchNodeClass) || Node->IsA(StartNodeClass) || Node->IsA(StateNodeClass))
		{
			ToRemove.Add(Node);
		}
		else if (Node->GetName().Contains(TEXT("Event")) && Node->FindPin(TEXT("then"), EGPD_Output))
		{
			if (Node->GetNodeTitle(ENodeTitleType::ListView).ToString().Contains(TEXT("OnEnter")))
			{
				OnEnterNode = Node;
			}
		}
	}
	for (UEdGraphNode* Node : ToRemove)
	{
		EventGraph->RemoveNode(Node);
	}

	// Ensure OnEnter event exists
	if (!OnEnterNode)
	{
		if (UClass* GCFSMStateClass = LoadClass<UObject>(nullptr, TEXT("/Script/GCFSM.GCFSMState")))
		{
			int32 PosY = 0;
			OnEnterNode = FKismetEditorUtilities::AddDefaultEventNode(BuildingBP, EventGraph, TEXT("OnEnter"), GCFSMStateClass, PosY);
			if (OnEnterNode) { OnEnterNode->NodePosX = 128; OnEnterNode->NodePosY = 0; }
		}
	}
	if (!OnEnterNode) return false;

	// Create GCFSMStartNode
	UEdGraphNode* StartNode = NewObject<UEdGraphNode>(EventGraph, StartNodeClass, NAME_None, RF_Transactional);
	EventGraph->AddNode(StartNode, false, false);
	StartNode->CreateNewGuid();
	StartNode->NodePosX = 128;
	StartNode->NodePosY = 384;
	StartNode->AllocateDefaultPins();
	StartNode->PostPlacedNewNode();
	if (FNameProperty* NameProp = FindFProperty<FNameProperty>(StartNodeClass, TEXT("CustomFunctionName")))
	{
		NameProp->SetPropertyValue_InContainer(StartNode, TEXT("GCFSM_FSM_Building"));
	}

	// Create GCFSMLaunchNode linked to OnEnter and StartNode
	UEdGraphNode* LaunchNode = NewObject<UEdGraphNode>(EventGraph, LaunchNodeClass, NAME_None, RF_Transactional);
	EventGraph->AddNode(LaunchNode, false, false);
	LaunchNode->CreateNewGuid();
	LaunchNode->NodePosX = 384;
	LaunchNode->NodePosY = 0;
	LaunchNode->AllocateDefaultPins();
	LaunchNode->PostPlacedNewNode();
	if (FStructProperty* GuidProp = FindFProperty<FStructProperty>(LaunchNodeClass, TEXT("fsmNodeGuid")))
	{
		*GuidProp->ContainerPtrToValuePtr<FGuid>(LaunchNode) = StartNode->NodeGuid;
	}
	if (UEdGraphPin* FsmPin = LaunchNode->FindPin(TEXT("FSM"), EGPD_Input))
	{
		FsmPin->DefaultValue = TEXT("Building");
		LaunchNode->PinDefaultValueChanged(FsmPin);
	}
	if (UEdGraphPin* EnterThen = OnEnterNode->FindPin(TEXT("then"), EGPD_Output))
	{
		if (UEdGraphPin* LaunchExec = LaunchNode->FindPin(TEXT("execute"), EGPD_Input))
		{
			EnterThen->MakeLinkTo(LaunchExec);
		}
	}

	// Create the 3 separated Building sub-states
	UEdGraphNode* ActiveNode = CreateStateNode(EventGraph, StateNodeClass, ActiveBP->GeneratedClass, {TEXT("OpenPicker"), TEXT("Demolish")}, 420, 384);
	UEdGraphNode* PickerNode = CreateStateNode(EventGraph, StateNodeClass, PickerBP->GeneratedClass, {TEXT("ClosePicker"), TEXT("Back"), TEXT("Demolish")}, 820, 220);
	UEdGraphNode* DemolishNode = CreateStateNode(EventGraph, StateNodeClass, DemolishBP->GeneratedClass, {TEXT("Build"), TEXT("OpenPicker")}, 820, 560);

	// Connect Start -> Active
	if (UEdGraphPin* StartThen = StartNode->FindPin(TEXT("then"), EGPD_Output))
	{
		if (UEdGraphPin* ActiveIn = ActiveNode->FindPin(TEXT("execute"), EGPD_Input))
		{
			StartThen->MakeLinkTo(ActiveIn);
		}
	}
	// Active -> Picker / Demolish
	if (UEdGraphPin* P = ActiveNode->FindPin(TEXT("OpenPicker"), EGPD_Output))
		if (UEdGraphPin* In = PickerNode->FindPin(TEXT("execute"), EGPD_Input)) P->MakeLinkTo(In);
	if (UEdGraphPin* P = ActiveNode->FindPin(TEXT("Demolish"), EGPD_Output))
		if (UEdGraphPin* In = DemolishNode->FindPin(TEXT("execute"), EGPD_Input)) P->MakeLinkTo(In);

	// Picker -> Active / Demolish
	if (UEdGraphPin* P = PickerNode->FindPin(TEXT("ClosePicker"), EGPD_Output))
		if (UEdGraphPin* In = ActiveNode->FindPin(TEXT("execute"), EGPD_Input)) P->MakeLinkTo(In);
	if (UEdGraphPin* P = PickerNode->FindPin(TEXT("Back"), EGPD_Output))
		if (UEdGraphPin* In = ActiveNode->FindPin(TEXT("execute"), EGPD_Input)) P->MakeLinkTo(In);
	if (UEdGraphPin* P = PickerNode->FindPin(TEXT("Demolish"), EGPD_Output))
		if (UEdGraphPin* In = DemolishNode->FindPin(TEXT("execute"), EGPD_Input)) P->MakeLinkTo(In);

	// Demolish -> Active / Picker
	if (UEdGraphPin* P = DemolishNode->FindPin(TEXT("Build"), EGPD_Output))
		if (UEdGraphPin* In = ActiveNode->FindPin(TEXT("execute"), EGPD_Input)) P->MakeLinkTo(In);
	if (UEdGraphPin* P = DemolishNode->FindPin(TEXT("OpenPicker"), EGPD_Output))
		if (UEdGraphPin* In = PickerNode->FindPin(TEXT("execute"), EGPD_Input)) P->MakeLinkTo(In);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BuildingBP);
	FKismetEditorUtilities::CompileBlueprint(BuildingBP);
	BuildingBP->MarkPackageDirty();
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

static FAutoConsoleCommand GNGWireBuildingSubStatesCmd(
	TEXT("NG.WireBuildingSubStates"),
	TEXT("Wires Active, Picker, and Demolish sub-states into FSMState_GameBuilding GCFSM EventGraph."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		const bool bOk = UNGBuildingRouterStateComponent::WireBuildingSubStates();
		UE_LOG(LogTemp, Display, TEXT("NG.WireBuildingSubStates: %s"), bOk ? TEXT("SUCCESS") : TEXT("FAILED"));
	}));
#endif
