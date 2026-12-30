#pragma once
static const char PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED strip</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{height:100%}
body{margin:0;background:#11191b;color:#eef1ec;font:17px system-ui,sans-serif}
main{max-width:460px;margin:auto;padding:20px 16px;display:flex;flex-direction:column;gap:12px}
header{display:flex;justify-content:space-between;align-items:baseline;gap:12px}
h1{font-size:22px;margin:0}
#s{color:#9fb0b2;font-size:16px}#s.k{color:#7fcb87}#s.e{color:#ff7d6b}
.g{display:grid;gap:10px;grid-template-columns:1fr 1fr}
#c{grid-template-columns:repeat(4,1fr)}
button{min-height:54px;border:0;border-radius:10px;background:#1d292c;color:inherit;font:inherit;padding:0 4px;cursor:pointer}
#c button{min-height:62px}
button:active{opacity:.55}
button:focus-visible{outline:3px solid #7cc4e8;outline-offset:2px}
@media (orientation:landscape) and (min-width:600px){
main{max-width:none;height:100%;padding:2.5vh 2vw}
.g{grid-template-columns:repeat(4,1fr);flex:1}
#c{grid-template-columns:repeat(8,1fr);flex:3}
button,#c button{min-height:0}
body{font-size:clamp(17px,3.6vh,26px)}
}
</style></head><body><main>
<header><h1>LED strip</h1><div id="s" role="status"></div></header>
<div class="g"><button data-k="on">On</button><button data-k="off">Off</button>
<button data-k="down">Dim</button><button data-k="up">Bright</button></div>
<div class="g" id="c"></div>
<div class="g"><button data-k="flash">Flash</button><button data-k="strobe">Strobe</button>
<button data-k="fade">Fade</button><button data-k="smooth">Smooth</button></div>
</main><script>
var C=[["red","Red","Rosso","#f00"],["orange1","Dark orange","Arancio scuro","#ff4a00"],["orange2","Orange","Arancio","#ff7a00"],["amber","Amber","Ambra","#ffa800"],
["yellow","Yellow","Giallo","#ffe600"],["green2","Light green","Verde chiaro","#4be36b"],["green","Green","Verde","#0c0"],["teal","Teal","Verde acqua","#1fd1a0"],
["cyan","Cyan","Ciano","#17c3e0"],["cyan2","Dark cyan","Ciano scuro","#0d86a8"],["lightblue","Light blue","Azzurro","#4a8cff"],["blue","Blue","Blu","#12f"],
["violet","Dark violet","Viola scuro","#5a1fa8"],["purple","Purple","Viola","#9a2fd6"],["pink","Pink","Rosa","#ff4fb0"],["white","White","Bianco","#fff"]];
var it=/^it/i.test(navigator.language||"");
if(it){document.documentElement.lang="it";document.title=document.querySelector("h1").textContent="Striscia LED";
var I={on:"Accendi",off:"Spegni",down:"Meno luce",up:"Più luce",strobe:"Strobo",fade:"Dissolvenza",smooth:"Sfumato"};
for(var k in I)document.querySelector('[data-k="'+k+'"]').textContent=I[k]}
var c=document.getElementById("c"),s=document.getElementById("s");
C.forEach(function(x){var b=document.createElement("button");b.dataset.k=x[0];b.style.background=x[3];b.title=x[it?2:1];b.setAttribute("aria-label",b.title);c.appendChild(b)});
function say(t,k){s.textContent=t;s.className=k||""}
document.addEventListener("click",function(e){var b=e.target.closest("[data-k]");if(!b)return;say(it?"Invio…":"Sending…");
fetch("/api/send?k="+b.dataset.k).then(function(r){r.ok?say(b.title||b.textContent,"k"):say(it?"Comando rifiutato":"Command rejected","e")}).catch(function(){say(it?"Ponte non raggiungibile":"Bridge unreachable","e")})});
</script></body></html>
)HTML";
