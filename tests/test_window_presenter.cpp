#include "window_presenter.hpp"
#include <iostream>
#include <vector>
unsigned checks=0;void check(bool b){++checks;if(!b)throw std::runtime_error("Atomic presentation contract failed");}
int main(){try{
    for(const auto dpi:{96u,144u,192u})for(bool crt:{false,true})
        for(const auto w:{80,320,640,800,1920})for(const auto h:{0,40,400,600,1080}){
            const auto layout=soew::layout_with_fps(w,h,crt,dpi);
            const auto v=layout.picture,base=soew::fit(w,h,crt);
            check(v.x==base.x&&v.y==base.y&&v.w==base.w&&v.h==base.h);
            if(IsRectEmpty(&layout.fps))continue;
            check(layout.fps.left>=v.x&&layout.fps.top>=v.y&&layout.fps.right==v.x+v.w&&
                layout.fps.bottom==v.y+v.h-MulDiv(8,dpi,96));
        }
    check(soew::layout_with_fps(800,600,true,96).picture.h==600); // An exact-fit image must not gain borders.
    soew::LogicRate rate;
    check(!rate.sample(0));
    for(unsigned quarter=0;quarter<=24;++quarter){
        const auto now=std::uint64_t(quarter)*250'000;
        // Deliberately vary timer batches while maintaining 56 steps/sec overall.
        rate.advanced(now,quarter%2?10:18);
        rate.sample(now);
        if(quarter<4)check(rate.hundredths()==0);
        if(quarter>=12)check(rate.hundredths()==5600);
    }
    check(rate.sample(6'750'000)&&rate.hundredths()==0);
    check(!rate.sample(8'000'000));
    HDC screen=GetDC(nullptr);if(!screen)throw std::runtime_error("No screen DC");HDC target=CreateCompatibleDC(screen);HBITMAP bitmap=CreateCompatibleBitmap(screen,800,600);auto original=SelectObject(target,bitmap);
    // GDI lazily initializes one process-cached stock object on first blit;
    // establish the leak baseline AFTER an identical warm-up lifecycle.
    {soew::WindowPresenter warmup;std::vector<std::uint32_t> fill(640*400,0x315779);warmup.prepare(target,800,600,fill,640,400,0,50,800,500);warmup.commit(target);GdiFlush();}
    {HBRUSH warm_brush=CreateSolidBrush(RGB(11,31,47));RECT full{0,0,800,600};FillRect(target,&full,warm_brush);DeleteObject(warm_brush);GdiFlush();}
    const DWORD baseline=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    {
        soew::WindowPresenter presenter;std::vector<std::uint32_t> pixels(640*400);
        for(unsigned i=0;i<240;++i){
            const bool wide=i%2==0;const int x=wide?0:80,y=wide?50:0,w=wide?800:640,h=wide?500:600;
            const COLORREF before=RGB(11,31,47);RECT full{0,0,800,600};HBRUSH brush=CreateSolidBrush(before);FillRect(target,&full,brush);DeleteObject(brush);
            const std::uint32_t rgb=0x315779+(i%16);std::fill(pixels.begin(),pixels.end(),rgb);
            check(presenter.prepare(target,800,600,pixels,640,400,x,y,w,h));GdiFlush();
            // Critical regression: prepare/scaling MUST NOT change target pixels.
            check(GetPixel(target,400,300)==before);check(GetPixel(target,0,0)==before);
            presenter.commit(target);GdiFlush();check(GetPixel(target,400,300)==RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255));check(GetPixel(target,0,0)==RGB(0,0,0));
        }
        check(!presenter.prepare(target,0,0,pixels,640,400,0,0,0,0));
        for(int size:{320,640,512,800}){check(presenter.prepare(target,size,size,pixels,640,400,0,0,size,size));presenter.commit(target);GdiFlush();check(GetPixel(target,size/2,size/2)!=CLR_INVALID);}
    }
    GdiFlush();const auto final_count=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);std::cout<<"gdi_baseline="<<baseline<<" gdi_final="<<final_count<<'\n';check(final_count==baseline);
    {
        soew::WindowPresenter presenter;std::vector<std::uint32_t> pixels(640*400,0x315779);
        for(bool crt:{false,true}){
            const auto layout=soew::layout_with_fps(800,600,crt,96);
            const auto v=layout.picture;
            check(presenter.prepare(target,800,600,pixels,640,400,v.x,v.y,v.w,v.h));
            presenter.draw_fps(layout.fps,560);presenter.commit(target);GdiFlush();
            const auto game=RGB(49,87,121),background=game;
            if(!crt)check(GetPixel(target,799,599)==RGB(0,0,0));
            for(int y:{v.y,v.y+v.h-1})check(GetPixel(target,v.x,y)==game);
            check(GetPixel(target,layout.fps.left,layout.fps.top)==background);
            unsigned ink=0;
            for(int y=layout.fps.top;y<layout.fps.bottom;++y)for(int x=layout.fps.left;x<layout.fps.right;++x)
                ink+=GetPixel(target,x,y)!=background;
            check(ink>0&&ink<500);
        }
    }
    SelectObject(target,original);DeleteObject(bitmap);DeleteDC(target);ReleaseDC(nullptr,screen);
    std::cout<<"presenter_checks="<<checks<<" failures=0 offscreen_prepare_target_unchanged=true\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
