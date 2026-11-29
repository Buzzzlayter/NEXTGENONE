// Copyright (c) 2018 Gamecentric, All rights reserved

#include "GCFSMStopNode.h"
#include "GCFSMEditorModule.h"
#include "GCFSM.h"
#include "GCFSMSubsystem.h"
#include "GCFSMUtilities.h"
#include "KismetCompiler.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Self.h"

#define LOCTEXT_NAMESPACE "GCFSM.StopNode"

void UGCFSMStopNode::AllocateDefaultPins()
{
	Super::AllocateDefaultPins();
	CreatePin(EGPD_Output, UEdGraphSchema_K2::PC_Exec, {}, nullptr, UEdGraphSchema_K2::PN_Then);
}

FSlateIcon UGCFSMStopNode::GetIconAndTint(FLinearColor& outColor) const
{
	return FSlateIcon("GCFSM", "NodeIcon.FSMStop");
}

FText UGCFSMStopNode::GetNodeTitle(ENodeTitleType::Type titleType) const
{
	return LOCTEXT("FullTitle", "FSM Stop");
}

FText UGCFSMStopNode::GetTooltipText() const
{
	return LOCTEXT("ToolTip", "Stops the current FSM. Outside an FSM graph, stops persistent FSMs owned by Self and continues through Then.");
}

void UGCFSMStopNode::ExpandNode(FKismetCompilerContext& compilerContext, UEdGraph* sourceGraph)
{
	Super::ExpandNode(compilerContext, sourceGraph);

	auto* FSMPin = GetFSMPin(compilerContext);
	const bool bStopContext = !startNode.GetValue();
	const UClass* BlueprintClass = GetBlueprintClassFromNode();
	if (bStopContext && BlueprintClass && !UGCFSMSubsystem::CanUsePersistentContextClass(*BlueprintClass))
	{
		compilerContext.MessageLog.Error(TEXT("@@ outside an FSM graph requires Self to support Persistent mode."), this);
		BreakAllNodeLinks();
		return;
	}
	if (bStopContext || FSMPin)
	{
		auto* StopFunction = bStopContext
			? UGCFSMUtilities::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGCFSMUtilities, StopPersistentFSMs))
			: UGCFSM::StaticClass()->FindFunctionByName(TEXT("Stop"));
		auto* StopCall = compilerContext.SpawnIntermediateNode<UK2Node_CallFunction>(this, sourceGraph);
		StopCall->SetFromFunction(StopFunction);
		StopCall->AllocateDefaultPins();
		compilerContext.MovePinLinksToIntermediate(*Pins[InExecPinIndex], *StopCall->GetExecPin());
		expandedExecPin = StopCall->GetExecPin();
		auto* ThenPin = FindPin(UEdGraphSchema_K2::PN_Then);
		if (bStopContext)
		{
			auto* SelfNode = compilerContext.SpawnIntermediateNode<UK2Node_Self>(this, sourceGraph);
			SelfNode->AllocateDefaultPins();
			SelfNode->Pins[0]->MakeLinkTo(StopCall->FindPinChecked(TEXT("Context")));
			if (ThenPin) compilerContext.MovePinLinksToIntermediate(*ThenPin, *StopCall->GetThenPin());
		}
		else
		{
			if (ThenPin && !ThenPin->LinkedTo.IsEmpty())
			{
				compilerContext.MessageLog.Error(TEXT("@@ terminates the current FSM. Then is only available outside the FSM graph."), this);
			}
			FSMPin->MakeLinkTo(StopCall->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		}
	}
	BreakAllNodeLinks();
}

#undef LOCTEXT_NAMESPACE
