#include "RallyCourseEditorEditor.h"
#include "LevelEditor.h"
#include "Engine/Selection.h"
#include "ToolMenus.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "RallyCourseActor.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"

void RegisterRallyCourseHandleVisualizer();
void UnregisterRallyCourseHandleVisualizer();

static const FName RallyCourseEditorTabName(TEXT("RallyCourseEditorTab"));

static FReply RebuildSelectedCourse()
{
    if (!GEditor) return FReply::Handled();
    USelection* SelectedActors = GEditor->GetSelectedActors();
    for (FSelectionIterator It(*SelectedActors); It; ++It)
    {
        if (ARallyCourseActor* Course = Cast<ARallyCourseActor>(*It))
        {
            Course->Modify();
            Course->RebuildCourse();
            return FReply::Handled();
        }
    }
    return FReply::Handled();
}

static FReply RebuildSelectedCourseFromCenterlineSpline()
{
    if (!GEditor) return FReply::Handled();
    USelection* SelectedActors = GEditor->GetSelectedActors();
    for (FSelectionIterator It(*SelectedActors); It; ++It)
    {
        if (ARallyCourseActor* Course = Cast<ARallyCourseActor>(*It))
        {
            Course->Modify();
            Course->RebuildCourseFromCenterlineSpline();
            return FReply::Handled();
        }
    }
    return FReply::Handled();
}

static TSharedRef<SDockTab> SpawnRallyCourseTab(const FSpawnTabArgs&)
{
    return SNew(SDockTab)
        .TabRole(ETabRole::NomadTab)
        [
            SNew(SBorder)
            .Padding(16.0f)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                [ SNew(STextBlock).Text(FText::FromString(TEXT("ラリーコースエディタ（UE 5.9）")))]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
                [ SNew(STextBlock).Text(FText::FromString(TEXT("Node: 道路中心線と高低差を決定 / Point: Segment上の設定のみを編集")))]
                + SVerticalBox::Slot().AutoHeight()
                [ SNew(SButton)
                    .Text(FText::FromString(TEXT("選択中のコースを再生成")))
                    .OnClicked(FOnClicked::CreateStatic(&RebuildSelectedCourse)) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
                [ SNew(SButton)
                    .Text(FText::FromString(TEXT("CenterlineSplineからコースを生成")))
                    .OnClicked(FOnClicked::CreateStatic(&RebuildSelectedCourseFromCenterlineSpline)) ]
            ]
        ];
}

void FRallyCourseEditorEditorModule::StartupModule()
{
    RegisterRallyCourseHandleVisualizer();
    FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
        RallyCourseEditorTabName,
        FOnSpawnTab::CreateStatic(&SpawnRallyCourseTab))
        .SetDisplayName(FText::FromString(TEXT("ラリーコースエディタ")))
        .SetMenuType(ETabSpawnerMenuType::Hidden);
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FRallyCourseEditorEditorModule::RegisterMenus));
}

void FRallyCourseEditorEditorModule::ShutdownModule()
{
    UnregisterRallyCourseHandleVisualizer();
    UnregisterMenus();
    FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(RallyCourseEditorTabName);
}

void FRallyCourseEditorEditorModule::RegisterMenus()
{
    UToolMenus* ToolMenus = UToolMenus::Get();
    if (!ToolMenus) return;
    UToolMenu* Menu = ToolMenus->ExtendMenu("LevelEditor.MainMenu.Window");
    FToolMenuSection& Section = Menu->AddSection("RallyCourse", FText::FromString(TEXT("ラリーコース")));
    Section.AddMenuEntry(
        "OpenRallyCourseEditor",
        FText::FromString(TEXT("ラリーコースエディタ")),
        FText::FromString(TEXT("ラリーコース編集パネルを開きます")),
        FSlateIcon(),
        FUIAction(FExecuteAction::CreateLambda([]()
        {
            FGlobalTabmanager::Get()->TryInvokeTab(RallyCourseEditorTabName);
        })));
}

void FRallyCourseEditorEditorModule::UnregisterMenus()
{
    if (UToolMenus* ToolMenus = UToolMenus::Get()) ToolMenus->UnregisterOwner(this);
}

IMPLEMENT_MODULE(FRallyCourseEditorEditorModule, RallyCourseEditorEditor)
