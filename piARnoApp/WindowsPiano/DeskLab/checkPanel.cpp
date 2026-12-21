#include "main.cpp"
int main(){
 initWindow(GetModuleHandle(nullptr));
 auto& page=desk::mode;page.active=true;
 camera.state=2;page.live.status=1;
 auto test=[&](int id){SendMessage(host,WM_COMMAND,id,0);page.poll();page.renderPage();assert(!glGetError());};
 for(int height:{620,850}){
  SetWindowPos(host,nullptr,0,0,1220,height,SWP_NOACTIVATE|SWP_NOZORDER);
  test(desk::Visual);assert(!page.mic.device&&!page.engine.fixed&&!page.engine.requireSound);
  test(desk::Fusion);assert(page.debug&&page.engine.requireSound&&page.mic.device);
  Sleep(50);page.poll();assert(page.mic.signal.packets>0);
  test(desk::Pause);assert(!page.mic.device);test(desk::Pause);assert(page.mic.device);
  test(desk::Fixed);assert(page.engine.fixed&&!page.mic.device);
  test(desk::Debug);assert(!page.debug);test(desk::Debug);assert(page.debug);
  assert(count_if(studio::buttons.begin(),studio::buttons.end(),[](auto b){return b.id>=desk::KeyId;})==24);
  for(auto& b:studio::buttons)if(b.id<desk::KeyId){
    LPARAM xy=MAKELPARAM(int((b.x+b.w/2)*studio::unit),int((b.y+b.h/2)*studio::unit));
    assert(studio::hit(xy)==b.id);
  }
 }
 page.active=false;camera.state=0;
 puts("PASS Visual/Fusion/Fixed, microphone start/stop, pause, debug toggle, 24 keys and hit tests, two window sizes");
}
