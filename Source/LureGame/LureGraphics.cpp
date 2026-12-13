#include "LureWorld.h"
#include "LureSave.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void ALurePawn::UpdateGraphics(float Dt){
 // A player can cycle through presets with a few fast taps. Only rebuild
 // render resources for the last selection, also when play resumes early.
 if(GraphicsDelay<=0 || !SaveData)return;
 GraphicsDelay=bMenuOpen?FMath::Max(0.f,GraphicsDelay-Dt):0.f;
 if(GraphicsDelay==0 && (AppliedQuality!=SaveData->Quality || bAppliedPacing!=SaveData->bFramePacing))ApplyGraphics();
}

void ALurePawn::ApplyGraphics(){
 auto* Settings=UGameUserSettings::GetGameUserSettings();
 if(!Settings || !SaveData)return;
 int32 Choice=SaveData->Quality;
 if(FParse::Param(FCommandLine::Get(),TEXT("LureTrailCapture")))
  FParse::Value(FCommandLine::Get(),TEXT("LureQuality="),Choice);
 const int32 Quality=FMath::Clamp(Choice,0,2);
 const bool Adaptive=SaveData->bFramePacing && !FParse::Param(FCommandLine::Get(),TEXT("LureFixedResolution"));
 AppliedQuality=Quality;bAppliedPacing=SaveData->bFramePacing;
 Settings->SetOverallScalabilityLevel(Quality);
 Settings->SetFrameRateLimit(60.f);
 Settings->SetDynamicResolutionEnabled(Adaptive);
 // Only the 3D render scales. The Canvas, game window and photos keep
 // their output size. Keep each preset's usual upper bound even at idle.
 const float Min[]={50.f,55.f,62.f},Max[]={50.f,71.f,87.f};
 auto Set=[](const TCHAR* Name,float Value){
  if(auto* Var=IConsoleManager::Get().FindConsoleVariable(Name))Var->Set(Value,ECVF_SetByGameSetting);
 };
 Set(TEXT("r.DynamicRes.MinScreenPercentage"),Min[Quality]);
 Set(TEXT("r.DynamicRes.MaxScreenPercentage"),Max[Quality]);
 Settings->ApplyNonResolutionSettings();
 UE_LOG(LogTemp,Display,TEXT("LURE_GRAPHICS profile=%d adaptive=%d target=60 range=%.0f..%.0f"),
  Quality,Adaptive,Adaptive?Min[Quality]:Max[Quality],Max[Quality]);
}
