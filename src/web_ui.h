#pragma once

/* 内置 Web UI (手机浏览器访问 http://<ip>/ ) */
static const char PAGE_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html lang="zh"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0d1117">
<title>UNI-REMOTE</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;padding:14px 14px 44px;background:#0d1117;color:#c9d1d9;
 font:14px/1.55 -apple-system,BlinkMacSystemFont,"Segoe UI","PingFang SC",sans-serif}
h1{font-size:16px;margin:0 0 3px;letter-spacing:2px;font-weight:600}
.sub{color:#6e7681;font-size:12px;margin-bottom:14px}
.row{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:12px}
button{background:#21262d;color:#c9d1d9;border:1px solid #30363d;border-radius:9px;
 padding:10px 14px;font-size:14px;font-family:inherit;cursor:pointer}
button:active{transform:scale(.97);background:#30363d}
button.on{background:#1f6feb;border-color:#1f6feb;color:#fff}
button.wide{flex:1}
.freq button{flex:1;min-width:66px;padding:10px 4px;font-size:13px}
.card{background:#161b22;border:1px solid #2a3038;border-radius:11px;padding:11px 12px;margin-bottom:9px}
.tt{font-weight:600;font-size:13.5px;margin-bottom:2px;word-break:break-all;line-height:1.4}
.mono{color:#8b949e;font:11.5px/1.6 ui-monospace,SFMono-Regular,Consolas,monospace}
.acts{display:flex;gap:6px;margin-top:9px;flex-wrap:wrap}
.acts button{padding:7px 9px;font-size:12.5px;flex:1;min-width:56px}
.danger{color:#f85149}
#log{color:#484f58;font:11.5px/1.6 ui-monospace,Consolas,monospace;
 white-space:pre-wrap;word-break:break-all;min-height:18px;margin-top:8px}
.empty{color:#484f58;text-align:center;padding:26px 0;font-size:13px;line-height:1.9}
#file{display:none}
</style></head><body>

<h1>UNI-REMOTE</h1>
<div class="sub" id="st">连接中…</div>

<div class="row freq" id="freqRow"></div>
<div class="row">
  <button id="btnL" onclick="toggleListen()">监听</button>
  <button class="wide" onclick="document.getElementById('file').click()">导入 .sub</button>
  <button onclick="refresh()">刷新</button>
</div>
<input type="file" id="file" accept=".sub" multiple onchange="upload(this)">

<div id="list"></div>
<div id="log"></div>

<script>
const FR=[315.00,433.92,868.35,915.00];
let S={freq:433.92,listening:false,files:[]};
const $=id=>document.getElementById(id);
const log=t=>{$('log').textContent=t};

async function j(u){const r=await fetch(u,{cache:'no-store'});return await r.json()}
function esc(s){return String(s).replace(/[&<>"]/g,m=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[m]))}

function renderFreq(){
  const d=$('freqRow'); d.innerHTML='';
  FR.forEach(f=>{
    const b=document.createElement('button');
    b.textContent=f.toFixed(2)+'M';
    if(Math.abs(f-S.freq)<0.05) b.className='on';
    b.onclick=async()=>{await fetch('/api/freq?f='+f);refresh()};
    d.appendChild(b);
  });
}

function renderList(){
  const l=$('list'); l.innerHTML='';
  $('st').textContent='频点 '+S.freq.toFixed(2)+' MHz · 码库 '+S.files.length+' 条 · '+(S.listening?'正在监听':'已暂停');
  $('btnL').className=S.listening?'on':'';
  $('btnL').textContent=S.listening?'监听中':'已暂停';

  if(!S.files.length){
    l.innerHTML='<div class="empty">码库还是空的<br>保持「监听中」按一下遥控器<br>或导入 Flipper / Bruce 的 .sub 文件</div>';
    return;
  }
  S.files.forEach(f=>{
    const d=document.createElement('div'); d.className='card';
    const kb=(f.size/1024).toFixed(1);
    d.innerHTML='<div class="tt">'+esc(f.name)+'</div>'+
      '<div class="mono">'+f.freq.toFixed(2)+' MHz · '+(f.raw?'RAW':'编码')+' · '+kb+' KB</div>';
    const a=document.createElement('div'); a.className='acts';
    a.innerHTML=
      '<button onclick="act(\'play\',\''+f.name+'\')">发射</button>'+
      '<button onclick="act(\'brute\',\''+f.name+'\')">暴力</button>'+
      '<button onclick="dl(\''+f.name+'\')">导出</button>'+
      '<button class="danger" onclick="act(\'delete\',\''+f.name+'\')">删</button>';
    d.appendChild(a); l.appendChild(d);
  });
}

async function refresh(){
  try{S=await j('/api/state');renderFreq();renderList()}
  catch(e){$('st').textContent='设备离线'}
}

async function toggleListen(){await fetch('/api/listen?on='+(S.listening?0:1));refresh()}

async function act(k,fn){
  if(k==='delete'){ if(!confirm('删除 '+fn+' ?'))return;
    await fetch('/api/delete?f='+encodeURIComponent(fn)); refresh(); return; }
  log(k+' 执行中…');
  const r=await fetch('/api/'+k+'?f='+encodeURIComponent(fn));
  log(await r.text());
  setTimeout(refresh,500);
}

function dl(fn){ location.href='/api/dl?f='+encodeURIComponent(fn) }

async function upload(inp){
  const fs=[...inp.files]; if(!fs.length) return;
  let ok=0;
  for(const f of fs){
    log('上传 '+f.name+' …');
    const fd=new FormData(); fd.append('f',f,f.name);
    const r=await fetch('/upload',{method:'POST',body:fd});
    if((await r.text())==='ok') ok++;
  }
  log('完成 '+ok+'/'+fs.length);
  inp.value='';
  refresh();
}

refresh();setInterval(refresh,4000);
</script>
</body></html>
)HTML";
