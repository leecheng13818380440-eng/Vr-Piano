#include "DeskTracker.h"
#include <iostream>
int wmain(int argc,wchar_t** argv){
 try{
 if(argc!=3){std::cerr<<"probe <DeskHands> <fixture-directory>\n";return 2;}
 desk::Tracker tr;
 std::filesystem::path dir=argv[2];
 tr.open(std::filesystem::absolute(argv[1]));int w=0,h=0;
 if(!(std::ifstream(dir/"size.txt")>>w>>h)||w<32||h<32||w>4096||h>4096)return 2;
 std::vector<BYTE> buf(w*h*4);
 if(!std::ifstream(dir/"test.bgra",std::ios::binary).read((char*)buf.data(),buf.size()))return 2;
 auto sample=tr.infer(buf,w,h,1);std::cout<<"hands "<<sample.count<<std::endl;
 for(int i=0;i<sample.count;i++)std::cout<<"finger "<<sample.hands[i].p[8].x<<","<<sample.hands[i].p[8].y<<std::endl;
 return sample.count==2?0:1;
 }catch(std::exception& e){std::cerr<<e.what()<<std::endl;return 2;}
}
