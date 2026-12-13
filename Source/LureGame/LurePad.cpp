#include "LurePad.h"
#include "LureWorld.h"
#include "LureSave.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Misc/CoreDelegates.h"
#include "Framework/Application/SlateApplication.h"

FVector2D FLurePad::Stick(float X,float Y,float Zone){
 const FVector2D V(X,Y);
 const double Length=V.Size();
 if(Length<=Zone || !FMath::IsFinite(Length))return FVector2D::ZeroVector;
 return V*(FMath::Min(1.,(Length-Zone)/(1.-Zone))/Length);
}

namespace PadKeys {
static bool Aiming(APlayerController* PC){
 return PC && PC->PlayerInput && (PC->PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftTriggerAxis)>.22f || PC->IsInputKeyDown(EKeys::Gamepad_LeftTrigger));
}
const auto& Accept=EKeys::Gamepad_FaceButton_Bottom;
const auto& Back=EKeys::Gamepad_FaceButton_Right;
const auto& TargetButton=EKeys::Gamepad_FaceButton_Left;
const auto& View=EKeys::Gamepad_FaceButton_Top;
const auto& Pause=EKeys::Gamepad_Special_Right;
const auto& Map=EKeys::Gamepad_Special_Left;
const auto& Minus=EKeys::Gamepad_LeftShoulder;
const auto& Plus=EKeys::Gamepad_RightShoulder;
const auto& Up=EKeys::Gamepad_DPad_Up;
const auto& Down=EKeys::Gamepad_DPad_Down;
const auto& Left=EKeys::Gamepad_DPad_Left;
const auto& Right=EKeys::Gamepad_DPad_Right;
}

void ALurePawn::BindPad(UInputComponent* Input){
 using namespace PadKeys;
 Input->BindKey(EKeys::AnyKey,IE_Pressed,this,&ALurePawn::DesktopPressed).bConsumeInput=false;
 for(const FKey& K:{Accept,Back,TargetButton,View,Pause,Map,Minus,Plus,Up,Down,Left,Right,
                     EKeys::Gamepad_LeftThumbstick,EKeys::Gamepad_RightThumbstick}){
  Input->BindKey(K,IE_Pressed,this,&ALurePawn::PadPressed);
  Input->BindKey(K,IE_Released,this,&ALurePawn::PadReleased);
 }
 // Flush on the following game tick, after the platform sends synthetic
 // releases for disconnected devices. A release must never launch a cast.
 FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this,&ALurePawn::PadInterrupted);
 if(FSlateApplication::IsInitialized()){
  FSlateApplication::Get().OnApplicationActivationStateChanged().AddWeakLambda(this,[this](bool Active){
   if(bHeadlessSession)return;
   Pad.bInactive=!Active;
   if(!Active)PadInterrupted();
  });
 }
 IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddWeakLambda(this,
  [this](EInputDeviceConnectionState State,FPlatformUserId User,FInputDeviceId Device){
   if(State==EInputDeviceConnectionState::Disconnected && (bUsingPad || Pad.bCast || Pad.bReel || Pad.bTrigger))PadInterrupted();
  });
}

void ALurePawn::DesktopPressed(FKey Key){
 if(!Key.IsGamepadKey() && Key!=EKeys::AnyKey)PadActive(false);
}

void ALurePawn::PadInterrupted(){
 if(!bHeadlessSession && bStarted)Pad.bLost=true;
}

void ALurePawn::PadActive(bool Active){
 if(bUsingPad==Active)return;
 bUsingPad=Active;
 if(!Active){
  Pad.bSprint=false;Pad.bAim=false;Pad.bAbandonArmed=false;Pad.ViewAge=-1;
  Pad.Shoulder=FKey();
 }
 if(auto* PC=Cast<APlayerController>(GetController())){
  PC->CurrentMouseCursor=Active?EMouseCursor::None:EMouseCursor::Default;
 }
}

void ALurePawn::PadPulse(float Power,float Seconds,bool Heavy){
 if(!bUsingPad || bMenuOpen || bHeadlessSession || !SaveData || !SaveData->bPadVibration)return;
 if(auto* PC=Cast<APlayerController>(GetController()))
  PC->PlayDynamicForceFeedback(Power,Seconds,Heavy,!Heavy,Heavy,!Heavy,EDynamicForceFeedbackAction::Start);
}

void ALurePawn::PadPressed(FKey Key){
 using namespace PadKeys;
 if(!SaveData || Pad.bLost || Pad.bInactive || (bHeadlessSession && !Pad.bSimulated))return;
 PadActive(true);
 if(Key==Pause){
  if(bMenuOpen)MenuAction(TEXT("play"));else ReleaseMouse();
  return;
 }
 if(bMenuOpen){
  if(Key==Map && MenuPage==7)PadMenu(Back);
  else PadMenu(Key);
  return;
 }
 if(Key==Map){ToggleMap();return;}
 if(Key==View){Pad.ViewAge=0;return;}
 if(Key==Back){
  if(bObserve){ToggleObserve();return;}
  if(Phase==EFishingPhase::Ready){Tracking=0;return;}
  if(Phase==EFishingPhase::Fighting || Phase==EFishingPhase::Landing || Phase==EFishingPhase::Bite){
   Pad.bAbandonArmed=true;
   Announce(TEXT("按住 B 一秒放弃"),TEXT("松手可继续搏鱼"),1.f);
   return;
  }
  ReleaseOrResetCast();return;
 }
 if(Phase==EFishingPhase::Releasing)return;
 if(Key==EKeys::Gamepad_RightThumbstick){ToggleObserve();return;}
 if(Phase==EFishingPhase::Landed){
  if(Key==TargetButton)TakeCatchPhoto();
  return;
 }
 if(Key==Accept){Strike();return;}
 if(Key==TargetButton && !bObserve){AlignCast();return;}
 if(Key==EKeys::Gamepad_LeftThumbstick && Phase==EFishingPhase::Ready){Pad.bSprint=!Pad.bSprint;return;}
 if(Key==Minus || Key==Plus){
  // Input callbacks precede TickPad. LT and RB may arrive in the same frame.
  Pad.bAim=Aiming(Cast<APlayerController>(GetController()));
  Pad.Shoulder=Key;Pad.ShoulderDelay=.38f;
  if(Key==Plus)DragUp();else DragDown();
 }else if(Key==Up)GearUp();
 else if(Key==Down)GearDown();
 else if((Key==Left || Key==Right) && Phase==EFishingPhase::Ready)
  EquipLure((LureType+(Key==Right?1:4))%5);
}

void ALurePawn::PadReleased(FKey Key){
 if(Key==PadKeys::Back)Pad.bAbandonArmed=false;
 if(Key==Pad.Shoulder)Pad.Shoulder=FKey();
 if(Key==PadKeys::View && Pad.ViewAge>=0){
  if(!bMenuOpen && !Pad.bLost && Pad.ViewAge<.55f)TogglePerspective();
  Pad.ViewAge=-1;
 }
}

void ALurePawn::TickPad(float Dt){
 using namespace PadKeys;
 auto* PC=Cast<APlayerController>(GetController());
 if(!PC || !PC->PlayerInput || !SaveData || (bHeadlessSession && !Pad.bSimulated))return;
 const auto Raw=[&](const FKey& Key){return PC->PlayerInput->GetRawKeyValue(Key);};
 if(Pad.bLost){
  const bool Simulated=Pad.bSimulated,Inactive=Pad.bInactive;
  Pad=FLurePad();Pad.bSimulated=Simulated;Pad.bInactive=Inactive;Pad.bTrigger=true;
  if(!bMenuOpen)ReleaseMouse();
  PC->PlayerInput->FlushPressedKeys();
  PadActive(false);
  return;
 }
 if(Pad.bInactive)return;
 // SceneViewport inverts right Y before forwarding it to legacy input.
 const auto Move=FLurePad::Stick(Raw(EKeys::Gamepad_LeftX),Raw(EKeys::Gamepad_LeftY),.21f);
 const auto Look=FLurePad::Stick(Raw(EKeys::Gamepad_RightX),-Raw(EKeys::Gamepad_RightY),.17f);
 const bool Aim=Aiming(PC);
 const float Trigger=Raw(EKeys::Gamepad_RightTriggerAxis);
 const bool Pressed=Trigger>(Pad.bTrigger?.12f:.25f) || (Trigger==0 && PC->IsInputKeyDown(EKeys::Gamepad_RightTrigger));
 if(!Move.IsNearlyZero() || !Look.IsNearlyZero() || Aim || Pressed)PadActive(true);
 if(bUsingPad){
  // Real mouse/keyboard intent takes precedence over a connected idle pad.
  if(FMath::Abs(Raw(EKeys::MouseX))+FMath::Abs(Raw(EKeys::MouseY))>.25f)PadActive(false);
 }
 if(Pad.bMenu!=bMenuOpen){
  Pad.bMenu=bMenuOpen;Pad.bCenterStick=true;Pad.Direction=FKey();Pad.Shoulder=FKey();
  Pad.ViewAge=-1;Pad.bAbandonArmed=Pad.bCast=Pad.bReel=Pad.bSprint=false;
  Pad.bTrigger=Pressed;
 }
 if(Move.IsNearlyZero())Pad.bCenterStick=false;
 Pad.Move=Pad.bCenterStick?FVector2D::ZeroVector:Move;
 Pad.Look=Look;Pad.bAim=Aim && bUsingPad && !bMenuOpen;
 if(bMenuOpen){
  Pad.bTrigger=Pressed;
  SyncPadMenu();
  const auto V=Pad.Move;
  FKey Dir;
  if(V.Size()>(Pad.Direction.IsValid()?.33:.55)){
   if(FMath::Abs(V.X)>FMath::Abs(V.Y))Dir=V.X>0?Right:Left;
   else Dir=V.Y>0?Up:Down;
  }
  Pad.NavDelay-=Dt;
  if(Dir.IsValid() && (Dir!=Pad.Direction || Pad.NavDelay<=0)){
   Pad.NavDelay=Dir==Pad.Direction?.16f:.42f;
   PadMenu(Dir);
  }
  Pad.Direction=Dir;
  return;
 }
 PadPage=-1;
 if(Pad.ViewAge>=0 && Pad.ViewAge<.55f){
  Pad.ViewAge+=Dt;
  if(Pad.ViewAge>=.55f)ToggleCleanView();
 }
 const bool FightNow=Phase==EFishingPhase::Fighting || Phase==EFishingPhase::Landing || Phase==EFishingPhase::Bite;
 if(!FightNow || bObserve)Pad.bAbandonArmed=false;
 if(Pad.bAbandonArmed && PC->GetInputKeyTimeDown(Back)>=1.f){
  Pad.bAbandonArmed=false;ReleaseOrResetCast();
 }
 if(Pad.Shoulder.IsValid() && PC->IsInputKeyDown(Pad.Shoulder) && (Pad.ShoulderDelay-=Dt)<=0){
  if(Pad.Shoulder==Plus)DragUp();else DragDown();
  Pad.ShoulderDelay=.14f;
 }
 if(!Look.IsNearlyZero() && !bObserve && Phase!=EFishingPhase::Landed && Phase!=EFishingPhase::Releasing){
  const double Speed=FMath::Clamp(Sensitivity/.16f,.35f,2.5f)*FMath::Min(Dt,.075f)*(.25+.75*Look.Size());
  if(FreeLook()){
   OrbitYaw=FMath::UnwindDegrees(OrbitYaw+float(Look.X*Speed*155.));
   OrbitPitch=FMath::Clamp(OrbitPitch+float(Look.Y*Speed*88.),-42.f,32.f);
  }else{
   const double Rate=(Pad.bAim || Phase==EFishingPhase::Charging)?.34:1.;
   FRotator R=PC->GetControlRotation().GetNormalized();
   R.Yaw+=Look.X*Speed*Rate*162.;
   R.Pitch=FMath::Clamp(R.Pitch+Look.Y*Speed*Rate*98.,-75.,70.);
   PC->SetControlRotation(R);
  }
 }
 // RT has exactly one owner until it returns to rest. A held reel cannot
 // become a new cast after a lost fish, a reset or a menu transition.
 if(Pressed && !Pad.bTrigger){
  if(Phase==EFishingPhase::Ready){
   PressCast();Pad.bCast=Phase==EFishingPhase::Charging;
  }else if(Phase==EFishingPhase::Retrieving || Phase==EFishingPhase::Fighting || Phase==EFishingPhase::Flying){
   Pad.bReel=true;
  }
 }
 if(!Pressed && Pad.bTrigger){
  if(Pad.bCast)ReleaseCast();
  if(Pad.bReel && !PC->IsInputKeyDown(EKeys::RightMouseButton))ReelStop();
  Pad.bCast=Pad.bReel=false;
 }
 Pad.bTrigger=Pressed;
 if(Phase==EFishingPhase::Ready || Phase==EFishingPhase::Landed || Phase==EFishingPhase::Releasing)Pad.bReel=false;
 if(Pad.bReel && Pressed && !Reeling)ReelStart();
 if(Phase!=EFishingPhase::Ready)Pad.bSprint=false;
 if(Phase==EFishingPhase::Bite && PhaseTime>=.36f*BiteWindow && !Pad.bBuzzed){
  PadPulse(.58f,.115f,true);Pad.bBuzzed=true;
 }
 if(Phase==EFishingPhase::Fighting && (Pad.SurgeDelay-=Dt)<=0 && (Fight.LineSpeed>.05f || Tension>.88f)){
  PadPulse(FMath::Clamp(.12f+.32f*Tension,.1f,.48f),.075f,Tension>.88f);
  Pad.SurgeDelay=Tension>.88f?.16f:.35f;
 }
}

FString ALurePawn::ControlHint(const FString& Text) const {
 if(!bUsingPad || Text.IsEmpty())return Text;
 // Notifications can outlive an input change, so translate at presentation.
 if(Text.Contains(TEXT("快速返回")))return TEXT("View 打开地图，可快速返回和查看线索");
 if(Text.Contains(TEXT("W 前进")))return TEXT("左摇杆前进   /   LS 跑步   /   X 对准路口");
 FString Out=Text;
 const TCHAR* Hints[][2]={
  {TEXT("右键"),TEXT(" RT ")},{TEXT("左键"),TEXT(" RT ")},{TEXT("空格"),TEXT(" A ")},
  {TEXT("滚轮向下"),TEXT("LB ")},{TEXT("滚轮向上"),TEXT("RB ")},{TEXT("R 放弃"),TEXT("B 放弃")},
  {TEXT("按 S "),TEXT("左摇杆下拉")},{TEXT("W 抬竿"),TEXT("上推抬竿")},{TEXT("D 右压"),TEXT("向右压")},
  {TEXT("A 左压"),TEXT("向左压")},{TEXT("（D）"),TEXT("（左摇杆右推）")},{TEXT("（A）"),TEXT("（左摇杆左推）")},
  {TEXT("（W）"),TEXT("（左摇杆上推）")},{TEXT("（S）"),TEXT("（左摇杆下拉）")},{TEXT("（A / D）"),TEXT("（左摇杆）")},
  {TEXT("按 F "),TEXT("按 X ")},{TEXT("按 P "),TEXT("按 X ")},{TEXT("Esc "),TEXT("Menu ")},{TEXT("M "),TEXT("View ")}
 };
 for(const auto& Pair:Hints)Out.ReplaceInline(Pair[0],Pair[1],ESearchCase::CaseSensitive);
 return Out;
}
