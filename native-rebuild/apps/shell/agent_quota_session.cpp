#include "apps/shell/agent_quota_session.h"
#include "apps/shell/widget_session_common.h"
#include "core/widget/widget_preferences_store.h"
#include "platform/windows/local_settings_file_store.h"
#include "platform/windows/agent_quota/agent_quota_monitor.h"
#include "platform/windows/agent_quota/agent_quota_view.h"
#include "platform/windows/widget_ui/native_widget_window.h"
#include <atomic>
#include <utility>
namespace lume::shell {
using namespace platform::windows;
namespace {
constexpr widget::Limits Limits{400,318,320,248,720,720};
}
struct AgentQuotaSession::Impl{
    Impl(HINSTANCE instance,std::string path,Notify notify,std::function<void()> settings,settings::IFileStore* files):
        path(std::move(path)),notify(std::move(notify)),openSettings(std::move(settings)),
        store(files?*files:localFiles,Limits),loaded(store.Load(this->path)),prefs(loaded.value),
        window(instance,L"Lume Agent 额度",Limits,Ports()),monitor([this]{
            const auto hwnd=target.load();
            if(hwnd&&!pending.exchange(true)&&!PostMessageW(hwnd,NativeWidgetWindow::UpdateMessage,0,0))pending=false;
        }){}
    WidgetWindowPorts Ports(){
        WidgetWindowPorts ports{
            [this](WidgetCanvas& c,float w,float h){DrawAgentQuota(c,w,h,sample);},
            [this](WidgetAction a,const auto& bounds){Native(a,bounds);},
            [this]{Updated();},
            [this]{if(!stopped&&!applying&&this->notify)this->notify(State(),false);}
        };
        ports.contentVisibilityChanged=[this](bool visible){monitor.SetActive(visible);};
        ports.glassScope=lume::platform::windows::glass_scope::AgentQuota;
        ports.canRefresh=true;
        ports.supportsNoMaterial=true;
        return ports;
    }
    ~Impl(){Shutdown();}
    std::wstring State(bool applied=false,bool saved=false)const{
        return widget_session::StateJson({"agentQuota",prefs.enabled,Running(),prefs.locked,prefs.transparent?"none":prefs.frosted?"frosted-glass":"liquid-glass",window.MaterialState(),loaded.state,error,prefs.width,prefs.height,applied,saved});
    }
    bool Running()const{return window.Handle()!=nullptr&&monitor.Running();}
    void StopRuntime(){
        target=nullptr;monitor.Stop();pending=false;sample={};
        const auto hwnd=window.Handle();MSG message{};
        if(hwnd)while(PeekMessageW(&message,hwnd,NativeWidgetWindow::UpdateMessage,NativeWidgetWindow::UpdateMessage,PM_REMOVE)){}
        window.Stop();
    }
    bool Runtime(const widget::Preferences& value){
        if(!value.enabled){StopRuntime();return window.Configure(value);}
        if(!monitor.Running()){
            monitor.SetActive(false);
            if(!monitor.Start())return false;
            sample=monitor.Latest();
        }
        if(!window.Configure(value)||!window.Start()){StopRuntime();return false;}
        target=window.Handle();
        monitor.SetActive(window.ContentVisible());
        return true;
    }
    bool Restore(){
        if(stopped)return false;
        applying=true;const bool ok=Runtime(prefs);applying=false;
        if(!ok){const bool layer=window.PlacementFailed();StopRuntime();error=layer?L"layer":L"runtime";}
        return ok;
    }
    bool Apply(widget::Preferences next){
        if(stopped||applying)return false;
        applying=true;const auto previous=prefs;
        if(!Runtime(next)){const bool layer=window.PlacementFailed();Runtime(previous);error=layer?L"layer":L"runtime";applying=false;return false;}
        if(next.enabled){const auto bounds=widget::Clamped(window.PreferredBounds(),Limits);next.x=bounds.x;next.y=bounds.y;next.placed=bounds.placed;next.width=bounds.width;next.height=bounds.height;}
        if(!store.Save(path,next)){
            const bool rollback=Runtime(previous);error=rollback?L"save":L"rollback";applying=false;return false;
        }
        prefs=next;loaded.state=widget::LoadState::Loaded;error.clear();applying=false;return true;
    }
    std::optional<std::wstring> HandlePage(ui::PageCommand command){
        if(stopped||applying)return {};
        if(command==ui::PageCommand::Ready)return State();
        if(command==ui::PageCommand::AgentQuotaRefresh){monitor.RefreshNow();return State();}
        auto next=prefs;
        switch(command){
            case ui::PageCommand::AgentQuotaEnable:next.enabled=true;break;
            case ui::PageCommand::AgentQuotaDisable:next.enabled=false;break;
            case ui::PageCommand::AgentQuotaLiquidGlass:next.frosted=false;next.transparent=false;break;
            case ui::PageCommand::AgentQuotaFrostedGlass:next.frosted=true;next.transparent=false;break;
            case ui::PageCommand::AgentQuotaMaterialNone:next.frosted=false;next.transparent=true;break;
            case ui::PageCommand::AgentQuotaReset:next=widget::Defaults(Limits);next.enabled=prefs.enabled;break;
            default:return {};
        }
        return State(true,Apply(next));
    }
    void Native(WidgetAction action,const widget::Preferences& bounds){
        if(stopped||applying)return;
        if(action==WidgetAction::Refresh){monitor.RefreshNow();return;}
        const auto request=materialSelection;
        if(request&&(action==WidgetAction::Liquid||action==WidgetAction::Frosted||action==WidgetAction::Transparent)){
            request(action==WidgetAction::Transparent?ui::PageCommand::AgentQuotaMaterialNone:
                action==WidgetAction::Liquid?ui::PageCommand::AgentQuotaLiquidGlass:ui::PageCommand::AgentQuotaFrostedGlass,window.Handle());return;
        }
        if(action==WidgetAction::Settings){if(openSettings)openSettings();return;}
        const auto next=widget_session::ActionPreferences(action,prefs,bounds,Limits,false);
        if(!next)return;
        const bool ok=Apply(*next);if(notify)notify(State(),!ok);
    }
    void Updated(){
        pending=false;if(stopped||!window.ContentVisible())return;
        sample=monitor.Latest();window.Paint();
    }
    void Shutdown(){if(stopped)return;stopped=true;StopRuntime();}
    std::string path;Notify notify;std::function<void()> openSettings;MaterialSelectionHandler materialSelection;
    LocalSettingsFileStore localFiles;widget::PreferencesStore store;widget::LoadedPreferences loaded;widget::Preferences prefs;
    agent_quota::Snapshot sample;bool stopped=false,applying=false;std::wstring error;
    std::atomic<HWND> target{nullptr};std::atomic<bool> pending{false};
    NativeWidgetWindow window;agent_quota::Monitor monitor;
};
AgentQuotaSession::AgentQuotaSession(HINSTANCE instance,std::string path,Notify notify,std::function<void()> settings,settings::IFileStore* files):
    impl_(std::make_unique<Impl>(instance,std::move(path),std::move(notify),std::move(settings),files)){}
AgentQuotaSession::~AgentQuotaSession()=default;
bool AgentQuotaSession::Restore(){return impl_->Restore();}
void AgentQuotaSession::SetMaterialSelectionHandler(MaterialSelectionHandler handler){impl_->materialSelection=std::move(handler);}
std::optional<std::wstring> AgentQuotaSession::HandlePage(ui::PageCommand command){return impl_->HandlePage(command);}
std::wstring AgentQuotaSession::State()const{return impl_->State();}
void AgentQuotaSession::Shutdown(){impl_->Shutdown();}
bool AgentQuotaSession::Running()const{return impl_->Running();}
HWND AgentQuotaSession::Handle()const{return impl_->window.Handle();}
}
