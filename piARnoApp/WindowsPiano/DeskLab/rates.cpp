#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <iostream>
using Microsoft::WRL::ComPtr;
int main(){
 CoInitializeEx(nullptr,COINIT_MULTITHREADED); MFStartup(MF_VERSION);
 ComPtr<IMFAttributes> a;MFCreateAttributes(&a,1);a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
 IMFActivate** dev=nullptr;UINT32 n=0;MFEnumDeviceSources(a.Get(),&dev,&n);
 for(UINT i=0;i<n;i++){
 ComPtr<IMFMediaSource> src;if(FAILED(dev[i]->ActivateObject(IID_PPV_ARGS(&src))))continue;
 ComPtr<IMFSourceReader> rd; MFCreateSourceReaderFromMediaSource(src.Get(),nullptr,&rd);
 for(UINT k=0;k<200;k++){
 ComPtr<IMFMediaType> f;if(FAILED(rd->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,k,&f)))break;
 UINT w,h,num=0,den=1;GUID sub;
 MFGetAttributeSize(f.Get(),MF_MT_FRAME_SIZE,&w,&h);MFGetAttributeRatio(f.Get(),MF_MT_FRAME_RATE,&num,&den);f->GetGUID(MF_MT_SUBTYPE,&sub);
 if((w==640&&h==360||w==640&&h==480||w==1280&&h==720) && (sub==MFVideoFormat_YUY2||sub==MFVideoFormat_NV12||sub==MFVideoFormat_MJPG)){
 if(FAILED(rd->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,nullptr,f.Get())))continue;
 ULONGLONG start=0;
 for(int n=0;n<=15;n++){
 DWORD flags=0;ComPtr<IMFSample> sample;
 if(FAILED(rd->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM,0,nullptr,&flags,nullptr,&sample)))break;
 if(!sample){if(flags&3)break;continue;}
 if(n==1)start=GetTickCount64();
 if(n==15&&start&&GetTickCount64()>start)std::cout<<w<<"x"<<h<<" "<<std::string((const char*)&sub.Data1,4)<<" actual "<<14000.f/(GetTickCount64()-start)<<std::endl;
 }
 }
 }
 src->Shutdown();dev[i]->Release();}
 CoTaskMemFree(dev);MFShutdown();CoUninitialize();
}
