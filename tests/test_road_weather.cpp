#include "road_weather.hpp"
#include <iostream>
#include <source_location>

namespace {
using soew::RandomRing;
using soew::RoadWeather;
using Particle=RoadWeather::Particle;
unsigned checks=0;
void check(bool ok,const std::source_location loc=std::source_location::current()){
    ++checks;
    if(!ok)throw std::runtime_error("Road weather check failed at line "+std::to_string(loc.line()));
}

void stage1_warmup_and_cadence(bool reduced){
    RoadWeather weather;
    RandomRing ring;
    ring.bytes.fill(50);
    weather.tick(0,0,reduced,ring);
    check(weather.stage1_counter==0&&ring.cursor==0);
    weather.start_stage1_weather();
    for(unsigned i=0;i<510;++i)weather.tick(0,i&1,reduced,ring);
    check(weather.stage1_counter==511&&weather.lightning_frame==0&&ring.cursor==0);
    weather.tick(0,0,reduced,ring);
    check(weather.stage1_counter==1000&&weather.lightning_frame==1&&ring.cursor==0);
    const unsigned interval=reduced?5:3;
    for(unsigned i=1;i<2*interval+1;++i){
        weather.tick(0,(i-1)&1,reduced,ring);
        check(ring.cursor==2*(i/interval));
        check(weather.stage1_counter==1000+i%interval);
    }
    check(weather.slots[0].flag==Particle::Live&&weather.slots[1].flag==Particle::Live);
}

void backdrop_presentation(){
    RoadWeather winter;
    std::array<std::array<std::uint8_t,3>,16> palette{};
    winter.stage1_counter=1000;winter.winter_palette(palette);
    check(palette[8]==std::array<std::uint8_t,3>{176,176,208});
    check(palette[13]==std::array<std::uint8_t,3>{128,128,127});
    check(palette[14]==std::array<std::uint8_t,3>{224,192,176});
    winter.slots[0]={Particle::Live,{416,40},{20,24},4};
    unsigned drawn=0;
    const auto snow=[&](int x,int y,int size){check(x==40&&y==24&&size==2);++drawn;};
    winter.draw_particles(0,snow);check(drawn==0);
    winter.draw_particles(1,snow);check(drawn==1);

    soew::Stage3Backdrop road;
    for(unsigned i=1;i<168;++i)check(!road.tick());
    check(road.tick()&&!road.shaking());
    check(!road.tick()&&road.shaking()&&road.tone(false)==170&&road.shift(false)==16);
    check(road.tone(true)==100&&road.shift(true)==0);
    while(road.age<200)road.tick();
    check(!road.shaking()&&road.angle==1&&road.radius==0&&road.color[0]==100);
    while(road.age<400)road.tick();
    check(road.angle==199&&road.radius==0&&road.color==std::array<std::uint8_t,3>{0,100,0});
    while(road.age<999)road.tick();
    const auto color=road.color; const auto angle=road.angle;
    road.tick();check(road.age==200&&road.radius==199&&road.color==color&&road.angle==angle);

    soew::MarisaBackdrop stars;
    stars.tick(1,192);
    check(stars.stars[0].live&&stars.stars[0].angle==64&&stars.stars[0].speed==28&&stars.stars[0].size==2);
    drawn=0;
    const auto star=[&](int x,int y,int size){check(x==224&&y==17&&size==2);++drawn;};
    stars.draw(1,true,star);check(drawn==0);
    stars.draw(0,true,star);check(drawn==1);
}

void pages_and_capacity(){
    RoadWeather weather;
    RandomRing ring;
    ring.bytes[255]=250;ring.bytes[0]=3;
    ring.cursor=255;
    // First Stage 2 callback does not spawn, independently of reduce effects.
    weather.tick(1,0,true,ring);
    check(weather.stage2_counter==1&&ring.cursor==255);
    weather.tick(1,1,true,ring);
    check(weather.stage2_counter==2&&ring.cursor==1);
    const auto &p=weather.slots[0];
    check(p.flag==Particle::Live&&p.speed==6);
    check(p.left[0]==298&&p.left[1]==292&&p.top[0]==16&&p.top[1]==22);
    weather.tick(1,0,true,ring);
    check(p.left[0]==286&&p.left[1]==292&&p.top[0]==28&&p.top[1]==22);

    const Particle off_bottom{Particle::Live,{300,300},{384,384},4};
    weather.slots.fill(off_bottom);
    weather.slots[0]={Particle::Live,{32,32},{16,16},3};
    weather.stage2_counter=1;ring.cursor=255;
    weather.tick(1,0,false,ring);
    check(ring.cursor==0); // Full, so only the X draw took place.
    check(p.flag==Particle::Erase&&p.left[0]==29&&p.left[1]==32);
    check(weather.slots[1].flag==Particle::Live&&weather.slots[1].top[0]==388);
    weather.stage2_counter=1;
    weather.tick(1,1,false,ring);
    check(ring.cursor==2); // Reclaimed before attempting another spawn.
    check(p.flag==Particle::Live&&p.left[0]==51&&p.left[1]==48&&p.top[1]==19);
    check(weather.slots[1].left[0]==296&&weather.slots[1].left[1]==292);

    weather.stage2_counter=65535;
    weather.tick(1,0,false,ring);
    check(weather.stage2_counter==0&&ring.cursor==3);
}

void lightning_and_order(int stage){
    RoadWeather weather;
    RandomRing ring;
    ring.bytes[0]=4;ring.bytes[1]=3;ring.bytes[2]=2;ring.bytes[3]=1;
    weather.stage1_counter=1000;
    weather.start_lightning();
    // Flash alone at 107: earlier values in the 100–107 window do not draw.
    for(unsigned frame=2;frame<=107;++frame){
        weather.stage1_counter=1000;weather.stage2_counter=0;
        weather.tick(stage,frame&1,true,ring);
        check(weather.lightning_frame==frame&&ring.cursor==(frame==107?1:0));
    }
    check(weather.lightning_next==100+20+0x304);
    // Now schedule the flash end on the same tick as phase-specific spawning.
    weather.lightning_frame=106;weather.lightning_next=100;
    weather.stage1_counter=1004;weather.stage2_counter=1;ring.cursor=0;
    weather.tick(stage,0,true,ring);
    check(ring.cursor==3);
    const auto &p=weather.slots[0];
    if(stage==0){
        // Stage 1: flash word 0x0304; particle X word 0x0203; speed byte 2.
        check(weather.lightning_next==100+20+0x304);
        check(p.left[1]==563&&p.left[0]==558&&p.speed==5);
    }else{
        // Stage 2: particle X word 0x0304; speed byte 3; flash word 0x0102.
        check(weather.lightning_next==100+20+0x102);
        check(p.left[1]==180&&p.left[0]==174&&p.speed==6);
    }
    const auto slots=weather.slots;
    weather.leave_stage1();
    check(weather.lightning_frame==0&&weather.slots==slots);
    weather.tick(2,1,false,ring); // Other stages do not run either callback.
    check(weather.slots==slots&&ring.cursor==3);
}
}

int main(){try{
    stage1_warmup_and_cadence(false);
    stage1_warmup_and_cadence(true);
    backdrop_presentation();
    pages_and_capacity();
    lightning_and_order(0);
    lightning_and_order(1);
    std::cout<<"road_weather_checks="<<checks<<" failures=0\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
