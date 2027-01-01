"use strict";
(() => {
  const $=id=>document.getElementById(id), canvas=$("display"), ctx=canvas.getContext("2d",{alpha:false,willReadFrequently:true});
  const audio=window.PfmeAudio?new window.PfmeAudio():null;
  const accountMode=$("connect").dataset?.accountAuth==="true";
  if(accountMode)setInterval(()=>{fetch('/accounts/presence/',{credentials:'same-origin',cache:'no-store'}).then(r=>{if(r.status===401){wanted=false;clearTimeout(retryTimer);ws?.close();status('Your login expired. Sign in again.');}}).catch(()=>{});},15000);
  const privateMode=$("connect").dataset?.authMode==="serve";
  if(privateMode){$("secret").required=false;$("secret").closest("label").hidden=true;}
  ctx.imageSmoothingEnabled=false;
  const image=ctx.createImageData(240,240);
  for(let i=3;i<image.data.length;i+=4) image.data[i]=255;
  let leaving=false, interactiveFrames=false, browserStateAvailable=false, lastSent=0, textInput=false, pumping=false, wanted=false, retryTimer=null, retryAttempt=0, lostAt=0, generation=0;
  const rpcTimes=[];
  let ws=null, secret="", proof="", id=0, pending=null, emergencyPending=null, playing=false, since="0", offset=0, chunks=[], total=0;
  const supersededReplies=new Set();
  let requests=[], held=new Set(), heldSources=new Map(), repeat=new Map(), scheduled=null, connecting=false, disconnectReason="";
  let messageCursor="0",lastStatePoll=0,followMessages=true;
  let connectedOnce=false, disconnectedSince=null, lastServerReply=null, disconnectAlert=false;
  let adminEnabled=false,adminBusy=false,adminSelected=null,lastAdminPoll=0;
  let adminInventory=[],adminEquipment=[],catalogItems=[],catalogOffset=0,catalogNext=null,catalogHistory=[],catalogLoaded=false;
  let adminMapState=null,adminMapSelection=null,adminMapTab=false,adminCombatTab=false,adminMonstersTab=false,adminCombatState=null;
  let adminMonsterCatalog=[],adminMonstersLoaded=false;
  const canPlay=()=>playing&&!disconnectAlert;
  function showDisconnectAlert(show){
    if(disconnectAlert===show)return;
    disconnectAlert=show;$("disconnect-overlay").hidden=!show;
    for(const button of $("controls").querySelectorAll("button"))button.disabled=show;
    if(show){releaseAll();audio?.pause();}
  }
  function monitorConnection(){
    if(!connectedOnce)return;
    const now=Date.now();
    if(playing&&lastServerReply!==null&&now-lastServerReply>=5000){
      if(disconnectedSince===null)disconnectedSince=lastServerReply;
      showDisconnectAlert(true);
      // The existing close/retry flow recovers an unresponsive open socket.
      ws?.close(4000,"server_unresponsive");
    }else if(!playing&&disconnectedSince!==null&&now-disconnectedSince>=5000)showDisconnectAlert(true);
  }
  setInterval(monitorConnection,250);
  const messageList=$("messages");
  const status=text=>{$("status").textContent=text;const connection=$("connection-state");
    if(connection)connection.textContent=/reconnect/i.test(text)?"Reconnecting":/^(Connected|Reconnected)/i.test(text)?"Connected":/disconnect|expired|server is full|failed|unavailable|grace ended|replaced/i.test(text)?"Disconnected":playing?"Connected":"Disconnected";};
  function esc(value){return String(value??"").replace(/[&<>"']/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;","\"":"&quot;","'":"&#39;"}[c]));}
  const count=value=>Number(value??0).toLocaleString("en-US");
  function hideAdmin(){adminEnabled=false;adminSelected=null;catalogLoaded=false;adminMonstersLoaded=false;adminMonsterCatalog=[];adminMapState=null;adminCombatState=null;$("developer-console").hidden=true;$("admin-target").innerHTML="";}
  const adminNumber=id=>{const value=Number($(id).value);if(!Number.isSafeInteger(value)||value<0||value>4294967295)throw new Error("Enter a valid whole number.");return value;};
  const itemFields=row=>({slot:row.slot,item_id:row.item_id,enhancement:row.enhancement,properties:row.properties});
  const adminErrors={UnsafeLevelDecrease:"This level or XP change would undo learned progression. It was not applied.",
    InvalidProgressionState:"This character's level and XP are inconsistent. Correct the save before editing progression.",
    CombatBusy:"Finish combat before editing progression, abilities, or items.",
    InventoryFullOrDuplicate:"Inventory is full, or this unique item is already owned.",
    InventoryFull:"Inventory is full; unequipping would lose the item.",
    StaleItem:"The selected item changed. Refresh the character and try again.",
    InvalidItem:"Select a valid existing item.",InvalidQuantity:"Enter a valid stack quantity.",
    EquipmentConflict:"That equipment conflicts with an equipped item.",EquipUnavailable:"This item cannot be equipped here.",
    DungeonUnavailable:"Select a character in an active dungeon.",RoomUnavailable:"That room has not been initialized yet.",
    BlockedTileOrRoom:"That tile is blocked, occupied, or out of bounds.",PartyRoomConflict:"The move would separate the party beyond its room limit.",
    RoomFull:"The destination room has no free entity slot.",StaleEntity:"The entity or its position changed. Refresh the map."};
  adminErrors.InteractionBusy='Close the character menu or item interaction before editing the map.';
  Object.assign(adminErrors,{NoEncounter:'No active encounter.',StaleTurn:'That turn changed. Refresh combat before retrying.',
    ResolutionPending:'An attack, spell, or condition is still resolving.',ConfirmationRequired:'Confirm before advancing a player turn.',
    HostilesRemainOrResolutionPending:'Living hostiles or pending effects still prevent completion.'});
  Object.assign(adminErrors,{SafeEntrance:'The dungeon entrance remains safe; choose another room.',
    InvalidMonsterOrVariant:'That monster or variant is not available at this dungeon level.',
    EncounterStateChanged:'The encounter state changed. Refresh and try again.',
    EncounterActive:'An encounter is already active.',EncounterRoomMismatch:'Choose the active encounter room.',
    StaleEncounterSelection:'Room monsters changed. Refresh and start with all living room monsters.',
    NoSpawnTiles:'There are not enough nearby free tiles for this group.',
    SpawnFailed:'Monster initialization failed; no group was kept.',
    EncounterStartFailed:'The game could not start combat in this room.'});
  const monsterRoles=['Normal','Elite','Boss','Support','Spellcaster','Control'];
  const monsterCr=value=>Number(value)<4?['1/8','1/4','1/3','1/2'][Number(value)]:String(Number(value)-3);
  function renderAdminMonsterCatalog(){
    if(!adminMonstersLoaded)return;
    const list=$('admin-monster-list'),previous=list.value;
    const query=$('admin-monster-search').value.trim().toLowerCase();
    const theme=$('admin-monster-theme').value,role=$('admin-monster-role').value;
    const filtered=adminMonsterCatalog.filter(m=>(!query||`${m.name} ${m.theme}`.toLowerCase().includes(query))&&
      (!theme||String(m.theme_id)===theme)&&(!role||String(m.role)===role));
    list.innerHTML=filtered.map(m=>`<option value="${Number(m.monster_id)}">${esc(m.name)} · CR ${monsterCr(m.cr)} · ${esc(m.theme)}</option>`).join('');
    if(filtered.some(m=>String(m.monster_id)===previous))list.value=previous;
    renderAdminMonsterDetails();
  }
  function renderAdminMonsterDetails(){
    const m=adminMonsterCatalog.find(row=>String(row.monster_id)===$('admin-monster-list').value);
    $('admin-monster-details').textContent=m?`${m.name} | ${m.theme} | minimum level ${m.min_level||'unlisted'} | CR ${monsterCr(m.cr)} | ${monsterRoles[m.role]||'Normal'} | footprint ${m.width}×${m.height}`:'No matching monster.';
    const variant=$('admin-monster-variant'),selected=variant.value;
    variant.innerHTML=(m?.variants||[]).map(v=>`<option value="${Number(v)}">${['Standard','Veteran (level 10+)','Elite (level 13+)','Legendary (level 17+)'][Number(v)]}</option>`).join('');
    if((m?.variants||[]).some(v=>String(v)===selected))variant.value=selected;
  }
  async function loadAdminMonsters(){
    if(adminMonstersLoaded)return;
    const all=[];let offset=0;
    while(offset!==null){const page=await rpc('admin_monster_catalog',{offset});all.push(...(page.monsters||[]));offset=page.next;}
    adminMonsterCatalog=all;adminMonstersLoaded=true;
    const themes=[...new Map(all.map(m=>[m.theme_id,m.theme])).entries()];
    $('admin-monster-theme').innerHTML='<option value="">All themes</option>'+themes.map(([id,name])=>`<option value="${Number(id)}">${esc(name)}</option>`).join('');
    $('admin-monster-role').innerHTML='<option value="">All roles</option>'+monsterRoles.map((name,index)=>`<option value="${index}">${name}</option>`).join('');
    renderAdminMonsterCatalog();
  }
  function renderAdminMonsterMap(map){
    $('admin-monster-room').innerHTML=(map.rooms||[]).map(room=>`<option value="${Number(room)}"${room===map.room?' selected':''}>Room ${Number(room)+1}</option>`).join('');
    $('admin-monster-grid').style.gridTemplateColumns=`repeat(${map.width},22px)`;
    $('admin-monster-grid').innerHTML=(map.tiles||[]).map((tile,index)=>{
      const x=index%map.width,y=Math.floor(index/map.width),occupied=(map.entities||[]).find(e=>x>=e.x&&x<e.x+e.width&&y>=e.y&&y<e.y+e.height);
      const terrain=tile===1||tile===38?'wall':tile===3?'door':(map.flags[index]&1)?'floor':'other';
      const icon=occupied?.kind==='player'?'P':occupied?.kind==='monster'?'M':occupied?.kind==='item'?'I':occupied?.kind==='chest'?'C':'';
      return `<button type="button" role="gridcell" data-x="${x}" data-y="${y}" data-terrain="${terrain}" class="${adminMapSelection?.x===x&&adminMapSelection?.y===y?'selected':''}" title="(${x},${y}) ${esc(terrainNames[tile]||'Unknown')}">${icon}</button>`;
    }).join('');
    const monsters=(map.entities||[]).filter(e=>e.kind==='monster'),selected=$('admin-monster-existing').value;
    $('admin-monster-existing').innerHTML=monsters.map(e=>`<option value="${esc(e.entity_id)}">${esc(e.name)} [${esc(e.entity_id)}] (${e.x},${e.y})${e.alive?'':' defeated'}</option>`).join('');
    if(monsters.some(e=>e.entity_id===selected))$('admin-monster-existing').value=selected;
    const tile=adminMapSelection,index=tile?tile.y*map.width+tile.x:-1;
    $('admin-monster-inspector').textContent=tile?`Room ${Number(map.room)+1}, (${tile.x},${tile.y}): ${terrainNames[map.tiles[index]]||'Unknown'}, ${map.flags[index]&1?'walkable':'blocked'}`:`Room ${Number(map.room)+1}, dungeon level ${map.encounter_level}. Select a tile.`;
  }
  async function sendAdminMonsterAction(operation,fields={}){
    if(adminSelected===null||!adminMapState)throw new Error('Select a dungeon character and room.');
    const tile=adminMapSelection||{x:0,y:0};
    const data=await rpc('admin_monster_action',{controller:adminSelected,operation,
      room:adminMapState.room,x:tile.x,y:tile.y,monster_id:0,variant:0,quantity:0,
      entity_id:'',entity_ids:[],...fields});
    await loadAdminMap(adminMapState.room);
    if(data.encounter_active||adminCombatState?.active)await loadAdminCombat();
    $('admin-status').textContent=data.created?.length?`Created ${data.created.map(e=>`${e.name} [${e.entity_id}] at (${e.x},${e.y})`).join('; ')}.`:
      data.removed?`Removed ${data.removed.name} [${data.removed.entity_id}] without rewards.`:
      'Encounter state updated.';
  }
  const aiStates=['Start','Move','Action','Attack','End','Thinking'];
  function renderAdminCombat(c){
    adminCombatState=c;
    $('admin-combat-summary').textContent=c.active?`Party ${c.party_id} | Encounter ${c.encounter} | Round ${c.round} | ${['None','Initiative','Turn','End'][c.phase]||'Unknown'} | Current ${c.actor_id||'none'} (${c.turn_owner}) | ${c.elapsed_ms} ms elapsed`:'No active encounter.';
    $('admin-combat-watchdog').textContent=c.active?`Watchdog: ${c.watchdog_armed?'armed':'not armed'} | ${c.actor_monster?'Monster':'Player'} turn | inactivity ${c.watchdog_active_ms}/${c.watchdog_timeout_ms} ms | presentation ${c.watchdog_pending_kind?`${c.watchdog_pending_ms} ms (phase ${c.watchdog_pending_kind})`:'none'} | hard limit ${c.watchdog_hard_limit_ms} ms | turn started ${c.turn_started_at} | last activation ${c.last_watchdog_at||'none'} ${c.last_watchdog_reason||''}`:'';
    $('admin-combat-warning').textContent=c.warning||'';
    $('admin-combat-order').innerHTML=(c.order||[]).map((row,i)=>`<div>${i===c.current_index?'▶ ':''}${esc(row.name)} [${esc(row.entity_id)}] HP ${row.hp}/${row.max_hp} @ room ${row.room}, (${row.x},${row.y}) · ${row.defeated?'Defeated':row.disconnected?'Disconnected':row.unable_to_act?'Unable to act':'Alive'}${row.conditions?` · ${esc(row.conditions)}`:''}</div>`).join('')||'No initiative order.';
    const selected=$('admin-combat-monster').value;
    $('admin-combat-monster').innerHTML=(c.order||[]).filter(row=>row.monster).map(row=>`<option value="${esc(row.entity_id)}">${esc(row.name)} [${esc(row.entity_id)}]</option>`).join('');
    if((c.order||[]).some(row=>row.monster&&row.entity_id===selected))$('admin-combat-monster').value=selected;
    $('admin-combat-force').disabled=!c.active||!c.actor_id||c.actor_id==='none';
    $('admin-combat-resync').disabled=!c.active;
    $('admin-combat-complete').disabled=!c.can_complete;
    $('admin-monster-spawn').disabled=!!c.active;
    $('admin-monster-join').disabled=!c.active||c.phase!==2;
    $('admin-monster-start').disabled=!!c.active;
    $('admin-monster-complete').disabled=!c.can_complete;
    $('admin-combat-events').innerHTML=(c.events||[]).map(e=>`<div>${e.at} ms · ${esc(e.kind)} ${esc(e.actor)}: ${esc(e.detail)}</div>`).join('')||'No recent combat events.';
  }
  async function loadAdminCombat(){
    if(adminSelected===null)throw new Error('Select a connected character first.');
    renderAdminCombat((await rpc('admin_combat',{controller:adminSelected})).combat);
    if(adminCombatState.active&&$('admin-combat-monster').value)await loadAdminAi();
    else $('admin-combat-ai').textContent='Select a monster.';
  }
  async function loadAdminAi(){
    const entityId=$('admin-combat-monster').value;
    if(!entityId)return;
    const a=(await rpc('admin_combat_monster',{controller:adminSelected,entity_id:entityId})).monster;
    $('admin-combat-ai').textContent=`${a.name} [${a.entity_id}], type ${a.monster_id} | AI ${aiStates[a.ai_state]||a.ai_state} | (${a.x},${a.y}) | Generic AI target ${a.target_id||'none'} (${a.target_x},${a.target_y}) | distance ${a.distance} | aware ${a.aware} | detected ${a.target_detected} | valid ${a.target_valid} | LOS ${a.line_of_sight} | path ${a.path_available} | detection range ${a.detection_range} | in combat ${a.in_encounter} | move ${a.movement} (${a.move_available?'available':'spent'}) | standard ${a.standard_available} | can act ${a.can_act} | effects ${a.conditions||'none'} | attacks ${a.attacks||'none'} | spells ${a.spells||'none'} | last attempt ${a.last_attempt||'none'} | result ${a.last_result||'none'}`;
  }
  async function sendAdminCombatAction(action,confirmed=false){
    const c=adminCombatState;if(!c?.active)throw new Error('No active encounter.');
    renderAdminCombat((await rpc('admin_combat_action',{controller:adminSelected,action,
      encounter:c.encounter,turn:c.turn,actor_id:c.actor_id,confirmed})).combat);
    $('admin-status').textContent='Combat state updated.';
  }
  async function sendAdminMutation(operation,fields={}){
    if(adminSelected===null)throw new Error("Select a character first.");
    const data=await rpc("admin_mutate",{controller:adminSelected,operation,value:0,slot:0,item_id:0,enhancement:0,properties:0,quantity:0,...fields});
    showAdminCharacter(data.character);$("admin-status").textContent="Character updated.";
  }
  async function loadAdminCatalog(offset){
    const data=await rpc("admin_catalog",{offset});catalogOffset=data.offset;catalogNext=data.next;catalogItems=data.items||[];catalogLoaded=true;
    $("admin-catalog").innerHTML=catalogItems.map(item=>`<option value="${Number(item.item_id)}">${esc(item.name)}</option>`).join("");
    $("admin-map-catalog").innerHTML=catalogItems.map(item=>`<option value="${Number(item.item_id)}">${esc(item.name)}</option>`).join("");
    $("admin-catalog-prev").disabled=!catalogHistory.length;$("admin-catalog-next").disabled=catalogNext===null;
    $("admin-catalog").value=String(catalogItems[0]?.item_id??"");showCatalogDescription();
  }
  function showCatalogDescription(){const item=catalogItems.find(row=>row.item_id===Number($("admin-catalog").value));$("admin-item-description").textContent=item?.description||"";}
  const terrainNames=['Void','Wall','Floor','Door','Chest spawn','Loot spawn','NPC spawn','Trap','Exit','Player start','Enemy start','Large spider start','Skeleton mage start','Skeleton start','Fountain','Grass','Tree','Mud','Brush','Stone','Water','Rubble','Pillar','Statue','Brazier','Crate','Barrel','Low bell','Mid bell','High bell','Bell rune','Number puzzle','Number clue','Medium spider start','Barrel debris','Chair','Drawers','Mimic spawn','Entrance wall'];
  const roomNames=['Entrance','Combat','Ambush','Puzzle','Treasure','Empty','Boss'];
  function inspectAdminTile(){
    if(!adminMapState||!adminMapSelection){$("admin-map-inspector").textContent="Select a tile.";return;}
    const {x,y}=adminMapSelection,index=y*adminMapState.width+x,flag=adminMapState.flags[index]||0;
    const occupants=adminMapState.entities.filter(e=>x>=e.x&&x<e.x+e.width&&y>=e.y&&y<e.y+e.height);
    const labels=[flag&2?'Trap':'',flag&4?'Furniture':'',flag&8?'Fountain':'',flag&16?'Door':''].filter(Boolean);
    for(const feature of adminMapState.environment||[]){
      if(feature.x===x&&feature.y===y)
        labels.push(`${feature.kind} (${feature.state}${feature.depth_ft?`, ${Number(feature.depth_ft)} ft`:''})`);
    }
    $("admin-map-inspector").innerHTML=`<strong>Room ${Number(adminMapState.room)+1} (${esc(roomNames[adminMapState.room_type]||'Unknown')}), X ${x}, Y ${y}</strong> &middot; ${esc(terrainNames[adminMapState.tiles[index]]||'Unknown terrain')} &middot; ${flag&1?'Walkable':'Blocked'}<br>Flags: ${esc(labels.join(', ')||'None')}<br>Occupants: ${occupants.length?occupants.map(e=>`${esc(e.kind)}: ${esc(e.name)}${e.kind==='item'?` x${Number(e.quantity)}`:''}`).join(', '):'None'}`;
  }
  function renderAdminMap(map){
    adminMapState=map;
    if(!adminMapSelection||adminMapSelection.room!==map.room)adminMapSelection=null;
    $("admin-map-heading").textContent=`Room ${Number(map.room)+1} (${roomNames[map.room_type]||'Unknown'}) | ${map.width} x ${map.height} tiles | Selected player in room ${Number(map.actor_room)+1}`;
    $("admin-map-room").innerHTML=(map.rooms||[]).map(room=>`<option value="${Number(room)}"${room===map.room?' selected':''}>Room ${Number(room)+1}</option>`).join('');
    $("admin-map-grid").style.gridTemplateColumns=`repeat(${map.width},22px)`;
    $("admin-map-grid").innerHTML=(map.tiles||[]).map((tile,index)=>{
      const x=index%map.width,y=Math.floor(index/map.width),occupied=(map.entities||[]).find(e=>x>=e.x&&x<e.x+e.width&&y>=e.y&&y<e.y+e.height);
      const terrain=tile===1||tile===38?'wall':tile===3?'door':(map.flags[index]&1)?'floor':'other';
      const icon=occupied?.kind==='player'?'P':occupied?.kind==='monster'?'M':occupied?.kind==='item'?'I':occupied?.kind==='chest'?'C':'';
      return `<button type="button" role="gridcell" data-x="${x}" data-y="${y}" data-terrain="${terrain}" data-occupied="${esc(occupied?.kind||'')}" class="${adminMapSelection?.x===x&&adminMapSelection?.y===y?'selected':''}" title="X ${x}, Y ${y}: ${esc(terrainNames[tile]||'Unknown')}">${icon}</button>`;
    }).join('');
    const existing=Number($("admin-map-entity").value);
    const movable=(map.entities||[]).filter(e=>e.kind==='monster'||(e.kind==='item'&&e.admin_placed));
    $("admin-map-entity").innerHTML=movable.map(e=>`<option value="${Number(e.index)}">${esc(e.name)} (${Number(e.x)},${Number(e.y)})</option>`).join('');
    if(movable.some(e=>e.index===existing))$("admin-map-entity").value=String(existing);
    inspectAdminTile();
    renderAdminMonsterMap(map);
  }
  async function loadAdminMap(room=255){
    if(adminSelected===null)throw new Error('Select a dungeon character first.');
    renderAdminMap((await rpc('admin_map',{controller:adminSelected,room})).map);
  }
  async function sendAdminMapAction(operation,fields={}){
    if(!adminMapState||!adminMapSelection)throw new Error('Select a tile first.');
    const {x,y}=adminMapSelection;
    const data=await rpc('admin_map_action',{controller:adminSelected,operation,room:adminMapState.room,x,y,
      index:0,monster_id:0,item_id:0,quantity:0,from_room:0,from_x:0,from_y:0,...fields});
    renderAdminMap(data.map);$("admin-status").textContent='Map updated.';
  }
  function showAdminCharacter(c){
    $("admin-character").textContent=`${c.name} — ${c.class} Lv ${c.level} | HP ${c.hp}/${c.max_hp} | Mana ${c.mp}/${c.max_mp} | XP ${count(c.total_xp)} | Gold ${count(c.gold)} GP`;
    $("admin-hp").value=c.hp;$("admin-hp").max=c.max_hp;
    $("admin-mp").value=c.mp;$("admin-mp").max=c.max_mp;$("admin-gold").value=c.gold;
    $("admin-level").value=c.level;$("admin-xp").value=c.total_xp;
    $("admin-next-xp").textContent=Number(c.level)>=20?"Next level: MAX LEVEL":`Next level threshold: ${count(c.next_level_xp)} cumulative XP`;
    if(Array.isArray(c.base_abilities))for(const [index,name] of ['str','dex','con','int','wis','cha'].entries())$("admin-"+name).value=c.base_abilities[index];
    if(c.derived)$("admin-derived").textContent=`BAB ${c.derived.bab} · Fort ${c.derived.fortitude} · Ref ${c.derived.reflex} · Will ${c.derived.will} · Melee ${c.derived.melee_attack} · Ranged ${c.derived.ranged_attack} · AC ${c.derived.ac}`;
    adminInventory=Array.isArray(c.inventory)?c.inventory:[];adminEquipment=Array.isArray(c.equipment)?c.equipment:[];
    $("admin-inventory").innerHTML=adminInventory.map(row=>`<div class="admin-item-row"><span title="${esc(row.description)}">${esc(row.name)} ×${Number(row.quantity)} (slot ${Number(row.slot)+1})</span><button type="button" data-op="item_remove" data-slot="${Number(row.slot)}">Remove 1</button>${row.stackable?`<label>Stack <input id="admin-quantity-${Number(row.slot)}" type="number" min="1" max="255" value="${Number(row.quantity)}"></label><button type="button" data-op="item_quantity" data-slot="${Number(row.slot)}">Set quantity</button>`:""}<button type="button" data-op="item_equip" data-slot="${Number(row.slot)}">Equip</button></div>`).join("")||"No carried items.";
    const slotNames=['Melee','Ranged','Shield','Armor'];
    $("admin-equipment").innerHTML=adminEquipment.map(row=>`<div class="admin-item-row"><span>${esc(slotNames[row.slot]||'Slot')}: ${esc(row.name)}</span>${row.quantity?`<button type="button" data-op="item_unequip" data-slot="${Number(row.slot)}">Unequip</button>`:""}</div>`).join("");
    for(const button of $("admin-inventory").querySelectorAll('button[data-op="item_equip"]'))
      button.hidden=!adminInventory.some(row=>row.slot===Number(button.dataset.slot)&&row.equippable);
  }
  async function refreshAdmin(){
    const data=await rpc("admin_roster"),parties=data.parties||[];
    const players=parties.flatMap(p=>(p.players||[]).map(c=>({party:p.id,...c})));
    if(!players.some(c=>c.controller===adminSelected))adminSelected=players[0]?.controller??null;
    $("admin-target").innerHTML=players.map(c=>`<option value="${Number(c.controller)}"${c.controller===adminSelected?" selected":""}>${esc(c.party)} — ${esc(c.name)}</option>`).join("");
    if(adminSelected!==null)showAdminCharacter((await rpc("admin_character",{controller:adminSelected})).character);
    else $("admin-character").textContent="No connected characters.";
    if(!catalogLoaded)await loadAdminCatalog(0);
    if(adminMapTab&&adminSelected!==null)await loadAdminMap(adminMapState?.room??255);
    if(adminCombatTab&&adminSelected!==null)await loadAdminCombat();
    if(adminMonstersTab&&adminSelected!==null){await loadAdminMonsters();await loadAdminMap(adminMapState?.room??255);await loadAdminCombat();}
    lastAdminPoll=Date.now();
  }
  async function adminOperation(operation){
    if(!adminEnabled||adminBusy||!playing)return;
    adminBusy=true;
    try{
      while(pending||pumping)await new Promise(resolve=>setTimeout(resolve,20));
      await operation();
    }catch(error){
      if(error.code==="Forbidden")hideAdmin();
      $("admin-status").textContent=adminErrors[error.code]||error.message;
    }finally{adminBusy=false;if(playing)wake();}
  }
  $("admin-refresh").onclick=()=>adminOperation(refreshAdmin);
  $("admin-tab-character").onclick=()=>{adminMapTab=false;adminCombatTab=false;adminMonstersTab=false;$("admin-character-tab").hidden=false;$("admin-map-tab").hidden=true;$("admin-combat-tab").hidden=true;$("admin-monsters-tab").hidden=true;};
  $("admin-tab-map").onclick=()=>adminOperation(async()=>{
    adminMapTab=true;adminCombatTab=false;adminMonstersTab=false;$("admin-character-tab").hidden=true;$("admin-map-tab").hidden=false;$("admin-combat-tab").hidden=true;$("admin-monsters-tab").hidden=true;
    await loadAdminMap(adminMapState?.room??255);
  });
  $("admin-tab-combat").onclick=()=>adminOperation(async()=>{
    adminMapTab=false;adminCombatTab=true;adminMonstersTab=false;$("admin-character-tab").hidden=true;$("admin-map-tab").hidden=true;$("admin-combat-tab").hidden=false;$("admin-monsters-tab").hidden=true;
    await loadAdminCombat();
  });
  $("admin-tab-monsters").onclick=()=>adminOperation(async()=>{
    adminMapTab=false;adminCombatTab=false;adminMonstersTab=true;
    $("admin-character-tab").hidden=true;$("admin-map-tab").hidden=true;
    $("admin-combat-tab").hidden=true;$("admin-monsters-tab").hidden=false;
    await loadAdminMonsters();await loadAdminMap(adminMapState?.room??255);await loadAdminCombat();
  });
  $("admin-monster-search").oninput=renderAdminMonsterCatalog;
  $("admin-monster-theme").onchange=renderAdminMonsterCatalog;
  $("admin-monster-role").onchange=renderAdminMonsterCatalog;
  $("admin-monster-list").onchange=renderAdminMonsterDetails;
  $("admin-monster-room").onchange=()=>adminOperation(()=>loadAdminMap(adminNumber('admin-monster-room')));
  $("admin-monster-refresh").onclick=()=>adminOperation(async()=>{await loadAdminMap(adminMapState?.room??255);await loadAdminCombat();});
  $("admin-monster-grid").onclick=event=>{
    const tile=event.target.closest('button[data-x]');if(!tile||!adminMapState)return;
    adminMapSelection={room:adminMapState.room,x:Number(tile.dataset.x),y:Number(tile.dataset.y)};
    renderAdminMap(adminMapState);
  };
  for(const [button,operation] of [['admin-monster-spawn','spawn'],['admin-monster-join','spawn_join']])
    $(button).onclick=()=>adminOperation(async()=>{
      if(!adminMapSelection)throw new Error('Select a spawn tile.');
      if(!$('admin-monster-list').value)throw new Error('Select a monster.');
      await sendAdminMonsterAction(operation,{monster_id:adminNumber('admin-monster-list'),
        variant:adminNumber('admin-monster-variant'),quantity:adminNumber('admin-monster-quantity')});
    });
  $("admin-monster-remove").onclick=()=>adminOperation(async()=>{
    const entityId=$('admin-monster-existing').value;
    if(!entityId)throw new Error('Select a room monster.');
    await sendAdminMonsterAction('remove',{entity_id:entityId});
  });
  $("admin-monster-start").onclick=()=>adminOperation(async()=>{
    const selected=(adminMapState?.entities||[]).filter(e=>e.kind==='monster'&&e.alive).map(e=>e.entity_id);
    if(!selected.length)throw new Error('No living monsters in this room.');
    await sendAdminMonsterAction('start',{entity_ids:selected});
  });
  $("admin-monster-complete").onclick=()=>adminOperation(async()=>{
    await loadAdminCombat();await sendAdminCombatAction('complete');
    await loadAdminMap(adminMapState?.room??255);
  });
  $("admin-combat-refresh").onclick=()=>adminOperation(loadAdminCombat);
  $("admin-combat-monster").onchange=()=>adminOperation(loadAdminAi);
  $("admin-combat-force").onclick=()=>adminOperation(async()=>{
    const c=adminCombatState;if(!c?.active)throw new Error('No active encounter.');
    if(c.actor_monster||window.confirm('Advance this player-controlled turn? Their remaining actions will be forfeited.'))
      await sendAdminCombatAction('force_end',!c.actor_monster);
  });
  $("admin-combat-resync").onclick=()=>adminOperation(()=>sendAdminCombatAction('resync'));
  $("admin-combat-complete").onclick=()=>adminOperation(()=>sendAdminCombatAction('complete'));
  $("admin-map-refresh").onclick=()=>adminOperation(()=>loadAdminMap(adminMapState?.room??255));
  $("admin-map-room").onchange=()=>adminOperation(()=>loadAdminMap(adminNumber('admin-map-room')));
  $("admin-map-grid").onclick=event=>{
    const tile=event.target.closest('button[data-x]');if(!tile||!adminMapState)return;
    adminMapSelection={room:adminMapState.room,x:Number(tile.dataset.x),y:Number(tile.dataset.y)};
    renderAdminMap(adminMapState);
  };
  $("admin-map-teleport").onclick=()=>adminOperation(()=>sendAdminMapAction('player_move',{
    from_room:adminMapState.actor_room,from_x:adminMapState.actor_x,from_y:adminMapState.actor_y}));
  $("admin-map-move-monster").onclick=()=>adminOperation(async()=>{
    const e=adminMapState?.entities.find(row=>row.index===adminNumber('admin-map-entity'));
    if(!e||e.kind!=='monster')throw new Error('Select a monster.');
    await sendAdminMapAction('monster_move',{index:e.index,monster_id:e.monster_id,from_x:e.x,from_y:e.y});
  });
  $("admin-map-place-item").onclick=()=>adminOperation(()=>sendAdminMapAction('item_place',{
    item_id:adminNumber('admin-map-catalog'),quantity:adminNumber('admin-map-quantity')}));
  $("admin-map-remove-item").onclick=()=>adminOperation(async()=>{
    const e=adminMapState?.entities.find(row=>row.index===adminNumber('admin-map-entity'));
    if(!e||e.kind!=='item'||!e.admin_placed)throw new Error('Select a console-placed item.');
    await sendAdminMapAction('item_remove',{index:e.index,item_id:e.item_id,x:e.x,y:e.y});
  });
  $("admin-catalog").onchange=showCatalogDescription;
  $("admin-catalog-prev").onclick=()=>adminOperation(async()=>{if(catalogHistory.length)await loadAdminCatalog(catalogHistory.pop());});
  $("admin-catalog-next").onclick=()=>adminOperation(async()=>{if(catalogNext!==null){catalogHistory.push(catalogOffset);await loadAdminCatalog(catalogNext);}});
  $("admin-add-item").onclick=()=>adminOperation(async()=>sendAdminMutation("item_add",{value:adminNumber("admin-catalog"),quantity:adminNumber("admin-add-quantity")}));
  for(const button of $("developer-console").querySelectorAll("[data-admin-value]"))button.onclick=()=>adminOperation(async()=>sendAdminMutation(button.dataset.adminValue,{value:adminNumber("admin-"+button.dataset.adminValue)}));
  $("admin-inventory").onclick=event=>{const button=event.target.closest("button[data-op]");if(!button)return;const row=adminInventory.find(item=>item.slot===Number(button.dataset.slot));if(!row)return;
    adminOperation(async()=>sendAdminMutation(button.dataset.op,{...itemFields(row),quantity:button.dataset.op==="item_quantity"?adminNumber("admin-quantity-"+row.slot):1}));};
  $("admin-equipment").onclick=event=>{const button=event.target.closest("button[data-op]");if(!button)return;const row=adminEquipment.find(item=>item.slot===Number(button.dataset.slot));if(!row)return;
    adminOperation(async()=>sendAdminMutation("item_unequip",itemFields(row)));};
  $("admin-target").onchange=()=>adminOperation(async()=>{adminSelected=Number($("admin-target").value);adminMapState=null;adminMapSelection=null;adminCombatState=null;showAdminCharacter((await rpc("admin_character",{controller:adminSelected})).character);if(adminMapTab||adminMonstersTab)await loadAdminMap();if(adminCombatTab||adminMonstersTab)await loadAdminCombat();});
  for(const button of $("developer-console").querySelectorAll("[data-admin-field]"))button.onclick=()=>adminOperation(async()=>{
    if(adminSelected===null)throw new Error("Select a character first.");
    const field=button.dataset.adminField,value=Number($("admin-"+field).value);
    if(!Number.isSafeInteger(value)||value<0||value>4294967295)throw new Error("Enter a valid whole number.");
    showAdminCharacter((await rpc("admin_set",{controller:adminSelected,field,value})).character);
    $("admin-status").textContent="Character updated.";
  });
  function renderPresentation(state){
    const c=state.character;if(c){const a=c.abilities||[],e=c.equipment||{};$("character-panel").innerHTML=`<h2>Character</h2><strong>${esc(c.name)}</strong> &mdash; ${esc(c.class)} Lv ${esc(c.level)}<dl class="stats"><div class="progress-stat"><dt>XP</dt><dd>${count(c.total_xp)} / ${Number(c.level)>=20?"MAX LEVEL":count(c.next_level_xp)}</dd></div><div class="progress-stat"><dt>Gold</dt><dd>${count(c.gold)} GP</dd></div><div><dt>HP</dt><dd>${esc(c.hp)}/${esc(c.max_hp)}</dd></div><div><dt>MP</dt><dd>${esc(c.mp)}/${esc(c.max_mp)}</dd></div><div><dt>AC</dt><dd>${esc(c.ac)}</dd></div><div><dt>Speed</dt><dd>${esc(c.speed)}</dd></div>${c.in_combat?`<div><dt>Move remaining</dt><dd>${esc(c.movement_remaining)}</dd></div>`:""}</dl><p class="conditions">Conditions: ${esc(c.conditions||"None")}</p><p class="abilities">STR ${esc(a[0])} &middot; DEX ${esc(a[1])} &middot; CON ${esc(a[2])}<br>INT ${esc(a[3])} &middot; WIS ${esc(a[4])} &middot; CHA ${esc(a[5])}</p><p class="equipment">Melee: ${esc(e.melee||"None")}<br>Ranged: ${esc(e.ranged||"None")}<br>Armor: ${esc(e.armor||"None")}<br>Shield: ${esc(e.shield||"None")}</p><p class="empty">${esc(c.room||"")}</p>`;}
    const members=Array.isArray(state.party)?state.party:[];$("party-panel").innerHTML=`<h2>Party (${members.length}/4)</h2>`+(members.length?members.map(m=>`<article class="party-member"><header><strong>${esc(m.name)}</strong><small>${esc(m.connection)}</small></header><div>${esc(m.characterClass)} Lv ${esc(m.level)} &middot; HP ${esc(m.hp)}/${esc(m.max_hp)} &middot; MP ${esc(m.mp)}/${esc(m.max_mp)}</div><p class="conditions">${esc(m.conditions||"No conditions")}</p><small>${esc(m.room||"")}</small></article>`).join(""):'<p class="empty">No party members.</p>');
    if(Array.isArray(state.messages)){
      if(messageList.querySelector?.(".empty"))messageList.replaceChildren();
      if(state.message_gap){const gap=document.createElement("p");gap.className="message-gap";gap.textContent="Some older messages are no longer available.";messageList.appendChild(gap);}
      const stick=followMessages;
      for(const item of state.messages){const line=document.createElement("p");line.textContent=item.text;messageList.appendChild(line);}
      while(messageList.children.length>100)messageList.removeChild(messageList.firstChild);
      if(stick)messageList.scrollTop=messageList.scrollHeight;
      if(typeof state.message_cursor==="string")messageCursor=state.message_cursor;
    }
  }
  messageList.addEventListener("scroll",()=>{followMessages=messageList.scrollHeight-messageList.scrollTop-messageList.clientHeight<=12;});
  function fit() {return Math.max(1,Math.floor(Math.min($("viewport").clientWidth,innerHeight-$("viewport").getBoundingClientRect().top-20)/240));}
  function resize() {const s=$("scale").value==="fit"?fit():Number($("scale").value); canvas.style.width=`${240*s}px`; canvas.style.height=`${240*s}px`;}
  $("scale").value=String(Math.min(3,fit())); $("scale").onchange=resize; window.addEventListener("resize",resize); resize();
  function clearFrame() {
    // Start a new stream with a fresh backing store as well as black pixels.
    // This invalidates stale pixelated compositor tiles on reconnect.
    canvas.width=240;ctx.imageSmoothingEnabled=false;
    since="0";offset=0;chunks=[];total=0;image.data.fill(0);
    for(let i=3;i<image.data.length;i+=4)image.data[i]=255;
    ctx.putImageData(image,0,0);
  }
  function rpc(type,fields={}) {
    return new Promise((resolve,reject)=>{
      if(!ws || ws.readyState!==WebSocket.OPEN || pending) {reject(new Error("Connection not ready"));return;}
      const requestId=String(++id),target=ws,epoch=generation;
      const timeout=setTimeout(()=>{if(pending?.id===requestId&&target===ws&&epoch===generation){pending=null;reject(new Error("Server response timed out"));if(ws?.readyState===WebSocket.OPEN)ws.close(4000,"rpc_timeout");}},15000);
      pending={id:requestId,resolve,reject,timeout};
      lastSent=Date.now();rpcTimes.push(lastSent);while(rpcTimes.length&&lastSent-rpcTimes[0]>=1005)rpcTimes.shift();
      ws.send(JSON.stringify({v:1,id:requestId,type,...fields}));
    });
  }
  function emergencyRpc(){
    return new Promise((resolve,reject)=>{
      if(!ws||ws.readyState!==WebSocket.OPEN||emergencyPending){reject(new Error("Server connection unavailable"));return;}
      const requestId=String(++id),target=ws,epoch=generation;
      const timeout=setTimeout(()=>{if(emergencyPending?.id===requestId&&target===ws&&epoch===generation){emergencyPending=null;reject(new Error("Recovery timed out"));}},8000);
      emergencyPending={id:requestId,resolve,reject,timeout};
      ws.send(JSON.stringify({v:1,id:requestId,type:"emergency_exit"}));
    });
  }
  function applyFrame(frame) {
    textInput=frame.text_input===true;
    if(frame.encoding!=="rgb565-patch-rle1" || frame.base!==since || frame.offset!==offset || !Number.isInteger(frame.total) || frame.total<0 || frame.total>230400 || typeof frame.more!=="boolean") throw new Error("Invalid frame sequence");
    const bytes=Uint8Array.from(atob(frame.pixels),c=>c.charCodeAt(0));
    if(bytes.length>9216 || (offset && frame.total!==total) || offset+bytes.length>frame.total) throw new Error("Invalid frame size");
    total=frame.total; chunks.push(bytes); offset+=bytes.length;
    if(frame.more) {if(!bytes.length || offset>=total) throw new Error("Invalid frame continuation");return;}
    if(offset!==total) throw new Error("Incomplete frame");
    const data=new Uint8Array(total);let p=0;for(const chunk of chunks){data.set(chunk,p);p+=chunk.length;}
    // Validate all ranges before presenting an atomic C++-rendered frame.
    const runs=[];
    for(p=0;p<data.length;){
      if(p+4>data.length)throw new Error("Invalid pixel run");
      const start=data[p]|data[p+1]<<8, encoded=data[p+2]|data[p+3]<<8, count=encoded&32767, repeated=!!(encoded&32768);p+=4;
      const size=repeated?2:count*2;
      if(!count || start+count>57600 || p+size>data.length)throw new Error("Invalid pixel range");
      runs.push([start,count,p,repeated]);p+=size;
    }
    for(const [start,count,at,repeated] of runs)for(let i=0;i<count;i++){
      const index=at+(repeated?0:i*2),value=data[index]|data[index+1]<<8,r=value>>11,g=value>>5&63,b=value&31,j=(start+i)*4;
      image.data[j]=(r<<3)|(r>>2);image.data[j+1]=(g<<2)|(g>>4);image.data[j+2]=(b<<3)|(b>>2);
    }
    if(total){
      // Present an immutable complete pixel buffer, rather than reusing the
      // mutable accumulator while a browser compositor may still consume it.
      const completed=ctx.createImageData(240,240);completed.data.set(image.data);
      ctx.putImageData(completed,0,0);
    }
    since=frame.frame;offset=0;total=0;chunks=[];
  }
  function wake(delay=0) {clearTimeout(scheduled);const epoch=generation;scheduled=setTimeout(()=>{if(epoch===generation)pump();},delay);}
  async function pump() {
    if(!playing||leaving||pumping||pending||adminBusy)return;
    // One in-flight request, no frame queue, and <=18 requests in any rolling
    // second INCLUDING controls and handshake. Preserve the server's 20/s cap.
    const now=Date.now();while(rpcTimes.length&&now-rpcTimes[0]>=1005)rpcTimes.shift();
    const wait=Math.max(0,lastSent+60-now,rpcTimes.length>=18?rpcTimes[0]+1005-now:0);
    if(wait){wake(wait);return;}
    const epoch=generation;pumping=true;
    try {
      if(browserStateAvailable&&Date.now()-lastStatePoll>=1000){renderPresentation(await rpc("browser_state",{since:messageCursor}));lastStatePoll=Date.now();}
      else if(adminEnabled&&Date.now()-lastAdminPoll>=3000){try{await refreshAdmin();}catch(error){if(error.code==="Forbidden")hideAdmin();else $("admin-status").textContent=error.message;}}
      else if(interactiveFrames){const event=requests.shift();applyFrame(await rpc("interact",{since,offset,...(event||{})}));}
      else if(requests.length){const event=requests.shift();await rpc("input",event);}
      else applyFrame(await rpc("screen",{since,offset}));
    }catch(error){if(epoch!==generation||error.message==="Superseded by recovery")return;disconnectReason=error.message;status(disconnectReason);playing=false;releaseAll();ws?.close();return;}finally{if(epoch===generation)pumping=false;}
    if(!leaving)wake(interactiveFrames?Math.max(0,lastSent+(requests.length||offset?60:75)-Date.now()):75);
  }
  function enqueue(action,down) {
    if(!canPlay())return;
    if(requests.length>=8){releaseAll();return;}
    requests.push({action,down});
    if(interactiveFrames&&!pumping&&!pending)wake();
  }
  function press(action,source=action) {
    audio?.unlock();
    if(!canPlay() || heldSources.has(source))return;
    heldSources.set(source,action);
    if(held.has(action))return;
    held.add(action);enqueue(action,true);
    if(!held.has(action))return;
    if(action==="cw" || action==="ccw") {
      const timer=setTimeout(()=>{repeat.set(action,setInterval(()=>{if(requests.length<2)enqueue(action,true);},220));},450);
      repeat.set(action,timer);
    }
  }
  function release(action,source=action) {
    if(heldSources.get(source)!==action)return;
    heldSources.delete(source);
    if([...heldSources.values()].includes(action)||!held.delete(action))return;
    clearTimeout(repeat.get(action));clearInterval(repeat.get(action));repeat.delete(action);
    if(action!=="cw"&&action!=="ccw")enqueue(action,false);
  }
  function releaseAll(){for(const timer of repeat.values()){clearTimeout(timer);clearInterval(timer);}repeat.clear();heldSources.clear();held.clear();requests=[];if(playing)enqueue("release",false);}
  function actionFor(key){return {q:"ccw",Q:"ccw",ArrowLeft:"ccw",w:"encoder",W:"encoder"," ":"encoder",e:"cw",E:"cw",ArrowRight:"cw",a:"a",A:"a",Enter:"a",d:"b",D:"b",Escape:"b",Backspace:"b"}[key];}
  function keySource(event){return "key:"+(event.code||event.key.toLowerCase());}
  document.addEventListener("keydown",event=>{if(/^(INPUT|SELECT|TEXTAREA|BUTTON)$/.test(event.target.tagName)||event.ctrlKey||event.metaKey||event.altKey)return;if(textInput&&canPlay()&&event.key.length===1){
    // Character names support one literal space; Enter remains the explicit
    // encoder-confirm action while text entry is active.
    event.preventDefault();if(!event.repeat&&/^[A-Za-z0-9 ]$/.test(event.key))enqueue(`key:${event.key}`,true);return;
  }const a=textInput&&event.key==="Enter"?"encoder":actionFor(event.key);if(a&&canPlay()){event.preventDefault();if(!event.repeat)press(a,keySource(event));}});
  document.addEventListener("keyup",event=>{const source=keySource(event),a=heldSources.get(source);if(a){release(a,source);if(playing)event.preventDefault();}});
  window.addEventListener("blur",()=>{releaseAll();audio?.pause();});document.addEventListener("visibilitychange",()=>{if(document.hidden){releaseAll();audio?.pause();}});
  for(const button of $("controls").querySelectorAll("button")){
    button.addEventListener("pointerdown",event=>{event.preventDefault();button.setPointerCapture(event.pointerId);press(button.dataset.action,"pointer:"+event.pointerId);});
    button.addEventListener("pointerup",event=>release(button.dataset.action,"pointer:"+event.pointerId));button.addEventListener("pointercancel",releaseAll);
  }
  function mouseTap(action){press(action,"mouse:"+action);setTimeout(()=>release(action,"mouse:"+action),45);}
  $("viewport").addEventListener("wheel",event=>{if(!canPlay())return;event.preventDefault();if(event.deltaY)mouseTap(event.deltaY<0?"ccw":"cw");},{passive:false});
  $("viewport").addEventListener("contextmenu",event=>event.preventDefault());
  $("viewport").addEventListener("pointerdown",event=>{if(event.target!==canvas)return;if(event.button===0){event.preventDefault();mouseTap("a");}else if(event.button===2){event.preventDefault();mouseTap("b");}});
  const finalErrors=new Set(["NoCharacter","OwnershipRequired","AuthenticationFailed","IdentityRequired","ReplayRejected","ServerFull"]);
  function retry(){
    if(!wanted||connecting||playing||retryTimer)return;
    if(!lostAt)lostAt=Date.now();
    if(Date.now()-lostAt>=120000){wanted=false;disconnectReason="Reconnect grace ended. Connect again to load a saved character.";status(disconnectReason);return;}
    const delays=[500,1000,2000,4000,5000],base=delays[Math.min(retryAttempt++,4)];
    const delay=Math.round(base*(.9+Math.random()*.2));
    status("Connection lost â€” reconnecting...");clearTimeout(retryTimer);
    retryTimer=setTimeout(()=>{retryTimer=null;connect(true,true);},delay);
  }
  async function connect(resume,automatic=false){
    if(connecting||playing)return;connecting=true;disconnectReason="";$("resume").disabled=true;
    const attempt=++generation;let socket;
    if(!automatic){wanted=true;lostAt=0;retryAttempt=0;clearTimeout(retryTimer);}
    try{
      const name=$("name").value;
      if(!resume){secret=$("secret").value.trim();proof="";}
      $("secret").value="";
      if((!privateMode&&!/^[0-9a-f]{64}$/.test(secret))||(!resume&&!/^[!-~]{1,15}$/.test(name))){wanted=false;throw new Error("Enter the development secret and a name without spaces.");}
      socket=new WebSocket(`${location.protocol==="https:"?"wss":"ws"}://${location.host}/`);ws=socket;
      let rejectOpening=null;
      socket.onclose=event=>{
        if(rejectOpening){rejectOpening(new Error("Connection closed before opening"));rejectOpening=null;}
        if(ws!==socket||attempt!==generation)return;
        playing=false;pumping=false;hideAdmin();audio?.pause();releaseAll();clearTimeout(scheduled);
        if(connectedOnce&&disconnectedSince===null)disconnectedSince=Date.now();
        if(pending){clearTimeout(pending.timeout);pending.reject(new Error("Connection closed"));pending=null;}
        if(emergencyPending){clearTimeout(emergencyPending.timeout);emergencyPending.reject(new Error("Connection closed"));emergencyPending=null;}
        $("disconnect").disabled=true;if($("leave"))$("leave").disabled=true;$("resume").disabled=!proof;$("connect").querySelector("button").disabled=false;
        if(event?.code===4001){wanted=false;disconnectReason="Replaced by another signed-in connection.";}
        if(event?.code===4401){wanted=false;disconnectReason="Your login expired. Sign in again.";}
        if(event?.code===4409){wanted=false;disconnectReason="Server is full.";}
        if(wanted){connecting=false;retry();}else status(disconnectReason||"Disconnected. Reconnect within 120 seconds to restore this character.");
      };
      await new Promise((resolve,reject)=>{rejectOpening=reject;socket.onopen=()=>{rejectOpening=null;resolve();};socket.onerror=()=>{rejectOpening=null;reject(new Error("Connection failed"));};});
      socket.onmessage=event=>{if(ws!==socket||attempt!==generation)return;try{
        const reply=JSON.parse(event.data);if(!reply.id)return;
        if(supersededReplies.delete(reply.id))return;
        const urgent=emergencyPending&&reply.id===emergencyPending.id;
        if(!urgent&&(!pending||reply.id!==pending.id))throw new Error("Unexpected response");
        lastServerReply=Date.now();if(reply.audio)audio?.apply(reply.audio);const p=urgent?emergencyPending:pending;if(urgent)emergencyPending=null;else pending=null;clearTimeout(p.timeout);
        if(reply.ok)p.resolve(reply.data);else{const error=new Error(reply.error?.code||"Server rejected command");error.code=reply.error?.code;p.reject(error);}
      }catch(error){disconnectReason=error.message;socket.close();}};
      supersededReplies.clear();id=0;await rpc("authenticate",privateMode?{}:{secret});
      if(privateMode){
        try{await rpc("reconnect");}catch(error){if(error.code!=="NoCharacter"||resume)throw error;await rpc("join",{name});}
        proof="verified-identity";
      }else if(resume)await rpc("reconnect",{token:proof});else{const joined=await rpc("join",{name});proof=joined.reconnect_token;}
      const runtime=await rpc("play");interactiveFrames=runtime.interactive_frames===true;browserStateAvailable=runtime.browser_state===true;audio?.enable(runtime.audio===true);
      const adminAccess=await rpc("admin_access");adminEnabled=adminAccess.enabled===true;$("developer-console").hidden=!adminEnabled;lastAdminPoll=Date.now()-3000;
      $("runtime-note").textContent=(runtime.persistence==="account-character-slots"?"Three account-owned character saves are stored on the server. ":"This adventure lives in server memory. ")+"Temporary disconnects reserve your character for 120 seconds. Original audio starts with a game control.";
      // Fresh authoritative full frame/audio state; no client snapshot or held
      // controls are replayed. Keep the previous image visible until connected.
      clearFrame();requests=[];playing=true;connectedOnce=true;disconnectedSince=null;lastServerReply=Date.now();showDisconnectAlert(false);lastStatePoll=Date.now()-1000;$("disconnect").disabled=false;$("connect").querySelector("button").disabled=true;$("secret").required=false;
      if($("leave"))$("leave").disabled=false;
      retryAttempt=0;lostAt=0;status(automatic?"Reconnected.":"Connected. A / Enter: Button A; W / Space: encoder click; Q/E or Left/Right: rotate.");canvas.focus();pump();
    }catch(error){
      if(attempt!==generation)return;
      if(finalErrors.has(error.code)){wanted=false;clearTimeout(retryTimer);if(error.code==="NoCharacter"){proof="";$("resume").disabled=true;$("connect").querySelector("button").disabled=false;$("secret").required=!privateMode;}}
      disconnectReason=error.code==="ServerFull"?"Server is full.":error.code==="NoCharacter"?"The previous session ended. Connect to load a saved character.":error.message;
      status(disconnectReason);socket?.close();
    }finally{
      if(attempt===generation){connecting=false;if(wanted&&!playing&&!retryTimer)retry();}
    }
  }
  $("connect").onsubmit=event=>{event.preventDefault();audio?.unlock();connect(!!proof);};$("resume").onclick=()=>{audio?.unlock();connect(true);};
  $("emergency-exit").onclick=async()=>{
    if(!window.confirm("Abandon this dungeon and return to Town? Current dungeon progress will be lost. Your character, equipment, HP, MP, gold, and XP will be preserved."))return;
    if(!playing||!ws||ws.readyState!==WebSocket.OPEN){status("Recovery not confirmed. Use Reconnect above to reach the server.");return;}
    wanted=false;leaving=true;clearTimeout(scheduled);releaseAll();requests=[];
    try{
      const result=await emergencyRpc();
      if(result.recovered!==true||result.location!=="Town")throw new Error("Recovery was not confirmed");
      wanted=true;
      if(pending){const stale=pending;pending=null;clearTimeout(stale.timeout);supersededReplies.add(stale.id);stale.reject(new Error("Superseded by recovery"));}
      since="0";offset=0;chunks=[];total=0;lastStatePoll=0;
      status("Emergency exit succeeded. Returned to Town.");
    }catch(error){
      disconnectReason="Recovery not confirmed: "+error.message+". Reconnect above.";
      status(disconnectReason);
      if(!ws||ws.readyState!==WebSocket.OPEN||error.message==="Recovery timed out"){
        wanted=false;playing=false;showDisconnectAlert(true);ws?.close(4000,"recovery_unconfirmed");
      }else wanted=true;
    }finally{leaving=false;if(playing)wake();}
  };
  if($("leave"))$("leave").onclick=async()=>{
    if(!playing||!window.confirm("Leave this character permanently for this server session?"))return;
    wanted=false;clearTimeout(retryTimer);leaving=true;releaseAll();clearTimeout(scheduled);
    // Wait for the existing one-in-flight RPC to complete before Leave.
    while(pending)await new Promise(resolve=>setTimeout(resolve,20));
    try{await rpc("input",{action:"release",down:false});await rpc("leave");proof="";connectedOnce=false;disconnectedSince=null;showDisconnectAlert(false);$("secret").required=!privateMode;audio?.pause();playing=false;ws?.close(1000,"left character");$("leave").disabled=true;}
    catch(error){status(error.message);}
    finally{leaving=false;if(playing)pump();}
  };
  $("disconnect").onclick=()=>{wanted=false;clearTimeout(retryTimer);audio?.pause();releaseAll();playing=false;clearTimeout(scheduled);ws?.close(1000,"user disconnect");};
})();
