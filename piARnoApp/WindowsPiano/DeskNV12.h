#pragma once
#include <emmintrin.h>
namespace desk {
// 1280x720 contiguous NV12 to 640x360 BGRA. SSE2 is baseline on Win64.
// Four Y samples share U/V. Use 32-bit multiply-adds to preserve the
// scalar BT.601 rounding exactly, including out-of-range camera values.
inline void convertDeskNV12(const unsigned char* src,unsigned char* dst,bool full=false){
 const auto zero=_mm_setzero_si128(),mask=_mm_set1_epi16(255);
 for(int j=0;j<(full?720:360);j++){
  auto* row=src+j*(full?1280:2560);
  auto* uv=src+1280*720+(full?j/2:j)*1280;
  for(int x=0;x<(full?1280:640);x+=8,row+=full?8:16,uv+=full?8:16,dst+=32){
   auto load=[](const unsigned char* p){return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));};
   auto sum=[&](__m128i p){return _mm_add_epi16(_mm_and_si128(p,mask),_mm_srli_epi16(p,8));};
   __m128i y,c;
   if(full){
    y=_mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(row)),zero);
    c=_mm_loadl_epi64(reinterpret_cast<const __m128i*>(uv));
    c=_mm_unpacklo_epi16(c,c);
   }else{
    y=_mm_add_epi16(sum(load(row)),sum(load(row+1280)));
    y=_mm_srli_epi16(_mm_add_epi16(y,_mm_set1_epi16(2)),2);
    c=load(uv);
   }
   y=_mm_sub_epi16(y,_mm_set1_epi16(16));
   auto bias=_mm_set1_epi16(128);
   auto u=_mm_sub_epi16(_mm_and_si128(c,mask),bias),v=_mm_sub_epi16(_mm_srli_epi16(c,8),bias);
   auto channel=[&](__m128i a,__m128i b,int k){
    auto coeff=_mm_set1_epi32(int((unsigned(k)<<16)|298u));
    auto dot=[&](__m128i yc,__m128i extra){
     auto z=_mm_add_epi32(_mm_madd_epi16(yc,coeff),_mm_set1_epi32(128));
     return _mm_srai_epi32(_mm_add_epi32(z,extra),8);
    };
    auto green=_mm_set1_epi32(65536-208);
    auto lo=dot(_mm_unpacklo_epi16(y,a),_mm_madd_epi16(_mm_unpacklo_epi16(b,zero),green));
    auto hi=dot(_mm_unpackhi_epi16(y,a),_mm_madd_epi16(_mm_unpackhi_epi16(b,zero),green));
    return _mm_packus_epi16(_mm_packs_epi32(lo,hi),zero);
   };
   auto bg=_mm_unpacklo_epi8(channel(u,zero,516),channel(u,v,-100));
   auto ra=_mm_unpacklo_epi8(channel(v,zero,409),_mm_set1_epi8(-1));
   _mm_storeu_si128(reinterpret_cast<__m128i*>(dst),_mm_unpacklo_epi16(bg,ra));
   _mm_storeu_si128(reinterpret_cast<__m128i*>(dst+16),_mm_unpackhi_epi16(bg,ra));
  }
 }
}
}
