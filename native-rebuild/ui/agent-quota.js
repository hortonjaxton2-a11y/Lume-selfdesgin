import {escapeHTML as h} from './dom.js';
import {settingsFrame,settingsSelect,syncSettingsSelect,settingsReset} from './settings-frame.js';
import {glassSettingsSection} from './glass-settings.js';
import {t} from './localization.js';

const materials=()=>[['liquid-glass',t('液态玻璃','Liquid glass')],['frosted-glass',t('磨砂玻璃','Frosted glass')],['none',t('无材质','No material')]];
export function agentQuotaStatus(state) {
  if(state.agentQuotaStatus==='saving')return '';
  if(state.agentQuotaStatus==='loading')return t('正在读取设置...','Loading settings...');
  if(state.agentQuotaStatus==='unavailable')return t('桌面宿主未连接，Agent 额度设置未保存','Desktop host disconnected. Agent quota settings were not saved.');
  if(state.agentQuotaStatus==='error')return {
    runtime:t('Agent 额度组件启动失败，请检查安装文件','Could not start the Agent quota widget. Check the installation files.'),
    layer:t('无法把 Agent 额度组件放到桌面层，可能有更高权限的覆盖窗口；请关闭后重试','Could not place the Agent quota widget on the desktop layer. A higher-privilege overlay may block it; close it and try again.'),
    save:t('Agent 额度设置保存失败，已恢复此前设置，请重试','Could not save Agent quota settings. Previous settings restored. Please try again.'),
    rollback:t('Agent 额度组件恢复失败，请重新启用组件','Could not restore the Agent quota widget. Enable it again.'),
  }[state.agentQuotaError] || t('Agent 额度配置读取失败，当前使用默认设置；尚未保存','Could not load Agent quota settings. Using defaults; not yet saved.');
  if(state.agentQuotaLoadStatus==='recovered')return t('已从备份恢复 Agent 额度配置，尚未保存到主配置','Agent quota settings restored from backup; not yet saved to the main configuration.');
  if(state.agentQuotaMaterialStatus==='transparent-fallback')return t('当前使用兼容材质','Using a compatible material.');
  return '';
}
export function agentQuotaNotice(state,{previousStatus,hasInlineStatus=false}={}) {
  if(hasInlineStatus)return null;
  if(['error','unavailable','recovered'].includes(state.agentQuotaStatus))return agentQuotaStatus(state);
  if(state.agentQuotaStatus==='saved'&&previousStatus==='saving')return t('Agent 额度设置已应用并保存','Agent quota settings applied and saved');
  return null;
}
export function agentQuotaPage(state,tab='settings') {
  const description=t('在桌面查看 Gemini、AG Claude、Codex 与 Claude 的 5 小时和每周额度。','View five-hour and weekly quotas for Gemini, AG Claude, Codex and Claude on your desktop.');
  const disabled=state.agentQuotaStatus==='saving',p=state.agentQuota;
  const body=tab==='settings'?
    `<div class="setting-row"><label for="agentQuota-material">${t('材质设置','Material')}</label>${settingsSelect('agentQuota-material',t('材质设置','Material'),p.material,materials(),disabled)}</div>`+
    glassSettingsSection('agentQuota')+
    `<div class="setting-row"><button type="button" class="settings-reset-button clock-position-button" data-action="agentQuota-refresh" ${disabled||!p.running?'disabled':''}>${t('立即刷新','Refresh now')}</button></div>`+
    `${settingsReset('agentQuota-reset',disabled)}`:
    `<div class="settings-details"><h3>${t('功能说明','About this widget')}</h3><p>${h(description)}</p><p>${t('四行两列显示剩余额度。Claude 升级后，空位 -- 会自动同步。支持拖动、调整大小和锁定，靠近其他 Lume 组件时会磁吸并显示蓝色对齐线。','The four rows show remaining quotas in two columns. Empty Claude slots (--) sync automatically after upgrading. Drag, resize or lock the widget. It snaps to other Lume widgets with blue alignment guides.')}</p></div>`;
  return settingsFrame({title:t('Agent 额度','Agent quota'),description,tab,body,status:agentQuotaStatus(state),error:state.agentQuotaStatus==='error',scope:'agentQuota',backLabel:t('返回桌面美化','Back to desktop styles')});
}
export function syncAgentQuotaControls(root,state) {
  const disabled=state.agentQuotaStatus==='saving';
  root.querySelectorAll('[data-action="agentQuota-toggle"]').forEach(button=>{
    button.classList.toggle('checked',state.agentQuota.enabled);
    button.setAttribute('aria-checked',String(state.agentQuota.enabled));button.disabled=disabled;
  });
  syncSettingsSelect(root,'agentQuota-material',state.agentQuota.material,materials(),disabled);
  const refresh=root.querySelector('[data-action="agentQuota-refresh"]');if(refresh)refresh.disabled=disabled||!state.agentQuota.running;
  const reset=root.querySelector('[data-action="agentQuota-reset"]');if(reset)reset.disabled=disabled;
  const status=root.querySelector('[data-settings-scope="agentQuota"] .status');
  if(status) {
    status.textContent=agentQuotaStatus(state);status.hidden=!status.textContent;
    status.setAttribute('role',state.agentQuotaStatus==='error'?'alert':'status');
    status.classList.toggle('error',state.agentQuotaStatus==='error');
  }
}
