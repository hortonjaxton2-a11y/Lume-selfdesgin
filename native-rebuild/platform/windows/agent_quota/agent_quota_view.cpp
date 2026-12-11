#include "platform/windows/agent_quota/agent_quota_view.h"
#include <algorithm>
#include <cmath>
namespace lume::platform::windows {
void DrawAgentQuota(WidgetCanvas& c,float width,float height,const agent_quota::Snapshot& s,float alpha){
    const float rows=static_cast<float>(std::max<size_t>(1,(s.items.size()+1)/2));
    const float rowGap=rows>4.f?4.f:8.f;
    const float rowH=(height-38-12-(rows-1)*rowGap)/rows;
    const bool tall=(rows==2&&height>=196)||rowH>=74;
    const float pad=tall?21.f:18.f,gap=tall?30.f:22.f,column=(width-2*pad-gap)/2;
    const std::wstring status=s.demo?L"演示":s.live?L"实时":L"采样中";
    c.Text(L"Agent 额度",{pad,13,column,18},tall?13.f:12.f,0xffffff,alpha,true);
    c.Text(status,{width-pad-column,13,column,18},10,0xffffff,.64f*alpha,false,WidgetTextAlign::Right);
    const float dotX=width-pad-c.MeasureText(status,10,false)-10.5f;
    c.Rounded({dotX,20,4,4},2,s.live?0x79e6b3:0xffb875,alpha);
    if(s.hasBattery&&s.batteryPct){
        const auto pct=static_cast<int>(*s.batteryPct);
        const auto text=std::to_wstring(pct)+L"%";
        const float right=dotX-12,w=c.MeasureText(text,10.5f,false),x=right-w-3.5f;
        c.Text(text,{right-column,13,column,18},10.5f,0xffffff,.78f*alpha,false,WidgetTextAlign::Right);
        if(s.onAC)c.Polygon({x-2,17.5f,x-7,23,x-4,23,x-5,26.5f,x,21,x-3,21},0x79e6b3,alpha);
        else {
            const auto ink=pct<=20?0xff7a7au:0xffffffu;
            const float a=pct<=20?alpha:.7f*alpha;
            c.Line(x-11,19,x-2,19,ink,a);c.Line(x-2,19,x-2,25,ink,a);
            c.Line(x-2,25,x-11,25,ink,a);c.Line(x-11,25,x-11,19,ink,a);
            c.Line(x,21,x,23,ink,a);
        }
    }
    for(size_t i=0;i<s.items.size();++i){
        const auto& item=s.items[i];
        const float x=pad+static_cast<float>(i%2)*(column+gap);
        const float y=38+static_cast<float>(i/2)*(rowH+rowGap)+std::max(0.f,(rowH-(tall?53.f:42.f))/2);
        const bool valid=item.pct.has_value();
        const double pct=std::clamp(item.pct.value_or(0),0.,100.);
        const auto value=valid?std::to_wstring(std::lround(pct))+L"%":L"--";
        const float valueReserve=tall?66.f:54.f;
        c.Text(item.label,{x,y+(tall?6.1f:4.5f),std::max(1.f,column-valueReserve),16},tall?12.f:11.f,0xffffff,.82f*alpha);
        c.Text(value,{x,y,column,tall?25.f:21.f},tall?21.f:17.f,0xffffff,(valid?1.f:.48f)*alpha,true,WidgetTextAlign::Right);
        const float barY=y+(tall?30.f:24.f);
        c.Rounded({x,barY,column,4},2,0xffffff,(valid?.16f:.095f)*alpha);
        if(pct>0)c.Rounded({x,barY,std::max(4.f,column*static_cast<float>(pct)/100),4},2,pct<=20?0xff7a7a:item.color,alpha);
        std::wstring sub=item.sub;
        if(!valid)sub=L"暂未同步";
        else if(sub.empty())sub=pct>=99.5?L"满额可用":L"剩余额度";
        else if(sub.back()==L'后')sub+=L"重置";
        c.Text(sub,{x,y+(tall?41.f:31.f),column,13},tall?10.f:9.5f,0xffffff,(valid?.65f:.48f)*alpha);
    }
}
}
