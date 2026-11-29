// Copyright (c) 2018 Gamecentric, All rights reserved

#include "GCFSMRootState.h"
#include "GCFSMModule.h"
#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"

UGCFSMRootState* UGCFSMRootState::MakeRootStateObject(UObject* context, bool bInPersistent)
{
	check(context);
	auto rootState = NewObject<UGCFSMRootState>(GetTransientPackage(), NAME_None, RF_Transient);
	rootState->bPersistent = bInPersistent;
	rootState->Initialize(context);
	if (bInPersistent) rootState->GetWorld();
	return rootState;
}

UWorld* UGCFSMRootState::GetWorld() const
{
	UWorld* ContextWorld = Super::GetWorld();
	if (ContextWorld && bPersistent) bLastWorldWasPIE = ContextWorld->WorldType == EWorldType::PIE;
	return ContextWorld;
}

bool UGCFSMRootState::IsPIEContext() const
{
	const UWorld* ContextWorld = GetWorld();
	return ContextWorld ? ContextWorld->WorldType == EWorldType::PIE : bLastWorldWasPIE;
}

void UGCFSMRootState::StopFSMs()
{
	if (bStopping) return;
	bStopping = true;
	SetPaused(true);

	TArray<UGCFSM*> ChildFSMs;
	GetChildFSMs(ChildFSMs);
	for (UGCFSM* ChildFSM : ChildFSMs)
	{
		if (IsValid(ChildFSM)) ChildFSM->Stop();
	}
}

void UGCFSMRootState::Initialize(UObject* context)
{
	UGCFSMState::Initialize(context, nullptr, false, 0.f, TEXT("<root>"));
	ticker.Emplace(this);
}

#if ENABLE_VISUAL_LOG
FString UGCFSMRootState::MakeDetailedNameForLogging() const
{
	return TEXT("root state");
}
#endif

void UGCFSMRootState::BeginDestroy()
{
	Super::BeginDestroy();
	ticker.Reset();
}

UGCFSMRootState::FTicker::FTicker(UGCFSMRootState* _state)
	: state(_state), paused(false), tickableWhenGamePaused(false)
{}

void UGCFSMRootState::FTicker::Tick(float deltaTime)
{
	if (state->GetContextObject())
	{
		if (!paused)
		{
			state->PrivateTick(deltaTime);
		}
	}
	else
	{
		state->MarkAsGarbage();
		state->ticker.Reset(); // invokes destructor on *this
	}
}
