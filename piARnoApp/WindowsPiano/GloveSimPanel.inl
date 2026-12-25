 void simulationPanel(float bottom){
  using namespace studio;
  auto& g=port.gate;
  const wchar_t* names[]={L"正常敲击",L"快速连敲",L"轻敲",L"重敲",L"悬空弯指",L"手腕移动",L"传感器抖动",L"手动 · 空格"};
  text(798,105,pointing()?L"食指鼠标":front&&cameraTap()?L"前置双摄 · 右食指":cameraTap()?L"主摄敲桌   /   食指":followSingle?L"虚拟手套   /   食指   ·   100 Hz":L"虚拟手套   /   右食指   ·   100 Hz",18,studio::white,0);
  if(front&&cameraTap()){
   bool used=metricOn()&&metric.fresh(engine.now);
   const wchar_t* fusion=!surface.ready?L"双目坐标：等待双摄贴桌校准":
    metric.tried&&!metric.valid?L"双目坐标：两路标定不一致，请重做双摄贴桌":
    used?L"双目坐标：已用于选键":metricOn()?L"双目坐标：等待配对，当前按单摄桌面位置":
    L"双目坐标：仅记录，未用于选键";
   text(798,127,fusion,14,used?green:muted,0,430);
  }
  button(TestStart,1060,105,191,front&&!pointing()&&cameraTap()?(!frontLocated||!pairedDevices()?L"双摄贴桌（完成后引导）":surface.ready?L"引导测试 / 采集同步":L"引导测试（高度校准可后做）"):L"引导测试",false,true);
  text(1380,105,L"触发 "+to_wstring(g.hits)+L" 次",17,green,1);
  button(TapMode,798,147,183,L"摄像头敲桌",cameraTap());
  button(SimFirst+glove::Simulator::Manual,991,147,180,L"手动 · 空格",directMode()&&!cameraTap());
  if(cameraTap()){
   button(SimFirst,1181,147,198,L"模拟信号");
   int key=visionKey(clockMs());
   text(798,198,front&&!pointing()&&!frontLocated?L"正在寻找两路画面中的桌沿":pointing()&&!sim.held?L"移动蓝点，敲桌弹奏":tapHint(),23,green,0,580);
   wstring pointerHint=front&&!pointing()&&!frontLocated?L"请抬高镜头并向下倾斜，露出桌沿和完整桌面":
    pointing()&&surface.ready?(L"二维桌面鼠标 · 食指落桌点击"):
    key<0?indexStatus(clockMs()):L"当前选键   "+wide(pitch(key))+L"     ·     只抬食指，手掌保持放松";
   text(798,237,pointerHint,16,studio::white,0,580);
   if(bottom>375){
    box(798,266,580,8,4,ground);
    float lift=std::clamp(tap.level,0.f,1.f);
    if(lift>0)box(798,266,580*lift,8,4,green);
   }
   bool paired=clockMs()-pairedAt<1200;
   text(798,bottom-57,pointing()?L"左右移动选音 · 前伸选黑键 · 敲桌按下，抬指松开":front&&!surface.ready?(frontLocated?L"琴区已定位 · 点双摄贴桌校准触桌高度":L"也可点调整琴区，手动标出桌面范围"):paired?L"本次敲击有副摄动作佐证":sideReturn.count>=3?
        L"副摄辅助中    ·    主摄选键，敲桌发声":L"主摄独立识别    ·    敲桌发声，抬起停音",15,paired?green:muted,0,580);
   button(SimReset,798,bottom,146,L"重新学触桌");
  }else{
  for(int i=0;i<7;i++)button(SimFirst+i,798+148*(i%4),189+40*(i/4),138,names[i],sim.pattern==i);
  const float top=254,base=bottom-83;
  if(base>top+12){
   box(798,top,582,base-top,5,0x081728);
   auto at=[&](int v){return base-(base-top)*v/100;};
   for(int a:{g.threshold-20,g.threshold})box(798,at(a),582,1,0,a==g.threshold?0xffbd63:0x547598);
   float prev=at(sim.history[sim.cursor]);
   for(int i=0;i<200;i++){
    float cur=at(sim.history[(sim.cursor+i)%200]);
    box(798+2.9f*i,min(prev,cur),3,abs(cur-prev)+2,0,green);
    prev=cur;
   }
  }
  if(directMode()){
   text(798,bottom-60,L"空格 "+to_wstring(pressId)+L" 次    "+(spaceStatus.empty()?L"选中琴键后按空格":spaceStatus),16,studio::white,0,575);
  }else{
  text(798,bottom-60,L"行程 "+to_wstring(g.level)+L"%     触发 "+to_wstring(g.threshold)+L"%     松开 "+to_wstring(g.threshold-20)+L"%",15,studio::white,0);
  button(ThresholdDown,1250,bottom-56,58,L"−");button(ThresholdUp,1320,bottom-56,58,L"+");
  }
  button(SimReset,798,bottom,146,L"重新模拟");
  }
  if(trace.is_open()&&trace)text(1199,bottom,L"记录中",14,green);
  else button(RecordTrace,1140,bottom,124,trace.is_open()?L"写入失败":L"开始记录");

 }
