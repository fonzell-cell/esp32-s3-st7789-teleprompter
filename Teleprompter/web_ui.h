#pragma once
#include <Arduino.h>

static const char WEB_UI[] PROGMEM = R"HTML(
<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name="theme-color" content="#0b1118">
<title>提词器</title>
<style>
:root{color-scheme:dark;--bg:#0b1118;--card:#151e28;--line:#2d3b4b;--text:#edf3fa;--muted:#9aa9b9;--accent:#78dce8}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:16px/1.5 system-ui,"PingFang SC","Microsoft YaHei",sans-serif}
header{padding:16px 18px;border-bottom:1px solid var(--line);position:sticky;top:0;background:#0b1118ee;backdrop-filter:blur(10px)}
h1{font-size:20px;margin:0}.sub{color:var(--muted);font-size:13px;margin-top:3px}
main{max-width:680px;margin:auto;padding:14px}.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:16px;margin:0 0 12px}
h2{font-size:14px;color:var(--muted);margin:0 0 12px}
.row{display:flex;gap:10px;margin:8px 0}.row>*{flex:1}
button,select,input,textarea{font:inherit}button{min-height:48px;border:1px solid var(--line);border-radius:12px;color:var(--text);background:#202d3b;font-weight:650}
button.primary{background:var(--accent);color:#071317;border-color:var(--accent)}button:active{transform:scale(.98)}
.modes button.active{border-color:var(--accent);color:var(--accent)}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px}.field{display:block;margin:14px 0 5px;color:var(--muted);font-size:13px}
input[type=range]{width:100%;accent-color:var(--accent)}input[type=file]{max-width:100%;font-size:13px}
textarea{width:100%;min-height:150px;padding:11px;border-radius:10px;border:1px solid var(--line);background:#0b1118;color:var(--text)}
.status{font-size:13px;color:var(--muted)}.status strong{color:var(--accent)}.hint{font-size:12px;color:var(--muted);margin-top:9px}
#toast{min-height:20px;color:var(--accent);font-size:13px;margin-top:8px}
</style>
</head>
<body>
<header><h1>提词器控制</h1><div class="sub">设备热点 PROMPTER · 320×240 横屏</div></header>
<main>
  <section class="card">
    <h2>翻页控制</h2>
    <div class="status">连接 <strong id="conn">检查中</strong>　页码 <strong id="page">0 / 0</strong>　模式 <strong id="modeText">自动</strong></div>
    <div class="row"><button id="prev">上一页</button><button id="next">下一页</button></div>
    <div class="row"><button class="primary" id="start">开始自动翻页</button><button id="home">回到第一页</button></div>
    <div class="row modes"><button id="autoMode" class="active">自动</button><button id="manualMode">手动</button></div>
  </section>
  <section class="card">
    <h2>显示设置</h2>
    <label class="field">每页停留：<b id="secondsLabel">10 秒</b></label>
    <input id="seconds" type="range" min="1" max="100" value="10">
    <label class="field">字号：<b id="fontLabel">24 px</b></label>
    <select id="font"><option>16</option><option>20</option><option selected>24</option><option>28</option><option>32</option></select>
  </section>
  <section class="card">
    <h2>导入文稿</h2>
    <input id="file" type="file" accept=".txt,.md,.text">
    <div class="hint">网页端可导入 TXT。DOCX 和 PDF 请使用配套手机 App，转换为文字后发送。</div>
    <label class="field">或粘贴文字</label>
    <textarea id="text" placeholder="在这里粘贴提词内容……"></textarea>
    <div class="row"><button class="primary" id="sendText">发送到屏幕</button></div>
    <div id="toast"></div>
  </section>
</main>
<script>
const $=id=>document.getElementById(id);
async function cmd(name,value){const u='/api/cmd?cmd='+encodeURIComponent(name)+(value===undefined?'':'&value='+encodeURIComponent(value));const r=await fetch(u);if(!r.ok)throw Error('设备返回 '+r.status);return r.json();}
function toast(s){$('toast').textContent=s;setTimeout(()=>{$('toast').textContent='';},2500);}
async function poll(){try{const r=await fetch('/api/status',{cache:'no-store'});const s=await r.json();$('conn').textContent='已连接';$('page').textContent=s.page+' / '+s.pages;$('modeText').textContent=s.mode==='auto'?'自动':'手动';$('start').textContent=s.running?'暂停自动翻页':'开始自动翻页';$('autoMode').classList.toggle('active',s.mode==='auto');$('manualMode').classList.toggle('active',s.mode==='manual');$('seconds').value=s.seconds;$('secondsLabel').textContent=s.seconds+' 秒';$('font').value=String(s.font);$('fontLabel').textContent=s.font+' px';}catch(e){$('conn').textContent='未连接';}}
$('prev').onclick=()=>cmd('prev').then(poll);$('next').onclick=()=>cmd('next').then(poll);$('home').onclick=()=>cmd('home').then(poll);
$('start').onclick=async()=>{const isRunning=$('start').textContent.includes('暂停');await cmd(isRunning?'pause':'start');poll();};
$('autoMode').onclick=()=>cmd('mode','auto').then(poll);$('manualMode').onclick=()=>cmd('mode','manual').then(poll);
$('seconds').onchange=e=>cmd('seconds',e.target.value).then(poll);
$('font').onchange=e=>{ $('fontLabel').textContent=e.target.value+' px';cmd('font',e.target.value).then(poll); };
async function sendText(text){if(!text.trim())throw Error('文稿内容为空');const r=await fetch('/api/text',{method:'POST',headers:{'Content-Type':'text/plain; charset=utf-8'},body:text});if(!r.ok)throw Error('发送失败 '+r.status);toast('文稿已发送');poll();}
$('sendText').onclick=()=>sendText($('text').value).catch(e=>toast(e.message));
$('file').onchange=async e=>{const f=e.target.files&&e.target.files[0];if(!f)return;try{await sendText(await f.text());}catch(err){toast(err.message);}};
poll();setInterval(poll,1500);
</script>
</body>
</html>
)HTML";
