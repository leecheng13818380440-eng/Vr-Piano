#pragma once

// Shared geometry in menu millimetres for both drawing and fingertip hit tests.
namespace workui {
enum Choice {Continue, Restart, Review};
constexpr float y=-177, width=142, height=49;
constexpr float rowY(int rows,int i){return (rows-1)*39.f-10.f-78.f*i+(rows==4?30.f:0.f);}
static_assert(rowY(4,3)-35>y+height/2+10);
constexpr float x(int i){return 141.f+(i-1)*153.f;}
inline bool enabled(int i,bool saved,int errors){
    return i==Restart || (i==Continue && saved) || (i==Review && errors>0);
}
}
