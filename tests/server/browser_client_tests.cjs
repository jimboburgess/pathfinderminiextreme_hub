// Client logic only: fake DOM/timers/socket, no browser or networking.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const events={},elements={},sent=[],timers=new Map();
const interactTest=process.argv.includes('--interact');
const textTest=process.argv.includes('--text');
const privateTest=process.argv.includes('--serve');
const alertTest=process.argv.includes('--alert');
const emergencyTest=process.argv.includes('--emergency');
const progressTest=process.argv.includes('--progress');
const adminTest=process.argv.includes('--admin');
const adminMapTest=process.argv.includes('--admin-map');
const adminCombatTest=process.argv.includes('--admin-combat');
const adminMonsterTest=process.argv.includes('--admin-monsters');
const fixture=process.argv[3]&&!process.argv[3].startsWith('--')&&!privateTest&&!interactTest&&!textTest?JSON.parse(fs.readFileSync(process.argv[3],'utf8')):null;
const expectedPixels=process.argv[4]&&!process.argv[4].startsWith('--')?fs.readFileSync(process.argv[4]):null;
let now=0,nextTimer=1,lastPixels,socket,characterExists=false,socketCount=0,failOpens=0,browserStateRequests=0,stallPlay=false;
let failEmergency=false;
let progressionStage=0;
let adminGranted=true,adminGold=75,adminLevel=4,adminXp=9000,adminItems=[];
let mapPlayerX=3,mapPlayerY=3,mapMonsterX=6,mapMonsterY=6,mapDrop=null;
let combatTurn=1,combatActor='m:0:1',combatActive=true;
const fakeAdminCombat=()=>({active:combatActive,party_id:'solo:1',party_world:0,encounter:77,turn:combatTurn,round:2,phase:2,current_index:combatActor==='m:0:1'?0:1,
  actor_id:combatActor,turn_owner:combatActor==='m:0:1'?'server AI':'controller 1',turn_started_at:100,elapsed_ms:900,
  actor_monster:combatActor==='m:0:1',watchdog_armed:combatActor==='m:0:1',watchdog_timeout_ms:3000,
  watchdog_hard_limit_ms:20000,watchdog_active_ms:800,last_watchdog_at:0,last_watchdog_reason:'',
  can_complete:false,inconsistent:false,warning:'',order:[
    {entity_id:'m:0:1',name:'Lesser Gray Ooze',room:0,x:6,y:6,hp:5,max_hp:5,monster:true,defeated:false,disconnected:false,unable_to_act:false,conditions:''},
    {entity_id:'p:1',name:'Hero',room:0,x:3,y:3,hp:12,max_hp:30,monster:false,defeated:false,disconnected:false,unable_to_act:false,conditions:''}],
  events:[{at:100,kind:'turn_start',actor:'m:0:1',detail:'actor became current'}]});
const fakeAdminMap=()=>({room:0,actor_room:0,actor_x:mapPlayerX,actor_y:mapPlayerY,width:15,height:14,encounter_level:10,rooms:[0],
  tiles:Array(210).fill(2),flags:Array(210).fill(1),entities:[
    {index:0,x:mapPlayerX,y:mapPlayerY,width:1,height:1,controller:1,monster_id:0,item_id:0,quantity:0,kind:'player',name:'Hero',admin_placed:false},
    {index:1,x:mapMonsterX,y:mapMonsterY,width:2,height:2,controller:255,monster_id:54,item_id:0,quantity:0,kind:'monster',name:'Owlbear',entity_id:'m:0:1:13',alive:true,admin_placed:false},
    ...(mapDrop?[mapDrop]:[])]});
const retryTest=process.argv.includes("--retry");
function element(id){return elements[id]??={value:'',style:{},disabled:false,tagName:'DIV',clientWidth:1200,
  children:[],scrollTop:0,scrollHeight:0,clientHeight:120,innerHTML:'',
  addEventListener(type,fn){events[id+':'+type]=fn;},getBoundingClientRect(){return {top:200};},focus(){},
  closest(){return element(id+'Label');},querySelector(){return element(id+'Button');},querySelectorAll(){return [];}};}
if(privateTest)element('connect').dataset={authMode:'serve'};
element('secret').value='a'.repeat(64);element('secret').required=true;element('name').value='Tester';
const controlButtons=['ccw','encoder','cw','a','b'].map(action=>element('control-'+action));
element('controls').querySelectorAll=()=>controlButtons;
const adminButtons=['hp','mp','gold'].map(field=>{const button=element('admin-'+field+'-button');button.dataset={adminField:field};return button;});
const adminValueButtons=['level','xp','str','dex','con','int','wis','cha'].map(field=>{const button=element('admin-'+field+'-button');button.dataset={adminValue:field};return button;});
element('developer-console').querySelectorAll=selector=>adminTest?(selector==='[data-admin-value]'?adminValueButtons:adminButtons):[];
element('developer-console').hidden=true;
const canvas=element('display');canvas.width=canvas.height=240;canvas.tagName='CANVAS';
element('disconnect-overlay').hidden=true;
element('messages').children=[{className:'empty',textContent:'Game messages will appear here.'}];
element('messages').querySelector=selector=>selector==='.empty'?element('messages').children.find(child=>child.className==='empty')||null:null;
element('messages').replaceChildren=function(...children){this.children=children;this.scrollHeight=this.children.length*20;};
element('messages').appendChild=function(child){this.children.push(child);this.scrollHeight=this.children.length*20;};
element('messages').removeChild=function(child){const index=this.children.indexOf(child);if(index>=0)this.children.splice(index,1);this.scrollHeight=this.children.length*20;};
Object.defineProperty(element('messages'),'firstChild',{get(){return this.children[0];}});
const context={createImageData:(w,h)=>({data:new Uint8ClampedArray(w*h*4)}),putImageData:image=>{lastPixels=Uint8Array.from(image.data);}};
canvas.getContext=()=>context;
function timeout(fn,ms,interval=0){const id=nextTimer++;timers.set(id,{at:now+ms,fn,interval});return id;}
async function flush(){for(let i=0;i<25;i++)await Promise.resolve();}
async function advance(ms){const end=now+ms;while(true){const due=[...timers].filter(([,v])=>v.at<=end).sort((a,b)=>a[1].at-b[1].at)[0];if(!due)break;const [id,t]=due;now=t.at;if(t.interval)t.at+=t.interval;else timers.delete(id);t.fn();await flush();}now=end;await flush();}
// Independent codec fixture: a full blue surface split at the 15-bit run limit.
const patch=Buffer.alloc(12);patch.writeUInt16LE(0,0);patch.writeUInt16LE(0xffff,2);patch.writeUInt16LE(0x001f,4);
patch.writeUInt16LE(32767,6);patch.writeUInt16LE(0x8000|24833,8);patch.writeUInt16LE(0x001f,10);
class Socket {
  static OPEN=1;
  constructor(url){++socketCount;this.url=url;socket=this;this.readyState=1;this.stall=false;queueMicrotask(()=>{if(failOpens>0){--failOpens;this.onerror?.();}else this.onopen?.();});}
  send(text){const request=JSON.parse(text);sent.push({...request,at:now});if((this.stall&&request.type!=='emergency_exit')||(failEmergency&&request.type==='emergency_exit')||(stallPlay&&request.type==='play')){this.blocked=request;return;}this.respond(request);}
  respond(request){let data={};
    if(adminTest&&request.type.startsWith('admin_')&&request.type!=='admin_access'&&!adminGranted){queueMicrotask(()=>this.onmessage?.({data:JSON.stringify({v:1,id:request.id,ok:false,error:{code:'Forbidden'}})}));return;}
    if(request.type==='admin_access')data={enabled:adminTest&&adminGranted};
    if(request.type==='admin_roster')data={parties:[{id:'solo:1',players:[{controller:1,name:'Hero'}]}]};
    if(request.type==='admin_catalog')data={offset:request.offset,next:null,items:[{item_id:49,name:'Longsword',description:'A standard sword.',stackable:false}]};
    if(request.type==='admin_monster_catalog')data={offset:request.offset,next:null,monsters:[
      {monster_id:54,name:'Owlbear',theme_id:4,theme:'Monster-Infested Caverns',min_level:5,cr:7,role:2,width:2,height:2,variants:[0,1,2,3]},
      {monster_id:1,name:'Goblin',theme_id:1,theme:'Goblinoid Warrens',min_level:1,cr:2,role:0,width:1,height:1,variants:[0,1,2,3]}]};
    if(request.type==='admin_monster_action'){
      if(request.operation==='start')combatActive=true;
      data={created:request.operation.startsWith('spawn')?
      [{entity_id:'m:0:2:14',name:'Owlbear',room:0,x:request.x,y:request.y}]:[],
      removed:request.operation==='remove'?{entity_id:request.entity_id,name:'Owlbear',room:0,x:6,y:6}:null,
      encounter_active:combatActive};
    }
    if(request.type==='admin_map')data={map:fakeAdminMap()};
    if(request.type==='admin_combat')data={combat:fakeAdminCombat()};
    if(request.type==='admin_combat_monster')data={monster:{name:'Lesser Gray Ooze',entity_id:'m:0:1',monster_id:38,
      ai_state:1,x:6,y:6,target_id:'p:1',target_x:3,target_y:3,distance:3,aware:false,
      target_detected:false,target_valid:true,line_of_sight:true,path_available:true,detection_range:6,
      movement:3,standard_available:true,can_act:true,conditions:'',attacks:'Pseudopod',spells:'',
      last_attempt:'run monster script',last_result:'no valid action'}};
    if(request.type==='admin_combat_action'){
      if(request.action==='force_end'){combatTurn++;combatActor=combatActor==='m:0:1'?'p:1':'m:0:1';}
      data={combat:fakeAdminCombat()};
    }
    if(request.type==='admin_map_action'){
      if(request.operation==='player_move'){mapPlayerX=request.x;mapPlayerY=request.y;}
      if(request.operation==='monster_move'){mapMonsterX=request.x;mapMonsterY=request.y;}
      if(request.operation==='item_place')mapDrop={index:2,x:request.x,y:request.y,width:1,height:1,controller:255,
        monster_id:0,item_id:request.item_id,quantity:request.quantity,kind:'item',name:'Longsword',admin_placed:true};
      if(request.operation==='item_remove')mapDrop=null;
      data={map:fakeAdminMap()};
    }
    if(request.type==='admin_mutate'){
      if(request.operation==='level'){adminLevel=request.value;adminXp=15000;}
      if(request.operation==='xp')adminXp=request.value;
      if(request.operation==='item_add')adminItems=[{slot:0,item_id:request.value,quantity:request.quantity,enhancement:0,properties:0,name:'Longsword',description:'A standard sword.',stackable:false}];
    }
    if(request.type==='admin_character'||request.type==='admin_set'||request.type==='admin_mutate'){
      if(request.type==='admin_set'&&request.field==='gold')adminGold=request.value;
      data={character:{controller:1,name:'Hero',class:'Fighter',level:adminLevel,hp:12,max_hp:30,mp:5,max_mp:10,total_xp:adminXp,next_level_xp:adminLevel===4?15000:23000,gold:adminGold,
        base_abilities:[16,14,13,10,12,8],derived:{bab:adminLevel,fortitude:4,reflex:2,will:1,melee_attack:7,ranged_attack:5,ac:16},inventory:adminItems,equipment:[]}};
    }
    if(privateTest&&request.type==='reconnect'&&!characterExists){queueMicrotask(()=>this.onmessage?.({data:JSON.stringify({v:1,id:request.id,ok:false,error:{code:'NoCharacter'}})}));return;}
    if(request.type==='join'){characterExists=true;data=privateTest?{}:{reconnect_token:'b'.repeat(64)};}
    if(request.type==='leave')characterExists=false;
    if(request.type==='play')data={interactive_frames:interactTest,browser_state:true};
    if(request.type==='emergency_exit')data={recovered:true,location:'Town'};
    if(request.type==='browser_state'){
      const call=browserStateRequests++;
      data={character:{name:'Aric',class:'Fighter',level:progressionStage===2?20:progressionStage===1?5:4,total_xp:progressionStage===2?3600000:progressionStage===1?15000:14900,next_level_xp:progressionStage===2?0:progressionStage===1?23000:15000,gold:progressionStage===1?950:1250,hp:31,max_hp:38,mp:0,max_mp:0,ac:16,speed:6,movement_remaining:call?3:4,in_combat:true,abilities:[16,14,13,10,12,8],conditions:'Blessed',room:'Dungeon room 1',equipment:{melee:'+1 Longsword',ranged:'Shortbow',armor:'Chainmail',shield:'Heavy Wooden Shield'}},
        party:[{name:'Aric',characterClass:'Fighter',level:4,hp:31,max_hp:38,mp:0,max_mp:0,conditions:'Blessed',connection:'Connected',room:'Dungeon room 1'},
          {name:'Mira',characterClass:'Wizard',level:3,hp:12,max_hp:19,mp:6,max_mp:10,conditions:'',connection:'Reconnecting',room:'Dungeon room 2'}],
        messages:call===0?Array.from({length:110},(_,i)=>({sequence:String(i+1),text:'Game event '+(i+1)})):[{sequence:String(111+call),text:'New game event '+call}],
        message_cursor:String(call===0?110:110+call),message_gap:false};
    }
    if(request.type==='screen'||request.type==='interact')data={encoding:'rgb565-patch-rle1',base:request.since,frame:'1',offset:0,total:request.since==='0'?12:0,more:false,pixels:request.since==='0'?patch.toString('base64'):''};
    if(textTest&&data.encoding)data.text_input=true;
    if(request.type==='screen'&&fixture&&request.since==='0')data=fixture.find(p=>p.offset===request.offset);
    queueMicrotask(()=>this.onmessage?.({data:JSON.stringify({v:1,id:request.id,ok:true,data})}));
  }
  close(code=1000,reason=""){this.readyState=3;queueMicrotask(()=>this.onclose?.({code,reason}));}
}
const documentMock={hidden:false,getElementById:element,createElement(tag){return {tagName:tag.toUpperCase(),className:'',textContent:''};},addEventListener(type,fn){events['document:'+type]=fn;}};
const sandbox={document:documentMock,window:{confirm:()=>true,addEventListener(type,fn){events['window:'+type]=fn;}},innerHeight:1100,location:privateTest?{protocol:'https:',host:'game.test.ts.net'}:{protocol:'http:',host:'127.0.0.1:18765'},
  Date:{now:()=>now},Math:Object.assign(Object.create(Math),{random:()=>.5}),WebSocket:Socket,Uint8Array,Uint8ClampedArray,atob:s=>Buffer.from(s,'base64').toString('binary'),
  setTimeout:(fn,ms)=>timeout(fn,ms),clearTimeout:id=>timers.delete(id),setInterval:(fn,ms)=>timeout(fn,ms,ms),clearInterval:id=>timers.delete(id)};
vm.createContext(sandbox);vm.runInContext(fs.readFileSync(process.argv[2],'utf8'),sandbox);
function key(type,key,target='CANVAS',repeat=false){let prevented=false;events['document:'+type]({key,repeat,target:{tagName:target},preventDefault(){prevented=true;}});return prevented;}
async function alertScenario(){
  const alert=element('disconnect-overlay');
  const webDir=path.dirname(process.argv[2]);
  assert.match(fs.readFileSync(path.join(webDir,'play.html'),'utf8'),/id="disconnect-overlay"[^>]*hidden>Please reconnect above<\/div>/);
  assert.match(fs.readFileSync(path.join(webDir,'play.css'),'utf8'),/#disconnect-overlay\{[^}]*rgba\(/);
  await advance(6000);
  assert.equal(alert.hidden,true,'initial page load never shows the alert');
  element('connect').onsubmit({preventDefault(){}});await flush();await advance(1000);
  assert.equal(alert.hidden,true,'normal connection stays clear');
  assert.equal(element('secret').required,false,'Connect can resume without re-entering the secret');
  assert.match(element('character-panel').innerHTML,/Aric/);

  // A closed socket that resumes within five seconds never covers the game.
  socket.close(1006,'brief interruption');await flush();await advance(4000);
  assert.equal(alert.hidden,true,'short interruption stays clear');
  assert.match(element('status').textContent,/Connected|Reconnected/);
  const pixelsBeforeExtended=lastPixels;

  // Failed retries keep the alert visible; a click alone cannot dismiss it.
  failOpens=100;socket.close(1006,'extended interruption');await flush();
  await advance(4999);assert.equal(alert.hidden,true,'alert waits five full seconds');
  await advance(1);assert.equal(alert.hidden,false,'extended loss shows the alert');
  assert(controlButtons.every(button=>button.disabled),'onscreen gameplay buttons are disabled');
  assert.equal(lastPixels,pixelsBeforeExtended,'the previous display remains underneath');
  const beforeInput=sent.length;
  assert.equal(key('keydown','a'),false,'gameplay keyboard input is blocked');
  events['viewport:wheel']({deltaY:1,preventDefault(){throw Error('wheel should not act');}});
  await advance(200);assert(!sent.slice(beforeInput).some(r=>r.action),'no gameplay action is sent');
  element('connect').onsubmit({preventDefault(){}});await flush();
  assert.equal(alert.hidden,false,'Connect attempt does not dismiss the alert');
  await advance(1000);assert.equal(alert.hidden,false,'failed reconnect keeps the alert');
  failOpens=0;stallPlay=true;
  element('connect').onsubmit({preventDefault(){}});await flush();
  assert.equal(socket.blocked?.type,'play','reconnect reaches session resume');
  assert.equal(alert.hidden,false,'an open socket alone does not dismiss the alert');
  stallPlay=false;socket.respond(socket.blocked);await flush();await advance(1000);
  assert.equal(alert.hidden,true,'play session resumption dismisses the alert');
  assert(controlButtons.every(button=>!button.disabled),'onscreen gameplay buttons resume');
  assert.match(element('character-panel').innerHTML,/Aric/);
  assert(sent.filter(r=>r.type==='reconnect').length>=2,'existing character is resumed');
  assert.equal(sent.filter(r=>r.type==='join').length,1,'reconnect never creates a new character');
  assert.equal(key('keydown','a'),true,'gameplay input resumes');key('keyup','a');

  // An open WebSocket without server replies is also a lost connection.
  socket.stall=true;await advance(100);
  await advance(4500);assert.equal(alert.hidden,true,'pending heartbeat has a five-second grace');
  await advance(750);assert.equal(alert.hidden,false,'silent server stall shows the alert');
  assert.equal(socket.readyState,3,'stalled socket enters the existing retry flow');
  console.log('Disconnection alert: initial, healthy, brief, extended, failed, successful and silent-stall paths passed.');
}
async function main(){
  if(alertTest){await alertScenario();return;}
  element('connect').onsubmit({preventDefault(){}});await flush();
  await advance(1000);
  assert.match(element('status').textContent,/Connected/);assert.equal(element('secret').value,'');
  assert.equal(element('scale').value,'3');assert.equal(context.imageSmoothingEnabled,false);
  assert.equal(lastPixels.length,230400);
  assert.match(element('character-panel').innerHTML,/Aric/);assert.match(element('character-panel').innerHTML,/31\/38/);assert.match(element('character-panel').innerHTML,/Move remaining/);assert.match(element('character-panel').innerHTML,/>4</);
  assert.match(element('character-panel').innerHTML,/\+1 Longsword/);assert.match(element('character-panel').innerHTML,/Chainmail/);
  if(adminTest){
    assert.equal(element('developer-console').hidden,false,'server grant reveals console');
    await advance(3200);
    assert.match(element('admin-target').innerHTML,/Hero/);
    assert.match(element('admin-character').textContent,/Gold 75 GP/);
    element('admin-gold').value='250';const edit=adminButtons[2].onclick();await advance(100);await edit;
    assert(sent.some(r=>r.type==='admin_set'&&r.field==='gold'&&r.value===250),'browser sends bounded gold edit');
    assert.match(element('admin-character').textContent,/Gold 250 GP/);
    assert.match(element('admin-next-xp').textContent,/15,000/,'cumulative next-level threshold is visible');
    assert.match(element('admin-catalog').innerHTML,/Longsword/,'catalog picker populated from server');
    element('admin-level').value='5';const levelEdit=adminValueButtons[0].onclick();await advance(100);await levelEdit;
    assert(sent.some(r=>r.type==='admin_mutate'&&r.operation==='level'&&r.value===5),'browser sends level mutation');
    assert.match(element('admin-character').textContent,/Lv 5/);
    element('admin-catalog').value='49';element('admin-add-quantity').value='1';
    const itemEdit=element('admin-add-item').onclick();await advance(100);await itemEdit;
    assert(sent.some(r=>r.type==='admin_mutate'&&r.operation==='item_add'&&r.value===49),'browser sends item mutation');
    assert.match(element('admin-inventory').innerHTML,/Longsword/);
    if(adminMapTest){
      const opened=element('admin-tab-map').onclick();await advance(100);await opened;
      assert.equal(element('admin-map-tab').hidden,false,'map tab opens');
      assert.match(element('admin-map-heading').textContent,/15 x 14/,'real room dimensions shown');
      assert.equal((element('admin-map-grid').innerHTML.match(/role="gridcell"/g)||[]).length,210,'all tiles rendered');
      element('admin-map-grid').onclick({target:{closest:()=>({dataset:{x:'4',y:'4'}})}});
      assert.match(element('admin-map-inspector').innerHTML,/X 4, Y 4/,'authoritative tile inspection');
      const teleported=element('admin-map-teleport').onclick();await advance(100);await teleported;
      assert(sent.some(r=>r.type==='admin_map_action'&&r.operation==='player_move'&&r.x===4&&r.y===4&&r.from_x===3),
        'browser sends player teleport with old coordinates');
      element('admin-map-grid').onclick({target:{closest:()=>({dataset:{x:'8',y:'8'}})}});
      element('admin-map-entity').value='1';const moved=element('admin-map-move-monster').onclick();await advance(100);await moved;
      assert(sent.some(r=>r.type==='admin_map_action'&&r.operation==='monster_move'&&r.index===1&&r.x===8),
        'browser sends exact monster identity');
      element('admin-map-catalog').value='49';element('admin-map-quantity').value='1';
      element('admin-map-grid').onclick({target:{closest:()=>({dataset:{x:'5',y:'5'}})}});
      const placed=element('admin-map-place-item').onclick();await advance(100);await placed;
      assert.match(element('admin-map-inspector').innerHTML,/Longsword/,'placed floor item inspected');
      element('admin-map-entity').value='2';const removed=element('admin-map-remove-item').onclick();await advance(100);await removed;
      assert(sent.some(r=>r.type==='admin_map_action'&&r.operation==='item_remove'&&r.index===2),
        'browser removes selected console item');
    }
    if(adminCombatTest){
      const opened=element('admin-tab-combat').onclick();await advance(100);await opened;
      assert.equal(element('admin-combat-tab').hidden,false,'combat tab opens');
      assert.match(element('admin-combat-summary').textContent,/Encounter 77/);
      assert.match(element('admin-combat-order').innerHTML,/Lesser Gray Ooze/);
      assert.match(element('admin-combat-watchdog').textContent,/3000 ms/);
      element('admin-combat-monster').value='m:0:1';
      const inspected=element('admin-combat-monster').onchange();await advance(100);await inspected;
      assert.match(element('admin-combat-ai').textContent,/aware false/);
      const forced=element('admin-combat-force').onclick();await advance(100);await forced;
      assert(sent.some(r=>r.type==='admin_combat_action'&&r.action==='force_end'&&r.encounter===77&&
        r.turn===1&&r.actor_id==='m:0:1'&&!r.confirmed),'monster turn uses stale-safe token');
      const playerForced=element('admin-combat-force').onclick();await advance(100);await playerForced;
      assert(sent.some(r=>r.type==='admin_combat_action'&&r.action==='force_end'&&r.actor_id==='p:1'&&r.confirmed),
        'player turn submits explicit confirmation');
      const refreshed=element('admin-combat-resync').onclick();await advance(100);await refreshed;
      assert(sent.some(r=>r.type==='admin_combat_action'&&r.action==='resync'),'client resync command sent');
    }
    if(adminMonsterTest){
      combatActive=false;
      const opened=element('admin-tab-monsters').onclick();await advance(100);await opened;
      assert.equal(element('admin-monsters-tab').hidden,false,'monster tab opens');
      assert.match(element('admin-monster-list').innerHTML,/Owlbear/,'server catalog is rendered');
      element('admin-monster-search').value='goblin';element('admin-monster-search').oninput();
      assert.match(element('admin-monster-list').innerHTML,/Goblin/,'catalog search filters by name');
      assert.doesNotMatch(element('admin-monster-list').innerHTML,/Owlbear/,'search excludes other monsters');
      element('admin-monster-search').value='';element('admin-monster-search').oninput();
      element('admin-monster-theme').value='4';element('admin-monster-theme').onchange();
      assert.doesNotMatch(element('admin-monster-list').innerHTML,/Goblin/,'theme filter uses registry metadata');
      element('admin-monster-theme').value='';element('admin-monster-theme').onchange();
      assert.equal((element('admin-monster-grid').innerHTML.match(/role="gridcell"/g)||[]).length,210,
        'authoritative room tiles are rendered for spawning');
      element('admin-monster-list').value='54';element('admin-monster-list').onchange();
      assert.match(element('admin-monster-details').textContent,/2×2/,'footprint metadata visible');
      element('admin-monster-variant').value='1';element('admin-monster-quantity').value='2';
      element('admin-monster-grid').onclick({target:{closest:()=>({dataset:{x:'8',y:'8'}})}});
      const spawned=element('admin-monster-spawn').onclick();await advance(100);await spawned;
      assert(sent.some(r=>r.type==='admin_monster_action'&&r.operation==='spawn'&&r.monster_id===54&&
        r.variant===1&&r.quantity===2&&r.x===8&&r.y===8),'group spawn carries selected registry ID and tile');
      element('admin-monster-existing').value='m:0:1:13';
      const removed=element('admin-monster-remove').onclick();await advance(100);await removed;
      assert(sent.some(r=>r.type==='admin_monster_action'&&r.operation==='remove'&&
        r.entity_id==='m:0:1:13'),'removal uses stable instance ID');
      const started=element('admin-monster-start').onclick();await advance(100);await started;
      assert(sent.some(r=>r.type==='admin_monster_action'&&r.operation==='start'&&
        r.entity_ids.includes('m:0:1:13')),'start sends authoritative room monster selection');
      const joined=element('admin-monster-join').onclick();await advance(100);await joined;
      assert(sent.some(r=>r.type==='admin_monster_action'&&r.operation==='spawn_join'),
        'active encounter uses the reinforcement operation');
    }
    adminGranted=false;await advance(3100);
    assert.equal(element('developer-console').hidden,true,'revoked grant hides panel');
    console.log('Developer Console: server grant, roster, progression, catalog, inventory and revocation UI passed.');return;
  }
  if(progressTest){
    const panel=()=>element('character-panel').innerHTML;
    assert.match(panel(),/XP<\/dt><dd>14,900 \/ 15,000/);
    assert.match(panel(),/Gold<\/dt><dd>1,250 GP/);
    progressionStage=1;await advance(1200);
    assert.match(panel(),/Lv 5/);assert.match(panel(),/XP<\/dt><dd>15,000 \/ 23,000/);
    assert.match(panel(),/Gold<\/dt><dd>950 GP/);
    progressionStage=2;await advance(1200);
    assert.match(panel(),/Lv 20/);assert.match(panel(),/XP<\/dt><dd>3,600,000 \/ MAX LEVEL/);
    console.log('Character progression panel: cumulative XP threshold, gold, level-up refresh, and max level passed.');
    return;
  }
  assert.match(element('party-panel').innerHTML,/Party \(2\/4\)/);assert.match(element('party-panel').innerHTML,/Reconnecting/);assert.match(element('party-panel').innerHTML,/Dungeon room 2/);
  assert.equal(element('messages').children.length,100,'browser message history is bounded at 100');assert.equal(element('messages').children.at(-1).textContent,'Game event 110');
  function verifyPixels(){for(let i=0;i<lastPixels.length;i+=4){let expected=[0,0,255,255];if(expectedPixels){const v=expectedPixels.readUInt16LE(i/2),r=v>>11,g=v>>5&63,b=v&31;expected=[r<<3|r>>2,g<<2|g>>4,b<<3|b>>2,255];}assert.deepEqual(Array.from(lastPixels.subarray(i,i+4)),expected,`pixel ${i/4}`);}}
  verifyPixels();
  if(textTest){
    const begin=sent.length;
    key('keydown',' ');await advance(120);key('keyup',' ');await advance(250);
    assert(sent.slice(begin).some(r=>r.action==='key: '&&r.down),'Space types a literal character while text_input is true');
    assert(!sent.slice(begin).some(r=>r.action==='encoder'),'Space does not prematurely accept a character name');
    for(const char of ['!','\u00e9']){key('keydown',char);key('keyup',char);}await advance(250);
    assert(!sent.slice(begin).some(r=>r.action==='key:!'||r.action==='key:\u00e9'),'unsupported text ignored locally');
    key('keydown','q');await advance(150);assert(sent.some(r=>r.action==='key:q'),'letters still type into character name');
    assert.equal(socket.readyState,Socket.OPEN,'text controls preserve connection');
  }
  // Contract for the requested browser defaults, including case and aliases.
  const bindings=textTest?[['ArrowLeft','ccw'],['ArrowRight','cw'],['Enter','encoder'],['Escape','b']]:
    [['q','ccw'],['Q','ccw'],['ArrowLeft','ccw'],['w','encoder'],['W','encoder'],[' ','encoder'],['e','cw'],['E','cw'],['ArrowRight','cw'],['a','a'],['A','a'],['Enter','a'],['d','b'],['D','b'],['Escape','b']];
  for(const [binding,action] of bindings){
    const start=sent.length;assert(key('keydown',binding));await advance(160);key('keyup',binding.toLowerCase());await advance(180);
    assert(sent.slice(start).some(r=>r.action===action&&r.down),binding+' sends '+action);
    if(action!=='cw'&&action!=='ccw')assert(sent.slice(start).some(r=>r.action===action&&!r.down),binding+' releases '+action);
  }
  for(const target of ['INPUT','SELECT','TEXTAREA','BUTTON']){
    const start=sent.length;for(const [binding] of bindings){assert(!key('keydown',binding,target));key('keyup',binding,target);}await advance(180);
    assert(!sent.slice(start).some(r=>r.action),'form controls retain normal keyboard input');
  }
  if(!textTest){
    for(const old of ['ArrowUp','ArrowDown','s','S'])assert(!key('keydown',old),'old binding removed: '+old);
    const start=sent.length;
    key('keydown','w');await advance(160);key('keydown',' ');await advance(800);key('keyup','w');await advance(160);
    assert.equal(sent.slice(start).filter(r=>r.action==='encoder'&&r.down).length,1,'two encoder aliases generate one held press');
    assert(!sent.slice(start).some(r=>r.action==='encoder'&&!r.down),'releasing one alias keeps the other held');
    key('keyup',' ');await advance(180);assert(sent.slice(start).some(r=>r.action==='encoder'&&!r.down),'last alias releases encoder');
  }else{
    for(const letter of ['w','e','a','d']){const start=sent.length;key('keydown',letter);await advance(160);key('keyup',letter);assert(sent.slice(start).some(r=>r.action==='key:'+letter),'name-entry letters override gameplay aliases');}
  }
  const initial=lastPixels;
  for(const scale of ['1','2','3','4','5','fit']){element('scale').value=scale;element('scale').onchange();assert.equal(canvas.width,240);assert.equal(canvas.height,240);const expected=scale==='fit'?3:Number(scale);assert.equal(canvas.style.width,`${expected*240}px`);assert.equal(lastPixels,initial);}
  assert.equal(key('keydown',' ','INPUT'),false);
  if(textTest){
    const spacesBefore=sent.filter(r=>r.action==='key: ').length;
    assert.equal(key('keydown',' '),true);await advance(100);
    key('keydown',' ','CANVAS',true);await advance(800);
    assert.equal(sent.filter(r=>r.action==='key: ').length,spacesBefore+1,'holding/repeat types one space');
    key('keyup',' ');await advance(100);
  }else{
    const encoderBefore=sent.filter(r=>r.action==='encoder'&&r.down).length;
    assert.equal(key('keydown',' '),true);await advance(100);
    assert.equal(sent.filter(r=>(r.type==='input'||r.type==='interact')&&r.action==='encoder'&&r.down).length,encoderBefore+1);
    key('keydown',' ','CANVAS',true);await advance(800);
    assert.equal(sent.filter(r=>(r.type==='input'||r.type==='interact')&&r.action==='encoder'&&r.down).length,encoderBefore+1,'holding/repeat does not send movement presses');
    key('keyup',' ');await advance(100);assert(sent.some(r=>(r.type==='input'||r.type==='interact')&&r.action==='encoder'&&!r.down));
  }
  key('keydown','ArrowRight');await advance(1000);assert(sent.filter(r=>(r.type==='input'||r.type==='interact')&&r.action==='cw').length>1);
  events['window:blur']();await advance(200);const rotary=sent.filter(r=>(r.type==='input'||r.type==='interact')&&r.action==='cw').length;
  await advance(1000);assert.equal(sent.filter(r=>(r.type==='input'||r.type==='interact')&&r.action==='cw').length,rotary,'blur stops repeat');
  assert(sent.some(r=>(r.type==='input'||r.type==='interact')&&r.action==='release'));
  const beforeMouse=sent.length;let prevented=false;
  events['viewport:wheel']({deltaY:-1,preventDefault(){prevented=true;}});assert(prevented);await advance(180);
  events['viewport:wheel']({deltaY:1,preventDefault(){}});await advance(180);
  events['viewport:pointerdown']({target:canvas,button:2,preventDefault(){prevented=true;}});await advance(180);
  events['viewport:pointerdown']({target:canvas,button:0,preventDefault(){prevented=true;}});await advance(180);
  assert(sent.slice(beforeMouse).some(r=>r.action==='ccw'&&r.down),'wheel up rotates previous');
  assert(sent.slice(beforeMouse).some(r=>r.action==='cw'&&r.down),'wheel down rotates next');
  assert(sent.slice(beforeMouse).some(r=>r.action==='a'&&r.down),'left click maps to Button A');
  assert(sent.slice(beforeMouse).some(r=>r.action==='b'&&r.down),'right click maps to Button B');
  element('messages').scrollTop=0;events['messages:scroll']();await advance(1200);
  assert.equal(element('messages').scrollTop,0,'new messages do not steal an upward scroll position');
  events['messages:scroll']();
  // A stalled response plus rapid inputs must collapse to release, never leave
  // a rotary interval running after its held-key state has been discarded.
  socket.stall=true;await advance(100);key('keydown','ArrowRight');
  for(let i=0;i<10;i++){key('keydown',' ');key('keyup',' ');}
  key('keyup','ArrowRight');socket.stall=false;socket.respond(socket.blocked);await flush();
  const sentBefore=sent.length;await advance(1800);
  assert.equal(sent.slice(sentBefore).filter(r=>(r.type==='input'||r.type==='interact')&&r.action==='cw').length,0,'overflow cancels held repeat');
  documentMock.hidden=true;events['document:visibilitychange']();await advance(100);
  element('disconnect').onclick();await flush();assert.equal(element('resume').disabled,false);assert.equal(element('connect').querySelector().disabled,false,'Connect remains usable for the owned session');
  element('resume').onclick();await flush();await advance(1000);
  assert.match(element('status').textContent,/Connected/);
  verifyPixels();
  if(retryTest){
    const first=socket,begin=sent.length;first.close(1006,"network interruption");await flush();
    assert.match(element('status').textContent,/reconnecting/);await advance(499);assert.equal(socket,first,'first retry waits 0.5 seconds');
    await advance(700);assert.notEqual(socket,first);assert.match(element('status').textContent,/Reconnected/);
    const recovered=sent.slice(begin);assert(recovered.some(r=>r.type==='reconnect'),'recovers existing ownership');assert(!recovered.some(r=>r.type==='join'),'never creates a replacement character');
    const count=socketCount;socket.close(4001,'replaced');await flush();await advance(6000);assert.equal(socketCount,count,'superseded tab must not fight for control');assert.match(element('status').textContent,/Replaced/);
    element('resume').onclick();await flush();await advance(500);assert.match(element('status').textContent,/Connected/);
    failOpens=5;const before=socketCount;socket.close(1006,'interruption');await flush();
    for(const [index,delay] of [500,1000,2000,4000,5000,5000].entries()){
      await advance(delay-1);assert.equal(socketCount,before+index,'bounded backoff '+delay);
      await advance(1);assert.equal(socketCount,before+index+1,'retry at '+delay);
    }
    await advance(500);assert.match(element('status').textContent,/Reconnected/);
    failOpens=100;socket.close(1006,'long interruption');await flush();await advance(130000);
    const stopped=socketCount;await advance(10000);assert.equal(socketCount,stopped,'retry stops after grace');
    assert.match(element('status').textContent,/grace ended/);failOpens=0;
    element('resume').onclick();await flush();await advance(500);assert.match(element('status').textContent,/Connected/);
    console.log('Automatic reconnect: deterministic first retry, ownership recovery, no Join replay and no duplicate-tab reconnect fight passed.');
  }
  if(privateTest){
    assert.equal(element('developer-console').hidden,true,'ordinary authenticated user sees no console');
    assert(!sent.some(r=>r.type==='admin_roster'||r.type==='admin_character'||r.type==='admin_set'),'ordinary browser sends no privileged requests');
    assert.equal(socket.url,'wss://game.test.ts.net/');assert.equal(element('secret').required,false);assert.equal(element('secret').closest().hidden,true);
    assert(sent.filter(r=>r.type==='authenticate').every(r=>!('secret' in r)&&!('identity' in r)));
    assert(sent.filter(r=>r.type==='reconnect').every(r=>!('token' in r)&&!('player_id' in r)));
    const leave=element('leave').onclick();await advance(1000);await leave;await flush();
    assert(sent.some(r=>r.type==='leave'));assert.equal(element('leave').disabled,true);assert.equal(element('connect').querySelector().disabled,false);
    console.log('Private client: WSS, no shared secret or bearer reconnect proof, identity recovery, verified-identity reconnect UI, and confirmed Leave passed.');
  }
  if(interactTest){
    for(let i=0;i<sent.length;i++)assert(sent.filter(r=>r.at>=sent[i].at&&r.at<sent[i].at+1000).length<=18,'rolling request cap');
    assert(sent.some(r=>r.type==='interact'&&r.action),'controls carry visual cursor');
  }
  if(emergencyTest){
    assert.match(fs.readFileSync(path.join(path.dirname(process.argv[2]),'play.html'),'utf8'),/id="emergency-exit"/);
    socket.stall=true;await advance(100);
    const recovered=element('emergency-exit').onclick();await flush();
    assert(sent.some(r=>r.type==='emergency_exit'),'recovery bypasses pending frame');
    await recovered;
    assert.match(element('status').textContent,/Emergency exit succeeded/);
    const stale=socket.blocked;socket.stall=false;if(stale)socket.respond(stale);await flush();await advance(100);
    assert.equal(socket.readyState,Socket.OPEN,'late pre-recovery frame cannot close recovered session');
    socket.stall=true;await advance(100);
    failEmergency=true;const failed=element('emergency-exit').onclick();await flush();await advance(8100);await failed;
    assert.match(element('status').textContent,/Recovery not confirmed/);
    assert.equal(element('resume').disabled,false,'unresponsive server leaves reconnect available');
    console.log('Emergency Exit: independent control request, success confirmation, and unconfirmed recovery fallback passed.');
  }
  console.log('Playable client: exact RLE color decode, integer zoom, default mappings, form exclusion, held encoder click, focus release, bounded overflow/repeat and reconnect affordance passed.');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
