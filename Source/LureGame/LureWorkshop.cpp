#include "LureWorkshop.h"
#include "LureWorld.h"
#include "LureSave.h"
#include "Components/InputComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "CanvasItem.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace WorkshopParts {
// Stable save order: rod 0..2, reel 0..2, line 0..2. The first two in
// each series start at level 1. A zero on the last model means locked.
constexpr int32 RodSlot=0,ReelSlot=1,LineSlot=2,BaitSlot=3;
constexpr int32 Models=3,LevelCap=3;
constexpr int32 Costs[]={2,3,5};
struct FPart {
 const TCHAR* Name;
 const TCHAR* Spec;
 const TCHAR* Use;
 // Percentage points at level 1, then the gain per level.
 FWorkshopStats Base,Gain;
};
constexpr FPart Parts[]={
 {TEXT("溪岸"),TEXT("2.10 m  /  M"),TEXT("近岸通用，升级可兼顾抛投和控鱼"),{0,0,0,0},{2,0,2,0}},
 {TEXT("逐浪"),TEXT("2.40 m  /  ML"),TEXT("适合远投亮片搜鳟鱼，控大鱼更吃力"),{12,0,-8,0},{3,0,0,0}},
 {TEXT("沉木"),TEXT("1.98 m  /  MH"),TEXT("近距离压住大黑鲈，牺牲一些抛速"),{-8,0,14,0},{0,0,3,0}},
 {TEXT("汐轮"),TEXT("6.3 : 1"),TEXT("收停交替，升级可加快回线并保护鱼线"),{0,0,0,0},{0,2,0,2}},
 {TEXT("飞梭"),TEXT("7.5 : 1"),TEXT("快收追鱼或抢回余线，强拉时磨线更快"),{0,18,0,-10},{0,3,0,0}},
 {TEXT("深潜"),TEXT("5.4 : 1"),TEXT("慢收软虫，回线慢但更容易消耗鱼体力"),{0,-14,9,0},{0,0,3,0}},
 {TEXT("湖青"),TEXT("尼龙  /  10 lb"),TEXT("开阔水域的通用线，升级增加耐磨性"),{0,0,0,0},{0,0,0,5}},
 {TEXT("芦花"),TEXT("编织  /  8 lb"),TEXT("细线有利远投，碰到障碍易磨损"),{6,0,0,-15},{0,0,0,4}},
 {TEXT("岩脊"),TEXT("碳线  /  16 lb"),TEXT("石岸和沉木区减少磨损，粗线更难远投"),{-5,0,0,24},{0,0,0,6}}
};
static_assert(UE_ARRAY_COUNT(Parts)==BaitSlot*Models && UE_ARRAY_COUNT(Costs)==LevelCap);
constexpr const TCHAR* SlotNames[]={TEXT("钓竿"),TEXT("卷线轮"),TEXT("鱼线"),TEXT("拟饵")};
constexpr const TCHAR* BaitSpec[]={TEXT("悬停"),TEXT("慢沉"),TEXT("速沉"),TEXT("水面"),TEXT("触底")};
constexpr const TCHAR* BaitUse[]={
 TEXT("悬停诱黑鲈，匀收一秒，轻抽再停"),
 TEXT("贴草边找河鲈，稍沉后慢收，间歇轻抽"),
 TEXT("开阔水域搜鳟鱼，沉一米后快收变速"),
 TEXT("浅滩水面找黑鲈，短抽两下，等水花散开"),
 TEXT("深层跳底搜鱼，注意沉木和碎石挂底")
};

int32 Index(int32 Row,int32 Model){return Row*Models+Model;}
int32 Count(int32 Row){return Row==BaitSlot?UE_ARRAY_COUNT(BaitSpec):Models;}
int32 Level(const ULureSave& Save,int32 Row,int32 Model){
 const int32 Id=Index(Row,Model);
 const int32 Min=Model==Models-1?0:1;
 return Save.TackleLevels.IsValidIndex(Id)?FMath::Clamp(Save.TackleLevels[Id],Min,LevelCap):Min;
}
int32 Equipped(const ALurePawn& Pawn,int32 Row){
 switch(Row){
 case RodSlot:return Pawn.SaveData->EquippedRod;
 case ReelSlot:return Pawn.SaveData->EquippedReel;
 case LineSlot:return Pawn.SaveData->EquippedLine;
 default:return Pawn.LureType;
 }
}
FWorkshopStats Stats(const ULureSave& Save,const int32* Choices){
 FWorkshopStats Result;
 for(int32 Row=RodSlot;Row<BaitSlot;++Row){
  const int32 Model=FMath::Clamp(Choices[Row],0,Models-1);
  const FPart& Part=Parts[Index(Row,Model)];
  // Locked items can be previewed at level 1, but never equipped.
  const int32 Steps=FMath::Max(1,Level(Save,Row,Model))-1;
  Result.Launch+=(Part.Base.Launch+Steps*Part.Gain.Launch)*.01f;
  Result.Retrieve+=(Part.Base.Retrieve+Steps*Part.Gain.Retrieve)*.01f;
  Result.Control+=(Part.Base.Control+Steps*Part.Gain.Control)*.01f;
  Result.Resistance+=(Part.Base.Resistance+Steps*Part.Gain.Resistance)*.01f;
 }
 return Result;
}
int32 LockedRow(const ULureSave& Save,const FWorkshopMenu& Menu){
 for(int32 Row=RodSlot;Row<BaitSlot;++Row){
  if(!Level(Save,Row,Menu.Choice[Row]))return Row;
 }
 return INDEX_NONE;
}
} // namespace WorkshopParts

FWorkshopStats ALurePawn::TackleStats() const {
 if(!SaveData)return {};
 const int32 Current[]={SaveData->EquippedRod,SaveData->EquippedReel,SaveData->EquippedLine};
 return WorkshopParts::Stats(*SaveData,Current);
}

void ALurePawn::RestoreWorkshop(){
 if(!SaveData)return;
 using namespace WorkshopParts;
 ULureSave& Save=*SaveData;
 // A zero balance is valid after spending. Only old saves lack this field.
 if(Save.WorkshopPoints==-1){
  const int64 Credit=int64(Save.TotalCatches)*2+Save.TrophyCatches;
  Save.WorkshopPoints=int32(FMath::Clamp<int64>(Credit,0,MAX_int32-3));
 }else Save.WorkshopPoints=FMath::Max(Save.WorkshopPoints,0);
 Save.TackleLevels.SetNumZeroed(UE_ARRAY_COUNT(Parts));
 int32* Selection[]={&Save.EquippedRod,&Save.EquippedReel,&Save.EquippedLine};
 for(int32 Row=0;Row<BaitSlot;++Row){
  for(int32 Model=0;Model<Models;++Model)
   Save.TackleLevels[Index(Row,Model)]=Level(Save,Row,Model);
  int32& Model=*Selection[Row];
  if(Model<0 || Model>=Models || Level(Save,Row,Model)==0)Model=0;
 }
 // TravelTo already picked a valid local recommendation for legacy saves.
 if(Save.EquippedBait>=0 && Save.EquippedBait<Count(BaitSlot))EquipLure(Save.EquippedBait);
 Save.EquippedBait=LureType;
}

void ALurePawn::BindWorkshop(UInputComponent* Input){
 Input->BindKey(EKeys::B,IE_Pressed,this,&ALurePawn::OpenWorkshop);
 auto Bind=[&](FKey Key,int32 Action){
  FInputKeyBinding Binding(FInputChord(Key),IE_Pressed);
  Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this,&ALurePawn::WorkshopAction,Action);
  Input->KeyBindings.Add(MoveTemp(Binding));
 };
 Bind(EKeys::Up,FWorkshopMenu::Up);Bind(EKeys::W,FWorkshopMenu::Up);
 Bind(EKeys::Down,FWorkshopMenu::Down);Bind(EKeys::S,FWorkshopMenu::Down);
 Bind(EKeys::Left,FWorkshopMenu::Left);Bind(EKeys::A,FWorkshopMenu::Left);
 Bind(EKeys::Right,FWorkshopMenu::Right);Bind(EKeys::D,FWorkshopMenu::Right);
 Bind(EKeys::U,FWorkshopMenu::Upgrade);
}

void ALurePawn::OpenWorkshop(){
 if(!SaveData || (!bMenuOpen && Phase==EFishingPhase::Charging))return;
 if(bMenuOpen && MenuPage==6){
  MenuPage=0;
  if(Workshop.bFromGame)MenuAction(TEXT("play"));
  return;
 }
 Workshop=FWorkshopMenu();
 Workshop.bFromGame=!bMenuOpen;
 if(!bMenuOpen)ReleaseMouse();
 if(SaveData->TackleLevels.Num()!=UE_ARRAY_COUNT(WorkshopParts::Parts))RestoreWorkshop();
 MenuPage=6;
 for(int32 I=0;I<4;++I)Workshop.Choice[I]=WorkshopParts::Equipped(*this,I);
}

void ALurePawn::WorkshopAction(int32 Action){
 if(!bMenuOpen || MenuPage!=6 || !SaveData || Action==FWorkshopMenu::None)return;
 using namespace WorkshopParts;
 ULureSave& Save=*SaveData;
 int32& Row=Workshop.Row;
 int32& Model=Workshop.Choice[Row];
 Workshop.Feedback.Empty();
 switch(Action){
 case FWorkshopMenu::Up:Row=(Row+3)%4;return;
 case FWorkshopMenu::Down:Row=(Row+1)%4;return;
 case FWorkshopMenu::Left:Model=(Model+Count(Row)-1)%Count(Row);return;
 case FWorkshopMenu::Right:Model=(Model+1)%Count(Row);return;
 default:break;
 }
 if(Phase!=EFishingPhase::Ready)return;
 if(Action==FWorkshopMenu::Upgrade){
  if(Row==BaitSlot)return;
  const int32 Current=Level(Save,Row,Model);
  if(Current>=LevelCap)return;
  const int32 Cost=Costs[Current];
  if(Save.WorkshopPoints<Cost){
   Workshop.Feedback=FString::Printf(TEXT("还差 %d 工坊点，钓获一尾可得 2 点"),Cost-Save.WorkshopPoints);
   return;
  }
  Save.WorkshopPoints-=Cost;
  Save.TackleLevels[Index(Row,Model)]=Current+1;
  Workshop.Feedback=FString::Printf(TEXT("%s%s   /   Lv.%d    ·    消耗 %d 点"),
   Current?TEXT("已升级"):TEXT("已解锁"),Parts[Index(Row,Model)].Name,Current+1,Cost);
 }else if(Action==FWorkshopMenu::Apply){
  const int32 Locked=LockedRow(Save,Workshop);
  if(Locked!=INDEX_NONE){
   Row=Locked;
   Workshop.Feedback=TEXT("先解锁所选装备，或换成已拥有的型号");
   return;
  }
  Save.EquippedRod=Workshop.Choice[RodSlot];
  Save.EquippedReel=Workshop.Choice[ReelSlot];
  Save.EquippedLine=Workshop.Choice[LineSlot];
  Save.EquippedBait=Workshop.Choice[BaitSlot];
  EquipLure(Save.EquippedBait);ApplyTackleLook();
  Workshop.Feedback=TEXT("配装已生效");
 }else return;
 SaveSession();
}


namespace WorkshopParts {
using Color=FLinearColor;
const Color Ink(.005f,.017f,.024f),Paper(.95f,.958f,.87f),Mist(.55f,.68f,.69f);
const Color Mint(.23f,.88f,.69f),Gold(1.f,.64f,.20f),Rose(1.f,.39f,.25f);
const Color Wash(.022f,.065f,.074f),Edge(.16f,.32f,.33f,.48f),Teal(.035f,.132f,.138f);

// The drawing uses the same 1280x720 safe area and font as the other menu pages.
struct FBench {
 ALureHUD& HUD;
 UCanvas& Canvas;
 UFont* Font;
 float Scale,Left,Top,MouseX=-1,MouseY=-1;
 bool Click=false;
 FBench(ALureHUD& Owner,UCanvas& Screen,UFont* Face,APlayerController& PC)
  :HUD(Owner),Canvas(Screen),Font(Face){
  Scale=FMath::Min(Canvas.SizeX/1280.f,Canvas.SizeY/720.f);
  Left=(Canvas.SizeX-1280*Scale)*.5f;Top=(Canvas.SizeY-720*Scale)*.5f;
  if(PC.GetMousePosition(MouseX,MouseY)){
   MouseX=(MouseX-Left)/Scale;MouseY=(MouseY-Top)/Scale;
   Click=PC.WasInputKeyJustPressed(EKeys::LeftMouseButton);
  }
 }
 void Box(float X,float Y,float W,float H,Color C){
  HUD.DrawRect(C,Left+X*Scale,Top+Y*Scale,W*Scale,H*Scale);
 }
 void Stroke(float X,float Y,float U,float V,Color C,float W=1){
  HUD.DrawLine(Left+X*Scale,Top+Y*Scale,Left+U*Scale,Top+V*Scale,C,W*Scale);
 }
 void Ring(float X,float Y,float R,Color C,float W=1,float Start=0,float Arc=1){
  for(int32 I=0;I<24;++I){
   const float A=2*PI*(Start+Arc*I/24),B=2*PI*(Start+Arc*(I+1)/24);
   Stroke(X+R*FMath::Cos(A),Y+R*FMath::Sin(A),X+R*FMath::Cos(B),Y+R*FMath::Sin(B),C,W);
  }
 }
 void Label(const FString& Value,float X,float Y,float Size,Color C=Paper,bool Center=false){
  const FSlateFontInfo Info(Font,FMath::Max(1,FMath::RoundToInt(Size*Scale*.75f)));
  FCanvasTextItem Item(FVector2D(Left+X*Scale,Top+Y*Scale),FText::FromString(Value),Info,C);
  Item.bCentreX=Center;
  Canvas.DrawItem(Item);
 }
 bool Hit(float X,float Y,float W,float H) const {
  return MouseX>=X && MouseX<X+W && MouseY>=Y && MouseY<Y+H;
 }
 bool Button(const FString& Title,float X,float W,bool Active=true,bool Primary=false){
  const bool Hover=Active && Hit(X,593,W,48);
  Box(X,593,W,48,Primary && Active?(Hover?Paper:Mint):(Hover?Teal:Wash));
  Label(Title,X+W*.5f,604,17,!Active?Mist:Primary?Ink:Hover?Mint:Paper,true);
  return Click && Hover;
 }
 // A side view of the blank, guides, spool and the selected terminal tackle.
 // The lengths, spool colour and line reflect the four preview selections.
 void Illustration(const FWorkshopMenu& Menu){
  Box(606,177,554,133,Color(.012f,.043f,.055f));
  const Color Grid(.09f,.24f,.25f,.24f);
  for(int32 I=0;I<23;++I)Box(619+I*24,178,1,131,Grid);
  for(int32 I=0;I<6;++I)Box(607,184+I*24,552,1,Grid);
  const Color Graphite(.10f,.19f,.21f),Cork(.78f,.48f,.23f);
  const Color RodColors[]={Mint,Color(.19f,.78f,.94f),Color(.97f,.46f,.071f)};
  const Color ReelColors[]={Paper,Color(.93f,.14f,.055f),Color(.065f,.73f,.46f)};
  const Color LineColors[]={Color(.49f,.8f,.79f),Color(.81f,.95f,.055f),Color(.41f,.59f,.96f)};
  const Color Trim=RodColors[Menu.Choice[RodSlot]],Hub=ReelColors[Menu.Choice[ReelSlot]];
  const Color Thread=LineColors[Menu.Choice[LineSlot]];
  const float Length[]={296.f,338.f,277.f};
  const float Tip=780+Length[Menu.Choice[RodSlot]];
  const float ThreadWidth=Menu.Choice[LineSlot]==2?1.8f:1.f;
  // Split cork handle and reel seat.
  Stroke(631,257,782,232,Graphite,9);
  Stroke(635,257,678,250,Cork,14);
  Stroke(685,249,707,245,Cork,11);
  Stroke(772,234,795,230,Cork,10);
  Stroke(633,250,636,265,Trim,4);
  Stroke(678,244,680,255,Trim,3);
  Stroke(710,239,712,250,Trim,4);
  Stroke(766,229,768,240,Trim,3);
  for(int32 I=0;I<6;++I)Stroke(641+6*I,253-I,643+6*I,261-I,Color(.43f,.23f,.11f),1);
  // Tapered rod blank. The line runs underneath through the guides.
  const float Slope=(199-230)/(Tip-795);
  for(int32 I=0;I<16;++I){
   const float X=795+(Tip-795)*I/16.f,X2=795+(Tip-795)*(I+1)/16.f;
   const float Y=230+(X-795)*Slope,Y2=230+(X2-795)*Slope;
   Stroke(X,Y,X2,Y2,Trim,5.8f-I*.28f);
   Stroke(X,Y+1,X2,Y2+1,Graphite,3.6f-I*.19f);
  }
  float PrevX=751,PrevY=261;
  for(int32 I=0;I<6;++I){
   const float X=815+(Tip-815)*(1.f-FMath::Square(1.f-I*.2f));
   const float Y=230+(X-795)*Slope,R=6-I*.75f;
   Stroke(X-1,Y,X+1,Y+R*.8f,Paper,1.4f);
   Ring(X+1,Y+R*1.6f,R,Mist,1.3f);
   Stroke(PrevX,PrevY,X+1,Y+R*1.6f,Thread,ThreadWidth);
   PrevX=X+1;PrevY=Y+R*1.6f;
  }
  // Reel frame, perforated spool, spindle and crank.
  Stroke(733,240,738,259,Graphite,8);
  Stroke(746,237,748,259,Graphite,8);
  Ring(741,264,18,Graphite,8);Ring(741,264,18,Hub,2);
  Ring(741,264,10,Thread,6);Ring(741,264,6,Hub,2);
  for(int32 I=0;I<8;++I)Ring(741+14*FMath::Cos(I*PI/4),264+14*FMath::Sin(I*PI/4),1.6f,Ink,1.5f);
  Stroke(741,264,716,281,Hub,4);Stroke(712,277,720,287,Graphite,9);
  Stroke(712,277,720,287,Hub,2);
  Stroke(PrevX,PrevY,Tip+1,254,Thread,ThreadWidth);
  const int32 Lure=Menu.Choice[BaitSlot];
  const float X=Tip+1;
  Ring(X,255,2,Paper,1.5f);
  if(Lure==1){
   for(int32 I=0;I<24;++I)
    Stroke(X+FMath::Sin(I*.32f)*5,257+I*1.4f,X+FMath::Sin((I+1)*.32f)*5,258.4f+I*1.4f,Gold,5.f-.12f*I);
  }else if(Lure==2){
   Stroke(X,256,X,280,Paper,1.5f);Stroke(X-4,260,X+6,273,Gold,9);
   Ring(X,277,3,Mint,3);
  }else if(Lure==4){
   Ring(X,262,5,Gold,5);Stroke(X+4,265,X+15,277,Mint,7);
   Stroke(X+15,277,X+23,274,Mint,5);
  }else{
   Stroke(X,258,X+7,277,Lure==3?Rose:Mint,11);
   Stroke(X+6,275,X+9,281,Paper,5);Stroke(X-3,258,X+3,274,Gold,3);
   if(Lure==3)Stroke(X-7,259,X+6,255,Gold,4);
   else Stroke(X-2,262,X-10,258,Mist,3);
   Ring(X+1,262,1.4f,Ink,2);
  }
  const float HookX=X+(Lure==0 || Lure==3?9:0);
  Stroke(HookX,278,HookX,287,Paper,1.5f);
  Ring(HookX-4,287,4,Paper,1.5f,0,.55f);
  Stroke(HookX-8,286,HookX-6,288,Paper,1.5f);
 }
};
} // namespace WorkshopParts

void ALureHUD::DrawWorkshop(ALurePawn& Pawn){
 using namespace WorkshopParts;
 FBench UI(*this,*Canvas,ChineseFont,*GetOwningPlayerController());
 const bool Pad=Pawn.bUsingPad && !UI.Click;
 if(Pad)UI.MouseX=UI.MouseY=-1.f;
 const ULureSave& Save=*Pawn.SaveData;
 FWorkshopMenu& Menu=Pawn.Workshop;
 const bool Ready=Pawn.Phase==EFishingPhase::Ready;
 int32 Pending=FWorkshopMenu::None,Focus=Menu.Row;

 DrawRect(Color(.005f,.017f,.024f,.5f),0,0,Canvas->SizeX,Canvas->SizeY);
 UI.Box(60,42,1160,636,Color(.005f,.017f,.024f,.97f));
 UI.Label(TEXT("路亚工作室"),104,74,38);
 UI.Label(TEXT("W I L D W A T E R    /    T A C K L E"),342,97,14,Mint);
 UI.Label(FString::Printf(TEXT("工坊点    %d"),Save.WorkshopPoints),755,86,23,Gold);
 UI.Label(TEXT("每尾 +2     /     奖杯另加 1 点"),954,96,15,Mist);
 UI.Box(106,155,1054,1,Edge);
 UI.Label(TEXT("试配"),106,175,20,Mint);
 UI.Label(Pad?TEXT("上下选部件    /    左右切换型号"):TEXT("W / S  选择部件       A / D  切换型号"),272,180,15,Mist);

 bool Changed=false;
 for(int32 I=0;I<4;++I){
  const int32 Selection=Menu.Choice[I];
  const bool IsBait=I==BaitSlot,Selected=I==Menu.Row,Current=Equipped(Pawn,I)==Selection;
  Changed|=!Current;
  const int32 Tier=IsBait?1:Level(Save,I,Selection);
  const float Y=218+I*74;
  const bool Hover=UI.Hit(106,Y,456,66);
  UI.Box(106,Y,456,66,Selected?Teal:Hover?Wash:Color(.012f,.039f,.047f));
  if(Selected)UI.Box(106,Y,3,66,Mint);
  if(Pad && Selected){
   UI.Box(103,Y-3,462,2,Gold);UI.Box(103,Y+67,462,2,Gold);
   UI.Box(103,Y-1,2,68,Gold);UI.Box(563,Y-1,2,68,Gold);
  }
  UI.Label(SlotNames[I],125,Y+20,17,Selected?Mint:Mist);
  UI.Label(IsBait?Pawn.LureLabel(Selection):FString(Parts[Index(I,Selection)].Name),254,Y+6,20);
  UI.Label(IsBait?BaitSpec[Selection]:Parts[Index(I,Selection)].Spec,254,Y+36,14,Mist);
  if(!IsBait && Tier)UI.Label(FString::Printf(TEXT("Lv.%d"),Tier),443,Y+9,16,Paper,true);
  const TCHAR* State=Tier==0?TEXT("未解锁"):Current?TEXT("已装备"):TEXT("试配中");
  UI.Label(State,443,Y+(IsBait || Tier==0?21:36),15,Tier==0?Gold:Current?Mist:Mint,true);
  for(int32 K=0;K<Count(I);++K)UI.Box(128+K*11,Y+49,8,2,K==Selection?Mint:Edge);
  if(Hover && UI.Click)Focus=I;
  for(int32 Sign:{-1,1}){
   const float X=Sign<0?217.f:530.f;
   const bool Over=UI.Hit(X-22,Y+1,44,64);
   const Color Arrow=Over?Gold:Selected?Mint:Mist;
   if(Over)UI.Box(X-22,Y+1,44,64,Edge);
   UI.Stroke(X-4*Sign,Y+26,X+3*Sign,Y+33,Arrow,2);
   UI.Stroke(X-4*Sign,Y+40,X+3*Sign,Y+33,Arrow,2);
   if(Over && UI.Click)Pending=Sign<0?FWorkshopMenu::Left:FWorkshopMenu::Right;
  }
 }
 const int32 Locked=LockedRow(Save,Menu);
 FString Note=Menu.Feedback;
 Color NoteColor=Gold;
 if(!Ready)Note=TEXT("本竿仅可预览，收竿或放流后再改装");
 else if(Note.IsEmpty()){
  if(Locked!=INDEX_NONE)Note=FString(SlotNames[Locked])+(Pad?TEXT("未解锁，选中后按 X 解锁"):TEXT("未解锁，选中后按 U 解锁"));
  else if(Changed)Note=Pad?TEXT("按 A 应用整套配装，返回将放弃试配"):TEXT("按 Enter 应用整套配装，返回将放弃试配");
  else {Note=TEXT("换装免费，解锁和升级立即扣点并保存");NoteColor=Mist;}
 }
 UI.Label(Note,106,528,16,NoteColor);

 UI.Illustration(Menu);
 const int32 Model=Menu.Choice[Menu.Row];
 const FPart* Part=Menu.Row==BaitSlot?nullptr:&Parts[Index(Menu.Row,Model)];
 UI.Label(Part?Part->Use:BaitUse[Model],606,319,17,Paper);
 UI.Label(TEXT("实战效果    /    基准 100%"),606,355,15,Mist);
 UI.Label(TEXT("当前"),1030,355,15,Mist,true);
 UI.Label(TEXT("试配"),1124,355,15,Mint,true);
 const FWorkshopStats EquippedStats=Pawn.TackleStats(),Preview=Stats(Save,Menu.Choice);
 auto Meter=[&](int32 I,const TCHAR* Title,float Actual,float Candidate){
  const int32 Now=FMath::RoundToInt(100*Actual),Next=FMath::RoundToInt(100*Candidate);
  const float Y=385+I*32;
  const Color Result=Next<Now?Rose:Next>Now?Mint:Paper;
  UI.Label(Title,606,Y,16);
  UI.Box(739,Y+10,228,5,Wash);
  auto ValueX=[](int32 Pct){return 739.f+228.f*FMath::Clamp((Pct-60)/90.f,0.f,1.f);};
  UI.Box(739,Y+10,ValueX(Next)-739,5,Next<100?Gold:Mint);
  UI.Box(ValueX(100)-1,Y+6,2,13,Mist);
  UI.Box(ValueX(Now)-1,Y+8,2,9,Paper);
  UI.Label(FString::Printf(TEXT("%d%%"),Now),1030,Y,16,Mist,true);
  UI.Label(FString::Printf(TEXT("%d%%"),Next),1124,Y,17,Result,true);
 };
 Meter(0,TEXT("蓄力增速"),EquippedStats.Launch,Preview.Launch);
 Meter(1,TEXT("收线速度"),EquippedStats.Retrieve,Preview.Retrieve);
 Meter(2,TEXT("消耗鱼体力"),EquippedStats.Control,Preview.Control);
 Meter(3,TEXT("鱼线耐磨"),EquippedStats.Resistance,Preview.Resistance);

 const int32 Tier=Part?Level(Save,Menu.Row,Model):0;
 const bool CanImprove=Part && Tier<LevelCap;
 FString ActionTitle;
 if(!Part){
  ActionTitle=TEXT("五种拟饵均可用");
  UI.Label(TEXT("浮沉和泳姿随拟饵改变，换标点时自动选用推荐饵"),606,528,16,Mist);
 }else if(!CanImprove){
  ActionTitle=TEXT("已满级    Lv.3");
  UI.Label(TEXT("该型号已完成全部升级"),606,528,16,Mint);
 }else{
  ActionTitle=FString::Printf(TEXT("%s    %s    /    %d 点"),Pad?TEXT("X"):TEXT("U"),Tier?TEXT("升级"):TEXT("解锁"),Costs[Tier]);
  FString Effects=Tier?TEXT("升级后    "):TEXT("解锁后    ");
  const FWorkshopStats& Delta=Tier?Part->Gain:Part->Base;
  auto Add=[&](const TCHAR* Name,float Change){
   if(Change)Effects+=FString::Printf(TEXT("%s %+.0f%%    "),Name,Change);
  };
  Add(TEXT("蓄力"),Delta.Launch);Add(TEXT("收线"),Delta.Retrieve);
  Add(TEXT("耗力"),Delta.Control);Add(TEXT("耐磨"),Delta.Resistance);
  UI.Label(Effects,606,528,16,Gold);
 }
 UI.Box(106,572,1054,1,Edge);
 if(UI.Button(Pad?TEXT("B    返回"):TEXT("Esc    返回"),106,169)){Pawn.MenuAction(TEXT("back"));return;}
 const TCHAR* PlayTitle=Pad?(Pawn.bStarted?TEXT("Menu    继续钓鱼"):TEXT("Menu    开始钓鱼")):
  Menu.bFromGame?TEXT("B    继续钓鱼"):Pawn.bStarted?TEXT("继续钓鱼"):TEXT("开始钓鱼");
 if(UI.Button(PlayTitle,288,192)){
  Pawn.MenuAction(TEXT("play"));return;
 }
 if(UI.Button(ActionTitle,606,251,Ready && CanImprove))Pending=FWorkshopMenu::Upgrade;
 if(UI.Button(Pad?TEXT("A    应用配装"):TEXT("Enter    应用配装"),871,289,Ready,true))Pending=FWorkshopMenu::Apply;
 if(Focus!=Menu.Row){Menu.Row=Focus;Menu.Feedback.Empty();}
 if(Pending!=FWorkshopMenu::None)Pawn.WorkshopAction(Pending);
}
