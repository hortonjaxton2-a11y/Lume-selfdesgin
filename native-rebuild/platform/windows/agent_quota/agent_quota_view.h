#pragma once
#include "platform/windows/agent_quota/agent_quota_model.h"
#include "platform/windows/widget_ui/widget_canvas.h"
namespace lume::platform::windows {
void DrawAgentQuota(WidgetCanvas&,float width,float height,const agent_quota::Snapshot&,float alpha=1.f);
}
