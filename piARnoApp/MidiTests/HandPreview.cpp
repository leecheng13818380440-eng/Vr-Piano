// Render a single recorded pose with the production vertex colors for offline review.
// Run HandPreview moon81.bin pose.html. Keep generated geometry local.
#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include "../XrSamples/XrPassthrough/Src/RecitalSkin.h"
#include "../XrSamples/XrPassthrough/Src/PracticeBlend.h"
#include <fstream>
#include <cassert>
int main(int argc,char** argv) {
    assert(argc==3);
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    assert(in);
    std::vector<char> data(in.tellg());
    in.seekg(0);
    in.read(data.data(),data.size());
    PianoLeap clip;
    RecitalSkin skin;
    assert(clip.loadMoon(data.data(),data.size()));
    assert(skin.load(data.data()+clip.moonHeader,data.size()-clip.moonHeader,clip.moonFrames));
    clip.cursor=91;
    HandSurface mesh;
    for(int h=0;h<2;++h)
        assert(skin.draw(mesh,h,clip.cursor,OVR::Matrix4f::Identity(),{.14f,.53f,.32f},
            clip.frames[91].mask[h],clip.fingerLight(h)));
    PracticeBlend guide;
    guide.restore(65);
    std::ofstream out(argv[2]);
    out<<R"(<style>body{margin:0;background:#172235}</style><canvas width="1200" height="620"></canvas><script>
const c=document.querySelector('canvas').getContext('2d'),W=1200,H=620;
const gradient=c.createLinearGradient(0,0,0,H);gradient.addColorStop(0,'#101a2d');gradient.addColorStop(1,'#344964');c.fillStyle=gradient;c.fillRect(0,0,W,H);
for(let k=-6;k<=18;k++){c.fillStyle='#cfd7de';c.beginPath();c.roundRect(600+(k*23.6-152)*2.35,127,54,302,6);c.fill()}
for(let k=-6;k<=18;k++)if(![2,6].includes((k+14)%7)){c.fillStyle='#1a202e';c.beginPath();c.roundRect(600+(k*23.6-135)*2.35,117,32,180,4);c.fill()}
const img=c.getImageData(0,0,W,H),p=img.data,bg=p.slice(),z=new Float32Array(W*H).fill(-Infinity),v=[)";
    for(size_t j=0;j<mesh.vertices.size()/3;++j) {
        float x=mesh.vertices[j*3],y=mesh.vertices[j*3+1],a=mesh.vertices[j*3+2];
        out<<'['<<600+2350*(x-.14)<<','<<280+2350*(.86*a-.51*y)<<','<<.86*y+.51*a;
        for(int k=0;k<3;k++) out<<','<<int(mesh.colors[j*4+k]);
        float alpha=mesh.colors[j*4+3],w=std::clamp((alpha-180)/68,0.f,1.f);
        out<<','<<alpha*(guide.teacher(false)*(1-w)+guide.teacher(true)*w)/255<<"],";
    }
    out<<"],idx=[";
    for(auto k:mesh.indices) out<<k<<',';
    out<<R"(];
for(let i=0;i<idx.length;i+=3){
 const a=v[idx[i]],b=v[idx[i+1]],d=v[idx[i+2]],u=a[0]-d[0],w=a[1]-d[1],r=b[0]-d[0],s=b[1]-d[1],det=u*s-w*r;
 if(!det)continue;
 for(let y=Math.max(0,Math.ceil(Math.min(a[1],b[1],d[1])));y<=Math.min(H-1,Math.max(a[1],b[1],d[1]));y++)
 for(let x=Math.max(0,Math.ceil(Math.min(a[0],b[0],d[0])));x<=Math.min(W-1,Math.max(a[0],b[0],d[0]));x++){
 const f=((x-d[0])*s-(y-d[1])*r)/det,g=(u*(y-d[1])-w*(x-d[0]))/det,t=1-f-g;
 if(Math.min(f,g,t)<-1e-6)continue;
 const j=y*W+x,m=k=>a[k]*f+b[k]*g+d[k]*t;
 if(m(2)<z[j])continue;
 z[j]=m(2);const alpha=m(6);
 for(let k=0;k<3;k++)p[4*j+k]=bg[4*j+k]*(1-alpha)+m(3+k)*alpha;
 }}
c.putImageData(img,0,0);
</script>)";
}
