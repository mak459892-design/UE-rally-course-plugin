#include "RallyCourseActor.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "StaticMeshResources.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#if WITH_EDITOR
#include "Landscape.h"
#include "LandscapePatchComponent.h"
#include "LandscapeTexturePatch.h"
#include "LandscapeComponent.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "LandscapeEdit.h"
#include "ScopedTransaction.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Misc/MessageDialog.h"
#include "Serialization/BufferArchive.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#endif

namespace RallyCoursePrivate
{
static float ApplyInterpolation(float T, const FRallyInterpolationSettings& Settings)
{
    T = FMath::Clamp(T, 0.0f, 1.0f);
    if (!Settings.bEnabled) return T;

    const float Influence = FMath::Clamp(Settings.Influence, 0.0f, 1.0f);
    if (Influence <= KINDA_SMALL_NUMBER) return T;
    const float Start = (1.0f - Influence) * 0.5f;
    const float LocalT = FMath::Clamp((T - Start) / Influence, 0.0f, 1.0f);

    float Shaped = LocalT;
    switch (Settings.Mode)
    {
    case ERallyInterpolationMode::SmoothStep:
        Shaped = LocalT * LocalT * (3.0f - 2.0f * LocalT);
        break;
    case ERallyInterpolationMode::Cubic:
        Shaped = LocalT * LocalT * LocalT * (LocalT * (LocalT * 6.0f - 15.0f) + 10.0f);
        break;
    default:
        break;
    }
    Shaped = FMath::Lerp(LocalT, Shaped, FMath::Clamp(Settings.Strength, 0.0f, 1.0f));
    return FMath::Lerp(T, Shaped, Influence);
}

static float InterpolateValue(float A, float B, float T, const FRallyInterpolationSettings& Settings)
{
    return FMath::Lerp(A, B, ApplyInterpolation(T, Settings));
}

static FRallyInterpolationSettings BlendInterpolationSettings(const FRallyInterpolationSettings& A, const FRallyInterpolationSettings& B, float T)
{
    FRallyInterpolationSettings Result;
    Result.bEnabled = T < 0.5f ? A.bEnabled : B.bEnabled;
    Result.Strength = FMath::Lerp(A.Strength, B.Strength, T);
    Result.Influence = FMath::Lerp(A.Influence, B.Influence, T);
    Result.Mode = T < 0.5f ? A.Mode : B.Mode;
    return Result;
}

static float CrownOffset(const FRallyCrownSettings& Crown, float LateralNormalized, float LateralDistance)
{
    if (!Crown.bEnabled || Crown.Shape == ERallyCrownShape::Flat) return 0.0f;

    const float X = FMath::Clamp(LateralNormalized, -1.0f, 1.0f);
    const float ApexX = FMath::GetMappedRangeValueClamped(FVector2D(0.0f, 1.0f), FVector2D(-1.0f, 1.0f), Crown.ApexPosition);
    const float DistanceFromApex = FMath::Abs(X - ApexX);
    const float RoundExponent = FMath::Max(1.0f, 1.0f + Crown.Roundness * 4.0f);
    const float RoundedProfile = 1.0f - FMath::Pow(FMath::Clamp(DistanceFromApex, 0.0f, 1.0f), RoundExponent);

    float Result = 0.0f;
    switch (Crown.Shape)
    {
    case ERallyCrownShape::CenterHigh:
        Result = Crown.Height * RoundedProfile;
        break;
    case ERallyCrownShape::CenterLow:
        Result = -Crown.Height * RoundedProfile;
        break;
    case ERallyCrownShape::OneSideSlope:
        Result = Crown.Height * (1.0f - (X + 1.0f) * 0.5f);
        break;
    case ERallyCrownShape::Custom:
        Result = Crown.Height * RoundedProfile;
        break;
    default:
        break;
    }
    return Result + Crown.Slope * LateralDistance;
}

static FVector ToLocalPosition(const UProceduralMeshComponent* Mesh, const FVector& WorldPosition)
{
    return Mesh->GetComponentTransform().InverseTransformPosition(WorldPosition);
}

static FVector ToLocalNormal(const UProceduralMeshComponent* Mesh, const FVector& WorldNormal)
{
    return Mesh->GetComponentTransform().InverseTransformVectorNoScale(WorldNormal).GetSafeNormal();
}
}

ARallyCourseActor::ARallyCourseActor()
{
    PrimaryActorTick.bCanEverTick = false;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    CenterlineSpline = CreateDefaultSubobject<USplineComponent>(TEXT("CenterlineSpline"));
    CenterlineSpline->SetupAttachment(Root);
    RoadMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RoadMesh"));
    RoadMesh->SetupAttachment(Root);
    RoadMesh->SetVisibility(true);
    RoadMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
    LaneMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LaneMesh"));
    LaneMesh->SetupAttachment(Root);
    AccessoryMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("AccessoryMesh"));
    AccessoryMesh->SetupAttachment(Root);
    JunctionMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("JunctionMesh"));
    JunctionMesh->SetupAttachment(Root);
    EditorHandleComponent = CreateDefaultSubobject<URallyCourseHandleComponent>(TEXT("EditorHandleComponent"));
    EditorHandleComponent->SetupAttachment(Root);
    EditorHandleComponent->SetHiddenInGame(true);
    EditorHandleComponent->SetVisibility(true);
    EnvironmentGenerationBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("EnvironmentGenerationBounds"));
    EnvironmentGenerationBounds->SetupAttachment(Root);
    EnvironmentGenerationBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    EnvironmentGenerationBounds->SetHiddenInGame(true);
}

void ARallyCourseActor::RebuildCourse()
{
    if (!CourseData)
    {
        ClearEnvironment();
        CenterlineSpline->ClearSplinePoints(false);
        CenterlineSpline->UpdateSpline();
        RoadMesh->ClearAllMeshSections();
        LaneMesh->ClearAllMeshSections();
        AccessoryMesh->ClearAllMeshSections();
        JunctionMesh->ClearAllMeshSections();
        JunctionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        for (UProceduralMeshComponent* CollisionMesh : SegmentCollisionMeshes)
        {
            if (CollisionMesh) CollisionMesh->DestroyComponent();
        }
        SegmentCollisionMeshes.Reset();
        for (UProceduralMeshComponent* CollisionMesh : JunctionCollisionMeshes)
        {
            if (CollisionMesh) CollisionMesh->DestroyComponent();
        }
        JunctionCollisionMeshes.Reset();
        return;
    }
    CourseData->EnsureValidIds();
    if (!bSkipSharpJunctionWarningForPropertyChange && !ConfirmSharpJunctions()) return;
    RebuildSplineFromNodes();
    RebuildRoadOnly();
    RebuildLanesOnly();
    RebuildAccessoriesOnly();
    RebuildEnvironment();
}

bool ARallyCourseActor::ConfirmSharpJunctions() const
{
#if WITH_EDITOR
    if (!CourseData || CourseData->Nodes.Num() == 0) return true;
    FString WarningText;
    const float Threshold = FMath::Clamp(JunctionAngleWarningThreshold, 1.0f, 179.0f);

    for (const FRallyCourseNode& Node : CourseData->Nodes)
    {
        TArray<const FRallyCourseSegment*> IncomingSegments;
        TArray<const FRallyCourseSegment*> OutgoingSegments;
        for (const FRallyCourseSegment& Segment : CourseData->Segments)
        {
            if (Segment.EndNodeId == Node.Id) IncomingSegments.Add(&Segment);
            if (Segment.StartNodeId == Node.Id) OutgoingSegments.Add(&Segment);
        }
        for (const FRallyCourseSegment* Incoming : IncomingSegments)
        {
            const FRallyCourseNode* IncomingStart = CourseData->FindNode(Incoming->StartNodeId);
            if (!IncomingStart) continue;
            const FVector IncomingDirection = (Node.Location - IncomingStart->Location).GetSafeNormal();
            for (const FRallyCourseSegment* Outgoing : OutgoingSegments)
            {
                if (Incoming == Outgoing) continue;
                const FRallyCourseNode* OutgoingEnd = CourseData->FindNode(Outgoing->EndNodeId);
                if (!OutgoingEnd) continue;
                const FVector OutgoingDirection = (OutgoingEnd->Location - Node.Location).GetSafeNormal();
                if (IncomingDirection.IsNearlyZero() || OutgoingDirection.IsNearlyZero()) continue;
                const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(IncomingDirection, OutgoingDirection), -1.0f, 1.0f)));
                if (Angle <= Threshold) continue;

                const FRallyRoadSettings IncomingSettings = EvaluateSettings(*Incoming, 1.0f);
                const FRallyRoadSettings OutgoingSettings = EvaluateSettings(*Outgoing, 0.0f);
                FString DifficultSettings = TEXT("Node位置・接線");
                if (!FMath::IsNearlyEqual(IncomingSettings.BankAngle, OutgoingSettings.BankAngle, 0.5f)) DifficultSettings += TEXT("、バンク角");
                if (!FMath::IsNearlyEqual(IncomingSettings.Width, OutgoingSettings.Width, 1.0f)) DifficultSettings += TEXT("、道路幅");
                if (IncomingSettings.RoadType != OutgoingSettings.RoadType) DifficultSettings += TEXT("、路面種類");
                WarningText += FString::Printf(TEXT("\n・Segment %s → Segment %s\n  接続角度: %.1f度 / 閾値: %.1f度\n  接続が難しい設定: %s\n"),
                    *Incoming->Id.ToString(), *Outgoing->Id.ToString(), Angle, Threshold, *DifficultSettings);
            }
        }
    }
    if (WarningText.IsEmpty()) return true;

    const FText Message = FText::FromString(
        FString(TEXT("Segment間の接続角度が急で、設定を維持したまま滑らかに接続できない可能性があります。\n\n")) + WarningText +
        TEXT("\nYes: バンク角などの設定を無視して、道路を強制生成します。\nNo: 生成をキャンセルします。Nodeや設定を調整してください。"));
    return FMessageDialog::Open(EAppMsgType::YesNo, Message) == EAppReturnType::Yes;
#else
    return true;
#endif
}

void ARallyCourseActor::RebuildCourseFromCenterlineSpline()
{
    SyncNodesFromCenterlineSpline();
    RebuildCourse();
}

void ARallyCourseActor::SyncNodesFromCenterlineSpline()
{
#if WITH_EDITOR
    if (!CourseData || !CenterlineSpline) return;
    const int32 SplinePointCount = CenterlineSpline->GetNumberOfSplinePoints();
    if (SplinePointCount != CourseData->Nodes.Num() || SplinePointCount == 0) return;

    bool bChanged = false;
    for (int32 Index = 0; Index < SplinePointCount; ++Index)
    {
        const FVector SplineWorldLocation = CenterlineSpline->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::World);
        const bool bLocationChanged = !CourseData->Nodes[Index].Location.Equals(SplineWorldLocation, 0.01f);
        if (bLocationChanged)
        {
            CourseData->Nodes[Index].Location = SplineWorldLocation;
            bChanged = true;
        }

        const FVector SplineArriveTangent = CenterlineSpline->GetArriveTangentAtSplinePoint(Index, ESplineCoordinateSpace::World);
        const FVector SplineLeaveTangent = CenterlineSpline->GetLeaveTangentAtSplinePoint(Index, ESplineCoordinateSpace::World);
        const bool bTangentsChanged = !CourseData->Nodes[Index].ArriveTangent.Equals(SplineArriveTangent, 0.01f) ||
            !CourseData->Nodes[Index].LeaveTangent.Equals(SplineLeaveTangent, 0.01f);
        if (bTangentsChanged && !bLocationChanged)
        {
            CourseData->Nodes[Index].ArriveTangent = SplineArriveTangent;
            CourseData->Nodes[Index].LeaveTangent = SplineLeaveTangent;
            CourseData->Nodes[Index].bAutoTangent = false;
            bChanged = true;
        }
    }
    if (bChanged)
    {
        CourseData->Modify();
        CourseData->MarkPackageDirty();
        MarkPackageDirty();
        UE_LOG(LogTemp, Display, TEXT("RallyCourse: CenterlineSpline point locations synchronized to CourseData Nodes."));
    }
#endif
}

void ARallyCourseActor::RebuildRoadOnly()
{
    RebuildSplineFromNodes();
    BuildRoadMesh();
    BuildJunctionMesh();
    BuildSegmentCollisionMeshes();
    ApplyGeneratedPhysicalMaterial();
}

void ARallyCourseActor::RebuildLanesOnly()
{
    RebuildSplineFromNodes();
    BuildLaneMesh();
}

void ARallyCourseActor::RebuildAccessoriesOnly()
{
    RebuildSplineFromNodes();
    BuildAccessoryMesh();
}

void ARallyCourseActor::RebuildEnvironment()
{
    if (!bEnableEnvironmentGeneration || !EnvironmentPCGGraph)
    {
        ClearEnvironment();
        return;
    }

    if (EnvironmentGenerationBounds)
    {
        const float Radius = FMath::Max(100.0f, EnvironmentGenerationRadius);
        FBox CourseBounds(EForceInit::ForceInit);
        if (CourseData)
        {
            for (const FRallyCourseNode& Node : CourseData->Nodes) CourseBounds += Node.Location;
        }
        if (CourseBounds.IsValid)
        {
            const FVector CourseCenter = CourseBounds.GetCenter();
            const FVector CourseExtent = CourseBounds.GetExtent();
            EnvironmentGenerationBounds->SetWorldLocation(CourseCenter);
            EnvironmentGenerationBounds->SetBoxExtent(FVector(
                CourseExtent.X + Radius,
                CourseExtent.Y + Radius,
                FMath::Max(1000.0f, CourseExtent.Z + Radius * 0.25f)));
        }
        else
        {
            EnvironmentGenerationBounds->SetBoxExtent(FVector(Radius, Radius, FMath::Max(1000.0f, Radius * 0.25f)));
        }
    }

    if (EnvironmentPCGComponent)
    {
        EnvironmentPCGComponent->CleanupLocal(true);
        EnvironmentPCGComponent->SetGraph(EnvironmentPCGGraph);
        EnvironmentPCGComponent->Generate();
    }
    else
    {
        BuildEnvironmentPCG();
    }
}

void ARallyCourseActor::ClearEnvironment()
{
    if (EnvironmentPCGComponent)
    {
        EnvironmentPCGComponent->CleanupLocal(true);
        RemoveInstanceComponent(EnvironmentPCGComponent);
        EnvironmentPCGComponent->DestroyComponent();
        EnvironmentPCGComponent = nullptr;
    }
}

void ARallyCourseActor::CreateEnvironmentPCGGraphAsset()
{
#if WITH_EDITOR
    FString PackagePath = EnvironmentPCGGraphAssetPath.TrimStartAndEnd();
    if (PackagePath.IsEmpty()) PackagePath = TEXT("/Game/RallyCourse/PCG/PCG_RallyEnvironment");
    if (!PackagePath.StartsWith(TEXT("/Game/")))
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: PCG graph asset path must be under /Game/: %s"), *PackagePath);
        return;
    }
    FString PackageName;
    FString AssetName;
    PackagePath.Split(TEXT("/"), &PackageName, &AssetName, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    if (PackageName.IsEmpty() || AssetName.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Invalid PCG graph asset path: %s"), *PackagePath);
        return;
    }
    UPackage* Package = CreatePackage(*PackagePath);
    if (!Package) return;
    UPCGGraph* Graph = FindObject<UPCGGraph>(Package, *AssetName);
    if (!Graph)
    {
        Graph = NewObject<UPCGGraph>(Package, *AssetName, RF_Public | RF_Standalone);
        if (!Graph) return;
        FAssetRegistryModule::AssetCreated(Graph);
    }
    Package->MarkPackageDirty();
    EnvironmentPCGGraph = Graph;
    MarkPackageDirty();
    UE_LOG(LogTemp, Display, TEXT("RallyCourse: PCG graph asset created or reused: %s"), *PackagePath);
#else
    UE_LOG(LogTemp, Warning, TEXT("RallyCourse: PCG graph asset creation is available only in an Editor build."));
#endif
}

void ARallyCourseActor::ImportSectionShapeFiles()
{
#if WITH_EDITOR
    IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
    if (!DesktopPlatform) return;
    TArray<FString> Filenames;
    const FString Filter = TEXT("Section Meshes (*.fbx;*.obj;*.gltf;*.glb)|*.fbx;*.obj;*.gltf;*.glb|All Files (*.*)|*.*");
    if (!DesktopPlatform->OpenFileDialog(nullptr, TEXT("Import Rally Section Shapes"), FPaths::ProjectDir(), TEXT(""), Filter, EFileDialogFlags::Multiple, Filenames)) return;
    FString DestinationPath = SectionShapeImportPath.TrimStartAndEnd();
    if (DestinationPath.IsEmpty()) DestinationPath = TEXT("/Game/RallyCourse/Profiles");
    if (!DestinationPath.StartsWith(TEXT("/Game/")))
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: SectionShapeImportPath must be under /Game/: %s"), *DestinationPath);
        return;
    }
    const TArray<UObject*> ImportedObjects = FAssetToolsModule::GetModule().Get().ImportAssets(Filenames, DestinationPath);
    int32 AddedCount = 0;
    for (UObject* ImportedObject : ImportedObjects)
    {
        if (UStaticMesh* Mesh = Cast<UStaticMesh>(ImportedObject))
        {
            SectionShapeLibrary.AddUnique(Mesh);
            ++AddedCount;
        }
    }
    if (AddedCount > 0)
    {
        Modify();
        MarkPackageDirty();
        UE_LOG(LogTemp, Display, TEXT("RallyCourse: Imported %d section shape mesh(es)."), AddedCount);
    }
#else
    UE_LOG(LogTemp, Warning, TEXT("RallyCourse: section shape import is available only in an Editor build."));
#endif
}

void ARallyCourseActor::BuildEnvironmentPCG()
{
    if (!EnvironmentPCGGraph || !GetWorld()) return;

    EnvironmentPCGComponent = NewObject<UPCGComponent>(this, TEXT("RallyEnvironmentPCG"));
    if (!EnvironmentPCGComponent) return;
    EnvironmentPCGComponent->CreationMethod = EComponentCreationMethod::Instance;
    AddInstanceComponent(EnvironmentPCGComponent);
    EnvironmentPCGComponent->RegisterComponent();
    EnvironmentPCGComponent->SetGraph(EnvironmentPCGGraph);
    EnvironmentPCGComponent->Generate();
}

bool ARallyCourseActor::BackupLandscapeHeightmapToFile(const TArray<uint16>& HeightData, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY) const
{
#if WITH_EDITOR
    if (!bAutomaticallyBackupLandscapeHeightmap || HeightData.Num() == 0) return false;
    const FString Directory = LandscapeHeightmapBackupDirectory.Path.IsEmpty()
        ? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("RallyCourseHeightmaps"))
        : LandscapeHeightmapBackupDirectory.Path;
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString SafeActorName = GetName().Replace(TEXT("/"), TEXT("_"));
    const FString Timestamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
    const FString Filename = FString::Printf(TEXT("%s_%s_%d_%d_%d_%d.rallyheightmap"),
        *SafeActorName, *Timestamp, MinX, MinY, MaxX, MaxY);
    const FString FilePath = FPaths::Combine(Directory, Filename);
    FBufferArchive Archive;
    int32 Version = 1;
    Archive << Version;
    Archive << MinX;
    Archive << MinY;
    Archive << MaxX;
    Archive << MaxY;
    Archive << const_cast<TArray<uint16>&>(HeightData);
    const bool bSaved = FFileHelper::SaveArrayToFile(Archive, *FilePath);
    Archive.FlushCache();
    Archive.Empty();
    if (!bSaved)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Failed to back up Landscape heightmap to '%s'."), *FilePath);
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape heightmap backup written to '%s'."), *FilePath);
    }
    return bSaved;
#else
    return false;
#endif
}

void ARallyCourseActor::RestorePreviousLandscapeIfTargetChanged()
{
#if WITH_EDITOR
    if (!LandscapeCutBaselineLandscape || LandscapeCutBaselineLandscape == TargetLandscape ||
        LandscapeCutBaselineHeightData.Num() == 0 || LandscapeCutAppliedHeightData.Num() != LandscapeCutBaselineHeightData.Num()) return;
    ULandscapeInfo* PreviousLandscapeInfo = LandscapeCutBaselineLandscape->GetLandscapeInfo();
    const int32 PreviousWidth = LandscapeCutBaselineMaxX - LandscapeCutBaselineMinX + 1;
    const int32 PreviousHeight = LandscapeCutBaselineMaxY - LandscapeCutBaselineMinY + 1;
    const int64 PreviousVertexCount = static_cast<int64>(PreviousWidth) * static_cast<int64>(PreviousHeight);
    if (PreviousLandscapeInfo && PreviousWidth > 0 && PreviousHeight > 0 &&
        PreviousVertexCount <= static_cast<int64>(TNumericLimits<int32>::Max()) &&
        LandscapeCutBaselineHeightData.Num() == PreviousVertexCount)
    {
        TArray<uint16> PreviousCurrentData;
        PreviousCurrentData.SetNumUninitialized(LandscapeCutBaselineHeightData.Num());
        FHeightmapAccessor<false> PreviousAccessor(PreviousLandscapeInfo);
        PreviousAccessor.GetDataFast(LandscapeCutBaselineMinX, LandscapeCutBaselineMinY, LandscapeCutBaselineMaxX, LandscapeCutBaselineMaxY, PreviousCurrentData.GetData());
        if (PreviousCurrentData == LandscapeCutAppliedHeightData)
        {
            FScopedTransaction RestoreTransaction(NSLOCTEXT("RallyCourse", "RestorePreviousLandscape", "Restore Previous Rally Landscape"));
            LandscapeCutBaselineLandscape->Modify();
            PreviousLandscapeInfo->Modify();
            FHeightmapAccessor<false> RestorePreviousAccessor(PreviousLandscapeInfo);
            RestorePreviousAccessor.SetData(LandscapeCutBaselineMinX, LandscapeCutBaselineMinY, LandscapeCutBaselineMaxX, LandscapeCutBaselineMaxY, LandscapeCutBaselineHeightData.GetData());
            RestorePreviousAccessor.Flush();
            LandscapeCutBaselineLandscape->MarkPackageDirty();
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Previous Landscape was changed externally; preserving it while switching targets."));
        }
    }
    LandscapeCutBaselineLandscape = nullptr;
    LandscapeCutBaselineHeightData.Reset();
    LandscapeCutAppliedHeightData.Reset();
    LandscapeCutBaselineMinX = 0;
    LandscapeCutBaselineMinY = 0;
    LandscapeCutBaselineMaxX = -1;
    LandscapeCutBaselineMaxY = -1;
#endif
}

bool ARallyCourseActor::ActivateLandscapeSculptLayerAfterPatch()
{
#if WITH_EDITOR
    if (!TargetLandscape)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: 地形編集Layerを有効化できません。対象Landscapeが未設定です。"));
        return false;
    }
    if (LandscapeSculptLayerName.IsNone())
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: 掘削後の地形編集Layer名が空です。"));
        return false;
    }
    if (LandscapeSculptLayerName == LandscapeEditLayerName)
    {
        UE_LOG(LogTemp, Error, TEXT("RallyCourse: 掘削用Patch Layerと通常の地形編集Layerに同じ名前は指定できません。Patch=%s、編集Layer=%s"),
            *LandscapeEditLayerName.ToString(), *LandscapeSculptLayerName.ToString());
        return false;
    }
    if (!bUseLandscapeEditLayer)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscape Edit Layersが無効なため、掘削後の通常地形編集Layerを有効化できません。LandscapeでEdit Layersを有効にしてください。"));
        return false;
    }

    ULandscapeEditLayerBase* SculptLayer = TargetLandscape->GetEditLayer(LandscapeSculptLayerName);
    if (!SculptLayer)
    {
        SculptLayer = TargetLandscape->CreateEditLayer_Script(
            LandscapeSculptLayerName, ULandscapeEditLayerBase::StaticClass());
        if (!SculptLayer)
        {
            UE_LOG(LogTemp, Error, TEXT("RallyCourse: 通常のLandscape編集Layer '%s' を作成できませんでした。"), *LandscapeSculptLayerName.ToString());
            return false;
        }
        UE_LOG(LogTemp, Display, TEXT("RallyCourse: 掘削後の通常Landscape編集Layer '%s' を作成しました。"), *LandscapeSculptLayerName.ToString());
    }

    TargetLandscape->Modify();
    TargetLandscape->SetEditingLayer(SculptLayer->GetGuid());
    TargetLandscape->MarkPackageDirty();

    // Patch Edit Layer自体はLandscape Sculpt/Paintの対象にできないため、
    // 掘削結果を保持したまま通常Layerをアクティブにする。Patchは有効なままなので、
    // 掘削形状は残り、通常LayerへのスカルプトはPatchより上の編集結果になる。
    if (GEditor)
    {
        GEditor->SelectNone(false, true, false);
        GEditor->RedrawLevelEditingViewports();
    }
    UE_LOG(LogTemp, Display, TEXT("RallyCourse: 掘削後の地形編集を有効化しました。Active Edit Layer=%s、Patch=%s"),
        *LandscapeSculptLayerName.ToString(), LandscapeRoadPatchComponent ? *LandscapeRoadPatchComponent->GetName() : TEXT("なし"));
    return true;
#else
    return false;
#endif
}

void ARallyCourseActor::EnableLandscapeSculptingAfterPatch()
{
#if WITH_EDITOR
    ActivateLandscapeSculptLayerAfterPatch();
#else
    UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscapeの地形編集切り替えはEditorビルドでのみ利用できます。"));
#endif
}

void ARallyCourseActor::RebuildLandscapeHeightmap()
{
#if WITH_EDITOR
    UE_LOG(LogTemp, Warning, TEXT("RallyCourse build marker a9bde78: RebuildLandscapeHeightmap started (official LandscapeEditDataInterface path)."));
    RestorePreviousLandscapeIfTargetChanged();
    if (!TargetLandscape || !CourseData)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscapeの掘削・盛土を実行できません。対象Landscape=%s、CourseData=%sを確認してください。"),
            TargetLandscape ? TEXT("設定済み") : TEXT("未設定"), CourseData ? TEXT("設定済み") : TEXT("未設定"));
        return;
    }
    if (bUseLandscapeEditLayer && LandscapeEditLayerName.IsNone())
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: LandscapeEditLayerName is empty."));
        return;
    }
    // LandscapeにEdit Layerがある場合、合成結果を直接書き換えてはいけません。
    // 直接Heightmapを書き換えてからForceUpdateLayersContent()を呼ぶと、レイヤー合成時に
    // 元のレイヤーデータで上書きされ、近距離だけ変化して遠距離・Landscapeモードで
    // 元へ戻る症状になります。RallyCourse専用レイヤーを必ず編集対象にします。
    ULandscapeEditLayerBase* RallyCourseEditLayer = TargetLandscape->GetEditLayer(LandscapeEditLayerName);
    if (!RallyCourseEditLayer)
    {
        RallyCourseEditLayer = TargetLandscape->CreateEditLayer_Script(
            LandscapeEditLayerName, ULandscapeEditLayerBase::StaticClass());
        if (RallyCourseEditLayer)
        {
            TargetLandscape->Modify();
            TargetLandscape->MarkPackageDirty();
            UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape Edit Layer '%s' をUE5.9正式APIで自動作成しました。"), *LandscapeEditLayerName.ToString());
        }
    }
    const bool bWriteToRallyCourseEditLayer = RallyCourseEditLayer != nullptr;
    if (bUseLandscapeEditLayer && !bWriteToRallyCourseEditLayer)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: 指定されたLandscape Edit Layer '%s'を作成または取得できないため、処理を中止します。"), *LandscapeEditLayerName.ToString());
        return;
    }
    if (bWriteToRallyCourseEditLayer)
    {
        TargetLandscape->SetEditingLayer(RallyCourseEditLayer->GetGuid());
        UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape Edit Layer '%s' に正式なLandscape編集APIで書き込みます。"), *LandscapeEditLayerName.ToString());
    }

    ULandscapeInfo* LandscapeInfo = TargetLandscape->GetLandscapeInfo();
    if (!LandscapeInfo)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: 対象LandscapeからLandscapeInfoを取得できません。"));
        return;
    }
    FIntRect LandscapeExtent;
    if (!LandscapeInfo->GetLandscapeExtent(LandscapeExtent))
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscapeの編集範囲を取得できません。"));
        return;
    }

    struct FRoadHeightSample
    {
        FVector LandscapeLocalLocation = FVector::ZeroVector;
        float WorldSurfaceZ = 0.0f;
        bool bExactBoundary = false;
    };
    struct FAccessoryBoundaryLine
    {
        FVector2D Start = FVector2D::ZeroVector;
        FVector2D End = FVector2D::ZeroVector;
        float StartWorldZ = 0.0f;
        float EndWorldZ = 0.0f;
    };
    const FTransform LandscapeTransform = TargetLandscape->GetActorTransform();
    const FTransform WorldToLandscape = LandscapeTransform.Inverse();
    TArray<FRoadHeightSample> Samples;
    TArray<FAccessoryBoundaryLine> AccessoryBoundaryLines;
    const int32 SamplesPerSegmentForLandscape = FMath::Max(8, SamplesPerSegment * 4);
    FBox2D RoadBounds(EForceInit::ForceInit);
    float DistanceBeforeSegment = 0.0f;
    const TArray<int32> OrderedLandscapeSegments = GetOrderedSegmentIndices();
    for (const int32 OrderedIndex : OrderedLandscapeSegments)
    {
        const FRallyCourseSegment& Segment = CourseData->Segments[OrderedIndex];
        const float SegmentLength = EstimateSegmentDistance(Segment, 1.0f);
        for (int32 SampleIndex = 0; SampleIndex <= SamplesPerSegmentForLandscape; ++SampleIndex)
        {
            const float Alpha = static_cast<float>(SampleIndex) / SamplesPerSegmentForLandscape;
            FVector Location, Forward, Right;
            if (!GetSegmentFrame(Segment, Alpha, Location, Forward, Right)) continue;
            const FRallyRoadSettings Settings = EvaluateSettings(Segment, Alpha);
            const float BankAngle = GetContinuousBankAngle(Segment, Alpha);
            const FVector BankedRight = FQuat(Forward, FMath::DegreesToRadians(BankAngle)).RotateVector(Right).GetSafeNormal();
            const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
            const float HalfWidth = FMath::Max(1.0f, Settings.Width * 0.5f);
            for (int32 CrossIndex = 0; CrossIndex <= 4; ++CrossIndex)
            {
                const float LateralNormalized = static_cast<float>(CrossIndex) / 4.0f * 2.0f - 1.0f;
                const float LateralDistance = LateralNormalized * HalfWidth;
                const float Crown = RallyCoursePrivate::CrownOffset(Settings.Crown, LateralNormalized, LateralDistance);
                const float NoiseInput = (DistanceBeforeSegment + EstimateSegmentDistance(Segment, Alpha)) * 0.02f + LateralNormalized * 3.0f;
                const float Roughness = FMath::PerlinNoise1D(NoiseInput) * Settings.Roughness * 10.0f;
                const FVector SurfaceLocation = Location + BankedRight * LateralDistance + SurfaceUp * (Crown + Roughness);
                const FVector LocalLocation = WorldToLandscape.TransformPosition(SurfaceLocation);
                Samples.Add({ LocalLocation, static_cast<float>(SurfaceLocation.Z), false });
                RoadBounds += FVector2D(LocalLocation.X, LocalLocation.Y);
            }
        }
        DistanceBeforeSegment += SegmentLength;
    }
    for (const FRallyCourseSegment& Segment : CourseData->Segments)
    {
        for (const FRallyAccessorySettings& Accessory : Segment.Accessories)
        {
            if (!Accessory.bEnabled || Accessory.EndAlpha <= Accessory.StartAlpha || Accessory.Side == 0) continue;
            const bool bIsRoadEdgeAccessory = Accessory.Category == ERallyAccessoryCategory::Sidewalk ||
                Accessory.Category == ERallyAccessoryCategory::Fence || Accessory.Category == ERallyAccessoryCategory::RetainingWall ||
                Accessory.Category == ERallyAccessoryCategory::GuardRail || Accessory.Category == ERallyAccessoryCategory::Curb ||
                Accessory.Category == ERallyAccessoryCategory::Drainage;
            if (!bIsRoadEdgeAccessory) continue;
            if (Accessory.Category == ERallyAccessoryCategory::GuardRail && !Accessory.ImportedProfile) continue;

            const bool bUsesFencePostMesh = Accessory.Category == ERallyAccessoryCategory::Fence && Accessory.PostMesh;
            if (!bUsesFencePostMesh && !Accessory.ImportedProfile) continue;
            const UStaticMesh* BoundaryMesh = bUsesFencePostMesh ? Accessory.PostMesh.Get() : Accessory.ImportedProfile.Get();
            float ProfileMinY = TNumericLimits<float>::Max();
            float ProfileMaxY = TNumericLimits<float>::Lowest();
            float ProfileMinZ = TNumericLimits<float>::Max();
            float ProfileMaxZ = TNumericLimits<float>::Lowest();
            bool bHasProfileBounds = false;
            TArray<FVector> BoundaryProfileVertices;
            if (BoundaryMesh)
            {
                const FStaticMeshRenderData* RenderData = BoundaryMesh->GetRenderData();
                if (RenderData && RenderData->LODResources.Num() > 0)
                {
                    const FStaticMeshLODResources& LOD = RenderData->LODResources[0];
                    for (uint32 VertexIndex = 0; VertexIndex < LOD.VertexBuffers.PositionVertexBuffer.GetNumVertices(); ++VertexIndex)
                    {
                        const FVector Vertex(LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(VertexIndex));
                        BoundaryProfileVertices.Add(Vertex);
                        ProfileMinY = FMath::Min(ProfileMinY, Vertex.Y);
                        ProfileMaxY = FMath::Max(ProfileMaxY, Vertex.Y);
                        ProfileMinZ = FMath::Min(ProfileMinZ, Vertex.Z);
                        ProfileMaxZ = FMath::Max(ProfileMaxZ, Vertex.Z);
                        bHasProfileBounds = true;
                    }
                }
            }
            if (!bHasProfileBounds)
            {
                ProfileMinY = 0.0f;
                ProfileMaxY = 0.0f;
                ProfileMinZ = 0.0f;
                ProfileMaxZ = 0.0f;
            }

            const int32 SideSign = Accessory.Side < 0 ? -1 : 1;
            const float EffectiveScaleX = FMath::Max(0.01f, FMath::Abs(Accessory.Scale.X));
            const float EffectiveScaleY = FMath::Max(0.01f, FMath::Abs(Accessory.Scale.Y));
            // Profile.Y is multiplied by SideSign in ProfileVertexAt. Therefore the
            // largest profile Y is the physical outer edge on both road sides.
            const float OuterProfileY = ProfileMaxY;
            const float InnerProfileY = ProfileMinY;
            const float OuterProfileTolerance = FMath::Max(0.1f, (ProfileMaxY - ProfileMinY) * 0.01f);
            float OuterProfileTopZ = ProfileMaxZ;
            float OuterProfileBottomZ = ProfileMinZ;
            float InnerProfileTopZ = ProfileMaxZ;
            bool bHasOuterProfileBoundary = false;
            bool bHasInnerProfileBoundary = false;
            if (BoundaryProfileVertices.Num() > 0)
            {
                OuterProfileTopZ = TNumericLimits<float>::Lowest();
                OuterProfileBottomZ = TNumericLimits<float>::Max();
                InnerProfileTopZ = TNumericLimits<float>::Lowest();
                for (const FVector& Vertex : BoundaryProfileVertices)
                {
                    if (FMath::Abs(Vertex.Y - OuterProfileY) <= OuterProfileTolerance)
                    {
                        OuterProfileTopZ = FMath::Max(OuterProfileTopZ, Vertex.Z);
                        OuterProfileBottomZ = FMath::Min(OuterProfileBottomZ, Vertex.Z);
                        bHasOuterProfileBoundary = true;
                    }
                    if (FMath::Abs(Vertex.Y - InnerProfileY) <= OuterProfileTolerance)
                    {
                        InnerProfileTopZ = FMath::Max(InnerProfileTopZ, Vertex.Z);
                        bHasInnerProfileBoundary = true;
                    }
                }
                if (!bHasOuterProfileBoundary)
                {
                    OuterProfileTopZ = ProfileMaxZ;
                    OuterProfileBottomZ = ProfileMinZ;
                }
                if (!bHasInnerProfileBoundary) InnerProfileTopZ = ProfileMaxZ;
            }
            const bool bIsRetainingWall = Accessory.Category == ERallyAccessoryCategory::RetainingWall;
            if (bIsRetainingWall && (!bHasOuterProfileBoundary || !bHasInnerProfileBoundary))
            {
                UE_LOG(LogTemp, Warning, TEXT("RallyCourse: RetainingWall profile has no resolvable inner/outer boundary at Y extremes; Landscape boundary was skipped."));
                continue;
            }
            const float StartDistance = EstimateSegmentDistance(Segment, Accessory.StartAlpha);
            const float EndDistance = EstimateSegmentDistance(Segment, Accessory.EndAlpha);
            const float AccessoryLength = FMath::Max(0.0f, EndDistance - StartDistance);
            const float EffectiveEndSlopeLength = FMath::Min(FMath::Max(0.0f, Accessory.RetainingWallEndSlopeLength), AccessoryLength * 0.5f);
            const int32 BoundarySamples = FMath::Max(2, FMath::CeilToInt((Accessory.EndAlpha - Accessory.StartAlpha) * SamplesPerSegmentForLandscape));
            FVector2D PreviousBoundaryXY = FVector2D::ZeroVector;
            float PreviousBoundaryWorldZ = 0.0f;
            bool bHasPreviousBoundary = false;
            FVector2D PreviousInnerBoundaryXY = FVector2D::ZeroVector;
            float PreviousInnerBoundaryWorldZ = 0.0f;
            bool bHasPreviousInnerBoundary = false;
            for (int32 SampleIndex = 0; SampleIndex <= BoundarySamples; ++SampleIndex)
            {
                const float Alpha = FMath::Lerp(Accessory.StartAlpha, Accessory.EndAlpha, static_cast<float>(SampleIndex) / BoundarySamples);
                FVector Location, Forward, Right;
                if (!GetSegmentFrame(Segment, Alpha, Location, Forward, Right)) continue;
                const FRallyRoadSettings Settings = EvaluateSettings(Segment, Alpha);
                const float HalfWidth = FMath::Max(1.0f, Settings.Width * 0.5f);
                const FVector BankedRight = FQuat(Forward, FMath::DegreesToRadians(Settings.BankAngle)).RotateVector(Right).GetSafeNormal();
                const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
                const float EdgeOffset = static_cast<float>(SideSign) * (HalfWidth + Accessory.RoadEdgeOffset + OuterProfileY * EffectiveScaleX);
                const float InnerEdgeOffset = static_cast<float>(SideSign) * (HalfWidth + Accessory.RoadEdgeOffset + InnerProfileY * EffectiveScaleX);
                const float AlphaDistance = EstimateSegmentDistance(Segment, Alpha);
                float EndSlopeFactor = 1.0f;
                if (Accessory.Category == ERallyAccessoryCategory::RetainingWall && EffectiveEndSlopeLength > KINDA_SMALL_NUMBER)
                {
                    EndSlopeFactor = FMath::Min(1.0f, FMath::Min(
                        FMath::Max(0.0f, AlphaDistance - StartDistance) / EffectiveEndSlopeLength,
                        FMath::Max(0.0f, EndDistance - AlphaDistance) / EffectiveEndSlopeLength));
                }
                const bool bConnectRetainingWallBottom = bIsRetainingWall &&
                    (Accessory.HeightOffset < 0.0f || Accessory.HeightOffset + OuterProfileBottomZ * EffectiveScaleY < 0.0f);
                const float RetainingWallTopBoundaryZ = bConnectRetainingWallBottom ? InnerProfileTopZ : OuterProfileTopZ;
                const float AccessoryTopOffset = bUsesFencePostMesh
                    ? Accessory.HeightOffset + FMath::Max(1.0f, Accessory.PostHeight) * EffectiveScaleY
                    : Accessory.Category == ERallyAccessoryCategory::RetainingWall
                    ? (Accessory.HeightOffset + RetainingWallTopBoundaryZ * EffectiveScaleY) * EndSlopeFactor
                    : (Accessory.Category == ERallyAccessoryCategory::Sidewalk || Accessory.Category == ERallyAccessoryCategory::Curb || Accessory.Category == ERallyAccessoryCategory::GuardRail || Accessory.Category == ERallyAccessoryCategory::Drainage
                        ? Accessory.HeightOffset + OuterProfileTopZ * EffectiveScaleY : Accessory.HeightOffset);
                const float RetainingWallBottomOffset = (Accessory.HeightOffset + OuterProfileBottomZ * EffectiveScaleY) * EndSlopeFactor;
                const FVector BoundaryWorldLocation = Location + BankedRight * EdgeOffset + SurfaceUp * (bConnectRetainingWallBottom ? RetainingWallBottomOffset : AccessoryTopOffset);
                const FVector LocalLocation = WorldToLandscape.TransformPosition(BoundaryWorldLocation);
                Samples.Add({ LocalLocation, static_cast<float>(BoundaryWorldLocation.Z), true });
                const FVector2D BoundaryXY(LocalLocation.X, LocalLocation.Y);
                if (bHasPreviousBoundary)
                {
                    AccessoryBoundaryLines.Add({ PreviousBoundaryXY, BoundaryXY, PreviousBoundaryWorldZ, static_cast<float>(BoundaryWorldLocation.Z) });
                }
                PreviousBoundaryXY = BoundaryXY;
                PreviousBoundaryWorldZ = BoundaryWorldLocation.Z;
                bHasPreviousBoundary = true;
                RoadBounds += FVector2D(LocalLocation.X, LocalLocation.Y);
                if (bConnectRetainingWallBottom)
                {
                    const FVector InnerBoundaryWorldLocation = Location + BankedRight * InnerEdgeOffset + SurfaceUp * AccessoryTopOffset;
                    const FVector InnerLocalLocation = WorldToLandscape.TransformPosition(InnerBoundaryWorldLocation);
                    Samples.Add({ InnerLocalLocation, static_cast<float>(InnerBoundaryWorldLocation.Z), true });
                    const FVector2D InnerBoundaryXY(InnerLocalLocation.X, InnerLocalLocation.Y);
                    if (bHasPreviousInnerBoundary)
                    {
                        AccessoryBoundaryLines.Add({ PreviousInnerBoundaryXY, InnerBoundaryXY, PreviousInnerBoundaryWorldZ, static_cast<float>(InnerBoundaryWorldLocation.Z) });
                    }
                    PreviousInnerBoundaryXY = InnerBoundaryXY;
                    PreviousInnerBoundaryWorldZ = InnerBoundaryWorldLocation.Z;
                    bHasPreviousInnerBoundary = true;
                    RoadBounds += FVector2D(InnerLocalLocation.X, InnerLocalLocation.Y);
                    if (SampleIndex == 0 || SampleIndex == BoundarySamples)
                    {
                        AccessoryBoundaryLines.Add({ BoundaryXY, InnerBoundaryXY, static_cast<float>(BoundaryWorldLocation.Z), static_cast<float>(InnerBoundaryWorldLocation.Z) });
                    }
                }
            }
        }
    }
    if (Samples.Num() == 0 || !RoadBounds.bIsValid)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscape掘削・盛土用の道路サンプルがありません。CourseDataのSegmentとNodeを確認してください。"));
        return;
    }

    const FVector LandscapeScale = LandscapeTransform.GetScale3D();
    const float GridScaleX = FMath::Max(KINDA_SMALL_NUMBER, FMath::Abs(LandscapeScale.X));
    const float GridScaleY = FMath::Max(KINDA_SMALL_NUMBER, FMath::Abs(LandscapeScale.Y));
    const float GridCutWidthX = FMath::Max(0.0f, LandscapeCutWidth) / GridScaleX;
    const float GridCutWidthY = FMath::Max(0.0f, LandscapeCutWidth) / GridScaleY;
    const float GridBlendWidthX = FMath::Max(0.0f, LandscapeBlendWidth) / GridScaleX;
    const float GridBlendWidthY = FMath::Max(0.0f, LandscapeBlendWidth) / GridScaleY;
    const float GridFillWidthX = bEnableLandscapeFill ? FMath::Max(0.0f, LandscapeFillWidth) / GridScaleX : 0.0f;
    const float GridFillWidthY = bEnableLandscapeFill ? FMath::Max(0.0f, LandscapeFillWidth) / GridScaleY : 0.0f;
    const float GridFillBlendWidthX = bEnableLandscapeFill ? FMath::Max(0.0f, LandscapeFillBlendWidth) / GridScaleX : 0.0f;
    const float GridFillBlendWidthY = bEnableLandscapeFill ? FMath::Max(0.0f, LandscapeFillBlendWidth) / GridScaleY : 0.0f;
    const float InfluenceX = FMath::Max(GridCutWidthX + GridBlendWidthX, GridFillWidthX + GridFillBlendWidthX);
    const float InfluenceY = FMath::Max(GridCutWidthY + GridBlendWidthY, GridFillWidthY + GridFillBlendWidthY);
    const FVector2D MinLocal = RoadBounds.Min - FVector2D(InfluenceX + 1.0f, InfluenceY + 1.0f);
    const FVector2D MaxLocal = RoadBounds.Max + FVector2D(InfluenceX + 1.0f, InfluenceY + 1.0f);
    const int32 MinX = FMath::Clamp(FMath::FloorToInt(MinLocal.X), LandscapeExtent.Min.X, LandscapeExtent.Max.X);
    const int32 MinY = FMath::Clamp(FMath::FloorToInt(MinLocal.Y), LandscapeExtent.Min.Y, LandscapeExtent.Max.Y);
    const int32 MaxX = FMath::Clamp(FMath::CeilToInt(MaxLocal.X), LandscapeExtent.Min.X, LandscapeExtent.Max.X);
    const int32 MaxY = FMath::Clamp(FMath::CeilToInt(MaxLocal.Y), LandscapeExtent.Min.Y, LandscapeExtent.Max.Y);
    if (MinX > MaxX || MinY > MaxY)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscape編集範囲が無効です。RoadBounds=(%s)-(%s)、LandscapeExtent=(%d,%d)-(%d,%d)です。"),
            *RoadBounds.Min.ToString(), *RoadBounds.Max.ToString(), LandscapeExtent.Min.X, LandscapeExtent.Min.Y, LandscapeExtent.Max.X, LandscapeExtent.Max.Y);
        return;
    }

    const int64 EditedVertexCount = static_cast<int64>(MaxX - MinX + 1) * static_cast<int64>(MaxY - MinY + 1);
    if (EditedVertexCount > FMath::Max<int32>(1, LandscapeMaxEditedVertices))
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscape cut/fill skipped because the requested edit range contains %lld vertices; reduce the range or increase LandscapeMaxEditedVertices."), EditedVertexCount);
        return;
    }
    const float WorldZPerLandscapeLocalZ = LandscapeTransform.TransformVector(FVector::UpVector).Z;
    if (FMath::IsNearlyZero(WorldZPerLandscapeLocalZ))
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscape cut/fill skipped because the transform cannot map local height to world Z."));
        return;
    }

    FScopedTransaction Transaction(NSLOCTEXT("RallyCourse", "CutFillLandscape", "Cut and Fill Rally Course Into Landscape"));
    Modify();
    TargetLandscape->Modify();
    LandscapeInfo->Modify();
    // ここで前回のBaselineへ自動復元してはいけません。
    // 旧処理は、1回目の掘削後に「全て保存」で表示が更新された状態で再実行すると、
    // 前回の切削前HeightmapをLandscapeへ戻してしまい、ユーザーには掘削が解除された
    // ように見えていました。Baselineはバックアップ・記録用として保持し、再実行時は
    // 現在のLandscapeを入力として追加の切削・盛土だけを適用します。
    if (LandscapeCutBaselineLandscape == TargetLandscape && LandscapeCutBaselineHeightData.Num() > 0)
    {
        UE_LOG(LogTemp, Display, TEXT("RallyCourse: 前回のLandscape切削Baselineは復元せず、現在のLandscape高さを維持して再計算します。"));
    }

    const int32 Width = MaxX - MinX + 1;
    const int32 Height = MaxY - MinY + 1;
    const float CutWidth = FMath::Max(0.0f, LandscapeCutWidth);
    const float BlendWidth = FMath::Max(0.0f, LandscapeBlendWidth);
    const float FillWidth = bEnableLandscapeFill ? FMath::Max(0.0f, LandscapeFillWidth) : 0.0f;
    const float FillBlendWidth = bEnableLandscapeFill ? FMath::Max(0.0f, LandscapeFillBlendWidth) : 0.0f;
    TArray<uint16> HeightData;
    HeightData.SetNumUninitialized(Width * Height);
    UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape編集対象=%s (%s)、Edit Layer使用=%s、Layer名=%s"),
        *TargetLandscape->GetName(), *TargetLandscape->GetPathName(),
        bWriteToRallyCourseEditLayer ? TEXT("true") : TEXT("false"), *LandscapeEditLayerName.ToString());
    {
        // SetHeightData経路ではなく、UEのLandscape Editorが使用する
        // FHeightmapAccessor経路で実Heightmapへ直接書き込みます。
        // Accessor::Flush()を明示的に呼び、ComponentのHeightmap・Bounds・変更通知を
        // 先に確定してから、Landscapeレイヤー合成とRenderState更新を実行します。
        FHeightmapAccessor<false> LandscapeHeightmapAccessor(LandscapeInfo, nullptr);
        if (bWriteToRallyCourseEditLayer)
        {
            ULandscapeEditLayerBase* EditLayer = RallyCourseEditLayer;
            if (!EditLayer) return;
            UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape書き込みEdit Layer=%s、GUID=%s、Locked=%s、Visible=%s"),
                *EditLayer->GetLayerName().ToString(), *EditLayer->GetGuid().ToString(),
                EditLayer->IsLocked() ? TEXT("true") : TEXT("false"),
                EditLayer->IsVisible() ? TEXT("true") : TEXT("false"));
            if (EditLayer->IsLocked() || !EditLayer->IsVisible())
            {
                UE_LOG(LogTemp, Error, TEXT("RallyCourse: 指定Landscape Edit Layerがロック中または非表示のため、書き込みを中止しました。"));
                return;
            }
            LandscapeHeightmapAccessor.SetEditLayer(EditLayer->GetGuid());
        }
        LandscapeHeightmapAccessor.GetDataFast(MinX, MinY, MaxX, MaxY, HeightData.GetData());
    int32 ModifiedVertexCount = 0;
    float HighestCurrentWorldZ = -TNumericLimits<float>::Max();
    float LowestTargetWorldZ = TNumericLimits<float>::Max();
    LandscapeCutBaselineLandscape = TargetLandscape;
    LandscapeCutBaselineMinX = MinX;
    LandscapeCutBaselineMinY = MinY;
    LandscapeCutBaselineMaxX = MaxX;
    LandscapeCutBaselineMaxY = MaxY;
    LandscapeCutBaselineHeightData = HeightData;
    BackupLandscapeHeightmapToFile(HeightData, MinX, MinY, MaxX, MaxY);

    const float MaxSpatialInfluence = FMath::Max(
        FMath::Max(GridCutWidthX + GridBlendWidthX, GridFillWidthX + GridFillBlendWidthX),
        FMath::Max(GridCutWidthY + GridBlendWidthY, GridFillWidthY + GridFillBlendWidthY));
    const float SpatialCellSize = FMath::Max(1.0f, FMath::Min(MaxSpatialInfluence, 2048.0f));
    const int32 SpatialQueryRadius = FMath::Max(1, FMath::CeilToInt(MaxSpatialInfluence / SpatialCellSize) + 1);
    TMap<FIntPoint, TArray<int32>> SampleGrid;
    TMap<FIntPoint, TArray<int32>> BoundaryLineGrid;
    auto GetSpatialCell = [SpatialCellSize](const FVector2D& Point) -> FIntPoint
    {
        return FIntPoint(FMath::FloorToInt(Point.X / SpatialCellSize), FMath::FloorToInt(Point.Y / SpatialCellSize));
    };
    for (int32 SampleIndex = 0; SampleIndex < Samples.Num(); ++SampleIndex)
    {
        SampleGrid.FindOrAdd(GetSpatialCell(FVector2D(Samples[SampleIndex].LandscapeLocalLocation))).Add(SampleIndex);
    }
    for (int32 LineIndex = 0; LineIndex < AccessoryBoundaryLines.Num(); ++LineIndex)
    {
        const FAccessoryBoundaryLine& Line = AccessoryBoundaryLines[LineIndex];
        const FVector2D Delta = Line.End - Line.Start;
        const int32 StepCount = FMath::Max(1, FMath::CeilToInt(Delta.Size() / FMath::Max(1.0f, SpatialCellSize * 0.5f)));
        FIntPoint LastCell(TNumericLimits<int32>::Min(), TNumericLimits<int32>::Min());
        for (int32 Step = 0; Step <= StepCount; ++Step)
        {
            const float Alpha = static_cast<float>(Step) / static_cast<float>(StepCount);
            const FIntPoint Cell = GetSpatialCell(FMath::Lerp(Line.Start, Line.End, Alpha));
            if (Cell != LastCell)
            {
                BoundaryLineGrid.FindOrAdd(Cell).Add(LineIndex);
                LastCell = Cell;
            }
        }
    }
    auto DistanceToBoundaryLine = [GridScaleX, GridScaleY](const FVector2D& Point, const FAccessoryBoundaryLine& Line, float& OutAlpha) -> float
    {
        const FVector2D ScaledPoint(Point.X * GridScaleX, Point.Y * GridScaleY);
        const FVector2D ScaledStart(Line.Start.X * GridScaleX, Line.Start.Y * GridScaleY);
        const FVector2D ScaledEnd(Line.End.X * GridScaleX, Line.End.Y * GridScaleY);
        const FVector2D Direction = ScaledEnd - ScaledStart;
        const float LengthSquared = Direction.SizeSquared();
        OutAlpha = LengthSquared > KINDA_SMALL_NUMBER
            ? FMath::Clamp(FVector2D::DotProduct(ScaledPoint - ScaledStart, Direction) / LengthSquared, 0.0f, 1.0f)
            : 0.0f;
        return FVector2D::Distance(ScaledPoint, FMath::Lerp(ScaledStart, ScaledEnd, OutAlpha));
    };
    for (int32 Y = 0; Y < Height; ++Y)
    {
        for (int32 X = 0; X < Width; ++X)
        {
            const FVector2D LandscapeLocalXY(static_cast<float>(MinX + X), static_cast<float>(MinY + Y));
            float NearestDistance = TNumericLimits<float>::Max();
            float NearestRoadWorldZ = 0.0f;
            bool bNearestIsExactBoundary = false;
            const FIntPoint CenterCell = GetSpatialCell(LandscapeLocalXY);
            for (int32 CellY = CenterCell.Y - SpatialQueryRadius; CellY <= CenterCell.Y + SpatialQueryRadius; ++CellY)
            {
                for (int32 CellX = CenterCell.X - SpatialQueryRadius; CellX <= CenterCell.X + SpatialQueryRadius; ++CellX)
                {
                    if (const TArray<int32>* CellSamples = SampleGrid.Find(FIntPoint(CellX, CellY)))
                    {
                        for (const int32 SampleIndex : *CellSamples)
                        {
                            const FRoadHeightSample& Sample = Samples[SampleIndex];
                            const float DeltaX = (LandscapeLocalXY.X - Sample.LandscapeLocalLocation.X) * GridScaleX;
                            const float DeltaY = (LandscapeLocalXY.Y - Sample.LandscapeLocalLocation.Y) * GridScaleY;
                            const float Distance = FMath::Sqrt(DeltaX * DeltaX + DeltaY * DeltaY);
                            if (Distance < NearestDistance)
                            {
                                NearestDistance = Distance;
                                NearestRoadWorldZ = Sample.WorldSurfaceZ;
                                bNearestIsExactBoundary = Sample.bExactBoundary;
                            }
                        }
                    }
                }
            }
            for (int32 CellY = CenterCell.Y - SpatialQueryRadius; CellY <= CenterCell.Y + SpatialQueryRadius; ++CellY)
            {
                for (int32 CellX = CenterCell.X - SpatialQueryRadius; CellX <= CenterCell.X + SpatialQueryRadius; ++CellX)
                {
                    if (const TArray<int32>* CellLines = BoundaryLineGrid.Find(FIntPoint(CellX, CellY)))
                    {
                        for (const int32 LineIndex : *CellLines)
                        {
                            const FAccessoryBoundaryLine& BoundaryLine = AccessoryBoundaryLines[LineIndex];
                            float BoundaryAlpha = 0.0f;
                            const float BoundaryDistance = DistanceToBoundaryLine(LandscapeLocalXY, BoundaryLine, BoundaryAlpha);
                            if (BoundaryDistance <= NearestDistance)
                            {
                                NearestDistance = BoundaryDistance;
                                NearestRoadWorldZ = FMath::Lerp(BoundaryLine.StartWorldZ, BoundaryLine.EndWorldZ, BoundaryAlpha);
                                bNearestIsExactBoundary = true;
                            }
                        }
                    }
                }
            }
            // 切削幅は「道路端から切削を行う幅」です。以前はCutStartに
            // LandscapeCutWidthを入れていたため、道路付近を切らず、幅の外側だけを
            // 対象にする逆転した計算になっていました。
            const float CutEnd = CutWidth;
            const float FillEnd = FillWidth + FillBlendWidth;
            const bool bInCutRange = NearestDistance <= CutEnd + BlendWidth;
            const bool bInFillRange = bEnableLandscapeFill && NearestDistance <= FillEnd;
            if (!bInCutRange && !bInFillRange) continue;
            const int32 DataIndex = X + Y * Width;
            const float CurrentLocalZ = (static_cast<float>(HeightData[DataIndex]) - 32768.0f) / 128.0f;
            const FVector LocalBasePosition(LandscapeLocalXY.X, LandscapeLocalXY.Y, 0.0f);
            const float CurrentWorldZ = LandscapeTransform.TransformPosition(FVector(LandscapeLocalXY.X, LandscapeLocalXY.Y, CurrentLocalZ)).Z;
            const float TargetWorldZ = bNearestIsExactBoundary ? NearestRoadWorldZ : NearestRoadWorldZ - FMath::Max(0.0f, LandscapeRoadCutDepth);
            HighestCurrentWorldZ = FMath::Max(HighestCurrentWorldZ, CurrentWorldZ);
            LowestTargetWorldZ = FMath::Min(LowestTargetWorldZ, TargetWorldZ);
            const float BaseWorldZ = LandscapeTransform.TransformPosition(LocalBasePosition).Z;
            const float TargetLocalZ = (TargetWorldZ - BaseWorldZ) / WorldZPerLandscapeLocalZ;
            float NewLocalZ = CurrentLocalZ;
            if (bInCutRange && CurrentWorldZ > TargetWorldZ)
            {
                const float CutFalloff = BlendWidth > KINDA_SMALL_NUMBER
                    ? FMath::SmoothStep(1.0f, 0.0f, FMath::Clamp((NearestDistance - CutEnd) / BlendWidth, 0.0f, 1.0f))
                    : 1.0f;
                const float CutLocalZ = (FMath::Min(CurrentWorldZ, TargetWorldZ) - BaseWorldZ) / WorldZPerLandscapeLocalZ;
                NewLocalZ = FMath::Lerp(CurrentLocalZ, CutLocalZ, CutFalloff);
            }
            if (bEnableLandscapeFill && bNearestIsExactBoundary && CurrentWorldZ < TargetWorldZ)
            {
                NewLocalZ = TargetLocalZ;
            }
            if (bInFillRange && CurrentWorldZ < TargetWorldZ)
            {
                const float FillFalloff = FillBlendWidth > KINDA_SMALL_NUMBER
                    ? FMath::SmoothStep(1.0f, 0.0f, FMath::Clamp((NearestDistance - FillWidth) / FillBlendWidth, 0.0f, 1.0f))
                    : 1.0f;
                NewLocalZ = FMath::Lerp(NewLocalZ, TargetLocalZ, FillFalloff);
            }
            const uint16 OldHeight = HeightData[DataIndex];
            const uint16 NewHeight = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0f + NewLocalZ * 128.0f), 0, 65535));
            if (NewHeight != OldHeight) ++ModifiedVertexCount;
            HeightData[DataIndex] = NewHeight;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape掘削判定。編集範囲=%dx%d、変更頂点数=%d、現在地形最大Z=%.2f、目標地形最小Z=%.2f、道路切削深さ=%.2f"),
        Width, Height, ModifiedVertexCount, HighestCurrentWorldZ, LowestTargetWorldZ, LandscapeRoadCutDepth);
    if (ModifiedVertexCount == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscapeの高さが1頂点も変化しませんでした。Output Logの現在地形Zと目標Z、対象Landscape、選択中のEdit Layerを確認してください。"));
        return;
    }
        // ここから先は直接HeightmapへSetDataしない。G16 Texture AssetをLandscape
        // Patchへ渡し、LandscapeのPatch Edit Layer合成経路で表示・LOD・保存を更新する。
    }
    if (!LandscapeRoadPatchTexture || LandscapeRoadPatchTexture->GetSizeX() != Width || LandscapeRoadPatchTexture->GetSizeY() != Height)
    {
        LandscapeRoadPatchTexture = UTexture2D::CreateTransient(Width, Height, PF_G16);
        if (!LandscapeRoadPatchTexture)
        {
            UE_LOG(LogTemp, Error, TEXT("RallyCourse: Landscape Patch用G16 Textureの作成に失敗しました。"));
            return;
        }
        LandscapeRoadPatchTexture->MipGenSettings = TMGS_NoMipmaps;
        LandscapeRoadPatchTexture->CompressionSettings = TC_Grayscale;
        LandscapeRoadPatchTexture->SRGB = false;
        const FString PackageName = FString::Printf(TEXT("/Game/RallyCourse/LandscapePatches/%s_HeightPatch"), *GetName());
        UPackage* TexturePackage = CreatePackage(*PackageName);
        if (TexturePackage)
        {
            const FString AssetName = FPackageName::GetShortFName(*PackageName).ToString();
            LandscapeRoadPatchTexture->Rename(*AssetName, TexturePackage, REN_DontCreateRedirectors);
            LandscapeRoadPatchTexture->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
            FAssetRegistryModule::AssetCreated(LandscapeRoadPatchTexture);
            TexturePackage->MarkPackageDirty();
            UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape Patch Texture Assetを作成しました: %s"), *LandscapeRoadPatchTexture->GetPathName());
        }
    }
    {
        FTexture2DMipMap& Mip = LandscapeRoadPatchTexture->GetPlatformData()->Mips[0];
        void* TextureData = Mip.BulkData.Lock(LOCK_READ_WRITE);
        FMemory::Memcpy(TextureData, HeightData.GetData(), HeightData.Num() * sizeof(uint16));
        Mip.BulkData.Unlock();
    }
    LandscapeRoadPatchTexture->UpdateResource();

    ULandscapeTexturePatch* TexturePatch = Cast<ULandscapeTexturePatch>(LandscapeRoadPatchComponent);
    if (!TexturePatch)
    {
        TexturePatch = NewObject<ULandscapeTexturePatch>(this, TEXT("RallyCourseLandscapeTexturePatch"), RF_Transactional);
        LandscapeRoadPatchComponent = TexturePatch;
        TexturePatch->CreationMethod = EComponentCreationMethod::Instance;
        AddInstanceComponent(TexturePatch);
        TexturePatch->SetupAttachment(Root);
        TexturePatch->RegisterComponent();
    }
    const FVector PatchCenterLocal(
        (static_cast<float>(MinX) + static_cast<float>(MaxX)) * 0.5f,
        (static_cast<float>(MinY) + static_cast<float>(MaxY)) * 0.5f,
        0.0f);
    TexturePatch->SetWorldLocation(LandscapeTransform.TransformPosition(PatchCenterLocal));
    TexturePatch->SetUnscaledCoverage(FVector2D(
        static_cast<float>(Width) * GridScaleX,
        static_cast<float>(Height) * GridScaleY));
    TexturePatch->AssignToLandscape(TargetLandscape, LandscapeEditLayerName);
    TexturePatch->SetHeightSourceMode(ELandscapeTexturePatchSourceMode::TextureAsset);
    TexturePatch->SetHeightTextureAsset(LandscapeRoadPatchTexture);
    TexturePatch->SetHeightEncodingMode(ELandscapeTextureHeightPatchEncoding::NativePackedHeight);
    TexturePatch->SetBlendMode(ELandscapeTexturePatchBlendMode::AlphaBlend);
    TexturePatch->Modify();
    TexturePatch->RequestLandscapeUpdate(true);
    ActivateLandscapeSculptLayerAfterPatch();
    UE_LOG(LogTemp, Display, TEXT("RallyCourse: Landscape Texture Patch適用。Patch=%s、Layer=%s、Texture=%dx%d、Coverage=(%.1f,%.1f)、範囲=(%d,%d)-(%d,%d)"),
        *TexturePatch->GetName(), *LandscapeEditLayerName.ToString(), Width, Height,
        static_cast<float>(Width) * GridScaleX, static_cast<float>(Height) * GridScaleY,
        MinX, MinY, MaxX, MaxY);
    if (GEditor)
    {
        GEditor->RedrawLevelEditingViewports();
    }
    LandscapeCutAppliedHeightData = HeightData;
    TargetLandscape->MarkPackageDirty();
#else
    UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Landscape heightmap editing is available only in an Editor build."));
#endif
}

void ARallyCourseActor::UpdateAutoTangents()
{
    if (!CourseData) return;
    for (FRallyCourseNode& Node : CourseData->Nodes)
    {
        if (!Node.bAutoTangent) continue;

        FVector ArriveDirectionSum = FVector::ZeroVector;
        FVector LeaveDirectionSum = FVector::ZeroVector;
        float ArriveDistanceSum = 0.0f;
        float LeaveDistanceSum = 0.0f;
        int32 ArriveCount = 0;
        int32 LeaveCount = 0;
        for (const FRallyCourseSegment& Segment : CourseData->Segments)
        {
            const FRallyCourseNode* StartNode = CourseData->FindNode(Segment.StartNodeId);
            const FRallyCourseNode* EndNode = CourseData->FindNode(Segment.EndNodeId);
            if (!StartNode || !EndNode) continue;
            const bool bIsStart = Segment.StartNodeId == Node.Id;
            const bool bIsEnd = Segment.EndNodeId == Node.Id;
            if (!bIsStart && !bIsEnd) continue;
            const FVector Offset = bIsStart ? EndNode->Location - Node.Location : Node.Location - StartNode->Location;
            const float Distance = Offset.Size();
            if (Distance <= KINDA_SMALL_NUMBER) continue;
            if (bIsStart)
            {
                LeaveDirectionSum += Offset / Distance;
                LeaveDistanceSum += Distance;
                ++LeaveCount;
            }
            if (bIsEnd)
            {
                ArriveDirectionSum += Offset / Distance;
                ArriveDistanceSum += Distance;
                ++ArriveCount;
            }
        }
        if (ArriveCount == 0 && LeaveCount == 0) continue;
        if (ArriveCount == 0)
        {
            ArriveDirectionSum = LeaveDirectionSum;
            ArriveDistanceSum = LeaveDistanceSum;
            ArriveCount = LeaveCount;
        }
        if (LeaveCount == 0)
        {
            LeaveDirectionSum = ArriveDirectionSum;
            LeaveDistanceSum = ArriveDistanceSum;
            LeaveCount = ArriveCount;
        }
        const FVector ArriveDirection = ArriveDirectionSum.GetSafeNormal();
        const FVector LeaveDirection = LeaveDirectionSum.GetSafeNormal();
        const float DirectionDot = FMath::Clamp(FVector::DotProduct(ArriveDirection, LeaveDirection), -1.0f, 1.0f);
        const FVector CommonDirection = (ArriveDirection + LeaveDirection).GetSafeNormal();
        const bool bCanUseSharedDirection = !CommonDirection.IsNearlyZero() && DirectionDot > 0.0f;
        const FVector SafeArriveDirection = bCanUseSharedDirection ? CommonDirection : ArriveDirection;
        const FVector SafeLeaveDirection = bCanUseSharedDirection ? CommonDirection : LeaveDirection;
        // Reduce tangent length as the turn becomes sharper. This prevents the
        // cubic curve from overshooting into the road interior and self-crossing.
        const float TurnTangentScale = FMath::Clamp((DirectionDot + 1.0f) * 0.5f, 0.15f, 1.0f);
        Node.ArriveTangent = SafeArriveDirection * FMath::Max(1.0f, (ArriveDistanceSum / ArriveCount) * 0.5f * TurnTangentScale);
        Node.LeaveTangent = SafeLeaveDirection * FMath::Max(1.0f, (LeaveDistanceSum / LeaveCount) * 0.5f * TurnTangentScale);
    }
}

void ARallyCourseActor::RebuildSplineFromNodes()
{
    CenterlineSpline->ClearSplinePoints(false);
    if (!CourseData) return;
    UpdateAutoTangents();
    for (const FRallyCourseNode& Node : CourseData->Nodes)
    {
        const int32 Index = CenterlineSpline->GetNumberOfSplinePoints();
        CenterlineSpline->AddSplinePoint(Node.Location, ESplineCoordinateSpace::World, false);
        CenterlineSpline->SetSplinePointType(Index, ESplinePointType::Curve, false);
        CenterlineSpline->SetTangentsAtSplinePoint(Index, Node.ArriveTangent, Node.LeaveTangent, ESplineCoordinateSpace::World, false);
    }
    CenterlineSpline->UpdateSpline();
}

FGuid ARallyCourseActor::AddNode(const FVector& WorldLocation)
{
    if (!CourseData) return FGuid();
#if WITH_EDITOR
    FScopedTransaction Transaction(NSLOCTEXT("RallyCourse", "AddNode", "Add Rally Course Node"));
#endif
    Modify();
    CourseData->Modify();
    const FGuid PreviousNodeId = CourseData->Nodes.Num() > 0 ? CourseData->Nodes.Last().Id : FGuid();
    const FRallyCourseSegment* PreviousSegment = CourseData->Segments.FindByPredicate([&PreviousNodeId](const FRallyCourseSegment& Candidate)
    {
        return Candidate.EndNodeId == PreviousNodeId;
    });
    FRallyCourseNode Node;
    Node.Id = FGuid::NewGuid();
    Node.Location = WorldLocation;
    Node.bAutoTangent = true;
    CourseData->Nodes.Add(Node);
    if (CourseData->Nodes.Num() >= 2)
    {
        FRallyCourseSegment Segment;
        Segment.Id = FGuid::NewGuid();
        Segment.StartNodeId = PreviousNodeId;
        Segment.EndNodeId = CourseData->Nodes.Last().Id;
        if (PreviousSegment)
        {
            Segment.BaseSettings = PreviousSegment->BaseSettings;
            Segment.LaneSettings = PreviousSegment->LaneSettings;
            Segment.Accessories = PreviousSegment->Accessories;
        }
        CourseData->Segments.Add(Segment);
    }
    CourseData->MarkPackageDirty();
    MarkPackageDirty();
    RebuildCourse();
    return Node.Id;
}

void ARallyCourseActor::AddNodeAtCourseEnd()
{
    if (!CourseData) return;
    const TArray<int32> OrderedSegments = GetOrderedSegmentIndices();
    if (OrderedSegments.Num() == 0) return;

    const FRallyCourseSegment& LastSegment = CourseData->Segments[OrderedSegments.Last()];
    const FRallyCourseNode* EndNode = CourseData->FindNode(LastSegment.EndNodeId);
    if (!EndNode) return;
    const float AddDistance = FMath::Max(1.0f, NodeExtensionDistance);
    FVector Direction = EndNode->LeaveTangent.GetSafeNormal();
    if (Direction.IsNearlyZero())
    {
        const FRallyCourseNode* StartNode = CourseData->FindNode(LastSegment.StartNodeId);
        Direction = StartNode ? (EndNode->Location - StartNode->Location).GetSafeNormal() : FVector::ForwardVector;
    }
    AddNode(EndNode->Location + Direction * AddDistance);
}

FGuid ARallyCourseActor::InsertNodeIntoSegment(const FGuid& SegmentId, float Alpha)
{
    if (!CourseData) return FGuid();
    const int32 SegmentIndex = CourseData->Segments.IndexOfByPredicate([&SegmentId](const FRallyCourseSegment& Candidate)
    {
        return Candidate.Id == SegmentId;
    });
    if (!CourseData->Segments.IsValidIndex(SegmentIndex)) return FGuid();
    const float SplitAlpha = FMath::Clamp(Alpha, 0.01f, 0.99f);
    FRallyCourseSegment OriginalSegment = CourseData->Segments[SegmentIndex];
    const FRallyCourseNode* StartNode = CourseData->FindNode(OriginalSegment.StartNodeId);
    const FRallyCourseNode* EndNode = CourseData->FindNode(OriginalSegment.EndNodeId);
    if (!StartNode || !EndNode) return FGuid();

    FVector NewLocation, Forward, Right;
    if (!GetSegmentFrame(OriginalSegment, SplitAlpha, NewLocation, Forward, Right)) return FGuid();
    const FGuid NewNodeId = FGuid::NewGuid();
    const FGuid SecondSegmentId = FGuid::NewGuid();

#if WITH_EDITOR
    FScopedTransaction Transaction(NSLOCTEXT("RallyCourse", "InsertRallyCourseNode", "Insert Rally Course Node"));
#endif
    Modify();
    CourseData->Modify();

    FRallyCourseNode NewNode;
    NewNode.Id = NewNodeId;
    NewNode.Location = NewLocation;
    NewNode.bAutoTangent = true;
    const float FirstLength = FMath::Max(1.0f, EstimateSegmentDistance(OriginalSegment, SplitAlpha));
    const float SecondLength = FMath::Max(1.0f, EstimateSegmentDistance(OriginalSegment, 1.0f) - FirstLength);
    NewNode.ArriveTangent = Forward * (FirstLength * 0.5f);
    NewNode.LeaveTangent = Forward * (SecondLength * 0.5f);

    const int32 StartNodeIndex = CourseData->Nodes.IndexOfByPredicate([&OriginalSegment](const FRallyCourseNode& Node)
    {
        return Node.Id == OriginalSegment.StartNodeId;
    });
    CourseData->Nodes.Insert(NewNode, StartNodeIndex == INDEX_NONE ? CourseData->Nodes.Num() : StartNodeIndex + 1);

    FRallyCourseSegment FirstSegment = OriginalSegment;
    FirstSegment.EndNodeId = NewNodeId;
    FirstSegment.PointIds.Reset();
    FRallyCourseSegment SecondSegment = OriginalSegment;
    SecondSegment.Id = SecondSegmentId;
    SecondSegment.StartNodeId = NewNodeId;
    SecondSegment.PointIds.Reset();
    CourseData->Segments[SegmentIndex] = FirstSegment;
    CourseData->Segments.Add(SecondSegment);

    for (FRallyCoursePoint& Point : CourseData->Points)
    {
        if (Point.SegmentId != SegmentId) continue;
        if (Point.Alpha <= SplitAlpha)
        {
            Point.SegmentId = FirstSegment.Id;
            Point.Alpha = FMath::Clamp(Point.Alpha / SplitAlpha, 0.0f, 1.0f);
            CourseData->Segments[SegmentIndex].PointIds.Add(Point.Id);
        }
        else
        {
            Point.SegmentId = SecondSegment.Id;
            Point.Alpha = FMath::Clamp((Point.Alpha - SplitAlpha) / (1.0f - SplitAlpha), 0.0f, 1.0f);
            CourseData->Segments.Last().PointIds.Add(Point.Id);
        }
    }

    const int32 TraversalIndex = CourseData->TraversalSegmentOrder.IndexOfByKey(SegmentId);
    if (TraversalIndex != INDEX_NONE)
    {
        CourseData->TraversalSegmentOrder.Insert(SecondSegment.Id, TraversalIndex + 1);
    }
    CourseData->MarkPackageDirty();
    MarkPackageDirty();
    RebuildCourse();
    return NewNodeId;
}

void ARallyCourseActor::InsertNodeIntoSelectedSegment()
{
    if (!SelectedSegmentId.IsValid()) return;
    InsertNodeIntoSegment(SelectedSegmentId, SegmentInsertAlpha);
}

bool ARallyCourseActor::RemoveNode(const FGuid& NodeId)
{
    if (!CourseData) return false;
    const int32 NodeIndex = CourseData->Nodes.IndexOfByPredicate([&NodeId](const FRallyCourseNode& N) { return N.Id == NodeId; });
    if (NodeIndex == INDEX_NONE) return false;
#if WITH_EDITOR
    FScopedTransaction Transaction(NSLOCTEXT("RallyCourse", "RemoveNode", "Remove Rally Course Node"));
#endif
    Modify();
    CourseData->Modify();
    CourseData->Nodes.RemoveAt(NodeIndex);
    CourseData->Segments.RemoveAll([&NodeId](const FRallyCourseSegment& S) { return S.StartNodeId == NodeId || S.EndNodeId == NodeId; });
    CourseData->Points.RemoveAll([this](const FRallyCoursePoint& P)
    {
        return !CourseData->Segments.ContainsByPredicate([&P](const FRallyCourseSegment& S) { return S.Id == P.SegmentId; });
    });
    CourseData->MarkPackageDirty();
    MarkPackageDirty();
    RebuildCourse();
    return true;
}

bool ARallyCourseActor::MoveNode(const FGuid& NodeId, const FVector& NewWorldLocation)
{
    if (!CourseData) return false;
    const int32 NodeIndex = CourseData->Nodes.IndexOfByPredicate([&NodeId](const FRallyCourseNode& Candidate)
    {
        return Candidate.Id == NodeId;
    });
    if (!CourseData->Nodes.IsValidIndex(NodeIndex)) return false;

    Modify();
    CourseData->Modify();
    CourseData->Nodes[NodeIndex].Location = NewWorldLocation;
    CourseData->MarkPackageDirty();
    MarkPackageDirty();
    RebuildCourse();
    return true;
}

FGuid ARallyCourseActor::AddPointToSegment(const FGuid& SegmentId, float Alpha)
{
    if (!CourseData) return FGuid();
    FRallyCourseSegment* Segment = CourseData->FindSegment(SegmentId);
    if (!Segment) return FGuid();
#if WITH_EDITOR
    FScopedTransaction Transaction(NSLOCTEXT("RallyCourse", "AddPoint", "Add Rally Course Point"));
#endif
    Modify();
    CourseData->Modify();
    FRallyCoursePoint Point;
    Point.Id = FGuid::NewGuid();
    Point.SegmentId = SegmentId;
    Point.Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
    Point.Settings = Segment->BaseSettings;
    Point.LaneSettings = Segment->LaneSettings;
    CourseData->Points.Add(Point);
    Segment->PointIds.Add(Point.Id);
    CourseData->MarkPackageDirty();
    MarkPackageDirty();
    RebuildCourse();
    return Point.Id;
}

bool ARallyCourseActor::MovePointOnSegment(const FGuid& PointId, float Alpha)
{
    if (!CourseData) return false;
    FRallyCoursePoint* Point = CourseData->FindPoint(PointId);
    if (!Point) return false;
#if WITH_EDITOR
    FScopedTransaction Transaction(NSLOCTEXT("RallyCourse", "MovePoint", "Move Rally Course Point"));
#endif
    Modify();
    CourseData->Modify();
    Point->Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
    CourseData->MarkPackageDirty();
    MarkPackageDirty();
    RebuildCourse();
    return true;
}

FRallyRoadSettings ARallyCourseActor::EvaluateSettings(const FRallyCourseSegment& Segment, float Alpha) const
{
    FRallyRoadSettings Result = Segment.BaseSettings;
    if (!CourseData) return Result;
    const FRallyCoursePoint* Before = nullptr;
    const FRallyCoursePoint* After = nullptr;
    for (const FRallyCoursePoint& Point : CourseData->Points)
    {
        if (Point.SegmentId != Segment.Id) continue;
        if (Point.Alpha <= Alpha && (!Before || Point.Alpha > Before->Alpha)) Before = &Point;
        if (Point.Alpha >= Alpha && (!After || Point.Alpha < After->Alpha)) After = &Point;
    }
    if (!Before && !After) return Result;
    if (!Before)
    {
        const FRallyRoadSettings& From = Segment.BaseSettings;
        const FRallyRoadSettings& To = After->Settings;
        const float T = FMath::Clamp(Alpha / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha), 0.0f, 1.0f);
        const FRallyInterpolationSettings WidthInterp = RallyCoursePrivate::BlendInterpolationSettings(From.WidthInterpolation, To.WidthInterpolation, T);
        const FRallyInterpolationSettings FrictionInterp = RallyCoursePrivate::BlendInterpolationSettings(From.FrictionInterpolation, To.FrictionInterpolation, T);
        const FRallyInterpolationSettings RoughnessInterp = RallyCoursePrivate::BlendInterpolationSettings(From.RoughnessInterpolation, To.RoughnessInterpolation, T);
        const FRallyInterpolationSettings BankInterp = RallyCoursePrivate::BlendInterpolationSettings(From.BankInterpolation, To.BankInterpolation, T);
        const FRallyInterpolationSettings CrownInterp = RallyCoursePrivate::BlendInterpolationSettings(From.CrownInterpolation, To.CrownInterpolation, T);
        Result.Width = RallyCoursePrivate::InterpolateValue(From.Width, To.Width, T, WidthInterp);
        Result.Thickness = RallyCoursePrivate::InterpolateValue(From.Thickness, To.Thickness, T, WidthInterp);
        Result.Friction = RallyCoursePrivate::InterpolateValue(From.Friction, To.Friction, T, FrictionInterp);
        Result.Roughness = RallyCoursePrivate::InterpolateValue(From.Roughness, To.Roughness, T, RoughnessInterp);
        Result.BankAngle = RallyCoursePrivate::InterpolateValue(From.BankAngle, To.BankAngle, T, BankInterp);
        Result.Crown.Height = RallyCoursePrivate::InterpolateValue(From.Crown.Height, To.Crown.Height, T, CrownInterp);
        Result.Crown.Slope = RallyCoursePrivate::InterpolateValue(From.Crown.Slope, To.Crown.Slope, T, CrownInterp);
        Result.Crown.Roundness = RallyCoursePrivate::InterpolateValue(From.Crown.Roundness, To.Crown.Roundness, T, CrownInterp);
        Result.Crown.ApexPosition = RallyCoursePrivate::InterpolateValue(From.Crown.ApexPosition, To.Crown.ApexPosition, T, CrownInterp);
        Result.Crown.bEnabled = T < 0.5f ? From.Crown.bEnabled : To.Crown.bEnabled;
        Result.Crown.Shape = T < 0.5f ? From.Crown.Shape : To.Crown.Shape;
        Result.RoadType = T < 0.5f ? From.RoadType : To.RoadType;
        Result.PhysicalMaterial = T < 0.5f ? From.PhysicalMaterial : To.PhysicalMaterial;
        return Result;
    }
    if (!After || Before == After) return Before->Settings;

    const float T = FMath::Clamp((Alpha - Before->Alpha) / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha - Before->Alpha), 0.0f, 1.0f);
    const FRallyInterpolationSettings WidthInterp = RallyCoursePrivate::BlendInterpolationSettings(Before->Settings.WidthInterpolation, After->Settings.WidthInterpolation, T);
    const FRallyInterpolationSettings FrictionInterp = RallyCoursePrivate::BlendInterpolationSettings(Before->Settings.FrictionInterpolation, After->Settings.FrictionInterpolation, T);
    const FRallyInterpolationSettings RoughnessInterp = RallyCoursePrivate::BlendInterpolationSettings(Before->Settings.RoughnessInterpolation, After->Settings.RoughnessInterpolation, T);
    const FRallyInterpolationSettings BankInterp = RallyCoursePrivate::BlendInterpolationSettings(Before->Settings.BankInterpolation, After->Settings.BankInterpolation, T);
    const FRallyInterpolationSettings CrownInterp = RallyCoursePrivate::BlendInterpolationSettings(Before->Settings.CrownInterpolation, After->Settings.CrownInterpolation, T);
    Result.Width = RallyCoursePrivate::InterpolateValue(Before->Settings.Width, After->Settings.Width, T, WidthInterp);
    Result.Thickness = RallyCoursePrivate::InterpolateValue(Before->Settings.Thickness, After->Settings.Thickness, T, WidthInterp);
    Result.Friction = RallyCoursePrivate::InterpolateValue(Before->Settings.Friction, After->Settings.Friction, T, FrictionInterp);
    Result.Roughness = RallyCoursePrivate::InterpolateValue(Before->Settings.Roughness, After->Settings.Roughness, T, RoughnessInterp);
    Result.BankAngle = RallyCoursePrivate::InterpolateValue(Before->Settings.BankAngle, After->Settings.BankAngle, T, BankInterp);
    Result.Crown.Height = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.Height, After->Settings.Crown.Height, T, CrownInterp);
    Result.Crown.Slope = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.Slope, After->Settings.Crown.Slope, T, CrownInterp);
    Result.Crown.Roundness = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.Roundness, After->Settings.Crown.Roundness, T, CrownInterp);
    Result.Crown.ApexPosition = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.ApexPosition, After->Settings.Crown.ApexPosition, T, CrownInterp);
    Result.Crown.bEnabled = T < 0.5f ? Before->Settings.Crown.bEnabled : After->Settings.Crown.bEnabled;
    Result.Crown.Shape = T < 0.5f ? Before->Settings.Crown.Shape : After->Settings.Crown.Shape;
    Result.RoadType = T < 0.5f ? Before->Settings.RoadType : After->Settings.RoadType;
    Result.PhysicalMaterial = T < 0.5f ? Before->Settings.PhysicalMaterial : After->Settings.PhysicalMaterial;
    return Result;
}

float ARallyCourseActor::GetContinuousBankAngle(const FRallyCourseSegment& Segment, float Alpha) const
{
    const FRallyRoadSettings LocalSettings = EvaluateSettings(Segment, Alpha);
    if (!CourseData || (Alpha > KINDA_SMALL_NUMBER && Alpha < 1.0f - KINDA_SMALL_NUMBER)) return LocalSettings.BankAngle;

    const FGuid JunctionNodeId = Alpha <= KINDA_SMALL_NUMBER ? Segment.StartNodeId : Segment.EndNodeId;
    float BankSum = 0.0f;
    int32 BankCount = 0;
    for (const FRallyCourseSegment& Candidate : CourseData->Segments)
    {
        if (Candidate.StartNodeId == JunctionNodeId)
        {
            BankSum += EvaluateSettings(Candidate, 0.0f).BankAngle;
            ++BankCount;
        }
        if (Candidate.EndNodeId == JunctionNodeId && Candidate.StartNodeId != JunctionNodeId)
        {
            BankSum += EvaluateSettings(Candidate, 1.0f).BankAngle;
            ++BankCount;
        }
    }
    return BankCount > 0 ? BankSum / static_cast<float>(BankCount) : LocalSettings.BankAngle;
}

FRallyLaneSettings ARallyCourseActor::EvaluateLaneSettings(const FRallyCourseSegment& Segment, float Alpha) const
{
    FRallyLaneSettings Result = Segment.LaneSettings;
    if (!CourseData) return Result;
    const FRallyCoursePoint* Before = nullptr;
    const FRallyCoursePoint* After = nullptr;
    for (const FRallyCoursePoint& Point : CourseData->Points)
    {
        if (Point.SegmentId != Segment.Id) continue;
        if (Point.Alpha <= Alpha && (!Before || Point.Alpha > Before->Alpha)) Before = &Point;
        if (Point.Alpha >= Alpha && (!After || Point.Alpha < After->Alpha)) After = &Point;
    }
    if (!Before && !After) return Result;
    if (!Before)
    {
        const float T = FMath::Clamp(Alpha / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha), 0.0f, 1.0f);
        const FRallyLaneSettings& From = Segment.LaneSettings;
        const FRallyLaneSettings& To = After->LaneSettings;
        Result.LaneCount = T < 0.5f ? From.LaneCount : To.LaneCount;
        Result.Type = T < 0.5f ? From.Type : To.Type;
        Result.Material = T < 0.5f ? From.Material : To.Material;
        Result.LateralOffset = FMath::Lerp(From.LateralOffset, To.LateralOffset, T);
        Result.Width = FMath::Lerp(From.Width, To.Width, T);
        Result.Thickness = FMath::Lerp(From.Thickness, To.Thickness, T);
        Result.bGenerateEdgeLines = T < 0.5f ? From.bGenerateEdgeLines : To.bGenerateEdgeLines;
        Result.EdgeLineOffset = FMath::Lerp(From.EdgeLineOffset, To.EdgeLineOffset, T);
        Result.HeightOffset = FMath::Lerp(From.HeightOffset, To.HeightOffset, T);
        Result.DashLength = FMath::Lerp(From.DashLength, To.DashLength, T);
        Result.DashGap = FMath::Lerp(From.DashGap, To.DashGap, T);
        return Result;
    }
    if (!After || Before == After) return Before->LaneSettings;
    const float T = FMath::Clamp((Alpha - Before->Alpha) / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha - Before->Alpha), 0.0f, 1.0f);
    Result.LaneCount = T < 0.5f ? Before->LaneSettings.LaneCount : After->LaneSettings.LaneCount;
    Result.Type = T < 0.5f ? Before->LaneSettings.Type : After->LaneSettings.Type;
    Result.Material = T < 0.5f ? Before->LaneSettings.Material : After->LaneSettings.Material;
    Result.LateralOffset = FMath::Lerp(Before->LaneSettings.LateralOffset, After->LaneSettings.LateralOffset, T);
    Result.Width = FMath::Lerp(Before->LaneSettings.Width, After->LaneSettings.Width, T);
    Result.Thickness = FMath::Lerp(Before->LaneSettings.Thickness, After->LaneSettings.Thickness, T);
    Result.bGenerateEdgeLines = T < 0.5f ? Before->LaneSettings.bGenerateEdgeLines : After->LaneSettings.bGenerateEdgeLines;
    Result.EdgeLineOffset = FMath::Lerp(Before->LaneSettings.EdgeLineOffset, After->LaneSettings.EdgeLineOffset, T);
    Result.HeightOffset = FMath::Lerp(Before->LaneSettings.HeightOffset, After->LaneSettings.HeightOffset, T);
    Result.DashLength = FMath::Lerp(Before->LaneSettings.DashLength, After->LaneSettings.DashLength, T);
    Result.DashGap = FMath::Lerp(Before->LaneSettings.DashGap, After->LaneSettings.DashGap, T);
    return Result;
}

float ARallyCourseActor::EvaluateLaneCount(const FRallyCourseSegment& Segment, float Alpha) const
{
    const float BaseCount = static_cast<float>(FMath::Max(1, Segment.LaneSettings.LaneCount));
    if (!CourseData) return BaseCount;

    const FRallyCoursePoint* Before = nullptr;
    const FRallyCoursePoint* After = nullptr;
    for (const FRallyCoursePoint& Point : CourseData->Points)
    {
        if (Point.SegmentId != Segment.Id) continue;
        if (Point.Alpha <= Alpha && (!Before || Point.Alpha > Before->Alpha)) Before = &Point;
        if (Point.Alpha >= Alpha && (!After || Point.Alpha < After->Alpha)) After = &Point;
    }
    if (!Before && !After) return BaseCount;
    if (!Before)
    {
        const float T = FMath::Clamp(Alpha / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha), 0.0f, 1.0f);
        return FMath::Lerp(BaseCount, static_cast<float>(FMath::Max(1, After->LaneSettings.LaneCount)), T);
    }
    if (!After || Before == After) return static_cast<float>(FMath::Max(1, Before->LaneSettings.LaneCount));

    const float T = FMath::Clamp((Alpha - Before->Alpha) / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha - Before->Alpha), 0.0f, 1.0f);
    return FMath::Lerp(static_cast<float>(FMath::Max(1, Before->LaneSettings.LaneCount)), static_cast<float>(FMath::Max(1, After->LaneSettings.LaneCount)), T);
}

bool ARallyCourseActor::GetSegmentFrame(const FRallyCourseSegment& Segment, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const
{
    if (!CourseData) return false;
    const FRallyCourseNode* A = CourseData->FindNode(Segment.StartNodeId);
    const FRallyCourseNode* B = CourseData->FindNode(Segment.EndNodeId);
    if (!A || !B) return false;
    const float T = FMath::Clamp(Alpha, 0.0f, 1.0f);
    OutLocation = FMath::CubicInterp(A->Location, A->LeaveTangent, B->Location, B->ArriveTangent, T);
    const FVector Derivative = FMath::CubicInterpDerivative(A->Location, A->LeaveTangent, B->Location, B->ArriveTangent, T);
    OutForward = Derivative.GetSafeNormal();
    if (OutForward.IsNearlyZero()) OutForward = (B->Location - A->Location).GetSafeNormal();
    const FVector ReferenceUp = FMath::Abs(FVector::DotProduct(OutForward, FVector::UpVector)) > 0.98f ? FVector::ForwardVector : FVector::UpVector;
    OutRight = FVector::CrossProduct(ReferenceUp, OutForward).GetSafeNormal();
    return !OutRight.IsNearlyZero();
}

float ARallyCourseActor::EstimateSegmentDistance(const FRallyCourseSegment& Segment, float Alpha) const
{
    const float EndAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
    if (EndAlpha <= KINDA_SMALL_NUMBER) return 0.0f;

    constexpr int32 DistanceSamples = 32;
    FVector Previous, Forward, Right;
    if (!GetSegmentFrame(Segment, 0.0f, Previous, Forward, Right)) return 0.0f;
    float Distance = 0.0f;
    for (int32 Index = 1; Index <= DistanceSamples; ++Index)
    {
        const float CurrentAlpha = EndAlpha * static_cast<float>(Index) / DistanceSamples;
        FVector Current;
        if (GetSegmentFrame(Segment, CurrentAlpha, Current, Forward, Right))
        {
            Distance += FVector::Distance(Previous, Current);
            Previous = Current;
        }
    }
    return Distance;
}

TArray<int32> ARallyCourseActor::GetOrderedSegmentIndices() const
{
    TArray<int32> Ordered;
    if (!CourseData) return Ordered;

    TArray<int32> Remaining;
    for (int32 Index = 0; Index < CourseData->Segments.Num(); ++Index) Remaining.Add(Index);
    Remaining.Sort([this](int32 A, int32 B)
    {
        const FString AId = CourseData->Segments[A].Id.ToString(EGuidFormats::Digits);
        const FString BId = CourseData->Segments[B].Id.ToString(EGuidFormats::Digits);
        return AId == BId ? A < B : AId < BId;
    });

    auto FindSegmentIndexById = [this](const FGuid& SegmentId) -> int32
    {
        return CourseData->Segments.IndexOfByPredicate([&SegmentId](const FRallyCourseSegment& Segment)
        {
            return Segment.Id == SegmentId;
        });
    };

    bool bExplicitOrderValid = true;
    TSet<int32> ExplicitIndices;
    TArray<int32> ExplicitOrderIndices;
    for (const FGuid& ExplicitSegmentId : CourseData->TraversalSegmentOrder)
    {
        const int32 ExplicitIndex = FindSegmentIndexById(ExplicitSegmentId);
        if (ExplicitIndex == INDEX_NONE || ExplicitIndices.Contains(ExplicitIndex))
        {
            bExplicitOrderValid = false;
            break;
        }
        ExplicitIndices.Add(ExplicitIndex);
        ExplicitOrderIndices.Add(ExplicitIndex);
    }
    for (int32 ExplicitPosition = 1; bExplicitOrderValid && ExplicitPosition < CourseData->TraversalSegmentOrder.Num(); ++ExplicitPosition)
    {
        const int32 PreviousIndex = FindSegmentIndexById(CourseData->TraversalSegmentOrder[ExplicitPosition - 1]);
        const int32 CurrentIndex = FindSegmentIndexById(CourseData->TraversalSegmentOrder[ExplicitPosition]);
        if (PreviousIndex == INDEX_NONE || CurrentIndex == INDEX_NONE ||
            CourseData->Segments[PreviousIndex].EndNodeId != CourseData->Segments[CurrentIndex].StartNodeId)
        {
            bExplicitOrderValid = false;
        }
    }
    const int32 RequestedStartIndex = FindSegmentIndexById(CourseData->TraversalStartSegmentId);
    if (bExplicitOrderValid && ExplicitOrderIndices.Num() > 0 && RequestedStartIndex != INDEX_NONE &&
        ExplicitOrderIndices[0] != RequestedStartIndex &&
        CourseData->Segments[RequestedStartIndex].EndNodeId != CourseData->Segments[ExplicitOrderIndices[0]].StartNodeId)
    {
        bExplicitOrderValid = false;
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: TraversalStartSegmentId conflicts with TraversalSegmentOrder; using start-segment fallback."));
    }
    if (!bExplicitOrderValid && CourseData->TraversalSegmentOrder.Num() > 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: invalid TraversalSegmentOrder connection; using deterministic fallback."));
    }

    int32 CurrentIndex = INDEX_NONE;
    if (!bExplicitOrderValid || ExplicitOrderIndices.Num() == 0)
    {
        CurrentIndex = RequestedStartIndex;
        if (CurrentIndex == INDEX_NONE || !Remaining.Contains(CurrentIndex)) CurrentIndex = INDEX_NONE;
    }
    int32 ExplicitCursor = 0;

    while (Remaining.Num() > 0)
    {
        if (CurrentIndex == INDEX_NONE)
        {
            if (bExplicitOrderValid && ExplicitCursor < ExplicitOrderIndices.Num())
            {
                const int32 PreferredIndex = ExplicitOrderIndices[ExplicitCursor];
                const FGuid PreferredStart = CourseData->Segments[PreferredIndex].StartNodeId;
                const bool bPreferredHasIncoming = Remaining.ContainsByPredicate([this, PreferredIndex, PreferredStart](int32 OtherIndex)
                {
                    return OtherIndex != PreferredIndex && CourseData->Segments[OtherIndex].EndNodeId == PreferredStart;
                });
                if (!bPreferredHasIncoming) CurrentIndex = PreferredIndex;
            }
            for (const int32 CandidateIndex : Remaining)
            {
                if (CurrentIndex != INDEX_NONE) break;
                const FGuid CandidateStart = CourseData->Segments[CandidateIndex].StartNodeId;
                const bool bHasIncoming = Remaining.ContainsByPredicate([this, CandidateIndex, CandidateStart](int32 OtherIndex)
                {
                    return OtherIndex != CandidateIndex && CourseData->Segments[OtherIndex].EndNodeId == CandidateStart;
                });
                if (!bHasIncoming)
                {
                    CurrentIndex = CandidateIndex;
                    break;
                }
            }
            if (CurrentIndex == INDEX_NONE) CurrentIndex = Remaining[0];
        }

        if (!Remaining.Contains(CurrentIndex))
        {
            CurrentIndex = INDEX_NONE;
            continue;
        }

        Ordered.Add(CurrentIndex);
        Remaining.Remove(CurrentIndex);
        if (bExplicitOrderValid && ExplicitCursor < ExplicitOrderIndices.Num() && ExplicitOrderIndices[ExplicitCursor] == CurrentIndex)
        {
            ++ExplicitCursor;
        }
        const FGuid EndNodeId = CourseData->Segments[CurrentIndex].EndNodeId;
        CurrentIndex = INDEX_NONE;
        if (bExplicitOrderValid && ExplicitCursor < ExplicitOrderIndices.Num())
        {
            const int32 PreferredIndex = ExplicitOrderIndices[ExplicitCursor];
            if (Remaining.Contains(PreferredIndex) && CourseData->Segments[PreferredIndex].StartNodeId == EndNodeId)
            {
                CurrentIndex = PreferredIndex;
            }
        }
        if (CurrentIndex != INDEX_NONE) continue;
        for (const int32 CandidateIndex : Remaining)
        {
            if (CourseData->Segments[CandidateIndex].StartNodeId == EndNodeId)
            {
                CurrentIndex = CandidateIndex;
                break;
            }
        }
    }
    return Ordered;
}

void ARallyCourseActor::ApplyGeneratedPhysicalMaterial()
{
    if (!RoadMesh || !CourseData) return;

    const TArray<int32> OrderedSegments = GetOrderedSegmentIndices();
    float FrictionSum = 0.0f;
    int32 SampleCount = 0;
    for (const int32 OrderedIndex : OrderedSegments)
    {
        const FRallyCourseSegment& Segment = CourseData->Segments[OrderedIndex];
        for (int32 SampleIndex = 0; SampleIndex <= 4; ++SampleIndex)
        {
            FrictionSum += EvaluateSettings(Segment, static_cast<float>(SampleIndex) / 4.0f).Friction;
            ++SampleCount;
        }
    }
    const float AverageFriction = SampleCount > 0 ? FrictionSum / SampleCount : 0.8f;
    if (!GeneratedPhysicalMaterial)
    {
        GeneratedPhysicalMaterial = NewObject<UPhysicalMaterial>(this, NAME_None, RF_Transient);
    }
    GeneratedPhysicalMaterial->Friction = FMath::Clamp(AverageFriction, 0.0f, 4.0f);
    RoadMesh->SetPhysMaterialOverride(GeneratedPhysicalMaterial);
    RoadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

float ARallyCourseActor::GetFrictionAtSegmentAlpha(const FGuid& SegmentId, float Alpha) const
{
    if (!CourseData) return 0.8f;
    const FRallyCourseSegment* Segment = CourseData->Segments.FindByPredicate([&SegmentId](const FRallyCourseSegment& Candidate)
    {
        return Candidate.Id == SegmentId;
    });
    return Segment ? EvaluateSettings(*Segment, FMath::Clamp(Alpha, 0.0f, 1.0f)).Friction : 0.8f;
}

bool ARallyCourseActor::GetEditorSegmentFrame(const FGuid& SegmentId, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const
{
    if (!CourseData) return false;
    const FRallyCourseSegment* Segment = CourseData->Segments.FindByPredicate([&SegmentId](const FRallyCourseSegment& Candidate)
    {
        return Candidate.Id == SegmentId;
    });
    return Segment && GetSegmentFrame(*Segment, FMath::Clamp(Alpha, 0.0f, 1.0f), OutLocation, OutForward, OutRight);
}

void ARallyCourseActor::BuildRoadMesh()
{
    RoadMesh->ClearAllMeshSections();
    if (!CourseData) return;

    constexpr int32 CrossSectionSamples = 8;
    const int32 Samples = FMath::Max(1, SamplesPerSegment);
    const int32 RowStride = (CrossSectionSamples + 1) * 2;
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    TArray<FVector> Normals;
    TArray<FVector2D> UV0;
    float DistanceBeforeSegment = 0.0f;
    const TArray<int32> OrderedSegments = GetOrderedSegmentIndices();

    auto CountIncidentSegments = [this](const FGuid& NodeId)
    {
        int32 Count = 0;
        if (!CourseData) return Count;
        for (const FRallyCourseSegment& Candidate : CourseData->Segments)
        {
            if (Candidate.StartNodeId == NodeId || Candidate.EndNodeId == NodeId) ++Count;
        }
        return Count;
    };

    for (const int32 OrderedIndex : OrderedSegments)
    {
        const FRallyCourseSegment& Segment = CourseData->Segments[OrderedIndex];
        const int32 StartVertex = Vertices.Num();
        const float SegmentLength = EstimateSegmentDistance(Segment, 1.0f);
        const FRallyCourseNode* StartNode = CourseData->FindNode(Segment.StartNodeId);
        const FRallyCourseNode* EndNode = CourseData->FindNode(Segment.EndNodeId);
        const bool bTrimStart = bTrimRoadEdgesAtJunctions && StartNode && CountIncidentSegments(StartNode->Id) >= 3;
        const bool bTrimEnd = bTrimRoadEdgesAtJunctions && EndNode && CountIncidentSegments(EndNode->Id) >= 3;
        const float TrimStartAlpha = bTrimStart ? FMath::Clamp(JunctionRoadTrimDistance / FMath::Max(1.0f, SegmentLength), 0.0f, 0.45f) : 0.0f;
        const float TrimEndAlpha = bTrimEnd ? FMath::Clamp(JunctionRoadTrimDistance / FMath::Max(1.0f, SegmentLength), 0.0f, 0.45f) : 0.0f;
        bool bValidSegment = true;
        for (int32 ValidationIndex = 0; ValidationIndex <= Samples; ++ValidationIndex)
        {
            FVector ValidationLocation, ValidationForward, ValidationRight;
            if (!GetSegmentFrame(Segment, static_cast<float>(ValidationIndex) / Samples, ValidationLocation, ValidationForward, ValidationRight))
            {
                bValidSegment = false;
                break;
            }
        }
        if (!bValidSegment)
        {
            UE_LOG(LogTemp, Warning, TEXT("RallyCourse: skipped road segment with invalid frame."));
            DistanceBeforeSegment += SegmentLength;
            continue;
        }

        for (int32 i = 0; i <= Samples; ++i)
        {
            const float A = FMath::Lerp(TrimStartAlpha, 1.0f - TrimEndAlpha, static_cast<float>(i) / Samples);
            FVector Location, Forward, Right;
            if (!GetSegmentFrame(Segment, A, Location, Forward, Right)) continue;
            const FRallyRoadSettings Settings = EvaluateSettings(Segment, A);
            const float HalfWidth = FMath::Max(0.0f, Settings.Width * 0.5f);
            const float Thickness = FMath::Max(0.0f, Settings.Thickness);
            const float BankRadians = FMath::DegreesToRadians(GetContinuousBankAngle(Segment, A));
            const FVector BankedRight = FQuat(Forward, BankRadians).RotateVector(Right).GetSafeNormal();
            const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();

            for (int32 CrossIndex = 0; CrossIndex <= CrossSectionSamples; ++CrossIndex)
            {
                const float LateralNormalized = static_cast<float>(CrossIndex) / CrossSectionSamples * 2.0f - 1.0f;
                const float LateralDistance = LateralNormalized * HalfWidth;
                const float Crown = RallyCoursePrivate::CrownOffset(Settings.Crown, LateralNormalized, LateralDistance);
                const float NoiseInput = (DistanceBeforeSegment + EstimateSegmentDistance(Segment, A)) * 0.02f + LateralNormalized * 3.0f;
                const float Roughness = FMath::PerlinNoise1D(NoiseInput) * Settings.Roughness * 10.0f;
                const FVector TopWorldVertex = Location + BankedRight * LateralDistance + SurfaceUp * (Crown + Roughness);
                const FVector BottomWorldVertex = TopWorldVertex - SurfaceUp * Thickness;
                Vertices.Add(RallyCoursePrivate::ToLocalPosition(RoadMesh, TopWorldVertex));
                Normals.Add(RallyCoursePrivate::ToLocalNormal(RoadMesh, SurfaceUp));
                UV0.Add(FVector2D(A, static_cast<float>(CrossIndex) / CrossSectionSamples));
                Vertices.Add(RallyCoursePrivate::ToLocalPosition(RoadMesh, BottomWorldVertex));
                Normals.Add(RallyCoursePrivate::ToLocalNormal(RoadMesh, -SurfaceUp));
                UV0.Add(FVector2D(A, static_cast<float>(CrossIndex) / CrossSectionSamples));
            }

            if (i > 0)
            {
                const int32 PreviousRow = StartVertex + (i - 1) * RowStride;
                const int32 CurrentRow = StartVertex + i * RowStride;
                for (int32 CrossIndex = 0; CrossIndex < CrossSectionSamples; ++CrossIndex)
                {
                    const int32 PT0 = PreviousRow + CrossIndex * 2;
                    const int32 PT1 = PreviousRow + (CrossIndex + 1) * 2;
                    const int32 CT0 = CurrentRow + CrossIndex * 2;
                    const int32 CT1 = CurrentRow + (CrossIndex + 1) * 2;
                    const int32 PB0 = PT0 + 1;
                    const int32 PB1 = PT1 + 1;
                    const int32 CB0 = CT0 + 1;
                    const int32 CB1 = CT1 + 1;
                    // Top surface, bottom surface, and both longitudinal side walls.
                    Indices.Append({ PT0, PT1, CT0, PT1, CT1, CT0 });
                    Indices.Append({ PB0, CB0, PB1, PB1, CB0, CB1 });
                    if (CrossIndex == 0) Indices.Append({ PT0, CT0, PB0, PB0, CT0, CB0 });
                    if (CrossIndex == CrossSectionSamples - 1) Indices.Append({ PT1, PB1, CT1, CT1, PB1, CB1 });
                }
            }
            if (i == 0)
            {
                for (int32 CrossIndex = 0; CrossIndex < CrossSectionSamples; ++CrossIndex)
                {
                    const int32 T0 = StartVertex + CrossIndex * 2;
                    const int32 T1 = T0 + 2;
                    const int32 B0 = T0 + 1;
                    const int32 B1 = T1 + 1;
                    Indices.Append({ T0, B0, T1, T1, B0, B1 });
                }
            }
            if (i == Samples)
            {
                const int32 EndRow = StartVertex + i * RowStride;
                for (int32 CrossIndex = 0; CrossIndex < CrossSectionSamples; ++CrossIndex)
                {
                    const int32 T0 = EndRow + CrossIndex * 2;
                    const int32 T1 = T0 + 2;
                    const int32 B0 = T0 + 1;
                    const int32 B1 = T1 + 1;
                    Indices.Append({ T0, T1, B0, T1, B1, B0 });
                }
            }
        }
        DistanceBeforeSegment += SegmentLength;
    }
    if (Vertices.Num() > 0)
    {
        RoadMesh->CreateMeshSection(0, Vertices, Indices, Normals, UV0, {}, {}, false);
        RoadMesh->SetMaterial(0, RoadMaterial);
    }
}

void ARallyCourseActor::BuildJunctionMesh()
{
    if (!JunctionMesh) return;
    JunctionMesh->ClearAllMeshSections();
    JunctionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for (UProceduralMeshComponent* CollisionMesh : JunctionCollisionMeshes)
    {
        if (CollisionMesh) CollisionMesh->DestroyComponent();
    }
    JunctionCollisionMeshes.Reset();
    if (!CourseData) return;

    struct FJunctionBoundaryPoint
    {
        FVector WorldPosition = FVector::ZeroVector;
        float Angle = 0.0f;
    };

    int32 SectionIndex = 0;
    auto CountIncidentSegments = [this](const FGuid& NodeId)
    {
        int32 Count = 0;
        if (!CourseData) return Count;
        for (const FRallyCourseSegment& Candidate : CourseData->Segments)
        {
            if (Candidate.StartNodeId == NodeId || Candidate.EndNodeId == NodeId) ++Count;
        }
        return Count;
    };
    for (const FRallyCourseNode& Node : CourseData->Nodes)
    {
        TArray<FJunctionBoundaryPoint> Boundary;
        int32 IncidentSegmentCount = 0;
        UPhysicalMaterial* JunctionPhysicalMaterial = nullptr;
        bool bMixedPhysicalMaterials = false;
        bool bSawPhysicalMaterial = false;
        bool bSawUnspecifiedPhysicalMaterial = false;
        float JunctionFrictionSum = 0.0f;
        int32 JunctionFrictionCount = 0;
        float MinEndpointZ = TNumericLimits<float>::Max();
        float MaxEndpointZ = TNumericLimits<float>::Lowest();
        float MinBankAngle = TNumericLimits<float>::Max();
        float MaxBankAngle = TNumericLimits<float>::Lowest();
        for (const FRallyCourseSegment& Segment : CourseData->Segments)
        {
            const bool bIsStart = Segment.StartNodeId == Node.Id;
            const bool bIsEnd = Segment.EndNodeId == Node.Id;
            if (!bIsStart && !bIsEnd) continue;
            if (bIsStart && bIsEnd) continue;
            ++IncidentSegmentCount;

            const float SegmentLength = EstimateSegmentDistance(Segment, 1.0f);
            const bool bTrimEndpoint = bTrimRoadEdgesAtJunctions && CountIncidentSegments(Node.Id) >= 3;
            const float TrimAlpha = bTrimEndpoint
                ? FMath::Clamp(JunctionRoadTrimDistance / FMath::Max(1.0f, SegmentLength), 0.0f, 0.45f)
                : 0.0f;
            const float Alpha = bIsStart ? TrimAlpha : 1.0f - TrimAlpha;
            FVector Location, Forward, Right;
            if (!GetSegmentFrame(Segment, Alpha, Location, Forward, Right)) continue;
            const FRallyRoadSettings Settings = EvaluateSettings(Segment, Alpha);
            TArray<float> MaterialProbeAlphas = { 0.0f, 1.0f };
            for (const FRallyCoursePoint& Point : CourseData->Points)
            {
                if (Point.SegmentId == Segment.Id) MaterialProbeAlphas.Add(FMath::Clamp(Point.Alpha, 0.0f, 1.0f));
            }
            MaterialProbeAlphas.Sort();
            for (int32 ProbeIndex = 0; ProbeIndex < MaterialProbeAlphas.Num(); ++ProbeIndex)
            {
                const FRallyRoadSettings ProbeSettings = EvaluateSettings(Segment, MaterialProbeAlphas[ProbeIndex]);
                bSawPhysicalMaterial |= ProbeSettings.PhysicalMaterial != nullptr;
                bSawUnspecifiedPhysicalMaterial |= ProbeSettings.PhysicalMaterial == nullptr;
                if (!JunctionPhysicalMaterial && ProbeSettings.PhysicalMaterial) JunctionPhysicalMaterial = ProbeSettings.PhysicalMaterial;
                else if (JunctionPhysicalMaterial && ProbeSettings.PhysicalMaterial && JunctionPhysicalMaterial != ProbeSettings.PhysicalMaterial) bMixedPhysicalMaterials = true;
                JunctionFrictionSum += ProbeSettings.Friction;
                ++JunctionFrictionCount;
                if (ProbeIndex + 1 < MaterialProbeAlphas.Num())
                {
                    const FRallyRoadSettings MidSettings = EvaluateSettings(Segment, (MaterialProbeAlphas[ProbeIndex] + MaterialProbeAlphas[ProbeIndex + 1]) * 0.5f);
                    bSawPhysicalMaterial |= MidSettings.PhysicalMaterial != nullptr;
                    bSawUnspecifiedPhysicalMaterial |= MidSettings.PhysicalMaterial == nullptr;
                    if (!JunctionPhysicalMaterial && MidSettings.PhysicalMaterial) JunctionPhysicalMaterial = MidSettings.PhysicalMaterial;
                    else if (JunctionPhysicalMaterial && MidSettings.PhysicalMaterial && JunctionPhysicalMaterial != MidSettings.PhysicalMaterial) bMixedPhysicalMaterials = true;
                    JunctionFrictionSum += MidSettings.Friction;
                    ++JunctionFrictionCount;
                }
            }
            MinEndpointZ = FMath::Min(MinEndpointZ, Location.Z);
            MaxEndpointZ = FMath::Max(MaxEndpointZ, Location.Z);
            MinBankAngle = FMath::Min(MinBankAngle, Settings.BankAngle);
            MaxBankAngle = FMath::Max(MaxBankAngle, Settings.BankAngle);
            const float HalfWidth = FMath::Max(1.0f, Settings.Width * 0.5f);
            const FVector BankedRight = FQuat(Forward, FMath::DegreesToRadians(Settings.BankAngle)).RotateVector(Right).GetSafeNormal();
            const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
            const FVector AwayDirection = (bIsStart ? Forward : -Forward).GetSafeNormal();
            const FVector2D Direction2D(AwayDirection.X, AwayDirection.Y);
            if (Direction2D.IsNearlyZero()) continue;

            const FVector LeftPosition = Location - BankedRight * HalfWidth
                + SurfaceUp * RallyCoursePrivate::CrownOffset(Settings.Crown, -1.0f, -HalfWidth);
            const FVector RightPosition = Location + BankedRight * HalfWidth
                + SurfaceUp * RallyCoursePrivate::CrownOffset(Settings.Crown, 1.0f, HalfWidth);
            const float BaseAngle = FMath::Atan2(Direction2D.Y, Direction2D.X);
            Boundary.Add({ LeftPosition, BaseAngle - HALF_PI });
            Boundary.Add({ RightPosition, BaseAngle + HALF_PI });
        }

        if (IncidentSegmentCount < 3 || Boundary.Num() < 6) continue;
        auto Orientation2D = [](const FVector2D& A, const FVector2D& B, const FVector2D& C)
        {
            return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
        };
        auto OnSegment = [](const FVector2D& A, const FVector2D& P, const FVector2D& B)
        {
            return P.X >= FMath::Min(A.X, B.X) - KINDA_SMALL_NUMBER && P.X <= FMath::Max(A.X, B.X) + KINDA_SMALL_NUMBER &&
                   P.Y >= FMath::Min(A.Y, B.Y) - KINDA_SMALL_NUMBER && P.Y <= FMath::Max(A.Y, B.Y) + KINDA_SMALL_NUMBER;
        };
        auto SegmentsIntersect = [&Orientation2D, &OnSegment](const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
        {
            const float AB_C = Orientation2D(A, B, C);
            const float AB_D = Orientation2D(A, B, D);
            const float CD_A = Orientation2D(C, D, A);
            const float CD_B = Orientation2D(C, D, B);
            const bool bProper = ((AB_C > KINDA_SMALL_NUMBER && AB_D < -KINDA_SMALL_NUMBER) || (AB_C < -KINDA_SMALL_NUMBER && AB_D > KINDA_SMALL_NUMBER)) &&
                ((CD_A > KINDA_SMALL_NUMBER && CD_B < -KINDA_SMALL_NUMBER) || (CD_A < -KINDA_SMALL_NUMBER && CD_B > KINDA_SMALL_NUMBER));
            return bProper || (FMath::Abs(AB_C) <= KINDA_SMALL_NUMBER && OnSegment(A, C, B)) ||
                (FMath::Abs(AB_D) <= KINDA_SMALL_NUMBER && OnSegment(A, D, B)) ||
                (FMath::Abs(CD_A) <= KINDA_SMALL_NUMBER && OnSegment(C, A, D)) ||
                (FMath::Abs(CD_B) <= KINDA_SMALL_NUMBER && OnSegment(C, B, D));
        };
        FVector JunctionCenter = FVector::ZeroVector;
        for (const FJunctionBoundaryPoint& Point : Boundary) JunctionCenter += Point.WorldPosition;
        JunctionCenter /= static_cast<float>(Boundary.Num());
        Boundary.Sort([&JunctionCenter](const FJunctionBoundaryPoint& A, const FJunctionBoundaryPoint& B)
        {
            const float AngleA = FMath::Atan2(A.WorldPosition.Y - JunctionCenter.Y, A.WorldPosition.X - JunctionCenter.X);
            const float AngleB = FMath::Atan2(B.WorldPosition.Y - JunctionCenter.Y, B.WorldPosition.X - JunctionCenter.X);
            return AngleA == AngleB ? A.WorldPosition.SizeSquared2D() < B.WorldPosition.SizeSquared2D() : AngleA < AngleB;
        });
        bool bSelfIntersecting = false;
        for (int32 AIndex = 0; AIndex < Boundary.Num() && !bSelfIntersecting; ++AIndex)
        {
            const FVector2D A(Boundary[AIndex].WorldPosition.X, Boundary[AIndex].WorldPosition.Y);
            const FVector2D B(Boundary[(AIndex + 1) % Boundary.Num()].WorldPosition.X, Boundary[(AIndex + 1) % Boundary.Num()].WorldPosition.Y);
            for (int32 BIndex = AIndex + 2; BIndex < Boundary.Num(); ++BIndex)
            {
                if (BIndex == (AIndex + Boundary.Num() - 1) % Boundary.Num()) continue;
                const FVector2D C(Boundary[BIndex].WorldPosition.X, Boundary[BIndex].WorldPosition.Y);
                const FVector2D D(Boundary[(BIndex + 1) % Boundary.Num()].WorldPosition.X, Boundary[(BIndex + 1) % Boundary.Num()].WorldPosition.Y);
                if (SegmentsIntersect(A, B, C, D))
                {
                    bSelfIntersecting = true;
                    break;
                }
            }
        }
        if (bSelfIntersecting)
        {
            UE_LOG(LogTemp, Warning, TEXT("RallyCourse: skipped self-intersecting junction at node %s."), *Node.Id.ToString());
            continue;
        }

        constexpr float MaxEndpointHeightDifference = 10.0f;
        constexpr float MaxEndpointBankDifference = 30.0f;
        if (MaxEndpointZ - MinEndpointZ > MaxEndpointHeightDifference || MaxBankAngle - MinBankAngle > MaxEndpointBankDifference)
        {
            UE_LOG(LogTemp, Warning, TEXT("RallyCourse: skipped junction at node %s because connected endpoint height/bank differs beyond tolerance."), *Node.Id.ToString());
            continue;
        }
        const bool bUseGeneratedJunctionMaterial = bMixedPhysicalMaterials || (bSawPhysicalMaterial && bSawUnspecifiedPhysicalMaterial);
        if (bUseGeneratedJunctionMaterial)
        {
            UE_LOG(LogTemp, Warning, TEXT("RallyCourse: junction at node %s uses average friction because connected segments use mixed physical materials."), *Node.Id.ToString());
        }

        TArray<FVector> WorldVertices;
        TArray<int32> Indices;
        TArray<FVector> Normals;
        TArray<FVector2D> UV0;
        int32 TurnSign = 0;
        bool bConvexBoundary = true;
        for (int32 Index = 0; Index < Boundary.Num(); ++Index)
        {
            const FVector& A = Boundary[Index].WorldPosition;
            const FVector& B = Boundary[(Index + 1) % Boundary.Num()].WorldPosition;
            const FVector& C = Boundary[(Index + 2) % Boundary.Num()].WorldPosition;
            const float Turn = (B.X - A.X) * (C.Y - B.Y) - (B.Y - A.Y) * (C.X - B.X);
            if (FMath::Abs(Turn) <= KINDA_SMALL_NUMBER)
            {
                bConvexBoundary = false;
                break;
            }
            const int32 CurrentSign = Turn > 0.0f ? 1 : -1;
            if (TurnSign == 0) TurnSign = CurrentSign;
            else if (TurnSign != CurrentSign) bConvexBoundary = false;
        }
        if (!bConvexBoundary)
        {
            UE_LOG(LogTemp, Warning, TEXT("RallyCourse: skipped non-convex junction at node %s."), *Node.Id.ToString());
            continue;
        }
        WorldVertices.Add(JunctionCenter);
        for (const FJunctionBoundaryPoint& Point : Boundary) WorldVertices.Add(Point.WorldPosition);
        float SignedArea = 0.0f;
        for (int32 Index = 0; Index < Boundary.Num(); ++Index)
        {
            const FVector& A = Boundary[Index].WorldPosition;
            const FVector& B = Boundary[(Index + 1) % Boundary.Num()].WorldPosition;
            SignedArea += A.X * B.Y - B.X * A.Y;
        }
        for (int32 Index = 0; Index < Boundary.Num(); ++Index)
        {
            const int32 A = 1 + Index;
            const int32 B = 1 + ((Index + 1) % Boundary.Num());
            if (SignedArea >= 0.0f) Indices.Append({ 0, A, B });
            else Indices.Append({ 0, B, A });
        }
        TArray<FVector> WorldNormals;
        WorldNormals.SetNumZeroed(WorldVertices.Num());
        bool bDegenerateTriangle = false;
        for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
        {
            const FVector FaceNormal = FVector::CrossProduct(WorldVertices[Indices[Index + 1]] - WorldVertices[Indices[Index]], WorldVertices[Indices[Index + 2]] - WorldVertices[Indices[Index]]);
            if (FaceNormal.SizeSquared() <= KINDA_SMALL_NUMBER)
            {
                bDegenerateTriangle = true;
                break;
            }
            const FVector Normal = FaceNormal.GetSafeNormal();
            WorldNormals[Indices[Index]] += Normal;
            WorldNormals[Indices[Index + 1]] += Normal;
            WorldNormals[Indices[Index + 2]] += Normal;
        }
        if (bDegenerateTriangle) continue;
        if (Indices.Num() > 0 && FVector::DotProduct(WorldNormals[Indices[0]], FVector::UpVector) < 0.0f)
        {
            for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3) Swap(Indices[Index + 1], Indices[Index + 2]);
            for (FVector& Normal : WorldNormals) Normal *= -1.0f;
        }
        Normals.SetNum(WorldVertices.Num());
        UV0.SetNum(WorldVertices.Num());
        for (int32 VertexIndex = 0; VertexIndex < WorldVertices.Num(); ++VertexIndex)
        {
            Normals[VertexIndex] = RallyCoursePrivate::ToLocalNormal(JunctionMesh, WorldNormals[VertexIndex].IsNearlyZero() ? FVector::UpVector : WorldNormals[VertexIndex].GetSafeNormal());
            UV0[VertexIndex] = FVector2D(WorldVertices[VertexIndex].X * 0.01f, WorldVertices[VertexIndex].Y * 0.01f);
            WorldVertices[VertexIndex] = RallyCoursePrivate::ToLocalPosition(JunctionMesh, WorldVertices[VertexIndex]);
        }
        if (Indices.Num() > 0)
        {
            JunctionMesh->CreateMeshSection(SectionIndex, WorldVertices, Indices, Normals, UV0, {}, {}, false);
            UProceduralMeshComponent* JunctionCollision = NewObject<UProceduralMeshComponent>(this);
            JunctionCollision->SetupAttachment(Root);
            JunctionCollision->RegisterComponent();
            JunctionCollision->SetVisibility(false);
            JunctionCollision->SetHiddenInGame(true);
            JunctionCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            JunctionCollision->CreateMeshSection(0, WorldVertices, Indices, Normals, UV0, {}, {}, true);
            if (JunctionPhysicalMaterial && !bUseGeneratedJunctionMaterial)
            {
                JunctionCollision->SetPhysMaterialOverride(JunctionPhysicalMaterial);
            }
            else
            {
                UPhysicalMaterial* GeneratedJunctionMaterial = NewObject<UPhysicalMaterial>(JunctionCollision, NAME_None, RF_Transient);
                GeneratedJunctionMaterial->Friction = FMath::Clamp(JunctionFrictionCount > 0 ? JunctionFrictionSum / JunctionFrictionCount : 0.8f, 0.0f, 4.0f);
                JunctionCollision->SetPhysMaterialOverride(GeneratedJunctionMaterial);
            }
            JunctionCollisionMeshes.Add(JunctionCollision);
            ++SectionIndex;
        }
    }
    JunctionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ARallyCourseActor::BuildSegmentCollisionMeshes()
{
    RoadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for (UProceduralMeshComponent* CollisionMesh : SegmentCollisionMeshes)
    {
        if (CollisionMesh) CollisionMesh->DestroyComponent();
    }
    SegmentCollisionMeshes.Reset();
    if (!CourseData) return;

    constexpr int32 CrossSectionSamples = 8;
    const int32 Samples = FMath::Max(1, SamplesPerSegment);
    const TArray<int32> OrderedSegments = GetOrderedSegmentIndices();
    float DistanceBeforeSegment = 0.0f;
    auto CountIncidentSegments = [this](const FGuid& NodeId)
    {
        int32 Count = 0;
        if (!CourseData) return Count;
        for (const FRallyCourseSegment& Candidate : CourseData->Segments)
        {
            if (Candidate.StartNodeId == NodeId || Candidate.EndNodeId == NodeId) ++Count;
        }
        return Count;
    };

    for (const int32 OrderedIndex : OrderedSegments)
    {
        const FRallyCourseSegment& Segment = CourseData->Segments[OrderedIndex];
        const float SegmentLength = EstimateSegmentDistance(Segment, 1.0f);
        const FRallyCourseNode* StartNode = CourseData->FindNode(Segment.StartNodeId);
        const FRallyCourseNode* EndNode = CourseData->FindNode(Segment.EndNodeId);
        const bool bTrimStart = bTrimRoadEdgesAtJunctions && StartNode && CountIncidentSegments(StartNode->Id) >= 3;
        const bool bTrimEnd = bTrimRoadEdgesAtJunctions && EndNode && CountIncidentSegments(EndNode->Id) >= 3;
        const float TrimStartAlpha = bTrimStart ? FMath::Clamp(JunctionRoadTrimDistance / FMath::Max(1.0f, SegmentLength), 0.0f, 0.45f) : 0.0f;
        const float TrimEndAlpha = bTrimEnd ? FMath::Clamp(JunctionRoadTrimDistance / FMath::Max(1.0f, SegmentLength), 0.0f, 0.45f) : 0.0f;

        TArray<float> PointAlphas;
        TArray<float> Boundaries = { TrimStartAlpha, 1.0f - TrimEndAlpha };
        for (const FRallyCoursePoint& Point : CourseData->Points)
        {
            if (Point.SegmentId == Segment.Id) PointAlphas.Add(FMath::Clamp(Point.Alpha, TrimStartAlpha, 1.0f - TrimEndAlpha));
        }
        PointAlphas.Sort();
        for (const float PointAlpha : PointAlphas) Boundaries.Add(PointAlpha);
        if (PointAlphas.Num() > 0)
        {
            Boundaries.Add(FMath::Clamp(PointAlphas[0] * 0.5f, TrimStartAlpha, 1.0f - TrimEndAlpha));
            for (int32 PointIndex = 0; PointIndex + 1 < PointAlphas.Num(); ++PointIndex)
            {
                Boundaries.Add((PointAlphas[PointIndex] + PointAlphas[PointIndex + 1]) * 0.5f);
            }
        }
        Boundaries.Sort();
        for (int32 BoundaryIndex = Boundaries.Num() - 1; BoundaryIndex > 0; --BoundaryIndex)
        {
            if (FMath::IsNearlyEqual(Boundaries[BoundaryIndex], Boundaries[BoundaryIndex - 1])) Boundaries.RemoveAt(BoundaryIndex);
        }

        const int32 FrictionSubdivisions = FMath::Clamp(CollisionFrictionSubdivisions, 1, 64);
        for (int32 IntervalIndex = 0; IntervalIndex + 1 < Boundaries.Num(); ++IntervalIndex)
        {
            const float StartAlpha = Boundaries[IntervalIndex];
            const float EndAlpha = Boundaries[IntervalIndex + 1];
            if (EndAlpha - StartAlpha <= KINDA_SMALL_NUMBER) continue;
            const int32 IntervalSamples = FMath::Max(1, FMath::CeilToInt(Samples * (EndAlpha - StartAlpha) * FrictionSubdivisions));
            UProceduralMeshComponent* CollisionMesh = NewObject<UProceduralMeshComponent>(this);
            if (!CollisionMesh) continue;
            CollisionMesh->SetupAttachment(Root);
            CollisionMesh->RegisterComponent();
            CollisionMesh->SetVisibility(false);
            CollisionMesh->SetHiddenInGame(true);
            CollisionMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

            TArray<FVector> Vertices;
            TArray<int32> Indices;
            TArray<FVector> Normals;
            TArray<FVector2D> UV0;
            bool bValidInterval = true;
            for (int32 i = 0; i <= IntervalSamples; ++i)
            {
                const float A = FMath::Lerp(StartAlpha, EndAlpha, static_cast<float>(i) / IntervalSamples);
                FVector Location, Forward, Right;
                if (!GetSegmentFrame(Segment, A, Location, Forward, Right))
                {
                    bValidInterval = false;
                    break;
                }
                const FRallyRoadSettings Settings = EvaluateSettings(Segment, A);
                const float HalfWidth = Settings.Width * 0.5f;
                const float BankRadians = FMath::DegreesToRadians(Settings.BankAngle);
                const FVector BankedRight = FQuat(Forward, BankRadians).RotateVector(Right).GetSafeNormal();
                const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
                for (int32 CrossIndex = 0; CrossIndex <= CrossSectionSamples; ++CrossIndex)
                {
                    const float LateralNormalized = static_cast<float>(CrossIndex) / CrossSectionSamples * 2.0f - 1.0f;
                    const float LateralDistance = LateralNormalized * HalfWidth;
                    const float Crown = RallyCoursePrivate::CrownOffset(Settings.Crown, LateralNormalized, LateralDistance);
                    const float Roughness = FMath::PerlinNoise1D((DistanceBeforeSegment + EstimateSegmentDistance(Segment, A)) * 0.02f + LateralNormalized * 3.0f) * Settings.Roughness * 10.0f;
                    const FVector WorldVertex = Location + BankedRight * LateralDistance + SurfaceUp * (Crown + Roughness);
                    Vertices.Add(RallyCoursePrivate::ToLocalPosition(CollisionMesh, WorldVertex));
                    Normals.Add(RallyCoursePrivate::ToLocalNormal(CollisionMesh, SurfaceUp));
                    UV0.Add(FVector2D(A, static_cast<float>(CrossIndex) / CrossSectionSamples));
                }
                if (i > 0)
                {
                    const int32 PreviousRow = (i - 1) * (CrossSectionSamples + 1);
                    const int32 CurrentRow = i * (CrossSectionSamples + 1);
                    for (int32 CrossIndex = 0; CrossIndex < CrossSectionSamples; ++CrossIndex)
                    {
                        const int32 V0 = PreviousRow + CrossIndex;
                        const int32 V1 = PreviousRow + CrossIndex + 1;
                        const int32 V2 = CurrentRow + CrossIndex;
                        const int32 V3 = CurrentRow + CrossIndex + 1;
                        Indices.Append({ V0, V2, V1, V1, V2, V3 });
                    }
                }
            }
            if (!bValidInterval || Vertices.Num() == 0)
            {
                CollisionMesh->DestroyComponent();
                continue;
            }

            CollisionMesh->CreateMeshSection(0, Vertices, Indices, Normals, UV0, {}, {}, true);
            const FRallyRoadSettings MidSettings = EvaluateSettings(Segment, (StartAlpha + EndAlpha) * 0.5f);
            if (MidSettings.PhysicalMaterial)
            {
                CollisionMesh->SetPhysMaterialOverride(MidSettings.PhysicalMaterial);
            }
            else
            {
                UPhysicalMaterial* GeneratedMaterial = NewObject<UPhysicalMaterial>(CollisionMesh, NAME_None, RF_Transient);
                GeneratedMaterial->Friction = FMath::Clamp(MidSettings.Friction, 0.0f, 4.0f);
                CollisionMesh->SetPhysMaterialOverride(GeneratedMaterial);
            }
            SegmentCollisionMeshes.Add(CollisionMesh);
        }
        DistanceBeforeSegment += SegmentLength;
    }
}

void ARallyCourseActor::BuildLaneMesh()
{
    LaneMesh->ClearAllMeshSections();
    if (!CourseData) return;

    const int32 Samples = FMath::Max(1, SamplesPerSegment);
    float DistanceBeforeSegment = 0.0f;
    int32 SectionIndex = 0;
    const TArray<int32> OrderedSegments = GetOrderedSegmentIndices();

    for (const int32 OrderedIndex : OrderedSegments)
    {
        const FRallyCourseSegment& Segment = CourseData->Segments[OrderedIndex];
        const float SegmentLength = EstimateSegmentDistance(Segment, 1.0f);

        const int32 MaxLaneLines = 34;
        for (int32 DoublePass = 0; DoublePass < 2; ++DoublePass)
        {
            for (int32 LineIndex = 0; LineIndex < MaxLaneLines; ++LineIndex)
            {
                TArray<FVector> Vertices;
                TArray<int32> Indices;
                TArray<FVector> Normals;
                TArray<FVector2D> UV0;
                bool bHasAnySample = false;
                int32 PreviousVertex = INDEX_NONE;
                bool bPreviousActive = false;
                UMaterialInterface* SectionMaterial = nullptr;

                for (int32 i = 0; i <= Samples; ++i)
                {
                    const float A = static_cast<float>(i) / Samples;
                    const FRallyLaneSettings LaneSettings = EvaluateLaneSettings(Segment, A);
                    const float LaneCount = FMath::Clamp(EvaluateLaneCount(Segment, A), 1.0f, static_cast<float>(MaxLaneLines + 1));
                    const int32 CenterLineCount = FMath::Max(1, FMath::CeilToInt(LaneCount) - 1);
                    const int32 LineCount = CenterLineCount + (LaneSettings.bGenerateEdgeLines ? 2 : 0);
                    if (LineIndex >= LineCount)
                    {
                        bPreviousActive = false;
                        PreviousVertex = INDEX_NONE;
                        continue;
                    }
                    if (DoublePass == 1 && LaneSettings.Type != ERallyLaneType::Double)
                    {
                        bPreviousActive = false;
                        PreviousVertex = INDEX_NONE;
                        continue;
                    }
                    const bool bIsEdgeLine = LaneSettings.bGenerateEdgeLines && LineIndex >= CenterLineCount;
                    const float LineWeight = bIsEdgeLine
                        ? 1.0f
                        : FMath::Clamp(LaneCount - static_cast<float>(LineIndex + 1), 0.0f, 1.0f);
                    if (LineWeight <= KINDA_SMALL_NUMBER)
                    {
                        bPreviousActive = false;
                        PreviousVertex = INDEX_NONE;
                        continue;
                    }

                    FVector Location, Forward, Right;
                    if (!GetSegmentFrame(Segment, A, Location, Forward, Right))
                    {
                        bPreviousActive = false;
                        PreviousVertex = INDEX_NONE;
                        continue;
                    }
                    const FRallyRoadSettings RoadSettings = EvaluateSettings(Segment, A);
                    const float HalfRoadWidth = RoadSettings.Width * 0.5f;
                    const float LineNormalized = bIsEdgeLine
                        ? (LineIndex == CenterLineCount ? -1.0f : 1.0f)
                        : (LaneCount > 1.0f
                            ? (-1.0f + 2.0f * static_cast<float>(LineIndex + 1) / LaneCount)
                            : 0.0f);
                    const float DoubleOffset = LaneSettings.Type == ERallyLaneType::Double
                        ? (DoublePass == 0 ? -1.0f : 1.0f) * LaneSettings.Width * 1.5f
                        : 0.0f;
                    const float EdgeInset = FMath::Max(0.0f, LaneSettings.EdgeLineOffset + LaneSettings.Width * 0.5f);
                    const float CenterOffset = bIsEdgeLine
                        ? LineNormalized * FMath::Max(0.0f, HalfRoadWidth - EdgeInset) + LaneSettings.LateralOffset + DoubleOffset
                        : LineNormalized * HalfRoadWidth + LaneSettings.LateralOffset + DoubleOffset;
                    const float BankRadians = FMath::DegreesToRadians(GetContinuousBankAngle(Segment, A));
                    const FVector BankedRight = FQuat(Forward, BankRadians).RotateVector(Right).GetSafeNormal();
                    const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
                    const float Crown = RallyCoursePrivate::CrownOffset(RoadSettings.Crown, LineNormalized, CenterOffset);
                    const FVector Center = Location + BankedRight * CenterOffset + SurfaceUp * (Crown + LaneSettings.HeightOffset);
                    const float HalfLineWidth = LaneSettings.Width * 0.5f * LineWeight;
                    const float LineThickness = FMath::Max(0.0f, LaneSettings.Thickness);
                    const bool bDashed = LaneSettings.Type == ERallyLaneType::Dashed;
                    const float PatternLength = FMath::Max(1.0f, LaneSettings.DashLength + LaneSettings.DashGap);
                    const float Distance = DistanceBeforeSegment + EstimateSegmentDistance(Segment, A);
                    const bool bPatternActive = !bDashed || FMath::Fmod(FMath::Max(0.0f, Distance), PatternLength) < LaneSettings.DashLength;
                    const FVector Left = Center - BankedRight * HalfLineWidth;
                    const FVector RightVertex = Center + BankedRight * HalfLineWidth;
                    const int32 CurrentVertex = Vertices.Num();
                    const FVector BottomLeft = Left - SurfaceUp * LineThickness;
                    const FVector BottomRight = RightVertex - SurfaceUp * LineThickness;
                    Vertices.Append({
                        RallyCoursePrivate::ToLocalPosition(LaneMesh, Left),
                        RallyCoursePrivate::ToLocalPosition(LaneMesh, RightVertex),
                        RallyCoursePrivate::ToLocalPosition(LaneMesh, BottomLeft),
                        RallyCoursePrivate::ToLocalPosition(LaneMesh, BottomRight) });
                    Normals.Append({
                        RallyCoursePrivate::ToLocalNormal(LaneMesh, SurfaceUp),
                        RallyCoursePrivate::ToLocalNormal(LaneMesh, SurfaceUp),
                        RallyCoursePrivate::ToLocalNormal(LaneMesh, -SurfaceUp),
                        RallyCoursePrivate::ToLocalNormal(LaneMesh, -SurfaceUp) });
                    UV0.Append({ FVector2D(Distance, 0.0f), FVector2D(Distance, 1.0f), FVector2D(Distance, 0.0f), FVector2D(Distance, 1.0f) });
                    SectionMaterial = LaneSettings.Material;
                    bHasAnySample = true;
                    if (bPatternActive && bPreviousActive && PreviousVertex != INDEX_NONE)
                    {
                        // Top, bottom, and both longitudinal side faces of the thick marking.
                        Indices.Append({ PreviousVertex, PreviousVertex + 1, CurrentVertex, CurrentVertex, PreviousVertex + 1, CurrentVertex + 1 });
                        Indices.Append({ PreviousVertex + 2, CurrentVertex + 2, PreviousVertex + 3, PreviousVertex + 3, CurrentVertex + 2, CurrentVertex + 3 });
                        Indices.Append({ PreviousVertex, CurrentVertex, PreviousVertex + 2, PreviousVertex + 2, CurrentVertex, CurrentVertex + 2 });
                        Indices.Append({ PreviousVertex + 1, PreviousVertex + 3, CurrentVertex + 1, CurrentVertex + 1, PreviousVertex + 3, CurrentVertex + 3 });
                    }
                    PreviousVertex = CurrentVertex;
                    bPreviousActive = bPatternActive;
                }

                if (bHasAnySample && Vertices.Num() > 0)
                {
                    LaneMesh->CreateMeshSection(SectionIndex, Vertices, Indices, Normals, UV0, {}, {}, true);
                    LaneMesh->SetMaterial(SectionIndex, SectionMaterial);
                    ++SectionIndex;
                }
            }
        }
        DistanceBeforeSegment += SegmentLength;
    }
}

void ARallyCourseActor::BuildAccessoryMesh()
{
    AccessoryMesh->ClearAllMeshSections();
    if (!CourseData) return;

    const int32 Samples = FMath::Max(1, SamplesPerSegment);
    int32 SectionIndex = 0;
    const TArray<int32> OrderedSegments = GetOrderedSegmentIndices();
    for (const int32 OrderedIndex : OrderedSegments)
    {
        const FRallyCourseSegment& Segment = CourseData->Segments[OrderedIndex];
        for (const FRallyAccessorySettings& Accessory : Segment.Accessories)
        {
            if (!Accessory.bEnabled || Accessory.EndAlpha <= Accessory.StartAlpha) continue;
            if (Accessory.Side == 0 && Accessory.Category != ERallyAccessoryCategory::Tunnel)
            {
                UE_LOG(LogTemp, Warning, TEXT("RallyCourse: accessory '%s' has invalid Side=0; generation skipped."), *Accessory.ShapeName.ToString());
                continue;
            }
            float EffectiveScaleX = FMath::Max(0.01f, FMath::Abs(Accessory.Scale.X));
            const float EffectiveScaleY = FMath::Max(0.01f, FMath::Abs(Accessory.Scale.Y));
            if (Accessory.Category == ERallyAccessoryCategory::Fence && Accessory.PostMesh)
            {
                const FStaticMeshRenderData* PostRenderData = Accessory.PostMesh->GetRenderData();
                if (!PostRenderData || PostRenderData->LODResources.Num() == 0) continue;
                const FStaticMeshLODResources& PostLOD = PostRenderData->LODResources[0];
                const int32 PostVertexCount = PostLOD.VertexBuffers.PositionVertexBuffer.GetNumVertices();
                const int32 PostIndexCount = PostLOD.IndexBuffer.GetNumIndices();
                if (PostVertexCount == 0 || PostIndexCount < 3) continue;

                float MinZ = TNumericLimits<float>::Max();
                float MaxZ = TNumericLimits<float>::Lowest();
                for (int32 VertexIndex = 0; VertexIndex < PostVertexCount; ++VertexIndex)
                {
                    MinZ = FMath::Min(MinZ, static_cast<float>(PostLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(VertexIndex).Z));
                    MaxZ = FMath::Max(MaxZ, static_cast<float>(PostLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(VertexIndex).Z));
                }
                const float SourceHeight = FMath::Max(KINDA_SMALL_NUMBER, MaxZ - MinZ);
                const float VerticalScale = FMath::Max(1.0f, Accessory.PostHeight) * EffectiveScaleY / SourceHeight;
                const float StartDistance = EstimateSegmentDistance(Segment, Accessory.StartAlpha);
                const float EndDistance = EstimateSegmentDistance(Segment, Accessory.EndAlpha);
                const float FenceLength = FMath::Max(0.0f, EndDistance - StartDistance);
                const float PostSpacing = FMath::Max(1.0f, Accessory.PostSpacing);
                const int32 PostCount = FenceLength > KINDA_SMALL_NUMBER
                    ? FMath::Max(2, FMath::CeilToInt(FenceLength / PostSpacing) + 1)
                    : 1;
                TArray<FVector> PostVertices;
                TArray<int32> PostIndices;
                TArray<FVector> PostNormals;
                TArray<FVector2D> PostUV0;
                TArray<FVector> PostBaseLocations;
                TArray<FVector> PostRights;
                TArray<FVector> PostUps;
                PostVertices.Reserve(PostCount * PostVertexCount);
                PostNormals.Reserve(PostCount * PostVertexCount);
                PostUV0.Reserve(PostCount * PostVertexCount);
                PostBaseLocations.Reserve(PostCount);
                PostRights.Reserve(PostCount);
                PostUps.Reserve(PostCount);

                const int32 SideSign = Accessory.Side < 0 ? -1 : 1;
                auto AlphaAtDistance = [this, &Segment, StartDistance, EndDistance](float TargetDistance)
                {
                    float Low = 0.0f;
                    float High = 1.0f;
                    const float ClampedTarget = FMath::Clamp(TargetDistance, StartDistance, EndDistance);
                    for (int32 Iteration = 0; Iteration < 12; ++Iteration)
                    {
                        const float Mid = (Low + High) * 0.5f;
                        if (EstimateSegmentDistance(Segment, Mid) < ClampedTarget) Low = Mid;
                        else High = Mid;
                    }
                    return (Low + High) * 0.5f;
                };
                for (int32 PostIndex = 0; PostIndex < PostCount; ++PostIndex)
                {
                    const float TargetDistance = StartDistance + FMath::Min(FenceLength, PostIndex * PostSpacing);
                    const float Alpha = PostCount > 1 ? AlphaAtDistance(TargetDistance) : Accessory.StartAlpha;
                    FVector Location, Forward, Right;
                    if (!GetSegmentFrame(Segment, Alpha, Location, Forward, Right)) continue;
                    const FRallyRoadSettings RoadSettings = EvaluateSettings(Segment, Alpha);
                    const FVector BankedRight = FQuat(Forward, FMath::DegreesToRadians(RoadSettings.BankAngle)).RotateVector(Right).GetSafeNormal();
                    const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
                    float FenceLateralOffset = RoadSettings.Width * 0.5f + Accessory.RoadEdgeOffset;
                    if (Accessory.bFenceAtSidewalkInnerEdge)
                    {
                        for (const FRallyAccessorySettings& Sidewalk : Segment.Accessories)
                        {
                            if (!Sidewalk.bEnabled || Sidewalk.Category != ERallyAccessoryCategory::Sidewalk
                                || Sidewalk.Side != Accessory.Side || !Sidewalk.ImportedProfile
                                || Sidewalk.EndAlpha <= Accessory.StartAlpha || Sidewalk.StartAlpha >= Accessory.EndAlpha)
                            {
                                continue;
                            }
                            const FStaticMeshRenderData* SidewalkRenderData = Sidewalk.ImportedProfile->GetRenderData();
                            if (!SidewalkRenderData || SidewalkRenderData->LODResources.Num() == 0) continue;
                            const FStaticMeshLODResources& SidewalkLOD = SidewalkRenderData->LODResources[0];
                            const int32 SidewalkVertexCount = SidewalkLOD.VertexBuffers.PositionVertexBuffer.GetNumVertices();
                            if (SidewalkVertexCount == 0) continue;
                            float SidewalkMinY = TNumericLimits<float>::Max();
                            float SidewalkMaxY = TNumericLimits<float>::Lowest();
                            for (int32 SidewalkVertexIndex = 0; SidewalkVertexIndex < SidewalkVertexCount; ++SidewalkVertexIndex)
                            {
                                const float SidewalkY = static_cast<float>(SidewalkLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(SidewalkVertexIndex).Y);
                                SidewalkMinY = FMath::Min(SidewalkMinY, SidewalkY);
                                SidewalkMaxY = FMath::Max(SidewalkMaxY, SidewalkY);
                            }
                            const float SidewalkInnerY = SideSign < 0 ? SidewalkMaxY : SidewalkMinY;
                            FenceLateralOffset = RoadSettings.Width * 0.5f + Sidewalk.RoadEdgeOffset
                                + SidewalkInnerY * FMath::Max(0.01f, FMath::Abs(Sidewalk.Scale.X))
                                + Accessory.RoadEdgeOffset;
                            break;
                        }
                    }
                    const float EdgeOffset = static_cast<float>(SideSign) * FenceLateralOffset;
                    PostBaseLocations.Add(Location + BankedRight * EdgeOffset + SurfaceUp * Accessory.HeightOffset);
                    PostRights.Add(BankedRight);
                    PostUps.Add(SurfaceUp);
                    const int32 VertexOffset = PostVertices.Num();
                    for (int32 VertexIndex = 0; VertexIndex < PostVertexCount; ++VertexIndex)
                    {
                        const FVector3f Source3f = PostLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(VertexIndex);
                        const FVector Source(Source3f);
                        const FVector WorldVertex = Location + Forward * Source.X * EffectiveScaleX
                            + BankedRight * (EdgeOffset + static_cast<float>(SideSign) * Source.Y * EffectiveScaleX)
                            + SurfaceUp * (Accessory.HeightOffset + (Source.Z - MinZ) * VerticalScale);
                        PostVertices.Add(RallyCoursePrivate::ToLocalPosition(AccessoryMesh, WorldVertex));
                        PostNormals.Add(RallyCoursePrivate::ToLocalNormal(AccessoryMesh, SurfaceUp));
                        PostUV0.Add(FVector2D(Source.X, Source.Z));
                    }
                    for (int32 Index = 0; Index + 2 < PostIndexCount; Index += 3)
                    {
                        const uint32 RawA = PostLOD.IndexBuffer.GetIndex(Index);
                        const uint32 RawB = PostLOD.IndexBuffer.GetIndex(Index + 1);
                        const uint32 RawC = PostLOD.IndexBuffer.GetIndex(Index + 2);
                        if (RawA >= static_cast<uint32>(PostVertexCount) || RawB >= static_cast<uint32>(PostVertexCount) || RawC >= static_cast<uint32>(PostVertexCount)) continue;
                        PostIndices.Append({ VertexOffset + static_cast<int32>(RawA), VertexOffset + static_cast<int32>(RawB), VertexOffset + static_cast<int32>(RawC) });
                    }
                }
                if (Accessory.RailMesh && Accessory.RailCount > 0 && PostBaseLocations.Num() > 1)
                {
                    const int32 EffectiveRailCount = FMath::Clamp(Accessory.RailCount, 1, 8);
                    const FStaticMeshRenderData* RailRenderData = Accessory.RailMesh->GetRenderData();
                    if (RailRenderData && RailRenderData->LODResources.Num() > 0)
                    {
                        const FStaticMeshLODResources& RailLOD = RailRenderData->LODResources[0];
                        const int32 RailVertexCount = RailLOD.VertexBuffers.PositionVertexBuffer.GetNumVertices();
                        const int32 RailIndexCount = RailLOD.IndexBuffer.GetNumIndices();
                        if (RailVertexCount > 0 && RailIndexCount >= 3)
                        {
                            float RailMinX = TNumericLimits<float>::Max();
                            float RailMaxX = TNumericLimits<float>::Lowest();
                            float RailMinZ = TNumericLimits<float>::Max();
                            for (int32 RailVertexIndex = 0; RailVertexIndex < RailVertexCount; ++RailVertexIndex)
                            {
                                const FVector3f RailSource = RailLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(RailVertexIndex);
                                RailMinX = FMath::Min(RailMinX, static_cast<float>(RailSource.X));
                                RailMaxX = FMath::Max(RailMaxX, static_cast<float>(RailSource.X));
                                RailMinZ = FMath::Min(RailMinZ, static_cast<float>(RailSource.Z));
                            }
                            const float RailSourceLength = FMath::Max(KINDA_SMALL_NUMBER, RailMaxX - RailMinX);
                            const float RailSourceCenterX = (RailMinX + RailMaxX) * 0.5f;
                            const float RailVerticalSpacing = FMath::Max(0.0f, Accessory.RailSpacing);
                            TArray<FVector> RailVertices;
                            TArray<int32> RailIndices;
                            TArray<FVector> RailNormals;
                            TArray<FVector2D> RailUV0;
                            const int32 RailSpanCount = PostBaseLocations.Num() - 1;
                            const int32 RailSectionVertexCount = RailSpanCount * EffectiveRailCount * RailVertexCount;
                            RailVertices.Reserve(RailSectionVertexCount);
                            RailNormals.Reserve(RailSectionVertexCount);
                            RailUV0.Reserve(RailSectionVertexCount);
                            for (int32 SpanIndex = 0; SpanIndex < RailSpanCount; ++SpanIndex)
                            {
                                const FVector Start = PostBaseLocations[SpanIndex];
                                const FVector End = PostBaseLocations[SpanIndex + 1];
                                const FVector RailForward = (End - Start).GetSafeNormal();
                                if (RailForward.IsNearlyZero()) continue;
                                FVector RailRight = (PostRights[SpanIndex] + PostRights[SpanIndex + 1]).GetSafeNormal();
                                if (RailRight.IsNearlyZero()) RailRight = PostRights[SpanIndex];
                                FVector RailUp = FVector::CrossProduct(RailForward, RailRight).GetSafeNormal();
                                if (RailUp.IsNearlyZero()) RailUp = (PostUps[SpanIndex] + PostUps[SpanIndex + 1]).GetSafeNormal();
                                RailRight = FVector::CrossProduct(RailUp, RailForward).GetSafeNormal();
                                const FVector Midpoint = (Start + End) * 0.5f;
                                const float RailLength = (End - Start).Size();
                                for (int32 RailIndex = 0; RailIndex < EffectiveRailCount; ++RailIndex)
                                {
                                    const float RailBaseHeight = Accessory.RailHeight + RailIndex * RailVerticalSpacing;
                                    const int32 VertexOffset = RailVertices.Num();
                                    for (int32 RailVertexIndex = 0; RailVertexIndex < RailVertexCount; ++RailVertexIndex)
                                    {
                                        const FVector3f RailSource3f = RailLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(RailVertexIndex);
                                        const FVector RailSource(RailSource3f);
                                        const FVector WorldVertex = Midpoint
                                            + RailForward * ((RailSource.X - RailSourceCenterX) * RailLength / RailSourceLength)
                                            + RailRight * (RailSource.Y * EffectiveScaleX)
                                            + RailUp * (RailBaseHeight + (RailSource.Z - RailMinZ) * EffectiveScaleY);
                                        RailVertices.Add(RallyCoursePrivate::ToLocalPosition(AccessoryMesh, WorldVertex));
                                        RailNormals.Add(RallyCoursePrivate::ToLocalNormal(AccessoryMesh, RailUp));
                                        RailUV0.Add(FVector2D(RailSource.X / RailSourceLength, RailSource.Z));
                                    }
                                    for (int32 Index = 0; Index + 2 < RailIndexCount; Index += 3)
                                    {
                                        const uint32 RawA = RailLOD.IndexBuffer.GetIndex(Index);
                                        const uint32 RawB = RailLOD.IndexBuffer.GetIndex(Index + 1);
                                        const uint32 RawC = RailLOD.IndexBuffer.GetIndex(Index + 2);
                                        if (RawA >= static_cast<uint32>(RailVertexCount) || RawB >= static_cast<uint32>(RailVertexCount) || RawC >= static_cast<uint32>(RailVertexCount)) continue;
                                        RailIndices.Append({ VertexOffset + static_cast<int32>(RawA), VertexOffset + static_cast<int32>(RawB), VertexOffset + static_cast<int32>(RawC) });
                                    }
                                }
                            }
                            if (RailVertices.Num() > 0 && RailIndices.Num() > 0)
                            {
                                AccessoryMesh->CreateMeshSection(SectionIndex, RailVertices, RailIndices, RailNormals, RailUV0, {}, {}, false);
                                AccessoryMesh->SetMaterial(SectionIndex, Accessory.Material);
                                ++SectionIndex;
                            }
                        }
                    }
                }
                if (SideSign < 0)
                {
                    for (int32 Index = 0; Index + 2 < PostIndices.Num(); Index += 3)
                    {
                        Swap(PostIndices[Index + 1], PostIndices[Index + 2]);
                    }
                    for (FVector& Normal : PostNormals)
                    {
                        Normal *= -1.0f;
                    }
                }
                if (PostVertices.Num() > 0 && PostIndices.Num() > 0)
                {
                    AccessoryMesh->CreateMeshSection(SectionIndex, PostVertices, PostIndices, PostNormals, PostUV0, {}, {}, false);
                    AccessoryMesh->SetMaterial(SectionIndex, Accessory.Material);
                    ++SectionIndex;
                }
                continue;
            }
            if (!Accessory.ImportedProfile) continue;
            const FStaticMeshRenderData* RenderData = Accessory.ImportedProfile->GetRenderData();
            if (!RenderData || RenderData->LODResources.Num() == 0) continue;

            const FStaticMeshLODResources& LOD = RenderData->LODResources[0];
            const int32 ProfileVertexCount = LOD.VertexBuffers.PositionVertexBuffer.GetNumVertices();
            if (ProfileVertexCount == 0 || LOD.IndexBuffer.GetNumIndices() < 3) continue;

            float ProfileMinY = TNumericLimits<float>::Max();
            float ProfileMaxY = TNumericLimits<float>::Lowest();
            float ProfileMinZ = TNumericLimits<float>::Max();
            float ProfileMaxZ = TNumericLimits<float>::Lowest();
            for (int32 ProfileIndex = 0; ProfileIndex < ProfileVertexCount; ++ProfileIndex)
            {
                const FVector3f Profile3f = LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(ProfileIndex);
                ProfileMinY = FMath::Min(ProfileMinY, static_cast<float>(Profile3f.Y));
                ProfileMaxY = FMath::Max(ProfileMaxY, static_cast<float>(Profile3f.Y));
                ProfileMinZ = FMath::Min(ProfileMinZ, static_cast<float>(Profile3f.Z));
                ProfileMaxZ = FMath::Max(ProfileMaxZ, static_cast<float>(Profile3f.Z));
            }
            const bool bTunnel = Accessory.Category == ERallyAccessoryCategory::Tunnel;
            const float TunnelProfileWidth = ProfileMaxY - ProfileMinY;
            const float TunnelProfileCenterY = (ProfileMinY + ProfileMaxY) * 0.5f;
            if (bTunnel && TunnelProfileWidth <= KINDA_SMALL_NUMBER) continue;
            if (bTunnel)
            {
                const float TunnelAlpha = (Accessory.StartAlpha + Accessory.EndAlpha) * 0.5f;
                const float RoadHalfWidth = EvaluateSettings(Segment, TunnelAlpha).Width * 0.5f;
                float TunnelHalfWidth = RoadHalfWidth;
                for (const FRallyAccessorySettings& WidthAccessory : Segment.Accessories)
                {
                    if (!WidthAccessory.bEnabled || WidthAccessory.Category != ERallyAccessoryCategory::Sidewalk || !WidthAccessory.ImportedProfile) continue;
                    if (WidthAccessory.EndAlpha <= Accessory.StartAlpha || WidthAccessory.StartAlpha >= Accessory.EndAlpha) continue;
                    const FStaticMeshRenderData* WalkwayRenderData = WidthAccessory.ImportedProfile->GetRenderData();
                    if (!WalkwayRenderData || WalkwayRenderData->LODResources.Num() == 0) continue;
                    const FStaticMeshLODResources& WalkwayLOD = WalkwayRenderData->LODResources[0];
                    const int32 WalkwayVertexCount = WalkwayLOD.VertexBuffers.PositionVertexBuffer.GetNumVertices();
                    if (WalkwayVertexCount == 0) continue;
                    float WalkwayMinY = TNumericLimits<float>::Max();
                    float WalkwayMaxY = TNumericLimits<float>::Lowest();
                    for (int32 WalkwayIndex = 0; WalkwayIndex < WalkwayVertexCount; ++WalkwayIndex)
                    {
                        const float WalkwayY = static_cast<float>(WalkwayLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(WalkwayIndex).Y);
                        WalkwayMinY = FMath::Min(WalkwayMinY, WalkwayY);
                        WalkwayMaxY = FMath::Max(WalkwayMaxY, WalkwayY);
                    }
                    const float WalkwaySideSign = WidthAccessory.Side < 0 ? -1.0f : 1.0f;
                    const float WalkwayOuterY = WalkwaySideSign < 0.0f ? -WalkwayMinY : WalkwayMaxY;
                    TunnelHalfWidth = FMath::Max(TunnelHalfWidth,
                        RoadHalfWidth + WidthAccessory.RoadEdgeOffset
                        + WalkwayOuterY * FMath::Max(0.01f, FMath::Abs(WidthAccessory.Scale.X)));
                }
                EffectiveScaleX = FMath::Max(0.01f, (TunnelHalfWidth * 2.0f) / TunnelProfileWidth);
            }

            TArray<int32> ProfileToWelded;
            TArray<int32> WeldedToProfile;
            TMap<FIntVector, int32> WeldedLookup;
            ProfileToWelded.SetNum(ProfileVertexCount);
            for (int32 ProfileIndex = 0; ProfileIndex < ProfileVertexCount; ++ProfileIndex)
            {
                const FVector3f Profile3f = LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(ProfileIndex);
                const FVector Profile(Profile3f);
                const FIntVector Key(
                    FMath::RoundToInt(Profile.X * 1000.0f),
                    FMath::RoundToInt(Profile.Y * 1000.0f),
                    FMath::RoundToInt(Profile.Z * 1000.0f));
                if (const int32* Existing = WeldedLookup.Find(Key))
                {
                    ProfileToWelded[ProfileIndex] = *Existing;
                }
                else
                {
                    const int32 WeldedIndex = WeldedToProfile.Num();
                    WeldedLookup.Add(Key, WeldedIndex);
                    WeldedToProfile.Add(ProfileIndex);
                    ProfileToWelded[ProfileIndex] = WeldedIndex;
                }
            }
            const int32 WeldedProfileCount = WeldedToProfile.Num();

            TArray<FVector> Vertices;
            TArray<int32> Indices;
            TArray<FVector> NormalAccumulation;
            TArray<FVector2D> UV0;
            TArray<FIntVector> ProfileTriangles;
            const int32 SideSign = Accessory.Side < 0 ? -1 : 1;
            const int32 AccessorySamples = FMath::Max(1, FMath::CeilToInt((Accessory.EndAlpha - Accessory.StartAlpha) * Samples));
            const float RetainingWallStartDistance = EstimateSegmentDistance(Segment, Accessory.StartAlpha);
            const float RetainingWallEndDistance = EstimateSegmentDistance(Segment, Accessory.EndAlpha);
            float EffectiveRetainingWallSlopeLength = FMath::Min(FMath::Max(0.0f, Accessory.RetainingWallEndSlopeLength), (RetainingWallEndDistance - RetainingWallStartDistance) * 0.5f);
            if (Accessory.Category == ERallyAccessoryCategory::RetainingWall && Accessory.RetainingWallEndSlopeAngle > KINDA_SMALL_NUMBER)
            {
                const float WallVerticalExtent = FMath::Max(
                    FMath::Abs(Accessory.HeightOffset + ProfileMinZ * EffectiveScaleY),
                    FMath::Abs(Accessory.HeightOffset + ProfileMaxZ * EffectiveScaleY));
                const float AngleRadians = FMath::DegreesToRadians(FMath::Clamp(Accessory.RetainingWallEndSlopeAngle, 0.0f, 89.0f));
                const float AngleSlopeLength = WallVerticalExtent / FMath::Max(KINDA_SMALL_NUMBER, FMath::Tan(AngleRadians));
                EffectiveRetainingWallSlopeLength = FMath::Min(EffectiveRetainingWallSlopeLength, AngleSlopeLength);
            }

            auto ProfileVertexAt = [&](int32 VertexIndex, float Alpha) -> FVector
            {
                FVector Location, Forward, Right;
                if (!GetSegmentFrame(Segment, Alpha, Location, Forward, Right)) return FVector::ZeroVector;
                const FRallyRoadSettings RoadSettings = EvaluateSettings(Segment, Alpha);
                const float BankRadians = FMath::DegreesToRadians(RoadSettings.BankAngle);
                const FVector BankedRight = FQuat(Forward, BankRadians).RotateVector(Right).GetSafeNormal();
                const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
                const FVector3f Profile3f = LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(VertexIndex);
                const FVector Profile(Profile3f);
                const float HalfRoadWidth = RoadSettings.Width * 0.5f;
                const float EdgeOffset = static_cast<float>(SideSign) * (HalfRoadWidth + Accessory.RoadEdgeOffset);
                const FVector RoadEdge = Location + BankedRight * EdgeOffset;
                if (bTunnel)
                {
                    return Location
                        + BankedRight * ((Profile.Y - TunnelProfileCenterY) * EffectiveScaleX)
                        + SurfaceUp * (Accessory.HeightOffset + Profile.Z * EffectiveScaleY);
                }
                float RetainingWallEndSlopeFactor = 1.0f;
                if (Accessory.Category == ERallyAccessoryCategory::RetainingWall && EffectiveRetainingWallSlopeLength > KINDA_SMALL_NUMBER)
                {
                    const float CurrentDistance = EstimateSegmentDistance(Segment, Alpha);
                    RetainingWallEndSlopeFactor = FMath::Min(1.0f, FMath::Min(
                        FMath::Max(0.0f, CurrentDistance - RetainingWallStartDistance) / EffectiveRetainingWallSlopeLength,
                        FMath::Max(0.0f, RetainingWallEndDistance - CurrentDistance) / EffectiveRetainingWallSlopeLength));
                }
                return RoadEdge
                    + BankedRight * (static_cast<float>(SideSign) * Profile.Y * EffectiveScaleX)
                    + SurfaceUp * ((Accessory.HeightOffset + Profile.Z * EffectiveScaleY) * RetainingWallEndSlopeFactor);
            };

            auto RingVertexIndex = [&ProfileToWelded, WeldedProfileCount](int32 RingIndex, int32 ProfileIndex)
            {
                return RingIndex * WeldedProfileCount + ProfileToWelded[ProfileIndex];
            };

            for (int32 SampleIndex = 0; SampleIndex <= AccessorySamples; ++SampleIndex)
            {
                const float Alpha = FMath::Lerp(Accessory.StartAlpha, Accessory.EndAlpha, static_cast<float>(SampleIndex) / AccessorySamples);
                const int32 RingStart = Vertices.Num();
                for (int32 WeldedIndex = 0; WeldedIndex < WeldedProfileCount; ++WeldedIndex)
                {
                    Vertices.Add(RallyCoursePrivate::ToLocalPosition(AccessoryMesh, ProfileVertexAt(WeldedToProfile[WeldedIndex], Alpha)));
                    NormalAccumulation.Add(FVector::ZeroVector);
                    UV0.Add(FVector2D(Alpha, static_cast<float>(WeldedIndex) / FMath::Max(1, WeldedProfileCount - 1)));
                }
                (void)RingStart;
            }

            // Edges appearing once in the triangulation are the profile boundary; shared internal edges cancel out.
            struct FBoundaryEdge
            {
                FIntPoint Oriented;
                int32 Count = 0;
            };
            TMap<uint64, FBoundaryEdge> BoundaryEdges;
            bool bWindingMismatch = false;
            auto RegisterEdge = [&BoundaryEdges, &ProfileToWelded, &bWindingMismatch](int32 A, int32 B)
            {
                const int32 WeldedA = ProfileToWelded[A];
                const int32 WeldedB = ProfileToWelded[B];
                const uint32 MinIndex = static_cast<uint32>(FMath::Min(WeldedA, WeldedB));
                const uint32 MaxIndex = static_cast<uint32>(FMath::Max(WeldedA, WeldedB));
                const uint64 Key = (static_cast<uint64>(MinIndex) << 32) | MaxIndex;
                if (FBoundaryEdge* Existing = BoundaryEdges.Find(Key))
                {
                    if (Existing->Count == 1)
                    {
                        const int32 ExistingA = ProfileToWelded[Existing->Oriented.X];
                        const int32 ExistingB = ProfileToWelded[Existing->Oriented.Y];
                        if (ExistingA == WeldedA && ExistingB == WeldedB) bWindingMismatch = true;
                    }
                    ++Existing->Count;
                }
                else
                {
                    FBoundaryEdge NewEdge;
                    NewEdge.Oriented = FIntPoint(A, B);
                    NewEdge.Count = 1;
                    BoundaryEdges.Add(Key, NewEdge);
                }
            };

            for (int32 TriangleIndex = 0; TriangleIndex + 2 < LOD.IndexBuffer.GetNumIndices(); TriangleIndex += 3)
            {
                const uint32 RawA = LOD.IndexBuffer.GetIndex(TriangleIndex);
                const uint32 RawB = LOD.IndexBuffer.GetIndex(TriangleIndex + 1);
                const uint32 RawC = LOD.IndexBuffer.GetIndex(TriangleIndex + 2);
                if (RawA >= static_cast<uint32>(ProfileVertexCount) || RawB >= static_cast<uint32>(ProfileVertexCount) || RawC >= static_cast<uint32>(ProfileVertexCount))
                {
                    UE_LOG(LogTemp, Warning, TEXT("RallyCourse: accessory profile '%s' contains an out-of-range index."), *Accessory.ShapeName.ToString());
                    continue;
                }
                const int32 A = static_cast<int32>(RawA);
                const int32 B = static_cast<int32>(RawB);
                const int32 C = static_cast<int32>(RawC);
                const FVector TriangleA = ProfileVertexAt(A, Accessory.StartAlpha);
                const FVector TriangleB = ProfileVertexAt(B, Accessory.StartAlpha);
                const FVector TriangleC = ProfileVertexAt(C, Accessory.StartAlpha);
                if (FVector::CrossProduct(TriangleB - TriangleA, TriangleC - TriangleA).SizeSquared() <= KINDA_SMALL_NUMBER)
                {
                    UE_LOG(LogTemp, Warning, TEXT("RallyCourse: degenerate accessory profile triangle skipped for '%s'."), *Accessory.ShapeName.ToString());
                    continue;
                }
                ProfileTriangles.Add(FIntVector(A, B, C));
                RegisterEdge(A, B);
                RegisterEdge(B, C);
                RegisterEdge(C, A);
            }

            if (ProfileTriangles.Num() == 0 || BoundaryEdges.Num() == 0)
            {
                UE_LOG(LogTemp, Warning, TEXT("RallyCourse: accessory profile '%s' has no valid open boundary."), *Accessory.ShapeName.ToString());
                continue;
            }

            TMap<int32, int32> BoundaryDegree;
            bool bHasNonManifoldEdge = false;
            for (const TPair<uint64, FBoundaryEdge>& Edge : BoundaryEdges)
            {
                if (Edge.Value.Count > 2) bHasNonManifoldEdge = true;
                if (Edge.Value.Count != 1) continue;
                ++BoundaryDegree.FindOrAdd(ProfileToWelded[Edge.Value.Oriented.X]);
                ++BoundaryDegree.FindOrAdd(ProfileToWelded[Edge.Value.Oriented.Y]);
            }
            bool bClosedBoundary = BoundaryDegree.Num() > 2;
            for (const TPair<int32, int32>& Degree : BoundaryDegree)
            {
                if (Degree.Value != 2)
                {
                    bClosedBoundary = false;
                    break;
                }
            }
            TMap<int32, TArray<int32>> BoundaryAdjacency;
            for (const TPair<uint64, FBoundaryEdge>& Edge : BoundaryEdges)
            {
                if (Edge.Value.Count != 1) continue;
                const int32 A = ProfileToWelded[Edge.Value.Oriented.X];
                const int32 B = ProfileToWelded[Edge.Value.Oriented.Y];
                BoundaryAdjacency.FindOrAdd(A).Add(B);
                BoundaryAdjacency.FindOrAdd(B).Add(A);
            }
            TSet<int32> VisitedBoundaryVertices;
            int32 BoundaryComponentCount = 0;
            for (const TPair<int32, TArray<int32>>& BoundaryVertex : BoundaryAdjacency)
            {
                if (VisitedBoundaryVertices.Contains(BoundaryVertex.Key)) continue;
                ++BoundaryComponentCount;
                TArray<int32> Pending;
                Pending.Add(BoundaryVertex.Key);
                VisitedBoundaryVertices.Add(BoundaryVertex.Key);
                while (Pending.Num() > 0)
                {
                    const int32 Current = Pending.Pop(EAllowShrinking::No);
                    const TArray<int32>* Neighbors = BoundaryAdjacency.Find(Current);
                    if (!Neighbors) continue;
                    for (const int32 Neighbor : *Neighbors)
                    {
                        if (VisitedBoundaryVertices.Contains(Neighbor)) continue;
                        VisitedBoundaryVertices.Add(Neighbor);
                        Pending.Add(Neighbor);
                    }
                }
            }
            if (BoundaryComponentCount != 1) bClosedBoundary = false;
            if (bHasNonManifoldEdge || bWindingMismatch || !bClosedBoundary)
            {
                UE_LOG(LogTemp, Warning, TEXT("RallyCourse: accessory profile '%s' boundary is not a closed manifold loop."), *Accessory.ShapeName.ToString());
                continue;
            }

            for (const TPair<uint64, FBoundaryEdge>& Edge : BoundaryEdges)
            {
                if (Edge.Value.Count > 2)
                {
                    UE_LOG(LogTemp, Warning, TEXT("RallyCourse: non-manifold profile edge skipped for accessory '%s'."), *Accessory.ShapeName.ToString());
                    continue;
                }
                if (Edge.Value.Count != 1) continue;
                const int32 ProfileA = Edge.Value.Oriented.X;
                const int32 ProfileB = Edge.Value.Oriented.Y;
                for (int32 SampleIndex = 0; SampleIndex < AccessorySamples; ++SampleIndex)
                {
                    const int32 A = RingVertexIndex(SampleIndex, ProfileA);
                    const int32 B = RingVertexIndex(SampleIndex, ProfileB);
                    const int32 C = RingVertexIndex(SampleIndex + 1, ProfileA);
                    const int32 D = RingVertexIndex(SampleIndex + 1, ProfileB);
                    Indices.Append({ A, C, B, B, C, D });

                    const FVector WorldA = ProfileVertexAt(ProfileA, FMath::Lerp(Accessory.StartAlpha, Accessory.EndAlpha, static_cast<float>(SampleIndex) / AccessorySamples));
                    const FVector WorldB = ProfileVertexAt(ProfileB, FMath::Lerp(Accessory.StartAlpha, Accessory.EndAlpha, static_cast<float>(SampleIndex) / AccessorySamples));
                    const FVector WorldC = ProfileVertexAt(ProfileA, FMath::Lerp(Accessory.StartAlpha, Accessory.EndAlpha, static_cast<float>(SampleIndex + 1) / AccessorySamples));
                    const FVector FaceNormal = FVector::CrossProduct(WorldC - WorldA, WorldB - WorldA).GetSafeNormal();
                    NormalAccumulation[A] += FaceNormal;
                    NormalAccumulation[B] += FaceNormal;
                    NormalAccumulation[C] += FaceNormal;
                    NormalAccumulation[D] += FaceNormal;
                }
            }

            if (Accessory.bGenerateEndCaps)
            {
                for (const FIntVector& Triangle : ProfileTriangles)
                {
                    const int32 StartA = RingVertexIndex(0, Triangle.X);
                    const int32 StartB = RingVertexIndex(0, Triangle.Y);
                    const int32 StartC = RingVertexIndex(0, Triangle.Z);
                    const int32 EndA = RingVertexIndex(AccessorySamples, Triangle.X);
                    const int32 EndB = RingVertexIndex(AccessorySamples, Triangle.Y);
                    const int32 EndC = RingVertexIndex(AccessorySamples, Triangle.Z);
                    Indices.Append({ StartA, StartB, StartC, EndC, EndB, EndA });

                    const FVector StartWorldA = ProfileVertexAt(Triangle.X, Accessory.StartAlpha);
                    const FVector StartWorldB = ProfileVertexAt(Triangle.Y, Accessory.StartAlpha);
                    const FVector StartWorldC = ProfileVertexAt(Triangle.Z, Accessory.StartAlpha);
                    const FVector EndWorldA = ProfileVertexAt(Triangle.X, Accessory.EndAlpha);
                    const FVector EndWorldB = ProfileVertexAt(Triangle.Y, Accessory.EndAlpha);
                    const FVector EndWorldC = ProfileVertexAt(Triangle.Z, Accessory.EndAlpha);
                    const FVector StartNormal = FVector::CrossProduct(StartWorldB - StartWorldA, StartWorldC - StartWorldA).GetSafeNormal();
                    const FVector EndNormal = -FVector::CrossProduct(EndWorldB - EndWorldA, EndWorldC - EndWorldA).GetSafeNormal();
                    NormalAccumulation[StartA] += StartNormal;
                    NormalAccumulation[StartB] += StartNormal;
                    NormalAccumulation[StartC] += StartNormal;
                    NormalAccumulation[EndA] += EndNormal;
                    NormalAccumulation[EndB] += EndNormal;
                    NormalAccumulation[EndC] += EndNormal;
                }
            }

            if (SideSign < 0)
            {
                for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
                {
                    Swap(Indices[Index + 1], Indices[Index + 2]);
                }
                for (FVector& AccumulatedNormal : NormalAccumulation)
                {
                    AccumulatedNormal *= -1.0f;
                }
            }

            TArray<FVector> Normals;
            Normals.Reserve(NormalAccumulation.Num());
            for (const FVector& AccumulatedNormal : NormalAccumulation)
            {
                const FVector WorldNormal = AccumulatedNormal.IsNearlyZero() ? FVector::UpVector : AccumulatedNormal.GetSafeNormal();
                Normals.Add(RallyCoursePrivate::ToLocalNormal(AccessoryMesh, WorldNormal));
            }

            if (Vertices.Num() > 0 && Indices.Num() > 0)
            {
                AccessoryMesh->CreateMeshSection(SectionIndex, Vertices, Indices, Normals, UV0, {}, {}, false);
                AccessoryMesh->SetMaterial(SectionIndex, Accessory.Material);
                ++SectionIndex;
            }
        }
    }

    if (bGenerateEmbankment && EmbankmentWidth > KINDA_SMALL_NUMBER && EmbankmentDepth > KINDA_SMALL_NUMBER)
    {
        TArray<FRallyGeologyLayer> GeologyLayers = EmbankmentGeologyLayers;
        if (GeologyLayers.Num() == 0)
        {
            FRallyGeologyLayer DefaultLayer;
            DefaultLayer.LayerName = TEXT("Fill");
            DefaultLayer.Thickness = EmbankmentDepth;
            GeologyLayers.Add(DefaultLayer);
        }
        const int32 EmbankmentSamples = FMath::Max(2, Samples);
        for (const int32 OrderedIndex : OrderedSegments)
        {
            const FRallyCourseSegment& Segment = CourseData->Segments[OrderedIndex];
            for (int32 LayerIndex = 0; LayerIndex < GeologyLayers.Num(); ++LayerIndex)
            {
                const FRallyGeologyLayer& Layer = GeologyLayers[LayerIndex];
                float LayerTopDepth = 0.0f;
                for (int32 PreviousLayerIndex = 0; PreviousLayerIndex < LayerIndex; ++PreviousLayerIndex)
                {
                    LayerTopDepth += GeologyLayers[PreviousLayerIndex].Thickness;
                }
                LayerTopDepth = FMath::Clamp(LayerTopDepth, 0.0f, EmbankmentDepth);
                const float LayerBottomDepth = FMath::Clamp(LayerTopDepth + Layer.Thickness, 0.0f, EmbankmentDepth);
                if (LayerBottomDepth <= LayerTopDepth + KINDA_SMALL_NUMBER) continue;
                for (int32 SidePass = -1; SidePass <= 1; SidePass += 2)
                {
                    TArray<FVector> Vertices;
                    TArray<int32> Indices;
                    TArray<FVector> Normals;
                    TArray<FVector2D> UV0;
                    for (int32 SampleIndex = 0; SampleIndex <= EmbankmentSamples; ++SampleIndex)
                    {
                        const float Alpha = static_cast<float>(SampleIndex) / EmbankmentSamples;
                        FVector Location, Forward, Right;
                        if (!GetSegmentFrame(Segment, Alpha, Location, Forward, Right)) continue;
                        const FRallyRoadSettings RoadSettings = EvaluateSettings(Segment, Alpha);
                        const FVector BankedRight = FQuat(Forward, FMath::DegreesToRadians(RoadSettings.BankAngle)).RotateVector(Right).GetSafeNormal();
                        const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
                        const float HalfRoadWidth = FMath::Max(1.0f, RoadSettings.Width * 0.5f);
                        const float Side = static_cast<float>(SidePass);
                        const FVector RoadEdge = Location + BankedRight * (Side * HalfRoadWidth);
                        const float TopSlopeOffset = FMath::Min(EmbankmentWidth, LayerTopDepth * FMath::Max(0.01f, EmbankmentSlopeRatio));
                        const float BottomSlopeOffset = FMath::Min(EmbankmentWidth, LayerBottomDepth * FMath::Max(0.01f, EmbankmentSlopeRatio));
                        const FVector Inner = RoadEdge + BankedRight * (Side * TopSlopeOffset) - SurfaceUp * LayerTopDepth;
                        const FVector Outer = RoadEdge + BankedRight * (Side * BottomSlopeOffset) - SurfaceUp * LayerBottomDepth;
                        const int32 Base = Vertices.Num();
                        Vertices.Append({ RallyCoursePrivate::ToLocalPosition(AccessoryMesh, Inner), RallyCoursePrivate::ToLocalPosition(AccessoryMesh, Outer) });
                        Normals.Append({ RallyCoursePrivate::ToLocalNormal(AccessoryMesh, SurfaceUp), RallyCoursePrivate::ToLocalNormal(AccessoryMesh, SurfaceUp) });
                        UV0.Append({ FVector2D(Alpha, LayerTopDepth), FVector2D(Alpha, LayerBottomDepth) });
                        if (SampleIndex > 0)
                        {
                            Indices.Append({ Base - 2, Base, Base - 1, Base - 1, Base, Base + 1 });
                        }
                    }
                    if (Vertices.Num() > 0 && Indices.Num() > 0)
                    {
                        AccessoryMesh->CreateMeshSection(SectionIndex, Vertices, Indices, Normals, UV0, {}, {}, false);
                        AccessoryMesh->SetMaterial(SectionIndex, Layer.Material);
                        ++SectionIndex;
                    }
                }
            }
        }
    }
}

#if WITH_EDITOR
void ARallyCourseActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    Super::PostEditChangeProperty(PropertyChangedEvent);
    if (PropertyChangedEvent.Property && PropertyChangedEvent.Property->GetFName() == GET_MEMBER_NAME_CHECKED(ARallyCourseActor, TargetLandscape))
    {
        RestorePreviousLandscapeIfTargetChanged();
    }
    bSkipSharpJunctionWarningForPropertyChange = true;
    RebuildCourse();
    bSkipSharpJunctionWarningForPropertyChange = false;
}
#endif
