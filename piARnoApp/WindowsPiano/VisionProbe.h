#pragma once
// Opt-in, per-launch shared memory owned by the local benchmark. No frame files.
namespace desk {
struct VisionProbe {
 HANDLE handle=nullptr;
 BYTE* view=nullptr;
 int64_t last=0;
 static constexpr int size=272+640*360*4;
 explicit VisionProbe(bool side){
  wchar_t name[96]{};
  auto n=GetEnvironmentVariableW(L"PIARNO_PROBE",name,94);
  if(n==0||n>=94)return;
  name[n]=side?L'1':L'0';
  handle=OpenFileMappingW(FILE_MAP_WRITE,FALSE,name);
  if(handle)view=(BYTE*)MapViewOfFile(handle,FILE_MAP_WRITE,0,0,size);
 }
 ~VisionProbe(){if(view)UnmapViewOfFile(view);if(handle)CloseHandle(handle);}
 void offer(const std::vector<BYTE>& frame,int w,int h,const Observation& data){
  if(!view||data.count!=1||data.ms-last<250||w!=640||h!=360||frame.size()!=size-272)return;
  auto seq=reinterpret_cast<volatile LONG*>(view);
  if(!InterlockedCompareExchange(seq+1,0,0))return;
  last=data.ms;
  InterlockedIncrement(seq);
  static_assert(sizeof(data.hands[0].p)==252);
  memcpy(view+8,&last,8);
  memcpy(view+16,data.hands[0].p.data(),252);
  memcpy(view+272,frame.data(),frame.size());
  InterlockedIncrement(seq);
 }
};
}
