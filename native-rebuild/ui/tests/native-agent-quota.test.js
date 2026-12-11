import test from 'node:test';
import assert from 'node:assert/strict';
import {createBridge,validHostMessage} from '../bridge.js';
import {modules,widgets} from '../catalog.js';
import {card} from '../pages.js';
import {initialState,reduce} from '../state.js';
import {agentQuotaPage} from '../agent-quota.js';
import {glassComponents,cornerComponents} from '../glass-settings-protocol.js';

test('Agent quota has a toggle on desktop styles and its own glass controls',()=>{
  const entry=modules.find(item=>item.id==='agentQuota');
  assert.ok(entry.toggle);
  assert.ok(!widgets.some(item=>item.id===entry.id));
  const state=initialState();
  assert.match(card(entry,state),/data-action="agentQuota-toggle"/);
  assert.ok(glassComponents.includes(entry.id)&&cornerComponents.includes(entry.id));
  const page=agentQuotaPage(state);
  for(const action of ['agentQuota-material','agentQuota-refresh','agentQuota-reset'])assert.ok(page.includes(action));
  assert.match(page,/data-glass-settings="agentQuota"/);
  assert.match(agentQuotaPage(state,'details'),/AG Claude/);
});

test('Agent quota accepts only its own state and commands',()=>{
  const state=initialState();
  const message={version:1,type:'agentQuota-state',...state.agentQuota,result:'snapshot',saved:false,error:'',
    loadStatus:'fresh',materialStatus:'inactive'};
  assert.ok(validHostMessage(message));
  assert.ok(validHostMessage({version:1,type:'navigate',page:'agentQuota'}));
  for(const fields of [{width:319},{height:247},{extra:true},{material:'solid'}])
    assert.equal(validHostMessage({...message,...fields}),false);
  const pending=reduce(state,{type:'request',scope:'agentQuota'});
  assert.equal(reduce(pending,{type:'host',message}).agentQuotaStatus,'saving');
  const applied=reduce(pending,{type:'host',message:{...message,result:'applied',saved:true,loadStatus:'loaded',enabled:true}});
  assert.ok(applied.agentQuota.enabled);
  assert.equal(applied.agentQuotaStatus,'saved');
  const sent=[],bridge=createBridge({postMessage:value=>sent.push(value)});
  for(const cmd of [['enabled',true],['enabled',false],...['liquid-glass','frosted-glass','none'].map(v=>['material',v]),['reset'],['refresh']]){
    assert.ok(bridge.send('agentQuota',...cmd));
    assert.equal(sent.at(-1),['v1','agentQuota',...cmd].join('|'));
  }
  assert.equal(bridge.send('agentQuota','refresh',true),false);
  assert.equal(bridge.send('agentQuota','instance',1),false);
});
