#include "WRHose.h"

#include "WagonRoutingModule.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr int32 SegmentCount = 32;
	constexpr float HoseDiameter = 70.f;
	constexpr float DrawDistance = 25000.f;

	/** Hauteur de l'embout, du toit du wagon au départ du tuyau. */
	constexpr float NozzleHeight = 100.f;
	/** Gaine : blocs par coude, plis, hauteur du socle, épaisseur de la bouche, rayon à l'intérieur des coudes. */
	constexpr int32 ElbowBlocks = 12;
	constexpr int32 FoldCount = 12;
	constexpr float CollarHeight = 35.f;
	constexpr float MouthHeight = 32.f;
	constexpr float InnerRadius = 30.f;
	/** L'embout arrive au-dessus du toit à cette hauteur, puis descend. */
	constexpr float HoverHeight = 100.f;

	const FLinearColor OrangePaint(0.80f, 0.18f, 0.02f);
	const FLinearColor DarkPaint(0.03f, 0.03f, 0.035f);
	const FLinearColor SteelPaint(0.13f, 0.12f, 0.125f);

	constexpr float ExtendTime = 3.2f;
	constexpr float PlugTime = 1.f;
	constexpr float UrgentFactor = 4.f;

	/** Grossissement d'une pièce quand le contenu passe. 1 à l'arrêt. @param Position 0 au bac, 1 au wagon. */
	float Bulge(float Position, float FlowTime, bool bToWagon, float Strength)
	{
		if (FlowTime <= 0.f)
		{
			return 1.f;
		}
		const float Wave = FMath::Max(0.f, FMath::Sin(Position * 10.f + (bToWagon ? -1.f : 1.f) * FlowTime * 4.2f));
		return 1.f + Strength * FMath::Pow(Wave, 4.f);
	}

	template <typename T>
	T* LoadFirst(std::initializer_list<const TCHAR*> Paths)
	{
		for (const TCHAR* Path : Paths)
		{
			if (T* Asset = LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return Asset;
			}
			UE_LOG(LogWagonRouting, Warning, TEXT("Tuyau : %s est absent du jeu"), Path);
		}
		return nullptr;
	}
}

AWRHose::AWRHose()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UStaticMeshComponent* AWRHose::AddPart(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCullDistance(DrawDistance);
	Part->SetStaticMesh(Mesh);
	if (Material)
	{
		Part->SetMaterial(0, Material);
	}
	Part->SetupAttachment(RootComponent);
	Part->RegisterComponent();
	return Part;
}

UMaterialInterface* AWRHose::MakePaint(const FLinearColor& Color)
{
	UMaterialInterface* Base = LoadFirst<UMaterialInterface>({ TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial") });
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	return Material;
}

void AWRHose::SetupPipe(const FVector& InAnchor, const FVector& InTowardsTrack)
{
	Anchor = InAnchor;
	TowardsTrack = InTowardsTrack;
	Roof = Anchor + TowardsTrack * 300.f;

	UStaticMesh* Cylinder = LoadFirst<UStaticMesh>({
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
		TEXT("/Game/FactoryGame/Buildable/Factory/Pipeline/Mesh/SM_Pipe_Static.SM_Pipe_Static") });
	if (!Cylinder)
	{
		return;
	}
	UMaterialInterface* HoseMaterial = LoadFirst<UMaterialInterface>({
		TEXT("/Game/FactoryGame/Buildable/Factory/TruckStation/Texture/MI_FluidStation_Hose.MI_FluidStation_Hose"),
		TEXT("/Game/FactoryGame/Buildable/Factory/Pipeline/Material/MI_Pipe_Static.MI_Pipe_Static") });
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		Segments.Add(AddPart(Cylinder, HoseMaterial));
	}
	UMaterialInterface* Orange = MakePaint(OrangePaint);
	UMaterialInterface* Dark = MakePaint(DarkPaint);
	for (UMaterialInterface* Material : { Orange, Dark, Orange, Dark })
	{
		Fittings.Add(AddPart(Cylinder, Material));
	}
	UpdateShape(false);
}

void AWRHose::SetupDuct(const FVector& InAnchor, const FVector& InTowardsTrack, const FVector2D& RoofSize)
{
	bDuct = true;
	Anchor = InAnchor;
	TowardsTrack = InTowardsTrack;
	Roof = Anchor + TowardsTrack * 300.f;
	// On laisse voir le bord du toit : un train arrêté un peu de travers ne se remarque pas.
	DuctLength = RoofSize.X * 0.9;
	DuctDepth = FMath::Clamp(RoofSize.Y * 0.6, 150.0, 280.0);
	// L'épaisseur tient entièrement sur le bac, la bouche au repos arrive à son bord.
	Anchor -= TowardsTrack * (DuctDepth * 0.5f - 30.f);

	UStaticMesh* Cube = LoadFirst<UStaticMesh>({ TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder") });
	if (!Cube)
	{
		return;
	}
	UMaterialInterface* Orange = MakePaint(OrangePaint);
	UMaterialInterface* Dark = MakePaint(DarkPaint);
	UMaterialInterface* Steel = MakePaint(SteelPaint);
	for (int32 Index = 0; Index < ElbowBlocks * 2 + 3; ++Index)
	{
		Segments.Add(AddPart(Cube, Steel));
	}
	for (int32 Index = 0; Index < FoldCount; ++Index)
	{
		Folds.Add(AddPart(Cube, Dark));
	}
	for (UMaterialInterface* Material : { Orange, Orange, Dark })
	{
		Fittings.Add(AddPart(Cube, Material));
	}
	UpdateShape(false);
}

void AWRHose::SetTarget(const FVector& InRoof)
{
	if (IsAtRest())
	{
		Roof = InRoof;
	}
}

void AWRHose::Advance(float DeltaTime, bool bPlug, bool bToWagon, bool bUrgent)
{
	if (bPlug)
	{
		Extend = FMath::Min(1.f, Extend + DeltaTime / ExtendTime);
		if (Extend > 0.9f)
		{
			Down = FMath::Min(1.f, Down + DeltaTime / PlugTime);
		}
	}
	else
	{
		if (IsAtRest())
		{
			return;
		}
		const float Step = DeltaTime * (bUrgent ? UrgentFactor : 1.f);
		Down = FMath::Max(0.f, Down - Step / PlugTime);
		if (Down < 0.3f)
		{
			Extend = FMath::Max(0.f, Extend - Step / ExtendTime);
		}
	}
	FlowTime = Down >= 1.f ? FlowTime + DeltaTime : 0.f;
	UpdateShape(bToWagon);
}

void AWRHose::Stretch(UStaticMeshComponent* Part, const FVector& From, const FVector& To, float Diameter)
{
	const UStaticMesh* Mesh = Part->GetStaticMesh();
	const FVector Delta = To - From;
	const double Length = Delta.Size();
	if (!Mesh || Length < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FBox Box = Mesh->GetBoundingBox();
	const FVector Size = Box.GetSize().ComponentMax(FVector(1.0));
	// L'axe du modèle est son côté le plus long ; Z pour le cylindre du moteur, qui est aussi large que haut.
	const int32 Axis = Size.X > Size.Z * 1.01 && Size.X >= Size.Y ? 0 : Size.Y > Size.Z * 1.01 ? 1 : 2;
	FVector AxisVector = FVector::ZeroVector;
	AxisVector[Axis] = 1.0;
	FVector Scale;
	for (int32 I = 0; I < 3; ++I)
	{
		Scale[I] = (I == Axis ? Length : Diameter) / Size[I];
	}
	const FQuat Rotation = FQuat::FindBetweenNormals(AxisVector, Delta / Length);
	const FVector Location = (From + To) * 0.5 - Rotation.RotateVector(Box.GetCenter() * Scale);
	Part->SetWorldTransform(FTransform(Rotation, Location, Scale));
}

void AWRHose::StretchBlock(UStaticMeshComponent* Part, const FVector& From, const FVector& To, float Length, float Thickness) const
{
	const UStaticMesh* Mesh = Part->GetStaticMesh();
	const FVector Delta = To - From;
	const double Height = Delta.Size();
	if (!Mesh || Height < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FBox Box = Mesh->GetBoundingBox();
	const FVector Scale = FVector(Length, Thickness, Height) / Box.GetSize().ComponentMax(FVector(1.0));
	const FVector Along = FVector::UpVector ^ TowardsTrack;
	const FQuat Rotation = FRotationMatrix::MakeFromXZ(Along, Delta / Height).ToQuat();
	Part->SetWorldTransform(FTransform(Rotation, (From + To) * 0.5 - Rotation.RotateVector(Box.GetCenter() * Scale), Scale));
}

void AWRHose::UpdateShape(bool bToWagon)
{
	if (Segments.Num() == 0)
	{
		return;
	}
	const float K = FMath::SmoothStep(0.f, 1.f, Extend);
	const float D = FMath::SmoothStep(0.f, 1.f, Down);
	if (bDuct)
	{
		UpdateDuct(K, D, bToWagon);
	}
	else
	{
		UpdatePipe(K, D, bToWagon);
	}
}

void AWRHose::UpdatePipe(float K, float D, bool bToWagon)
{
	const FVector Up = FVector::UpVector;
	// Au repos, l'embout attend juste à côté du socle, au-dessus du bord du bac.
	const FVector Rest = Anchor + TowardsTrack * 110.f + Up * 70.f;
	const FVector Hover = Roof + Up * HoverHeight;
	const FVector Tip = FMath::Lerp(Rest, Hover, static_cast<double>(K)) + Up * (FMath::Sin(K * UE_PI) * 50.f - D * HoverHeight);
	const FVector Outlet = Tip + Up * NozzleHeight;

	Stretch(Fittings[0], Anchor - Up * 20.f, Anchor + Up * 35.f, 140.f);
	Stretch(Fittings[1], Tip, Tip + Up * 20.f, 170.f);
	Stretch(Fittings[2], Tip + Up * 15.f, Tip + Up * 50.f, 150.f);
	Stretch(Fittings[3], Tip + Up * 45.f, Outlet + Up * 5.f, 110.f);

	// L'arche suit la distance à franchir, sans monter jusqu'à la grue.
	const double Rise = FMath::Clamp(FVector::Dist(Anchor, Outlet) * 0.25, 90.0, 250.0);
	const FVector C1 = Anchor + Up * Rise + TowardsTrack * (K * 30.0);
	const FVector C2 = Outlet + Up * Rise;
	auto Point = [&](float T)
	{
		const double S = 1.0 - T;
		return Anchor * (S * S * S) + C1 * (3.0 * S * S * T) + C2 * (3.0 * S * T * T) + Outlet * (static_cast<double>(T) * T * T);
	};

	// Deux diamètres alternés donnent les anneaux. Quand le contenu passe, un renflement parcourt le tuyau.
	FVector Previous = Point(0.f);
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		const FVector Next = Point(static_cast<float>(Index + 1) / SegmentCount);
		const float Diameter = HoseDiameter * (Index % 2 ? 1.1f : 1.f) * Bulge(static_cast<float>(Index) / SegmentCount, FlowTime, bToWagon, 0.35f);
		// Un léger recouvrement évite les fentes dans les courbes.
		const FVector Overlap = (Next - Previous) * 0.2;
		Stretch(Segments[Index], Previous - Overlap, Next + Overlap, Diameter);
		Previous = Next;
	}
}

void AWRHose::UpdateDuct(float K, float D, bool bToWagon)
{
	const FVector Up = FVector::UpVector;
	const double Radius = DuctDepth * 0.5 + InnerRadius;
	const double OuterRadius = Radius + DuctDepth * 0.5;

	// Le wagon n'est jamais arrêté exactement au milieu du quai : la gaine glisse un peu le long du bac en sortant.
	const FVector Along = Up ^ TowardsTrack;
	const FVector Base = Anchor + Along * (((Roof - Anchor) | Along) * K);
	const double Span = (Roof - Anchor) | TowardsTrack;
	const double RoofHeight = Roof.Z - Anchor.Z;

	// Trajet : montée, premier coude, partie droite, second coude, descente. Au repos il ne reste que le premier coude.
	const double Raised = FMath::Max<double>(CollarHeight, RoofHeight + MouthHeight + 40.0);
	const double Rise = FMath::Lerp(static_cast<double>(CollarHeight), Raised, static_cast<double>(K));
	const double Straight = FMath::Max(0.0, Span - Radius * 2.0) * K;
	const double Bend = FMath::SmoothStep(0.45, 1.0, static_cast<double>(K)) * UE_DOUBLE_HALF_PI;
	const double Drop = (Raised - RoofHeight - MouthHeight) * D;

	const FVector Center1 = Base + Up * Rise + TowardsTrack * Radius;
	const FVector Center2 = Center1 + TowardsTrack * Straight;
	// L'angle va de 0 (vers le haut) à 90° (vers la voie), puis jusqu'à 180° (vers le toit du wagon).
	auto Direction = [&](double Angle) { return Up * FMath::Cos(Angle) + TowardsTrack * FMath::Sin(Angle); };
	auto OnElbow = [&](const FVector& Center, double Angle) { return Center + (Up * FMath::Sin(Angle) - TowardsTrack * FMath::Cos(Angle)) * Radius; };
	const double EndAngle = UE_DOUBLE_HALF_PI + Bend;
	const FVector ElbowEnd = OnElbow(Center2, EndAngle);
	const FVector Mouth = ElbowEnd + Direction(EndAngle) * Drop;

	// Chaque bloc est assez long pour couvrir l'extérieur du coude. Comme l'intérieur garde un rayon, il ne dépasse pas.
	int32 Next = 0;
	auto PlaceElbow = [&](const FVector& Center, double From, double Angle)
	{
		const double Step = Angle / ElbowBlocks;
		const double Half = OuterRadius * FMath::Tan(Step * 0.5) + 0.5;
		for (int32 Index = 0; Index < ElbowBlocks; ++Index)
		{
			UStaticMeshComponent* Block = Segments[Next++];
			const double Middle = From + Step * (Index + 0.5);
			const FVector Position = OnElbow(Center, Middle);
			Block->SetVisibility(Angle > 0.01);
			StretchBlock(Block, Position - Direction(Middle) * Half, Position + Direction(Middle) * Half, DuctLength, DuctDepth);
		}
	};
	auto PlaceStraight = [&](const FVector& From, const FVector& To)
	{
		UStaticMeshComponent* Block = Segments[Next++];
		Block->SetVisibility(FVector::DistSquared(From, To) > 1.0);
		StretchBlock(Block, From, To, DuctLength, DuctDepth);
	};
	PlaceElbow(Center1, 0.0, UE_DOUBLE_HALF_PI);
	PlaceElbow(Center2, UE_DOUBLE_HALF_PI, Bend);
	PlaceStraight(Base, Base + Up * Rise);
	PlaceStraight(Center1 + Up * Radius, Center2 + Up * Radius);
	PlaceStraight(ElbowEnd, Mouth);

	// Les plis se répartissent sur toute la longueur : serrés en éventail au repos, écartés quand la gaine est sortie.
	const double Arc1 = Radius * UE_DOUBLE_HALF_PI;
	const double Arc2 = Radius * Bend;
	const double Total = Rise + Arc1 + Straight + Arc2 + Drop;
	for (int32 Index = 0; Index < FoldCount; ++Index)
	{
		const float Fraction = (Index + 0.5f) / FoldCount;
		double S = Fraction * Total;
		FVector Position;
		double Angle = 0.0;
		if (S < Rise)
		{
			Position = Base + Up * S;
		}
		else if ((S -= Rise) < Arc1)
		{
			Angle = S / Radius;
			Position = OnElbow(Center1, Angle);
		}
		else if ((S -= Arc1) < Straight)
		{
			Angle = UE_DOUBLE_HALF_PI;
			Position = Center1 + Up * Radius + TowardsTrack * S;
		}
		else if ((S -= Straight) < Arc2)
		{
			Angle = UE_DOUBLE_HALF_PI + S / Radius;
			Position = OnElbow(Center2, Angle);
		}
		else
		{
			Angle = EndAngle;
			Position = ElbowEnd + Direction(EndAngle) * (S - Arc2);
		}
		// Pendant le transfert, une vague passe de pli en pli.
		const float Size = DuctDepth + 16.f * Bulge(Fraction, FlowTime, bToWagon, 2.f);
		StretchBlock(Folds[Index], Position - Direction(Angle) * 4.0, Position + Direction(Angle) * 4.0, DuctLength + 16.f, Size);
	}

	// Socle, puis la bouche : cadre orange et joint sombre.
	const FVector MouthDirection = Direction(EndAngle);
	StretchBlock(Fittings[0], Base - Up * 20.f, Base + Up * 25.f, DuctLength + 40.f, DuctDepth + 40.f);
	StretchBlock(Fittings[1], Mouth, Mouth + MouthDirection * (MouthHeight - 8.0), DuctLength + 50.f, DuctDepth + 50.f);
	StretchBlock(Fittings[2], Mouth + MouthDirection * (MouthHeight - 10.0), Mouth + MouthDirection * MouthHeight, DuctLength + 30.f, DuctDepth + 30.f);
}
