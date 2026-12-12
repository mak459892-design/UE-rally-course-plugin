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
    HRallyCourseHandleProxy(const UActorComponent* InComponent, int32 InNodeIndex, const FGuid& InPointId)
        : HComponentVisProxy(InComponent, HPP_Wireframe), NodeIndex(InNodeIndex), PointId(InPointId) {}
    int32 NodeIndex = INDEX_NONE;
    FGuid PointId;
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
            PDI->DrawLine(Node.Location, Node.Location + Node.LeaveTangent, FLinearColor::Orange, SDPG_Foreground, 2.0f);
        }
        for (const FRallyCoursePoint& Point : Actor->CourseData->Points)
        {
            const FRallyCourseSegment* Segment = Actor->CourseData->Segments.FindByPredicate([&Point](const FRallyCourseSegment& Candidate) { return Candidate.Id == Point.SegmentId; });
            const FRallyCourseNode* Start = Segment ? Actor->CourseData->FindNode(Segment->StartNodeId) : nullptr;
            const FRallyCourseNode* End = Segment ? Actor->CourseData->FindNode(Segment->EndNodeId) : nullptr;
            if (!Start || !End) continue;
            const FVector Location = FMath::Lerp(Start->Location, End->Location, FMath::Clamp(Point.Alpha, 0.0f, 1.0f));
            PDI->SetHitProxy(new HRallyCourseHandleProxy(HandleComponent, INDEX_NONE, Point.Id));
            PDI->DrawPoint(Location, FLinearColor::Cyan, 10.0f, SDPG_Foreground);
            PDI->SetHitProxy(nullptr);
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
        SelectedPointId = Proxy->PointId;
        Transaction = MakeUnique<FScopedTransaction>(NSLOCTEXT("RallyCourse", "MoveCourseHandle", "Move Rally Course Node or Point"));
        Actor->Modify();
        Actor->CourseData->Modify();
        return true;
    }

    virtual bool GetWidgetLocation(const FEditorViewportClient*, FVector& OutLocation) const override
    {
        if (!SelectedActor.IsValid() || !SelectedActor->CourseData) return false;
        if (SelectedNodeIndex != INDEX_NONE && SelectedActor->CourseData->Nodes.IsValidIndex(SelectedNodeIndex))
        {
            OutLocation = SelectedActor->CourseData->Nodes[SelectedNodeIndex].Location;
            return true;
        }
        const FRallyCoursePoint* Point = SelectedActor->CourseData->FindPoint(SelectedPointId);
        const FRallyCourseSegment* Segment = Point ? SelectedActor->CourseData->FindSegment(Point->SegmentId) : nullptr;
        const FRallyCourseNode* Start = Segment ? SelectedActor->CourseData->FindNode(Segment->StartNodeId) : nullptr;
        const FRallyCourseNode* End = Segment ? SelectedActor->CourseData->FindNode(Segment->EndNodeId) : nullptr;
        if (!Point || !Start || !End) return false;
        OutLocation = FMath::Lerp(Start->Location, End->Location, FMath::Clamp(Point->Alpha, 0.0f, 1.0f));
        return true;
    }

    virtual bool HandleInputDelta(FEditorViewportClient*, FViewport*, FVector& DeltaTranslate, FRotator&, FVector&) override
    {
        if (!SelectedActor.IsValid() || !SelectedActor->CourseData || DeltaTranslate.IsNearlyZero()) return false;
        if (SelectedNodeIndex != INDEX_NONE && SelectedActor->CourseData->Nodes.IsValidIndex(SelectedNodeIndex))
        {
            SelectedActor->CourseData->Nodes[SelectedNodeIndex].Location += DeltaTranslate;
        }
        else
        {
            FRallyCoursePoint* Point = SelectedActor->CourseData->FindPoint(SelectedPointId);
            FRallyCourseSegment* Segment = Point ? SelectedActor->CourseData->FindSegment(Point->SegmentId) : nullptr;
            const FRallyCourseNode* Start = Segment ? SelectedActor->CourseData->FindNode(Segment->StartNodeId) : nullptr;
            const FRallyCourseNode* End = Segment ? SelectedActor->CourseData->FindNode(Segment->EndNodeId) : nullptr;
            if (!Point || !Start || !End) return false;
            const FVector SegmentVector = End->Location - Start->Location;
            const float SegmentLengthSquared = SegmentVector.SizeSquared();
            if (SegmentLengthSquared <= KINDA_SMALL_NUMBER) return false;
            Point->Alpha = FMath::Clamp(Point->Alpha + FVector::DotProduct(DeltaTranslate, SegmentVector) / SegmentLengthSquared, 0.0f, 1.0f);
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
        SelectedPointId.Invalidate();
    }

private:
    TWeakObjectPtr<ARallyCourseActor> SelectedActor;
    int32 SelectedNodeIndex = INDEX_NONE;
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
        GRallyCourseHandleVisualizer->OnUnregister();
        GRallyCourseHandleVisualizer.Reset();
    }
#endif
}
