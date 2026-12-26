#pragma once
#include <mfapi.h>
#include "DeskNV12.h"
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
#include "CameraTuning.h"
#include "CameraTiming.h"
struct Camera {
 CameraTuning tuning;
 using Grid=array<float,44*21*2>;
 Grid grid{},displayGrid{};
 // The key bed has two different planes. A finger spanning them must not
 // inherit the sideways step at the black lip. Both passes share this mesh.
 static float bedDepth(int row){
  return row<=7?7.55f*row/7:row<=12?8.03f+(row-8)*.9925f:float(row);
 }
 static void handMesh(const vector<BYTE>& image,int width,int height,const Grid& src,Grid& dest){
  dest=src;
  for(int k=1;k<43;k++){
   int lip=2*(44*7+k);
   int cx=int((1-src[lip])*width),cy=int((1-src[lip+1])*height);
   int dx=max(1,int((src[lip+2]-src[lip-2])*width/12));
   int dy=max(1,int(abs(src[lip+88+1]-src[lip+1])*height*.6f));
   int coverage=0;
   for(int y=-4;y<=4;y++)for(int x=-3;x<=3;x++){
    int u=cx+x*dx,v=cy+y*dy;
    if(u>=0&&u<width&&v>=0&&v<height)coverage+=image[4*(v*width+u)+3];
   }
   float blend=std::clamp((coverage/16065.f-.028f)*3.6f,0.f,1.f);
   if(blend==0)continue;
   // Interpolate between the rear and white face in camera coordinates.
   int start=2*k,end=start+88*12;
   float depth=src[end+1]-src[start+1];
   if(abs(depth)<.001f)continue;
   for(int row=1;row<12;row++){
    int i=start+88*row;
    // Fingers pass over the step between black and white keys. Sample
    // their vertical position continuously across the lip, too.
    float t=bedDepth(row)/12.f;
    dest[i+1]+=blend*(src[start+1]+depth*t-src[i+1]);
    float straight=src[start]+(src[end]-src[start])*t;
    dest[i]+=blend*(straight-src[i]);
   }
  }
 }
 atomic<int> state{0}; // off, starting, finding, locked, error
 atomic<bool> stop{false};
 mutex lock;
 thread worker;
 vector<unsigned char> pixels;
 UINT w=0,h=0;
 GLuint tex=0;
 bool dirty=false;
 // Desktop mode takes the latest unwarped frame, with no piano detector.
 bool raw=false;
 int selected=-1,deviceIndex=-1,deviceCount=0;
 wstring deviceName,deviceId,excludeId,preferredName;
 int64_t frameTime=0,arrivalTime=0;
 UINT nativeW=0,nativeH=0,formatCode=0;
 double formatRate=0;
 atomic<int> captureFps{0};
 // A synchronized stereo module is one device whose frame holds both views.
 // The right half is published here with the same time as the left half.
 Camera* twin=nullptr;
 atomic<bool> stereo{false};
 // Deliver native 720p from an ordinary webcam instead of the 2x2 average.
 bool nativeHD=false;
 // Auto-reset notification. No backlog when inference is slower than video.
 HANDLE frameReady=CreateEventW(nullptr,FALSE,FALSE,nullptr);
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
   // Preserve chroma contrast in the darker palm and wrist shadows.
   int gain=std::clamp(168-max({r,g,b}),0,96);
   int warmth=min((r-g)*8,(r-b)*6)*(128+gain)/128;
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
  // Right view of a stereo module, called on the capture thread of the left.
  void receive(vector<unsigned char>& image,UINT width,UINT height,int64_t time,int64_t arrival,int fps){
   {
    lock_guard<mutex> guard(lock);
    w=width;h=height;pixels.swap(image);dirty=true;frameTime=time;arrivalTime=arrival;
   }
   captureFps=fps;state=2;
   if(frameReady)SetEvent(frameReady);
  }
  void stream(bool highRate,bool preferHD=false){
  // Never leave the partner view looking alive after this device stops.
  struct Unpair{Camera* c;~Unpair(){if(c->stereo.exchange(false)&&c->twin)c->twin->state=0;}} unpair{this};
  auto check=[](HRESULT hr){if(FAILED(hr))throw runtime_error("camera");};
  ComPtr<IMFAttributes> attrs;
  check(MFCreateAttributes(&attrs,2));
  attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
  IMFActivate** devs=nullptr;UINT32 n=0;check(MFEnumDeviceSources(attrs.Get(),&devs,&n));
  ComPtr<IMFActivate> device;
  deviceCount=0;
  bool matchedPreference=false;
  for(UINT i=0;i<n;i++){
   WCHAR name[256]{};
   devs[i]->GetString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME,name,256,nullptr);
   wstring lower=name;bool dedicated=wcsstr(_wcslwr(lower.data()),L"icspring")!=nullptr;
   // Desktop pairing and switching must use the same filtered indices.
   if(raw&&(lower.find(L"integrated")!=wstring::npos||lower.find(L"built-in")!=wstring::npos||
      lower.find(L"internal camera")!=wstring::npos||lower.find(L"内置")!=wstring::npos)){
    devs[i]->Release();continue;
   }
   int slot=deviceCount++;
   // Identical front cameras share their display name. Pair by MF endpoint.
   WCHAR link[2048]{};
   wstring id=name;
   if(SUCCEEDED(devs[i]->GetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,link,2048,nullptr))&&*link)
    id=link;
   if(raw&&!excludeId.empty()&&id==excludeId){devs[i]->Release();continue;}
   bool preferred=!preferredName.empty()&&lower.find(preferredName)!=wstring::npos;
   if(raw?(selected>=0?slot==selected:(!device||(!matchedPreference&&(preferred||dedicated)))):dedicated){
    matchedPreference=preferred;
    device=devs[i];deviceIndex=slot;deviceName=name;deviceId=id;
   }
   devs[i]->Release();
  }
  CoTaskMemFree(devs);if(!device)throw runtime_error("icspring");
  ComPtr<IMFMediaSource> src;check(device->ActivateObject(IID_PPV_ARGS(&src)));
  struct Close{IMFMediaSource* s;~Close(){s->Shutdown();}} close{src.Get()};
  ComPtr<IMFSourceReader> rd;
  check(MFCreateAttributes(&attrs,1));attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE);
  if(raw)attrs->SetUINT32(MF_LOW_LATENCY,TRUE);
  check(MFCreateSourceReaderFromMediaSource(src.Get(),attrs.Get(),&rd));
  constexpr DWORD video=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
  ComPtr<IMFMediaType> fmt;check(MFCreateMediaType(&fmt));fmt->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video);
  fmt->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32);
  HRESULT result=E_FAIL;
  bool yuy=false,nv=false,wide=false,full=false;
  if(raw){
   // Prefer native 30+ Hz YUY2. Asking the RGB converter for 30 Hz can
   // silently select a webcam's slow 720p mode even when VGA is faster.
   ComPtr<IMFMediaType> best,fastType;
   ComPtr<IMFMediaType> pairType,hdType;
   int score=-1,pairScore=-1,hdScore=-1;
   for(DWORD i=0;i<256;i++){
    ComPtr<IMFMediaType> native;
    if(FAILED(rd->GetNativeMediaType(video,i,&native)))break;
    GUID subtype{};native->GetGUID(MF_MT_SUBTYPE,&subtype);
    UINT32 x=0,y=0,num=0,den=1;
    MFGetAttributeSize(native.Get(),MF_MT_FRAME_SIZE,&x,&y);
    MFGetAttributeRatio(native.Get(),MF_MT_FRAME_RATE,&num,&den);
    bool compressed=subtype==MFVideoFormat_MJPG;
    if(highRate&&twin&&den){
     int rank=desk::stereoRank(x,y,num/double(den),compressed);
     if(rank>pairScore){pairScore=rank;pairType=native;}
    }
    if(highRate&&nativeHD&&den&&x==1280&&y==720&&num>=29*den){
     int rank=10*min(60,int(num/den))-(compressed?1:0);
     if(rank>hdScore){hdScore=rank;hdType=native;}
    }
    if(highRate&&subtype==MFVideoFormat_NV12&&x==1280&&y==720&&den&&num/double(den)>=59&&num/double(den)<=61)fastType=native;
     if(subtype!=MFVideoFormat_YUY2||x<640||x>1280||x%2||y<360||y>720||!den||num<29*den)continue;
     if(preferHD&&!(x==1280&&y==720))continue;
     int rank=preferHD?100000*int(x)+min(60,int(num/den)):
       10000*min(60,int(num/den))-abs(int(x)-640)-abs(int(y)-360);
    if(rank>score){score=rank;best=native;}
   }
   // Pin the device mode, then let Media Foundation decode it to RGB32.
   auto decoded=[&](IMFMediaType* native){
    ComPtr<IMFSourceReaderEx> ex;DWORD changed=0;
    if(!native||FAILED(rd.As(&ex))||FAILED(ex->SetNativeMediaType(video,native,&changed)))return false;
    UINT32 x=0,y=0;MFGetAttributeSize(native,MF_MT_FRAME_SIZE,&x,&y);
    MFSetAttributeSize(fmt.Get(),MF_MT_FRAME_SIZE,x,y);
    return SUCCEEDED(result=rd->SetCurrentMediaType(video,nullptr,fmt.Get()));
   };
   wide=decoded(pairType.Get());
   if(!wide&&nativeHD&&fastType)nv=SUCCEEDED(result=rd->SetCurrentMediaType(video,nullptr,fastType.Get()));
   if(!wide&&!nv)full=decoded(hdType.Get());
   if(wide||full||nv){}
   else if(fastType)nv=SUCCEEDED(result=rd->SetCurrentMediaType(video,nullptr,fastType.Get()));
   if(!wide&&!full&&!nv&&best)yuy=SUCCEEDED(result=rd->SetCurrentMediaType(video,nullptr,best.Get()));
  }
  if(raw&&!yuy&&!nv&&!wide&&!full){
   MFSetAttributeRatio(fmt.Get(),MF_MT_FRAME_RATE,30,1);
    auto sizes=preferHD?std::array<SIZE,4>{SIZE{1280,720},SIZE{640,360},SIZE{640,480},SIZE{0,0}}:
      std::array<SIZE,4>{SIZE{640,360},SIZE{640,480},SIZE{1280,720},SIZE{0,0}};
    for(auto size:sizes){
    if(size.cx)MFSetAttributeSize(fmt.Get(),MF_MT_FRAME_SIZE,size.cx,size.cy);
    else{fmt->DeleteItem(MF_MT_FRAME_SIZE);fmt->DeleteItem(MF_MT_FRAME_RATE);}
    result=rd->SetCurrentMediaType(video,nullptr,fmt.Get());if(SUCCEEDED(result))break;
   }
  }else if(!raw)for(int width:{1280,1920,640}){
   MFSetAttributeSize(fmt.Get(),MF_MT_FRAME_SIZE,width,width*9/16);
   result=rd->SetCurrentMediaType(video,nullptr,fmt.Get());if(SUCCEEDED(result))break;
  }
  check(result);check(rd->GetCurrentMediaType(video,&fmt));
  UINT width,height;check(MFGetAttributeSize(fmt.Get(),MF_MT_FRAME_SIZE,&width,&height));
  if(width>4096||height>2160||width<(raw?320:640)||height<(raw?240:360))throw runtime_error("size");
  GUID format{};fmt->GetGUID(MF_MT_SUBTYPE,&format);
  UINT32 rate=0,base=0;MFGetAttributeRatio(fmt.Get(),MF_MT_FRAME_RATE,&rate,&base);
  nativeW=width;nativeH=height;formatCode=format.Data1;formatRate=base?double(rate)/base:0;
  vector<BYTE> packed;
  if(nv){
   if(width!=1280||height!=720)throw runtime_error("NV12 size");
   packed.resize(width*height*3/2);if(!nativeHD){width/=2;height/=2;}
  }
  ULONGLONG meterStart=0;int delivered=0;
  if(wide&&!desk::sideBySide(width,height))throw runtime_error("stereo size");
  vector<unsigned char> rgb(width*height*4),gray(640*360),left,right;
  desk::SampleClock clock;
  KeyImage correction;
  int frames=0;Grid previous{};bool pending=false;
  ComPtr<IAMCameraControl> exposure;
  ComPtr<IAMVideoProcAmp> balance;
  ULONGLONG refreshAt=0;
  if(raw){
   src.As(&exposure);src.As(&balance);
   tuning.init(exposure.Get(),0,CameraControl_Exposure);
   tuning.init(balance.Get(),1,VideoProcAmp_WhiteBalance);
   tuning.load(root,deviceName);
  }
  if(wide){
   // Distinct identities keep a saved calibration bound to this module.
   lock_guard<mutex> guard(twin->lock);
   twin->deviceName=deviceName;twin->deviceId=deviceId+L"#right";twin->deviceIndex=deviceIndex;
   twin->frameTime=0;twin->nativeW=nativeW;twin->nativeH=nativeH;
   twin->formatCode=formatCode;twin->formatRate=formatRate;stereo=true;
  }
  while(!stop){
   if(raw){
    auto now=GetTickCount64();bool poll=now>=refreshAt;
    if(poll)refreshAt=now+800;
    tuning.update(exposure.Get(),0,CameraControl_Exposure,poll);
    tuning.update(balance.Get(),1,VideoProcAmp_WhiteBalance,poll);
   }
   DWORD flags=0;ComPtr<IMFSample> sample;
   LONGLONG sampleTime=-1;
   check(rd->ReadSample(video,0,nullptr,&flags,&sampleTime,&sample));
   if(flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))throw runtime_error("stream");
   if(!sample)continue;
   // Stamp before conversion, on the camera's own sampling cadence.
   const int64_t arrival=chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now().time_since_epoch()).count();
   const int64_t sampled=raw?clock.map(sampleTime,arrival):0;
   ComPtr<IMFMediaBuffer> buf;check(sample->ConvertToContiguousBuffer(&buf));
   ComPtr<IMF2DBuffer> flat;BYTE* data;LONG pitch;
   if(nv){
    if(SUCCEEDED(buf.As(&flat))){
     check(flat->ContiguousCopyTo(packed.data(),DWORD(packed.size())));
    }else{
     DWORD len=0;check(buf->Lock(&data,nullptr,&len));
     if(len!=packed.size()){buf->Unlock();throw runtime_error("NV12 stride");}
     memcpy(packed.data(),data,len);buf->Unlock();
    }
    desk::convertDeskNV12(packed.data(),rgb.data(),nativeHD);
   }else if(yuy){
    DWORD len=0;check(buf->Lock(&data,nullptr,&len));
    if(len<width*height*2||len%height){buf->Unlock();throw runtime_error("YUY2 stride");}
    auto channel=[](int n){return BYTE(std::clamp((n+128)>>8,0,255));};
    for(UINT j=0;j<height;j++){
     const BYTE* row=data+j*(len/height);
     auto* dst=rgb.data()+j*width*4;
     for(UINT i=0;i<width;i+=2,row+=4){
      int u=int(row[1])-128,v=int(row[3])-128;
      for(int k:{0,2}){
       int l=298*(int(row[k])-16);
       *dst++=channel(l+516*u);*dst++=channel(l-100*u-208*v);
       *dst++=channel(l+409*v);*dst++=255;
      }
     }
    }
    buf->Unlock();
   }else if(SUCCEEDED(buf.As(&flat))){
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
   // Decoders may leave the unused fourth byte at zero, which previews as clear.
   if(wide||full)for(size_t i=3;i<rgb.size();i+=4)rgb[i]=255;
   bool acquired=false;
   if(!raw&&state==1)state=2;
   if(!raw&&state==2&&++frames%12==0){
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
   {
    if(wide){
     left.resize(rgb.size()/2);right.resize(rgb.size()/2);
     desk::splitStereo(rgb.data(),width,height,left.data(),right.data());
    }
    lock_guard<mutex> guard(lock);w=wide?width/2:width;h=height;pixels.swap(wide?left:rgb);dirty=true;
    if(raw){frameTime=sampled;arrivalTime=arrival;if(state==1)state=2;}
   }
   if(wide)twin->receive(right,width/2,height,sampled,arrival,captureFps);
   if(raw){
    if(frameReady)SetEvent(frameReady);
    auto now=GetTickCount64();
    if(!meterStart)meterStart=now;else ++delivered;
    if(now-meterStart>=1000){
     captureFps=int((1000*delivered+(now-meterStart)/2)/(now-meterStart));
     delivered=0;meterStart=now;
    }
   }
   rgb.resize(width*height*4);
   if(acquired)state=3;
  }
 }
 void shutdown(){stop=true;if(worker.joinable())worker.join();state=0;}
 ~Camera(){shutdown();if(frameReady)CloseHandle(frameReady);}
  void start(bool desktop=false,int index=-1,wstring exclude=L"",wstring preferred=L"",bool highRate=false,bool preferHD=false){
  shutdown();preferredName=preferred;excludeId=exclude;deviceId.clear();tuning.reset();stop=false;raw=desktop;selected=index;deviceIndex=-1;
  deviceName.clear();deviceCount=0;frameTime=0;captureFps=0;dirty=false;pixels.clear();w=h=0;state=1;
   worker=thread([this,highRate,preferHD]{
   CoInitializeEx(nullptr,COINIT_MULTITHREADED);MFStartup(MF_VERSION);
    try{stream(highRate,preferHD);}catch(...){
    if(highRate&&!stop&&state==1){
      try{stream(false,preferHD);}catch(...){state=4;}
    }else state=4;
   }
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
  float aspect=1;
  if(!foreground){
   lock_guard<mutex> guard(lock);
   if(pixels.empty()||!w||!h)return false;
   aspect=float(w)/h;
   if(dirty){if(mode==3)handMesh(pixels,w,h,grid,displayGrid);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,0x80E1,GL_UNSIGNED_BYTE,pixels.data());dirty=false;}
  }
  if(!foreground)glDisable(GL_BLEND);
  glEnable(GL_TEXTURE_2D);
  for(int row=0;row<20;row++){
   glBegin(GL_TRIANGLE_STRIP);
   for(int i=0;i<=43;i++)for(int y=row;y<=row+1;y++){
    int k=2*(44*y+i);
    float shade=mode==3&&y>12?1.f-.026f*(y-12):1.f;
    glColor3f(shade,shade,shade);
    glTexCoord2f(1-(mode==3?displayGrid[k]:i/43.f),1-(mode==3?displayGrid[k+1]:y/20.f));
    // Row 7 is the detected black lip, row 8 starts the white surface.
    float depth=bedDepth(y);
    if(mode!=3){
     // Fit the complete camera frame while locating the keyboard.
     float span=lane(100)-lane(28)+46;
     float width=min(span,250.f*aspect);
     glVertex2f((lane(28)+lane(100))*.5f+width*(i/43.f-.5f),-width/aspect*y/20.f);
     continue;
    }
    // Keep the wrist on the same scale as the white key fronts.
    glVertex2f(lane(28)-11.8f+i*23.6f,-136.f*depth/12);
   }
   glEnd();
  }
  glDisable(GL_TEXTURE_2D);glEnable(GL_BLEND);return true;
 }
} camera;
