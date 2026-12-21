#pragma once

// Local to the machine's private hotspot. No external HTTP requests or saved values.
inline constexpr char WIFI_SETUP_PAGE[] = R"page(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>GaggiMate Wi-Fi</title>
<style>
*{box-sizing:border-box}body{margin:0;padding:6vh 16px;background:#f4f3ee;color:#1b3028;font:16px/1.45 system-ui}
main{max-width:430px;margin:auto;padding:24px;background:white;border-radius:24px;box-shadow:0 5px 24px #12251c0d}
strong{color:#126250}h1{font-size:26px;letter-spacing:-.8px;margin:18px 0 6px}p{margin:4px 0 18px;color:#435e52}
label{font-size:14px;font-weight:600}input,button,select{display:block;width:100%;padding:12px;margin:5px 0 16px;
border:1px solid #bdcbc2;border-radius:12px;background:white;color:inherit;font:16px system-ui}
button{cursor:pointer;background:#126250;color:#fff;border:none;font-weight:600}
button:disabled{opacity:.45}#scan{float:right;width:auto;padding:0;background:none;color:#126250;margin:0;font-size:14px}
#status{background:#e9f5ee;border-radius:12px;padding:14px;font-size:14px;margin:0}
[hidden]{display:none}
</style></head>
<body><main>
<strong>GaggiMate</strong><h1>Reconnect Wi-Fi</h1>
<p>Keep your phone on the GaggiMate hotspot while the machine checks your home network.</p>
<form id="setup" autocomplete="off">
<button id="scan" type="button">Scan</button>
<label for="networks">Home Wi-Fi</label>
<select id="networks"><option value="">Enter name manually</option></select>
<label id="manual">Network name<input id="ssid" required maxlength="32" autocapitalize="none" spellcheck="false"></label>
<label>Password<input id="password" required type="password" minlength="8" maxlength="63" autocomplete="new-password"></label>
<button id="join">Test and connect</button>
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
