#pragma once

// Local to the machine's private hotspot. No external HTTP requests or saved values.
inline constexpr char WIFI_SETUP_PAGE[] = R"page(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>GaggiMate Wi-Fi</title>
<style>
:root{color-scheme:dark;--ink:#000000;--slate:#1c1d21;--blue:#46a4ff;--gold:#ffac32;--pale:#c1c5ce}
*{box-sizing:border-box}
body{margin:0;background:var(--ink);color:#f1f3f9;font:16px/1.45 system-ui;padding:clamp(18px,5vh,56px) 20px}
main{max-width:406px;margin:auto}
strong,button,.row{display:flex;align-items:center;gap:9px}
strong{font-size:15px;color:var(--blue);letter-spacing:-.25px}svg{width:20px;height:20px;fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
h1{font-size:28px;line-height:1.2;letter-spacing:-.9px;margin:18px 0 8px}
p{margin:0 0 15px;color:var(--pale);font-size:15px}
label{display:block;font-size:14px;font-weight:600}.row{justify-content:space-between}
input,select,button{font:16px system-ui;color:inherit}
input,select{display:block;width:100%;height:50px;padding:0 14px;margin:7px 0 16px;border:1px solid #393b44;border-radius:13px;background:var(--slate)}
.pick{position:relative}
.pick select{appearance:none;-webkit-appearance:none;padding-right:42px;text-overflow:ellipsis}
.pick:after{content:"";position:absolute;right:20px;top:19px;width:8px;height:8px;border:solid var(--pale);
border-width:0 2px 2px 0;transform:rotate(45deg);pointer-events:none}
button{justify-content:center;cursor:pointer;touch-action:manipulation;font-weight:640;border:0;border-radius:40px}
button:active:not(:disabled){filter:brightness(.8)}
button:disabled,input:disabled,select:disabled{opacity:.6}
button:focus-visible,input:focus,select:focus{outline:2px solid var(--gold);outline-offset:2px}
#scan{height:44px;padding:0 17px;font-size:14px;background:var(--slate);color:var(--blue)}
#scan svg{width:17px;height:17px}
#join{width:100%;height:52px;margin:23px 0 14px;background:#061831;border:2px solid var(--blue);color:#fff}
#status{font-size:14px;line-height:1.5;margin:0;text-align:center}
main:has(form[hidden])>p:first-of-type{display:none}
form[hidden]+#status{padding:18px;border-radius:15px;background:var(--slate);color:var(--blue)}
[hidden]{display:none}
@media(max-height:700px){body{padding:14px 18px}h1{margin-top:12px}input,select{margin-bottom:12px}#join{margin-top:17px}}
</style></head>
<body><main>
<strong><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 8a15 15 0 0 1 20 0M5.5 12a10 10 0 0 1 13 0m-10 4a5.7 5.7 0 0 1 7 0M12 20h.1"/></svg>GaggiMate</strong>
<h1>Reconnect Wi-Fi</h1>
<p>Stay on the GaggiMate hotspot while the machine checks your home network.</p>
<form id="setup" autocomplete="off">
<div class="row"><label for="networks">Home Wi-Fi</label>
<button id="scan" type="button"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M20 4v6h-6M4 20v-6h6M4 9a8.5 8.5 0 0 1 16 0m0 6a8.5 8.5 0 0 1-16 0"/></svg>Scan</button></div>
<div class="pick"><select id="networks"><option value="">Enter name manually</option></select></div>
<label id="manual">Network name<input id="ssid" required maxlength="32" autocapitalize="none" spellcheck="false"></label>
<label>Password<input id="password" required type="password" minlength="8" maxlength="63" autocomplete="new-password"></label>
<button id="join">Test and connect<svg viewBox="0 0 24 24" aria-hidden="true"><path d="m9 6 6 6-6 6"/></svg></button>
</form>
<p id="status" role="status">Select a 2.4 GHz network with a password.</p>
</main>
<script>
const el=id=>document.getElementById(id), net=el('networks'), ssid=el('ssid'), pass=el('password'),
info=el('status'), scan=el('scan'), join=el('join');
let checking=false, timer;
net.onchange=()=>{ssid.value=net.value;el('manual').hidden=!!net.value};
function busy(value){join.disabled=scan.disabled=net.disabled=ssid.disabled=pass.disabled=value}
function search(){
 busy(true);info.textContent='Looking for networks…';
 let socket, done=false;
 function finish(networks){
  if(done)return;
  done=true;clearTimeout(timer);if(socket)socket.close();
  busy(false);
  net.length=1;
  for(const wifi of networks)if(wifi.secure)net.add(new Option(wifi.ssid,wifi.ssid));
  net.value=ssid.value;
  if(!net.value){net.selectedIndex=0;el('manual').hidden=false}
  info.textContent=net.length>1?'Choose your network or enter its name.':'Enter the exact network name or scan again.';
 }
 timer=setTimeout(()=>finish([]),10000);
 try{
  socket=new WebSocket('ws://'+location.host+'/ws');
  socket.onopen=()=>socket.send(JSON.stringify({tp:'req:wifi:scan',rid:'setup'}));
  socket.onmessage=e=>{
   const data=JSON.parse(e.data);
   if(data.tp==='evt:wifi:scan')finish(data.networks||[]);
   if(data.tp==='res:wifi:scan'&&!data.success)finish([]);
  };
  socket.onclose=()=>finish([]);
 }catch(e){finish([])}
}
async function check(){
 if(!checking)return;
 try{
  const response=await fetch('/api/wifi/trial',{cache:'no-store'});
  if(!response.ok)throw Error();
  const phase=await response.text();
  if(phase==='saved'){
   el('setup').hidden=true;checking=false;
   info.textContent='Connected. Switch your phone back to home Wi-Fi and open the address on the display.';return;
  }
  if(phase==='failed'||phase==='ready'){
   checking=false;busy(false);
   info.textContent='Could not connect. Check the network name and password, then try again. Previous settings are unchanged.';return;
  }
 }catch(e){
  info.textContent='Check the display. If it shows connected, return to home Wi-Fi. Otherwise rejoin GaggiMate and reopen 4.4.4.1.';
 }
 timer=setTimeout(check,950);
}
el('setup').onsubmit=async e=>{
 e.preventDefault();
 if(checking)return;
 const body=new URLSearchParams({ssid:ssid.value,password:pass.value});
 pass.value='';busy(true);checking=true;
 info.textContent='Checking Wi-Fi… This can take up to 25 seconds.';
 try{
  const r=await fetch('/api/wifi/trial',{method:'POST',headers:{'X-Local-Setup':'1'},body});
  if(!r.ok){
   checking=false;busy(false);
   info.textContent=r.status===400?'Check the network name and password length.':'Wait for the machine to be idle, then retry.';return;
  }
 }catch(e){}
 timer=setTimeout(check,1000);
};
scan.onclick=search;
search();
</script></body></html>)page";
