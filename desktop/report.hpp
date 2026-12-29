#pragma once
#include <iomanip>
#include <sstream>

// Self-contained plots; the three audio elements refer to sibling files.
struct Report {
    struct Point {float peak[3],rms[3],pitch;int monitor,frames;};
    std::vector<Point> series;
    std::vector<float> timings;
    unsigned rescueFrames=0, freezeFrames=0;
    bool vocoder=false;
    void sample(const Stats& stats,const Block& b){
        vocoder=b.vocoder;
        if(b.frozen) freezeFrames+=b.n;
        if(b.rescue) rescueFrames+=b.n;
        series.push_back({{stats.peak[0],stats.peak[1],stats.peak[2]},
                          {stats.rms[0],stats.rms[1],stats.rms[2]},b.hz,b.mode,b.n});
        timings.push_back(b.us);
    }
    bool write(const fs::path& folder,uint32_t frames,int triggers,unsigned dropped,
               const float* peaks,const double* energy,const uint64_t* clips){
        if(series.empty()) return false;
        const char* colors[]={"#78c9ff","#c3a6ff","#93efb3"};
        const char* names[]={"DRY · 吉他干声","WET · 纯效果","OUT · 监听输出"};
        std::ofstream html(folder/"report.html");
        html<<std::fixed<<std::setprecision(2);
        html<<R"HTML(<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>vocoooder · 录音测量报告</title>
<style>
*{box-sizing:border-box}body{background:#10161c;color:#edf3fa;font:16px/1.65 system-ui,"Microsoft YaHei",sans-serif;max-width:1040px;padding:3%;margin:auto}
b{color:#93efb3;letter-spacing:.06em}header,article{background:#1b232d;padding:20px 26px;margin:18px 0;border-radius:16px}
h1,h2{margin:0}h2{font-size:18px}article div,header{display:flex;justify-content:space-between;flex-wrap:wrap;gap:8px}
strong{font-size:22px;display:block}svg{background:#0c1217;width:100%;height:92px;border-radius:8px;display:block;margin-top:12px}
small,p,header{color:#afbecf}small{display:flex;justify-content:space-between}audio{width:100%;height:32px;margin-top:8px}
em{color:#ffac8d;font-style:normal}a{color:#93efb3}header strong{color:white}
</style><b>Vocoooder )HTML"<<VOCO_VERSION<<R"HTML(　 /　 SESSION · WET ONLY</b><h1>录音测量报告</h1>
)HTML";
        std::sort(timings.begin(),timings.end());
        double sec=frames/double(SR);
        html<<"<header><div>时长<strong>"<<sec<<" s</strong></div><div>拨弦触发<strong>"<<triggers
            <<"</strong></div><div>处理耗时 P95<strong>"<<timings[(timings.size()-1)*95/100]
            <<" μs</strong></div><div>处理耗时峰值<strong>"<<timings.back()
            <<" μs</strong></div><div>队列丢块<strong>"<<dropped<<"</strong></div></header>";
#ifndef VOCO_SAMPLER
        if(vocoder) html<<"<p><b>声码器 · 24 频带</b>　吉他载波，采样调制。Freeze 保持约 "
            <<freezeFrames/double(SR)<<" 秒，按 5 ms 块统计。详情见 metrics.csv 的 freeze_active 列。</p>";
        else html<<"<p><b>采样变调 · TD-PSOLA</b>　自动续音介入约 "<<rescueFrames/double(SR)<<" 秒，按 5 ms 块统计。正常的元音循环不计入。详情见 metrics.csv 的 rescue_active 列。</p>";
#else
        html<<"<p><b>单音采样器 · Bellows MPM</b>　字头会在音高确认前先响。下图显示元音的播放目标音高。metrics.csv 中 head_wait_ms、vowel_wait_ms 分别为检测到拨弦后等待字头、元音的毫秒数，不含声卡延迟。</p>";
        html<<"<p>articulation_mode 记录拨弦时的发音档位（0 原版、1 字头、2 清晰）。zone_midi 为播放音区的 MIDI 根音，空闲为 −1。detail_end_ms 为原速辅音层计划结束位置，停弦或下一次拨弦可提前结束。</p>";
#endif
        if(dropped) html<<"<em>录音队列溢出，文件可能有缺口。</em>";
        html<<"<p>48 kHz · 24 bit · 单声道。三轨同步，使用相同的线性刻度。浅色外层为每列峰值，实色内层为同期均方根电平（RMS）。图形显示电平包络，无法用来判断单个周期的波形。试听前请调低音量。</p>";
        size_t width=std::min<size_t>(1000,series.size());
        auto axis=[&](){
            html<<"</svg><small><span>0 s</span><span>"<<sec*.5<<" s</span><span>"<<sec<<" s</span></small>";
        };
        for(int c=0;c<3;++c){
            html<<"<article><div><h2 style='color:"<<colors[c]<<"'>"<<names[c]<<"</h2><span>峰值 "
                <<db(peaks[c])<<" dBFS　 RMS "<<db(std::sqrt(energy[c]/frames))
                <<" dBFS　 接近满幅 "<<clips[c]<<" 点</span></div>";
            html<<"<svg viewBox='0 0 "<<width<<" 100' preserveAspectRatio='none'>";
            for(bool showRms:{false,true}){
                html<<"<path stroke='"<<colors[c]<<"' opacity='"<<(showRms?"1":"0.38")<<"' d='";
                for(size_t i=0;i<width;++i){
                    float peak=0;
                    double powerSum=0;
                    size_t samples=0;
                    for(size_t j=i*series.size()/width;j<(i+1)*series.size()/width;++j){
                        const auto& point=series[j];
                        peak=std::max(peak,point.peak[c]);
                        powerSum+=double(point.rms[c])*point.rms[c]*point.frames;
                        samples+=point.frames;
                    }
                    const double amp=showRms?std::sqrt(powerSum/samples):peak;
                    html<<"M"<<i+.5<<" "<<50-amp*49<<"v"<<98*amp;
                }
                html<<"'/>";
            }
            axis();
            html<<"<audio controls preload='none' src='"<<tracks[c]<<"'></audio></article>";
        }
        html<<"<article><h2>输入音高与监听状态</h2><p>纵轴从低到高为 65–1,040 Hz，按八度等距。底条分色表示静音（灰）、纯效果（绿）。</p>"
              "<svg viewBox='0 0 "<<width<<" 100' preserveAspectRatio='none'>";
        for(size_t i=0;i<width;++i){
            const auto& p=series[i*series.size()/width];
            html<<"<path stroke='"<<(p.monitor==0?"#526070":colors[p.monitor==1?0:2])<<"' d='M"<<i+.5<<" 92v8'/>";
            if(p.pitch>0) html<<"<path stroke='#ffc277' d='M"<<i+.5<<' '<<std::clamp(84-20*std::log2(p.pitch/65.),2.,84.)<<"v4'/>";
        }
        axis();
        html<<"</article><p>处理耗时按 5 ms 音频块统计，不含声卡往返延迟。接近满幅指绝对幅度 ≥ 0.99997，静音显示下限为 −120 dBFS。触发数为算法检测结果。保留同目录 WAV 可直接试听。</p>"
              "<a href='metrics.csv'>逐块 CSV</a>　<a href='summary.csv'>汇总 CSV</a><script>document.addEventListener('play',e=>{for(const a of document.querySelectorAll('audio'))if(a!==e.target)a.pause()},true)</script></html>";
        html.close();
        return html.good();
    }
};
