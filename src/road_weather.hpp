#pragma once
#include "core_contract.hpp"
#include "enemy_math.hpp"
#include <array>
#include <cstdint>

namespace soew {
// TH02 MAIN's shared road particle pool and random-consuming weather callbacks.
// Presentation uses the same weather state, never a second random stream.
struct RoadWeather {
    struct Particle {
        enum Flag : std::uint8_t { Free=0, Live=1, Erase=2 };
        Flag flag=Free;
        std::array<std::int16_t,2> left{},top{};
        std::int16_t speed=0;
        bool operator==(const Particle &) const=default;
    };
    std::array<Particle,50> slots{};
    std::uint16_t stage1_counter=0,stage2_counter=0;
    std::uint16_t lightning_frame=0,lightning_next=0;

    void winter_palette(std::array<std::array<std::uint8_t,3>,16> &colors)const{
        if(stage1_counter<2)return;
        const unsigned t=stage1_counter>=1000?512:stage1_counter;
        // MAIN 10197–10247: the original values wrap as bytes.
        colors[8]={176,std::uint8_t(144+t/16),std::uint8_t(144+t/8)};
        colors[13]={std::uint8_t(160-t/16),std::uint8_t(160-t/16),std::uint8_t(255-t/4)};
        if(stage1_counter>=1000)colors[14]={224,192,176};
    }
    template<class Put> void draw_particles(unsigned page,const Put &put)const{
        for(const auto &p:slots)if(p.flag==Particle::Live&&p.left[page]>=32&&p.left[page]<416&&p.top[page]<384)
            put(p.left[page],p.top[page],2);
    }
    void start_stage1_weather(){stage1_counter=1;}
    void start_lightning(){lightning_frame=1;}
    // rika_end resets the lightning clock, not either particle page (10705–10717).
    void leave_stage1(){lightning_frame=0;}

    void tick(int stage,unsigned back,bool reduced,RandomRing &rng){
        if(stage!=0&&stage!=1)return;
        // sub_13513 (10015–10090), before sub_13671 or sub_140AE (1597–1600).
        // The just-erased slot is already eligible for this frame's spawn.
        for(auto &p:slots){
            if(p.flag==Particle::Erase)p.flag=Particle::Free;
            else if(p.flag==Particle::Live){p.left[back]=p.left[back^1];p.top[back]=p.top[back^1];}
        }
        if(stage==0){
            // sub_13671 (10184–10286): the palette warmup completes at 512.
            // Its last step arms lightning but does not run the storm callback.
            if(stage1_counter<999&&stage1_counter){
                if(++stage1_counter>=512){stage1_counter=1000;start_lightning();}
                return;
            }
            if(stage1_counter<1000)return;
            lightning(rng);
            if(++stage1_counter>1002+(reduced?2:0)){
                spawn(rng);
                stage1_counter=1000;
            }
        }else{
            // sub_140AE (11263–11292): always spawn on even counter values,
            // including reduced-effects mode, and before consuming lightning RNG.
            if((++stage2_counter&1)==0)spawn(rng);
            lightning(rng);
        }
        for(auto &p:slots){
            if(p.flag!=Particle::Live)continue;
            p.left[back]=std::int16_t(p.left[back]-p.speed);
            p.top[back]=std::int16_t(p.top[back]+p.speed);
            // Off-bottom and off-right particles still occupy slots; only X
            // crossing the left edge sets the flag here (10142–10153).
            if(p.left[back]<32)p.flag=Particle::Erase;
        }
    }
private:
    void spawn(RandomRing &rng){
        const auto left=std::int16_t(48+rng.next16()%640);
        for(auto &p:slots){
            if(p.flag!=Particle::Free)continue;
            p.flag=Particle::Live;p.left.fill(left);p.top.fill(16);
            p.speed=std::int16_t(3+rng.masked(3));
            return;
        }
    }
    void lightning(RandomRing &rng){
        // sub_1403E (11213–11256): elapsed and schedule are 16-bit words.
        if(!lightning_frame)return;
        if(lightning_frame==1)lightning_next=100;
        ++lightning_frame;
        if(lightning_frame>=lightning_next&&lightning_frame<std::uint16_t(lightning_next+8)&&
           lightning_frame==std::uint16_t(lightning_next+7))
            lightning_next=std::uint16_t(lightning_next+20+(rng.next16()&1023));
    }
};

// IxinorTyan's stage_ambient inspired the presentation split. These counters
// follow MAIN sub_10E95 rather than the fork's interpolated ring and light pulse.
struct Stage3Backdrop {
    unsigned age=0,radius=0;
    std::uint8_t angle=0;
    std::array<std::uint8_t,3> color{};
    bool tick(){
        ++age;
        if(age>=169&&age<200){radius=0;angle=0;}
        if(age>=200&&age<1000){
            const unsigned band=(age-200)/200;
            radius=(age-200)%200;
            const auto level=std::uint8_t(200+100*band-age/2);
            color={std::uint8_t((band==0||band==3)?level:0),std::uint8_t(band==1?level:0),std::uint8_t(band>=2?level:0)};
            angle=std::uint8_t(angle+((band&1)?-1:1));
        }else if(age==1000)age=200; // The original redraws the previous ring on this tick.
        return age==168;
    }
    bool shaking()const{return age>=169&&age<200;}
    unsigned shift(bool reduced)const{return !reduced&&shaking()?16*(age&1):0;}
    unsigned tone(bool reduced)const{return !reduced&&age>=169&&age<=180?100+70*(age&1):100;}
    template<class Put> void draw(const Put &put)const{
        if(age<169)return;
        for(unsigned i=0;i<256;i+=4){
            const auto v=enemy_vector(angle+i,int(radius));put(224+v[0],200+v[1]);
        }
    }
};

struct MarisaBackdrop {
    struct Star {int x=0,y=0;std::uint8_t angle=0,speed=0,size=0;bool live=false;};
    std::array<Star,30> stars{};
    unsigned color=9,cycle=0;
    // MAIN 25015–25058 supplies the existing shared RNG draw. This layer
    // cannot consume RNG, even when all 30 slots are occupied.
    void tick(unsigned frame,const std::optional<std::uint16_t> sample){
        if(sample){
            const int x=32+*sample%384;
            for(auto &s:stars)if(!s.live){s={x*16,16*16,std::uint8_t(64+(224-x)/3),24,1,true};break;}
        }
        if(!(frame&31)){
            constexpr std::array<unsigned,6> colors={10,12,13,13,12,10};
            cycle=(cycle+1)%colors.size();color=colors[cycle];
        }
        for(auto &s:stars)if(s.live){
            s.speed=std::uint8_t(s.speed+4);
            const auto v=enemy_vector(s.angle,s.speed);
            s.x+=v[0];s.y+=v[1];
            const int x=enemy_shift8(s.x*16), y=enemy_shift8(s.y*16);
            if(x<=24||x>=416||y<=8||y>=384){s.live=false;continue;}
            s.size=std::uint8_t(s.speed>96?5:s.speed>72?4:s.speed>48?3:s.speed>24?2:1);
        }
    }
    template<class Put> void draw(unsigned page,bool reduced,const Put &put)const{
        for(unsigned i=0;i<stars.size();++i){
            const auto &s=stars[i];
            if(s.live&&(!reduced||(i&1)==page))put(enemy_shift8(s.x*16),enemy_shift8(s.y*16),s.size);
        }
    }
};
}
