#include "ComponentVisualizer.h"
#include "Editor/UnrealEdEngine.h"
#include "UnrealEdGlobals.h"
#include "PrimitiveDrawInterface.h"
#include "SceneView.h"
#include "RallyCourseActor.h"
#include "RallyCourseHandleComponent.h"
#include "ScopedTransaction.h"
#include "Editor.h"

class HRallyCourseHandleProxy : public HComponentVisProxy
{
    DECLARE_HIT_PROXY();
public:
    HRallyCourseHandleProxy(const UActorComponent* InComponent, int32 InNodeIndex, const FGuid& InPointId, const FGuid& InSegmentId = FGuid(), float InSegmentAlpha = 0.0f)
        : HComponentVisProxy(InComponent, HPP_Wireframe), NodeIndex(InNodeIndex), PointId(InPointId), SegmentId(InSegmentId), SegmentAlpha(InSegmentAlpha) {}
    int32 NodeIndex = INDEX_NONE;
    FGuid PointId;
    FGuid SegmentId;
    float SegmentAlpha = 0.0f;
};
IMPLEMENT_HIT_PROXY(HRallyCourseHandleProxy, HComponentVisProxy);

class FRallyCourseHandleVisualizer final : public FComponentVisualizer
{
public:
    virtual void DrawVisualization(const UActorComponent* Component, const FSceneView*, FPrimitiveDrawInterface* PDI) override
    {
        const URallyCourseHandleComponent* HandleComponent = Cast<URallyCourseHandleComponent>(Component);
        const ARallyCourseActor* Actor = HandleComponent ? Cast<ARallyCourseActor>(HandleComponent->GetOwner()) : nullptr;
        if (!Actor || !Actor->bShowEditorHandles || !Actor->CourseData) return;
        for (const FRallyCourseNode& Node : Actor->CourseData->Nodes)
        {
            const int32 NodeIndex = Actor->CourseData->Nodes.IndexOfByPredicate([&Node](const FRallyCourseNode& Candidate) { return Candidate.Id == Node.Id; });
            PDI->SetHitProxy(new HRallyCourseHandleProxy(HandleComponent, NodeIndex, FGuid()));
            PDI->DrawPoint(Node.Location, FLinearColor::Yellow, 14.0f, SDPG_Foreground);
            PDI->SetHitProxy(nullptr);
            PDI->DrawLine(Node.Location, Node.Location + Node.LeaveTangent, FLinearColor(1.0f, 0.5f, 0.0f, 1.0f), SDPG_Foreground, 2.0f);
        }
        for (const FRallyCoursePoint& Point : Actor->CourseData->Points)
        {
            FVector Location, Forward, Right;
            if (!Actor->GetEditorSegmentFrame(Point.SegmentId, Point.Alpha, Location, Forward, Right)) continue;
            PDI->SetHitProxy(new HRallyCourseHandleProxy(HandleComponent, INDEX_NONE, Point.Id));
            PDI->DrawPoint(Location, FLinearColor(0.0f, 1.0f, 1.0f, 1.0f), 10.0f, SDPG_Foreground);
            PDI->SetHitProxy(nullptr);
        }
        for (const FRallyCourseSegment& Segment : Actor->CourseData->Segments)
        {
            constexpr int32 SegmentPreviewSamples = 16;
            for (int32 SampleIndex = 0; SampleIndex < SegmentPreviewSamples; ++SampleIndex)
            {
                const float A0 = static_cast<float>(SampleIndex) / SegmentPreviewSamples;
                const float A1 = static_cast<float>(SampleIndex + 1) / SegmentPreviewSamples;
                FVector Location0, Forward0, Right0, Location1, Forward1, Right1;
                if (!Actor->GetEditorSegmentFrame(Segment.Id, A0, Location0, Forward0, Right0) ||
                    !Actor->GetEditorSegmentFrame(Segment.Id, A1, Location1, Forward1, Right1)) continue;
                PDI->SetHitProxy(new HRallyCourseHandleProxy(HandleComponent, INDEX_NONE, FGuid(), Segment.Id, (A0 + A1) * 0.5f));
                PDI->DrawLine(Location0, Location1, FLinearColor(0.15f, 0.55f, 1.0f, 1.0f), SDPG_Foreground, 3.0f);
                PDI->SetHitProxy(nullptr);
            }
        }
    }

    virtual bool VisProxyHandleClick(FEditorViewportClient*, HComponentVisProxy* VisProxy, const FViewportClick&) override
    {
        const HRallyCourseHandleProxy* Proxy = HitProxyCast<HRallyCourseHandleProxy>(VisProxy);
        const URallyCourseHandleComponent* Component = Proxy ? Cast<URallyCourseHandleComponent>(Proxy->Component.Get()) : nullptr;
        ARallyCourseActor* Actor = Component ? Cast<ARallyCourseActor>(Component->GetOwner()) : nullptr;
        if (!Actor || !Actor->CourseData) return false;
        Transaction.Reset();
        SelectedActor = Actor;
        SelectedNodeIndex = Proxy->NodeIndex;
        SelectedNodeId.Invalidate();
        if (SelectedNodeIndex != INDEX_NONE && Actor->CourseData->Nodes.IsValidIndex(SelectedNodeIndex))
        {
            SelectedNodeId = Actor->CourseData->Nodes[SelectedNodeIndex].Id;
        }
        SelectedPointId = Proxy->PointId;
        if (Proxy->SegmentId.IsValid())
        {
            Actor->SelectedSegmentId = Proxy->SegmentId;
            Actor->SegmentInsertAlpha = FMath::Clamp(Proxy->SegmentAlpha, 0.01f, 0.99f);
            Actor->MarkPackageDirty();
        }
        return true;
    }

    virtual bool GetWidgetLocation(const FEditorViewportClient*, FVector& OutLocation) const override
    {
        if (!SelectedActor.IsValid() || !SelectedActor->CourseData) return false;
        const int32 CurrentNodeIndex = SelectedNodeId.IsValid()
            ? SelectedActor->CourseData->Nodes.IndexOfByPredicate([this](const FRallyCourseNode& Node) { return Node.Id == SelectedNodeId; })
            : SelectedNodeIndex;
        if (CurrentNodeIndex != INDEX_NONE && SelectedActor->CourseData->Nodes.IsValidIndex(CurrentNodeIndex))
        {
            OutLocation = SelectedActor->CourseData->Nodes[CurrentNodeIndex].Location;
            return true;
        }
        const FRallyCoursePoint* Point = SelectedActor->CourseData->FindPoint(SelectedPointId);
        FVector Forward, Right;
        return Point && SelectedActor->GetEditorSegmentFrame(Point->SegmentId, Point->Alpha, OutLocation, Forward, Right);
    }

    virtual bool HandleInputDelta(FEditorViewportClient*, FViewport*, FVector& DeltaTranslate, FRotator&, FVector&) override
    {
        if (!SelectedActor.IsValid() || !SelectedActor->CourseData || DeltaTranslate.IsNearlyZero()) return false;
        if (!Transaction)
        {
            Transaction = MakeUnique<FScopedTransaction>(NSLOCTEXT("RallyCourse", "MoveCourseHandle", "Move Rally Course Node or Point"));
            SelectedActor->Modify();
            SelectedActor->CourseData->Modify();
        }
        const int32 CurrentNodeIndex = SelectedNodeId.IsValid()
            ? SelectedActor->CourseData->Nodes.IndexOfByPredicate([this](const FRallyCourseNode& Node) { return Node.Id == SelectedNodeId; })
            : SelectedNodeIndex;
        if (CurrentNodeIndex != INDEX_NONE && SelectedActor->CourseData->Nodes.IsValidIndex(CurrentNodeIndex))
        {
            FRallyCourseNode& Node = SelectedActor->CourseData->Nodes[CurrentNodeIndex];
            const FVector NewLocation = Node.Location + DeltaTranslate;
            if (!SelectedActor->MoveNode(Node.Id, NewLocation)) return false;
            SelectedNodeIndex = CurrentNodeIndex;
        }
        else
        {
            FRallyCoursePoint* Point = SelectedActor->CourseData->FindPoint(SelectedPointId);
            FRallyCourseSegment* Segment = Point ? SelectedActor->CourseData->FindSegment(Point->SegmentId) : nullptr;
            if (!Point || !Segment) return false;
            const float AlphaStep = 0.001f;
            const int32 SubstepCount = FMath::Clamp(FMath::CeilToInt(DeltaTranslate.Size() / 100.0f), 1, 16);
            const FVector SubstepDelta = DeltaTranslate / static_cast<float>(SubstepCount);
            for (int32 SubstepIndex = 0; SubstepIndex < SubstepCount; ++SubstepIndex)
            {
                FVector CurrentLocation, CurrentForward, CurrentRight;
                if (!SelectedActor->GetEditorSegmentFrame(Point->SegmentId, Point->Alpha, CurrentLocation, CurrentForward, CurrentRight)) return false;
                const float CurrentAlpha = FMath::Clamp(Point->Alpha, 0.0f, 1.0f);
                const float ProbeAlpha = CurrentAlpha < 0.5f
                    ? FMath::Min(CurrentAlpha + AlphaStep, 1.0f)
                    : FMath::Max(CurrentAlpha - AlphaStep, 0.0f);
                FVector ProbeLocation, ProbeForward, ProbeRight;
                if (FMath::IsNearlyEqual(ProbeAlpha, CurrentAlpha) || !SelectedActor->GetEditorSegmentFrame(Point->SegmentId, ProbeAlpha, ProbeLocation, ProbeForward, ProbeRight)) return false;
                const FVector CurveDerivative = (ProbeLocation - CurrentLocation) / (ProbeAlpha - CurrentAlpha);
                const float DerivativeLengthSquared = CurveDerivative.SizeSquared();
                if (DerivativeLengthSquared <= KINDA_SMALL_NUMBER) return false;
                Point->Alpha = FMath::Clamp(Point->Alpha + FVector::DotProduct(SubstepDelta, CurveDerivative) / DerivativeLengthSquared, 0.0f, 1.0f);
            }
        }
        SelectedActor->CourseData->MarkPackageDirty();
        SelectedActor->MarkPackageDirty();
        SelectedActor->RebuildCourse();
        if (GEditor) GEditor->RedrawLevelEditingViewports();
        return true;
    }

    virtual void EndEditing() override
    {
        Transaction.Reset();
        SelectedActor.Reset();
        SelectedNodeIndex = INDEX_NONE;
        SelectedNodeId.Invalidate();
        SelectedPointId.Invalidate();
    }

private:
    TWeakObjectPtr<ARallyCourseActor> SelectedActor;
    int32 SelectedNodeIndex = INDEX_NONE;
    FGuid SelectedNodeId;
    FGuid SelectedPointId;
    TUniquePtr<FScopedTransaction> Transaction;
};

static TSharedPtr<FRallyCourseHandleVisualizer> GRallyCourseHandleVisualizer;

void RegisterRallyCourseHandleVisualizer()
{
#if WITH_EDITOR
    if (GUnrealEd && !GRallyCourseHandleVisualizer.IsValid())
    {
        GRallyCourseHandleVisualizer = MakeShared<FRallyCourseHandleVisualizer>();
        GUnrealEd->RegisterComponentVisualizer(URallyCourseHandleComponent::StaticClass()->GetFName(), GRallyCourseHandleVisualizer);
        GRallyCourseHandleVisualizer->OnRegister();
    }
#endif
}

void UnregisterRallyCourseHandleVisualizer()
{
#if WITH_EDITOR
    if (GUnrealEd && GRallyCourseHandleVisualizer.IsValid())
    {
        GUnrealEd->UnregisterComponentVisualizer(URallyCourseHandleComponent::StaticClass()->GetFName());
        GRallyCourseHandleVisualizer.Reset();
    }
#endif
}
