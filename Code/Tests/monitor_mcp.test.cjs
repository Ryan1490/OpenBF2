// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. See Code/Instrumentation/README.md.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const {spawnSync} = require('node:child_process');
const root = fs.mkdtempSync(path.join(os.tmpdir(),'monitor-mcp-'));
const exe = path.join(root,'MonitorMcp.exe');
const config = path.join(root,'Diagnostics.con');
const id = 'OpenBF2-20261214-000000-000-12345678';
const sessions=path.join(root,'sessions');
fs.mkdirSync(sessions);
fs.copyFileSync(process.env.MONITOR_MCP,exe);
fs.copyFileSync(process.env.MONITOR_FIXTURE,path.join(sessions,id+'.zip'));
fs.writeFileSync(path.join(sessions,id+'.zip.part'),'unfinished');
const rpc=(method,id,params)=>({jsonrpc:'2.0',method,id,params});
const call=(name,args)=>rpc('tools/call',4,{name,arguments:args});
function run(enabled,requests) {
  fs.writeFileSync(config,'diagnostics.enabled 1\ndiagnostics.mcp '+enabled+'\n');
  return spawnSync(exe,[],{input:requests.map(r=>typeof r==='string'?r:JSON.stringify(r)).join('\n')+'\n',encoding:'utf8',timeout:10000});
}
const init=rpc('initialize',1,{protocolVersion:'2025-11-25',capabilities:{},clientInfo:{name:'probe',version:'1'}});
test('off by configuration',()=>{
  const r=run(0,[init]);
  assert.equal(r.status,2);
  assert.equal(r.stdout,'');
});
test('stdio lifecycle, scoped reads and bounds',()=>{
  const r=run(1,[init,rpc('notifications/initialized'),rpc('tools/list',2),
    call('list_captures',{}), call('capture_info',{id}),
    call('read_window',{id,stream:'visibility',start:0,end:4,limit:2}),
    call('capture_info',{id:'../'+id}),call('read_window',{id,stream:'capture.mp4',start:0,end:2}),
    call('read_window',{id,stream:'frames',start:0,end:999}),
    call('capture_info',{id,path:'x'}),call('write',{}),'bad json',rpc('ping',9)]);
  assert.equal(r.status,0,r.stderr);
  const a=r.stdout.trim().split('\n').map(s=>JSON.parse(s));
  assert.equal(a.length,12);
  assert.equal(a[0].result.protocolVersion,'2025-11-25');
  assert.equal(a[1].result.tools.length,6);
  assert.deepEqual(JSON.parse(a[2].result.content[0].text),[id]);
  assert.equal(JSON.parse(a[3].result.content[0].text).source,'probe');
  const page=JSON.parse(a[4].result.content[0].text);
  assert.equal(page.rows.length,2);
  assert.equal(page.next,2);
  for(const entry of a.slice(5,10)) assert.ok(entry.error || entry.result.isError);
  assert.equal(a[10].error.code,-32700);
  assert.equal(a[11].id,9);
});
if(process.env.MONITOR_WATCH) test('typed catalog, selection and filtered history',()=>{
  const variable='hud.DemoAngle';
  const r=run(1,[init,rpc('notifications/initialized'),
    call('list_variables',{id,prefix:'hud.Demo'}),call('watch',{id,variable}),
    call('get_history',{id,variable,start:0,end:5,limit:2}),
    call('get_history',{id,variable,start:0,end:5,offset:2})]);
  const a=r.stdout.trim().split('\n').map(s=>JSON.parse(s));
  const data=i=>JSON.parse(a[i].result.content[0].text);
  assert.equal(data(1).rows.length,3);
  assert.equal(data(2).directive,'diagnostics.watchHUD DemoAngle');
  assert.equal(data(3).next,2);
  assert.deepEqual(data(3).rows.map(x=>x.split(',')[3]),['0.25','1.5']);
  assert.equal(data(4).rows.length,1);
});
