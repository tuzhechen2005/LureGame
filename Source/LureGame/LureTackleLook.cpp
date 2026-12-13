#include "LureWorld.h"
#include "LureSave.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace TackleLook {
struct FPaint {
 FLinearColor Body,Trim;
};
// Black is the atlas shader's sentinel for unmodified parts. Colours are
// linear, shared by the close-up reel and the distant shore angler.
const FPaint Rods[]={
 {FLinearColor::Black,FLinearColor::Black},
 {{.018f,.19f,.51f},{.19f,.78f,.94f}},
 {{.29f,.038f,.014f},{.97f,.46f,.071f}}
};
const FPaint Reels[]={
 {FLinearColor::Black,FLinearColor::Black},
 {{.84f,.056f,.021f},{1.f,.61f,.22f}},
 {{.012f,.46f,.32f},{.65f,.86f,.91f}}
};
const FLinearColor Lines[]={FLinearColor::Black,{.81f,.95f,.055f},{.27f,.39f,.72f}};
}

void ALurePawn::ApplyTackleLook(){
 if(!SaveData)return;
 using namespace TackleLook;
 const int32 R=FMath::Clamp(SaveData->EquippedRod,0,2);
 const int32 S=FMath::Clamp(SaveData->EquippedReel,0,2);
 const int32 L=FMath::Clamp(SaveData->EquippedLine,0,2);
 const FPaint& Pole=Rods[R];
 const FPaint& Reel=Reels[S];
 // These sections already have BasicShape MIDs created during BeginPlay.
 // Reuse them so the simulated bend and every line segment stay intact.
 for(int32 I=0;I<Blank.Num();++I){
  if(auto* M=Cast<UMaterialInstanceDynamic>(Blank[I]->GetMaterial(0))){
   const bool Band=R==1?(I==1 || I==5):(I==2 || I==3);
   M->SetVectorParameterValue(TEXT("Color"),R?(Band?Pole.Trim:Pole.Body):FLinearColor(.015f,.021f,.024f));
  }
 }
 for(auto* Section:Line)if(auto* M=Cast<UMaterialInstanceDynamic>(Section->GetMaterial(0)))
  M->SetVectorParameterValue(TEXT("Color"),L?Lines[L]:FLinearColor(.4f,.48f,.42f));

 // Load on a confirmed change or session restore only. A null override
 // returns the exact imported material, including the original cork grain.
 UMaterialInterface* Close=(R || S || L)?LoadObject<UMaterialInterface>(nullptr,
   TEXT("/Game/Fishing/JourneyAngler/M_TackleFinish.M_TackleFinish")):nullptr;
 auto Slot=[&](FName Name,bool Enabled,FLinearColor Colour,float Roughness,float Metal,float Wrap=0.f){
  if(!bUseAuthoredRig)return;
  const int32 Index=AuthoredRig->GetMaterialIndex(Name);
  if(Index==INDEX_NONE)return;
  auto* M=Enabled && Close?UMaterialInstanceDynamic::Create(Close,AuthoredRig):nullptr;
  if(M){
   M->SetVectorParameterValue(TEXT("Dye"),Colour);
   M->SetVectorParameterValue(TEXT("Edge"),Pole.Trim);
   M->SetScalarParameterValue(TEXT("Wrap"),Wrap);
   M->SetScalarParameterValue(TEXT("Matte"),Roughness);
   M->SetScalarParameterValue(TEXT("Metal"),Metal);
  }
  AuthoredRig->SetMaterial(Index,M);
 };
 Slot(TEXT("JT_Cork"),R!=0,Pole.Body,.62f,.04f,float(R));
 Slot(TEXT("JT_Titanium"),S!=0,Reel.Body,.25f,.67f);
 Slot(TEXT("JT_Brass"),S!=0,Reel.Trim,.24f,.70f);
 Slot(TEXT("JT_Braid"),L!=0,Lines[L],.42f,.12f);

 // The angler has one clothing atlas. Only the three tackle meshes need
 // overrides, never the hands, spindle pivots, or the character's clothes.
 UMaterialInstanceDynamic* Shore=nullptr;
 UMaterialInstanceDynamic* Shaft=nullptr;
 if(R || S || L){
  if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/JourneyAngler/M_AnglerFinish.M_AnglerFinish"))){
   Shore=UMaterialInstanceDynamic::Create(Base,this);
   Shore->SetVectorParameterValue(TEXT("PoleDye"),Pole.Body);
   Shore->SetVectorParameterValue(TEXT("ReelDye"),Reel.Body);
   Shore->SetVectorParameterValue(TEXT("ReelEdge"),Reel.Trim);
   Shore->SetVectorParameterValue(TEXT("Braid"),Lines[L]);
   if(R){
    Shaft=UMaterialInstanceDynamic::Create(Base,this);
    Shaft->SetVectorParameterValue(TEXT("PoleDye"),Pole.Body);
    Shaft->SetVectorParameterValue(TEXT("PoleEdge"),Pole.Trim);
    Shaft->SetScalarParameterValue(TEXT("Shaft"),1.f);
   }
  }
 }
 for(auto* Part:AnglerParts){
  if(!Part || !Part->GetStaticMesh())continue;
  const FName Name=Part->GetStaticMesh()->GetFName();
  if(Name==TEXT("SM_AnglerHandle"))Part->SetMaterial(0,Shore);
  else if(Name==TEXT("SM_AnglerShaft"))Part->SetMaterial(0,Shaft);
  else if(Name==TEXT("SM_AnglerCrank"))Part->SetMaterial(0,S?Shore:nullptr);
 }
}

int32 ALurePawn::RunTackleLookTest(){
 int32 Errors=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_TACKLE_LOOK %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
  Errors+=!Pass;
 };
 auto Part=[&](FName Name)->UStaticMeshComponent*{
  for(auto* Piece:AnglerParts)
   if(Piece && Piece->GetStaticMesh() && Piece->GetStaticMesh()->GetFName()==Name)return Piece;
  return nullptr;
 };
 auto* Handle=Part(TEXT("SM_AnglerHandle"));
 auto* Spindle=Part(TEXT("SM_AnglerCrank"));
 auto* Shaft=Part(TEXT("SM_AnglerShaft"));
 auto* KnobHand=Part(TEXT("SM_AnglerReelHand"));
 auto* RodHand=Part(TEXT("SM_AnglerGrip"));
 const int32 GripIndex=AuthoredRig->GetMaterialIndex(TEXT("JT_Cork"));
 const int32 ReelIndex=AuthoredRig->GetMaterialIndex(TEXT("JT_Titanium"));
 const int32 LineIndex=AuthoredRig->GetMaterialIndex(TEXT("JT_Braid"));
 Check(bUseAuthoredRig && SaveData && Handle && Spindle && Shaft && KnobHand && RodHand &&
       GripIndex!=INDEX_NONE && ReelIndex!=INDEX_NONE && LineIndex!=INDEX_NONE && !Blank.IsEmpty() && !Line.IsEmpty(),
       TEXT("both views expose identifiable rod, reel and line surfaces"));
 if(Errors)return Errors;
 const int32 Original[]={SaveData->EquippedRod,SaveData->EquippedReel,SaveData->EquippedLine};
 const auto Inventory=SaveData->TackleLevels;
 const int32 Points=SaveData->WorkshopPoints;
 const FWorkshopMenu PreviousMenu=Workshop;
 SaveData->EquippedRod=SaveData->EquippedReel=SaveData->EquippedLine=0;
 ApplyTackleLook();
 auto* Cork=AuthoredRig->GetMaterial(GripIndex);
 auto* Alloy=AuthoredRig->GetMaterial(ReelIndex);
 auto* Braid=AuthoredRig->GetMaterial(LineIndex);
 auto* Atlas=Handle->GetMaterial(0);
 auto OriginalLook=[&](){
  return Cork && Alloy && Braid && Atlas && AuthoredRig->GetMaterial(GripIndex)==Cork &&
    AuthoredRig->GetMaterial(ReelIndex)==Alloy && AuthoredRig->GetMaterial(LineIndex)==Braid &&
    Handle->GetMaterial(0)==Atlas && Spindle->GetMaterial(0)==Atlas && Shaft->GetMaterial(0)==Atlas;
 };
 auto Matches=[](UMaterialInterface* Material,FName Parameter,FLinearColor Value){
  auto* Instance=Cast<UMaterialInstanceDynamic>(Material);
  return Instance && Instance->K2_GetVectorParameterValue(Parameter).Equals(Value,.002f);
 };
 for(int32 Model=1;Model<=2;++Model){
  OpenWorkshop();
  for(int32 Row=0;Row<3;++Row){
   if(Row)WorkshopAction(FWorkshopMenu::Down);
   WorkshopAction(FWorkshopMenu::Right);
   if(Model==2)WorkshopAction(FWorkshopMenu::Upgrade);
  }
  if(Model==1)Check(OriginalLook(),TEXT("browsing finishes keeps both live rigs unchanged"));
  WorkshopAction(FWorkshopMenu::Apply);OpenWorkshop();
  const auto Pole=TackleLook::Rods[Model].Body;
  const auto Reel=TackleLook::Reels[Model].Body;
  const auto Wire=TackleLook::Lines[Model];
  Check(Matches(AuthoredRig->GetMaterial(GripIndex),TEXT("Dye"),Pole) &&
    Matches(AuthoredRig->GetMaterial(ReelIndex),TEXT("Dye"),Reel) &&
    Matches(AuthoredRig->GetMaterial(LineIndex),TEXT("Dye"),Wire) &&
    Matches(Blank[0]->GetMaterial(0),TEXT("Color"),Pole) && Matches(Line[0]->GetMaterial(0),TEXT("Color"),Wire),
    TEXT("applied finish reaches grip, blank, reel, spool and outgoing line"));
  Check(Matches(Handle->GetMaterial(0),TEXT("PoleDye"),Pole) && Matches(Spindle->GetMaterial(0),TEXT("ReelDye"),Reel) &&
    Matches(Handle->GetMaterial(0),TEXT("Braid"),Wire) && Matches(Shaft->GetMaterial(0),TEXT("PoleDye"),Pole) &&
    KnobHand->GetMaterial(0)==Atlas && RodHand->GetMaterial(0)==Atlas,
    TEXT("shore tackle matches the close-up finish and keeps glove materials"));
 }
 {
  TGuardValue<EFishingPhase> Loaded(Phase,EFishingPhase::Fighting);
  TGuardValue<float> Pressure(Tension,.86f),Angle(CrankAngle,0.f);
  TGuardValue<bool> Winding(Reeling,true);
  bool Contacts=true;
  for(int32 Frame=0;Frame<=24;++Frame){
   CrankAngle=15.f*Frame;
   UpdateRig(0);UpdateAngler(0,true);
   const FVector Knob=Spindle->GetComponentTransform().TransformPosition(FVector(5.42,-9.5,0));
   Contacts&=Handle->GetComponentLocation().Equals(RodHand->GetComponentLocation(),.02) &&
     Knob.Equals(KnobHand->GetComponentLocation(),.02) &&
     FVector::Distance(AuthoredRig->GetSocketLocation(TEXT("hand_r")),AuthoredRig->GetSocketLocation(TEXT("FP_Rod")))<30;
  }
  Check(Contacts,TEXT("loaded reel cycle preserves the hand and rod contacts across both views"));
 }
 SaveData->EquippedRod=SaveData->EquippedReel=SaveData->EquippedLine=0;
 ApplyTackleLook();
 Check(OriginalLook(),TEXT("switching back removes the material overrides in both cameras"));
 SaveData->EquippedRod=Original[0];SaveData->EquippedReel=Original[1];SaveData->EquippedLine=Original[2];
 SaveData->TackleLevels=Inventory;SaveData->WorkshopPoints=Points;Workshop=PreviousMenu;
 ApplyTackleLook();UpdateAngler(0,UsingThirdPerson());
 if(!UsingThirdPerson())UpdateRig(0);
 return Errors;
}
