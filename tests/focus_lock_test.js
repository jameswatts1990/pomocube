// The focus lock's background, driven through the cube's answers it has to
// handle: a side with the shared list, a side with its own, a break with and
// without a list held, a pause, and a cube too old to report its side; the
// cube and the owner's own network let through in both modes; the toolbar's
// lock shut and open; and Check now testing a link that is not saved.
//
//     node tests/focus_lock_test.js
//
// No packages: the browser API is a stub, and browser.js, sites.js and
// background.js are loaded into one context as Firefox's event page loads
// them. It also proves an 0.6.0 store is cleared whole (0.7.0 starts from
// defaults), and that what 0.8.1 - the lock beside cube 2.1.1 - saved is kept
// whole and used (tests/compat/v2.1.1).
const fs=require('fs'),vm=require('vm');
const dir=require('path').join(__dirname,'..','web','focus-extension');
let store={}, rules=[], badge={}, notices=[], fetchReply=null, fetchStatus=200, opened=0, refuse=false;
const ev=()=>({addListener(){}}); 
const chrome={
 storage:{local:{async get(d){ if(d===null)return {...store}; if(d&&typeof d==="object"){const o={};for(const k in d)o[k]=k in store?store[k]:d[k];return o;} return {...store};},
   async set(o){Object.assign(store,JSON.parse(JSON.stringify(o)));}, async clear(){store={};}},
   session:{_s:{},async get(d){const o={};for(const k in d)o[k]=k in this._s?this._s[k]:d[k];return o;},async set(o){Object.assign(this._s,o);}},
   onChanged:ev()},
 declarativeNetRequest:{async getDynamicRules(){return rules;},async updateDynamicRules({removeRuleIds,addRules}){if(refuse&&addRules&&addRules.length)throw new Error('refused');rules=rules.filter(r=>!removeRuleIds.includes(r.id)).concat(addRules||[]);}},
 runtime:{getURL:p=>'chrome-extension://x'+p,onInstalled:ev(),onStartup:ev(),onMessage:ev(),openOptionsPage(){opened++;}},
 alarms:{async clear(){},create(){},onAlarm:ev()},
 notifications:{create(id,o){notices.push([id,o]);},clear(){}},
 action:{setIcon(o){badge.icon=o.path[16];},setTitle(o){badge.title=o.title;},setBadgeText(o){badge.text=o.text;},setBadgeBackgroundColor(o){badge.bg=o.color;},setBadgeTextColor(o){badge.fg=o.color;}},
};
const ctx={chrome,console,URL,AbortController,setTimeout,clearTimeout,Date,
 fetch:async()=>{ if(fetchStatus===0)throw new Error('offline'); return {status:fetchStatus,json:async()=>fetchReply}; }};
ctx.globalThis=ctx; vm.createContext(ctx);
const src=['browser.js','sites.js','background.js'].map(f=>fs.readFileSync(dir+'/'+f,'utf8')).join('\n;\n')+'\n;globalThis.__poll=pollOnce;globalThis.__status=()=>status;globalThis.__ensure=ensureSettingsLayout;globalThis.__badge=updateBadge;globalThis.__test=testLink;globalThis.__local=LOCAL_PATTERNS;';
vm.runInContext(src,ctx);
const assert=require('assert');
(async()=>{
 // An 0.6.0 layout is cleared whole.
 store={link:'http://c/focus.json?token=a',mode:'block',blocklist:['x.com']};
 assert.strictEqual(await ctx.__ensure(),true); assert.strictEqual(Object.keys(store).join(),"layout");
 store.link='http://c/focus.json?token=a';
 store.sideUse={1:'shared',2:'own',3:'shared',4:'shared'};
 store.lists={1:{},2:{mode:'block',blockGroups:[],blocklist:['reddit.com'],allowGroups:[],allowlist:[]},3:{},4:{}};
 // Side 1 work: shared allow list -> catch-all redirect, the local network
 // and the cube allowed above it.
 fetchReply={focus:true,active:true,timing:true,paused:false,break:false,phase:'running',endsInSec:600,activity:'Deep',side:1,colour:'#ffb38a'};
 await ctx.__poll(); let st=ctx.__status();
 const byId=(id)=>rules.find(r=>r.id===id);
 assert.strictEqual(st.state,'blocking'); assert.strictEqual(rules.length,5); assert.ok(byId(1).condition.excludedRequestDomains.includes('docs.google.com'));
 for(const id of [3,4,5]){assert.strictEqual(byId(id).action.type,'allow'); assert.ok(byId(id).priority>byId(1).priority);}
 assert.strictEqual(byId(2).condition.urlFilter,'|http://c/');
 assert.strictEqual(badge.text,'10m'); assert.strictEqual(badge.bg,'#8d281e'); assert.strictEqual(badge.icon,'icon16.png');
 // The cube's web app at any address it may have is never held back.
 const local={test:(u)=>ctx.__local.some(p=>new RegExp(p).test(u))};
 for(const u of ['http://pomocube.local/','http://192.168.1.50/focus','http://192.168.4.1','http://10.0.0.7:8080/x','http://router.lan/','http://nas.home.arpa/'])assert.ok(local.test(u),u);
 for(const u of ['https://reddit.com/','http://192.168.1.5.example.com/','http://172.32.0.1/','https://local.com/'])assert.ok(!local.test(u),u);
 // Side 2 work: its own block list, with the same allows above it.
 fetchReply={...fetchReply,side:2};
 await ctx.__poll(); assert.strictEqual(rules.length,5); assert.strictEqual(JSON.stringify(byId(1).condition.requestDomains),JSON.stringify(["reddit.com"]));
 // A break: nothing held, badge counts down in the break colour with ink.
 fetchReply={focus:false,active:true,timing:true,paused:false,break:true,phase:'running',endsInSec:290,activity:'Break',side:5,colour:'#c9efe1'};
 await ctx.__poll(); st=ctx.__status();
 assert.strictEqual(st.state,'watching'); assert.strictEqual(rules.length,0); assert.strictEqual(badge.icon,'icon-open16.png');
 assert.strictEqual(badge.text,'5m'); assert.strictEqual(badge.bg,'#c9efe1'); assert.strictEqual(badge.fg,'#141916');
 assert.ok(/break/.test(badge.title));
 // A break with the shared list held.
 store.breaks='shared'; await ctx.__poll();
 assert.strictEqual(ctx.__status().state,'blocking'); assert.strictEqual(rules.length,5); assert.strictEqual(badge.bg,'#c9efe1');
 // Paused: nothing, badge clear.
 fetchReply={focus:false,active:true,timing:false,paused:true,break:false,phase:'paused',endsInSec:0,side:1};
 await ctx.__poll(); assert.strictEqual(rules.length,0); assert.strictEqual(badge.text,''); assert.strictEqual(badge.fg,'#ffffff');
 // A cube with no side field (before 1.8) uses the shared list.
 fetchReply={focus:true,active:true,timing:true,paused:false,break:false,phase:'running',endsInSec:0};
 await ctx.__poll(); assert.strictEqual(rules.length,5); assert.strictEqual(badge.text,'ON');
 // Check now: a link that is not saved is tested without being stored or
 // changing the rules, and each kind of answer is told apart.
 const before=JSON.stringify(rules), savedLink=store.link;
 let t=await ctx.__test('http://192.168.1.9/focus.json?token=b');
 assert.strictEqual(t.state,'answered'); assert.strictEqual(t.focus,true);
 assert.strictEqual(store.link,savedLink); assert.strictEqual(JSON.stringify(rules),before);
 assert.strictEqual((await ctx.__test('http://192.168.1.9/focus.json')).state,'invalid');
 fetchStatus=401; assert.strictEqual((await ctx.__test('http://c/focus.json?token=x')).state,'badtoken');
 fetchStatus=0; assert.strictEqual((await ctx.__test('http://c/focus.json?token=x')).state,'unreachable');
 fetchStatus=200;
 // A block list with nothing in it installs nothing, allows included.
 store.lists[2]={mode:'block',blockGroups:[],blocklist:[],allowGroups:[],allowlist:[]};
 fetchReply={focus:true,active:true,timing:true,paused:false,break:false,phase:'running',endsInSec:60,side:2};
 await ctx.__poll(); assert.strictEqual(rules.length,0);
 // Blocking Video never catches Google's sign-in step.
 store.lists[2]={mode:'block',blockGroups:['video'],blocklist:[],allowGroups:[],allowlist:[]};
 await ctx.__poll(); assert.ok(byId(1).condition.excludedRequestDomains.includes('accounts.youtube.com'));
 // A rule the browser refuses leaves nothing standing and never reads as
 // Locked: the owner is told every site is open.
 refuse=true; await ctx.__poll(); st=ctx.__status();
 assert.strictEqual(rules.length,0); assert.strictEqual(st.state,'refused'); assert.strictEqual(st.blocking,false);
 assert.strictEqual(badge.text,'!'); assert.strictEqual(badge.icon,'icon-open16.png'); assert.ok(/refused/.test(badge.title));
 refuse=false; await ctx.__poll(); assert.strictEqual(ctx.__status().state,'blocking');
 // What 0.8.1 saved, as it lies in storage: kept whole by the update, the
 // settings page left shut, and every list in it used.
 const saved=JSON.parse(fs.readFileSync(require('path').join(__dirname,'compat','v2.1.1','focus-lock-0.8.1.json'),'utf8'));
 store=JSON.parse(JSON.stringify(saved));
 assert.strictEqual(await ctx.__ensure(),false); assert.deepStrictEqual(store,saved);
 fetchReply={focus:true,active:true,timing:true,paused:false,break:false,phase:'running',endsInSec:600,side:2};
 await ctx.__poll(); assert.strictEqual(ctx.__status().state,'blocking');
 assert.strictEqual(byId(2).condition.urlFilter,'|http://192.168.1.50/');
 for(const d of ['reddit.com','news.ycombinator.com'])assert.ok(byId(1).condition.requestDomains.includes(d),d);
 fetchReply={...fetchReply,side:4};
 await ctx.__poll(); assert.ok(byId(1).condition.excludedRequestDomains.includes('arxiv.org'));
 assert.ok(!byId(1).condition.excludedRequestDomains.includes('docs.google.com'));
 fetchReply={...fetchReply,side:1};
 await ctx.__poll(); assert.ok(byId(1).condition.excludedRequestDomains.includes('intranet.example.org'));
 fetchReply={focus:false,active:true,timing:true,paused:false,break:true,phase:'running',endsInSec:290,side:5};
 await ctx.__poll(); assert.strictEqual(ctx.__status().state,'blocking');
 assert.ok(byId(1).condition.excludedRequestDomains.includes('intranet.example.org'));
 console.log('Focus lock scenarios pass.');
})().catch(e=>{console.error(e);process.exit(1);});
