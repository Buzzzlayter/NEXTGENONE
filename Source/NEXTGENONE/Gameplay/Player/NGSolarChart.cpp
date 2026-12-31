#include "Gameplay/Player/NextgenonePlayerController.h"

#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Gameplay/Space/NGCelestialBody.h"
#include "Gameplay/Space/NGPlayableAsteroid.h"
#include "Gameplay/Space/NGSolarMapSettings.h"
#include "Gameplay/Space/NGSolarSystemGenerator.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Image.h"
#include "Map/UIMapCapture.h"
#include "Map/UILevelMapWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"

namespace
{
	const FLinearColor Night(0.003f, 0.008f, 0.022f);
	const FLinearColor Cyan(0.12f, 0.88f, 1.f);
	const FLinearColor Gold(1.f, 0.58f, 0.19f);
	const FLinearColor Muted(0.4f, 0.61f, 0.78f);
	const FLinearColor Blue(0.39f, 0.69f, 1.f);
	const FLinearColor Panel(0.005f, 0.013f, 0.029f, 0.94f);

	struct FMapBody
	{
		TWeakObjectPtr<AActor> Actor;
		FString Label;
		int32 Tile;
	};

	struct FMarkerCard
	{
		FVector2D Anchor;
		FBox2D Bounds;
		const FMapBody* Body;
	};

	class SNGSolarChart final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SNGSolarChart) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, ANextgenonePlayerController* Owner, UUILevelMapWidget* LevelMap)
		{
			Controller = Owner;
			Map = LevelMap;
			Owner->OnJumpResult.AddSP(this, &SNGSolarChart::JumpFinished);
			SetClipping(EWidgetClipping::ClipToBounds);
			ForceVolatile(true);
			FString AssetPath;
			if (NGSolarMap::ReadSetting(TEXT("Atlas"), AssetPath))
				Atlas.Reset(LoadObject<UTexture2D>(nullptr, *AssetPath));
			for (int32 Index = 0; Index < 9; ++Index)
			{
				FSlateBrush& Brush = Tiles.AddDefaulted_GetRef();
				Brush.DrawAs = ESlateBrushDrawType::Image;
				Brush.SetResourceObject(Atlas.Get());
				const FVector2D UV(Index % 3, Index / 3);
				Brush.SetUVRegion(FBox2D((UV + FVector2D(0.012)) / 3, (UV + FVector2D(0.988)) / 3));
			}
			Refresh();
		}

		void Refresh()
		{
			Planets.Reset();
			Ports.Reset();
			if (!Controller.IsValid()) return;
			UWorld* World = Controller->GetWorld();
			static const TMap<FName, int32> Icons = {
				{TEXT("Sun"), 0}, {TEXT("Ocean"), 1}, {TEXT("Dunes"), 2}, {TEXT("Ice"), 3},
				{TEXT("Selene"), 6}, {TEXT("Giant"), 7}, {TEXT("Lava"), 8}
			};
			for (TActorIterator<ANGCelestialBody> It(World); It; ++It)
			{
				const FName Id = It->GetPlanetId();
				const FString Name = Id.ToString();
				if (Name.Contains(TEXT("_Moon_"))) continue;
				const int32* Tile = Icons.Find(Id);
				Planets.Add(FMapBody{*It, Id == TEXT("Sun") ? TEXT("Солнце") : Name, Tile ? *Tile : 6});
			}
			for (TActorIterator<ANGPlayableAsteroid> It(World); It; ++It)
				Ports.Add(FMapBody{*It, FString(), 4});
			Ports.Sort([](const FMapBody& A, const FMapBody& B)
			{
				return A.Actor->GetActorLocation().X < B.Actor->GetActorLocation().X;
			});
			for (int32 I = 0; I < Ports.Num(); ++I)
			{
				Ports[I].Label = FString::Printf(TEXT("Астероид  %02d"), I + 1);
				Ports[I].Tile = 4 + I % 2;
			}
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

		virtual void Tick(const FGeometry& Geometry, double Time, float Delta) override
		{
			if (Time >= NextRefresh)
			{
				Refresh();
				NextRefresh = Time + 1.0;
			}
		}

		bool IsHere(const AActor* Port) const
		{
			const APawn* Pawn = Controller.IsValid() ? Controller->GetPawn() : nullptr;
			return Pawn && Port && FVector::Dist(Pawn->GetActorLocation(), Port->GetActorLocation())
				<= CastChecked<ANGPlayableAsteroid>(Port)->GetExclusionRadius();
		}

		void JumpFinished(bool bLanded)
		{
			bPending = false;
			Status = bLanded ? TEXT("Переход завершён") : TEXT("Посадка недоступна");
			Selected.Reset();
			if (bLanded && Map.IsValid()) Map->CenterOnPlayer();
		}

		FBox2D Menu(const FVector2D& Size) const
		{
			return FBox2D({Size.X - 256, 64}, {Size.X - 16, 160.0 + 56 * Ports.Num()});
		}

		FBox2D Row(const FVector2D& Size, int32 Index) const
		{
			const FVector2D Pos = Menu(Size).Min + FVector2D(8, 8 + Index * 56);
			return FBox2D(Pos, Pos + FVector2D(224, 52));
		}

		FBox2D JumpButton(const FVector2D& Size) const
		{
			const FVector2D End = Menu(Size).Max - FVector2D(8);
			return FBox2D(End - FVector2D(224, 40), End);
		}

		FBox2D Control(const FVector2D& Size, int32 Index) const
		{
			const FVector2D End(Size.X - 16 - 128 * Index, 56);
			return FBox2D(End - FVector2D(120, 40), End);
		}

		TOptional<FVector2D> Project(const FGeometry& Geo, const FVector& Position) const
		{
			if (!Map.IsValid()) return {};
			const AUIMapCapture* Source = Map->GetMapSource();
			const UImage* Image = Map->GetMapImage();
			const FBox2d& Region = Map->GetVisibleMapUV();
			if (!Source || !Image || !Region.bIsValid) return {};
			const FVector2D UV = Source->WorldToMapUV(Position);
			if (!Region.IsInsideOrOn(UV)) return {};
			const FGeometry& ImageGeo = Image->GetCachedGeometry();
			const FVector2D Pixel = (UV - Region.Min) / Region.GetSize() * ImageGeo.GetLocalSize();
			return FVector2D(Geo.AbsoluteToLocal(ImageGeo.LocalToAbsolute(Pixel)));
		}

		TArray<FMarkerCard> LayoutCards(const FGeometry& Geo) const
		{
			TArray<FMarkerCard> Cards;
			const APawn* Pawn = Controller.IsValid() ? Controller->GetPawn() : nullptr;
			if (!Map.IsValid() || !Pawn || Map->GetCurrentMapBounds() < 90000) return Cards;
			const FVector2D Size = Geo.GetLocalSize();
			const FBox2D View(FVector2D(6), Size - FVector2D(6));
			TArray<FBox2D> Used;
			Used.Emplace(Control(Size, 3).Min, Control(Size, 0).Max);
			if (bMenu) Used.Add(Menu(Size));
			const auto Player = Project(Geo, Pawn->GetActorLocation());
			if (Player) Used.Emplace(*Player - FVector2D(24), *Player + FVector2D(24, 42));
			TArray<FMarkerCard> Left;
			TArray<FMarkerCard> Right;
			for (const auto* Group : {&Planets, &Ports})
			{
				for (const FMapBody& Body : *Group)
				{
					if (!Body.Actor.IsValid()) continue;
					const auto Point = Project(Geo, Body.Actor->GetActorLocation());
					if (!Point) continue;
					Used.Emplace(*Point - FVector2D(18), *Point + FVector2D(18));
					if (Player && Map->GetCurrentMapBounds() >= 20000000 && FVector2D::Distance(*Player, *Point) < 112)
					{
						auto& Column = Group == &Ports || Point->X < Player->X ? Left : Right;
						Column.Add({*Point, FBox2D(ForceInit), &Body});
					}
				}
			}
			const auto PlaceColumn = [&](TArray<FMarkerCard>& Column, double Offset)
			{
				if (!Player || Column.IsEmpty()) return;
				Column.Sort([](const FMarkerCard& A, const FMarkerCard& B) { return A.Anchor.Y < B.Anchor.Y; });
				double Y = Player->Y - Column.Num() * 29.0;
				for (FMarkerCard& Card : Column)
				{
					const FVector2D Start(Player->X + Offset, Y);
					Y += 58;
					const FBox2D Rect(Start, Start + FVector2D(154, 46));
					if (!View.IsInsideOrOn(Start) || !View.IsInsideOrOn(Rect.Max)) continue;
					if (Used.ContainsByPredicate([&](const FBox2D& Area) { return Area.Intersect(Rect); })) continue;
					Card.Bounds = Rect;
					Cards.Add(Card);
					Used.Add(Rect.ExpandBy(3));
				}
			};
			PlaceColumn(Left, -290);
			PlaceColumn(Right, 136);
			const auto AddCard = [&](const FMapBody& Body, bool bPort)
			{
				if (!Body.Actor.IsValid()) return;
				if (Cards.ContainsByPredicate([&](const FMarkerCard& Card) { return Card.Body == &Body; })) return;
				const auto Point = Project(Geo, Body.Actor->GetActorLocation());
				if (!Point) return;
				const FVector2D CardSize(bPort ? 154 : 126, 46);
				const double Side = Point->X < Size.X * 0.5 ? -1 : 1;
				for (double Y : {-60., 60., -116., 116., -172., 172., -228., 228.})
				{
					for (double X : {Side, -Side})
					{
						const FVector2D Start = *Point + FVector2D(X > 0 ? 42 : -42 - CardSize.X, Y - 23);
						const FBox2D Candidate(Start, Start + CardSize);
						if (!View.IsInsideOrOn(Start) || !View.IsInsideOrOn(Candidate.Max)) continue;
						if (Used.ContainsByPredicate([&](const FBox2D& Area) { return Area.Intersect(Candidate); })) continue;
						Used.Add(Candidate.ExpandBy(3));
						Cards.Add({*Point, Candidate, &Body});
						return;
					}
				}
			};
			for (const FMapBody& Port : Ports) AddCard(Port, true);
			for (const FMapBody& Planet : Planets) AddCard(Planet, false);
			return Cards;
		}

		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !Controller.IsValid() || !Map.IsValid())
				return FReply::Unhandled();
			const FVector2D Cursor = Geo.AbsoluteToLocal(Event.GetScreenSpacePosition());
			const FVector2D Size = Geo.GetLocalSize();
			if (Control(Size, 0).IsInside(Cursor))
			{
				bMenu = !bMenu;
				return FReply::Handled();
			}
			for (int32 I = 1; I <= 3; ++I)
			{
				if (!Control(Size, I).IsInside(Cursor)) continue;
				Map->CenterOnPlayer();
				Map->SetMapBounds(I == 1 ? Map->MaxMapBoundsWidth : I == 2 ? 2600000.f : Map->DefaultMapBoundsWidth);
				return FReply::Handled();
			}
			if (bMenu && Menu(Size).IsInside(Cursor))
			{
				if (!bPending && JumpButton(Size).IsInside(Cursor) && Selected.IsValid() && !IsHere(Selected.Get()))
				{
					bPending = true;
					Status = TEXT("Переход…");
					Controller->ServerJumpToAsteroid(FVector_NetQuantize(Selected->GetActorLocation()));
				}
				else if (!bPending)
				{
					for (int32 I = 0; I < Ports.Num(); ++I)
						if (Row(Size, I).IsInside(Cursor)) SelectPort(Ports[I]);
				}
				return FReply::Handled();
			}
			for (const FMarkerCard& Card : LayoutCards(Geo))
			{
				if (!Card.Bounds.IsInside(Cursor) || !Card.Body->Actor->IsA<ANGPlayableAsteroid>()) continue;
				if (!bPending) SelectPort(*Card.Body);
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		void SelectPort(const FMapBody& Port)
		{
			bMenu = true;
			Selected = Port.Actor;
			Status = IsHere(Selected.Get()) ? TEXT("Вы уже здесь") : TEXT("Маршрут выбран");
		}

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle&, bool) const override;

	private:
		TWeakObjectPtr<ANextgenonePlayerController> Controller;
		TWeakObjectPtr<UUILevelMapWidget> Map;
		TStrongObjectPtr<UTexture2D> Atlas;
		TArray<FSlateBrush> Tiles;
		TArray<FMapBody> Planets;
		TArray<FMapBody> Ports;
		TWeakObjectPtr<AActor> Selected;
		double NextRefresh = 0;
		bool bPending = false;
		bool bMenu = false;
		FString Status = TEXT("Выберите астероид");
	};

	int32 SNGSolarChart::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const
	{
		const APawn* Pawn = Controller.IsValid() ? Controller->GetPawn() : nullptr;
		if (!Pawn || !Map.IsValid()) return Layer;
		const FVector2D Size = Geo.GetLocalSize();
		const auto Box = [&](FVector2D Pos, FVector2D Extent, FLinearColor Color, int32 Tile = -1)
		{
			static const FSlateRoundedBoxBrush Rounded(FLinearColor::White, 7.f);
			const FSlateBrush* Brush = Tile >= 0 && Atlas.IsValid() ? &Tiles[Tile] : &Rounded;
			FSlateDrawElement::MakeBox(Out, ++Layer, Geo.ToPaintGeometry(Extent, FSlateLayoutTransform(Pos)), Brush, ESlateDrawEffect::None, Color);
		};
		const auto Label = [&](FVector2D Pos, const FString& Value, int32 FontSize, FLinearColor Color)
		{
			FSlateDrawElement::MakeText(Out, ++Layer, Geo.ToPaintGeometry(FVector2D(240, 32), FSlateLayoutTransform(Pos)),
				Value, FCoreStyle::GetDefaultFontStyle("Bold", FontSize), ESlateDrawEffect::None, Color);
		};
		const auto Line = [&](const TArray<FVector2D>& Points, FLinearColor Color, float Thickness)
		{
			FSlateDrawElement::MakeLines(Out, ++Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Night, true, Thickness + 2);
			FSlateDrawElement::MakeLines(Out, ++Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thickness);
		};
		const auto DrawCard = [&](const FMapBody& Body, const FBox2D& Rect, FLinearColor Accent)
		{
			const bool bPort = Body.Actor->IsA<ANGPlayableAsteroid>();
			const double Km = FVector::Dist(Pawn->GetActorLocation(), Body.Actor->GetActorLocation()) / 100000;
			const FString Detail = bPort && IsHere(Body.Actor.Get()) ? TEXT("ВЫ ЗДЕСЬ") : FString::Printf(TEXT("%.2f км"), Km);
			Box(Rect.Min - FVector2D(1), Rect.GetSize() + FVector2D(2), Accent.CopyWithNewOpacity(0.65f));
			Box(Rect.Min, Rect.GetSize(), Panel);
			const FVector2D Left = Rect.Min + FVector2D(5, (Rect.GetSize().Y - 34) * 0.5);
			Box(Left, FVector2D(34), FLinearColor::White, Body.Tile);
			Label(Left + FVector2D(42, -1), Body.Label, 11, FLinearColor::White);
			Label(Left + FVector2D(42, 18), Detail, 9, Accent);
		};
		const auto Player = Project(Geo, Pawn->GetActorLocation());
		if (bMenu && Player && Selected.IsValid())
		{
			if (const auto Target = Project(Geo, Selected->GetActorLocation()))
				Line({*Player, *Target}, Gold, 1.5f);
		}
		const auto Cards = LayoutCards(Geo);
		for (const FMarkerCard& Card : Cards)
		{
			const FMapBody& Body = *Card.Body;
			const bool bPort = Body.Actor->IsA<ANGPlayableAsteroid>();
			const FLinearColor Accent = bPort ? (IsHere(Body.Actor.Get()) ? Cyan : Gold) : Blue;
			const FVector2D End(Card.Anchor.X < Card.Bounds.Min.X ? Card.Bounds.Min.X : Card.Bounds.Max.X, Card.Bounds.GetCenter().Y);
			Line({Card.Anchor, End}, Accent, 1.f);
			Box(Card.Anchor - FVector2D(5), FVector2D(10), Night);
			Box(Card.Anchor - FVector2D(3), FVector2D(6), Accent);
		}
		for (const FMarkerCard& Card : Cards)
		{
			const FMapBody& Body = *Card.Body;
			const bool bPort = Body.Actor->IsA<ANGPlayableAsteroid>();
			DrawCard(Body, Card.Bounds, bPort ? (IsHere(Body.Actor.Get()) ? Cyan : Gold) : Blue);
		}
		if (Player)
		{
			const AUIMapCapture* Source = Map->GetMapSource();
			const FVector Forward = Pawn->GetActorForwardVector();
			const FVector2D Dir = FVector2D(Forward | Source->GetCameraRightVector(), -(Forward | Source->GetCameraUpVector())).GetSafeNormal();
			const FVector2D Side(-Dir.Y, Dir.X);
			Box(*Player - FVector2D(13), FVector2D(26), Panel);
			Line({*Player + Dir * 11, *Player - Dir * 7 + Side * 7, *Player - Dir * 3,
				*Player - Dir * 7 - Side * 7, *Player + Dir * 11}, Cyan, 2.5f);
			Box(*Player + FVector2D(-17, 16), {34, 19}, Panel);
			Label(*Player + FVector2D(-10, 18), TEXT("ВЫ"), 9, Cyan);
		}
		const TCHAR* Names[] = {TEXT("Телепорты"), TEXT("Система"), TEXT("Сектор"), TEXT("К игроку")};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I)
		{
			const FBox2D Rect = Control(Size, I);
			Box(Rect.Min, Rect.GetSize(), I == 0 ? Cyan : Panel);
			Label(Rect.Min + FVector2D(I == 0 ? 17 : 26, 10), Names[I], 12, I == 0 ? Night : FLinearColor::White);
		}
		if (bMenu)
		{
			const FBox2D Bounds = Menu(Size);
			Box(Bounds.Min, Bounds.GetSize(), Panel);
			for (int32 I = 0; I < Ports.Num(); ++I)
			{
				const auto& Port = Ports[I];
				if (!Port.Actor.IsValid()) continue;
				DrawCard(Port, Row(Size, I), IsHere(Port.Actor.Get()) ? Cyan : Port.Actor == Selected ? Gold : Muted);
			}
			const bool bReady = Selected.IsValid() && !IsHere(Selected.Get()) && !bPending;
			const FBox2D Jump = JumpButton(Size);
			Label(Jump.Min - FVector2D(0, 25), Status, 10, Muted);
			Box(Jump.Min, Jump.GetSize(), bReady ? Cyan : FLinearColor(0.035f, 0.072f, 0.11f));
			Label(Jump.Min + FVector2D(46, 10), TEXT("Переместиться"), 12, bReady ? Night : Muted);
		}
		return Layer;
	}
}

TSharedRef<SWidget> ANextgenonePlayerController::ExtendMap(UUILevelMapWidget* Map, TSharedRef<SWidget> LocalMap)
{
	auto* LocalController = Cast<ANextgenonePlayerController>(Map->GetOwningPlayer());
	if (!LocalController || !TActorIterator<ANGSolarSystemGenerator>(LocalController->GetWorld())) return LocalMap;
	Map->MaxMapBoundsWidth = FMath::Max(Map->MaxMapBoundsWidth, 70000000.f);
	return SNew(SOverlay)
		+ SOverlay::Slot()[LocalMap]
		+ SOverlay::Slot()[SNew(SNGSolarChart, LocalController, Map)];
}
