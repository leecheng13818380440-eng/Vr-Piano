#pragma once
#include "GloveInput.h"
namespace glove {
struct Port {
 bool enabled=false;
 int number=0;
 HANDLE handle=INVALID_HANDLE_VALUE;
 Gate gate;
 Stream parser;
 std::wstring status=L"未选择串口";
 bool open() const{return handle!=INVALID_HANDLE_VALUE;}
 void close(){
  if(open())CloseHandle(handle);
  handle=INVALID_HANDLE_VALUE;gate.reset();parser={};status=L"未连接";
 }
 ~Port(){close();}
 void next(){
  close();gate=Gate{};
  wchar_t buf[1024];
  for(int i=1;i<=256;i++){
   int id=(number+i-1)%256+1;
   if(QueryDosDeviceW((L"COM"+std::to_wstring(id)).c_str(),buf,1024)){number=id;return;}
  }
  number=0;status=L"未找到 COM，插入后再扫描";
 }
 void connect(){
  if(open()){close();return;}
  if(!number)next();
  if(!number)return;
  auto h=CreateFileW((L"\\\\.\\COM"+std::to_wstring(number)).c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
  if(h==INVALID_HANDLE_VALUE){status=L"无法打开，检查端口占用";return;}
  DCB d{};d.DCBlength=sizeof(d);
  COMMTIMEOUTS timeouts{MAXDWORD,0,0,0,0};
  bool ok=GetCommState(h,&d);
  d.BaudRate=115200;d.ByteSize=8;d.Parity=NOPARITY;d.StopBits=ONESTOPBIT;
  d.fBinary=TRUE;d.fParity=d.fOutxCtsFlow=d.fOutxDsrFlow=d.fOutX=d.fInX=d.fNull=d.fErrorChar=d.fAbortOnError=FALSE;
  d.fDtrControl=DTR_CONTROL_DISABLE;d.fRtsControl=RTS_CONTROL_DISABLE;
  if(!ok||!SetCommState(h,&d)||!SetCommTimeouts(h,&timeouts)){
   CloseHandle(h);status=L"串口配置失败";return;
  }
  handle=h;flush();status=L"已打开，等待 R2 数据";
 }
 void flush(){
  gate.reset();parser={};
  if(open())PurgeComm(handle,PURGE_RXCLEAR);
 }
 void poll(int64_t t,int key){
  gate.check(t,key);
  if(!open())return;
  char buf[2048];DWORD len=0,err=0;COMSTAT cs{};
  if(!ClearCommError(handle,&err,&cs)){close();return;}
  if(err||cs.cbInQue>420){flush();gate.bad();return;}
  if(!cs.cbInQue)return;
  if(!ReadFile(handle,buf,sizeof(buf),&len,nullptr)){close();return;}
  parser.feed(buf,len,[&](bool ok,Frame f){
   if(ok)gate.input(f,t,key);else gate.bad();
  });
 }
};
}
