// The focus lock's background, driven through the cube's answers it has to
// handle: a side with the shared list, a side with its own, a break with and
// without a list held, a pause, and a cube too old to report its side.
//
//     node tests/focus_lock_test.js
//
// No packages: the browser API is a stub, and browser.js, sites.js and
// background.js are loaded into one context as Firefox's event page loads
// them. It also proves an 0.6.0 store is cleared whole (the owner's go of
// 31 December 2026: 0.7.0 starts from defaults).
const fs=require('fs'),vm=require('vm');
const dir=require('path').join(__dirname,'..','web','focus-extension');
let store={}, rules=[], badge={}, notices=[], fetchReply=null, opened=0;
const ev=()=>({addListener(){}}); 
const chrome={
 storage:{local:{async get(d){ if(d===null)return {...store}; if(d&&typeof d==="object"){const o={};for(const k in d)o[k]=k in store?store[k]:d[k];return o;} return {...store};},
   async set(o){Object.assign(store,JSON.parse(JSON.stringify(o)));}, async clear(){store={};}},
   session:{_s:{},async get(d){const o={};for(const k in d)o[k]=k in this._s?this._s[k]:d[k];return o;},async set(o){Object.assign(this._s,o);}},
   onChanged:ev()},
 declarativeNetRequest:{async getDynamicRules(){return rules;},async updateDynamicRules({removeRuleIds,addRules}){rules=rules.filter(r=>!removeRuleIds.includes(r.id)).concat(addRules||[]);}},
 runtime:{getURL:p=>'chrome-extension://x'+p,onInstalled:ev(),onStartup:ev(),onMessage:ev(),openOptionsPage(){opened++;}},
 alarms:{async clear(){},create(){},onAlarm:ev()},
 notifications:{create(id,o){notices.push([id,o]);},clear(){}},
 action:{setTitle(o){badge.title=o.title;},setBadgeText(o){badge.text=o.text;},setBadgeBackgroundColor(o){badge.bg=o.color;},setBadgeTextColor(o){badge.fg=o.color;}},
};
const ctx={chrome,console,URL,AbortController,setTimeout,clearTimeout,Date,
 fetch:async()=>({status:200,json:async()=>fetchReply})};
ctx.globalThis=ctx; vm.createContext(ctx);
const src=['browser.js','sites.js','background.js'].map(f=>fs.readFileSync(dir+'/'+f,'utf8')).join('\n;\n')+'\n;globalThis.__poll=pollOnce;globalThis.__status=()=>status;globalThis.__ensure=ensureSettingsLayout;globalThis.__badge=updateBadge;';
vm.runInContext(src,ctx);
const assert=require('assert');
(async()=>{
 // An 0.6.0 layout is cleared whole.
 store={link:'http://c/focus.json?token=a',mode:'block',blocklist:['x.com']};
 assert.strictEqual(await ctx.__ensure(),true); assert.strictEqual(Object.keys(store).join(),"layout");
 store.link='http://c/focus.json?token=a';
 store.sideUse={1:'shared',2:'own',3:'shared',4:'shared'};
 store.lists={1:{},2:{mode:'block',blockGroups:[],blocklist:['reddit.com'],allowGroups:[],allowlist:[]},3:{},4:{}};
 // Side 1 work: shared allow list -> catch-all redirect plus the cube allowed.
 fetchReply={focus:true,active:true,timing:true,paused:false,break:false,phase:'running',endsInSec:600,activity:'Deep',side:1,colour:'#ffb38a'};
 await ctx.__poll(); let st=ctx.__status();
 assert.strictEqual(st.state,'blocking'); assert.strictEqual(rules.length,2); assert.ok(rules[0].condition.excludedRequestDomains.includes('docs.google.com'));
 assert.strictEqual(badge.text,'10m'); assert.strictEqual(badge.bg,'#8d281e');
 // Side 2 work: its own block list.
 fetchReply={...fetchReply,side:2};
 await ctx.__poll(); assert.strictEqual(rules.length,1); assert.strictEqual(JSON.stringify(rules[0].condition.requestDomains),JSON.stringify(["reddit.com"]));
 // A break: nothing held, badge counts down in the break colour with ink.
 fetchReply={focus:false,active:true,timing:true,paused:false,break:true,phase:'running',endsInSec:290,activity:'Break',side:5,colour:'#c9efe1'};
 await ctx.__poll(); st=ctx.__status();
 assert.strictEqual(st.state,'watching'); assert.strictEqual(rules.length,0);
 assert.strictEqual(badge.text,'5m'); assert.strictEqual(badge.bg,'#c9efe1'); assert.strictEqual(badge.fg,'#141916');
 assert.ok(/break/.test(badge.title));
 // A break with the shared list held.
 store.breaks='shared'; await ctx.__poll();
 assert.strictEqual(ctx.__status().state,'blocking'); assert.strictEqual(rules.length,2); assert.strictEqual(badge.bg,'#c9efe1');
 // Paused: nothing, badge clear.
 fetchReply={focus:false,active:true,timing:false,paused:true,break:false,phase:'paused',endsInSec:0,side:1};
 await ctx.__poll(); assert.strictEqual(rules.length,0); assert.strictEqual(badge.text,''); assert.strictEqual(badge.fg,'#ffffff');
 // A cube with no side field (before 1.8) uses the shared list.
 fetchReply={focus:true,active:true,timing:true,paused:false,break:false,phase:'running',endsInSec:0};
 await ctx.__poll(); assert.strictEqual(rules.length,2); assert.strictEqual(badge.text,'ON');
 console.log('Focus lock scenarios pass.');
})().catch(e=>{console.error(e);process.exit(1);});
