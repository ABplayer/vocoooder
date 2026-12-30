// SPDX-License-Identifier: GPL-2.0-only
// UI-thread only. Keep the installation self-contained and avoid per-frame image decoding.
#pragma once
namespace scene {
namespace gp=Gdiplus;
enum class View { Home, Desk, Empty, Editor };
void panels(HDC target,View view);
struct Room {
    ULONG_PTR token{};
    IStream* stream{};
    gp::Bitmap* photo{};
    HANDLE fonts[3]{};
    HDC cache{};
    HBITMAP surface{};
    HGDIOBJ previous{};
    int width{}, height{};
    View page{};
    Room(){
        gp::GdiplusStartupInput input;
        if(gp::GdiplusStartup(&token,&input,nullptr)!=gp::Ok)return;
        for(int id=201;id<=204;id++){
            auto key=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
            if(!key)continue;
            auto bytes=static_cast<BYTE*>(LockResource(LoadResource(nullptr,key)));
            auto n=SizeofResource(nullptr,key);
            if(!bytes||!n)continue;
            if(id==201){
                stream=SHCreateMemStream(bytes,n);
                if(stream)photo=gp::Bitmap::FromStream(stream);
            }else{
                DWORD count=0;
                fonts[id-202]=AddFontMemResourceEx(bytes,n,nullptr,&count);
            }
        }
    }
    void clear(){
        if(cache){
            SelectObject(cache,previous);
            DeleteObject(surface);DeleteDC(cache);cache=nullptr;
        }
    }
    ~Room(){
        clear();
        delete photo;
        if(stream)stream->Release();
        for(auto f:fonts)if(f)RemoveFontMemResourceEx(f);
        if(token)gp::GdiplusShutdown(token);
    }
    void paint(int w,int h,View view){
        if(!photo || !photo->GetWidth())return;
        if(!cache||w!=width||h!=height||page!=view){
            clear();
            cache=CreateCompatibleDC(dc);
            surface=CreateCompatibleBitmap(dc,w,h);
            previous=SelectObject(cache,surface);
            page=view;width=w;height=h;
            {
                gp::Graphics g(cache);
                g.Clear(gp::Color(31,23,17));
                g.SetInterpolationMode(gp::InterpolationModeHighQualityBilinear);
                float ratio=max(float(w)/photo->GetWidth(),float(h)/photo->GetHeight());
                int pw=int(ceil(photo->GetWidth()*ratio)),ph=int(ceil(photo->GetHeight()*ratio));
                gp::Rect bounds((w-pw)/2,(h-ph)/2,pw,ph);
                if(view==View::Home){
                    g.DrawImage(photo,bounds);
                    // The arch opens onto bright sky under the wordmark in wide windows.
                    if(w>h*1.48){
                        gp::LinearGradientBrush crown(gp::Point(0,0),gp::Point(0,h/4+1),
                            gp::Color(160,18,11,7),gp::Color(0,18,11,7));
                        g.FillRectangle(&crown,0,0,w,h/4);
                    }
                    // Shade the footer for contrast over the sunlit steps.
                    gp::LinearGradientBrush shade(gp::Point(0,h*3/4),gp::Point(0,h+1),
                        gp::Color(0,18,11,7),gp::Color(172,18,11,7));
                    g.FillRectangle(&shade,0,h*3/4,w,h-h*3/4);
                }else{
                    gp::Bitmap soft(48,32);
                    {
                        gp::Graphics small(&soft);
                        small.SetInterpolationMode(gp::InterpolationModeHighQualityBilinear);
                        small.DrawImage(photo,0,0,48,32);
                    }
                    g.SetInterpolationMode(gp::InterpolationModeBilinear);
                    g.DrawImage(&soft,bounds);
                    gp::SolidBrush shade(gp::Color(150,16,13,11));
                    g.FillRectangle(&shade,0,0,w,h);
                }
            }
            // Rasterize stationary glass once, outside the live waveform refresh.
            panels(cache,view);
        }
        BitBlt(dc,0,0,w,h,cache,0,0,SRCCOPY);
    }
};
Room* room=nullptr;
bool home=true, motion=true;
constexpr int toDesk=91,toHome=92,importFile=93,toggleMotion=94,slicingHelp=95;
void navigate(bool start){
    home=start;
    buttons.clear();hover=-1;
    InvalidateRect(win,nullptr,FALSE);
}
void glass(int x,int y,int w,int h,int r,int opacity,int border,HDC target=dc){
    gp::Graphics g(target);
    g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
    RECT a=rect(x,y,w,h);
    int d=px(2*r);
    gp::GraphicsPath p;
    p.AddArc(int(a.left),int(a.top),d,d,180,90);
    p.AddArc(int(a.right)-d,int(a.top),d,d,270,90);
    p.AddArc(int(a.right)-d,int(a.bottom)-d,d,d,0,90);
    p.AddArc(int(a.left),int(a.bottom)-d,d,d,90,90);
    p.CloseFigure();
    gp::SolidBrush fill(gp::Color(opacity,29,26,23));
    gp::Pen pen(gp::Color(border,255,248,233),1.f);
    g.FillPath(&fill,&p);g.DrawPath(&pen,&p);
}
void type(int x,int y,int w,int h,const wchar_t* s,int size,int weight=400,bool italic=false,
          UINT align=DT_CENTER,COLORREF color=fg){
    RECT a=rect(x,y,w,h);
    auto f=CreateFontW(-px(size),0,0,0,weight,italic,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,
        italic?L"Cormorant Garamond Medium":weight>500?L"Inter SemiBold":L"Inter");
    auto prev=SelectObject(dc,f);
    SetTextColor(dc,color);
    DrawTextW(dc,s,-1,&a,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(dc,prev);DeleteObject(f);
}
void brand(int x,int y,bool link){
    if(link)buttons.push_back({rect(x,y,191,46),toHome});
    COLORREF color=link&&hover==toHome?yellow:fg;
    const int bars[]={12,24,33,21,27,13};
    for(int i=0;i<6;i++){
        int h=bars[i];
        if(live||playing)h+=int(4*sin(.012*GetTickCount64()+i));
        box(x+6*i,y+23-h/2,4,h,color,2);
    }
    type(x+46,y,150,46,L"Vocoooder",25,600,false,DT_LEFT,color);
}
void link(int id,int x,int y,int w,int h,const wchar_t* name,bool enabled=true,bool active=false){
    if(enabled)buttons.push_back({rect(x,y,w,h),id});
    text(x,y,w,h,name,active||hover==id?fg:enabled?RGB(234,227,216):RGB(150,143,133),
         14,active?700:500,DT_CENTER);
    if(active)box(x+w/2-11,y+h-3,22,2,yellow,1);
}
void motes(int w,int h){
    // Independent, slow sunlit particles. The photograph stays still.
    gp::Graphics g(dc);
    g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
    double t=GetTickCount64()*.001;
    for(int i=1;i<=86;i++){
        double phase=fmod(i*.618034+t*(.018+.002*(i%9)),1.);
        float x=w*(.5+.47*sin(i*14.83)+.012*cos(i*94+t*.52));
        float y=h*(.88-.78*phase);
        int alpha=int(156*sin(phase*3.14159)*(.65+.35*cos(t*1.4+i)));
        float r=zoom*(.55+.35*(i%4));
        gp::SolidBrush light(gp::Color(alpha,255,236,188));
        g.FillEllipse(&light,x-r,y-r,2*r,2*r);
    }
}
void welcome(int w,int h){
    if(motion)motes(w,h);
    int l=36-int(dx/zoom),right=W-l,top=23-int(dy/zoom),foot=H-top-14;
    brand(l,top+4,false);

    link(toDesk,right-417,top+5,94,44,L"演奏台");
    link(90,right-323,top+5,100,44,L"WAV 切片");
    link(8,right-223,top+5,100,44,L"录音目录");
    button(importFile,right-119,top+7,112,40,L"打开 WAV",true,fg);

    type(60,245,960,100,L"Let your guitar",66);
    type(60,304,960,144,L"sing.",117,500,true);
    bool over=hover==toDesk;
    int grow=over?4:0;
    buttons.push_back({rect(449,482,182,53),toDesk});
    box(449-grow,482-grow/2,182+grow*2,53+grow,fg,14);
    text(464,482,122,53,L"进入演奏台",bg,16,700,DT_CENTER);
    text(579+grow,481,36,53,L"→",bg,22,500,DT_CENTER);

    type(l,foot-86,404,26,L"GUITAR   /   VOCAL SAMPLER",13,600,false,DT_LEFT);
    text(l,foot-51,620,25,L"用吉他弹出人声，音高跟随每一次拨弦。",fg,15,500);
    text(l,foot-26,620,25,custom.count?L"当前音色   /   "+activeName:
         L"直接使用内置音色，或拖入 WAV 自动切片。",fg,15,500);
    auto pill=[&](int id,int x,int y,int width,const wchar_t* label){
        buttons.push_back({rect(x,y,width,42),id});
        glass(x,y,width,42,16,hover==id?164:82,hover==id?255:188);
        text(x,y,width,42,label,fg,14,500,DT_CENTER);
    };
    pill(2,right-135,foot-94,135,L"演奏指南   ↗");
    pill(slicingHelp,right-161,foot-42,161,L"采样与切片   ↗");
    int x=right-214,y=foot-42;
    pill(toggleMotion,x,y,42,L"");
    if(motion){
        box(x+16,y+14,3,14,fg,1);box(x+23,y+14,3,14,fg,1);
    }else text(x,y,42,42,L"▶",fg,14,500,DT_CENTER);
}
} // namespace scene
