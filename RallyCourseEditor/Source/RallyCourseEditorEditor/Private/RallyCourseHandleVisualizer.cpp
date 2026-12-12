#include "ComponentVisualizer.h"
#include "Editor/UnrealEdEngine.h"
#include "UnrealEdGlobals.h"
#include "PrimitiveDrawInterface.h"
#include "SceneView.h"
#include "RallyCourseActor.h"
#include "RallyCourseHandleComponent.h"

class FRallyCourseHandleVisualizer final : public FComponentVisualizer
{
public:
    virtual void DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI) override
    {
        const URallyCourseHandleComponent* HandleComponent = Cast<URallyCourseHandleComponent>(Component);
        const ARallyCourseActor* Actor = HandleComponent ? Cast<ARallyCourseActor>(HandleComponent->GetOwner()) : nullptr;
        if (!Actor || !Actor->bShowEditorHandles || !Actor->CourseData) return;

        for (const FRallyCourseNode& Node : Actor->CourseData->Nodes)
        {
            PDI->DrawPoint(Node.Location, FLinearColor::Yellow, 14.0f, SDPG_Foreground);
            PDI->DrawLine(Node.Location, Node.Location + Node.LeaveTangent, FLinearColor::Orange, SDPG_Foreground, 2.0f);
        }
        for (const FRallyCoursePoint& Point : Actor->CourseData->Points)
        {
            const FRallyCourseSegment* Segment = Actor->CourseData->Segments.FindByPredicate([&Point](const FRallyCourseSegment& Candidate)
            {
                return Candidate.Id == Point.SegmentId;
            });
            if (!Segment) continue;
            const FRallyCourseNode* StartNode = Actor->CourseData->FindNode(Segment->StartNodeId);
            const FRallyCourseNode* EndNode = Actor->CourseData->FindNode(Segment->EndNodeId);
            if (!StartNode || !EndNode) continue;
            const FVector Location = FMath::Lerp(StartNode->Location, EndNode->Location, FMath::Clamp(Point.Alpha, 0.0f, 1.0f));
            PDI->DrawPoint(Location, FLinearColor::Cyan, 10.0f, SDPG_Foreground);
        }
    }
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
