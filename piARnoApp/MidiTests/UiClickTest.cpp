#include "../XrSamples/XrPassthrough/Src/UiClick.h"
#include <array>
#include <cassert>
#include <iostream>
int main(){
    UiClick click;
    std::array<float,UiClick::length+192> samples{},reference{};
    click.mix(samples.data(),192);
    for(float v:samples)assert(v==0);
    click.frame();
    click.press();
    click.mix(reference.data(),reference.size());
    click.frame();
    click.press();
    click.mix(samples.data(),192);
    click.press(); // Same action dispatched via a second path after one audio callback.
    click.mix(samples.data()+192,samples.size()-192);
    assert(samples==reference);
    float peak=0;
    for(int i=0;i<int(samples.size());i++){
        assert(std::isfinite(samples[i]));
        peak=std::max(peak,std::abs(samples[i]));
        if(i>=UiClick::length)assert(samples[i]==0);
    }
    assert(peak>.1f && peak<.25f);
    samples.fill(.99f);
    click.frame();click.press();click.mix(samples.data(),192);
    for(float v:samples)assert(v<=1 && v>=-1);
    click.reset();
    samples.fill(0);click.mix(samples.data(),192);
    for(float v:samples)assert(v==0);
    click.frame();click.press();click.mix(samples.data(),samples.size());
    assert(samples==reference);
    std::cout<<"UI click OK, peak="<<peak<<std::endl;
}
