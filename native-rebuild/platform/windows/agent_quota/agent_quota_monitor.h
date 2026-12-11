#pragma once
#include "platform/windows/agent_quota/agent_quota_model.h"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace lume::agent_quota {
class Monitor {
public:
    explicit Monitor(std::function<void()> notify);
    ~Monitor();
    bool Start();
    void Stop();
    void SetActive(bool visible);
    void RefreshNow();
    bool Running() const;
    Snapshot Latest() const;
private:
    void Poll();
    void Tick();
    const std::function<void()> notify_;
    std::filesystem::path profile_, directory_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::thread poll_, tick_;
    Snapshot latest_;
    bool running_=false, active_=true, refresh_=false, update_=false, pollDue_=false;
};
}
