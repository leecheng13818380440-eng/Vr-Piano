#pragma once
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <thread>
#include <mutex>
#pragma comment(lib,"mfplat")
#pragma comment(lib,"mf")
#pragma comment(lib,"mfreadwrite")
#pragma comment(lib,"mfuuid")
using Microsoft::WRL::ComPtr;
struct Camera {
 using Grid=array<float,44*21*2>;
 Grid grid{};
 atomic<int> state{0}; // off, starting, finding, locked, error
 atomic<bool> stop{false};
 mutex lock;
 thread worker;
 vector<unsigned char> pixels;
 UINT w=0,h=0;
 GLuint tex=0;
 bool dirty=false;
 // Derive a neutral point from the white fronts, never from the entire room.
 // The detector continues to see the original, unmodified sensor data.
 struct KeyImage {
  int gain[3]={256,256,256};
  bool ready=false;
  vector<BYTE> mask;
  void balance(const vector<BYTE>& image,int width,int height,const Grid& mesh){
   vector<int> samples[3];
   for(int row:{9,10,11})for(int k=1;k<42;k++){
    int i=2*(44*row+k);
    int x=int(width*(1-(mesh[i]+mesh[i+2])*.5f));
    int y=int(height*(1-(mesh[i+1]+mesh[i+3])*.5f));
    if(x<0||x>=width||y<0||y>=height)continue;
    const auto* q=image.data()+4*(y*width+x);
    if(q[1]<90||q[2]<48||q[0]<60)continue;
    for(int c=0;c<3;c++)samples[c].push_back(q[c]);
   }
   if(samples[0].size()<24)return;
   int base[3];
   for(int c=0;c<3;c++){
    auto& v=samples[c];sort(v.begin(),v.end());base[c]=v[v.size()*3/5];
   }
   int white=std::clamp(base[1]+16,155,229);
   for(int c=0;c<3;c++){
    int target=std::clamp(white*256/base[c],178,448);
    gain[c]=ready?(gain[c]*15+target+8)/16:target;
   }
   ready=true;
  }
  static BYTE opacity(int r,int g,int b){
   // Soft chroma thresholds suppress neutral white keys and dark key edges.
   int warmth=min((r-g)*8,(r-b)*6);
   return BYTE(std::clamp(min({warmth-30,(r-25)*9,(g-12)*14,(g-b+28)*10}),0,255));
  }
  void process(vector<BYTE>& image,int width,int height,const Grid& mesh){
   balance(image,width,height,mesh);
   int lo=height,hi=0;
   for(size_t i=1;i<mesh.size();i+=2){
    int y=int((1-mesh[i])*height);
    lo=min(lo,y-4);hi=max(hi,y+5);
   }
   lo=max(0,lo);hi=min(height,hi);
   mask.resize(width*height);
   for(int y=lo;y<hi;y++)for(int x=0;x<width;x++){
    int index=y*width+x;auto* q=image.data()+4*index;
    int b=(q[0]*gain[0])>>8,g=(q[1]*gain[1])>>8,r=(q[2]*gain[2])>>8;
    mask[index]=opacity(r,g,b);
    if(x>0&&x+1<width&&y>lo&&y+1<hi){
     // Previous pixels keep original luminance in alpha until the second pass.
     int detail=4*q[1]-q[-1]-q[5]-q[3-width*4]-q[1+width*4];
     int lift=std::clamp(detail/12,-9,9);
     r=max(0,r+lift);g=max(0,g+lift);b=max(0,b+lift);
    }
    q[3]=q[1];
    q[0]=BYTE(min(255,b));q[1]=BYTE(min(255,g));q[2]=BYTE(min(255,r));
   }
   // Feather the matte separately so it does not accentuate image noise.
   for(int y=lo;y<hi;y++)for(int x=0;x<width;x++){
    if(y==lo||y==hi-1||x==0||x==width-1){image[4*(y*width+x)+3]=0;continue;}
    int i=y*width+x;auto* q=image.data()+i*4;
    int sum=mask[i]*4+mask[i-1]+mask[i+1]+mask[i-width]+mask[i+width];
    q[3]=BYTE(sum/8);
   }
  }
 };
 static bool consistent(const Grid& a,const Grid& b){
  // Compare projected key centers at the roots, tips and white front.
  int close=0;
  for(int row:{0,7,12})for(int k=1;k<=42;k++){
   int i=2*(44*row+k);
   if(abs(a[i]-b[i])*640<3.2f&&abs(a[i+1]-b[i+1])*360<3.5f)++close;
  }
  return close>=112;
 }
 bool detect(const vector<unsigned char>& gray){
  SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
  HANDLE in=nullptr,out=nullptr,writer=nullptr,reader=nullptr;
  auto cleanup=[&]{for(auto h:{in,out,writer,reader})if(h)CloseHandle(h);};
  if(!CreatePipe(&in,&writer,&sa,262144)||!CreatePipe(&reader,&out,&sa,16384)){cleanup();return false;}
  SetHandleInformation(writer,HANDLE_FLAG_INHERIT,0);
  SetHandleInformation(reader,HANDLE_FLAG_INHERIT,0);
  STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;
  si.hStdInput=in;si.hStdOutput=out;si.hStdError=out;
  PROCESS_INFORMATION pi{};
  wstring cmd=L"node.exe \""+(root/"PianoDetector.cjs").wstring()+L"\"";
  if(!CreateProcessW(nullptr,cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){cleanup();return false;}
  CloseHandle(in);in=nullptr;CloseHandle(out);out=nullptr;
  DWORD count=0;WriteFile(writer,gray.data(),DWORD(gray.size()),&count,nullptr);
  CloseHandle(writer);writer=nullptr;
  if(WaitForSingleObject(pi.hProcess,5000)!=WAIT_OBJECT_0)TerminateProcess(pi.hProcess,2);
  DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);
  CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
  Grid coords{};
  bool ok=!code&&ReadFile(reader,coords.data(),sizeof coords,&count,nullptr)&&count==sizeof coords;
  cleanup();
  if(ok)grid=coords;
  return ok;
 }
 void stream(){
  auto check=[](HRESULT hr){if(FAILED(hr))throw runtime_error("camera");};
  ComPtr<IMFAttributes> attrs;
  check(MFCreateAttributes(&attrs,2));
  attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
  IMFActivate** devs=nullptr;UINT32 n=0;check(MFEnumDeviceSources(attrs.Get(),&devs,&n));
  ComPtr<IMFActivate> device;
  for(UINT i=0;i<n;i++){
   WCHAR name[256]{};
   devs[i]->GetString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME,name,256,nullptr);
   if(wcsstr(_wcslwr(name),L"icspring"))device=devs[i];
   devs[i]->Release();
  }
  CoTaskMemFree(devs);if(!device)throw runtime_error("icspring");
  ComPtr<IMFMediaSource> src;check(device->ActivateObject(IID_PPV_ARGS(&src)));
  struct Close{IMFMediaSource* s;~Close(){s->Shutdown();}} close{src.Get()};
  ComPtr<IMFSourceReader> rd;
  check(MFCreateAttributes(&attrs,1));attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE);
  check(MFCreateSourceReaderFromMediaSource(src.Get(),attrs.Get(),&rd));
  constexpr DWORD video=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
  ComPtr<IMFMediaType> fmt;check(MFCreateMediaType(&fmt));fmt->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video);
  fmt->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32);
  HRESULT result=E_FAIL;
  for(int width:{1280,1920,640}){
   MFSetAttributeSize(fmt.Get(),MF_MT_FRAME_SIZE,width,width*9/16);
   result=rd->SetCurrentMediaType(video,nullptr,fmt.Get());if(SUCCEEDED(result))break;
  }
  check(result);check(rd->GetCurrentMediaType(video,&fmt));
  UINT width,height;check(MFGetAttributeSize(fmt.Get(),MF_MT_FRAME_SIZE,&width,&height));
  if(width>4096||height>2160||width<640||height<360)throw runtime_error("size");
  vector<unsigned char> rgb(width*height*4),gray(640*360);
  KeyImage correction;
  int frames=0;Grid previous{};bool pending=false;
  while(!stop){
   DWORD flags=0;ComPtr<IMFSample> sample;
   check(rd->ReadSample(video,0,nullptr,&flags,nullptr,&sample));
   if(flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))throw runtime_error("stream");
   if(!sample)continue;
   ComPtr<IMFMediaBuffer> buf;check(sample->ConvertToContiguousBuffer(&buf));
   ComPtr<IMF2DBuffer> flat;BYTE* data;LONG pitch;
   if(SUCCEEDED(buf.As(&flat))){
    check(flat->Lock2D(&data,&pitch));
    for(UINT j=0;j<height;j++)memcpy(rgb.data()+j*width*4,data+static_cast<long long>(j)*pitch,width*4);
    flat->Unlock2D();
   }else{
    DWORD len;check(buf->Lock(&data,nullptr,&len));
    if(len!=rgb.size()){buf->Unlock();throw runtime_error("buffer");}
    LONG stride=LONG(MFGetAttributeUINT32(fmt.Get(),MF_MT_DEFAULT_STRIDE,UINT(-int(width*4))));
    for(UINT j=0;j<height;j++)memcpy(rgb.data()+j*width*4,data+(stride<0?height-1-j:j)*width*4,width*4);
    buf->Unlock();
   }
   bool acquired=false;
   if(state==1)state=2;
   if(state==2&&++frames%12==0){
    for(UINT j=0;j<360;j++)for(UINT i=0;i<640;i++){
     auto q=rgb.data()+4*((height-1-j*height/360)*width+width-1-i*width/640);
     gray[j*640+i]=(q[0]+2*q[1]+q[2])/4;
    }
    if(!detect(gray))pending=false;
    else if(pending&&consistent(previous,grid)){
     pending=false;correction.ready=false;acquired=true;
    }else{
     previous=grid;pending=true;
    }
   }
   if(acquired||state==3)correction.process(rgb,width,height,grid);
   lock_guard<mutex> guard(lock);w=width;h=height;pixels.swap(rgb);dirty=true;
   rgb.resize(width*height*4);
   if(acquired)state=3;
  }
 }
 void shutdown(){stop=true;if(worker.joinable())worker.join();state=0;}
 ~Camera(){shutdown();}
 void start(){
  shutdown();stop=false;state=1;
  worker=thread([this]{
   CoInitializeEx(nullptr,COINIT_MULTITHREADED);MFStartup(MF_VERSION);
   try{stream();}catch(...){state=4;}
   MFShutdown();CoUninitialize();
  });
 }
 bool draw(bool foreground=false){
  int mode=state;if(mode!=2&&mode!=3)return false;
  if(foreground&&mode!=3)return false;
  if(!tex)glGenTextures(1,&tex);
  glBindTexture(GL_TEXTURE_2D,tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
  if(!foreground){
   lock_guard<mutex> guard(lock);
   if(pixels.empty())return false;
   if(dirty){glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,0x80E1,GL_UNSIGNED_BYTE,pixels.data());dirty=false;}
  }
  if(!foreground)glDisable(GL_BLEND);
  glEnable(GL_TEXTURE_2D);
  for(int row=0;row<20;row++){
   glBegin(GL_TRIANGLE_STRIP);
   for(int i=0;i<=43;i++)for(int y=row;y<=row+1;y++){
    int k=2*(44*y+i);
    float shade=mode==3&&y>12?1.f-.072f*(y-12):1.f;
    glColor3f(shade,shade,shade);
    glTexCoord2f(1-(mode==3?grid[k]:i/43.f),1-(mode==3?grid[k+1]:y/20.f));
    glVertex2f(lane(28)-11.8f+i*23.6f,-136.f*y/12);
   }
   glEnd();
  }
  glDisable(GL_TEXTURE_2D);glEnable(GL_BLEND);return true;
 }
} camera;
