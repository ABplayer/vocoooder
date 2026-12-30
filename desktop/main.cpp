#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include "../dsp/bank.hpp"
#include <shlobj.h>
#include "audio.h"
#include "studio.hpp"
#include <string>
#include <sstream>
#include <iomanip>
#include <deque>
#ifdef VOCO_SAMPLER
#include <future>
#include <gdiplus.h>
#include <shlwapi.h>
#include "../sampler/slices.h"
void engine_bank(Engine*, const slices::Bank&);
slices::Bank custom;
int articulationMode=2;
constexpr const wchar_t* articulationNames[]={L"原版",L"字头",L"清晰"};
std::wstring activeName;
#endif

using namespace std;
using std::byte;
wstring fmt(double v,int digits=1){
    wostringstream s;
    s<<std::fixed<<setprecision(digits)<<v;
    return s.str();
}
wstring level(float v){return v<.00001f?L"−∞":fmt(db(v));}
wstring durationText(uint64_t frames){
    wchar_t s[64]; auto tenths=frames/(SR/10);
    swprintf(s,64,L"%02u:%02u.%u",unsigned(tenths/600),unsigned(tenths/10%60),unsigned(tenths%10));
    return s;
}
wstring fromUTF8(const char* s){
    int n=MultiByteToWideChar(CP_UTF8,0,s,-1,nullptr,0);
    if(!n) return L"?";
    wstring r(n,0);
    MultiByteToWideChar(CP_UTF8,0,s,-1,r.data(),n);
    r.pop_back();
    return r;
}
HWND win, combos[4];
fs::path baseDir;
#ifndef VOCO_SAMPLER
wstring message=L"先在 03 区选算法，再连接声卡。切换前需断开，默认使用声码器。可点「演示录制」试听。";
#else
wstring message=L"先关闭声卡直通，连接后点「纯效果」。拖入 WAV 或点「切片台」试听、框选并制作音色。";
#endif
unique_ptr<Studio> studio;
unique_ptr<Take> take;
vector<float> demo;
size_t demoPos=0;
bool sim=false, live=false, playing=false, ready=false;
int channel=0, mode=0, gateDB=-38, volumeDB=-12, note=0, playTrack=0;
bool automatic=true;
float thresholdDB=-38;
float pitch=0;
bool rescue=false, testUnpitched=false, useVocoder=true, frozen=false;
unsigned initialDrops=0;
ma_context ctx;
ma_device device;
ma_decoder decoder;
atomic<bool> ended{false};
atomic<uint64_t> played{0};
vector<ma_device_info> devices[2];
struct Trace {float peak[3],rms[3],us;};
deque<Trace> history;
float peakHold[3]{};
float maxUs=0;
uint64_t lastTick=0;
bool recordedVocoder=true;
bool recording(){return take && take->active;}
int choice(int c){return int(SendMessageW(combos[c],CB_GETCURSEL,0,0));}
void controls(){
    for(auto box:combos) EnableWindow(box,!(live||playing||sim));
}
void configure(){
    if(!studio) return;
    studio->mode=mode;
    studio->gate=gateDB;
    studio->automatic=automatic;
    studio->gain=volumeDB;
#ifdef VOCO_SAMPLER
    studio->style=articulationMode;
#endif
}

struct Resource {
    const unsigned char* p;
    size_t left;
    explicit Resource(int id){
        auto item=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
        p=(const unsigned char*)LockResource(LoadResource(nullptr,item));
        left=SizeofResource(nullptr,item);
    }
    template<class T> T read(){
        if(left<sizeof(T)) throw runtime_error("Resource truncated");
        T v; memcpy(&v,p,sizeof v);
        p+=sizeof v; left-=sizeof v;
        return v;
    }
};
vector<uint8_t> pack;
int slotCount=16;
#ifndef VOCO_SAMPLER
bool loadPack(const fs::path& path){
    ifstream f(path,ios::binary|ios::ate);
    auto len=f.tellg();
    if(len<12 || len>streamoff(vcb::limit)) return false;
    vector<uint8_t> data(static_cast<size_t>(len));
    vcb::Bank bank;
    if(!f.seekg(0).read(reinterpret_cast<char*>(data.data()),len)
       || !vcb::parse(data.data(),data.size(),bank)) return false;
    pack.swap(data);
    slotCount=bank.count;
    note=0;
    useVocoder=true;
    return true;
}
void choosePack(){
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW dlg{};
    dlg.lStructSize=sizeof dlg;
    dlg.hwndOwner=win;
    dlg.lpstrFile=path;
    dlg.nMaxFile=MAX_PATH;
    dlg.lpstrFilter=L"Vocoooder (*.vcb)\0*.vcb\0";
    dlg.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetOpenFileNameW(&dlg)){
        if(loadPack(path)) message=L"已加载 "+fs::path(path).filename().wstring()+L" · "+to_wstring(slotCount)+L" 片，建议用声码器。";
        else message=L"音色包损坏、超限或版本不符，保留原音色。";
    }
}
#endif
void prepare(){
    studio=make_unique<Studio>();
#ifndef VOCO_SAMPLER
    if(!pack.empty()){
        vcb::Bank view;
        if(!vcb::parse(pack.data(),pack.size(),view)) throw runtime_error("Invalid pack");
        for(unsigned i=0;i<view.count;i++){
            auto clip=view.slices[i];
            vector<float> v(clip.frames);
            for(unsigned j=0;j<clip.frames;j++) v[j]=clip.sample(j)/37500.f;
            engine_add(studio->engine.get(),v.data(),clip.frames,clip.root);
        }
    } else {
        Resource bank(101);
        for(int i=0;i<16;i++){
            int n=bank.read<int>();
            float root=bank.read<float>();
            if(n<1680 || n>int(bank.left/2)) throw runtime_error("Invalid bank");
            vector<float> v(n);
            for(float& x:v) x=bank.read<int16_t>()/37500.f;
            engine_add(studio->engine.get(),v.data(),n,testUnpitched?0.f:root);
        }
    }
    studio->vocoder=useVocoder;
    engine_set_vocoder(studio->engine.get(),useVocoder);
#else
    useVocoder=false;
    if(custom.count) engine_bank(studio->engine.get(),custom);
#endif
    configure();
    note=0; rescue=false; frozen=false; pitch=0; maxUs=0;
    history.clear();
    fill_n(peakHold,3,0.f);
}
void finishTake(){
    if(!recording()) return;
    unsigned lost=studio->dropped.load()-initialDrops;
    bool ok=take->close(lost);
    message=!ok?L"写入失败，请检查磁盘剩余空间与目录权限。":
        lost?L"录音有缺口，查看 summary.csv 的 dropped_blocks。":
        L"已保存三轨。打开录音目录后，双击 report.html 查看波形、音高与测量数据。";
}
bool beginTake(){
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t stamp[64];
    swprintf(stamp,64,L"%04d%02d%02d-%02d%02d%02d-%03d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    auto next=make_unique<Take>(); next->slotCount=slotCount;
    if(!next->open(baseDir/((sim?wstring(L"Demo-"):wstring(L"Take-"))+stamp),note)){
        message=L"无法创建录音。请检查「文档」目录是否可写，或选择其他目录。";
        return false;
    }
    take=move(next);
    recordedVocoder=useVocoder;
    initialDrops=studio->dropped.load();
    message=sim?L"演示使用内置模拟吉他，静默生成三轨。完成后可选择回放。":
        L"正在同步录制三轨。切换监听只影响 OUT，DRY 和 WET 继续独立录制。";
    return true;
}
void drain(){
    Block b;
    while(studio && studio->pop(b)){
        Stats s(b);
        Trace h{};
        for(int c=0;c<3;++c){
            h.peak[c]=s.peak[c]; h.rms[c]=s.rms[c];
            peakHold[c]=max(peakHold[c]*.982f,s.peak[c]);
        }
        h.us=b.us; history.push_back(h);
        if(history.size()>800) history.pop_front();
        maxUs=max(maxUs,b.us);
        thresholdDB=db(b.threshold);
        pitch=b.hz; note=b.note; rescue=b.rescue; frozen=b.frozen;
        if(recording() && (!take->append(b,s) || take->frames>=SR*60u*60u)){
            finishTake();
            if(take->frames>=SR*60u*60u) message=L"已达到单次 60 分钟上限，录音已结束。";
        }
    }
}
void addOption(int id,const wstring& name){
    SendMessageW(combos[id],CB_ADDSTRING,0,(LPARAM)name.c_str());
}
void scan(){
    if(ready) ma_context_uninit(&ctx);
    for(int i=0;i<2;++i){
        SendMessageW(combos[i],CB_RESETCONTENT,0,0);
        devices[i].clear();
    }
    ma_backend allowed[]={ma_backend_wasapi,ma_backend_winmm};
    ready=ma_context_init(allowed,2,nullptr,&ctx)==MA_SUCCESS;
    ma_device_info *out,*in;
    ma_uint32 no,ni;
    if(ready && ma_context_get_devices(&ctx,&out,&no,&in,&ni)==MA_SUCCESS){
        if(ni) devices[0].assign(in,in+ni);
        if(no) devices[1].assign(out,out+no);
    }
    for(int i=0;i<2;++i){
        int sel=0;
        for(auto& d:devices[i]){
            if(d.isDefault) sel=int(&d-devices[i].data());
            addOption(i,fromUTF8(d.name));
        }
        if(devices[i].empty()) addOption(i,i?L"未找到输出设备":L"未找到输入设备");
        SendMessageW(combos[i],CB_SETCURSEL,sel,0);
    }
}
void callback(ma_device*,void* dst,const void* src,ma_uint32 frames){
    auto input=static_cast<const float*>(src);
    studio->process(input?input+channel:nullptr,2,static_cast<float*>(dst),frames);
}
void playback(ma_device*,void* dst,const void*,ma_uint32 frames){
    ma_uint64 read=0;
    ma_decoder_read_pcm_frames(&decoder,dst,frames,&read);
    float* out=static_cast<float*>(dst);
    // Replay level is independent of the recorded mix. Start quietly.
    for(size_t i=0;i<2*read;i++) out[i]*=.35f;
    fill(out+2*read,out+2*frames,0.f);
    played+=read;
    if(read<frames) ended=true;
}
void stop(){
    if(live||playing) ma_device_uninit(&device);
    if(playing) ma_decoder_uninit(&decoder);
    if(sim||live) {studio->publish(); drain();}
    finishTake();
    live=playing=sim=false;
    pitch=0; rescue=false; frozen=false;
    controls();
}
bool openDevice(bool replay){
    if(!ready || choice(1)<0 || (!replay && choice(0)<0) || devices[1].empty() || (!replay && devices[0].empty())){
        message=L"未找到所需设备。请连接声卡后刷新。";
        return false;
    }
    auto cfg=ma_device_config_init(replay?ma_device_type_playback:ma_device_type_duplex);
    cfg.playback.pDeviceID=&devices[1].at(choice(1)).id;
    cfg.playback.format=ma_format_f32; cfg.playback.channels=2;
    if(!replay){
        channel=choice(2);
        cfg.capture.pDeviceID=&devices[0].at(choice(0)).id;
        cfg.capture.format=ma_format_f32; cfg.capture.channels=2;
    }
    cfg.sampleRate=SR;
    cfg.periodSizeInFrames=128u<<choice(3);
#ifdef VOCO_SAMPLER
    // Process the actual device callback size. Player accepts partial hops.
    if(!replay) cfg.noFixedSizedCallback=MA_TRUE;
#endif
    cfg.dataCallback=replay?playback:callback;
    auto result=ma_device_init(&ctx,&cfg,&device);
    if(result==MA_SUCCESS){
        result=ma_device_start(&device);
        if(result==MA_SUCCESS) return true;
        ma_device_uninit(&device);
    }
    message=L"无法启动声卡（"+to_wstring(result)+L"）。检查麦克风权限和独占占用，试用 512 帧。";
    return false;
}
void connect(){
    prepare();
    live=openDevice(false);
    if(live){
        lastTick=GetTickCount64();
        message=L"声卡已连接。拨弦检查 DRY 电平，点「纯效果」监听。请关闭声卡直通。";
    }
    controls();
}
void replay(int c){
    if(!take || !take->frames || recording()) return;
    bool same=playing && playTrack==c;
    stop();
    if(same){message=L"已停止回放。";return;}
    auto cfg=ma_decoder_config_init(ma_format_f32,2,SR);
    if(ma_decoder_init_file_w((take->folder/tracks[c]).c_str(),&cfg,&decoder)!=MA_SUCCESS){
        message=L"无法读取录音文件，请检查文件是否被移动。";return;
    }
    ended=false; played=0; playTrack=c;
    playing=openDevice(true);
    if(!playing) ma_decoder_uninit(&decoder);
    else message=L"回放中，实时采集已断开。再次点击当前轨停止，重新连接可继续录制。";
    controls();
}
void demoStart(){
    mode=2; volumeDB=-12; gateDB=-38;
    prepare();
    demoPos=0;
    sim=true;
    if(!beginTake()) sim=false;
    controls();
}
void demoStep(int frames){
    int n=min(frames,int(demo.size()-demoPos));
    studio->process(&demo[demoPos],1,nullptr,n);
    demoPos+=n;
    drain();
    if(demoPos==demo.size() || !recording()) stop();
}

constexpr int W=1080,H=794;
double zoom=1;
int dx=0,dy=0;
int px(int v){return int(round(v*zoom));}
RECT rect(int x,int y,int w,int h){return {dx+px(x),dy+px(y),dx+px(x+w),dy+px(y+h)};}
#ifdef VOCO_SAMPLER
constexpr COLORREF bg=RGB(22,19,17),panel=RGB(36,32,29),raised=RGB(65,58,53),
    fg=RGB(255,251,245),muted=RGB(207,197,184),green=RGB(184,222,193),
    yellow=RGB(255,198,120),red=RGB(255,138,118),blue=RGB(173,208,230),violet=RGB(227,188,245);
#else
constexpr COLORREF bg=RGB(11,14,21),panel=RGB(23,28,40),raised=RGB(43,51,70),
    fg=RGB(239,244,245),muted=RGB(166,181,194),green=RGB(150,237,180),
    yellow=RGB(255,206,128),red=RGB(255,118,106),blue=RGB(123,199,255),violet=RGB(197,166,255);
#endif
constexpr COLORREF colors[]={blue,violet,green};
HDC dc;
HFONT comboFont;
struct Button {RECT r; int id;};
vector<Button> buttons;
int hover=-1;
void box(int x,int y,int w,int h,COLORREF c,int radius=10){
    RECT r=rect(x,y,w,h);
    if(!radius){
        SetDCBrushColor(dc,c);FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));return;
    }
    auto b=CreateSolidBrush(c);
    auto old=SelectObject(dc,b);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,px(radius*2),px(radius*2));
    SelectObject(dc,old); DeleteObject(b);
}
HFONT font(int size,int weight){
    return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
}
void text(int x,int y,int w,int h,const wstring& s,COLORREF c=fg,int size=15,int bold=400,UINT align=DT_LEFT){
    RECT r=rect(x,y,w,h);
    auto f=font(size,bold);
    auto prev=SelectObject(dc,f);
    SetTextColor(dc,c);
    DrawTextW(dc,s.c_str(),-1,&r,align|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(dc,prev); DeleteObject(f);
}
void button(int id,int x,int y,int w,int h,const wstring& label,bool enabled=true,COLORREF c=raised){
    if(enabled) buttons.push_back({rect(x,y,w,h),id});
    auto ink=c==raised?fg:bg;
#ifdef VOCO_SAMPLER
    bool over=enabled&&id==hover;
    if(!enabled)c=RGB(49,44,40);
    else if(over)c=c==raised?RGB(95,82,69):c==fg?RGB(255,235,207):
        RGB((3*GetRValue(c)+255)/4,(3*GetGValue(c)+255)/4,(3*GetBValue(c)+255)/4);
    int radius=min(12,h/3);
    box(x,y-over,w,h,c,radius);
    text(x,y-over,w,h,label,enabled?ink:RGB(160,149,137),15,600,DT_CENTER);
#else
    if(enabled && id==hover){
        if(c==raised)c=RGB(65,78,100);
        else c=RGB((3*GetRValue(c)+255)/4,(3*GetGValue(c)+255)/4,(3*GetBValue(c)+255)/4);
    }
    box(x,y,w,h,enabled?c:RGB(33,41,49),7);
    text(x,y,w,h,label,enabled?ink:RGB(113,130,145),15,600,DT_CENTER);
#endif
}
void param(int id,int y,const wstring& title,const wstring& value){
    text(44,y,104,34,title,muted);
    button(id,158,y,36,34,L"−");
    text(194,y,88,34,value,fg,15,600,DT_CENTER);
    button(id+1,282,y,36,34,L"+");
}
void layout(){
    RECT r; GetClientRect(win,&r);
    zoom=max(.1,min(double(r.right)/W,double(r.bottom)/H));
    dx=(r.right-px(W))/2; dy=(r.bottom-px(H))/2;
    auto previous=comboFont;
    comboFont=font(15,400);
    for(int i=0;i<4;i++){
        SendMessageW(combos[i],WM_SETFONT,(WPARAM)comboFont,TRUE);
        SendMessageW(combos[i],CB_SETITEMHEIGHT,-1,px(25));
        MoveWindow(combos[i],dx+px(i==3?190:44),dy+px(i<2?162+i*64:290),
                   px(i<2?274:128),px(300),TRUE);
        SendMessageW(combos[i],CB_SETDROPPEDWIDTH,px(i<2?490:140),0);
    }
    if(previous) DeleteObject(previous);
    InvalidateRect(win,nullptr,FALSE);
}
void wave(int c,int y){
    auto col=colors[c];
    const wchar_t* titles[]={L"DRY    吉他干声",L"WET    纯效果",L"OUT    监听输出"};
    bool stopped=!live&&!sim;
    float pk=peakHold[c],r=history.empty()?0:history.back().rms[c];
    if(stopped && take && take->frames){
        pk=take->peaks[c];
        r=std::sqrt(take->energy[c]/take->frames);
    }
    text(386,y,180,24,titles[c],col,15,700);
    text(570,y,458,24,L"PEAK  "+level(pk)+L"     RMS  "+level(r)+L"  dBFS",
         pk>=.99997f?red:muted,14,500,DT_RIGHT);
    box(386,y+29,644,60,bg,6);
    for(int t=1;t<8;t++) box(386+t*80,y+29,1,60,panel,0);
    box(386,y+59,643,1,raised,0);
    auto brush=CreateSolidBrush(col);
    int n=int(history.size());
    for(int i=0;i<640;i++){
        int a=n-800+i*800/640,b=n-800+(i+1)*800/640;
        float amp=0;
        for(int j=max(a,0);j<b;j++) amp=max(amp,history[j].peak[c]);
        if(amp<.0001f) continue;
        int h=max(1,int(28*min(1.f,amp)));
        RECT v=rect(388+i,y+59-h,1,2*h);
        FillRect(dc,&v,brush);
    }
    DeleteObject(brush);
    box(386,y+94,644,4,raised,0);
    int fill=int(644*clamp((db(pk)+60.f)/60.f,0.f,1.f));
    if(fill>0) box(386,y+94,fill,4,pk>.99f?red:col,0);
}
#ifdef VOCO_SAMPLER
#include "../sampler/scene.hpp"
#include "../sampler/desk.hpp"
#include "../sampler/editor.hpp"
#endif
void paint(){
    RECT area; GetClientRect(win,&area);
    if(area.right<=0||area.bottom<=0) return;
    PAINTSTRUCT ps;
    HDC target=BeginPaint(win,&ps);
    dc=CreateCompatibleDC(target);
    auto bm=CreateCompatibleBitmap(target,area.right,area.bottom);
    auto old=SelectObject(dc,bm);
    SelectObject(dc,GetStockObject(NULL_PEN));
    SetBkMode(dc,TRANSPARENT);
    auto backdrop=CreateSolidBrush(bg);
    FillRect(dc,&area,backdrop); DeleteObject(backdrop);
    buttons.clear();
#ifdef VOCO_SAMPLER
    auto page=scene::home?scene::View::Home:!editor::visible?scene::View::Desk:
        editor::loaded()?scene::View::Editor:scene::View::Empty;
    scene::room->paint(area.right,area.bottom,page);
    if(scene::home)scene::welcome(area.right,area.bottom);
    else if(editor::visible) editor::draw();
    else desk::draw();
#else
    {
    int heights[]={12,24,38,19,29,12};
    for(int i=0;i<6;i++) box(26+7*i,42-heights[i]/2,4,heights[i],green,2);
    text(81,18,190,44,L"vocoooder",fg,30,700);
    text(265,25,210,32,L"实验工作台  /  " VOCO_VERSION,muted,15);
    text(480,25,230,32,sim?L"模拟输入  ·  48 kHz":playing?L"回放  "+durationText(played.load()):
         live?(ctx.backend==ma_backend_wasapi?L"WASAPI  ·  48 kHz":L"WinMM  ·  48 kHz"):L"声卡未连接",live||sim?green:muted,15,600,DT_RIGHT);
    button(1,736,23,148,38,L"演示录制  ·  8 s",!sim&&!live&&!playing);
    button(2,898,23,158,38,L"操作指南",!sim&&!live);
    box(24,86,316,310,panel);
    text(44,99,270,30,L"01    连接声卡",fg,19,700);
    text(44,134,270,24,L"吉他输入设备",muted,14);
    text(44,198,270,24,L"耳机 / 音箱输出设备",muted,14);
    text(44,262,136,24,L"输入通道",muted,14);
    text(190,262,138,24,L"请求缓冲",muted,14);
    button(3,44,342,82,38,L"刷新",!live&&!playing&&!sim);
    button(4,136,342,182,38,live?L"断开声卡":L"连接声卡",!playing&&!sim&&!recording(),live?raised:green);
    box(24,410,316,244,panel);
    text(44,423,128,30,L"02    监听",fg,19,700);
    wstring gateLabel=automatic?L"自动门限":L"固定门限";
    if(live||sim) gateLabel+=L" "+fmt(thresholdDB,0)+L" dB";
    button(26,155,421,163,34,gateLabel,!playing,automatic?green:raised);
    button(10,44,465,104,34,L"静音",!playing,mode==0?yellow:raised);
    button(12,156,465,162,34,L"纯效果  100%",!playing,mode==2?green:raised);
    param(20,511,automatic?L"门限基准":L"触发门限",to_wstring(gateDB)+L" dB");
    text(44,555,276,34,L"干声仅录制  ·  请关闭声卡直通",muted,15);
    param(24,599,L"监听音量",to_wstring(volumeDB)+L" dB");
    box(358,86,698,568,panel);
    text(382,99,157,30,L"03    实时信号",fg,19,700);
    if(!live && !sim && !playing){
        button(40,538,99,117,30,L"声码器",true,useVocoder?green:raised);
        button(41,663,99,117,30,L"采样变调",true,useVocoder?raised:green);
        button(42,787,99,118,30,L"导入音色",true);
    } else {
        const wchar_t* state=(playing?recordedVocoder:useVocoder)?(frozen?L"声码器    /    FREEZE 保持中":L"声码器    /    24 频带"):
                                         (rescue?L"采样变调    /    自动续音中":L"采样变调    /    TD-PSOLA");
        text(535,99,355,30,state,frozen||rescue?yellow:green,15,600,DT_RIGHT);
    }
    if(!live&&!sim&&!playing) button(43,914,99,116,30,L"恢复内置",!pack.empty());
    else button(5,914,99,116,30,L"回到首字",live||sim);
    box(382,142,648,70,bg,8);
    unsigned drops=studio?studio->dropped.load():0;
    wstring metrics[]={pitch?fmt(pitch)+L" Hz":L"—",note?to_wstring((note-1)%slotCount+1)+L" / "+to_wstring(slotCount):L"—",
        fmt(maxUs/1000,3)+L" ms",to_wstring(drops)};
    const wchar_t* labels[]={L"输入基频",L"当前音节",L"5 ms 处理峰值",L"队列丢块"};
    for(int i=0;i<4;i++){
        text(400+160*i,145,154,26,labels[i],muted,13);
        text(400+160*i,170,154,34,metrics[i],i==3&&drops?red:fg,21,600);
    }
    for(int c=0;c<3;c++) wave(c,224+115*c);
    button(6,386,582,164,48,recording()?L"停止并保存":L"开始录音",live||sim,red);
    text(568,582,178,48,durationText(take?take->frames:0),recording()?red:fg,25,700);
    text(740,582,286,48,recording()?L"REC   /   同步录制三轨":L"48 kHz    /    24 bit    /    WAV",muted,15,600,DT_RIGHT);
    box(24,669,1032,71,panel);
    text(44,685,160,38,L"04    对比回放",fg,18,700);
    const wchar_t* names[]={L"播放干声",L"播放效果",L"播放输出"};
    for(int c=0;c<3;c++) button(30+c,208+c*141,685,128,38,playing&&playTrack==c?L"停止回放":names[c],
        take&&take->frames&&!recording(),playing&&playTrack==c?colors[c]:raised);
    button(7,746,685,128,38,L"更改目录",!sim&&!live&&!playing);
    button(8,890,685,140,38,L"打开录音目录",!recording());
    text(28,750,1028,30,message,muted,14);
    }
#endif
    BitBlt(target,0,0,area.right,area.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,old); DeleteObject(bm); DeleteDC(dc);
    EndPaint(win,&ps);
}
void guide(){
    MessageBoxW(win,
#ifndef VOCO_SAMPLER
        L"连接前在 03 区选算法。声码器用吉他做载波，采样尾部自动 Freeze；采样变调沿用上一版。\n"
#else
        L"发音可随时切换，下一次拨弦生效。原版使用四音区，字头增加原速辅音，清晰再扩至 18 音区。\n"
        L"可直接使用内置音色。点「WAV 切片台」，拖动选区试听，回车加入切片，再点「应用到演奏」。\n"
#endif
        L"① 吉他接声卡 INST / Hi-Z，戴耳机，先调低音量并关闭 Direct Monitor。\n"
        L"选择输入、输出和吉他所在的通道，点「连接声卡」。建议同一声卡，48 kHz。\n\n"
        L"② 拨弦确认蓝色 DRY 有信号，强拨峰值建议 −12 至 −6 dBFS。\n"
        L"点「纯效果」监听。干声仅单独记录和回放，不混入实时输出。\n"
        L"默认自动门限。点门限按钮可改为固定，数值为当前实际门限。回到首字后，下一次拨弦从第 1 片开始。\n\n"
        L"③ 点「开始录音」，演奏后点「停止并保存」。静音时也录干声和纯效果。\n"
        L"④ 点击下方按钮分别回放最近一条录音，回放会断开输入。打开录音目录查看 report.html、WAV、"
        L"metrics.csv 和 summary.csv。单次最长 60 分钟，每分钟约 27 MB。\n\n"
#ifndef VOCO_SAMPLER
        L"未连接声卡时可点「演示录制」。该模式静默录制模拟信号，不采集麦克风。\n"
#endif
        L"处理耗时不包含声卡延迟。若有爆音，停止并断开后试用更大缓冲。",
        L"vocoooder   /   快速上手",MB_OK|MB_ICONINFORMATION);
}
void chooseDir(){
    IFileOpenDialog* dialog=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){
        dialog->SetOptions(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST);
        IShellItem* item=nullptr;
        if(SUCCEEDED(dialog->Show(win)) && SUCCEEDED(dialog->GetResult(&item))){
            PWSTR p=nullptr;
            if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&p))){
                baseDir=p; CoTaskMemFree(p);
                message=L"下次录音目录  "+baseDir.wstring();
            }
            item->Release();
        }
        dialog->Release();
    } else message=L"无法打开目录选择器。";
}
void action(int id){
#ifdef VOCO_SAMPLER
    if(editor::visible){editor::action(id);return;}
    if(id==scene::toHome&&!live&&!playing&&!sim){scene::navigate(true);return;}
    if(id==scene::toDesk){scene::navigate(false);return;}
    if(id==scene::toggleMotion){scene::motion=!scene::motion;InvalidateRect(win,nullptr,FALSE);return;}
    if(id==scene::slicingHelp){editor::action(105);return;}
    if(id==scene::importFile&&!live&&!playing&&!sim){
        editor::action(101);return;
    }
    if(id>=60 && id<64)desk::menu(id-60);
    if(id>=50 && id<=52 && !playing){
        articulationMode=id-50;
        message=wstring(articulationNames[articulationMode])+L"  ·  "+
            (articulationMode==0?L"四音区基准":articulationMode==1?L"四音区 + 原速辅音":L"18 音区 + 原速辅音")+
            L"。下一次拨弦生效。比较同一个字可先点「回到首字」。";
    }
    if(id==90 && !recording()&&!playing&&!sim){editor::show(true);return;}
#else
    if(!live&&!playing&&!sim){
        if(id==42) choosePack();
        if(id==43){pack.clear(); slotCount=16; note=0; message=L"已恢复内置合成音色。";}
    }
    if((id==40 || id==41) && !live && !playing && !sim){
        useVocoder=id==40;
        message=useVocoder?L"声码器 · 吉他载波 × 采样包络，自动 Freeze。连接声卡或演示录制后生效。":
                           L"采样变调 · 使用 TD-PSOLA 跟随吉他基频。连接声卡或演示录制后生效。";
    }
    if(id==1 && !live&&!playing&&!sim) demoStart();
#endif
    if(id==2 && !live&&!sim) guide();
    if(id==3 && !live&&!playing&&!sim) {scan(); message=L"已刷新设备列表。";}
    if(id==4 && !playing&&!sim&&!recording()){
        if(live) {stop(); message=L"声卡已断开。";}
        else {mode=0; connect();}
    }
    if(id==5 && studio) {studio->rewind=true; message=L"下一次拨弦从第 1 片开始。";}
    if(id==6 && (live||sim)){
        drain();
        if(sim) stop();
        else if(recording()) finishTake();
        else beginTake();
    }
    if(id==7 && !live&&!playing&&!sim) chooseDir();
    if(id==8 && !recording()){
        auto dir=take?take->folder:baseDir;
        error_code ec;
        fs::create_directories(dir,ec);
        if(ec || INT_PTR(ShellExecuteW(win,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            message=L"无法打开目录  "+dir.wstring();
    }
    if((id==10 || id==12) && !playing) mode=id-10;
    if(id==26 && !playing) automatic=!automatic;
    if(id==20||id==21) gateDB=clamp(gateDB+(id==20?-2:2),-66,-12);
    if(id==24||id==25) volumeDB=clamp(volumeDB+(id==24?-2:2),-48,0);
    if(id>=30 && id<=32) replay(id-30);
    configure();
    InvalidateRect(win,nullptr,FALSE);
}
int hit(LPARAM lp){
    POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    for(auto& b:buttons) if(PtInRect(&b.r,pt)) return b.id;
    return -1;
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:
        win=hwnd;
        for(auto& box:combos) box=CreateWindowW(L"COMBOBOX",nullptr,
            CBS_DROPDOWNLIST|WS_CHILD|WS_VISIBLE|WS_VSCROLL|WS_TABSTOP,0,0,0,0,win,nullptr,nullptr,nullptr);
        addOption(2,L"1   /   左"); addOption(2,L"2   /   右");
        for(auto s:{L"128 帧",L"256 帧",L"512 帧",L"1024 帧"}) addOption(3,s);
        SendMessageW(combos[2],CB_SETCURSEL,0,0);
#ifdef VOCO_SAMPLER
        SendMessageW(combos[3],CB_SETCURSEL,0,0);
#else
        SendMessageW(combos[3],CB_SETCURSEL,1,0);
#endif
#ifdef VOCO_SAMPLER
        for(auto combo:combos) ShowWindow(combo,SW_HIDE);
        DragAcceptFiles(win,TRUE);
#endif
        scan(); layout(); SetTimer(win,1,32,nullptr); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if(win && wp!=SIZE_MINIMIZED) layout(); return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)lp)->ptMinTrackSize={770,596}; return 0;
    case WM_PAINT: paint(); return 0;
    case WM_TIMER:{
#ifdef VOCO_SAMPLER
        if(scene::home){
            static ULONGLONG last=0;
            auto now=GetTickCount64();
            if(scene::motion&&now-last>=60&&!IsIconic(win)&&GetForegroundWindow()==win){
                last=now;InvalidateRect(win,nullptr,FALSE);
            }
            return 0;
        }
        if(editor::visible){editor::tick();return 0;}
#endif
        bool wasActive=sim||live||playing;
        if(sim) demoStep(1536);
        if(live){
            auto before=studio->tail.load();
            drain();
            if(before!=studio->tail.load()) lastTick=GetTickCount64();
            if(GetTickCount64()-lastTick>2000){
                stop(); message=L"输入已中断，已尝试保存录音。请检查设备并刷新。";
            }
        }
        if(playing && ended.load()) {stop();message=L"回放结束。继续录音请重新连接声卡。";}
        if(wasActive) InvalidateRect(win,nullptr,FALSE);
        return 0;
    }
#ifdef VOCO_SAMPLER
    case WM_DROPFILES:{
        auto files=reinterpret_cast<HDROP>(wp);
        wchar_t path[MAX_PATH]{};
        auto len=DragQueryFileW(files,0,nullptr,0);
        if(len>0&&len<MAX_PATH) DragQueryFileW(files,0,path,MAX_PATH);
        DragFinish(files);
        if(*path) editor::drop(path);
        return 0;
    }
    case WM_LBUTTONUP:case WM_CAPTURECHANGED:
        if(editor::visible)editor::mouse(msg,int((GET_X_LPARAM(lp)-dx)/zoom),int((GET_Y_LPARAM(lp)-dy)/zoom));
        return 0;
    case WM_MOUSEWHEEL:{
        POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd,&point);
        if(editor::visible)editor::wheel(int((point.x-dx)/zoom),int((point.y-dy)/zoom),GET_WHEEL_DELTA_WPARAM(wp));
        return 0;
    }
    case WM_KEYDOWN:
        if(lp&(1L<<30))return 0;
        if(editor::visible)editor::key(int(wp));
        else if(scene::home&&(wp==VK_RETURN||wp==VK_SPACE))action(scene::toDesk);
        else if(wp==VK_ESCAPE)action(scene::toHome);
        else if(wp=='O'&&(GetKeyState(VK_CONTROL)&0x8000))action(scene::importFile);
        return 0;
#endif
    case WM_MOUSEMOVE:{
#ifdef VOCO_SAMPLER
        if(editor::visible && editor::mouse(msg,int((GET_X_LPARAM(lp)-dx)/zoom),int((GET_Y_LPARAM(lp)-dy)/zoom))) return 0;
#endif
        int b=hit(lp);
        if(b>=0) SetCursor(LoadCursor(nullptr,IDC_HAND));
        if(hover!=b){hover=b; InvalidateRect(win,nullptr,FALSE);}
        return 0;
    }
    case WM_LBUTTONDOWN:
#ifdef VOCO_SAMPLER
        if(editor::visible && editor::mouse(msg,int((GET_X_LPARAM(lp)-dx)/zoom),int((GET_Y_LPARAM(lp)-dy)/zoom))) return 0;
#endif
        action(hit(lp));return 0;
    case WM_CLOSE:
#ifdef VOCO_SAMPLER
        editor::silence();
        if(editor::busy()) editor::job.wait();
#endif
        stop(); DestroyWindow(win); return 0;
    case WM_DESTROY:
        if(ready) ma_context_uninit(&ctx);
        DeleteObject(comboFont);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR args,int show){
    SetProcessDPIAware();
#ifndef VOCO_SAMPLER
    Resource data(102);
    while(data.left) demo.push_back(data.read<int16_t>()/32768.f);
    if(wstring(args)==L"--pack-test"){ if(!loadPack(L"test.vcb")) return 2; args=const_cast<LPWSTR>(L"--vocoder-test"); }
    testUnpitched=wstring(args)==L"--fallback-test";
    if(testUnpitched || wstring(args)==L"--self-test" || wstring(args)==L"--vocoder-test"){
        useVocoder=wstring(args)==L"--vocoder-test";
        baseDir=fs::current_path();
        demoStart();
        while(sim) demoStep(1536);
        return take && take->good() && fs::exists(take->folder/"report.html") && take->frames==demo.size() && take->triggers==16 ? 0 : 1;
    }
#else
    if(wstring(args)==L"--wav-test"){
        try{
            auto source=slices::load(L"input.wav",70);
            slices::save(source,L"test.vcs");
            auto restored=slices::load(L"test.vcs",70);
            editor::activate(slices::render(restored));
            ofstream report("cuts.csv");
            report<<"begin,end,center,hz,clarity,stableMs\n";
            for(auto& c:restored.cuts) report<<c.begin<<','<<c.end<<','<<c.center<<','<<c.root<<','<<c.clarity<<','<<c.stableMs<<'\n';
            args=const_cast<LPWSTR>(L"--sampler-test");
        }catch(...){return 3;}
    }
    if(wstring(args)==L"--sampler-test" || wstring(args)==L"--fixed-test"){
        ifstream test("test.f32",ios::binary);
        float x;
        while(test.read(reinterpret_cast<char*>(&x),sizeof x)) demo.push_back(x);
        if(demo.empty()) return 2;
        baseDir=fs::current_path();
        demoStart();
        while(sim) demoStep(1536);
        return take && take->good() && take->frames==demo.size() ? 0 : 1;
    }
#endif
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    wchar_t path[MAX_PATH]{};
    if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_PERSONAL|CSIDL_FLAG_CREATE,nullptr,0,path)))
        baseDir=fs::path(path)/L"Vocoooder";
    else baseDir=fs::current_path()/L"Vocoooder";
#ifdef VOCO_SAMPLER
    scene::Room room;
    scene::room=&room;
    BOOL animations=TRUE;
    if(SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animations,0))scene::motion=animations;
#endif
    WNDCLASSW wc{};
    wc.hInstance=inst; wc.lpfnWndProc=proc; wc.lpszClassName=L"VocoooderStudio";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hIcon=LoadIcon(nullptr,IDI_APPLICATION);
    RegisterClassW(&wc);
    RECT area; SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    double scale=min({GetDpiForSystem()/96.,(area.right-area.left-32.)/W,(area.bottom-area.top-72.)/H});
    DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN;
    RECT rc{0,0,int(W*scale),int(H*scale)};
    AdjustWindowRect(&rc,style,FALSE);
    int w=rc.right-rc.left,h=rc.bottom-rc.top;
    if(!CreateWindowW(wc.lpszClassName,L"Vocoooder " VOCO_VERSION,style,
        (area.left+area.right-w)/2,(area.top+area.bottom-h)/2,w,h,nullptr,nullptr,inst,nullptr)) return 1;
#ifdef VOCO_SAMPLER
    int argc=0;
    auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argv && argc==2) editor::drop(argv[1]);
    if(argv) LocalFree(argv);
#endif
    ShowWindow(win,show);
    MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    CoUninitialize();
    return 0;
}
