// The selected device and WebSocket are bound once per connection. Nothing
// typed into this terminal is kept in storage or replayed on reconnect.
const serialPanel=(()=>{
  const $=id=>document.getElementById(id);
  const port=$("adapter"),rate=$("serialRate"),button=$("connectPort"),screen=$("screen");
  const rename=$("renameAdapter"),dialog=$("adapterDialog"),field=$("adapterName");
  const status=message=>$("serialStatus").textContent=message;
  let socket=null,term=null,version=0,ready=false,sending=[],pending=[],rx=0,tx=0;
  const counts=()=>$("serialBytes").textContent="RX "+rx+" B · TX "+tx+" B";
  function controls(){
    button.textContent=socket?"Disconnect":"Connect";
    button.disabled=!socket&&!port.value;
    port.disabled=!!socket||!port.value;
    const adapter=port.selectedOptions[0];
    rename.disabled=!adapter?.dataset.identity;
    rename.title=adapter?.dataset.reason||"Rename this adapter";
    rate.disabled=port.disabled||port.selectedOptions[0]?.dataset.shared==="yes";
    $("scanPorts").disabled=!!socket;
    for(const b of document.querySelectorAll("#serialPanel [data-key],#composer button,#draft"))b.disabled=!ready;
    $("clearScreen").disabled=$("saveText").disabled=$("copySelection").disabled=!term;
  }
  function resize(){
    if(!term||!screen.clientWidth)return;
    const cell=screen.querySelector(".xterm-screen");
    if(!cell?.offsetWidth||!cell.offsetHeight)return;
    const cols=Math.max(20,Math.floor((screen.clientWidth-34)*term.cols/cell.offsetWidth));
    const rows=Math.max(5,Math.floor((screen.clientHeight-26)*term.rows/cell.offsetHeight));
    if(cols!==term.cols||rows!==term.rows)term.resize(cols,rows);
  }
  new ResizeObserver(resize).observe(screen);
  function clear(){
    term?.dispose();term=null;
    screen.replaceChildren();
    if(!socket){
      const note=document.createElement("p");note.textContent="Connect to an adapter to begin.";screen.append(note);
      return;
    }
    term=new Terminal({cols:80,rows:24,scrollback:2000,cursorBlink:true,fontSize:14,
      fontFamily:"monospace",theme:{background:"#10161c",foreground:"#e0e7ef",cursor:"#8dd8bd"},
      disableStdin:!ready,allowProposedApi:false});
    term.open(screen);
    term.attachCustomKeyEventHandler(e=>{
      if(e.type!=="keydown"||e.isComposing||!ready)return true;
      if(e.ctrlKey&&e.shiftKey&&!e.altKey&&!e.metaKey){
        if(e.code==="KeyC"){e.preventDefault();copySelection();return false;}
        if(e.code==="Digit6"){e.preventDefault();sendKey("1e");return false;}
      }
      if(e.key==="Backspace"&&!e.ctrlKey&&!e.altKey&&!e.metaKey&&!e.shiftKey){
        e.preventDefault();sendKey("backspace");return false;
      }
      return true;
    });
    term.onData(s=>queue(s==="\r"?ending():s));
    resize();
    if(ready)term.focus();
  }
  function stop(reason){
    const ws=socket;socket=null;
    if(ws)ws.close();
    if(sending.length)reason+=" · Last write unconfirmed";
    ready=false;pending=[];sending=[];draft.value="";hint("");
    if(term)term.options.disableStdin=true;
    controls();status(reason);
  }
  function leave(){
    dialog.close();
    version++;
    stop("Disconnected");
    clear();
    port.replaceChildren();rate.replaceChildren();
    $("serialBytes").textContent="";
  }
  function chooseRate(){
    const actual=Number(port.selectedOptions[0]?.dataset.baud)||115200;
    const rates=[1200,2400,4800,9600,19200,38400,57600,115200,230400];
    if(actual>=1200&&actual<=230400&&!rates.includes(actual))rates.push(actual);
    rate.replaceChildren(...rates.map(n=>new Option(n,n,false,n===actual)));
    controls();
  }
  async function scan(){
    dialog.close();
    const id=++version;
    port.replaceChildren();rate.replaceChildren();controls();
    $("scanPorts").disabled=true;
    status("Checking adapters…");
    try{
      const result=await api("action?device="+selected,{command:"ports"});
      if(id!==version)return;
      for(const [handle,adapter] of Object.entries(result.adapters)){
        const {vid,pid,location,identity,reason,name,baud}=adapter;
        const vendor={"0403":"FTDI","10c4":"Silicon Labs","1a86":"WCH"}[vid]||"USB";
        const where=location==="0"?"Direct":"Hub port "+location;
        const shared=result.active?.[handle];
        const details=vendor+" "+vid+":"+pid+" · "+where+" · "+handle+(shared?" · In use":"");
        const option=new Option("",handle);
        Object.assign(option.dataset,{identity,reason,details,baud:shared||baud,shared:shared?"yes":"no"});
        label(option,name);
        port.add(option);
      }
      chooseRate();
      status(port.value?"Ready to connect":"No USB serial adapters detected");
    }catch(e){if(id===version)status(e.message);}
    finally{if(id===version)controls();}
  }
  function flush(){
    // Allow typing ahead over LTE. Keep the same 256-byte upper bound on
    // unconfirmed data for pastes, and never replay a write after a loss.
    if(!ready||sending.length>=4||!pending.length||socket.readyState!==1)return;
    const room=256-sending.reduce((total,n)=>total+n,0);
    if(!room)return;
    const chunk=pending.splice(0,room);
    sending.push(chunk.length);
    socket.send(chunk.map(n=>n.toString(16).padStart(2,"0")).join(""));
  }
  function queue(text){
    if(!ready)return;
    const bytes=typeof text==="string"?new TextEncoder().encode(text):text;
    if(pending.length+bytes.length>8192){hint("Input buffer full. Last input was not queued.");return false;}
    hint("");
    pending.push(...bytes);
    flush();
    return true;
  }
  function connect(){
    if(socket){stop("Disconnected");return;}
    const ws=new WebSocket((location.protocol==="https:"?"wss://":"ws://")+location.host+"/api/console/"+selected);
    socket=ws;rx=tx=0;counts();controls();clear();status("Connecting…");
    ws.onopen=()=>{if(ws===socket)ws.send(JSON.stringify({handle:port.value,baud:Number(rate.value)}));};
    ws.onclose=e=>{if(ws===socket)stop(e.reason||"Connection lost. Refresh ports and reconnect.");};
    ws.onmessage=e=>{
      if(ws!==socket)return;
      const {event,data}=JSON.parse(e.data);
      if(event==="open"){
        port.selectedOptions[0].dataset.baud=data;
        chooseRate();
        ready=true;term.options.disableStdin=false;term.focus();controls();status("Connected · "+rate.value+" baud · 8N1");
      }else if(event==="rx"){
        const bytes=unhex(data);
        term.write(bytes);rx+=bytes.length;counts();
      }else if(event==="sent"){
        if(sending.length){tx+=sending.shift();counts();flush();}
      }
    };
  }
  function label(option,name){
    option.dataset.name=name;
    option.text=(name?name+" · ":"")+option.dataset.details;
  }
  rename.onclick=()=>{
    const option=port.selectedOptions[0];
    $("adapterInfo").textContent=option.dataset.details;
    $("adapterError").textContent="";
    field.value=option.dataset.name;
    dialog.showModal();
    field.select();
  };
  $("adapterForm").onsubmit=async event=>{
    event.preventDefault();
    const option=port.selectedOptions[0],save=$("saveAdapter");
    if(save.disabled)return;
    save.disabled=true;
    try{
      const result=await api("adapter?device="+selected,{
        handle:option.value,identity:option.dataset.identity,name:field.value
      });
      if(option===port.selectedOptions[0]){
        label(option,result.name);
        dialog.close();
      }
    }catch(e){
      if(option===port.selectedOptions[0])$("adapterError").textContent=e.message;
    }finally{save.disabled=false;}
  };
  port.onchange=chooseRate;
  button.onclick=connect;
  $("scanPorts").onclick=scan;
  const draft=$("draft"),mode=$("sendMode");
  const hint=text=>$("toolMessage").textContent=text;
  const ending=()=>({cr:"\r",lf:"\n",crlf:"\r\n"})[$("lineEnd").value];
  const unhex=hex=>Uint8Array.from(hex.match(/../g),pair=>parseInt(pair,16));
  function sendKey(key){
    if(key==="enter")queue(ending());
    else queue(unhex(key==="backspace"?$("backspace").value:key));
    term?.focus();
  }
  function describeMode(){
    const hex=mode.value==="hex";
    draft.placeholder=hex?"41 42 43 0D 0A":"Type or paste here";
    $("sendHint").textContent=hex?"Send exact byte pairs, with or without spaces. No line ending added.":
      (mode.value==="line"?"Send with the selected Enter ending.":"Send UTF-8 text without a line ending.")+
      " This field is visible. Use the terminal for passwords.";
  }
  function terminalText(){
    const buffer=term.buffer.active;
    let text="";
    for(let i=0;i<buffer.length;i++){
      const line=buffer.getLine(i);
      if(i&&!line.isWrapped)text+="\n";
      text+=line.translateToString(!buffer.getLine(i+1)?.isWrapped);
    }
    return text.replace(/\n+$/,"");
  }
  async function copySelection(){
    const text=term?.getSelection();
    if(!text){hint("Select terminal text to copy.");return;}
    try{
      await navigator.clipboard.writeText(text);
      hint("Selection copied.");
    }catch{hint("Clipboard unavailable. Use the browser’s Copy command.");}
  }
  $("saveText").onclick=()=>{
    if(!term)return;
    const text=terminalText();
    if(!text){hint("The terminal is empty.");return;}
    const link=document.createElement("a");
    link.download=selected+"-"+port.value+"-"+new Date().toISOString().replace(/[:.]/g,"-")+".txt";
    link.href=URL.createObjectURL(new Blob([text+"\n"],{type:"text/plain;charset=utf-8"}));
    link.click();
    setTimeout(()=>URL.revokeObjectURL(link.href),1000);
    hint("Saved terminal text and scrollback to this browser’s downloads.");
  };
  $("copySelection").onclick=copySelection;
  $("clearScreen").onclick=()=>{
    if(!term)return;
    term.clearSelection();
    term.clear();
    term.write("\x1b[2J\x1b[H\x1b[3J");
    hint("");term.focus();
  };
  for(const key of document.querySelectorAll("#serialPanel [data-key]")){
    key.onclick=()=>sendKey(key.dataset.key);
  }
  for(const id of ["moreKeys","compose"]){
    const toggle=$(id),drawer=$(toggle.getAttribute("aria-controls"));
    toggle.onclick=()=>{
      drawer.hidden=!drawer.hidden;
      toggle.setAttribute("aria-expanded",String(!drawer.hidden));
      hint("");
      if(id==="compose"){
        if(drawer.hidden)draft.value="";
        else draft.focus();
      }
    };
  }
  mode.onchange=()=>{describeMode();hint("");draft.focus();};
  $("composer").onsubmit=e=>{
    e.preventDefault();
    if(!ready)return;
    let data=draft.value;
    if(mode.value==="hex"){
      if(!/^\s*(?:[0-9a-f]{2}\s*)+$/i.test(data)){
        hint("Use complete hex byte pairs, for example 41 0D 0A.");return;
      }
      data=unhex(data.replace(/\s/g,""));
    }else if(mode.value==="line")data+=ending();
    else if(!data){hint("Enter text to send.");return;}
    if(queue(data)){draft.value="";draft.focus();}
  };
  describeMode();
  controls();
  window.addEventListener("pagehide",leave);
  return {leave,scan};
})();
