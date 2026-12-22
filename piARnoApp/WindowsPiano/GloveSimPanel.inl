 void simulationPanel(float bottom){
  using namespace studio;
  auto& g=port.gate;
  const wchar_t* names[]={L"正常敲击",L"快速连敲",L"轻敲",L"重敲",L"悬空弯指",L"手腕移动",L"传感器抖动",L"手动 · 空格"};
  text(798,105,followSingle?L"虚拟手套   /   食指   ·   100 Hz":L"虚拟手套   /   右食指   ·   100 Hz",18,studio::white,0);
  button(TestStart,1112,105,139,L"引导测试",false,true);
  text(1380,105,L"触发 "+to_wstring(g.hits)+L" 次",17,green,1);
  for(int i=0;i<8;i++)button(SimFirst+i,798+148*(i%4),147+46*(i/4),138,names[i],sim.pattern==i);
  const float top=222,base=bottom-83;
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
  if(manualMode()){
   text(798,bottom-60,L"空格 "+to_wstring(pressId)+L" 次    "+(spaceStatus.empty()?L"选中琴键后按空格":spaceStatus),16,studio::white,0,575);
  }else{
  text(798,bottom-60,L"行程 "+to_wstring(g.level)+L"%     触发 "+to_wstring(g.threshold)+L"%     松开 "+to_wstring(g.threshold-20)+L"%",15,studio::white,0);
  button(ThresholdDown,1250,bottom-56,58,L"−");button(ThresholdUp,1320,bottom-56,58,L"+");
  }
  button(SimReset,798,bottom,146,L"重新模拟");
  if(trace.is_open()&&trace)text(1199,bottom,L"记录中",14,green);
  else button(RecordTrace,1140,bottom,124,trace.is_open()?L"写入失败":L"开始记录");

 }
