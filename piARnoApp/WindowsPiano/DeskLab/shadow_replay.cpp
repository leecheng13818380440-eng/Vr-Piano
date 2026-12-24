#include "../DeskShadow.h"
#include <iostream>
#include <sstream>
#include <vector>
using namespace std;
struct Stage {
    vector<long long> ref,proxy,full;
    int frames=0,net=0;
    int pairs(const vector<long long>& hits)const{
        size_t n=0;int count=0;
        for(auto t:ref){
            while(n<hits.size()&&hits[n]<t-85)n++;
            if(n<hits.size()&&hits[n]<=t+85){n++;count++;}
        }
        return count;
    }
};
int main(int argc,char** argv){
    tapmodel::Shadow s;
    if(argc<3||!s.load(argv[1]))return 2;
    for(int i=2;i<argc;i++){
        ifstream file(argv[i]);
        if(!file)return 3;
        cout<<argv[i]<<" "<<s.tag<<endl;
        Stage stages[6];
        int stage=0,slot=-1,key=-1;
        bool exact=false;
        s.reset();
        for(string line;getline(file,line);){
            istringstream in(line);
            string name;
            in>>name;
            if(name=="#"){
                string label,tag;
                in>>label>>tag;
                if(label=="TAPNET"){
                    if(tag!=s.tag)return 4;
                    exact=true;
                }
                continue;
            }
            long long t;
            if(!(in>>t))continue;
            if(name=="TEST_STEP"){in>>stage;if(stage<0||stage>5)return 5;}
            if(name=="PAUSE"||name=="RESUME")s.reset();
            auto& a=stages[stage];
            if(name=="INDEX"){
                int visible;
                in>>visible>>slot;
                if(slot<0)s.reset();
            }
            if(name=="KEY"){int raw;in>>raw>>key;}
            if(name=="VISION"){
                int note;long long frame;string edge;
                in>>note>>frame>>edge;
                if(edge=="DOWN")a.ref.push_back(frame);
            }
            if(name=="PROBE"){
                float y,z;int note,on;
                if(in>>y>>z>>note>>on&&on)a.ref.push_back(t);
            }
            if(exact&&name=="NET"){
                tapmodel::Five reach;
                in>>slot>>key;
                for(auto& v:reach)in>>v;
                float f,p;int e,q,count;
                if(!(in>>f>>e>>p>>q>>count))return 6;
                if(count==1)s.reset();
                s.step(t,slot,reach);
                if(abs(s.full.score-f)>1e-5f||abs(s.proxy.score-p)>1e-5f||
                   int(s.full.edge)!=e||int(s.proxy.edge)!=q||s.full.count!=count)return 7;
                if(key>=0&&s.full.edge)a.full.push_back(t);
                a.net++;
            }else if(!exact&&(name=="LIFT"||name=="PROBE")){
                float y;
                if(!(in>>y)||slot<0)continue;
                s.step(t,slot,{-999,y,-999,-999,-999});
            }else continue;
            ++a.frames;
            if(key>=0&&s.proxy.edge)a.proxy.push_back(t);
        }
        for(int j=0;j<6;j++){
            auto& a=stages[j];
            if(!a.frames&&!a.ref.size())continue;
            cout<<j<<" frames "<<a.frames<<" rule "<<a.ref.size()<<" proxy "<<a.proxy.size()
                <<" paired "<<a.pairs(a.proxy);
            if(exact)cout<<" verified "<<a.net<<" full "<<a.full.size()<<" paired "<<a.pairs(a.full);
            cout<<endl;
        }
    }
}
