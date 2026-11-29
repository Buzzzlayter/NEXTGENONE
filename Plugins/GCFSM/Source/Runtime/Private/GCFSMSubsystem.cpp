// Copyright (c) 2024 Gamecentric, All rights reserved

#include "GCFSMSubsystem.h"

#include "GCFSMModule.h"
#include "GCFSMRootState.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UGCFSMSubsystem* UGCFSMSubsystem::instance;

void UGCFSMSubsystem::Initialize(FSubsystemCollectionBase& collection)
{
	Super::Initialize(collection);

	if (instance)
	{
		GC_LOG(Error, TEXT("GCFSMSubsystem::Initialize already called"));
	}
	else
	{
		instance = this;
		FWorldDelegates::OnWorldCleanup.AddUObject(this, &UGCFSMSubsystem::OnWorldCleanup);
		FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddUObject(this, &UGCFSMSubsystem::OnPreGarbageCollect);
	}
}

void UGCFSMSubsystem::Deinitialize()
{
	if (instance == this)
	{
		bDeinitializing = true;
		FWorldDelegates::OnWorldCleanup.RemoveAll(this);
		FCoreUObjectDelegates::GetPreGarbageCollectDelegate().RemoveAll(this);
		StopPersistentContexts(false);
		activeContexts.Reset();
		instance = nullptr;
	}
	Super::Deinitialize();
}

void UGCFSMSubsystem::StopPersistentContexts(bool bPIEOnly)
{
	if (!instance) return;
	TArray<uint64> ContextIds;
	instance->activeContexts.GetKeys(ContextIds);
	for (uint64 ContextId : ContextIds)
	{
		const auto* Entry = instance->activeContexts.Find(ContextId);
		auto* Root = Entry ? Entry->Get() : nullptr;
		if (!IsValid(Root) || !Root->IsPersistent()) continue;
		if (bPIEOnly && !Root->IsPIEContext()) continue;
		StopPersistentFSMs(Root->GetContextObject());
	}
}

void UGCFSMSubsystem::OnPreGarbageCollect()
{
	for (auto it = activeContexts.CreateIterator(); it; ++it)
	{
		if (auto rootState = it->Value.Get(); !IsValid(rootState) || !rootState->GetContextObject() || rootState->IsStopped())
		{
			it.RemoveCurrent();
		}
	}
}
void UGCFSMSubsystem::OnWorldCleanup(UWorld* world, bool, bool)
{
	for (auto it = activeContexts.CreateIterator(); it; ++it)
	{
		auto* Root = it->Value.Get();
		if (!IsValid(Root) || !Root->GetContextObject() || Root->IsStopped())
		{
			it.RemoveCurrent();
		}
		else if (Root->GetWorld() == world && !Root->IsPersistent())
		{
			it.RemoveCurrent();
		}
	}
}

void UGCFSMSubsystem::StopPersistentFSMs(UObject* Context)
{
	auto* Root = GetRootStateFromContext(Context);
	if (!Root || !Root->IsPersistent() || Root->IsStopping()) return;

	Root->StopFSMs();
	ReleaseEmptyPersistentRoot(Root);
}

void UGCFSMSubsystem::ReleaseEmptyPersistentRoot(UGCFSMRootState* Root)
{
	if (!instance || !IsValid(Root) || !Root->IsPersistent() || Root->HasRunningFSMs()) return;
	const auto ContextId = reinterpret_cast<uint64>(Root->GetContextObject());
	const auto* Entry = instance->activeContexts.Find(ContextId);
	if (Entry && Entry->Get() == Root)
	{
		Root->SetPaused(true);
		instance->activeContexts.Remove(ContextId);
	}
}

bool UGCFSMSubsystem::CanUsePersistentContextClass(const UClass& ContextClass)
{
	return !ContextClass.IsChildOf<AActor>() && !ContextClass.IsChildOf<UWorld>() && !ContextClass.IsChildOf<UGCFSMBasicState>();
}

UGCFSMRootState* UGCFSMSubsystem::GetOrMakeRootStateFromContext(UObject* context, bool bPersistent)
{
	if (!instance || instance->bDeinitializing) return nullptr;
	if (!IsValid(context))
	{
		GC_LOG(Error, TEXT("Object %s is invalid, can't run FSMs"), *GetNameSafe(context));
		return nullptr;
	}
	if (bPersistent && (!CanUsePersistentContextClass(*context->GetClass()) || context->GetTypedOuter<UWorld>()))
	{
		GC_LOG(Warning, TEXT("Persistent FSMs require a context owned outside the world and the FSM graph."));
		return nullptr;
	}
	if (auto* Root = GetRootStateFromContext(context))
	{
		return Root->IsStopping() ? nullptr : Root;
	}

	auto* Root = UGCFSMRootState::MakeRootStateObject(context, bPersistent);
	instance->activeContexts.Add(reinterpret_cast<uint64>(context), Root);
	return Root;
}

UGCFSMRootState* UGCFSMSubsystem::GetRootStateFromContext(UObject* context, bool verbose)
{
	if (!instance) return nullptr;
	if (IsValid(context))
	{
		auto contextId = reinterpret_cast<uint64>(context);
		const auto* Entry = instance->activeContexts.Find(contextId);
		auto* Root = Entry ? Entry->Get() : nullptr;
		if (IsValid(Root) && Root->GetContextObject() == context && !Root->IsStopped())
		{
			return Root;
		}
		else if (verbose)
		{
			GC_LOG(Error, TEXT("Object %s is not running FSMs"), *context->GetName());
		}
	}
	else
	{
		GC_LOG(Error, TEXT("Object %s is invalid, can't run FSMs"), *GetNameSafe(context));
	}
	return nullptr;
}
