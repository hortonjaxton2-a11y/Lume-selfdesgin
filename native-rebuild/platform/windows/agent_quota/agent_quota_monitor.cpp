#include "platform/windows/agent_quota/agent_quota_monitor.h"
#include "platform/windows/agent_quota/agent_quota_cache.h"
#include <windows.h>

namespace lume::agent_quota {
using namespace std::chrono_literals;
Monitor::Monitor(std::function<void()> notify):notify_(std::move(notify)){}
Monitor::~Monitor(){Stop();}
bool Monitor::Start(){
    if(Running())return true;
    std::wstring home(32768,L'\0');
    auto size=GetEnvironmentVariableW(L"USERPROFILE",home.data(),static_cast<DWORD>(home.size()));
    if(!size||size>=home.size())return false;
    home.resize(size);profile_=home;directory_=profile_/L".agent-widget";
    {
        std::lock_guard guard(mutex_);
        latest_=BuildSnapshotFromDisk(directory_);
        running_=true;refresh_=false;update_=false;pollDue_=true;
    }
    try {
        tick_=std::thread(&Monitor::Tick,this);poll_=std::thread(&Monitor::Poll,this);
    }catch(const std::system_error&){Stop();return false;}
    return true;
}
void Monitor::Stop(){
    {std::lock_guard guard(mutex_);running_=false;}
    wake_.notify_all();
    if(poll_.joinable())poll_.join();
    if(tick_.joinable())tick_.join();
}
bool Monitor::Running() const {std::lock_guard guard(mutex_);return running_;}
Snapshot Monitor::Latest() const {std::lock_guard guard(mutex_);return latest_;}
void Monitor::RefreshNow(){
    {std::lock_guard guard(mutex_);refresh_=true;}
    wake_.notify_all();
}
void Monitor::SetActive(bool visible){
    {
        std::lock_guard guard(mutex_);
        if(active_==visible)return;
        active_=visible;
        if(visible){update_=true;pollDue_=true;}
    }
    wake_.notify_all();
}
void Monitor::Tick(){
    std::unique_lock lock(mutex_);
    while(running_){
        wake_.wait(lock,[this]{return !running_||active_;});
        if(!running_)break;
        wake_.wait_for(lock,5s,[this]{return !running_||!active_||update_;});
        if(!running_||!active_)continue;
        update_=false;
        lock.unlock();
        auto snapshot=BuildSnapshotFromDisk(directory_);
        lock.lock();
        latest_=std::move(snapshot);
        lock.unlock();notify_();lock.lock();
    }
}
void Monitor::Poll(){
    std::unique_lock lock(mutex_);
    while(running_){
        wake_.wait(lock,[this]{return !running_||active_;});
        if(!running_)break;
        wake_.wait_for(lock,60s,[this]{return !running_||!active_||pollDue_||refresh_;});
        if(!running_||!active_)continue;
        bool force=refresh_;refresh_=false;pollDue_=false;
        lock.unlock();
        FetchQuotas(profile_,force,[this]{std::lock_guard guard(mutex_);return running_&&active_;});
        lock.lock();update_=true;wake_.notify_all();
    }
}
}
