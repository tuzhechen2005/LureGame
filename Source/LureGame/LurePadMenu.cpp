#include "LureWorld.h"
#include "LureSave.h"
#include "InputCoreTypes.h"

namespace PadNavigation {
// Focus is owned by the pawn, so a press is independent of the HUD frame.
// The same action names select the drawn buttons and activate menu entries.
constexpr const TCHAR* Home[]={
 TEXT("play"),TEXT("tour-info"),TEXT("map"),TEXT("workshop"),TEXT("notes"),
 TEXT("collection"),TEXT("journal"),TEXT("settings"),TEXT("help"),TEXT("quit"),
 TEXT("spot0"),TEXT("spot1"),TEXT("spot2")
};
constexpr int32 HomeEntry[]={0,7,6,8,5,1,3,2,4};
struct FSetting {
 const TCHAR* Action;
 int32 Up,Down,Left,Right;
};
constexpr FSetting Settings[]={
 {TEXT("weather"),       12, 1, 0, 4},
 {TEXT("time"),           0, 2, 1, 5},
 {TEXT("fishing-assist"), 1, 3, 2, 6},
 {TEXT("perspective"),    2,13, 3, 9},
 {TEXT("quality"),       11, 5, 0, 4},
 {TEXT("pacing"),         4, 6, 1, 5},
 {TEXT("fullscreen"),     5, 7, 2, 6},
 {TEXT("sens-"),          6, 9, 2, 8},
 {TEXT("sens+"),          6,10, 7, 8},
 {TEXT("volume-"),        7,11, 3,10},
 {TEXT("volume+"),        8,11, 9,10},
 {TEXT("cycle"),          9, 4,13,11},
 {TEXT("back"),          13, 0,12,11},
 {TEXT("vibration"),      3,12,13,11}
};
constexpr const TCHAR* Tour[]={TEXT("back"),TEXT("play"),TEXT("tour")};
constexpr const TCHAR* Map[]={TEXT("trail3"),TEXT("trail4"),TEXT("settings"),TEXT("back")};

bool CanTravel(const ALurePawn& P){return !P.OnTour() && P.Phase==EFishingPhase::Ready;}
bool CanSelectTour(const ALurePawn& P,int32 I){
 return I==0 || (I==1 && P.OnTour()) || (I==2 && P.Phase==EFishingPhase::Ready);
}
bool Available(const ULureSave& Save,int32 I){
 return I>=0 && I<6 && !(Save.CompletedNotes&(1<<I));
}
int32 FirstNote(const ULureSave& Save){
 if(Available(Save,Save.PinnedNote))return Save.PinnedNote;
 for(int32 I=0;I<6;++I)if(Available(Save,I))return I;
 return 6; // Fully completed. A now activates the visible return button.
}
int32 MoveNote(const ULureSave& Save,int32 I,int32 DX,int32 DY){
 if(!Available(Save,I))return FirstNote(Save);
 if(DX){
  for(int32 N=1;N<6;++N){
   const int32 Next=(I+DX*N+6)%6;
   if(Available(Save,Next))return Next;
  }
 }else{
  for(int32 N=1;N<=2;++N){
   const int32 Next=(I+DY*N*2+6)%6;
   if(Available(Save,Next))return Next;
   if(Available(Save,Next^1))return Next^1;
  }
 }
 return Available(Save,I^1)?I^1:I;
}
}

void ALurePawn::SyncPadMenu(){
 using namespace PadNavigation;
 if(!bMenuOpen || !SaveData){PadPage=-1;PadFocus=0;return;}
 if(MenuPage<0 || MenuPage>=int32(UE_ARRAY_COUNT(HomeEntry)))MenuPage=0;
 const int32 Previous=PadPage;
 const bool Entering=MenuPage!=Previous;
 PadPage=MenuPage;
 if(Entering)PadFocus=0;
 switch(MenuPage){
 case 0:
  if(Entering && Previous>0 && Previous<int32(UE_ARRAY_COUNT(HomeEntry)))PadFocus=HomeEntry[Previous];
  if(PadFocus<0 || PadFocus>=(Phase==EFishingPhase::Ready?13:10))PadFocus=0;
  break;
 case 1:
  if(PadFocus<0 || PadFocus>=int32(UE_ARRAY_COUNT(Settings)))PadFocus=0;
  break;
 case 2:
  PadFocus=FMath::Clamp(PadFocus,0,FMath::Max(0,(SaveData->Journal.Num()-1)/8));
  break;
 case 3:case 4:
  if(Entering || PadFocus<0 || PadFocus>1)PadFocus=1;
  break;
 case 5:
  if(Entering || !CanSelectTour(*this,PadFocus))PadFocus=OnTour()?1:Phase==EFishingPhase::Ready?2:0;
  break;
 case 6:PadFocus=Workshop.Row;break;
 case 7:
  if(Entering || PadFocus<0 || PadFocus>3 || (!CanTravel(*this) && PadFocus<2))
   PadFocus=CanTravel(*this)?(Tracking==4?1:0):3;
  break;
 case 8:
  if(Entering || !Available(*SaveData,PadFocus))PadFocus=FirstNote(*SaveData);
  break;
 }
}

const TCHAR* ALurePawn::PadMenuAction() const {
 using namespace PadNavigation;
 if(!bMenuOpen || PadPage!=MenuPage || PadFocus<0)return TEXT("");
 switch(MenuPage){
 case 0:return PadFocus<int32(UE_ARRAY_COUNT(Home))?Home[PadFocus]:TEXT("");
 case 1:return PadFocus<int32(UE_ARRAY_COUNT(Settings))?Settings[PadFocus].Action:TEXT("");
 case 2:return TEXT("back");
 case 3:return PadFocus?TEXT("settings"):TEXT("back");
 case 4:return PadFocus?TEXT("journal"):TEXT("back");
 case 5:return PadFocus<3?Tour[PadFocus]:TEXT("");
 case 6:return TEXT("apply");
 case 7:return PadFocus<4?Map[PadFocus]:TEXT("");
 case 8:return PadFocus<6?TEXT("pin"):TEXT("back");
 default:return TEXT("");
 }
}

void ALurePawn::PadMenu(const FKey& Key){
 using namespace PadNavigation;
 if(!bMenuOpen || !SaveData)return;
 const bool Back=Key==EKeys::Gamepad_FaceButton_Right;
 const bool Accept=Key==EKeys::Gamepad_FaceButton_Bottom;
 const bool Upgrade=Key==EKeys::Gamepad_FaceButton_Left;
 const int32 DX=(Key==EKeys::Gamepad_DPad_Left || Key==EKeys::Gamepad_LeftStick_Left)?-1:
  (Key==EKeys::Gamepad_DPad_Right || Key==EKeys::Gamepad_LeftStick_Right)?1:0;
 const int32 DY=(Key==EKeys::Gamepad_DPad_Up || Key==EKeys::Gamepad_LeftStick_Up)?-1:
  (Key==EKeys::Gamepad_DPad_Down || Key==EKeys::Gamepad_LeftStick_Down)?1:0;
 if(!Back && !Accept && !Upgrade && !DX && !DY)return;
 PadActive(true);
 SyncPadMenu();
 if(Back || (Accept && FCString::Strcmp(PadMenuAction(),TEXT("back"))==0)){
  if(MenuPage==7 && bMapFromPlay)ToggleMap();
  else if(MenuPage==6 && Workshop.bFromGame)OpenWorkshop();
  else if(MenuPage!=0)MenuAction(TEXT("back"));
  else if(bStarted)MenuAction(TEXT("play"));
 }else if(MenuPage==6){
  WorkshopAction(Upgrade?FWorkshopMenu::Upgrade:Accept?FWorkshopMenu::Apply:
   DY<0?FWorkshopMenu::Up:DY>0?FWorkshopMenu::Down:DX<0?FWorkshopMenu::Left:FWorkshopMenu::Right);
 }else if(Accept){
  const FString Action(PadMenuAction());
  if(Action==TEXT("tour-info"))MenuPage=5;
  else if(Action==TEXT("tour"))ToggleTour();
  else if(Action==TEXT("perspective"))TogglePerspective();
  else if(Action==TEXT("pin"))ToggleNotePin(PadFocus);
  else if(!Action.IsEmpty())MenuAction(Action);
 }else if(DX || DY){
  const int32 Step=DX?DX:DY;
  switch(MenuPage){
  case 0:
   if(PadFocus<10){
    if(DX>0 && Phase==EFishingPhase::Ready)PadFocus=10+(Spot<3?Spot:0);
    else if(DY)PadFocus=FMath::Clamp(PadFocus+DY,0,9);
   }else if(DX && (PadFocus+DX<10 || PadFocus+DX>12))PadFocus=0;
   else PadFocus=10+(PadFocus-10+Step+3)%3;
   break;
  case 1:{
   const FSetting& Item=Settings[PadFocus];
   PadFocus=DY<0?Item.Up:DY>0?Item.Down:DX<0?Item.Left:Item.Right;
   break;
  }
  case 2:PadFocus+=Step;break;
  case 3:case 4:PadFocus=1-PadFocus;break;
  case 5:
   do {PadFocus=(PadFocus+Step+3)%3;} while(!CanSelectTour(*this,PadFocus));
   break;
  case 7:{
   const int32 Count=CanTravel(*this)?4:2;
   const int32 First=4-Count;
   if(DX)PadFocus=PadFocus==3?2:PadFocus==2?3:1-PadFocus;
   else PadFocus=First+(PadFocus-First+DY+Count)%Count;
   break;
  }
  case 8:PadFocus=MoveNote(*SaveData,PadFocus,DX,DY);break;
  }
 }
 SyncPadMenu();
}
