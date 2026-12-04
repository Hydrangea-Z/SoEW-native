#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <span>
#include <cstdint>
#include <cwchar>
#include <deque>
#include <stdexcept>
namespace soew {
struct Viewport { int x,y,w,h; };
inline Viewport fit(int w,int h,bool crt){
    if(w<=0||h<=0)return {0,0,0,0};
    const int aw=crt?4:8,ah=crt?3:5;
    int rw=w,rh=static_cast<int>(static_cast<long long>(w)*ah/aw);
    if(rh>h){rh=h;rw=static_cast<int>(static_cast<long long>(h)*aw/ah);}
    return {(w-rw)/2,(h-rh)/2,rw,rh};
}
struct WindowLayout { Viewport picture; RECT fps; };
inline WindowLayout layout_with_fps(int width,int height,bool crt,unsigned dpi){
    const auto picture=fit(width,height,crt);
    const int h=MulDiv(22,dpi,96),w=MulDiv(96,dpi,96),lift=MulDiv(8,dpi,96);
    if(h<=0||w<=0||picture.w<w||picture.h<h+lift)return {picture,{}};
    const int right=picture.x+picture.w,bottom=picture.y+picture.h-lift;
    return {picture,{right-w,bottom-h,right,bottom}};
}
// Only executed ticks feed the meter. Use a rolling three-second average,
// refreshed every quarter second with a monotonic microsecond timebase.
class LogicRate {
    struct Sample {std::uint64_t time,frames;};
    std::deque<Sample> samples_;
    std::uint64_t frames_=0,last_tick_=0;
    unsigned hundredths_=0;
public:
    bool reset(){const bool visible=hundredths_!=0;samples_.clear();frames_=last_tick_=0;hundredths_=0;return visible;}
    void advanced(std::uint64_t now,unsigned count){if(count){frames_+=count;last_tick_=now;}}
    unsigned hundredths()const{return hundredths_;}
    bool sample(std::uint64_t now){
        if(!frames_||now-last_tick_>=750'000)return reset();
        if(!samples_.empty()&&now-samples_.back().time<250'000)return false;
        samples_.push_back({now,frames_});
        while(samples_.size()>1&&now-samples_[1].time>=3'000'000)samples_.pop_front();
        const auto elapsed=now-samples_.front().time;
        if(elapsed<1'000'000)return false;
        const auto next=static_cast<unsigned>(((frames_-samples_.front().frames)*100'000'000+elapsed/2)/elapsed);
        const bool changed=next!=hundredths_;
        hundredths_=next;return changed;
    }
};
// Window DC is touched ONLY by commit(). All clears/scaling happen offscreen.
// Reuse the client-sized bitmap; never expose a black intermediate paint.
class WindowPresenter {
    HDC memory_=nullptr;
    HBITMAP bitmap_=nullptr;
    HGDIOBJ original_=nullptr;
    int width_=0,height_=0;
public:
    WindowPresenter()=default;
    WindowPresenter(const WindowPresenter&)=delete;
    WindowPresenter& operator=(const WindowPresenter&)=delete;
    ~WindowPresenter(){reset();}
    void reset(){
        if(memory_&&original_)SelectObject(memory_,original_);
        if(bitmap_)DeleteObject(bitmap_);
        if(memory_)DeleteDC(memory_);
        memory_=nullptr;bitmap_=nullptr;original_=nullptr;width_=height_=0;
    }
    bool prepare(HDC reference,int width,int height,std::span<const std::uint32_t> pixels,int frame_w,int frame_h,int x,int y,int view_w,int view_h){
        if(width<=0||height<=0)return false;
        if(frame_w<=0||frame_h<=0||pixels.size()!=std::size_t(frame_w)*frame_h||x<0||y<0||view_w<0||view_h<0||x+view_w>width||y+view_h>height)throw std::runtime_error("Invalid presentation dimensions");
        if(width!=width_||height!=height_||!memory_){
            HDC next=CreateCompatibleDC(reference);if(!next)throw std::runtime_error("Presentation DC allocation failed");
            HBITMAP next_bitmap=CreateCompatibleBitmap(reference,width,height);
            if(!next_bitmap){DeleteDC(next);throw std::runtime_error("Presentation bitmap allocation failed");}
            HGDIOBJ next_original=SelectObject(next,next_bitmap);
            if(!next_original||next_original==HGDI_ERROR){DeleteObject(next_bitmap);DeleteDC(next);throw std::runtime_error("Presentation bitmap selection failed");}
            reset();memory_=next;bitmap_=next_bitmap;original_=next_original;width_=width;height_=height;
        }
        RECT full{0,0,width,height};if(!FillRect(memory_,&full,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))))throw std::runtime_error("Offscreen clear failed");
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=frame_w;info.bmiHeader.biHeight=-frame_h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        SetStretchBltMode(memory_,COLORONCOLOR);
        if(view_w&&view_h){const auto result=StretchDIBits(memory_,x,y,view_w,view_h,0,0,frame_w,frame_h,pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);if(result==static_cast<int>(GDI_ERROR)||result==0)throw std::runtime_error("Offscreen image scaling failed");}
        return true;
    }
    void append(std::span<const std::uint32_t> pixels,int frame_w,int frame_h,int x,int y,int view_w,int view_h){
        if(!memory_||frame_w<=0||frame_h<=0||pixels.size()!=std::size_t(frame_w)*frame_h||x<0||y<0||view_w<0||view_h<0||x+view_w>width_||y+view_h>height_)throw std::runtime_error("Invalid extra panel dimensions");
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=frame_w;info.bmiHeader.biHeight=-frame_h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        if(view_w&&view_h){const auto result=StretchDIBits(memory_,x,y,view_w,view_h,0,0,frame_w,frame_h,pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);if(result==int(GDI_ERROR)||result==0)throw std::runtime_error("Extra panel scaling failed");}
    }
    void draw_fps(RECT box,unsigned hundredths){
        if(!memory_||!hundredths||IsRectEmpty(&box))return;
        wchar_t text[32]{};
        if(std::swprintf(text,32,L"%u.%02u FPS",hundredths/100,hundredths%100)<0)return;
        const int state=SaveDC(memory_);
        if(!state)return;
        IntersectClipRect(memory_,box.left,box.top,box.right,box.bottom);
        box.right-=4;
        SelectObject(memory_,GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(memory_,TRANSPARENT);
        constexpr auto format=DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX;
        auto shadow=box;OffsetRect(&shadow,1,1);
        SetTextColor(memory_,RGB(28,28,28));
        DrawTextW(memory_,text,-1,&shadow,format);
        SetTextColor(memory_,RGB(220,220,220));
        DrawTextW(memory_,text,-1,&box,format);
        RestoreDC(memory_,state);
    }
    void commit(HDC target){
        if(!memory_||!BitBlt(target,0,0,width_,height_,memory_,0,0,SRCCOPY))throw std::runtime_error("Frame presentation failed");
    }
};
}
