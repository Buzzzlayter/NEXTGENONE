#include "Online/NGConnectionSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/OnlineReplStructs.h"
#include "GameFramework/PlayerController.h"
#include "GameMapsSettings.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Char.h"
#include "Misc/PackageName.h"
#include "Online/OnlineSessionNames.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"

#if defined(NG_WITH_STEAM_LOBBY_MEMBERS)
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#endif

namespace
{
	const FName PartySession(TEXT("NGParty"));
	const FName PartyCodeKey(TEXT("NG_PARTY_CODE"));
	const FName MatchReadyKey(TEXT("NG_MATCH_READY"));
	const FName SteamProvider(TEXT("STEAM"));

	IOnlineIdentityPtr GetIdentity()
	{
		auto* Subsystem = IOnlineSubsystem::Get(SteamProvider);
		return Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
	}

	IOnlineSessionPtr GetSessions()
	{
		auto* Subsystem = IOnlineSubsystem::Get(SteamProvider);
		return Subsystem ? Subsystem->GetSessionInterface() : nullptr;
	}
}

bool UNGConnectionSubsystem::BindOnline()
{
	const auto Sessions = GetSessions();
	if (!Sessions) return false;
	if (CreateHandle.IsValid()) return true;

	CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateWeakLambda(this,
		[this](FName SessionName, bool bSuccess)
		{
			if (SessionName != PartySession || OnlineAction != EOnlineAction::Create) return;
			FinishOnlineAction(bSuccess ? TEXT("Группа создана. Передайте код другому игроку.") : TEXT("Steam не удалось создать группу."));
		}));
	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateWeakLambda(this,
		[this](bool bSuccess)
		{
			if (OnlineAction != EOnlineAction::Search) return;
			const auto Search = MoveTemp(PartySearch);
			const auto ActiveSessions = GetSessions();
			const auto* Result = bSuccess && Search ? Search->SearchResults.FindByPredicate([this](const FOnlineSessionSearchResult& Entry)
			{
				FString FoundCode;
				return Entry.IsValid() && Entry.Session.SessionSettings.Get(PartyCodeKey, FoundCode) && FoundCode == PartyCode;
			}) : nullptr;
			if (!Result || !ActiveSessions)
			{
				FinishOnlineAction(TEXT("Группа с таким кодом не найдена или недоступна."));
				return;
			}
			OnlineAction = EOnlineAction::Join;
			if (!ActiveSessions->JoinSession(OnlineUser, PartySession, *Result) && OnlineAction == EOnlineAction::Join)
				FinishOnlineAction(TEXT("Подключение к группе не удалось запустить."));
		}));
	JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateWeakLambda(this,
		[this](FName SessionName, EOnJoinSessionCompleteResult::Type Result)
		{
			if (SessionName != PartySession || OnlineAction != EOnlineAction::Join) return;
			FinishOnlineAction(Result == EOnJoinSessionCompleteResult::Success ? TEXT("Вы в группе.") : TEXT("Steam не удалось подключить вас к группе."));
		}));
	LeaveHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(FOnDestroySessionCompleteDelegate::CreateWeakLambda(this,
		[this](FName SessionName, bool bSuccess)
		{
			if (SessionName != PartySession || OnlineAction != EOnlineAction::Leave) return;
			if (bSuccess && GetWorld() && GetWorld()->GetNetMode() != NM_Standalone) Disconnect();
			FinishOnlineAction(bSuccess ? TEXT("Вы вышли из группы.") : TEXT("Steam не удалось выполнить выход из группы."));
		}));
	UpdateHandle = Sessions->AddOnUpdateSessionCompleteDelegate_Handle(FOnUpdateSessionCompleteDelegate::CreateWeakLambda(this,
		[this](FName SessionName, bool bSuccess)
		{
			if (SessionName != PartySession) return;
			if (OnlineAction != EOnlineAction::Publish) return;
			bStartingPartyMatch = false;
			if (!bSuccess)
			{
				const auto ActiveSessions = GetSessions();
				if (auto* Session = ActiveSessions ? ActiveSessions->GetNamedSession(PartySession) : nullptr)
					Session->SessionSettings.Set(MatchReadyKey, false, EOnlineDataAdvertisementType::ViaOnlineService);
			}
			FinishOnlineAction(bSuccess ? TEXT("Миссия открыта для группы.") : TEXT("Не удалось открыть миссию для группы. Попробуйте ещё раз."));
		}));
	return true;
}

void UNGConnectionSubsystem::UnbindOnline()
{
	if (CreateHandle.IsValid())
	{
		if (const auto Sessions = GetSessions())
		{
			Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
			Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
			Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
			Sessions->ClearOnDestroySessionCompleteDelegate_Handle(LeaveHandle);
			Sessions->ClearOnUpdateSessionCompleteDelegate_Handle(UpdateHandle);
		}
	}
	PartySearch.Reset();
}

void UNGConnectionSubsystem::SignInSteam(APlayerController* Player)
{
	if (IsOnlineBusy() || bInParty || !Player || Player->GetGameInstance() != GetGameInstance() || !Player->IsLocalController()) return;
	ULocalPlayer* LocalPlayer = Player->GetLocalPlayer();
	if (!LocalPlayer) return;

	const auto Identity = GetIdentity();
	const int32 LocalUser = LocalPlayer->GetControllerId();
	const auto AccountId = Identity ? Identity->GetUniquePlayerId(LocalUser) : nullptr;
	if (!AccountId.IsValid() || Identity->GetLoginStatus(LocalUser) != ELoginStatus::LoggedIn || !BindOnline())
	{
		SetStatus(TEXT("Подключите Steam и войдите в свой аккаунт. Затем запустите игру с поддержкой Steam."));
		return;
	}

	OnlinePlayer = LocalPlayer;
	OnlineUser = LocalUser;
	LocalPlayer->SetCachedUniqueNetId(FUniqueNetIdRepl(AccountId));
	FinishOnlineAction(TEXT("Steam подключён. Создайте группу или введите код."));
}

bool UNGConnectionSubsystem::IsOnlineSignedIn() const
{
	if (OnlineUser == INDEX_NONE) return false;
	const auto Identity = GetIdentity();
	return Identity && Identity->GetLoginStatus(OnlineUser) == ELoginStatus::LoggedIn;
}

void UNGConnectionSubsystem::CreateParty()
{
	if (IsOnlineBusy() || bInParty || !IsOnlineSignedIn() || !GetWorld() || GetWorld()->GetNetMode() != NM_Standalone) return;
	const auto Sessions = GetSessions();
	if (!Sessions) return;
	PartyCode = FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8).ToUpper();
	FOnlineSessionSettings Settings;
	Settings.NumPublicConnections = 4;
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bUseLobbiesIfAvailable = true;
	Settings.bUsesPresence = true;
	Settings.bAllowJoinViaPresence = true;
	Settings.Set(PartyCodeKey, PartyCode, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(MatchReadyKey, false, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(SETTING_HOST_MIGRATION, false, EOnlineDataAdvertisementType::DontAdvertise);
	OnlineAction = EOnlineAction::Create;
	SetStatus(TEXT("Создаём группу…"));
	if (!Sessions->CreateSession(OnlineUser, PartySession, Settings) && OnlineAction == EOnlineAction::Create)
		FinishOnlineAction(TEXT("Не удалось запустить создание группы."));
}

void UNGConnectionSubsystem::JoinParty(const FString& Code)
{
	if (IsOnlineBusy() || bInParty || !IsOnlineSignedIn() || !GetWorld() || GetWorld()->GetNetMode() != NM_Standalone) return;
	const FString CleanCode = Code.TrimStartAndEnd().ToUpper();
	bool bValidCode = CleanCode.Len() == 8;
	for (TCHAR Char : CleanCode) bValidCode &= FChar::IsHexDigit(Char);
	if (!bValidCode)
	{
		SetStatus(TEXT("Введите восьмизначный код группы."));
		return;
	}
	const auto Sessions = GetSessions();
	if (!Sessions) return;
	PartyCode = CleanCode;
	PartySearch = MakeShared<FOnlineSessionSearch>();
	PartySearch->MaxSearchResults = 4;
	PartySearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
	PartySearch->QuerySettings.Set(PartyCodeKey, CleanCode, EOnlineComparisonOp::Equals);
	OnlineAction = EOnlineAction::Search;
	SetStatus(TEXT("Ищем группу…"));
	if (!Sessions->FindSessions(OnlineUser, PartySearch.ToSharedRef()) && OnlineAction == EOnlineAction::Search)
	{
		PartySearch.Reset();
		FinishOnlineAction(TEXT("Не удалось запустить поиск группы."));
	}
}

void UNGConnectionSubsystem::LeaveParty()
{
	if (IsOnlineBusy() || !bInParty) return;
	const auto Sessions = GetSessions();
	if (!Sessions) return;
	OnlineAction = EOnlineAction::Leave;
	SetStatus(TEXT("Выходим из группы…"));
	if (!Sessions->DestroySession(PartySession) && OnlineAction == EOnlineAction::Leave)
		FinishOnlineAction(TEXT("Не удалось запустить выход из группы."));
}

void UNGConnectionSubsystem::PlayParty()
{
	if (!bInParty || IsOnlineBusy()) return;
	auto* World = GetWorld();
	const auto Sessions = GetSessions();
	if (!World || !Sessions) return;
	if (bPartyLeader)
	{
		if (World->GetNetMode() == NM_Client || bPartyMatchReady) return;
		const FString Map = FPackageName::ObjectPathToPackageName(UGameMapsSettings::GetGameDefaultMap());
		if (Map.IsEmpty()) { SetStatus(TEXT("В проекте не задана игровая карта.")); return; }
		bStartingPartyMatch = true;
		PartyMatchStarted = FPlatformTime::Seconds();
		SetStatus(TEXT("Запускаем миссию…"));
		if (World->GetNetMode() != NM_ListenServer) UGameplayStatics::OpenLevel(this, FName(*Map), true, TEXT("listen"));
		return;
	}
	if (!bPartyMatchReady || World->GetNetMode() != NM_Standalone) return;
	FString ConnectAddress;
	auto* LocalPlayer = OnlinePlayer.Get();
	auto* Controller = LocalPlayer ? LocalPlayer->GetPlayerController(World) : nullptr;
	if (!Controller || !Sessions->GetResolvedConnectString(PartySession, ConnectAddress) || ConnectAddress.IsEmpty())
	{
		SetStatus(TEXT("Адрес миссии пока недоступен."));
		return;
	}
	bConnecting = true;
	bConnectingToParty = true;
	ConnectStarted = FPlatformTime::Seconds();
	SetStatus(TEXT("Подключаемся к миссии группы…"));
	Controller->ClientTravel(ConnectAddress, TRAVEL_Absolute);
}

void UNGConnectionSubsystem::FinishOnlineAction(const FString& Message)
{
	OnlineAction = EOnlineAction::None;
	RefreshParty();
	SetStatus(Message);
}

void UNGConnectionSubsystem::RefreshParty()
{
	const auto Sessions = CreateHandle.IsValid() ? GetSessions() : nullptr;
	const auto* Session = Sessions ? Sessions->GetNamedSession(PartySession) : nullptr;
	const bool bWasInParty = bInParty;
	const bool bWasLeader = bPartyLeader;
	const bool bWasReady = bPartyMatchReady;
	const FString PreviousCode = PartyCode;
	bInParty = Session && Session->SessionInfo.IsValid();
	bPartyLeader = false;
	bPartyMatchReady = false;
	TArray<FNGPartyMember> Members;
	if (bInParty)
	{
		const auto Identity = GetIdentity();
		const auto LocalId = Identity ? Identity->GetUniquePlayerId(OnlineUser) : nullptr;
		bPartyLeader = LocalId.IsValid() && Session->OwningUserId.IsValid() && *LocalId == *Session->OwningUserId;
		Session->SessionSettings.Get(PartyCodeKey, PartyCode);
		Session->SessionSettings.Get(MatchReadyKey, bPartyMatchReady);
#if defined(NG_WITH_STEAM_LOBBY_MEMBERS)
		const CSteamID LobbyId(FCString::Strtoui64(*Session->GetSessionIdStr(), nullptr, 10));
		auto* Matchmaking = SteamMatchmaking();
		auto* Friends = SteamFriends();
		if (LobbyId.IsValid() && Matchmaking && Friends)
		{
			const FString LocalIdText = LocalId.IsValid() ? LocalId->ToString() : FString();
			const CSteamID OwnerId = Matchmaking->GetLobbyOwner(LobbyId);
			const int32 MemberCount = Matchmaking->GetNumLobbyMembers(LobbyId);
			for (int32 Index = 0; Index < MemberCount; ++Index)
			{
				const CSteamID MemberId = Matchmaking->GetLobbyMemberByIndex(LobbyId, Index);
				if (!MemberId.IsValid()) continue;
				const FString MemberIdText = LexToString(MemberId.ConvertToUint64());
				const bool bLocal = MemberIdText == LocalIdText;
				const bool bLeader = MemberId == OwnerId;
				FString Name = UTF8_TO_TCHAR(Friends->GetFriendPersonaName(MemberId));
				if (Name.IsEmpty() && bLocal) Name = Identity->GetPlayerNickname(OnlineUser);
				if (Name.IsEmpty()) Name = bLocal ? TEXT("Вы") : TEXT("Участник");
				Members.Add({MemberIdText, Name.Left(40), bLeader, bLocal});
			}
		}
#endif
		Members.Sort([](const FNGPartyMember& A, const FNGPartyMember& B)
		{
			if (A.bLeader != B.bLeader) return A.bLeader;
			return A.Id < B.Id;
		});
	}
	else if (OnlineAction == EOnlineAction::None) PartyCode.Reset();
	if (bInParty != bWasInParty || bPartyLeader != bWasLeader || bPartyMatchReady != bWasReady || PartyCode != PreviousCode || PartyMembers != Members)
	{
		PartyMembers = MoveTemp(Members);
		OnPartyChanged.Broadcast();
	}
}

void UNGConnectionSubsystem::TickParty()
{
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextPartyRefresh)
	{
		NextPartyRefresh = Now + 0.5;
		RefreshParty();
	}
	if (!bStartingPartyMatch || OnlineAction == EOnlineAction::Publish) return;
	if (bPartyLeader && GetWorld() && GetWorld()->GetNetMode() == NM_ListenServer && GetWorld()->GetNetDriver())
	{
		const auto Sessions = GetSessions();
		auto* Session = Sessions ? Sessions->GetNamedSession(PartySession) : nullptr;
		if (!Session) return;
		FOnlineSessionSettings Settings = Session->SessionSettings;
		Settings.Set(MatchReadyKey, true, EOnlineDataAdvertisementType::ViaOnlineService);
		OnlineAction = EOnlineAction::Publish;
		if (!Sessions->UpdateSession(PartySession, Settings) && OnlineAction == EOnlineAction::Publish)
		{
			bStartingPartyMatch = false;
			Session->SessionSettings.Set(MatchReadyKey, false, EOnlineDataAdvertisementType::ViaOnlineService);
			FinishOnlineAction(TEXT("Не удалось опубликовать миссию в группе."));
		}
	}
	else if (Now - PartyMatchStarted > 30.0)
	{
		bStartingPartyMatch = false;
		SetStatus(TEXT("Миссия не запустилась. Проверьте подключение и повторите попытку."));
	}
}
