#pragma once
#include "apps/shell/material_selection_request.h"
#include "core/settings/file_store.h"
#include "core/ui/page_bridge.h"
#include "core/widget/widget_preferences.h"
#include <windows.h>
#include <functional>
#include <memory>
#include <optional>
namespace lume::shell {
class AgentQuotaSession final {
public:
    using Notify=std::function<void(const std::wstring&,bool)>;
    AgentQuotaSession(HINSTANCE,std::string path,Notify,std::function<void()> settings,
                       settings::IFileStore* files=nullptr);
    ~AgentQuotaSession();
    bool Restore();
    void SetMaterialSelectionHandler(MaterialSelectionHandler);
    std::optional<std::wstring> HandlePage(ui::PageCommand);
    std::wstring State()const;
    void Shutdown();
    bool Running()const;
    HWND Handle()const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
