#include "LureWorld.h"
#include "LureSave.h"
#include "CoveTerrain.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Engine/Font.h"
#include "Fonts/CompositeFont.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "InputCoreTypes.h"

namespace ShoreUI {
using Color=FLinearColor;
const Color Ink(.005f,.017f,.024f),Paper(.95f,.958f,.87f),Mist(.55f,.68f,.69f);
const Color Mint(.23f,.88f,.69f),Gold(1,.64f,.20f),Warning(1,.22f,.13f);
const Color Glass(.004f,.017f,.024f,.88f),Wash(.022f,.065f,.074f,.94f),Edge(.16f,.32f,.33f,.48f);
Color Alpha(Color C,float A){C.A=A;return C;}

struct FFieldUI {
 AHUD& HUD;
 UCanvas* Canvas;
 UFont* Font;
 APlayerController* PC;
 ALurePawn& P;
 ULureSave& Save;
 float Scale,Left,Top,MouseX=0,MouseY=0;
 bool Click;
 FString Action;
 FFieldUI(AHUD& InHUD,UCanvas* InCanvas,UFont* InFont,APlayerController* Player,ALurePawn& Pawn)
  :HUD(InHUD),Canvas(InCanvas),Font(InFont),PC(Player),P(Pawn),Save(*Pawn.SaveData){
  Scale=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
  Left=(Canvas->SizeX-1280*Scale)*.5f;Top=(Canvas->SizeY-720*Scale)*.5f;
  const bool Cursor=PC->GetMousePosition(MouseX,MouseY);
  MouseX=(MouseX-Left)/Scale;MouseY=(MouseY-Top)/Scale;
  Click=Cursor && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
 }
 void Box(float X,float Y,float W,float H,Color C){
  if(W<=0 || H<=0)return;
  HUD.DrawRect(C,Left+X*Scale,Top+Y*Scale,W*Scale,H*Scale);
 }
 void Line(float X,float Y,float X2,float Y2,Color C,float Width=1){
  HUD.DrawLine(Left+X*Scale,Top+Y*Scale,Left+X2*Scale,Top+Y2*Scale,C,Width*Scale);
 }
 void Text(const FString& Label,float X,float Y,float Size,Color C=Paper,bool Center=false){
  if(Label.IsEmpty())return;
  FSlateFontInfo Info(Font,FMath::Max(1,FMath::RoundToInt(Size*Scale*.75f)));
  FCanvasTextItem Item(FVector2D(Left+X*Scale,Top+Y*Scale),FText::FromString(Label),Info,C);
  Item.bCentreX=Center;
  if(C.R>.1f)Item.EnableShadow(Color(0,0,0,.54f*C.A),FVector2D(0,Scale));
  Canvas->DrawItem(Item);
 }
 void Bar(float X,float Y,float W,float Value,Color C,float H=4){
  Box(X,Y,W,H,Color(.038f,.092f,.10f));
  Box(X,Y,W*FMath::Clamp(Value,0.f,1.f),H,C);
 }
 void Ring(float X,float Y,float RX,float RY,Color C,float Width=1.5f,float From=0,float Arc=1){
  for(int32 I=0;I<40;++I){
   const float A=2*PI*(From+Arc*I/40),B=2*PI*(From+Arc*(I+1)/40);
   Line(X+RX*FMath::Cos(A),Y+RY*FMath::Sin(A),X+RX*FMath::Cos(B),Y+RY*FMath::Sin(B),C,Width);
  }
 }
 void Mark(float X,float Y,float K){
  // A rising sun, ridgeline and reflection.
  Ring(X+28*K,Y+25*K,21*K,21*K,Gold,2.5f*K,.5f,.5f);
  auto Stroke=[&](float A,float B,float C,float D){Line(X+A*K,Y+B*K,X+C*K,Y+D*K,Mint,2.5f*K);};
  Stroke(0,30,16,20);Stroke(16,20,25,25);Stroke(25,25,37,15);Stroke(37,15,56,30);
  Stroke(5,34,51,34);Stroke(12,40,44,40);Stroke(21,46,35,46);
 }
 void Arrow(float X,float Y,Color C){
  Line(X-18,Y,X,Y,C,2);Line(X-7,Y-7,X,Y,C,2);Line(X-7,Y+7,X,Y,C,2);
 }
 bool Hit(float X,float Y,float W,float H,const FString& Key){
  const bool Hover=MouseX>=X && MouseX<X+W && MouseY>=Y && MouseY<Y+H;
  if(Click && Hover){Action=Key;return true;}
  return P.bUsingPad?Key==P.PadMenuAction():Hover;
 }
 void FocusFrame(float X,float Y,float W,float H){
  Box(X-3,Y-3,W+6,2,Gold);Box(X-3,Y+H+1,W+6,2,Gold);
  Box(X-3,Y-1,2,H+2,Gold);Box(X+W+1,Y-1,2,H+2,Gold);
 }
 void Button(const FString& Label,float X,float Y,float W,const FString& Key,bool Primary=false){
  const bool Hover=Hit(X,Y,W,46,Key);
  Box(X,Y,W,46,Primary?(Hover?Paper:Mint):(Hover?Color(.047f,.17f,.17f):Wash));
  if(P.bUsingPad && Hover)FocusFrame(X,Y,W,46);
  Text(Label,X+16,Y+10,18,Primary?Ink:(Hover?Mint:Paper));
  if(W>170)Arrow(X+W-18,Y+23,Primary?Ink:(Hover?Mint:Mist));
 }
 void Panel(float X,float Y,float W,float H,Color C=Mint){
  Box(X,Y,W,H,Glass);Box(X,Y,3,H,C);
 }
 void Menu();
 void TrailMap();
 void Home();
 void Guide();
 void Journal();
 void Collection();
 void Settings();
 void Play();
 void Cast();
 void Fight();
 void Catch();
};

void FFieldUI::Home(){
 // Extend the scrim to the real viewport on ultrawide and 4:3 displays.
 // Pixel-aligned boundaries avoid dark seams between adjacent strips.
 int32 Pixel=FMath::RoundToInt(Left+275*Scale);
 HUD.DrawRect(Alpha(Ink,.94f),0,0,Pixel,Canvas->SizeY);
 for(int32 I=1;I<=240;++I){
  const int32 Next=FMath::RoundToInt(Left+Scale*(275+325.f*I/240.f));
  const float Fade=1.f-FMath::SmoothStep(0.f,1.f,(I-.5f)/240.f);
  if(Next>Pixel)HUD.DrawRect(Alpha(Ink,.94f*Fade),Pixel,0,Next-Pixel,Canvas->SizeY);
  Pixel=Next;
 }
 Mark(62,54,.95f);
 Text(TEXT("W I L D W A T E R"),132,62,17,Mint);
 Text(TEXT("L U R E    /    林 间 秘 境"),133,88,12,Mist);
 Text(TEXT("野 水"),57,118,78);
 Text(P.bStarted?TEXT("已暂停    /    继续上次抛投"):TEXT("湖岸探索    /    单人模式"),64,224,16,Mist);
 Button(P.bStarted || P.OnTour()?TEXT("继续钓鱼"):TEXT("开始钓鱼"),64,263,280,TEXT("play"),true);
 Button(P.OnTour()?TEXT("巡钓进度"):TEXT("九竿巡钓"),64,318,280,TEXT("tour-info"));
 const TCHAR* Labels[]={TEXT("林道地图"),TEXT("路亚工作室"),TEXT("野水手记"),TEXT("五饵图鉴"),TEXT("鱼获手册"),TEXT("环境与设置"),TEXT("操作指南"),TEXT("保存并退出")};
 const TCHAR* Keys[]={TEXT("map"),TEXT("workshop"),TEXT("notes"),TEXT("collection"),TEXT("journal"),TEXT("settings"),TEXT("help"),TEXT("quit")};
 const TCHAR* Shortcuts[]={TEXT("M"),TEXT("B"),TEXT("N"),TEXT("G"),TEXT("J"),TEXT(""),TEXT(""),TEXT("")};
 for(int32 I=0;I<8;++I){
  float Y=370+I*35;const bool Hover=Hit(64,Y,280,35,Keys[I]);
  if(Hover){Box(64,Y,280,34,Wash);Box(64,Y,3,34,Mint);}
  Text(Labels[I],78,Y+5,18,Hover||I<3?Mint:Paper);
  if(!P.bUsingPad)Text(Shortcuts[I],314,Y+8,15,Mist);
  else if(Hover){
   Box(64,Y,3,34,Gold);
   Text(TEXT("A"),318,Y+6,17,Gold,true);
  }
  Box(64,Y+34,280,1,Edge);
 }
 if(P.bUsingPad){
  Text(TEXT("左摇杆或十字键  选择     A  确认"),64,657,15,Mint);
  Text(P.bStarted?TEXT("B / Menu  继续钓鱼"):TEXT("Menu  开始钓鱼"),64,682,14,Mist);
 }else Text(TEXT("Enter 或手柄 A 开始    /    自动保存"),64,657,14,Mist);
 Box(906,47,314,86,Glass);
 Text(P.RankName(),926,58,21);
 Text(FString::Printf(TEXT("%d XP"),Save.Experience),1114,62,15,Mint);
 Bar(926,96,274,P.RankProgress(),Mint);
 Text(FString::Printf(TEXT("上鱼 %d 尾    /    奖杯 %d    /    图鉴 %d/20"),P.Catches,Save.TrophyCatches,Save.PairBests.Num()),926,103,13,Mist);

 Box(720,445,500,225,Glass);
 Text(P.bUsingPad && P.Phase==EFishingPhase::Ready?TEXT("主湖标点    /    向右选择"):TEXT("主湖标点"),744,464,20);
 Text(P.WeatherName()+TEXT("   /   ")+P.TimeName(),1004,468,16,Mist);
 for(int32 I=0;I<3;++I){
  const float X=744+I*154;
  const bool Current=I==P.Spot,Ready=P.Phase==EFishingPhase::Ready;
  const bool Hover=Ready && Hit(X,505,145,47,FString::Printf(TEXT("spot%d"),I));
  Box(X,505,145,47,Current?Wash:Alpha(Wash,Hover?.9f:.36f));
  Box(X,550,145,2,Current?Mint:(Hover?Gold:Edge));
  if(P.bUsingPad && Hover)FocusFrame(X,505,145,47);
  Text(FString::Printf(TEXT("0%d"),I+1),X+12,520,14,Current?Mint:Mist);
  Text(P.SpotLabel(I),X+42,516,18,Current||Hover?Paper:Mist);
  if(Ready && !P.OnTour())Text(P.WaterReport(I),X+72,566,13,Current||Hover?Mint:Paper,true);
 }
 if(P.OnTour() || P.Phase!=EFishingPhase::Ready)Text(P.Phase==EFishingPhase::Ready?P.HabitatHint():TEXT("作钓中，收竿或放流后可切换标点"),744,564,17,Mint);
 Box(744,600,452,1,Edge);
 if(P.OnTour()){
  Text(FString::Printf(TEXT("九竿巡钓    /    剩余 %d 竿    /    已完成 %d 处"),Save.TourCastsLeft,P.TourSpots()),744,616,17,Gold);
  Text(FString::Printf(TEXT("%d 分"),P.TourTotal()),1090,616,17);
 }else{
  Text(P.ProgressTitle(),744,610,17,Gold);
  Text(P.ProgressDetail(),744,637,15,Mist);
 }
}

void FFieldUI::Settings(){
 Text(TEXT("水域与视角"),106,190,18,Mint);
 Button(TEXT("天气    /    ")+P.WeatherName(),106,236,450,TEXT("weather"));
 Button(TEXT("时段    /    ")+P.TimeName(),106,290,450,TEXT("time"));
 Button(Save.bFishingAssist?TEXT("钓鱼辅助    /    开启"):TEXT("钓鱼辅助    /    关闭"),106,344,450,TEXT("fishing-assist"));
 Text(P.bUsingPad?TEXT("开启后按下右摇杆可水下观察，并显示跟饵状态、"):TEXT("开启后可用 V 水下观察，并查看跟饵状态、"),106,396,16,Mist);
 Text(TEXT("刺鱼时机和搏鱼时的具体按键。"),106,421,16,Mist);
 const FString View=Save.bThirdPerson?TEXT("视角    /    第三人称"):TEXT("视角    /    第一人称");
 Button(View+(P.bUsingPad?TEXT("     Y"):TEXT("     C")),106,452,450,TEXT("perspective"));
 Text(P.bUsingPad?TEXT("第三人称按住 LT 环看，LB / RB 调整远近"):TEXT("左 Alt 环看，滚轮变焦    /    H 隐藏界面"),106,506,16,Mist);
 Button(Save.bPadVibration?TEXT("手柄震动    /    开启"):TEXT("手柄震动    /    关闭"),106,538,450,TEXT("vibration"));
 Text(TEXT("画面与操控"),682,190,18,Mint);
 const TCHAR* Quality[]={TEXT("流畅"),TEXT("均衡"),TEXT("精细")};
 Button(FString(TEXT("画质    /    "))+Quality[Save.Quality],682,236,478,TEXT("quality"));
 Button(Save.bFramePacing?TEXT("稳帧    /    开启"):TEXT("稳帧    /    关闭"),682,290,478,TEXT("pacing"));
 Button(Save.bFullscreen?TEXT("显示    /    无边框全屏"):TEXT("显示    /    窗口"),682,344,478,TEXT("fullscreen"));
 Text(FString::Printf(TEXT("%s灵敏度     %.2f"),P.bUsingPad?TEXT("右摇杆"):TEXT("鼠标"),P.Sensitivity),687,405,20);
 Text(FString::Printf(TEXT("音量               %.0f%%"),P.Volume*100),687,459,20);
 Button(TEXT("－"),1028,398,54,TEXT("sens-"));Button(TEXT("＋"),1098,398,54,TEXT("sens+"));
 Button(TEXT("－"),1028,452,54,TEXT("volume-"));Button(TEXT("＋"),1098,452,54,TEXT("volume+"));
 Button(Save.bNaturalCycle?TEXT("鱼讯日历   /   自然变化"):TEXT("鱼讯日历   /   手动"),682,506,478,TEXT("cycle"));
 Text(P.CycleForecast(),683,565,15,Mist);
 if(!P.OnTour())Text(P.FishBrief(),683,605,16,Mint);
}
void FFieldUI::Guide(){
 const TCHAR* Titles[]={TEXT("读水  /  选择标点"),TEXT("抛投  /  松手落饵"),TEXT("诱鱼  /  试试收停"),TEXT("咬口  /  看竿尖"),TEXT("搏鱼  /  反向压竿"),TEXT("抄鱼  /  放流")};
 const TCHAR* First[]={TEXT("WASD 移动，Shift 跑，C 切视角，F 对准。"),TEXT("按住左键，预计落点随力度来回移动。"),TEXT("右键收线，Q 减速，E 加速，空格轻抽。"),TEXT("竿尖连顿时按空格，第二下刺鱼更稳。"),TEXT("左右冲按反向 A / D，下潜 W，洗鳃 S。"),TEXT("鱼靠岸后四秒内按空格抄鱼。")};
 const TCHAR* Second[]={TEXT("1–3 主湖，4 / 5 林道，M 地图，B 路亚工作室。"),TEXT("绿段瞄标点，金段抛过水花。R 收竿。"),TEXT("挂底时松开右键半秒，再按空格脱困。"),TEXT("错过咬口还能继续收，开启辅助可看亮区。"),TEXT("回气按住右键，金段按空格快收。滚轮调泄力。"),TEXT("V 近看鱼获，R 放流，J 查记录，G 看图鉴。")};
 const TCHAR* PadFirst[]={
  TEXT("左摇杆移动，按一下 LS 切换奔跑。右摇杆看四周。"),
  TEXT("X 对准标点，按住 RT 蓄力，进入绿区松开。"),
  TEXT("按住 RT 收线，十字键上下调速，A 轻抽。"),
  TEXT("竿尖连顿时按 A 刺鱼，第二下更稳。"),
  TEXT("左摇杆反向压竿，鱼下潜时上推，跃起时下拉。"),
  TEXT("到岸后四秒内按 A 抄鱼，按下右摇杆近看。")
 };
 const TCHAR* PadSecond[]={
  TEXT("View 看地图，X 对准路口，Y 切换视角。"),
  TEXT("金段抛过水花，十字键左右换饵，B 收竿。"),
  TEXT("挂底时松开 RT 半秒，再按 A 解挂。"),
  TEXT("辅助开启时，按下右摇杆可以水下观察。"),
  TEXT("回气按住 RT，金段按 A 快收。LB / RB 调泄力。"),
  TEXT("右摇杆转动鱼身，X 留影，B 放流。")
 };
 for(int32 I=0;I<6;++I){
  const float X=106+I%2*560,Y=202+I/2*124;
  Text(FString::Printf(TEXT("0%d"),I+1),X,Y+3,17,Gold);Text(Titles[I],X+46,Y,21,Mint);
  Text(P.bUsingPad?PadFirst[I]:First[I],X+46,Y+38,17);
  Text(P.bUsingPad?PadSecond[I]:Second[I],X+46,Y+66,17,Mist);
 }
 if(P.bUsingPad)Text(TEXT("长按 Y 隐藏或恢复界面     /     Menu 进入工作室或手记"),336,604,16,Mist);
 Button(TEXT("钓鱼辅助设置"),944,592,216,TEXT("settings"));
}
void FFieldUI::Journal(){
 Text(FString::Printf(TEXT("累计 %d 尾      /      最重 %.2f kg      /      奖杯 %d 尾"),P.Catches,Save.BestWeight,Save.TrophyCatches),106,187,18,Gold);
 Text(FString::Printf(TEXT("追水花   %d / 5"),int32(FMath::CountBits(uint32(Save.RiseMarks&31)))),605,187,17,Gold);
 for(int32 Id=0;Id<5;++Id){
  const bool Done=(Save.RiseMarks&(1<<Id))!=0;
  const float At=747+Id*84;
  Text(P.Discovered(Id)?P.SpotLabel(Id):FString::Printf(TEXT("钓点 %d"),Id+1),At,187,15,Done?Gold:Mist);
  Box(At,208,62,2,Done?Gold:Edge);
 }
 Text(TEXT("同一竿抛过水花、扬竿快收并抄鱼，每处首次完成额外获得 3 个工坊点。"),106,214,14,Mist);
 const TCHAR* Columns[]={TEXT("鱼种"),TEXT("重量 / 长度"),TEXT("标点"),TEXT("拟饵"),TEXT("得分"),TEXT("搏鱼"),TEXT("上鱼时间"),TEXT("水花 / 快收")};
 const float X[]={108,231,408,535,677,749,965,837};
 for(int32 I=0;I<8;++I)Text(Columns[I],X[I],240,15,Mist);
 if(Save.Journal.IsEmpty()){
  Mark(615,315,1.f);
  Text(TEXT("第一尾鱼会记在这里"),640,394,23,Paper,true);
  Text(TEXT("去沉木湾试试米诺，收一段，再停一下。"),640,441,17,Mist,true);
 }
 const int32 Pages=FMath::Max(1,(Save.Journal.Num()+7)/8);
 const int32 Page=FMath::Clamp(P.PadFocus,0,Pages-1);
 if(!P.bUsingPad && Pages>1){
  if(PC->WasInputKeyJustPressed(EKeys::Left))Action=TEXT("journal-prev");
  if(PC->WasInputKeyJustPressed(EKeys::Right))Action=TEXT("journal-next");
 }
 for(int32 I=0;I<8 && Save.Journal.IsValidIndex(Page*8+I);++I){
  const FCatchRecord& Entry=Save.Journal[Page*8+I];const float Y=279+I*36;
  Box(106,Y-6,1054,1,Edge);
  Text(Entry.LegendId>=0?P.LegendName(Entry.LegendId):Entry.Species,X[0],Y,17,Entry.bTrophy?Gold:Paper);
  Text(FString::Printf(TEXT("%.2f kg / %.0f cm"),Entry.Weight,Entry.Length),X[1],Y,16,Mint);
  Text(Entry.SpotId>=0 && Entry.SpotId<5?P.SpotLabel(Entry.SpotId):TEXT("未记录"),X[2],Y,16,Mist);
  Text(Entry.Lure,X[3],Y,16);
  Text(FString::FromInt(Entry.Score),X[4],Y,16);
  Text(FString::Printf(TEXT("%.1f s"),Entry.FightSeconds),X[5],Y,16,Mist);
  Text(Entry.Date,X[6],Y,16,Mist);
  const bool Both=Entry.bFeedingCast && Entry.PumpCount>0;
  Text(FString::Printf(TEXT("%s  /  %s"),Entry.bFeedingCast?TEXT("中"):TEXT("－"),Entry.PumpCount>0?*FString::FromInt(Entry.PumpCount):TEXT("－")),X[7],Y,16,Both?Gold:Mist);
 }
 if(Pages>1){
  if(!P.bUsingPad && Page>0)Button(TEXT("上一页"),323,592,95,TEXT("journal-prev"));
  Text(FString::Printf(TEXT("左右翻页    %d / %d"),Page+1,Pages),P.bUsingPad?350:440,604,17,Mint);
  if(!P.bUsingPad && Page+1<Pages)Button(TEXT("下一页"),620,592,95,TEXT("journal-next"));
  Text(TEXT("本地保留 100 条   /   金色鱼名表示奖杯鱼"),818,606,16,Mist);
 }else Text(TEXT("最近 8 尾   /   本地保留 100 条   /   金色鱼名表示奖杯鱼"),660,606,16,Mist);
}

void FFieldUI::Collection(){
 Text(FString::Printf(TEXT("已收集 %d / 20    ·    新组合 +25 XP    ·    同一拟饵集齐四种鱼再得 100 XP    ·    全收集 +300 XP"),Save.PairBests.Num()),106,185,17,Gold);
 Text(TEXT("鱼种  /  奖杯线"),106,250,16,Mist);
 for(int32 J=0;J<5;++J){
  int32 Total=0;
  for(int32 I=0;I<4;++I)Total+=Save.PairBests.Contains(I*5+J);
  const float X=314+J*142;
  Text(P.LureLabel(J),X,235,17,Total==4?Gold:Paper);
  for(int32 K=0;K<4;++K)Box(X+K*25,268,21,3,K<Total?Mint:Edge);
 }
 Text(TEXT("个人纪录"),1024,250,16,Gold);
 for(int32 I=0;I<4;++I){
  const float Y=290+I*61;
  Text(P.SpeciesLabel(I),106,Y,20);
  Text(FString::Printf(TEXT("%.1f kg"),P.TrophyThreshold(I)),106,Y+27,14,Mist);
  for(int32 J=0;J<6;++J){
   const float Best=J==5?Save.SpeciesBests.FindRef(P.SpeciesLabel(I)):Save.PairBests.FindRef(I*5+J);
   const float X=294+J*142;
   const Color C=Best>=P.TrophyThreshold(I)?Gold:Mint;
   Box(X,Y,134,50,Best>0?Wash:Alpha(Wash,.38f));
   if(Best>0)Box(X,Y,3,50,C);
   Text(Best>0?FString::Printf(TEXT("%.2f kg"),Best):TEXT("—"),X+67,Y+12,18,Best>0?C:Mist,true);
  }
 }
 Text(TEXT("每格保留该组合最重的鱼获，金色表示达到奖杯线。"),106,548,16,Mist);
 Button(TEXT("鱼获手册"),944,592,216,TEXT("journal"));
}
void FFieldUI::TrailMap(){
 const float OX=404,OY=342,K=.0285f;
 const Color Blue(.19f,.68f,1.f),Forest(.034f,.097f,.089f),Water(.025f,.197f,.206f);
 Box(106,182,538,380,Forest);
 // Use the same world axes, trail points and shore ellipses as the 3D view.
 auto XY=[&](double X,double Y){return FVector2f(OX+X*K,OY+Y*K);};
 for(int32 I=-10;I<=8;++I){
  auto V=XY(I*1000,0);
  Box(V.X,182,1,380,Alpha(Mist,.085f));
 }
 for(int32 I=-5;I<=7;++I){
  auto V=XY(0,I*1000);
  Box(106,V.Y,538,1,Alpha(Mist,.085f));
 }
 for(int32 I:{0,3,4}){
  const auto& B=Cove::Basin(I);
  const FVector2f C=XY(B.X,B.Y);
  const float RX=K*B.RX,RY=K*B.RY;
  if(!P.Discovered(I)){
   Ring(C.X,C.Y,34,34,Alpha(Mist,.26f),1.f);
   Ring(C.X,C.Y,42,42,Alpha(Mist,.11f),1.f);
   Text(TEXT("?"),C.X,C.Y-17,24,Mist,true);
   continue;
  }
  for(int32 J=-int32(RY);J<=int32(RY);++J){
   const float Width=FMath::Sqrt(1.f-FMath::Square(J/RY))*RX;
   Box(C.X-Width,C.Y+J,2*Width,1.25f,Water);
  }
  Ring(C.X,C.Y,RX,RY,Alpha(Mint,.62f),1.5f);
  Ring(C.X,C.Y,RX*.80f,RY*.80f,Color(.047f,.26f,.25f),1.f);
  Ring(C.X,C.Y,RX*.53f,RY*.53f,Color(.039f,.232f,.231f),1.f);
  Text(I?P.SpotLabel(I):TEXT("主  湖"),C.X,C.Y-12,17,Paper,true);
 }
 for(int32 J=0;J<3;++J){
  const FVector At=ALurePawn::BankLocation(J);
  const FVector2f B=XY(At.X,At.Y);
  Ring(B.X,B.Y,5,5,Paper,2);
  Text(FString::FromInt(J+1),B.X+27,B.Y-10,14,Mint,true);
 }
 for(int32 Index:{3,4}){
  const auto Trail=Cove::Route(Index);
  const Color Hue=Index==3?Gold:Blue;
  for(int32 J=1;J<Trail.Num();++J){
   const auto U=XY(Trail[J-1].X,Trail[J-1].Y),V=XY(Trail[J].X,Trail[J].Y);
   Line(U.X,U.Y,V.X,V.Y,Hue,P.Tracking==Index?4:2);
   Box(V.X-2,V.Y-2,4,4,Hue);
  }
  const auto End=XY(Trail.Last().X,Trail.Last().Y);
  Ring(End.X,End.Y,10,10,Hue,2);
  Text(FString::FromInt(Index+1),End.X,End.Y-11,15,Paper,true);
 }
 const FVector Location=P.GetActorLocation();
 const auto Here=XY(Location.X,Location.Y);
 const float Yaw=FMath::DegreesToRadians(float(P.GetControlRotation().Yaw));
 Ring(Here.X,Here.Y,6,6,Ink,5);Ring(Here.X,Here.Y,6,6,Gold,3);
 Line(Here.X,Here.Y,Here.X+FMath::Cos(Yaw)*12,Here.Y+FMath::Sin(Yaw)*12,Gold,2);
 Text(TEXT("N"),137,199,15,Mist,true);
 Line(137,224,137,253,Mist,2);Line(132,233,137,224,Mist,2);Line(142,233,137,224,Mist,2);
 Line(128,540,128+1000*K,540,Paper,2);
 Text(TEXT("10 m"),168,528,14,Mist);
 if(!P.OnTour()){
  Box(188,192,448,36,Alpha(Ink,.9f));
  Text(P.GiantHint(),202,199,15,P.GiantWeather()?Gold:Paper);
 }
 Text(TEXT("林道探访"),678,182,21);
 Text(FString::Printf(TEXT("发现 %d / 2    ·    传说鱼 %d / 2"),int(P.Discovered(3))+int(P.Discovered(4)),
  int((Save.LegendsCaught&1)!=0)+int((Save.LegendsCaught&2)!=0)),954,189,15,Mist);
 for(int32 I=0;I<2;++I){
  const int32 Id=I+3,Flag=1<<I;
  const bool Seen=P.Discovered(Id);
  const float Y=230+I*166;
  const Color Hue=I==0?Gold:Blue;
  Panel(678,Y,482,148,Hue);
  Text(FString::Printf(TEXT("0%d   %s"),Id+1,Seen?*P.SpotLabel(Id):I?TEXT("蓝色林道"):TEXT("橙色林道")),698,Y+14,19,Hue);
  if(!P.OnTour() && P.Phase==EFishingPhase::Ready)
   Button(Seen?TEXT("前往岸边"):P.Tracking==Id?TEXT("收起路线"):TEXT("开始探路"),1012,Y+9,130,I?TEXT("trail4"):TEXT("trail3"));
  if(Seen){
   const TCHAR* Record=Save.LegendsCaught&Flag?TEXT("已入册"):Save.LegendsEscaped&Flag?TEXT("曾脱钩"):Save.LegendsSeen&Flag?TEXT("已目击"):TEXT("未目击");
   Text(P.LegendName(I)+TEXT("    /    ")+Record,698,Y+54,16,Paper);
   Text(I?TEXT("薄雾清晨，潭心下方约一米，亮片快收再停顿。"):TEXT("黄昏的沉木旁，波爬贴水短抽，等水花散开。"),698,Y+83,16,Mist);
   Text(P.WaterReport(Id)+TEXT("    /    ")+(I?TEXT("15–20 m"):TEXT("16–21 m")),698,Y+114,15,Hue);
  }else{
   Text(I?TEXT("沿橙色路桩进林，在岔路转向蓝色路桩。"):TEXT("沉木湾背后的林子里，藏着一片静水。"),698,Y+64,17);
   Text(I?TEXT("有人在晨雾里看见过一条银白的鱼。"):TEXT("天快黑时，倒下的树边常有大鱼炸水。"),698,Y+101,16,Mist);
  }
 }
 Text(P.OnTour()?TEXT("巡钓期间仅开放主湖。结算后可进山。"):P.Phase!=EFishingPhase::Ready?TEXT("收竿或放流后可出发。"):
  P.bUsingPad?TEXT("按下左摇杆切换跑步   /   X 对准路口   /   发现后可从地图直达"):
  TEXT("Shift 奔跑   /   F 转向下一段   /   发现后按 4 或 5 快速返回"),334,604,16,Mist);
 Button(TEXT("调整天气时段"),974,592,186,TEXT("settings"));
}

void FFieldUI::Menu(){
 if(P.MenuPage==0){Home();return;}
 HUD.DrawRect(Alpha(Ink,.5f),0,0,Canvas->SizeX,Canvas->SizeY);
 Box(60,42,1160,636,Alpha(Ink,.96f));
 Mark(106,88,.85f);
 const TCHAR* Pages[]={TEXT(""),TEXT("环境与设置"),TEXT("鱼获手册"),TEXT("操作指南"),TEXT("五饵图鉴"),TEXT("九竿巡钓"),TEXT("路亚工作室"),TEXT("林道地图")};
 Text(Pages[FMath::Clamp(P.MenuPage,0,7)],188,79,38);
 if(P.bUsingPad)Text(TEXT("十字键 / 左摇杆   选择        A   确认        B   返回"),784,97,16,Mint);
 else Text(TEXT("W I L D W A T E R     /     湖 湾 巡 钓"),868,100,15,Mint);
 Box(106,155,1054,1,Edge);
 Button(P.bUsingPad?TEXT("B    返回"):TEXT("返回    Esc"),106,592,192,TEXT("back"));
 switch(P.MenuPage){
 case 7:TrailMap();break;
 case 1:Settings();break;
 case 2:Journal();break;
 case 3:Guide();break;
 case 4:Collection();break;
 case 5:{
  Text(TEXT("九次抛投，三个钓点，每处只取最高分。"),106,184,25);
  Text(TEXT("拟饵入水扣一竿。三处都上鱼才计总分，之后可以提前结算，也可以继续冲纪录。"),106,232,17,Mist);
  const bool Ready=P.Phase==EFishingPhase::Ready;
  for(int32 I=0;I<3;++I){
   const float X=106+I*354;
   const int32 Best=Save.TourScores.IsValidIndex(I)?Save.TourScores[I]:0;
   Box(X,288,340,137,Wash);
   Text(FString::Printf(TEXT("0%d    /    %s"),I+1,*P.SpotLabel(I)),X+16,302,19,Mint);
   Text(P.SpotBrief(I),X+16,345,15,Mist);
   Text(Best>0?FString::Printf(TEXT("%d 分"),Best):TEXT("—"),X+16,376,24,Best?Gold:Mist);
  }
  if(P.OnTour()){
   Text(FString::Printf(TEXT("剩余 %d 竿    /    已完成 %d 处    /    当前 %d 分"),Save.TourCastsLeft,P.TourSpots(),P.TourTotal()),106,456,22,Gold);
  }else Text(P.TourResult.IsEmpty()?
   (P.bUsingPad?TEXT("收竿后打开菜单，向右选择主湖标点，自动装上推荐拟饵。"):TEXT("收竿后按 1、2、3 直达对应标点，自动装上推荐拟饵。")):
   P.TourResult,106,456,20,Gold);
  Text(FString::Printf(TEXT("巡钓纪录   %d 分"),Save.TourBest),106,514,17,Mist);
  if(!Ready)Text(TEXT("请先收竿或完成放流"),895,608,18,Gold);
  else Button(!P.OnTour()?TEXT("开始挑战"):P.TourSpots()==3?TEXT("结算并返回自由钓"):TEXT("放弃本次挑战"),880,592,280,TEXT("tour"),true);
  if(P.OnTour())Button(TEXT("继续巡钓"),574,592,250,TEXT("play"));
  break;
 }
 }
}
void FFieldUI::Cast(){
 const FCastPath Path=P.PredictCast(P.Charge);
 const FVector Landing=Path.Landing();
 float Low=0,High=0;
 const bool Valid=P.CanLandAt(Landing),InLine=P.AimBand(Low,High);
 const bool Accurate=InLine && P.Charge>=Low && P.Charge<=High;
 const bool Rise=P.FeedingActive();
 float GoldLow=0,GoldHigh=0;
 const bool InGold=Rise && P.AimBandAt(P.FeedingTarget(),FLureFeeding::Radius,GoldLow,GoldHigh);
 const bool OverRise=Valid && Rise && P.FeedingQuality(Landing)>0;
 const Color C=Valid?(OverRise?Gold:Accurate?Mint:Paper):Warning;
 auto Screen=[&](const FVector& Point,FVector2D& Out){
  if(!PC->ProjectWorldLocationToScreen(Point,Out))return false;
  Out=(Out-FVector2D(Left,Top))/Scale;
  return Out.X>5 && Out.Y>5 && Out.X<1275 && Out.Y<715;
 };
 // The fixed marker and the optional feeding lane use the same cast physics.
 if(Rise){
  FVector2D Water,Target;
  if(Screen(P.Feeding.Position,Water) && Screen(P.FeedingTarget(),Target)){
   Line(Water.X,Water.Y,Target.X,Target.Y,Gold,1.5f);
   Ring(Target.X,Target.Y,12,5,Gold,2);
   Ring(Water.X,Water.Y,6,3,Gold,1);
  }
 }
 // Project the actual target circle into the water plane.
 for(int32 I=0;I<64;++I){
  auto Rim=[&](int32 N){
   const float Angle=N*PI/32;
   return P.TargetWater()+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*P.TargetRadius;
  };
  FVector2D A,B;
  if(Screen(Rim(I),A) && Screen(Rim(I+1),B))Line(A.X,A.Y,B.X,B.Y,Alpha(Mint,.84f),2);
 }
 FVector2D Pos;
 if(Screen(Landing,Pos)){
  Ring(Pos.X,Pos.Y,17,6,Ink,4);Ring(Pos.X,Pos.Y,17,6,C,2);
  Line(Pos.X,Pos.Y-22,Pos.X,Pos.Y-4,C,2);
  Box(Pos.X-45,Pos.Y-56,90,28,Glass);
  Text(FString::Printf(TEXT("%.1f m"),FVector::Dist2D(P.GetActorLocation(),Landing)*.01),Pos.X,Pos.Y-53,16,C,true);
 }
 TGuardValue<float> Origin(Left,Left+(P.UsingThirdPerson()?132:0)*Scale);
 Panel(438,537,404,110,C);
 Text(!Valid?TEXT("落点在岸上"):OverRise?(P.bUsingPad?TEXT("松开 RT  ·  追水花"):TEXT("松开左键  ·  追水花")):P.bUsingPad?(Accurate?TEXT("松开 RT  ·  精准抛投"):TEXT("松开 RT 抛投")):Accurate?TEXT("松开左键  ·  精准抛投"):TEXT("松开左键抛投"),458,549,21,C);
 Text(FString::Printf(TEXT("%.0f%%"),100*P.Charge),760,552,17,C);
 Box(458,590,364,9,Edge);
 if(InLine)Box(458+364*Low,590,364*(High-Low),9,Mint);
 if(InGold)Box(458+364*GoldLow,588,364*(GoldHigh-GoldLow),13,Gold);
 Box(456+364*P.Charge,584,4,21,Paper);
 Text(InGold?TEXT("金色区间抛过水花   /   沿鱼群收回"):P.bUsingPad?(InLine?TEXT("绿色区间为标点    /    B 取消"):TEXT("右摇杆微调方向    /    B 取消")):InLine?TEXT("绿色区间为标点    /    R 取消"):TEXT("目标偏离方向    /    可左右瞄准    /    R 取消"),458,614,15,Mist);
}
void FFieldUI::Fight(){
 const FFishingFight& F=P.Fight;
 const bool Assist=Save.bFishingAssist;
 const bool Recover=F.Move==EFightMove::Recover;
 const Color C=F.Tension>.92f?Warning:F.Tension<.25f?Gold:Mint;
 const float Y=Assist?435:485;
 TGuardValue<float> Origin(Left,Left+(P.UsingThirdPerson()?799:0)*Scale);
 Panel(28,Y,425,693-Y,C);
 Text(F.MoveName(),48,Y+14,26,Recover?Mint:Gold);
 const TCHAR* Motion=F.LineSpeed>.04f?TEXT("出线"):F.LineSpeed<-.04f?TEXT("收回"):TEXT("稳线");
 Text(FString::Printf(TEXT("%s  %.1f m/s    /    %.1f m"),Motion,FMath::Abs(F.LineSpeed),F.Distance),234,Y+21,16);
 Text(FString::Printf(TEXT("张力  %.0f%%"),100*F.Tension),48,Y+59,16,C);
 Text(FString::Printf(TEXT("泄力 %.0f%%   ·   线况 %.0f%%"),100*P.Drag,100*F.LineCondition),268,Y+59,15,Mist);
 Box(48,Y+90,382,8,Edge);Box(48+382*.28f,Y+90,382*.60f,8,Color(.05f,.38f,.24f));
 Box(48+382*.88f,Y+90,382*.12f,8,Color(.49f,.091f,.035f));
 Box(46+382*FMath::Clamp(F.Tension,0.f,1.f),Y+85,4,18,Paper);
 FString Feedback;
 if(Assist || F.bFinalBurst || F.CoverRisk>0)Feedback=F.Instruction();
 else if(F.Tension>.92f)Feedback=TEXT("线快绷断了，松开右键或调松泄力");
 else if(F.Tension<.2f)Feedback=TEXT("鱼线松了，轻收几圈");
 else if(F.bCountering)Feedback=TEXT("反压有效，保持竿弯");
 else if(Recover || F.Energy<.12f)Feedback=TEXT("拉力减弱，趁现在收线");
 else Feedback=TEXT("出线时松手，向拉力反方向压竿");
 const bool Fast=F.PumpRemaining>0;
 const bool Window=F.PumpAvailable() && F.CoverRisk<=0 && F.Tension<=.92f;
 const bool Go=Window && P.IsReeling() && F.CanPump();
 if(Fast){
  Feedback=FString::Printf(TEXT("扬竿快收   × %d     /     保持收线"),F.PumpCount);
  Bar(48,Y+141,382,F.PumpRemaining/FFishingFight::PumpDuration,Gold,3);
 }else if(Window){
  if(!P.IsReeling())Feedback=P.bUsingPad?TEXT("回气了，按住 RT 收线"):TEXT("回气了，按住右键收线");
  else if(Go)Feedback=P.bUsingPad?TEXT("按 A 扬竿快收！    继续按住 RT"):TEXT("按空格扬竿快收！    继续按住右键");
  else if(F.MoveTime<F.PumpOpenTime())Feedback=TEXT("保持收线，等指针进入金色区间");
  else Feedback=TEXT("保持收线，张力稳在绿色区间");
  const float End=F.PumpCloseTime()+.18f;
  Box(48,Y+140,382,4,Edge);
  Box(48+382*F.PumpOpenTime()/End,Y+140,382*(F.PumpCloseTime()-F.PumpOpenTime())/End,4,Gold);
  Box(46+382*F.MoveTime/End,Y+136,4,12,Paper);
 }
 Text(P.ControlHint(Feedback),48,Y+111,17,Go||Fast?Gold:C);
 if(Assist){
  Text(FString::Printf(TEXT("鱼体力  %.0f%%    /    挂钩  %.0f%%    /    控鱼  %.0f%%"),F.Energy*100,F.HookSecurity*100,100*F.CleanSeconds/FMath::Max(.01f,F.Time)),48,Y+149,16);
  Bar(48,Y+178,382,F.Energy,Gold);
 }
 Text(P.bUsingPad?TEXT("左摇杆 侧压 / 抬竿 / 压低       RT 收线"):TEXT("A D 侧压     W 抬竿     S 压低     右键 收线"),48,631,16);
 Text(P.bUsingPad?TEXT("LB 调松    RB 调紧    /    急冲时松开 RT"):TEXT("滚轮调泄力    /    松开收线应对急冲"),48,660,15,Mist);
}
void FFieldUI::Catch(){
 const FCatchRecord* R=Save.Journal.IsEmpty()?nullptr:&Save.Journal[0];
 if(!R)return;
 if(P.bObserve){
  Panel(28,28,300,78);
  Text(P.LastCatch,46,39,17,Mint);
  Text(P.bUsingPad?TEXT("右摇杆转动   X 留影   RS 返回   B 放流"):TEXT("方向键 转动   P 留影   V 返回   R 放流"),46,73,15);
  return;
 }
 Panel(28,145,396,395,P.bTrophy?Gold:Mint);
 Text(R->LegendId>=0?TEXT("传说鱼入册"):P.bTrophy?TEXT("奖杯鱼"):P.bNewSpecies?TEXT("发现新鱼种"):P.bPersonalBest?TEXT("个人纪录刷新"):TEXT("鱼获已入册"),50,163,17,Gold);
 Text(P.CatchGrade,339,160,22,Mint);
 Text(R->LegendId>=0?P.LegendName(R->LegendId):R->Species,49,200,36);
 Text(FString::Printf(TEXT("%.2f kg     /     %.0f cm     /     %s"),R->Weight,R->Length,*R->Lure),50,257,19,Mint);
 Box(50,296,350,1,Edge);
 Text(FString::Printf(TEXT("刺鱼 %.0f%%    控鱼 %.0f%%    搏鱼 %.1f 秒"),P.HookQuality*100,R->ControlQuality*100,R->FightSeconds),50,310,16,Mist);
 Text(FString::Printf(TEXT("%d 分     +%d XP"),P.CatchScore,P.CatchXP),50,345,22);
 Text(FString::Printf(TEXT("工坊点 +%d"),2+int32(P.bTrophy)+(P.bNewRiseMark?3:0)+(P.bNewGiant?6:0)),307,350,17,Gold);
 if(R->bFeedingCast || R->PumpCount>0){
  Panel(28,551,396,81,P.bNewRiseMark?Gold:Mint);
  const int32 Count=int32(FMath::CountBits(uint32(Save.RiseMarks&31)));
  Text(P.bNewRiseMark?FString::Printf(TEXT("追水花   %d / 5   ·   首次完成   +3 工坊点"),Count):
       R->bFeedingCast?TEXT("追水花   /   命中觅食区"):TEXT("扬竿快收"),48,560,17,P.bNewRiseMark?Gold:Mint);
  Text(R->PumpCount<=0?TEXT("下次试试在鱼回气时扬竿快收"):
       FString::Printf(TEXT("快收 %d 次   /   %s"),R->PumpCount,(P.OnTour() || !P.TourResult.IsEmpty())?TEXT("巡钓不加分"):*FString::Printf(TEXT("技巧 +%d 分，已计入总分"),FMath::Min(3,R->PumpCount)*20)),48,593,15,Mist);
 }
 if(P.MilestoneXP)Text(FString::Printf(TEXT("目标    %s   +%d XP"),*P.MilestoneText,P.MilestoneXP),50,390,16,Gold);
 if(P.CollectionXP)Text(FString::Printf(TEXT("图鉴    %s   +%d XP"),*P.CollectionText,P.CollectionXP),50,420,16,Mint);
 if(P.bNewGiant)Text(TEXT("首次钓获夜巡者   /   已含额外 6 工坊点"),50,451,16,Gold);
 else if(!P.NoteReward.IsEmpty())Text(P.NoteReward,50,451,16,Gold);
 else if(!P.TourResult.IsEmpty() && !P.OnTour())Text(P.TourResult,50,451,16,Gold);
 else if(P.CastQuality()>0)Text(FString::Printf(TEXT("精准抛投    +%d 分"),FMath::RoundToInt(P.CastQuality()*60)),50,451,16,Mist);
 Box(50,485,350,1,Edge);
 Text(P.bUsingPad?TEXT("右摇杆转动   X 留影   RS 近看   B 放流"):TEXT("方向键 转动   P 留影   V 近看   R 放流"),50,499,16);
}

void FFieldUI::Play(){
 const EFishingPhase Phase=P.Phase;
 const bool Ready=Phase==EFishingPhase::Ready,Retrieving=Phase==EFishingPhase::Retrieving;
 const bool Fighting=Phase==EFishingPhase::Fighting;
 const bool Prompt=Phase==EFishingPhase::Bite || Phase==EFishingPhase::Landing;
 if(Phase==EFishingPhase::Releasing){
  Box(500,609,280,50,Glass);Text(TEXT("放流中"),640,620,20,Mint,true);return;
 }
 if(Phase==EFishingPhase::Landed){Catch();return;}
 Panel(28,26,247,76);
 Text(P.AtBank()?P.SpotName():TEXT("林间小径"),46,34,22);
 Text(P.bUsingPad?TEXT("Y 视角   Menu 菜单"):TEXT("C 视角   Esc 菜单"),158,40,13,Mist);
 Text(P.WeatherName()+TEXT("  /  ")+P.TimeName(),46,69,15,Mist);
 if(Ready && !P.OnTour()){
  Box(28,106,247,Save.bNaturalCycle?60:34,Glass);
  Text(P.AtBank() && !P.Tracking?P.WaterReport(P.Spot):P.FishBrief(),45,112,15,Mint);
  if(Save.bNaturalCycle)Text(P.NextPeriodHint(),45,139,14,Mist);
 }else if(Ready && Save.bNaturalCycle){
  Box(28,106,247,33,Glass);
  Text(P.NextPeriodHint(),45,112,14,Mint);
 }
 if(P.OnTour()){
  Panel(938,26,314,88,Gold);
  Text(FString::Printf(TEXT("九竿巡钓    /    余 %d 竿    /    %d 分"),Save.TourCastsLeft,P.TourTotal()),955,37,17,Gold);
  for(int32 I=0;I<3;++I){
   const bool Done=Save.TourScores.IsValidIndex(I) && Save.TourScores[I]>0;
   const float X=956+I*96;
   Text(P.SpotLabel(I),X,69,15,Done?Mint:Mist);
   Box(X,97,82,3,Done?Mint:P.Spot==I?Gold:Edge);
  }
 }else if(Ready){
  Panel(938,26,314,76,Gold);
  const FString Tracked=P.NoteHint();
  if(Tracked.IsEmpty()){
   Box(938,106,314,34,Glass);
   Text(P.FishBrief(),957,112,15,P.GiantWeather()?Gold:Mint);
  }
  Text(Tracked.IsEmpty()?P.ProgressTitle():Tracked,957,36,16,Gold);
  Text((P.bUsingPad?FString::Printf(TEXT("图鉴 %d/20    /    鱼获 %d 尾"),Save.PairBests.Num(),P.Catches):FString::Printf(TEXT("G  图鉴 %d/20    /    J  鱼获 %d 尾"),Save.PairBests.Num(),P.Catches)),957,65,15,Mist);
  float Progress=P.ProgressFraction();
  if(!Tracked.IsEmpty()){
   Progress=Save.PinnedNote==0?FMath::CountBits(uint32(Save.MainLakeTargets&7))/3.f:
            Save.PinnedNote==5?FMath::CountBits(uint32(Save.LegendsCaught&3))*.5f:0.f;
  }
  if(Tracked.IsEmpty() || Progress>0)Bar(957,94,274,Progress,Gold,2);
 }
 if(P.EventLife>0 && !Prompt && (!Fighting || P.Fight.Time<1.5f || P.EventTitle.Contains(TEXT("挣开")) || P.Fight.bFinalBurst)){
  const float A=FMath::Min(1.f,P.EventLife/.22f);
  Box(398,34,484,77,Alpha(Ink,.84f*A));
  Text(P.EventTitle,640,41,22,Alpha(Mint,A),true);
  Text(P.ControlHint(P.EventDetail),640,77,15,Alpha(Paper,A),true);
 }
 if(Ready && (P.Tracking || !P.AtBank())){
  const float X=P.UsingThirdPerson()?812:28;
  Panel(X,577,440,115,P.Tracking==4?Color(.19f,.64f,1.f):Gold);
  Text(P.Tracking?P.TrailHint():TEXT("小径在前方分岔"),X+19,590,19,Paper);
  Text(P.bUsingPad?TEXT("左摇杆 移动    LS 切换跑步    X 对准路口"):TEXT("WASD 移动   /   Shift 奔跑   /   F 对准路口"),X+19,630,16,Mint);
  Text(P.bUsingPad?TEXT("View 地图     B 取消路线     Menu 菜单"):TEXT("M 地图    4 橙色林道    5 蓝色林道    B 工作室"),X+19,662,15,Mist);
  return;
 }
 if(Ready && !P.FreeLook() && P.FeedingActive()){
  FVector2D At;
  if(PC->ProjectWorldLocationToScreen(P.Feeding.Position,At)){
   At=(At-FVector2D(Left,Top))/Scale;
   if(At.X>92 && At.X<1188 && At.Y>195 && At.Y<512){
    const float X=At.X,Y=At.Y;
    Box(X-79,Y-65,158,28,Alpha(Ink,.77f));
    Text(FString::Printf(TEXT("追水花   %.0f m   %.0f s"),FVector::Dist2D(P.GetActorLocation(),P.FeedingTarget())*.01,FMath::CeilToFloat(P.FeedingSeconds())),X,Y-62,15,Gold,true);
    Line(X-6,Y-27,X,Y-21,Gold,2);Line(X,Y-21,X+6,Y-27,Gold,2);
   }
  }
 }
 if(Ready || Retrieving){
  const float Y=Retrieving?523:531;
  TGuardValue<float> Origin(Left,Left+(P.UsingThirdPerson()?786:0)*Scale);
  Panel(28,Y,438,693-Y);
  Text(P.LureName(),48,Y+12,22,Mint);
  Text(P.SpeedLabel()+FString::Printf(TEXT("  %.1f m/s"),P.RetrieveSpeed()*.01f),309,Y+17,16,Mist);
  if(Ready){
   if(P.UsingThirdPerson())Text(P.bUsingPad?TEXT("按住 LT 环看，LB / RB 调整远近"):TEXT("左 Alt 环看，滚轮变焦    /    H 隐藏界面"),48,Y-36,16,Paper);
   const bool Rise=P.FeedingActive();
   const bool Giant=P.GiantWeather() && P.Spot==2;
   Text(Rise?P.FeedingHint():Giant?TEXT("夜巡者   /   抛到 28 m，亮片沉约 2 秒再快收"):P.HabitatHint(),48,Y+56,16,Rise||Giant?Gold:Paper);
   Text(P.bUsingPad?TEXT("RT 蓄力抛投    X 对准    十字键左右换饵"):TEXT("左键 蓄力抛投     F 对准标点     Tab 换饵"),48,Y+94,17);
   Text(P.bUsingPad?TEXT("View 地图    LS 切换跑步    Menu 配装与手记"):TEXT("M 地图    B 工作室    N 手记    1–3 主湖    4 / 5 林道"),48,Y+128,15,Mist);
  }else{
   const float Bed=FMath::Max(0.f,-Cove::Height(P.LurePosition.X,P.LurePosition.Y)/100);
   FString Status=P.IsReeling()?P.SpeedLabel():FString::Printf(TEXT("停 %.1f s"),P.PauseAge());
   if(P.Snag.bStuck)Status=TEXT("挂底");
   else if(P.TwitchAge()<.38f)Status=TEXT("轻抽");
   else if(P.Depth>=Bed-.09f)Status=TEXT("触底");
   Text(FString::Printf(TEXT("距离 %.1f m     饵深 %.1f m     %s"),P.DistanceMetres(),P.Depth,*Status),48,Y+52,17);
   Bar(48,Y+84,395,P.Depth/FMath::Max(.1f,Bed),Mint,3);
   Text(P.ControlHint(P.CadenceHint()),48,Y+97,16,Mint);
   Text(P.bUsingPad?TEXT("RT 收线    A 抽饵 / 刺鱼    上下调速    B 收竿"):TEXT("右键 收线    空格 抽饵 / 刺鱼    Q / E 调速    R 收竿"),48,Y+135,15,Mist);
   if(Save.bFishingAssist){
    Box(28,468,438,48,Glass);
    Text(P.FishStatus(),48,480,16,Gold);
    Text(P.bUsingPad?TEXT("RS 观察"):TEXT("V 观察"),396,483,13,Mist);
   }
  }
 }
 if(Phase==EFishingPhase::Charging){Cast();return;}
 if(Prompt){
  const bool Bite=Phase==EFishingPhase::Bite;
  const bool Timing=Bite && Save.bFishingAssist;
  const float Progress=Bite?P.BiteProgress():P.LandingProgress();
  const Color C=Progress>.8f && (!Bite||Timing)?Warning:Gold;
  const bool Sweet=Progress>=.36f && Progress<=.50f;
  const float H=Timing?132:94;
  Panel(469,150,342,H,C);
  Text(P.bUsingPad?(Bite?TEXT("咬口    /    A 刺鱼"):TEXT("到岸    /    A 抄鱼")):Bite?TEXT("咬口    /    空格刺鱼"):TEXT("到岸    /    空格抄鱼"),640,164,26,C,true);
  if(Timing){
   Text(Sweet?TEXT("现在刺鱼！"):Progress<.36f?TEXT("等指针进入亮区"):TEXT("立即刺鱼，别让它吐饵"),640,211,16,Paper,true);
   Box(492,253,296,8,Edge);Box(492+296*.36f,253,296*.14f,8,Mint);Box(491+296*Progress,247,3,20,Paper);
  }else if(Bite)Text(TEXT("第二下顿口时挂钩更稳"),640,208,16,Paper,true);
  else{
   Text(FString::Printf(TEXT("还剩 %.1f 秒"),4*(1-Progress)),640,207,16,Paper,true);
   Bar(469,240,342,1-Progress,C,4);
  }
 }
 if(Fighting)Fight();
 if(!P.bObserve && (Ready||Retrieving)){
  FVector2D Cross(640,360);
  if(P.FreeLook())return;
  if(P.UsingThirdPerson()){
   FVector2D Pixel;
   if(!PC->ProjectWorldLocationToScreen(P.PredictCast(.35f).Landing(),Pixel))return;
   Cross=(Pixel-FVector2D(Left,Top))/Scale;
  }
  Ring(Cross.X,Cross.Y,6,6,Alpha(Ink,.7f),3);
  Ring(Cross.X,Cross.Y,6,6,Alpha(Paper,.85f),1.5f);Box(Cross.X-1,Cross.Y-1,2,2,Paper);
 }
}
} // namespace ShoreUI

void ALureHUD::DrawHUD(){
 Super::DrawHUD();
 auto* P=Cast<ALurePawn>(GetOwningPawn());
 if(P && P->bTakingPhoto)return;
 auto* PC=GetOwningPlayerController();
 if(!P || !P->SaveData || !PC || !Canvas || !Canvas->SizeX || !Canvas->SizeY)return;
 if(!ChineseFont){
  ChineseFont=NewObject<UFont>(this);ChineseFont->FontCacheType=EFontCacheType::Runtime;ChineseFont->LegacyFontSize=20;
  ChineseFont->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.Add(FTypefaceEntry(TEXT("Regular"),FPaths::ProjectContentDir()/TEXT("UI/Chinese.ttf"),EFontHinting::Default,EFontLoadingPolicy::LazyLoad));
 }
 ShoreUI::FFieldUI UI(*this,Canvas,ChineseFont,PC,*P);
 if(P->bMenuOpen && P->MenuPage==8)DrawFieldNotes(*P);
 else if(P->bMenuOpen && P->MenuPage==6)DrawWorkshop(*P);
 else if(P->bMenuOpen)UI.Menu();else if(!P->bCleanView)UI.Play();
 if(P->PhotoLife>0 && !P->bMenuOpen){
  UI.Panel(396,34,488,52);
  UI.Text(P->ControlHint(P->PhotoNotice),640,47,17,ShoreUI::Mint,true);
 }
 if(!P->SaveWarning.IsEmpty()){
  UI.Box(358,1,564,29,ShoreUI::Ink);
  UI.Text(P->SaveWarning,640,4,15,ShoreUI::Warning,true);
 }
 if(!P->bMenuOpen)return;
 // Commit a single selection after drawing, even when pages overlap.
 if(UI.Action==TEXT("perspective"))P->TogglePerspective();
 else if(UI.Action==TEXT("journal-prev") || UI.Action==TEXT("journal-next")){
  const int32 Last=FMath::Max(0,(P->SaveData->Journal.Num()-1)/8);
  P->PadFocus=FMath::Clamp(P->PadFocus+(UI.Action==TEXT("journal-prev")?-1:1),0,Last);
 }
 else if(UI.Action==TEXT("tour-info"))P->MenuPage=5;
 else if(UI.Action==TEXT("tour"))P->ToggleTour();
 else if(!UI.Action.IsEmpty())P->MenuAction(UI.Action);
}
