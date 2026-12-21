#pragma once
namespace imports {
void activate(int index,unique_ptr<Song> next){
 setRun(false);song=move(next);selection=index;courseStep=-1;
 segment={};studio::settings=false;follow=true;sheet=false;
 practiceHand=showHand=Ghost::Full;jumpGroup(0);
}
void importOne(const fs::path& file){
 if(_wcsicmp(file.extension().c_str(),L".mid")&&_wcsicmp(file.extension().c_str(),L".midi"))
  throw runtime_error("请拖入 .mid 或 .midi 文件");
 string data=bytes(file);
 for(int i=0;i<int(library.size());i++){
  if(fs::file_size(library[i])!=data.size()||bytes(library[i])!=data)continue;
  auto next=make_unique<Song>();next->load(6000+i);
  for(int k=0;k<int(menu.size());k++)if(menu[k].id==6000+i){activate(k,move(next));return;}
 }
 auto score=parse(data);assign(score);validate(score);
 int id=6000+int(library.size());
 auto next=make_unique<Song>();next->load(id,&score);
 fs::create_directories(folder);
 int serial=int(library.size());
 fs::path dest;
 do{
  if(serial>=9999)throw runtime_error("导入目录已满");
  dest=folder/(to_wstring(10000+serial++).substr(1)+L"-"+file.stem().wstring().substr(0,100)+L".mid");
 }while(fs::exists(dest)||fs::exists(dest.wstring()+L".digits"));
 if(!CopyFileW(file.c_str(),dest.c_str(),TRUE))throw runtime_error("无法保存本地 MIDI 副本");
 library.push_back(dest);menu.push_back({id,title(dest)});
 activate(int(menu.size())-1,move(next));
}
void openFile(const fs::path& file){
 setRun(false);auto cursor=SetCursor(LoadCursor(nullptr,IDC_WAIT));
 try{importOne(file);}
 catch(const exception& e){if(captureTesting)throw;MessageBoxW(host,wide(e.what()).c_str(),L"MIDI 导入失败",MB_OK|MB_ICONWARNING);}
 SetCursor(cursor);
}
void choose(){
 setRun(false);
 wchar_t path[32768]={};
 OPENFILENAMEW dialog{sizeof(OPENFILENAMEW)};
 dialog.hwndOwner=host;dialog.lpstrFile=path;dialog.nMaxFile=32768;
 dialog.lpstrFilter=L"钢琴 MIDI (*.mid;*.midi)\0*.mid;*.midi\0";
 dialog.lpstrTitle=L"导入 MIDI 并生成指法";
 dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
 if(GetOpenFileNameW(&dialog))openFile(path);
}
wstring digitLabel(int d){
 static const wchar_t* digits[]={L"拇指",L"食指",L"中指",L"无名指",L"小指"};
 return wstring(d<=5?L"左手 ":L"右手 ")+to_wstring((d-1)%5+1)+L"  "+digits[(d-1)%5];
}
void apply(int index,int d){
 auto edited=song->imported;change(edited,index,d);
 int id=menu[selection].id;
 auto next=make_unique<Song>();next->load(id,&edited);
 auto pos=edited.notes.at(index).start+39;
 if(song->part&&song->part==(edited.notes[index].digit-1)/5+1)next->selectPart(song->part);
 auto& j=next->judge;size_t group=0;
 while(group+1<j.count()&&j.onset(group)<pos)++group;
 save(library.at(id-6000),edited);
 bool keepLoop=next->part==song->part;
 song=move(next);if(!keepLoop)segment={};
 jumpGroup(int(group));
}
void edit(){
 if(song->imported.notes.empty())return;
 setRun(false);
 auto& j=song->judge;
 size_t upcoming=upcomingIndex();
 size_t g=follow?min(j.completed(),j.count()-1):upcoming?upcoming-1:0;
 int t=j.onset(g)-39;
 HMENU list=CreatePopupMenu();
 AppendMenuW(list,MF_STRING|MF_GRAYED,0,(L"第 "+to_wstring(g+1)+L" 组 · 修改后自动保存并重置本轮评分").c_str());
 auto& notes=song->imported.notes;
 vector<pair<int,int>> choices;
 int first=-1;
 for(int i=0;i<int(notes.size());i++)if(notes[i].start==t){
  auto& note=notes[i];if(first<0)first=i;
  HMENU sub=CreatePopupMenu();
  for(int d=1;d<=10;d++){
   if(d==6)AppendMenuW(sub,MF_SEPARATOR,0,nullptr);
   auto label=digitLabel(d);
   for(auto& other:notes)if(other.start==t&&other.digit==d&&other.key!=note.key)
    label+=L"   与 "+wide(pitch(other.key))+L" 交换";
   choices.emplace_back(i,d);
   AppendMenuW(sub,MF_STRING|(note.digit==d?MF_CHECKED:0),choices.size(),label.c_str());
  }
  auto label=wide(pitch(note.key))+L"     "+digitLabel(note.digit)+(note.digit==note.automatic?L"":L"   已改");
  AppendMenuW(list,MF_POPUP,UINT_PTR(sub),label.c_str());
 }
 if(first>=0){
  AppendMenuW(list,MF_SEPARATOR,0,nullptr);
  choices.emplace_back(first,0);
  AppendMenuW(list,MF_STRING,choices.size(),L"恢复本组自动指法");
 }
 POINT p{LONG(987*studio::unit),LONG(48*studio::unit)};ClientToScreen(host,&p);
 int command=TrackPopupMenu(list,TPM_RETURNCMD,p.x,p.y,0,host,nullptr);
 DestroyMenu(list);
 if(command){
  auto [index,d]=choices.at(command-1);
  try{apply(index,d);}
  catch(const exception& e){MessageBoxW(host,wide(e.what()).c_str(),L"指法修改失败",MB_OK);}
 }
}
}
namespace imports {
void testImport(ofstream& log){
 auto oldFolder=folder;
 folder=root/("ImportTest-"+to_string(GetCurrentProcessId())+"-"+to_string(GetTickCount64()));
 if(!fs::create_directory(folder))throw runtime_error("test folder");
 auto oldLibrary=move(library);library.clear();
 size_t menuCount=menu.size();
 // SMF 1 with a tempo change, running status, a drum channel and two distinct hands.
 auto fixture=folder/L"双手 测试.midi";
 string data("MThd\0\0\0\6\0\1\0\3\0\x60",14);
 auto track=[&](initializer_list<unsigned char> values){
  data.append("MTrk\0\0\0",7);data+=char(values.size()+4);
  for(auto value:values)data+=char(value);
  data.append("\0\xff\x2f\0",4);
 };
 track({0,255,81,3,7,161,32,96,255,81,3,15,66,64});
 track({0,144,60,80,0,64,85,48,60,0,0,64,0,48,67,80,48,67,0,48,69,90,48,69,0});
 track({0,153,35,88,0,145,48,80,96,48,0,0,52,80,96,52,0});
 ofstream(fixture,ios::binary)<<data;
 auto drop=[&](const fs::path& path){
  auto file=path.wstring();
  auto handle=GlobalAlloc(GHND,sizeof(DROPFILES)+(file.size()+2)*sizeof(wchar_t));
  auto f=static_cast<DROPFILES*>(GlobalLock(handle));
  if(!f)throw runtime_error("drop allocation");
  f->pFiles=sizeof(DROPFILES);f->fWide=TRUE;
  memcpy(f+1,file.data(),file.size()*sizeof(wchar_t));GlobalUnlock(handle);
  SendMessage(host,WM_DROPFILES,reinterpret_cast<WPARAM>(handle),0);
 };
 drop(fixture);
 auto& s=song->imported;
 if(s.notes.size()!=6||s.notes[0].digit>5||s.notes[1].digit<=5||s.notes[5].start!=90||
    song->judge.count()!=3||!follow||!song->clip.paused)throw runtime_error("MIDI timing or hand assignment");
 int a=s.notes[1].digit,b=s.notes[2].digit;
 apply(1,b);
 if(song->imported.notes[2].digit!=a||song->clip.frames[39].finger[60]!=b)throw runtime_error("finger swap");
 drop(fixture);
 if(library.size()!=1||song->imported.notes[1].digit!=b)throw runtime_error("MIDI saved edits");
 apply(1,0);
 if(song->imported.notes[1].digit!=a)throw runtime_error("MIDI restore");
 apply(1,song->imported.notes[0].digit==1?2:1);
 if(song->clip.frames[39].finger[60]>5)throw runtime_error("manual hand assignment");
 apply(1,0);
 jumpGroup(1);apply(4,8);
 if(song->judge.completed()!=1)throw runtime_error("edit position");
 bool rejected=false;
 try{parse(data.substr(0,32));}catch(const runtime_error&){rejected=true;}
 if(!rejected)throw runtime_error("truncated MIDI accepted");
 drop(root/"assets/star.mid");
 if(library.size()!=2||song->judge.count()<6)throw runtime_error("MIDI 0");
 for(auto& hand:song->motion.arcs)for(auto& arc:hand)if(arc.source){
  for(int frame:{arc.start,(arc.start+arc.end)/2,arc.end}){
   song->clip.cursor=frame;render();
   if(hands.indices.empty()||glGetError()!=GL_NO_ERROR)throw runtime_error("imported hand motion");
  }
 }
 jumpGroup(0);
 captureTest=true;render();
 fs::copy_file(root/"PianoNative.ppm",root/"MidiImported.ppm",fs::copy_options::overwrite_existing);
 log<<"MIDI drop type 0/1, swap, change hand, restore, reload and tempo OK; star groups "<<song->judge.count()<<" adapted "<<song->matched<<endl;
 for(auto& file:library){fs::remove(file.wstring()+L".digits");fs::remove(file);}
 fs::remove(fixture);fs::remove(folder);
 library=move(oldLibrary);folder=oldFolder;menu.resize(menuCount);selection=0;
}
}
