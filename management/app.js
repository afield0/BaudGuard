const el=id=>document.getElementById(id), put=(id,value)=>el(id).textContent=value;
let current=null,waiting=0;
function showLogin(show){
  el("login").hidden=!show;
  el("logout").hidden=el("dash").hidden=show;
  if(show){serialPanel.leave();current=null;}
}
function post(path,payload={}){
  return fetch(path,{method:"POST",headers:{"Content-Type":"application/json","X-BaudGuard":"1"},body:JSON.stringify(payload)});
}
el("login").onsubmit=async e=>{
  e.preventDefault();
  try {
    const r=await post("/login",{password:el("password").value,code:el("code").value});
    if(r.ok){e.target.reset();put("error","");await load();}
    else put("error",r.status===429?"Wait a minute and retry.":"Check the password and use a fresh code.");
  } catch {put("error","Cannot reach the dashboard.");}
};
el("logout").onclick=async()=>{await post("/logout");location.reload();};
let selected="",generation=0,dirty=false,revision=0,busy=false;
const media=matchMedia("(prefers-color-scheme: dark)");
function theme(){
  const value=el("theme").value;
  document.documentElement.dataset.theme=value==="auto"?(media.matches?"dark":"light"):value;
  chart();
}
const color=name=>getComputedStyle(document.documentElement).getPropertyValue("--"+name);
el("theme").value=localStorage.getItem("theme")||"light";
el("theme").onchange=()=>{localStorage.setItem("theme",el("theme").value);theme();};
media.onchange=theme;
theme();

function tab(network,serial=false){
  if(!serial)serialPanel.leave();
  el("serialPanel").hidden=!serial;
  el("consoleTab").setAttribute("aria-pressed",serial);
  el("config").hidden=!network;
  el("overview").hidden=network||serial;
  el("networkTab").setAttribute("aria-pressed",network);
  el("overviewTab").setAttribute("aria-pressed",!network&&!serial);
  chart();
}
el("consoleTab").onclick=()=>{
  if(!el("serialPanel").hidden)return;
  tab(false,true);
  serialPanel.scan();
};
el("networkTab").onclick=()=>tab(true);
el("overviewTab").onclick=()=>tab(false);

const edit=el("edit");
const modes={dhcp:"DHCP",static:"Static IPv4"};
const ip=value=>value&&value!=="0.0.0.0"?value:"";
function settings(form){
  const f=form.elements,fixed=f.mode.value==="static";
  return {mode:f.mode.value,forward:f.forward.checked,discovery:f.discovery.checked,address:fixed?f.address.value.trim():"",
    prefix:fixed?Number(f.prefix.value):24,router:fixed?f.router.value.trim():""};
}
function mode(form,d){
  const f=form.elements, fixed=f.mode.value==="static";
  form.querySelector(".manual").hidden=!fixed;
  form.querySelector(".automatic").hidden=fixed;
  f.address.required=f.prefix.required=fixed;
  for(const name of ["address","prefix","router"])f[name].disabled=!fixed;
  const s=d?.last||{},info=form.querySelector(".gatewayInfo");
  info.hidden=!f.forward.checked;
  const address=fixed?ip(f.address.value.trim()):s.eth_mode==="dhcp"?ip(s.eth_ip):"";
  const state=!d?"Applies on enrollment":dirty?"Pending save":!d.online?"Waiting for device":
    s.forward_enabled!==true?"Waiting for confirmation":!s.link?"Waiting for Ethernet link":
    !address?"Waiting for an IP address":s.gateway==="online"?"Forwarding over LTE":
    s.gateway_reason==="subnet"?"Check for overlapping networks":"Waiting for forwarding";
  info.querySelector(".gatewayStatus").textContent=state;
  info.querySelector(".routeHint").textContent=address?
    "Set the client’s default gateway to "+address+"."+(fixed?"":" Reserve this IP on the DHCP server to keep it stable."):
    "Use BaudGuard’s Ethernet IP as the client’s default gateway once assigned.";
}
for(const form of [edit,el("create")]){
  form.querySelector(".fields").append(el("profile").content.cloneNode(true));
  mode(form);
}
el("create").oninput=()=>mode(el("create"));
function renderPort(d){
  const s=d.last||{};
  mode(edit,d);
  put("linkState",!d.online?"Offline":s.pico==null?"Controller unavailable":s.link?"Link up · "+s.speed+" Mbps":"Cable disconnected");
  const gateway=s.gateway==="online"?"Forwarding":s.forward_enabled?"Enabled, waiting":s.forward_enabled===false?"Disabled":"Unknown";
  put("state",(d.online?"Active":"Last reported")+" · "+(modes[s.eth_mode]||"No reading"));
  const parts=[ip(s.eth_ip)||(s.link&&s.eth_mode==="dhcp"?"Waiting for a DHCP lease":"No address")];
  if(ip(s.eth_ip)&&ip(s.eth_mask))parts.push("Mask "+s.eth_mask);
  if(ip(s.eth_ip)&&ip(s.eth_router))parts.push("Router "+s.eth_router);
  parts.push("LTE gateway "+gateway.toLowerCase());
  put("addresses",parts.join(" · "));
  put("lteAddress",[s.data?"Attached":s.registration||"No reading",ip(s.lte_ip),
    s.selection==="auto"?"Automatic carrier":s.selection].filter(Boolean).join(" · "));
  el("save").disabled=busy||!dirty;
  el("discard").hidden=!dirty;
  el("reconnect").disabled=busy||!d.online||dirty||s.gateway!=="off";
  put("outcome",dirty?"Unsaved changes":d.outcome?.message||"Saved · Waiting for device confirmation");
}
function discovery(d){
  const s=d.last||{};
  const filter=s.mac_filter==null?"MAC filter unknown":"Hardware MAC filter "+(s.mac_filter?"on":"off");
  put("filterState",d.online?filter:"Offline");
  put("filterReadback",d.online?filter:"Waiting for device status");
  const entries=(s.neighbors||[]).filter(n=>n.age+d.now-d.seen<n.ttl);
  const notice=!d.online?"Waiting for the device to reconnect.":s.discovery==null?"Discovery status unavailable.":
    !s.discovery?"Listening is off. Enable LLDP and CDP under Network.":!s.link?"Ethernet cable disconnected.":
    entries.length?"":"Listening for LLDP and CDP advertisements…";
  put("discoveryStatus",notice);
  el("neighbors").replaceChildren();
  el("neighbors").hidden=!!notice;
  if(notice)return;
  for(const n of entries){
    const section=document.createElement("section"),heading=document.createElement("strong"),list=document.createElement("dl");
    heading.textContent=n.protocol+" · "+(n.name||n.chassis);
    list.id="neighbor"+el("neighbors").childElementCount;
    section.append(heading,list);
    el("neighbors").append(section);
    rows(list.id,Object.fromEntries(Object.entries({
      "Port":n.port,"Description":n.description,"Management IP":n.address,
      "Native VLAN":n.vlan,"Platform":n.platform,"Chassis ID":n.chassis!==n.name?n.chassis:"",
      "Source MAC":n.mac,"Last seen":Math.max(0,n.age+d.now-d.seen)+"s ago","Switch or port changes":n.changes
    }).filter(([,v])=>v)));
  }
}
function display(d){
  if(!dirty){
    revision=d.revision;
    const f=edit.elements;
    for(const key of ["mode","address","prefix","router"])f[key].value=d.settings[key];
    f.forward.checked=d.settings.forward;
    f.discovery.checked=d.settings.discovery;
  }
  renderPort(d);
  discovery(d);
}
edit.oninput=()=>{
  if(!current)return;
  dirty=Object.entries(settings(edit)).some(([key,value])=>current.settings[key]!==value);
  renderPort(current);
};
el("discard").onclick=()=>{dirty=false;display(current);};
async function api(path,payload){
  const response=await post("/api/"+path,payload);
  if(response.status===401){location.reload();throw Error("Sign in again");}
  const data=await response.json();
  if(!response.ok)throw Error(typeof data.detail==="string"?data.detail:"Request failed");
  return data;
}
async function send(path,payload){
  const target=selected;
  if(busy||!current||current.device!==target)return;
  busy=true;
  el("edit").inert=true;
  display(current);
  put("feedback","Sending…");
  try{
    const result=await api(path+"?device="+target,payload);
    if(target!==selected)return;
    if(path==="settings")dirty=false;
    if(path==="refresh")waiting=Date.now();
    put("feedback",result.message||(path==="settings"?"Settings saved.":""));
  }catch(e){if(target===selected)put("feedback",e.message);}
  finally{busy=false;el("edit").inert=false;load();setTimeout(load,1600);}
}
el("refresh").onclick=()=>send("refresh",{});
edit.onsubmit=e=>{
  e.preventDefault();
  if(!el("save").disabled)send("settings",{revision,settings:settings(edit)});
};
el("reconnect").onclick=()=>send("action",{command:"reconnect"});

for(const button of document.querySelectorAll(".cancel"))button.onclick=()=>button.closest("dialog").close();
el("add").onclick=()=>{
  el("create").reset();mode(el("create"));put("createError","");
  el("pair").hidden=true;el("create").hidden=false;el("enrollment").showModal();
};
let keyDevice="";
el("enrollment").onclose=()=>{put("secret","");keyDevice="";};
function showKey(device,result){
  keyDevice=device;
  el("create").hidden=true;el("pair").hidden=false;
  put("pairTitle","Set up "+device);put("secret",result.key);
  put("command","Management host  "+location.hostname+"\nDevice ID        "+device);
  put("paired","Waiting for direct LTE sign-in…");
}
el("create").onsubmit=async e=>{
  e.preventDefault();
  const device=e.target.elements.device.value;
  try{
    const result=await api("enroll",{device,settings:settings(e.target)});
    if(el("enrollment").open)showKey(device,result);
    choose(device);
  }catch(err){put("createError",err.message);}
};
el("replaceKey").onclick=async()=>{
  const target=selected;
  if(!confirm("Generate a replacement key for "+target+"? This invalidates any unused key. The current connection stays active until the new key signs in."))return;
  try{
    const result=await api("key?device="+target,{});
    ++generation;showKey(target,result);
    el("enrollment").showModal();
  }catch(err){put("feedback",err.message);}
};
el("remove").onclick=()=>{
  put("confirmName",selected);el("drop").reset();put("deleteError","");el("deletion").showModal();
};
el("drop").onsubmit=async e=>{
  e.preventDefault();
  try{
    await api("remove?device="+el("confirmName").textContent,{confirm:e.target.elements.confirm.value});
    el("deletion").close();choose("");
  }catch(err){put("deleteError",err.message);}
};
function choose(id){
  selected=id;current=null;dirty=false;waiting=0;
  el("content").hidden=true;put("feedback","");put("name",id);put("seen","");put("notice","");
  el("refresh").disabled=true;tab(false);load();
}
el("picker").onchange=e=>choose(e.target.value);
function fleet(list){
  if(!list.some(item=>item.id===selected)){
    tab(false);
    selected=list[0]?.id||"";dirty=false;current=null;waiting=0;put("feedback","");
    el("content").hidden=true;
  }
  const buttons=[],options=[];
  for(const item of list){
    const b=document.createElement("button"),state=document.createElement("small");
    b.textContent=item.id;b.onclick=()=>choose(item.id);
    b.setAttribute("aria-current",item.id===selected);
    state.textContent=item.online?"Online":item.paired?"Offline":item.expires*1000>Date.now()?"Awaiting setup":"Key expired";
    b.append(state);buttons.push(b);options.push(new Option(item.id+" · "+state.textContent,item.id));
    if(item.paired&&!item.expires&&item.id===keyDevice&&el("enrollment").open){
      put("secret","");put("paired","Key activated. Walter connected directly.");
    }
  }
  el("devices").replaceChildren(...buttons);el("picker").replaceChildren(...options);el("picker").value=selected;
}
function rows(id,data){
  el(id).replaceChildren(...Object.entries(data).flatMap(([label,value])=>{
    const a=document.createElement("dt"),b=document.createElement("dd");
    a.textContent=label;b.textContent=value;return [a,b];
  }));
}
function duration(s){
  if(s===null)return "Unavailable";
  return Math.floor(s/3600)+"h "+Math.floor(s%3600/60)+"m "+s%60+"s";
}
function chart(){
  if(!current||el("overview").hidden)return;
  trafficPlot(true);
  trafficPlot(false);
  const {history,now}=current,c=el("chart"),w=c.clientWidth,h=c.clientHeight,d=devicePixelRatio;
  c.width=w*d;c.height=h*d;
  const g=c.getContext("2d");g.scale(d,d);g.font="12px system-ui";
  const span=current.minutes*60,values=history.map(p=>p[1]).filter(v=>v!=null);
  put("signalRange",el("window").selectedOptions[0].text+" · RSRP in dBm");
  const low=values.length?Math.min(...values):-120,high=values.length?Math.max(...values):-80;
  const step=Math.max(5,5*Math.ceil((high-low+6)/20));
  const top=Math.round((high+low)/4)*2+2*step;
  const x=t=>44+(w-64)*(1-(now-t)/span),y=v=>12+(h-44)*(top-v)/(4*step);
  g.fillStyle=color("muted");g.strokeStyle=color("line");
  for(let i=0;i<=4;i++){
    const v=top-i*step,m=i*current.minutes/4;
    g.fillText(v,0,y(v)+4);g.beginPath();g.moveTo(44,y(v));g.lineTo(w-20,y(v));g.stroke();
    g.fillText(m?m>=60?m/60+"h":m+"m":"Now",x(now-m*60)-12,h-5);
  }
  let prev=null;
  g.strokeStyle=g.fillStyle=color("accent");g.lineWidth=2;
  for(const [t,v] of history){
    if(v===null){prev=null;continue;}
    if(prev&&t-prev[0]<50){g.beginPath();g.moveTo(x(prev[0]),y(prev[1]));g.lineTo(x(t),y(v));g.stroke();}
    g.beginPath();g.arc(x(t),y(v),current.minutes>60?1.5:2.5,0,Math.PI*2);g.fill();prev=[t,v];
  }
  const latest=history.at(-1);
  put("empty",!values.length?"No signal readings in this period.":current.snapshots?
    "Last measured "+new Date(latest[0]*1000).toLocaleTimeString()+" · Range "+low+" to "+high+" dBm":"");
}
// Record activity only, never the contents of terminal input.
let lastInput=Date.now();
for(const name of ["pointerdown","keydown","input","wheel","touchstart","focus"]){
  window.addEventListener(name,e=>{if(e.isTrusted)lastInput=Date.now();},{passive:true});
}
async function load(){
  const request=++generation;
  try{
    const active=document.visibilityState==="visible"&&Date.now()-lastInput<60000;
    const inventory=await fetch("/api/devices",active?{headers:{"X-BG-Activity":"1"}}:{});
    if(request!==generation)return;
    if(inventory.status===401){document.querySelectorAll("dialog[open]").forEach(d=>d.close());showLogin(true);return;}
    if(!inventory.ok)throw Error();
    const list=await inventory.json();
    if(request!==generation)return;
    fleet(list);
    if(!selected){
      showLogin(false);put("name","No devices");put("seen","Add a device to begin.");put("notice","");el("refresh").disabled=true;return;
    }
    const r=await fetch("/api/status?device="+selected+"&minutes="+el("window").value);
    if(!r.ok)throw Error();
    const d=await r.json(),s=d.last;
    if(request!==generation)return;
    el("content").hidden=false;display(d);
    if(d.seen!==current?.seen||Date.now()-waiting>12000)waiting=0;
    current=d;showLogin(false);put("name",d.device);
    put("seen",(s?.lte_state==="direct"?"Direct LTE":"Device")+(d.online?" online":" offline")+(s?" · Last report "+(d.now-d.seen)+"s ago":""));
    el("seen").classList.toggle("up",d.online);
    el("refresh").disabled=!d.online||!!waiting;
    put("notice",!s?"Waiting for the first authenticated report.":!d.online?"Showing the last known readings.":waiting?"Waiting for a new reading…":"");
    if(!d.paired)put("notice","Awaiting direct LTE sign-in. Use Network to replace a lost or expired management key.");
    el("metrics").hidden=el("overview").querySelector(".details").hidden=!s;
    chart();if(!s)return;
    put("network",s.data?"Attached":s.registration);put("carrier",({"310410":"AT&T","310260":"T-Mobile","311480":"Verizon"}[s.operator]||s.operator)+" · "+s.registration);
    const age=s.signal_uptime==null?null:Math.max(0,s.uptime-s.signal_uptime+d.now-d.seen);
    put("power",s.signal==null?"—":s.signal+" dBm");
    put("quality",[age!==null?(age<60?age+"s":duration(age))+" ago":s.lte_state==="direct"?"Unavailable during PPP":"",
      s.quality==null?"":"RSRQ "+s.quality+" dB"].filter(Boolean).join(" · "));
    put("eth",s.pico===null?"Unknown":s.link?s.speed+" Mbps":"Link down");put("dhcp",[modes[s.eth_mode],s.eth_ip&&s.eth_ip!=="0.0.0.0"?s.eth_ip:s.eth_mode==="dhcp"?"No lease":""].filter(Boolean).join(" · "));
    put("ports",s.pico===null?"—":s.usb);put("errors",s.pico===null?"Pico unavailable":s.errors+" UART errors");
    rows("cell",{"Network ID":s.operator,"LTE band":s.band,"EARFCN":s.channel});
    rows("board",{"Walter uptime":duration(s.uptime),"Pico uptime":duration(s.pico),"Boot ID":s.boot,"Last report":new Date(d.seen*1000).toLocaleTimeString()});
  }catch{if(request!==generation)return;put("seen","Management service unreachable");el("seen").classList.remove("up");el("refresh").disabled=true;put("notice","Connection lost. Retrying…");}
}
window.addEventListener("resize",chart);load();setInterval(()=>{if(el("login").hidden)load();},5000);

function trafficPlot(lte){
  const {minutes,now,last:s,online,seen}=current;
  const points=lte?current.lte_traffic||[]:current.traffic;
  const active=online && (lte?s?.data:s?.gateway==="online") && now-seen<20;
  const latest=active && points.at(-1)?.[0]===seen ? points.at(-1) : [];
  for(const [i,id,total] of [[1,lte?"lteDown":"down",lte?"lte_rx":"rx"],[2,lte?"lteUp":"up",lte?"lte_tx":"tx"]]){
    put(id,latest[i]==null?"—":latest[i].toFixed(1)+" kb/s");
    put(total,s?.[total]==null?"":(s[total]/1e6).toFixed(2)+" MB");
  }
  const state=!online?"Device offline":lte?
    s?.lte_rx==null?"Waiting for LTE counters":!active?"Waiting for a new sample":
    "PPP session · Includes gateway, management and framing":
    !s?.gateway?"Waiting for gateway data":active?"Online · "+duration(s.elapsed):
    s.gateway==="online"?"Waiting for a new sample":"Gateway "+s.gateway+" · "+s.gateway_reason;
  put(lte?"lteSummary":"gateway",state+(lte||s?.drops==null?"":" · "+s.drops+" drops")+
      (points.some(p=>p[1]!=null)?"":" · No rates in this period"));
  const c=el(lte?"lteTraffic":"traffic"),w=c.clientWidth,h=c.clientHeight,d=devicePixelRatio;
  c.width=w*d;c.height=h*d;
  const g=c.getContext("2d");g.scale(d,d);g.font="12px system-ui";
  const peak=points.reduce((m,p)=>Math.max(m,p[1],p[2]),lte?0.8:8);
  const step=Math.pow(10,Math.floor(Math.log10(peak/4)));
  const max=4*step*Math.ceil(peak/(4*step));
  const x=t=>42+(w-60)*(1-(now-t)/(minutes*60)),y=v=>12+(h-44)*(1-v/max);
  g.fillStyle=color("muted");g.strokeStyle=color("line");
  for(let i=0;i<=4;i++){
    const v=max*i/4;
    g.fillText(v.toFixed(max<4?1:0),0,y(v)+4);
    g.beginPath();g.moveTo(42,y(v));g.lineTo(w-18,y(v));g.stroke();
    const m=minutes*i/4;
    g.fillText(m?m>=60?m/60+"h":m+"m":"Now",x(now-m*60)-12,h-5);
  }
  for(const [i,lineColor] of [[1,color("accent")],[2,color("second")]]){
    g.lineWidth=2;g.strokeStyle=g.fillStyle=lineColor;
    let prev=null;
    for(const p of points){
      if(p[i]===null){prev=null;continue;}
      if(prev){g.beginPath();g.moveTo(x(prev[0]),y(prev[i]));g.lineTo(x(p[0]),y(p[i]));g.stroke();}
      else {g.beginPath();g.arc(x(p[0]),y(p[i]),2,0,2*Math.PI);g.fill();}
      prev=p;
    }
  }
}
el("window").onchange=load;
