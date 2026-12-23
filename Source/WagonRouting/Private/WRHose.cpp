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
	/** L'embout arrive au-dessus du toit à cette hauteur, puis descend. */
	constexpr float HoverHeight = 100.f;

	constexpr float ExtendTime = 3.2f;
	constexpr float PlugTime = 1.f;
	constexpr float UrgentFactor = 4.f;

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

void AWRHose::Setup(const FVector& InAnchor, const FVector& InTowardsTrack)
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
	UMaterialInterface* PaintBase = LoadFirst<UMaterialInterface>({ TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial") });

	auto Paint = [&](const FLinearColor& Color) -> UMaterialInterface*
	{
		if (!PaintBase)
		{
			return HoseMaterial;
		}
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(PaintBase, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		return Material;
	};
	UMaterialInterface* Orange = Paint(FLinearColor(0.80f, 0.18f, 0.02f));
	UMaterialInterface* Dark = Paint(FLinearColor(0.03f, 0.03f, 0.035f));

	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		Segments.Add(AddPart(Cylinder, HoseMaterial));
	}
	for (UMaterialInterface* Material : { Orange, Dark, Orange, Dark })
	{
		Fittings.Add(AddPart(Cylinder, Material));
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

void AWRHose::UpdateShape(bool bToWagon)
{
	if (Segments.Num() == 0)
	{
		return;
	}
	const FVector Up = FVector::UpVector;
	const float K = FMath::SmoothStep(0.f, 1.f, Extend);
	const float D = FMath::SmoothStep(0.f, 1.f, Down);

	// Au repos, l'embout attend juste à côté du socle, au-dessus du bord du bac.
	const FVector Rest = Anchor + TowardsTrack * 110.f + Up * 70.f;
	const FVector Hover = Roof + Up * HoverHeight;
	const FVector Tip = FMath::Lerp(Rest, Hover, static_cast<double>(K)) + Up * (FMath::Sin(K * UE_PI) * 50.f - D * HoverHeight);
	const FVector NozzleTop = Tip + Up * NozzleHeight;

	Stretch(Fittings[0], Anchor - Up * 20.f, Anchor + Up * 35.f, 140.f);
	Stretch(Fittings[1], Tip, Tip + Up * 20.f, 170.f);
	Stretch(Fittings[2], Tip + Up * 15.f, Tip + Up * 50.f, 150.f);
	Stretch(Fittings[3], Tip + Up * 45.f, NozzleTop + Up * 5.f, 110.f);

	// L'arche suit la distance à franchir, sans monter jusqu'à la grue.
	const double Rise = FMath::Clamp(FVector::Dist(Anchor, NozzleTop) * 0.25, 90.0, 250.0);
	const FVector C1 = Anchor + Up * Rise + TowardsTrack * (K * 30.0);
	const FVector C2 = NozzleTop + Up * Rise;
	auto Point = [&](float T)
	{
		const double S = 1.0 - T;
		return Anchor * (S * S * S) + C1 * (3.0 * S * S * T) + C2 * (3.0 * S * T * T) + NozzleTop * (static_cast<double>(T) * T * T);
	};

	// Deux diamètres alternés donnent les anneaux. Quand le contenu passe, un renflement parcourt le tuyau.
	const float FlowSign = bToWagon ? -1.f : 1.f;
	FVector Previous = Point(0.f);
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		const FVector Next = Point(static_cast<float>(Index + 1) / SegmentCount);
		float Diameter = HoseDiameter * (Index % 2 ? 1.1f : 1.f);
		if (FlowTime > 0.f)
		{
			const float Wave = FMath::Max(0.f, FMath::Sin(static_cast<float>(Index) / SegmentCount * 10.f + FlowSign * FlowTime * 4.2f));
			Diameter *= 1.f + 0.35f * FMath::Pow(Wave, 4.f);
		}
		// Un léger recouvrement évite les fentes dans les courbes.
		const FVector Overlap = (Next - Previous) * 0.2;
		Stretch(Segments[Index], Previous - Overlap, Next + Overlap, Diameter);
		Previous = Next;
	}
}
